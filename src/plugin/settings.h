#pragma once

namespace p2a {

// Mod settings, saved to settings.ini next to the DLL (plain "name=on/off" lines).
struct Settings {
    bool subtitles = true;     // spoken dialogue
    bool speakerNames = true;  // "GLaDOS: ..." prefix
    bool soundCaptions = true; // [Buzzer] and the like
    bool chapterTitles = true; // chapter titles and other on-screen game messages
    bool chamberSigns = true;  // chamber number and sign icons on arrival
};
extern Settings settings;

void SettingsLoad();
void SettingsSave();

} // namespace p2a
