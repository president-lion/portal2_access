// Portal 2 Access: server plugin entry, the per-frame hook, keys and the test inbox.
#include "sdk.h"
#include "game.h"
#include "log.h"
#include "speech.h"
#include "menu.h"
#include "paintcap.h"
#include "strings.h"
#include "captions.h"
#include "input.h"
#include "modmenu.h"
#include "settings.h"
#include "audio.h"
#include "nav.h"
#include "synth.h"
#include "ents.h"
#include "objective.h"
#include "markers.h"
#include "things.h"
#include "trace.h"
#include "bump.h"
#include "sonar.h"
#include "portalshot.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

using namespace p2a;

namespace {

// ---- vtable hook on IEngineVGui::Paint: runs every frame on the main thread, menus included.
void **g_origVtbl = nullptr;
void **g_newVtbl = nullptr;
typedef int(__fastcall *Paint_t)(void *, void *, int);
Paint_t g_origPaint = nullptr;
bool g_inTick = false;
double g_lastTick = 0;
bool g_testMode = false;
bool g_noMenu = false;

void Tick();

int g_paintCount = 0;
double g_lastBeat = 0;

int __fastcall PaintHook(void *self, void *edx, int mode)
{
    g_paintCount++;
    if (g_testMode && Now() - g_lastBeat > 10.0) {
        g_lastBeat = Now();
        Log("beat: paints %d inTick %d gameui %d", g_paintCount, (int)g_inTick, (int)GameUIVisible());
    }
    PaintCapNewFrame();
    int r = g_origPaint(self, edx, mode);
    if (!g_inTick) {
        double t = Now();
        if (t - g_lastTick >= 1.0 / 60.0) {
            g_lastTick = t;
            g_inTick = true;
            Tick();
            g_inTick = false;
        }
    }
    return r;
}

bool InstallHook()
{
    void *obj = g.engineVGui;
    if (!obj) return false;
    g_origVtbl = *(void ***)obj;
    int n = 0;
    MEMORY_BASIC_INFORMATION mbi;
    while (n < 256) {
        void *e = g_origVtbl[n];
        if (!VirtualQuery(e, &mbi, sizeof mbi) || !(mbi.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE | PAGE_EXECUTE_READWRITE)))
            break;
        n++;
    }
    if (n <= vt::EngineVGui_Paint) {
        Log("hook: enginevgui vtable too short (%d)", n);
        return false;
    }
    g_newVtbl = new void *[n + 1];
    g_newVtbl[0] = g_origVtbl[-1]; // RTTI slot
    memcpy(g_newVtbl + 1, g_origVtbl, n * sizeof(void *));
    g_origPaint = (Paint_t)g_origVtbl[vt::EngineVGui_Paint];
    g_newVtbl[1 + vt::EngineVGui_Paint] = (void *)&PaintHook;
    *(void ***)obj = g_newVtbl + 1;
    Log("hook: enginevgui Paint hooked (vtable %d entries)", n);
    return true;
}

void RemoveHook()
{
    if (g_origVtbl && g.engineVGui) *(void ***)g.engineVGui = g_origVtbl;
    g_origVtbl = nullptr;
}

// ---- keys, polled while the game window has focus. Menus swallow game binds, so menu keys are read here.
bool GameHasFocus()
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}

struct KeyState {
    int vk;
    bool down;
};
KeyState g_keys[] = {{VK_F3, false}, {VK_F4, false}, {VK_ESCAPE, false}};

// Fallback when the window subclass is not in place yet: F3/F4 by polling.
void PollKeys()
{
    if (InputInstalled()) return;
    if (!GameHasFocus()) {
        for (auto &k : g_keys) k.down = false;
        return;
    }
    bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
    bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    for (auto &k : g_keys) {
        bool d = (GetAsyncKeyState(k.vk) & 0x8000) != 0;
        if (d && !k.down && !ctrl && !alt) {
            if (k.vk == VK_F3) RepeatLast();
            if (k.vk == VK_ESCAPE && !shift) MenuEscape();
            if (k.vk == VK_F4) {
                if (shift)
                    MenuDump("key");
                else
                    MenuReadScreen();
            }
        }
        k.down = d;
    }
}

// ---- test aid: inbox "track N" logs the player's position, velocity and view every tick for N
// seconds to logs\track.log.
double g_trackUntil = 0;
void TrackTick()
{
    if (Now() > g_trackUntil) return;
    void *p = EntAt(1);
    Vec3 o, v = {0, 0, 0};
    float pitch = 0, yaw = 0;
    if (!p || !EntOrigin(p, o)) return;
    EntRead(p, "m_vecAbsVelocity", v);
    NavGetAngles(pitch, yaw);
    char line[160];
    _snprintf_s(line, _TRUNCATE, "pos %.0f %.0f %.0f vel %.0f %.0f %.0f yaw %.0f", o.x, o.y, o.z, v.x, v.y, v.z, yaw);
    LogTo("track.log", line);
}

// ---- test inbox: a silent test run (-p2a_test) reads commands from logs\test_in.txt.
long g_inboxPos = 0;
double g_lastInbox = 0;

void PollInbox()
{
    double t = Now();
    if (t - g_lastInbox < 0.1) return;
    g_lastInbox = t;
    std::string path = ModDir() + "logs\\test_in.txt";
    FILE *f = _fsopen(path.c_str(), "rb", _SH_DENYNO);
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long end = ftell(f);
    if (end < g_inboxPos) g_inboxPos = 0;
    if (end == g_inboxPos) {
        fclose(f);
        return;
    }
    fseek(f, g_inboxPos, SEEK_SET);
    std::string data(end - g_inboxPos, '\0');
    fread(&data[0], 1, data.size(), f);
    fclose(f);
    size_t lastNl = data.rfind('\n');
    if (lastNl == std::string::npos) return;
    g_inboxPos += (long)lastNl + 1;
    data.resize(lastNl);
    size_t pos = 0;
    while (pos <= data.size()) {
        size_t nl = data.find('\n', pos);
        if (nl == std::string::npos) nl = data.size();
        std::string line = data.substr(pos, nl - pos);
        pos = nl + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        Log("test: %s", line.c_str());
        if (line == "dump")
            MenuDump("test");
        else if (line == "screen")
            MenuReadScreen();
        else if (line == "escape")
            MenuEscape();
        else if (line == "modmenu")
            ModMenuToggle();
        else if (line.rfind("angles ", 0) == 0) {
            float p = 0, y = 0;
            sscanf_s(line.c_str() + 7, "%f %f", &p, &y);
            NavSetAngles(p, y);
        } else if (line == "facing")
            NavSayFacing();
        else if (line == "pitchup")
            NavPitchStep(-1);
        else if (line == "pitchdown")
            NavPitchStep(1);
        else if (line == "history")
            CaptionsHistory(-1);
        else if (line == "history+")
            CaptionsHistory(1);
        else if (line == "repeat")
            RepeatLast();
        else if (line.rfind("cmd ", 0) == 0)
            ClientCmd(line.c_str() + 4);
        else if (line.rfind("fields ", 0) == 0)
            EntDumpFields(line.c_str() + 7);
        else if (line == "spots")
            SonarDumpSpots();
        else if (line.rfind("track ", 0) == 0)
            g_trackUntil = Now() + atof(line.c_str() + 6);
        else if (line.rfind("mark ", 0) == 0)
            LogTo("speech.log", line.c_str());
        else if (line == "quit")
            ClientCmd("quit");
    }
}

void Tick()
{
    __try {
        if (!HasLaunchFlag("-p2a_nosubclass")) InputTick();
        PollKeys();
        if (g_testMode) PollInbox();
        if (!ModMenuIsOpen() && !g_noMenu) MenuTick();
        CaptionsTick();
        NavTick();
        ObjectiveTick();
        MarkersTick();
        ThingsTick();
        BumpTick();
        SonarTick();
        PortalShotTick();
        TrackTick();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        static int crashes = 0;
        if (crashes++ < 5) Log("tick: exception 0x%08lx caught", GetExceptionCode());
    }
}

class Plugin : public IServerPluginCallbacks {
public:
    bool Load(CreateInterfaceFn interfaceFactory, CreateInterfaceFn) override
    {
        LogInit();
        g_testMode = HasLaunchFlag("-p2a_test");
        g_noMenu = HasLaunchFlag("-p2a_nomenu");
        Log("command line: %s", GetCommandLineA());
        if (!g.Init(interfaceFactory)) {
            Log("load: required interfaces missing; menu reading is off");
            SpeechInit();
            Speak(str::LoadedNoMenus);
            return true;
        }
        SpeechInit();
        SettingsLoad();
        SynthInit();
        AudioInit();
        NavInit();
        EntsInit();
        ObjectiveInit();
        MarkersInit();
        ThingsInit();
        TraceInit();
        BumpInit();
        SonarInit();
        PortalShotInit();
        MenuInit();
        InstallHook();
        if (!HasLaunchFlag("-p2a_nopaintcap")) PaintCapInstall();
        if (!HasLaunchFlag("-p2a_nocaptions")) CaptionsInit();
        Speak(str::Loaded);
        return true;
    }
    void Unload() override
    {
        InputRemove();
        RemoveHook();
        CaptionsShutdown();
        AudioShutdown();
        SynthShutdown();
        PaintCapRemove();
        SpeechShutdown();
        Log("unloaded");
        LogShutdown();
    }
    void Pause() override {}
    void UnPause() override {}
    const char *GetPluginDescription() override { return "Portal 2 Access"; }
    void LevelInit(char const *map) override
    {
        Log("level init: %s", map ? map : "");
        CaptionsLevelInit(map);
        MarkersSetMap(map);
        ObjectiveSetMap(map);
    }
    void ServerActivate(void *, int, int) override {}
    void GameFrame(bool) override
    {
        // Fallback tick for when the engine stops painting (seen on the hidden test desktop after loads).
        if (g_inTick || Now() - g_lastTick < 0.25) return;
        static double lastNote = 0;
        if (g_testMode && Now() - lastNote > 10.0) {
            lastNote = Now();
            Log("beat: gameframe fallback, paints %d", g_paintCount);
        }
        g_lastTick = Now();
        g_inTick = true;
        Tick();
        g_inTick = false;
    }
    void LevelShutdown() override
    {
        Log("level shutdown");
        NavLevelEnd();
        ObjectiveLevelEnd();
        MarkersLevelEnd();
        ThingsLevelEnd();
        SonarStop();
    }
    void ClientFullyConnect(void *) override {}
    void ClientActive(void *) override
    {
        Log("client active");
        CaptionsPlayerActive();
        NavLevelStart();
        ObjectiveLevelStart();
        MarkersLevelStart();
        ThingsLevelStart();
        PortalShotLevelStart();
    }
    void ClientDisconnect(void *) override {}
    void ClientPutInServer(void *, char const *) override {}
    void SetCommandClient(int) override {}
    void ClientSettingsChanged(void *) override {}
    int ClientConnect(bool *, void *, const char *, const char *, char *, int) override { return 0; }
    int ClientCommand(void *, const void *&) override { return 0; }
    int NetworkIDValidated(const char *, const char *) override { return 0; }
    void OnQueryCvarValueFinished(int, void *, int, const char *, const char *) override {}
    void OnEdictAllocated(void *) override {}
    void OnEdictFreed(const void *) override {}
};

Plugin g_plugin;

} // namespace

extern "C" __declspec(dllexport) void *CreateInterface(const char *name, int *rc)
{
    if (name && strcmp(name, "ISERVERPLUGINCALLBACKS002") == 0) {
        if (rc) *rc = 0;
        return static_cast<IServerPluginCallbacks *>(&g_plugin);
    }
    if (rc) *rc = 1;
    return nullptr;
}
