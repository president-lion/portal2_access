// Captions: hooks the game's close-caption processing (subtitles and sound captions) and its HUD
// message display (chapter titles, "Saved." and other env_message / game_text text), and reads the
// chamber sign data for the current map.
#include "captions.h"
#include "ents.h"
#include "detour.h"
#include "game.h"
#include "log.h"
#include "settings.h"
#include "speech.h"
#include "strings.h"
#include <stdio.h>
#include <string.h>
#include <deque>
#include <map>
#include <string>
#include <vector>

namespace p2a {

namespace {

// client.dll CHudCloseCaption::_ProcessCaption(const wchar_t *caption, float duration, bool fromplayer,
// bool direct), thiscall, ret 10h. Every caption, dialogue or sound, passes through here once.
const char *kProcessCaptionSig =
    "55 8B EC B8 C8 53 00 00 E8 ? ? ? ? 80 7D 14 00 53 8B D9 89 5D FC 75 ? A1 ? ? ? ? 83 78 30 00";
const int kProcessCaptionLen = 8; // push ebp; mov ebp,esp; mov eax,53C8h
// client.dll CHudMessage::MessageAdd(const char *name), thiscall, ret 4. HudText, HudMsg (game_text)
// and GameTitle all end here. It calls TextMessageGet at +20h.
const char *kMessageAddSig = "55 8B EC 51 A1 ? ? ? ? F3 0F 10 40 0C 8B 45 08 80 38 23 53 8B D9 F3 0F 11 45 FC 75";
const int kMessageAddLen = 9; // push ebp; mov ebp,esp; push ecx; mov eax,[abs]
const int kMessageAddTextMessageGetCall = 0x20;

typedef void(__fastcall *ProcessCaption_t)(void *, void *, const wchar_t *, float, int, int);
typedef void(__fastcall *MessageAdd_t)(void *, void *, const char *);
typedef void *(__cdecl *TextMessageGet_t)(const char *);

Detour g_capDetour, g_msgDetour;
ProcessCaption_t g_origCaption = nullptr;
MessageAdd_t g_origMessageAdd = nullptr;
TextMessageGet_t g_textMessageGet = nullptr;

std::deque<std::string> g_history;
int g_historyPos = -1; // index into g_history while browsing; -1 = not browsing
double g_lastHistoryKey = 0;
std::map<std::wstring, double> g_lastSeen; // caption text -> time, for <norepeat> and duplicates

struct SignInfo {
    int level = -1, total = 0;
    std::vector<std::string> icons;
};
std::map<std::string, SignInfo> g_signs;
bool g_signsLoaded = false;
std::string g_map;
double g_playerActiveAt = 0;
bool g_signPending = false;
int g_signSlot = -1; // the chamber sign screen, once found this level
void *g_signEnt = nullptr;
void ForgetSign()
{
    g_signSlot = -1;
    g_signEnt = nullptr;
}
bool g_cvarsPending = true;

void Remember(const std::string &line)
{
    if (!g_history.empty() && g_history.back() == line) {
        g_historyPos = -1;
        return;
    }
    g_history.push_back(line);
    while (g_history.size() > 100) g_history.pop_front();
    g_historyPos = -1;
}

// Strips <tags>; reports <sfx> and <norepeat:N>.
std::wstring CleanCaption(const wchar_t *in, bool &sfx, double &norepeat)
{
    sfx = false;
    norepeat = 0;
    std::wstring out;
    for (const wchar_t *p = in; *p;) {
        if (*p == L'<') {
            const wchar_t *e = wcschr(p, L'>');
            if (!e) break;
            std::wstring tag(p + 1, e);
            for (auto &c : tag) c = towlower(c);
            if (tag == L"sfx")
                sfx = true;
            else if (tag.rfind(L"norepeat:", 0) == 0)
                norepeat = _wtof(tag.c_str() + 9);
            else if (tag == L"cr")
                out += L' ';
            p = e + 1;
            continue;
        }
        out += *p++;
    }
    // Collapse whitespace.
    std::wstring t;
    for (wchar_t c : out) {
        if (c == L'\t' || c == L'\n' || c == L'\r') c = L' ';
        if (c == L' ' && (t.empty() || t.back() == L' ')) continue;
        t += c;
    }
    while (!t.empty() && t.back() == L' ') t.pop_back();
    return t;
}

// "GLaDOS: Hello" -> "Hello" when speaker names are off.
std::wstring StripSpeaker(const std::wstring &s)
{
    size_t c = s.find(L": ");
    if (c == std::wstring::npos || c == 0 || c > 30) return s;
    for (size_t i = 0; i < c; i++)
        if (s[i] == L'.' || s[i] == L'!' || s[i] == L'?' || s[i] == L'[') return s;
    return s.substr(c + 2);
}

static double g_dialogueUntil = 0;
bool DialogueNow() { return Now() < g_dialogueUntil; }

void OnCaption(const wchar_t *caption, float duration)
{
    if (!caption || !*caption) return;
    bool sfx;
    double norepeat;
    std::wstring text = CleanCaption(caption, sfx, norepeat);
    if (!sfx && duration > 0 && duration < 30) {
        double until = Now() + duration;
        if (until > g_dialogueUntil) g_dialogueUntil = until;
    }
    if (text.empty()) return;
    double t = Now();
    auto it = g_lastSeen.find(text);
    double window = norepeat > 0 ? norepeat : 0.5;
    if (it != g_lastSeen.end() && t - it->second < window) return;
    g_lastSeen[text] = t;
    if (g_lastSeen.size() > 500) g_lastSeen.clear();

    std::string line = WideToUtf8(text.c_str());
    LogTo("captions.log", (sfx ? "sfx " + line : line).c_str());
    if (sfx ? !settings.soundCaptions : !settings.subtitles) return;
    std::string spoken = sfx || settings.speakerNames ? line : WideToUtf8(StripSpeaker(text).c_str());
    Remember(spoken);
    SpeakQueued(spoken);
}

void __fastcall CaptionHook(void *self, void *edx, const wchar_t *caption, float duration, int fromplayer, int direct)
{
    __try {
        OnCaption(caption, duration);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("captions: exception in caption hook");
    }
    g_origCaption(self, edx, caption, duration, fromplayer, direct);
}

std::string Localized(const char *s)
{
    if (!s || !*s) return std::string();
    if (s[0] == '#' && g.localize) {
        const wchar_t *w = vcall<const wchar_t *, const char *>(g.localize, vt::Localize_Find, s + 1);
        if (w) return WideToUtf8(w);
    }
    return s;
}

void OnMessage(const char *name)
{
    if (!name || !g_textMessageGet) return;
    const uint8_t *tm = (const uint8_t *)g_textMessageGet(name[0] == '#' ? name + 1 : name);
    if (!tm) return;
    const char *msg = *(const char *const *)(tm + 0x2C); // client_textmessage_t::pMessage
    std::string text = Localized(msg);
    // Trim and collapse line breaks.
    std::string t;
    for (char c : text) {
        if (c == '\r' || c == '\n' || c == '\t') c = ' ';
        if (c == ' ' && (t.empty() || t.back() == ' ')) continue;
        t += c;
    }
    while (!t.empty() && t.back() == ' ') t.pop_back();
    if (t.empty()) return;
    std::wstring key(t.begin(), t.end());
    double now = Now();
    auto it = g_lastSeen.find(key);
    if (it != g_lastSeen.end() && now - it->second < 1.0) return;
    g_lastSeen[key] = now;
    char buf[600];
    _snprintf_s(buf, _TRUNCATE, "msg %s: %s", name, t.c_str());
    LogTo("captions.log", buf);
    if (!settings.chapterTitles) return;
    Remember(t);
    SpeakQueued(t);
}

void __fastcall MessageAddHook(void *self, void *edx, const char *name)
{
    __try {
        OnMessage(name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Log("captions: exception in message hook");
    }
    g_origMessageAdd(self, edx, name);
}

// ---- chamber signs: scripts/vscripts/transitions/sp_lightboard_icons.txt (KeyValues text).
struct Tokenizer {
    const char *p;
    bool Next(std::string &tok)
    {
        for (;;) {
            while (*p && (unsigned char)*p <= ' ') p++;
            if (p[0] == '/' && p[1] == '/') {
                while (*p && *p != '\n') p++;
                continue;
            }
            break;
        }
        if (!*p) return false;
        if (*p == '{' || *p == '}') {
            tok.assign(1, *p++);
            return true;
        }
        tok.clear();
        if (*p == '"') {
            p++;
            while (*p && *p != '"') tok += *p++;
            if (*p) p++;
        } else {
            while (*p && (unsigned char)*p > ' ' && *p != '{' && *p != '}') tok += *p++;
        }
        return true;
    }
};

void LoadSigns()
{
    g_signsLoaded = true;
    std::string base = ModDir() + "..\\..\\";
    const char *rel = "scripts\\vscripts\\transitions\\sp_lightboard_icons.txt";
    FILE *f = fopen((base + rel).c_str(), "rb");
    if (!f) f = fopen((base + "..\\update\\" + rel).c_str(), "rb");
    if (!f) {
        Log("signs: %s not found", rel);
        return;
    }
    std::string data;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) data.append(buf, n);
    fclose(f);
    Tokenizer tk{data.c_str()};
    std::string tok;
    // Depth 0: "sp_lightboard_icons" { "Maps" { <map> { level_number .. icons { name 0/1 } } } }
    std::vector<std::string> stack;
    std::string pendingKey;
    while (tk.Next(tok)) {
        if (tok == "{") {
            stack.push_back(pendingKey);
            pendingKey.clear();
        } else if (tok == "}") {
            if (!stack.empty()) stack.pop_back();
        } else if (pendingKey.empty()) {
            pendingKey = tok;
        } else {
            // key value pair
            const std::string &key = pendingKey;
            if (stack.size() == 3) {
                SignInfo &s = g_signs[stack[2]];
                if (key == "level_number") s.level = atoi(tok.c_str());
                if (key == "total_levels") s.total = atoi(tok.c_str());
            } else if (stack.size() == 4 && stack[3] == "icons" && tok == "1") {
                g_signs[stack[2]].icons.push_back(key);
            }
            pendingKey.clear();
        }
        // A key followed by "{" keeps pendingKey as the section name (handled above).
    }
    Log("signs: %d maps", (int)g_signs.size());
}

std::string IconName(const std::string &id)
{
    for (auto &i : str::SignIcons)
        if (id == i.id) return i.name;
    std::string s = id;
    for (auto &c : s)
        if (c == '_') c = ' ';
    return s;
}

void AnnounceSign()
{
    if (!g_signsLoaded) LoadSigns();
    auto it = g_signs.find(g_map);
    if (it == g_signs.end() || it->second.level < 0) return;
    const SignInfo &s = it->second;
    char buf[64];
    _snprintf_s(buf, _TRUNCATE, str::ChamberFmt, s.level, s.total);
    std::string line = buf;
    if (!s.icons.empty()) {
        line += ". ";
        line += str::SignShows;
        for (size_t i = 0; i < s.icons.size(); i++) line += (i ? ", " : " ") + IconName(s.icons[i]);
    }
    LogTo("captions.log", ("sign " + line).c_str());
    Remember(line);
    SpeakQueued(line);
}

} // namespace

void CaptionsInit()
{
    uintptr_t cap = FindPattern("client.dll", kProcessCaptionSig);
    if (cap) g_origCaption = (ProcessCaption_t)g_capDetour.Install(cap, (void *)&CaptionHook, kProcessCaptionLen);
    Log("captions: ProcessCaption %p %s", (void *)cap, g_origCaption ? "hooked" : "NOT hooked");

    uintptr_t msg = FindPattern("client.dll", kMessageAddSig);
    if (msg && *(uint8_t *)(msg + kMessageAddTextMessageGetCall) == 0xE8) {
        uintptr_t call = msg + kMessageAddTextMessageGetCall;
        g_textMessageGet = (TextMessageGet_t)(call + 5 + *(int32_t *)(call + 1));
        g_origMessageAdd = (MessageAdd_t)g_msgDetour.Install(msg, (void *)&MessageAddHook, kMessageAddLen);
    }
    Log("captions: MessageAdd %p %s", (void *)msg, g_origMessageAdd ? "hooked" : "NOT hooked");
    if (g.localize) {
        const wchar_t *w = vcall<const wchar_t *, const char *>(g.localize, vt::Localize_Find, "HL2_Saved");
        Log("captions: localize check HL2_Saved = \"%s\"", w ? WideToUtf8(w).c_str() : "(null)");
    }
}

void CaptionsShutdown()
{
    g_capDetour.Remove();
    g_msgDetour.Remove();
}

void CaptionsApplyCvars()
{
    if (!g.engineClient) return;
    if (!settings.subtitles && !settings.soundCaptions) return; // leave the player's own choice alone
    ClientCmd("closecaption 1");
    ClientCmd(settings.soundCaptions ? "cc_subtitles 0" : "cc_subtitles 1");
}

void CaptionsLevelInit(const char *map)
{
    g_map = map ? map : "";
    g_signPending = false;
}

void CaptionsPlayerActive()
{
    g_playerActiveAt = Now();
    g_signPending = true;
    ForgetSign();
    g_cvarsPending = true;
}

static double g_signCheck = 0;

static bool SignScreenOn()
{
    if (!EntsReady()) return false;
    int &slot = g_signSlot;
    void *&ent = g_signEnt;
    if (slot >= 0 && EntAt(slot) == ent) {
        int flags = 0;
        return EntRead(ent, "m_fScreenFlags", flags) && (flags & 1);
    }
    slot = -1;
    for (int i = 0; i < EntsCount(); i++) {
        void *e = EntAt(i);
        if (!e || strcmp(EntClass(e), "vgui_screen") != 0) continue;
        const char *n = EntName(e);
        size_t len = strlen(n);
        if (len < 10 || _stricmp(n + len - 10, "info_panel") != 0) continue;
        slot = i;
        ent = e;
        int flags = 0;
        return EntRead(e, "m_fScreenFlags", flags) && (flags & 1);
    }
    return false;
}

void CaptionsTick()
{
    if (g_cvarsPending) {
        g_cvarsPending = false;
        CaptionsApplyCvars();
    }
    // The chamber sign is a vgui_screen (panel sp_progress_sign, named ...info_panel) that every map
    // starts switched off and turns on as you come to it; it is read when it comes on.
    if (g_signPending && !GameUIVisible() && Now() - g_playerActiveAt > 1.5 && Now() - g_signCheck > 0.25) {
        g_signCheck = Now();
        if (SignScreenOn()) {
            g_signPending = false;
            if (settings.chamberSigns) AnnounceSign();
        }
    }
}

void CaptionsHistory(int dir)
{
    if (g_history.empty()) {
        Speak(str::NoCaptions);
        return;
    }
    int n = (int)g_history.size();
    if (g_historyPos < 0 || Now() - g_lastHistoryKey > 15.0) {
        // Start from the newest line; the first press repeats it.
        g_historyPos = n - 1;
        if (dir > 0) {
            Speak(str::NewestCaption);
            g_lastHistoryKey = Now();
            return;
        }
    } else {
        int p = g_historyPos + (dir < 0 ? -1 : 1);
        if (p < 0) {
            g_lastHistoryKey = Now();
            Speak(std::string(str::OldestCaption) + ". " + g_history[0]);
            return;
        }
        if (p >= n) {
            g_lastHistoryKey = Now();
            Speak(std::string(str::NewestCaption) + ". " + g_history[n - 1]);
            return;
        }
        g_historyPos = p;
    }
    g_lastHistoryKey = Now();
    Speak(g_history[g_historyPos]);
}

bool DialoguePlaying() { return DialogueNow(); }

} // namespace p2a
