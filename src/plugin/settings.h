#pragma once

namespace p2a {

// Mod settings, saved to settings.ini next to the DLL (plain "name=on/off" lines).
struct Settings {
    bool subtitles = true;     // spoken dialogue
    bool speakerNames = true;  // "GLaDOS: ..." prefix
    bool soundCaptions = true; // [Buzzer] and the like
    bool chapterTitles = true; // chapter titles and other on-screen game messages
    bool chamberSigns = true;  // chamber number and sign icons on arrival
    bool turnTone = true;      // blips while turning: pan and pitch show facing
    int turnToneVolume = 40;   // percent
    bool lookTone = true;      // a tone while looking up or down, higher the further up
    int lookToneVolume = 40;   // percent
    bool objectiveSound = true; // a pad that brightens as you near the current objective
    int objectiveVolume = 50;   // percent
    bool interactSound = true;  // a plucked bell beat on things to use
    int interactVolume = 45;    // percent
    bool doorSound = true;      // a soft "da da" on open doors
    int doorVolume = 30;        // percent
};
extern Settings settings;

void SettingsLoad();
void SettingsSave();

} // namespace p2a
