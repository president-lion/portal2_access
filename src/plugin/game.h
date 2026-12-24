#pragma once
#include "sdk.h"
#include <string>

namespace p2a {

// Engine and VGUI interfaces, resolved once at load.
struct Game {
    void *panel = nullptr;      // IPanel
    void *input = nullptr;      // IInput
    void *engineVGui = nullptr; // IEngineVGui
    void *engineClient = nullptr;
    void *kvSystem = nullptr; // IKeyValuesSystem
    void *memAlloc = nullptr; // IMemAlloc
    void *localize = nullptr; // ILocalize
    bool Init(CreateInterfaceFn engineFactory);
};
extern Game g;

// IPanel helpers. All take a VPANEL; 0 is safe and returns empty/false.
const char *PanelName(VPANEL p);
const char *PanelClass(VPANEL p);
bool PanelVisible(VPANEL p);
bool PanelEnabled(VPANEL p);
bool PanelKeyboard(VPANEL p);
int PanelChildCount(VPANEL p);
VPANEL PanelChild(VPANEL p, int i);
VPANEL PanelParent(VPANEL p);
bool PanelIsPopup(VPANEL p);
void PanelAbsPos(VPANEL p, int &x, int &y);
void PanelSize(VPANEL p, int &w, int &h);
// Visible all the way up to the root.
bool PanelReallyVisible(VPANEL p);
// Label / TextEntry text via RequestInfo("GetText"); empty when the panel has none.
std::wstring PanelText(VPANEL p);
// Sends a VGUI message with no arguments, such as "PressButton".
void PanelSendMessage(VPANEL p, const char *msg);
VPANEL RootPanel();
VPANEL GameUIPanel();
VPANEL FocusPanel();
VPANEL MouseOverPanel();
VPANEL ModalPanel();
bool GameUIVisible();
bool ConsoleVisible();
void ClientCmd(const char *cmd);

} // namespace p2a
