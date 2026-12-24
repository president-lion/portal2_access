#include "paintcap.h"
#include "game.h"
#include "log.h"
#include <string.h>
#include <unordered_map>

namespace p2a {

namespace {

// ISurface (CMatSystemSurface, "VGUI_Surface031") indices on this build, checked by disassembly:
// 15 DrawFilledRect(x0,y0,x1,y1), 25 DrawSetTextPos(x,y), 27 DrawPrintText(text,len,type),
// 28 DrawUnicodeChar(ch,type). IPanel 41 PaintTraverse(vpanel,force,allowForce).
constexpr int kSurfDrawFilledRect = 15;
constexpr int kSurfDrawSetTextFont = 22;
constexpr int kSurfDrawSetTextColorRGBA = 24; // (int r, int g, int b, int a)
constexpr int kSurfDrawSetTextColor = 23;     // (Color)
constexpr int kSurfGetFontName = 132;
constexpr int kSurfDrawSetTextPos = 25;
constexpr int kSurfDrawPrintText = 27;
constexpr int kSurfDrawUnicodeChar = 28;
constexpr int kPanelPaintTraverse = 41;

struct VHook {
    void *obj = nullptr;
    void **orig = nullptr;
    void **copy = nullptr;
    int count = 0;
    bool Install(void *o, int minCount)
    {
        obj = o;
        orig = *(void ***)o;
        MEMORY_BASIC_INFORMATION mbi;
        while (count < 512) {
            void *e = orig[count];
            if (!VirtualQuery(e, &mbi, sizeof mbi) ||
                !(mbi.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE | PAGE_EXECUTE_READWRITE)))
                break;
            count++;
        }
        if (count < minCount) return false;
        copy = new void *[count + 1];
        copy[0] = orig[-1];
        memcpy(copy + 1, orig, count * sizeof(void *));
        return true;
    }
    void Set(int idx, void *fn) { copy[1 + idx] = fn; }
    void *Orig(int idx) const { return orig[idx]; }
    void Enable() { *(void ***)obj = copy + 1; }
    void Disable()
    {
        if (obj && orig) *(void ***)obj = orig;
    }
};

VHook g_panelHook, g_surfHook;
void *g_surface = nullptr;

std::unordered_map<VPANEL, PanelPaint> g_paint;
unsigned g_frame = 1;
VPANEL g_stack[128];
int g_depth = 0;
int g_textX = 0, g_textY = 0;
unsigned g_font = 0;
unsigned g_group = 0;
bool g_newRun = true;

PanelPaint *Current()
{
    if (g_depth <= 0 || g_depth > 128) return nullptr;
    VPANEL p = g_stack[g_depth - 1];
    PanelPaint &pp = g_paint[p];
    if (pp.frame != g_frame) {
        pp.frame = g_frame;
        pp.runs.clear();
        pp.rects.clear();
    }
    pp.time = Now();
    return &pp;
}

void AppendText(const wchar_t *s, int len)
{
    PanelPaint *pp = Current();
    if (!pp || !s || len <= 0) return;
    if (g_newRun || pp->runs.empty()) {
        pp->runs.push_back(TextRun{g_textX, g_textY, g_font, g_group, std::wstring()});
        g_newRun = false;
    }
    std::wstring &t = pp->runs.back().text;
    if (t.size() < 2000) t.append(s, len);
}

typedef void(__fastcall *PaintTraverse_t)(void *, void *, VPANEL, bool, bool);
void __fastcall PaintTraverseHook(void *self, void *edx, VPANEL p, bool force, bool allow)
{
    if (g_depth < 128) g_stack[g_depth] = p;
    g_depth++;
    g_newRun = true;
    if (g_depth <= 128) {
        // Mark the panel as painted this frame even if it draws nothing.
        PanelPaint &pp = g_paint[p];
        if (pp.frame != g_frame) {
            pp.frame = g_frame;
            pp.runs.clear();
            pp.rects.clear();
        }
        pp.time = Now();
    }
    ((PaintTraverse_t)g_panelHook.Orig(kPanelPaintTraverse))(self, edx, p, force, allow);
    g_depth--;
    g_newRun = true;
}

typedef void(__fastcall *FilledRect_t)(void *, void *, int, int, int, int);
void __fastcall DrawFilledRectHook(void *self, void *edx, int x0, int y0, int x1, int y1)
{
    PanelPaint *pp = Current();
    if (pp && pp->rects.size() < 64) pp->rects.push_back(RectDraw{x0, y0, x1, y1});
    ((FilledRect_t)g_surfHook.Orig(kSurfDrawFilledRect))(self, edx, x0, y0, x1, y1);
}

typedef void(__fastcall *SetTextFont_t)(void *, void *, unsigned);
void __fastcall DrawSetTextFontHook(void *self, void *edx, unsigned font)
{
    g_newRun = true;
    g_group++;
    g_font = font;
    ((SetTextFont_t)g_surfHook.Orig(kSurfDrawSetTextFont))(self, edx, font);
}

typedef void(__fastcall *SetTextColorRGBA_t)(void *, void *, int, int, int, int);
void __fastcall DrawSetTextColorRGBAHook(void *self, void *edx, int r, int gg, int b, int a)
{
    g_newRun = true;
    g_group++;
    ((SetTextColorRGBA_t)g_surfHook.Orig(kSurfDrawSetTextColorRGBA))(self, edx, r, gg, b, a);
}
typedef void(__fastcall *SetTextColor_t)(void *, void *, uint32_t);
void __fastcall DrawSetTextColorHook(void *self, void *edx, uint32_t color)
{
    g_newRun = true;
    g_group++;
    ((SetTextColor_t)g_surfHook.Orig(kSurfDrawSetTextColor))(self, edx, color);
}

typedef void(__fastcall *SetTextPos_t)(void *, void *, int, int);
void __fastcall DrawSetTextPosHook(void *self, void *edx, int x, int y)
{
    g_textX = x;
    g_textY = y;
    g_newRun = true;
    ((SetTextPos_t)g_surfHook.Orig(kSurfDrawSetTextPos))(self, edx, x, y);
}

typedef void(__fastcall *PrintText_t)(void *, void *, const wchar_t *, int, int);
void __fastcall DrawPrintTextHook(void *self, void *edx, const wchar_t *text, int len, int type)
{
    AppendText(text, len);
    ((PrintText_t)g_surfHook.Orig(kSurfDrawPrintText))(self, edx, text, len, type);
}

typedef void(__fastcall *UnicodeChar_t)(void *, void *, wchar_t, int);
void __fastcall DrawUnicodeCharHook(void *self, void *edx, wchar_t ch, int type)
{
    AppendText(&ch, 1);
    ((UnicodeChar_t)g_surfHook.Orig(kSurfDrawUnicodeChar))(self, edx, ch, type);
}

} // namespace

bool PaintCapInstall()
{
    HMODULE ms = GetModuleHandleA("vguimatsurface.dll");
    if (ms) {
        auto fn = (CreateInterfaceFn)GetProcAddress(ms, "CreateInterface");
        if (fn) g_surface = fn("VGUI_Surface031", nullptr);
    }
    if (!g_surface || !g.panel) {
        Log("paintcap: surface %p panel %p, not installed", g_surface, g.panel);
        return false;
    }
    if (!g_panelHook.Install(g.panel, 60) || !g_surfHook.Install(g_surface, 100)) {
        Log("paintcap: vtables too short (panel %d, surface %d)", g_panelHook.count, g_surfHook.count);
        return false;
    }
    g_panelHook.Set(kPanelPaintTraverse, (void *)&PaintTraverseHook);
    g_surfHook.Set(kSurfDrawFilledRect, (void *)&DrawFilledRectHook);
    g_surfHook.Set(kSurfDrawSetTextPos, (void *)&DrawSetTextPosHook);
    g_surfHook.Set(kSurfDrawSetTextFont, (void *)&DrawSetTextFontHook);
    g_surfHook.Set(kSurfDrawSetTextColorRGBA, (void *)&DrawSetTextColorRGBAHook);
    g_surfHook.Set(kSurfDrawSetTextColor, (void *)&DrawSetTextColorHook);
    g_surfHook.Set(kSurfDrawPrintText, (void *)&DrawPrintTextHook);
    g_surfHook.Set(kSurfDrawUnicodeChar, (void *)&DrawUnicodeCharHook);
    g_panelHook.Enable();
    g_surfHook.Enable();
    Log("paintcap: installed (panel vtable %d, surface vtable %d)", g_panelHook.count, g_surfHook.count);
    return true;
}

void PaintCapRemove()
{
    g_panelHook.Disable();
    g_surfHook.Disable();
}

void PaintCapNewFrame()
{
    g_frame++;
    if ((g_frame & 255) == 0) {
        double t = Now();
        for (auto it = g_paint.begin(); it != g_paint.end();) {
            if (t - it->second.time > 5.0)
                it = g_paint.erase(it);
            else
                ++it;
        }
    }
}

const PanelPaint *PaintOf(VPANEL p)
{
    auto it = g_paint.find(p);
    if (it == g_paint.end()) return nullptr;
    if (Now() - it->second.time > 0.5) return nullptr;
    return &it->second;
}

const char *FontName(unsigned font)
{
    if (!g_surface || !font) return "";
    const char *n = vcall<const char *, unsigned>(g_surface, kSurfGetFontName, font);
    return n ? n : "";
}

static bool IsSymbolFont(unsigned font)
{
    static std::unordered_map<unsigned, bool> cache;
    auto it = cache.find(font);
    if (it != cache.end()) return it->second;
    const char *n = FontName(font);
    bool sym = _stricmp(n, "Marlett") == 0 || strstr(n, "Webdings") || strstr(n, "Wingdings") || strstr(n, "Symbol");
    cache[font] = sym;
    return sym;
}

std::vector<Segment> Segments(VPANEL p, bool includeSymbols)
{
    std::vector<Segment> out;
    const PanelPaint *pp = PaintOf(p);
    if (!pp) return out;
    int lastX = 0, lastY = 0, lastLen = 0;
    unsigned lastFont = 0, lastGroup = 0;
    for (auto &r : pp->runs) {
        if (r.text.empty()) continue;
        bool sym = IsSymbolFont(r.font);
        if (sym && !includeSymbols) continue;
        bool join = false;
        if (!out.empty() && r.group == lastGroup && abs(r.y - lastY) <= 2 && r.x >= lastX) {
            // Same label paint on the same line: one segment unless there is a wide gap.
            const Segment &seg = out.back();
            int span = lastX - seg.x;
            int chars = (int)seg.text.size() - lastLen;
            double adv = chars > 0 ? double(span) / chars : 12.0;
            if (adv < 6) adv = 6;
            double limit = adv * 4.0 + double(lastLen > 1 ? adv * lastLen : 0);
            if (r.x - lastX <= limit) join = true;
        }
        if (join) {
            out.back().text += r.text;
        } else {
            out.push_back(Segment{r.x, r.y, sym, r.text});
        }
        lastX = r.x;
        lastY = r.y;
        lastLen = (int)r.text.size();
        lastFont = r.font;
        lastGroup = r.group;
    }
    // Trim and drop empties.
    std::vector<Segment> clean;
    for (auto &sg : out) {
        std::wstring t = sg.text;
        while (!t.empty() && iswspace(t.back())) t.pop_back();
        size_t a = 0;
        while (a < t.size() && iswspace(t[a])) a++;
        t = t.substr(a);
        if (t.empty()) continue;
        sg.text = t;
        clean.push_back(sg);
    }
    return clean;
}

std::wstring DrawnText(VPANEL p)
{
    std::wstring out;
    for (auto &sg : Segments(p)) {
        if (!out.empty()) out += L", ";
        out += sg.text;
    }
    return out;
}

} // namespace p2a
