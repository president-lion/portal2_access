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

// Captions and signs.
constexpr const char *NoCaptions = "No captions yet";
constexpr const char *OldestCaption = "Oldest";
constexpr const char *NewestCaption = "Newest";
constexpr const char *ChamberFmt = "Chamber %d of %d"; // the sign at a test chamber entrance
constexpr const char *SignShows = "Sign shows";

// Sign icons (sp_lightboard_icons.txt ids), as a sighted player would describe them.
struct SignIcon {
    const char *id;
    const char *name;
};
constexpr SignIcon SignIcons[] = {
    {"cube_drop", "cube dispenser"},
    {"cube_button", "cube on button"},
    {"cube_bonk", "falling cube hazard"},
    {"drink_water", "do not drink the water"},
    {"goop", "toxic goo"},
    {"crushers", "crushers"},
    {"laser_cube", "laser redirection cube"},
    {"laser_power", "laser receiver"},
    {"turret", "turrets"},
    {"turret_burn", "laser hits turrets"},
    {"portal_fling", "portal fling"},
    {"portal_fling_2", "portal fling"},
    {"plate_fling", "aerial faith plate"},
    {"bridges", "light bridges"},
    {"bridge_block", "light bridge blocks"},
    {"grinders", "grinders"},
    {"tbeams", "excursion funnel"},
    {"tbeam_polarity", "funnel polarity"},
    {"paint_bounce", "repulsion gel"},
    {"paint_speed", "propulsion gel"},
    {"handoff", "handoff"},
    {"button_stand", "player on button"},
    {"danger_field", "danger field"},
};

// Mod settings menu (Ctrl+M).
constexpr const char *ModMenuTitle = "Mod settings";
constexpr const char *ModMenuClosed = "Mod settings closed";
constexpr const char *On = "on";
constexpr const char *Off = "off";
constexpr const char *SetSubtitles = "Subtitles";
constexpr const char *SetSpeakerNames = "Speaker names";
constexpr const char *SetSoundCaptions = "Sound captions";
constexpr const char *SetChapterTitles = "Chapter titles and screen messages";
constexpr const char *SetChamberSigns = "Chamber signs";
constexpr const char *SetTurnTone = "Turn tone";
constexpr const char *SetTurnToneVolume = "Turn tone volume";
constexpr const char *SetLookTone = "Look tone";
constexpr const char *SetLookToneVolume = "Look tone volume";
constexpr const char *SetObjective = "Objective sound";
constexpr const char *SetObjectiveVolume = "Objective sound volume";
constexpr const char *SetInteract = "Things to use sound";
constexpr const char *SetInteractVolume = "Things to use volume";
constexpr const char *SetDoor = "Open door sound";
constexpr const char *SetDoorVolume = "Open door volume";
constexpr const char *SetCube = "Cube sound";
constexpr const char *SetCubeVolume = "Cube volume";
constexpr const char *SetFloorButton = "Floor button sound";
constexpr const char *SetFloorButtonVolume = "Floor button volume";
constexpr const char *SetPortal = "Portal hum";
constexpr const char *SetPortalVolume = "Portal hum volume";
constexpr const char *SetWallBump = "Wall bump";
constexpr const char *SetWallBumpVolume = "Wall bump volume";
constexpr const char *SetEdgeStop = "Edge stop";
constexpr const char *SetSonarVolume = "Surface scan volume";
constexpr const char *SetSonarSpeed = "Surface scan speed";

// Facing and looking.
constexpr const char *LookLevel = "level";
constexpr const char *LookStraightUp = "straight up";
constexpr const char *LookStraightDown = "straight down";
constexpr const char *LookUpFmt = "up %d degrees";
constexpr const char *LookDownFmt = "down %d degrees";
constexpr const char *FacingFmt = "%s, %d degrees, looking %s"; // compass point, bearing, pitch
constexpr const char *Compass[8] = {"north", "north east", "east", "south east",
                                    "south", "south west", "west", "north west"};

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
