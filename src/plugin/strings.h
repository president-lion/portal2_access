// Everything the mod itself says, in one place. Game text is read as the game shows it.
#pragma once

namespace p2a {
namespace str {

constexpr const char *Loaded = "Portal 2 Access loaded";
constexpr const char *LoadedNoMenus = "Portal 2 Access loaded, but menu reading could not start. Check p2a.log.";
constexpr const char *NothingToRead = "Nothing to read";
constexpr const char *PositionFmt = "%d of %d";      // item position in a menu
constexpr const char *PercentFmt = "%d percent";     // slider value
constexpr const char *Unavailable = "unavailable";   // disabled control
constexpr const char *Slider = "slider";
constexpr const char *Loading = "Loading";
constexpr const char *KeyEnter = "Enter";
constexpr const char *KeyEscape = "Escape";
constexpr const char *ConsoleOpen = "Console";
constexpr const char *PressNewKey = "Press the new key. Escape cancels";
constexpr const char *NoKey = "no key";

// Keyboard keys for footer buttons other than Enter (Btn0) and Escape (Btn1), per window.
struct FooterKey {
    const char *window;
    const char *button;
    const char *key;
};
constexpr FooterKey FooterKeys[] = {
    {"KeyBindings", "Btn2", "Enter"},
    {"KeyBindings", "Btn3", "Delete"},
};

// Titles for windows that don't draw one, by VGUI panel name.
struct WindowTitle {
    const char *panel;
    const char *title;
};
constexpr WindowTitle WindowTitles[] = {
    {"MainMenu", "Main menu"},
    {"InGameMainMenu", "Paused"},
    {"portal2_econ_ui", "Robot Enrichment"},
    {"LoadingProgress", "Loading"},
    {"SinglePlayer", "Single player"},
    {"Options", "Options"},
    {"Audio", "Audio"},
    {"Video", "Video"},
    {"AdvancedVideo", "Advanced video"},
    {"KeyboardMouse", "Keyboard and mouse"},
    {"KeyBindings", "Key bindings"},
    {"ControllerOptions", "Controller"},
    {"ExtrasDialog", "Extras"},
    {"NewGameDialog", "New game"},
    {"LoadGameDialog", "Load game"},
    {"SaveGameDialog", "Save game"},
    {"SaveLoadGameDialog", "Saved games"},
    {"Achievements", "Achievements"},
    {"GenericConfirmation", "Confirm"},
    {"GenericWaitScreen", "Please wait"},
    {"InGameChapterSelect", "Chapter select"},
    {"MoviePlayer", "Playing video. Escape skips"},
    {"CoopMode", "Co-op mode"},
};

} // namespace str
} // namespace p2a
