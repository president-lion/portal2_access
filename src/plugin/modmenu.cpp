#include "modmenu.h"
#include "captions.h"
#include "log.h"
#include "settings.h"
#include "speech.h"
#include "strings.h"
#include <windows.h>
#include <stdio.h>
#include <string>

namespace p2a {

namespace {

struct Item {
    const char *label;
    bool Settings::*field;
};
const Item kItems[] = {
    {str::SetSubtitles, &Settings::subtitles},
    {str::SetSpeakerNames, &Settings::speakerNames},
    {str::SetSoundCaptions, &Settings::soundCaptions},
    {str::SetChapterTitles, &Settings::chapterTitles},
    {str::SetChamberSigns, &Settings::chamberSigns},
};
const int kCount = sizeof kItems / sizeof kItems[0];

bool g_open = false;
int g_index = 0;

std::string Describe(int i)
{
    char pos[32];
    _snprintf_s(pos, _TRUNCATE, str::PositionFmt, i + 1, kCount);
    return std::string(kItems[i].label) + ", " + (settings.*kItems[i].field ? str::On : str::Off) + ", " + pos;
}

void Toggle()
{
    bool &v = settings.*kItems[g_index].field;
    v = !v;
    SettingsSave();
    CaptionsApplyCvars();
    Log("modmenu: %s = %d", kItems[g_index].label, (int)v);
    Speak(v ? str::On : str::Off);
}

} // namespace

bool ModMenuIsOpen() { return g_open; }

void ModMenuToggle()
{
    g_open = !g_open;
    Log("modmenu: %s", g_open ? "open" : "closed");
    if (g_open)
        Speak(std::string(str::ModMenuTitle) + ". " + Describe(g_index));
    else
        Speak(str::ModMenuClosed);
}

void ModMenuKey(int vk, bool shift, bool repeat)
{
    switch (vk) {
    case VK_UP:
        g_index = (g_index + kCount - 1) % kCount;
        Speak(Describe(g_index));
        break;
    case VK_DOWN:
        g_index = (g_index + 1) % kCount;
        Speak(Describe(g_index));
        break;
    case VK_HOME:
        g_index = 0;
        Speak(Describe(g_index));
        break;
    case VK_END:
        g_index = kCount - 1;
        Speak(Describe(g_index));
        break;
    case VK_RETURN:
    case VK_SPACE:
    case VK_LEFT:
    case VK_RIGHT:
        if (!repeat) Toggle();
        break;
    case VK_ESCAPE:
        if (!repeat) ModMenuToggle();
        break;
    case VK_F3:
        if (!repeat) RepeatLast();
        break;
    case VK_TAB:
        g_index = shift ? (g_index + kCount - 1) % kCount : (g_index + 1) % kCount;
        Speak(Describe(g_index));
        break;
    default:
        break;
    }
}

} // namespace p2a
