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
const Entry kEntries[] = {
    {"subtitles", &Settings::subtitles},
    {"speaker_names", &Settings::speakerNames},
    {"sound_captions", &Settings::soundCaptions},
    {"chapter_titles", &Settings::chapterTitles},
    {"chamber_signs", &Settings::chamberSigns},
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
    fclose(f);
}

} // namespace p2a
