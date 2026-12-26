#include "settings.h"
#include "log.h"
#include <stdio.h>
#include <string.h>
#include <string>

namespace p2a {

Settings settings;

namespace {
struct Entry {
    const char *name;
    bool Settings::*field;
};
struct IntEntry {
    const char *name;
    int Settings::*field;
    int lo, hi;
};
const IntEntry kInts[] = {
    {"turn_tone_volume", &Settings::turnToneVolume, 0, 100},
    {"look_tone_volume", &Settings::lookToneVolume, 0, 100},
    {"objective_volume", &Settings::objectiveVolume, 0, 100},
    {"interact_volume", &Settings::interactVolume, 0, 100},
    {"door_volume", &Settings::doorVolume, 0, 100},
    {"cube_volume", &Settings::cubeVolume, 0, 100},
    {"floor_button_volume", &Settings::floorButtonVolume, 0, 100},
    {"portal_volume", &Settings::portalVolume, 0, 100},
    {"wall_bump_volume", &Settings::wallBumpVolume, 0, 100},
    {"surface_scan_volume", &Settings::sonarVolume, 0, 100},
    {"surface_scan_speed", &Settings::sonarSpeed, 0, 100},
};
const Entry kEntries[] = {
    {"subtitles", &Settings::subtitles},
    {"speaker_names", &Settings::speakerNames},
    {"sound_captions", &Settings::soundCaptions},
    {"chapter_titles", &Settings::chapterTitles},
    {"chamber_signs", &Settings::chamberSigns},
    {"turn_tone", &Settings::turnTone},
    {"look_tone", &Settings::lookTone},
    {"objective_sound", &Settings::objectiveSound},
    {"interact_sound", &Settings::interactSound},
    {"door_sound", &Settings::doorSound},
    {"cube_sound", &Settings::cubeSound},
    {"floor_button_sound", &Settings::floorButtonSound},
    {"portal_sound", &Settings::portalSound},
    {"wall_bump", &Settings::wallBump},
    {"edge_stop", &Settings::edgeStop},
};
std::string Path() { return ModDir() + "settings.ini"; }
} // namespace

void SettingsLoad()
{
    FILE *f = fopen(Path().c_str(), "rb");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        std::string key = line, val = eq + 1;
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
        while (!val.empty() && (val.back() == '\r' || val.back() == '\n' || val.back() == ' ')) val.pop_back();
        size_t s = val.find_first_not_of(" \t");
        val = s == std::string::npos ? "" : val.substr(s);
        for (auto &e : kEntries)
            if (_stricmp(key.c_str(), e.name) == 0)
                settings.*e.field = _stricmp(val.c_str(), "off") != 0 && val != "0";
        for (auto &e : kInts)
            if (_stricmp(key.c_str(), e.name) == 0) {
                int v = atoi(val.c_str());
                settings.*e.field = v < e.lo ? e.lo : v > e.hi ? e.hi : v;
            }
    }
    fclose(f);
}

void SettingsSave()
{
    FILE *f = fopen(Path().c_str(), "wb");
    if (!f) {
        Log("settings: could not write %s", Path().c_str());
        return;
    }
    fputs("; Portal 2 Access settings. Ctrl+M in game changes these.\r\n", f);
    for (auto &e : kEntries) fprintf(f, "%s=%s\r\n", e.name, settings.*e.field ? "on" : "off");
    for (auto &e : kInts) fprintf(f, "%s=%d\r\n", e.name, settings.*e.field);
    fclose(f);
}

} // namespace p2a
