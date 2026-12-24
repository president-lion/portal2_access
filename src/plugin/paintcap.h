#pragma once
#include "sdk.h"
#include <string>
#include <vector>

namespace p2a {

// Captures what each VGUI panel draws: text runs and filled rectangles.
// Hooks IPanel::PaintTraverse (to know which panel is painting) and the
// ISurface text/rect calls. All on the main thread.
struct TextRun {
    int x, y; // panel-local start position given by DrawSetTextPos
    unsigned font;
    unsigned group; // bumps on every DrawSetTextFont/Color call: one label paint = one group
    std::wstring text;
};
// Runs merged into words/phrases: per-character draws on one line become one segment.
struct Segment {
    int x, y;
    bool symbol; // drawn in a symbol font (Marlett arrows, check marks)
    std::wstring text;
};
struct RectDraw {
    int x0, y0, x1, y1;
};
struct PanelPaint {
    unsigned frame = 0;
    double time = 0;
    std::vector<TextRun> runs;
    std::vector<RectDraw> rects;
};

bool PaintCapInstall();
void PaintCapRemove();
// Called at the start of every engine VGUI paint pass.
void PaintCapNewFrame();
// What the panel drew in its most recent paint (null if not painted in the last half second).
const PanelPaint *PaintOf(VPANEL p);
std::vector<Segment> Segments(VPANEL p, bool includeSymbols = false);
// Segments joined with ", ", in drawing order, symbols left out. Empty if nothing drawn.
std::wstring DrawnText(VPANEL p);
const char *FontName(unsigned font);

} // namespace p2a
