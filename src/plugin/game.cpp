#include "game.h"
#include "log.h"
#include <string.h>

namespace p2a {

Game g;

static void *FromModule(const char *module, const char *iface)
{
    HMODULE h = GetModuleHandleA(module);
    if (!h) return nullptr;
    auto fn = (CreateInterfaceFn)GetProcAddress(h, "CreateInterface");
    if (!fn) return nullptr;
    return fn(iface, nullptr);
}

bool Game::Init(CreateInterfaceFn engineFactory)
{
    panel = FromModule("vgui2.dll", "VGUI_Panel009");
    input = FromModule("vgui2.dll", "VGUI_Input005");
    if (!input) input = FromModule("vguimatsurface.dll", "VGUI_Input005");
    engineVGui = engineFactory ? engineFactory("VEngineVGui001", nullptr) : nullptr;
    if (!engineVGui) engineVGui = FromModule("engine.dll", "VEngineVGui001");
    engineClient = engineFactory ? engineFactory("VEngineClient015", nullptr) : nullptr;
    if (!engineClient) engineClient = FromModule("engine.dll", "VEngineClient015");
    HMODULE vstd = GetModuleHandleA("vstdlib.dll");
    if (vstd) {
        typedef void *(*kvs_t)();
        auto kvs = (kvs_t)GetProcAddress(vstd, "KeyValuesSystem");
        if (kvs) kvSystem = kvs();
    }
    HMODULE t0 = GetModuleHandleA("tier0.dll");
    if (t0) {
        void **pp = (void **)GetProcAddress(t0, "g_pMemAlloc");
        if (pp) memAlloc = *pp;
    }
    localize = FromModule("localize.dll", "Localize_001");
    Log("interfaces: panel %p input %p enginevgui %p engineclient %p kvsystem %p memalloc %p localize %p", panel,
        input, engineVGui, engineClient, kvSystem, memAlloc, localize);
    return panel && input && engineVGui && kvSystem;
}

const char *PanelName(VPANEL p)
{
    if (!p || !g.panel) return "";
    const char *s = vcall<const char *>(g.panel, vt::Panel_GetName, p);
    return s ? s : "";
}
const char *PanelClass(VPANEL p)
{
    if (!p || !g.panel) return "";
    const char *s = vcall<const char *>(g.panel, vt::Panel_GetClassName, p);
    return s ? s : "";
}
bool PanelVisible(VPANEL p) { return p && g.panel && vcall<bool>(g.panel, vt::Panel_IsVisible, p); }
bool PanelEnabled(VPANEL p) { return p && g.panel && vcall<bool>(g.panel, vt::Panel_IsEnabled, p); }
bool PanelKeyboard(VPANEL p) { return p && g.panel && vcall<bool>(g.panel, vt::Panel_IsKeyBoardInputEnabled, p); }
int PanelChildCount(VPANEL p) { return p && g.panel ? vcall<int>(g.panel, vt::Panel_GetChildCount, p) : 0; }
VPANEL PanelChild(VPANEL p, int i) { return p && g.panel ? vcall<VPANEL>(g.panel, vt::Panel_GetChild, p, i) : 0; }
VPANEL PanelParent(VPANEL p) { return p && g.panel ? vcall<VPANEL>(g.panel, vt::Panel_GetParent, p) : 0; }
bool PanelIsPopup(VPANEL p) { return p && g.panel && vcall<bool>(g.panel, vt::Panel_IsPopup, p); }
void PanelAbsPos(VPANEL p, int &x, int &y)
{
    x = y = 0;
    if (p && g.panel) vcall<void, VPANEL, int *, int *>(g.panel, vt::Panel_GetAbsPos, p, &x, &y);
}
void PanelSize(VPANEL p, int &w, int &h)
{
    w = h = 0;
    if (p && g.panel) vcall<void, VPANEL, int *, int *>(g.panel, vt::Panel_GetSize, p, &w, &h);
}

bool PanelReallyVisible(VPANEL p)
{
    int guard = 0;
    while (p && guard++ < 64) {
        if (!PanelVisible(p)) return false;
        p = PanelParent(p);
    }
    return true;
}

static void SetKeyName(KeyValuesRaw *kv, const char *name)
{
    int ci = 0;
    int cs = vcall<int, int *, const char *, bool>(g.kvSystem, vt::KVS_GetSymbolForStringCaseSensitive, &ci, name, true);
    kv->keyName = (uint32_t(ci) & 0xFFFFFF) | (uint32_t(cs & 0xFF) << 24);
    kv->keyNameCaseSensitive2 = uint16_t((cs >> 8) & 0xFFFF);
}

static void FreeGameMem(void *p)
{
    if (p && g.memAlloc) vcall<void, void *>(g.memAlloc, vt::MemAlloc_Free, p);
}

void PanelSendMessage(VPANEL p, const char *msg)
{
    if (!p || !g.panel || !g.kvSystem) return;
    KeyValuesRaw kv = {};
    SetKeyName(&kv, msg);
    vcall<void, VPANEL, KeyValuesRaw *, VPANEL>(g.panel, vt::Panel_SendMessage, p, &kv, 0);
}

std::wstring PanelText(VPANEL p)
{
    if (!p || !g.panel || !g.kvSystem) return std::wstring();
    KeyValuesRaw root = {}, text = {};
    SetKeyName(&root, "GetText");
    SetKeyName(&text, "text");
    root.sub = &text;
    std::wstring out;
    bool ok = vcall<bool, VPANEL, KeyValuesRaw *>(g.panel, vt::Panel_RequestInfo, p, &root);
    if (ok) {
        if (text.wsValue)
            out = text.wsValue;
        else if (text.sValue) {
            int n = MultiByteToWideChar(CP_UTF8, 0, text.sValue, -1, nullptr, 0);
            if (n > 1) {
                out.resize(n - 1);
                MultiByteToWideChar(CP_UTF8, 0, text.sValue, -1, &out[0], n);
            }
        }
    }
    FreeGameMem(text.wsValue);
    FreeGameMem(text.sValue);
    // Any extra keys the panel added were allocated by the game; leave them (rare, tiny).
    return out;
}

VPANEL RootPanel() { return g.engineVGui ? vcall<VPANEL, int>(g.engineVGui, vt::EngineVGui_GetPanel, PANEL_ROOT) : 0; }
VPANEL GameUIPanel() { return g.engineVGui ? vcall<VPANEL, int>(g.engineVGui, vt::EngineVGui_GetPanel, PANEL_GAMEUIDLL) : 0; }
VPANEL FocusPanel() { return g.input ? vcall<VPANEL>(g.input, vt::Input_GetFocus) : 0; }
VPANEL MouseOverPanel() { return g.input ? vcall<VPANEL>(g.input, vt::Input_GetMouseOver) : 0; }
VPANEL ModalPanel() { return g.input ? vcall<VPANEL>(g.input, vt::Input_GetAppModalSurface) : 0; }
bool GameUIVisible() { return g.engineVGui && vcall<bool>(g.engineVGui, vt::EngineVGui_IsGameUIVisible); }
bool ConsoleVisible() { return g.engineClient && vcall<bool>(g.engineClient, vt::EngineClient_Con_IsVisible); }
// Commands go into the engine's command buffer (Cbuf_AddText, slot 0) and run at the start of the next
// frame. Executing them at once from inside a paint (ExecuteClientCmd) broke loads started there.
typedef void(__cdecl *CbufAddText_t)(int slot, const char *text, int delay);
typedef int(__cdecl *GetSlot_t)();
static CbufAddText_t g_cbufAdd = nullptr;
static GetSlot_t g_getSlot = nullptr;
static void FindCbufAddText()
{
    if (!g.engineClient) return;
    const uint8_t *fn = (const uint8_t *)(*(void ***)g.engineClient)[vt::EngineClient_ExecuteClientCmd];
    static const uint8_t head[] = {0x55, 0x8B, 0xEC, 0x8B, 0x45, 0x08, 0x6A, 0x00, 0x50, 0xE8};
    if (memcmp(fn, head, sizeof head) != 0 || fn[0x0E] != 0x50 || fn[0x0F] != 0xE8) return;
    g_getSlot = (GetSlot_t)(fn + 0x0E + *(const int32_t *)(fn + 0x0A));
    g_cbufAdd = (CbufAddText_t)(fn + 0x14 + *(const int32_t *)(fn + 0x10));
}
void ClientCmd(const char *cmd)
{
    static bool tried = false;
    if (!tried) {
        tried = true;
        FindCbufAddText();
        Log("cmd: Cbuf_AddText %p", (void *)g_cbufAdd);
    }
    if (g_cbufAdd && g_getSlot) {
        std::string s = std::string(cmd) + "\n";
        g_cbufAdd(g_getSlot(), s.c_str(), 0);
    } else if (g.engineClient) {
        vcall<void, const char *>(g.engineClient, vt::EngineClient_ExecuteClientCmd, cmd);
    }
}

} // namespace p2a
