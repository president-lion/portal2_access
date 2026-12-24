// Menu reader. Follows VGUI keyboard focus through Portal 2's menus (BaseModUI and plain VGUI),
// announces windows, items, values and positions, and re-announces values when they change.
#include "menu.h"
#include "game.h"
#include "log.h"
#include "speech.h"
#include "paintcap.h"
#include "strings.h"
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <math.h>
#include <string>
#include <vector>

namespace p2a {

namespace {

VPANEL g_lastFocus = 0;
VPANEL g_lastWin = 0;
VPANEL g_pendingFocus = 0;
double g_pendingSince = 0;
std::string g_lastValue;
std::string g_lastBody;
double g_lastValueCheck = 0;
std::string g_lastTopSig;
double g_lastTopCheck = 0;
bool g_dumpOnTopChange = false;

std::string U8(const std::wstring &w) { return WideToUtf8(w.c_str()); }

bool ClassIs(VPANEL p, const char *cls) { return p && strcmp(PanelClass(p), cls) == 0; }

std::string Lower(std::string s)
{
    for (auto &c : s) c = (char)tolower((unsigned char)c);
    return s;
}

VPANEL FindChild(VPANEL parent, const char *name)
{
    int n = PanelChildCount(parent);
    for (int i = 0; i < n; i++) {
        VPANEL c = PanelChild(parent, i);
        if (strcmp(PanelName(c), name) == 0) return c;
    }
    return 0;
}

VPANEL FindDescendantByClass(VPANEL p, const char *cls, int depth = 0)
{
    if (!p || depth > 30) return 0;
    int n = PanelChildCount(p);
    for (int i = 0; i < n; i++) {
        VPANEL c = PanelChild(p, i);
        if (ClassIs(c, cls)) return c;
        VPANEL r = FindDescendantByClass(c, cls, depth + 1);
        if (r) return r;
    }
    return 0;
}

// The window a panel belongs to: a BaseModUI frame (child of CBaseModPanel), a popup, or a
// top-level panel under the GameUI root.
VPANEL WindowOf(VPANEL p)
{
    VPANEL gameui = GameUIPanel(), root = RootPanel();
    VPANEL cur = p;
    for (int guard = 0; cur && guard < 64; guard++) {
        VPANEL parent = PanelParent(cur);
        if (!parent || parent == gameui || parent == root) return cur;
        if (ClassIs(parent, "CBaseModPanel")) return cur;
        if (PanelIsPopup(cur) && !ClassIs(cur, "CBaseModPanel")) return cur;
        cur = parent;
    }
    return p;
}

std::string TableTitle(VPANEL w)
{
    const char *name = PanelName(w);
    for (auto &t : str::WindowTitles)
        if (strcmp(t.panel, name) == 0) return t.title;
    return std::string();
}

std::string WindowTitle(VPANEL w)
{
    auto segs = Segments(w);
    if (!segs.empty()) return U8(segs.front().text);
    std::string t = TableTitle(w);
    if (!t.empty()) return t;
    return PanelName(w);
}

std::string Join(const std::vector<std::string> &parts, const char *sep = ", ")
{
    std::string out;
    for (auto &p : parts) {
        if (p.empty()) continue;
        if (!out.empty()) {
            // Don't stack punctuation: "Exit?" + ". " becomes "Exit? ".
            char last = out.back();
            if ((last == '?' || last == '!' || last == '.' || last == ':') && (sep[0] == '.' || sep[0] == ','))
                out += " ";
            else
                out += sep;
        }
        out += p;
    }
    return out;
}

struct Placed {
    int y, x;
    std::string text;
    VPANEL panel;
};

// Every piece of text drawn inside p (and its visible children), in reading order.
void CollectText(VPANEL p, std::vector<Placed> &out, bool skipSelfSegments, int depth = 0)
{
    if (!p || depth > 40 || !PanelVisible(p)) return;
    int ax, ay;
    PanelAbsPos(p, ax, ay);
    if (!skipSelfSegments) {
        auto segs = Segments(p);
        if (!segs.empty()) {
            for (auto &s : segs) out.push_back(Placed{ay + s.y, ax + s.x, U8(s.text), p});
        } else if (PaintOf(p) == nullptr && (ClassIs(p, "Label") || ClassIs(p, "TextEntry"))) {
            // Visible labels that weren't painted this frame.
            std::string t = U8(PanelText(p));
            if (!t.empty()) out.push_back(Placed{ay, ax, t, p});
        }
    }
    int n = PanelChildCount(p);
    for (int i = 0; i < n; i++) CollectText(PanelChild(p, i), out, false, depth + 1);
}

std::string ReadingOrder(std::vector<Placed> v)
{
    std::stable_sort(v.begin(), v.end(), [](const Placed &a, const Placed &b) {
        if (abs(a.y - b.y) > 8) return a.y < b.y;
        return a.x < b.x;
    });
    std::string out;
    int lastY = -100000;
    VPANEL lastPanel = 0;
    std::string lastText;
    for (auto &p : v) {
        if (p.text.empty() || p.text == lastText) continue;
        if (!out.empty()) {
            char last = out.back();
            bool sameLine = abs(p.y - lastY) <= 8;
            // A wrapped paragraph: the next line of the same label starts in lower case.
            bool wrapped = !sameLine && p.panel == lastPanel && islower((unsigned char)p.text[0]);
            if (last == '-' || last == ':' || wrapped)
                out += " ";
            else if (last == '.' || last == '?' || last == '!')
                out += " ";
            else
                out += sameLine ? ", " : ". ";
        }
        out += p.text;
        lastY = p.y;
        lastPanel = p.panel;
        lastText = p.text;
    }
    return out;
}

std::string ItemLabel(VPANEL item)
{
    std::string t = U8(PanelText(item));
    auto segs = Segments(item);
    if (segs.empty()) return t;
    // Use the label text only if it is actually on screen (key list rows report a stale "< unset >").
    std::string lt = Lower(t);
    for (auto &s : segs)
        if (!t.empty() && Lower(U8(s.text)) == lt) return t;
    return U8(segs.front().text);
}

int SliderPercent(VPANEL slider)
{
    VPANEL bar = FindChild(slider, "PrgValue");
    if (!bar) bar = FindDescendantByClass(slider, "ContinuousProgressBar");
    const PanelPaint *pp = PaintOf(bar);
    if (!pp) return -1;
    int w, h;
    PanelSize(bar, w, h);
    if (w <= 0) return -1;
    // The background is drawn full width first and the filled part after it; no second rect means empty.
    int fill = 0;
    for (size_t i = 1; i < pp->rects.size(); i++) fill = std::max(fill, pp->rects[i].x1 - pp->rects[i].x0);
    int pct = (int)((fill * 100.0) / w + 0.5);
    return std::min(100, std::max(0, pct));
}

std::string ItemValue(VPANEL item)
{
    VPANEL parent = PanelParent(item);
    if (ClassIs(parent, "SliderControl")) {
        int pct = SliderPercent(parent);
        if (pct < 0) return std::string();
        char buf[64];
        _snprintf_s(buf, sizeof buf, _TRUNCATE, str::PercentFmt, pct);
        return buf;
    }
    std::string label = Lower(ItemLabel(item));
    std::vector<std::string> rest;
    bool labelSkipped = false;
    for (auto &s : Segments(item)) {
        std::string t = U8(s.text);
        if (!labelSkipped && Lower(t) == label) {
            labelSkipped = true;
            continue;
        }
        rest.push_back(t);
    }
    // Text drawn by child panels of the item (list rows with several labels).
    std::vector<Placed> kids;
    int n = PanelChildCount(item);
    for (int i = 0; i < n; i++) CollectText(PanelChild(item, i), kids, false);
    std::string k = ReadingOrder(kids);
    if (!k.empty() && Lower(k) != label) rest.push_back(k);
    return Join(rest);
}

void CollectItems(VPANEL p, const char *cls, std::vector<VPANEL> &out, int depth = 0)
{
    if (!p || depth > 30 || !PanelVisible(p)) return;
    int n = PanelChildCount(p);
    for (int i = 0; i < n; i++) {
        VPANEL c = PanelChild(p, i);
        if (!PanelVisible(c)) continue;
        if (strcmp(PanelClass(c), cls) == 0)
            out.push_back(c);
        else
            CollectItems(c, cls, out, depth + 1);
    }
}

struct ListTrack {
    VPANEL parent = 0;
    VPANEL lastItem = 0;
    int lastY = 0;
    int index = 0;
} g_track;

// Position in a scrolling GenericPanelList. Rows out of view are hidden and keep stale positions,
// so the index is tracked from move to move and clamped by what is visible.
void ListPosition(VPANEL parent, VPANEL item, int &index, int &count)
{
    std::vector<VPANEL> all, vis;
    int n = PanelChildCount(parent);
    for (int i = 0; i < n; i++) {
        VPANEL c = PanelChild(parent, i);
        if (strcmp(PanelClass(c), PanelClass(item)) != 0) continue;
        all.push_back(c);
        if (PanelVisible(c)) vis.push_back(c);
    }
    std::stable_sort(vis.begin(), vis.end(), [](VPANEL a, VPANEL b) {
        int ax, ay, bx, by;
        PanelAbsPos(a, ax, ay);
        PanelAbsPos(b, bx, by);
        return ay < by;
    });
    count = (int)all.size();
    int row = 0;
    for (int i = 0; i < (int)vis.size(); i++)
        if (vis[i] == item) row = i + 1;
    int x, y, w, h;
    PanelAbsPos(item, x, y);
    PanelSize(item, w, h);
    int idx;
    if (g_track.parent != parent || !g_track.index) {
        idx = row; // a list opens scrolled to the top
    } else if (item == g_track.lastItem) {
        idx = g_track.index;
    } else if (PanelVisible(g_track.lastItem) && h > 0) {
        int ly, lx;
        PanelAbsPos(g_track.lastItem, lx, ly);
        int steps = (int)floor((y - ly) / double(h) + 0.5);
        idx = g_track.index + steps;
    } else {
        // The previous row scrolled out: a wrap or a page jump.
        if (row == 1 && g_track.index == count) idx = 1;
        else if (row == (int)vis.size() && g_track.index == 1) idx = count;
        else idx = g_track.index + (row == 1 ? -(int)vis.size() : (int)vis.size());
    }
    int lo = row, hi = count - (int)vis.size() + row;
    if (row > 0) idx = std::max(lo, std::min(hi, idx));
    idx = std::max(1, std::min(count, idx));
    g_track.parent = parent;
    g_track.lastItem = item;
    g_track.lastY = y;
    g_track.index = idx;
    index = idx;
}

void Position(VPANEL win, VPANEL item, int &index, int &count)
{
    index = count = 0;
    std::vector<VPANEL> items;
    VPANEL parent = PanelParent(item);
    if (ClassIs(parent, "Panel_PassNavigationToParent") || ClassIs(PanelParent(parent), "GenericPanelList")) {
        ListPosition(parent, item, index, count);
        return;
    }
    CollectItems(win, PanelClass(item), items);
    std::stable_sort(items.begin(), items.end(), [](VPANEL a, VPANEL b) {
        int ax, ay, bx, by;
        PanelAbsPos(a, ax, ay);
        PanelAbsPos(b, bx, by);
        if (ay != by) return ay < by;
        return ax < bx;
    });
    count = (int)items.size();
    for (int i = 0; i < count; i++)
        if (items[i] == item) index = i + 1;
}

std::string g_lastSection;
std::string g_lastInfo;

VPANEL ListContainer(VPANEL item)
{
    VPANEL p = PanelParent(item);
    for (int i = 0; p && i < 4; i++, p = PanelParent(p))
        if (ClassIs(p, "GenericPanelList")) return p;
    return 0;
}

// Detail text a list window shows for the selected row (chapter name, save info), outside the list.
std::string InfoText(VPANEL win, VPANEL item)
{
    VPANEL list = ListContainer(item);
    if (!list) return std::string();
    std::vector<Placed> all;
    int n = PanelChildCount(win);
    for (int i = 0; i < n; i++) {
        VPANEL c = PanelChild(win, i);
        if (c == list || strcmp(PanelName(c), "LblTitle") == 0) continue;
        if (ClassIs(c, "BaseModHybridButton")) continue;
        CollectText(c, all, false);
    }
    return ReadingOrder(all);
}

// Header row above an item in a sectioned list (key bindings), if any.
std::string SectionOf(VPANEL item)
{
    VPANEL list = PanelParent(item);
    if (!ClassIs(list, "SectionedListPanel")) return std::string();
    int ix, iy;
    PanelAbsPos(item, ix, iy);
    VPANEL best = 0;
    int bestY = -100000;
    int n = PanelChildCount(list);
    for (int i = 0; i < n; i++) {
        VPANEL c = PanelChild(list, i);
        if (!ClassIs(c, "CSectionHeader")) continue;
        int x, y;
        PanelAbsPos(c, x, y);
        if (y <= iy && y > bestY) {
            bestY = y;
            best = c;
        }
    }
    if (!best) return std::string();
    auto segs = Segments(best);
    if (!segs.empty()) return U8(segs.front().text);
    std::string nm = PanelName(best);
    return nm;
}

std::string DescribeItem(VPANEL item, VPANEL win)
{
    std::vector<std::string> parts;
    if (strcmp(PanelName(item), "InlineEditPanel") == 0) return str::PressNewKey;
    std::string section = SectionOf(item);
    if (!section.empty() && section != g_lastSection) parts.push_back(section);
    g_lastSection = section;
    std::string label = ItemLabel(item);
    std::string value = ItemValue(item);
    if (label.empty() && value.empty()) {
        std::vector<Placed> all;
        CollectText(item, all, false);
        label = ReadingOrder(all);
    }
    g_lastInfo = InfoText(win, item);
    if (!g_lastInfo.empty() && Lower(g_lastInfo).find(Lower(label)) != std::string::npos) {
        label = g_lastInfo; // "Chapter 1 - The Courtesy Call" says more than "The Courtesy Call"
        g_lastInfo.clear();
    }
    parts.push_back(label);
    if (value.empty() && ClassIs(item, "CItemButton")) value = str::NoKey;
    parts.push_back(value);
    if (ClassIs(PanelParent(item), "SliderControl")) parts.push_back(str::Slider);
    if (!PanelEnabled(item)) parts.push_back(str::Unavailable);
    int idx, cnt;
    Position(win, item, idx, cnt);
    if (cnt > 1 && idx > 0) {
        char buf[64];
        _snprintf_s(buf, sizeof buf, _TRUNCATE, str::PositionFmt, idx, cnt);
        parts.push_back(buf);
    }
    parts.push_back(g_lastInfo);
    return Join(parts);
}

VPANEL FooterPanel()
{
    VPANEL gameui = GameUIPanel();
    int n = PanelChildCount(gameui);
    for (int i = 0; i < n; i++) {
        VPANEL c = PanelChild(gameui, i);
        if (ClassIs(c, "CBaseModPanel")) return FindChild(c, "FooterPanel");
    }
    return 0;
}

// The Robot Enrichment screen is mouse-driven: its BACK button can't get keyboard focus and the
// game ignores Escape there, so the mod presses that button on Escape.
VPANEL EconCloseButton(VPANEL win)
{
    if (!win || !ClassIs(win, "CPortal2EconUI")) return 0;
    VPANEL b = FindChild(win, "CloseButton");
    return b && PanelReallyVisible(b) && PanelEnabled(b) ? b : 0;
}

std::string FooterHints(VPANEL win = 0)
{
    if (VPANEL close = EconCloseButton(win)) {
        std::string t = U8(PanelText(close));
        return std::string(str::KeyEscape) + ": " + (t.empty() ? "BACK" : t);
    }
    VPANEL f = FooterPanel();
    if (!f || !PanelReallyVisible(f)) return std::string();
    std::vector<std::string> parts;
    int n = PanelChildCount(f);
    for (int i = 0; i < n; i++) {
        VPANEL b = PanelChild(f, i);
        if (!PanelVisible(b) || !ClassIs(b, "CFooterBitmapButton")) continue;
        std::string t = U8(PanelText(b));
        if (t.empty()) continue;
        const char *nm = PanelName(b);
        if (strcmp(nm, "Btn0") == 0)
            parts.push_back(std::string(str::KeyEnter) + ": " + t);
        else if (strcmp(nm, "Btn1") == 0)
            parts.push_back(std::string(str::KeyEscape) + ": " + t);
        else {
            const char *key = nullptr;
            for (auto &fk : str::FooterKeys)
                if (win && strcmp(fk.window, PanelName(win)) == 0 && strcmp(fk.button, nm) == 0) key = fk.key;
            parts.push_back(key ? std::string(key) + ": " + t : t);
        }
    }
    return Join(parts, ". ");
}

// Body text of a window that has no focusable item (confirmations, messages).
std::string WindowBody(VPANEL win)
{
    std::vector<Placed> all;
    CollectText(win, all, true);
    return ReadingOrder(all);
}

void Announce(VPANEL focus, VPANEL win, bool windowChanged)
{
    // The BaseModUI root takes focus for a moment while windows switch; it has nothing to say.
    if (ClassIs(focus, "CBaseModPanel")) return;
    std::string itemDesc;
    if (focus != win) itemDesc = DescribeItem(focus, win);
    if (windowChanged) {
        std::string title = WindowTitle(win);
        if (focus == win) {
            g_lastBody = WindowBody(win);
            Speak(Join({title, g_lastBody}, ". "));
            std::string hints = FooterHints(win);
            if (!hints.empty() && strcmp(PanelName(win), "LoadingProgress") != 0) SpeakQueued(hints);
        } else {
            Speak(title);
            SpeakQueued(itemDesc);
        }
    } else if (!itemDesc.empty()) {
        Speak(itemDesc);
    }
    char buf[1024];
    _snprintf_s(buf, sizeof buf, _TRUNCATE, "announce win=%s/%s focus=%s/%s changed=%d item=\"%s\"", PanelClass(win),
                PanelName(win), PanelClass(focus), PanelName(focus), (int)windowChanged, itemDesc.c_str());
    LogTo("menu.log", buf);
}

std::string TopSignature()
{
    std::string sig;
    VPANEL gameui = GameUIPanel();
    int n = PanelChildCount(gameui);
    for (int i = 0; i < n; i++) {
        VPANEL c = PanelChild(gameui, i);
        if (!PanelVisible(c)) continue;
        sig += PanelName(c);
        sig += "(";
        int m = PanelChildCount(c);
        for (int j = 0; j < m; j++) {
            VPANEL d = PanelChild(c, j);
            if (PanelVisible(d)) {
                sig += PanelName(d);
                sig += " ";
            }
        }
        sig += ");";
    }
    return sig;
}

void DumpRec(VPANEL p, int depth, VPANEL focus, std::string &out)
{
    if (depth > 40) return;
    bool vis = PanelVisible(p);
    if (!vis && depth > 1 && !ClassIs(PanelParent(p), "Panel_PassNavigationToParent")) return;
    int x, y, w, h;
    PanelAbsPos(p, x, y);
    PanelSize(p, w, h);
    std::string text = U8(PanelText(p));
    char line[1024];
    _snprintf_s(line, sizeof line, _TRUNCATE, "%*s%s \"%s\" %s%s%s%s @%d,%d %dx%d%s%s%s%s\n", depth * 2, "", PanelClass(p),
                PanelName(p), vis ? "" : "hidden ", PanelEnabled(p) ? "" : "disabled ", PanelKeyboard(p) ? "kb " : "",
                PanelIsPopup(p) ? "popup " : "", x, y, w, h, text.empty() ? "" : " text=\"", text.c_str(),
                text.empty() ? "" : "\"", p == focus ? " <FOCUS>" : "");
    out += line;
    if (const PanelPaint *pp = PaintOf(p)) {
        for (auto &sg : Segments(p, true)) {
            _snprintf_s(line, sizeof line, _TRUNCATE, "%*s  | draw @%d,%d%s \"%s\"\n", depth * 2, "", sg.x, sg.y,
                        sg.symbol ? " sym" : "", U8(sg.text).c_str());
            out += line;
        }
        if (pp->rects.size() <= 3)
            for (auto &r : pp->rects) {
                _snprintf_s(line, sizeof line, _TRUNCATE, "%*s  | rect %d,%d-%d,%d\n", depth * 2, "", r.x0, r.y0, r.x1,
                            r.y1);
                out += line;
            }
    }
    int n = PanelChildCount(p);
    for (int i = 0; i < n; i++) DumpRec(PanelChild(p, i), depth + 1, focus, out);
}

} // namespace

void MenuInit() { g_dumpOnTopChange = HasLaunchFlag("-p2a_test"); }

void MenuDump(const char *reason)
{
    std::string out;
    VPANEL focus = FocusPanel();
    char head[256];
    _snprintf_s(head, sizeof head, _TRUNCATE, "==== dump (%s) gameui=%d console=%d focus=%s/%s\n", reason,
                (int)GameUIVisible(), (int)ConsoleVisible(), PanelClass(focus), PanelName(focus));
    out += head;
    DumpRec(RootPanel(), 0, focus, out);
    LogTo("dump.log", out.c_str());
}

void MenuReadScreen()
{
    VPANEL focus = FocusPanel();
    VPANEL win = focus ? WindowOf(focus) : 0;
    std::vector<std::string> parts;
    if (win) {
        if (Segments(win).empty()) parts.push_back(TableTitle(win));
        std::vector<Placed> all;
        CollectText(win, all, false);
        parts.push_back(ReadingOrder(all));
        parts.push_back(FooterHints(win));
    }
    std::string s = Join(parts, ". ");
    Speak(s.empty() ? str::NothingToRead : s);
}

void MenuTick()
{
    double t = Now();
    VPANEL focus = FocusPanel();

    if (focus && focus != g_lastFocus && focus != g_pendingFocus) {
        g_pendingFocus = focus;
        g_pendingSince = t;
    }
    if (g_pendingFocus) {
        if (g_pendingFocus != focus) {
            g_pendingFocus = 0; // focus moved again before we spoke; the next tick picks it up
        } else {
            VPANEL win = WindowOf(focus);
            bool painted = PaintOf(focus) != nullptr && PaintOf(win) != nullptr;
            bool settled = t - g_pendingSince >= (ListContainer(focus) ? 0.15 : 0.06);
            if (settled && (painted || t - g_pendingSince > 0.3)) {
                bool winChanged = win != g_lastWin;
                Announce(focus, win, winChanged);
                g_lastFocus = focus;
                g_lastWin = win;
                g_lastValue = focus != win ? ItemValue(focus) : std::string();
                g_pendingFocus = 0;
            }
        }
    }

    // Value changes on the focused item (sliders, option spinners) and body text changes.
    if (focus && focus == g_lastFocus && t - g_lastValueCheck > 0.1) {
        g_lastValueCheck = t;
        if (focus != g_lastWin) {
            if (ListContainer(focus)) {
                // Detail text that changes after the row was announced; it must hold for 0.25 s,
                // because the details update a moment before focus moves on.
                static std::string candidate;
                static double candidateSince = 0;
                std::string info = InfoText(g_lastWin, focus);
                std::string label = ItemLabel(focus);
                if (info != candidate) {
                    candidate = info;
                    candidateSince = t;
                } else if (!info.empty() && info != g_lastInfo && t - candidateSince >= 0.25 &&
                           Lower(info).find(Lower(label)) == std::string::npos) {
                    g_lastInfo = info;
                    SpeakQueued(info);
                    LogTo("menu.log", ("info " + info).c_str());
                }
            }
            std::string v = ItemValue(focus);
            if (v != g_lastValue) {
                g_lastValue = v;
                if (v.empty() && ClassIs(focus, "CItemButton")) v = str::NoKey;
                if (!v.empty()) {
                    Speak(v);
                    LogTo("menu.log", ("value " + v).c_str());
                }
            }
        } else {
            std::string b = WindowBody(focus);
            if (!b.empty() && b != g_lastBody) {
                g_lastBody = b;
                Speak(b);
                LogTo("menu.log", ("body " + b).c_str());
            }
        }
    }

    if (g_dumpOnTopChange && t - g_lastTopCheck > 0.5) {
        g_lastTopCheck = t;
        std::string sig = TopSignature();
        if (sig != g_lastTopSig) {
            g_lastTopSig = sig;
            LogTo("menu.log", ("top " + sig).c_str());
            MenuDump("top changed");
        }
    }
}

bool MenuEscape()
{
    if (!GameUIVisible()) return false;
    VPANEL focus = FocusPanel();
    VPANEL win = focus ? WindowOf(focus) : 0;
    VPANEL close = EconCloseButton(win);
    if (!close) return false;
    Log("escape: pressing econ CloseButton");
    PanelSendMessage(close, "PressButton");
    return true;
}

} // namespace p2a
