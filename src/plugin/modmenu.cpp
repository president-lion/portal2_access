#include "modmenu.h"
#include "audio.h"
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
    bool Settings::*field;      // an on/off item, or
    int Settings::*value;       // a 0..100 percent item (Left/Right by 10)
};
const Item kItems[] = {
    {str::SetSubtitles, &Settings::subtitles, nullptr},
    {str::SetSpeakerNames, &Settings::speakerNames, nullptr},
    {str::SetSoundCaptions, &Settings::soundCaptions, nullptr},
    {str::SetChapterTitles, &Settings::chapterTitles, nullptr},
    {str::SetChamberSigns, &Settings::chamberSigns, nullptr},
    {str::SetTurnTone, &Settings::turnTone, nullptr},
    {str::SetTurnToneVolume, nullptr, &Settings::turnToneVolume},
    {str::SetLookTone, &Settings::lookTone, nullptr},
    {str::SetLookToneVolume, nullptr, &Settings::lookToneVolume},
    {str::SetObjective, &Settings::objectiveSound, nullptr},
    {str::SetObjectiveVolume, nullptr, &Settings::objectiveVolume},
    {str::SetInteract, &Settings::interactSound, nullptr},
    {str::SetInteractVolume, nullptr, &Settings::interactVolume},
    {str::SetDoor, &Settings::doorSound, nullptr},
    {str::SetDoorVolume, nullptr, &Settings::doorVolume},
    {str::SetCube, &Settings::cubeSound, nullptr},
    {str::SetCubeVolume, nullptr, &Settings::cubeVolume},
    {str::SetFloorButton, &Settings::floorButtonSound, nullptr},
    {str::SetFloorButtonVolume, nullptr, &Settings::floorButtonVolume},
    {str::SetPortal, &Settings::portalSound, nullptr},
    {str::SetPortalVolume, nullptr, &Settings::portalVolume},
    {str::SetWallBump, &Settings::wallBump, nullptr},
    {str::SetWallBumpVolume, nullptr, &Settings::wallBumpVolume},
    {str::SetEdgeStop, &Settings::edgeStop, nullptr},
    {str::SetSonarVolume, nullptr, &Settings::sonarVolume},
    {str::SetSonarSpeed, nullptr, &Settings::sonarSpeed},
};
const int kCount = sizeof kItems / sizeof kItems[0];

bool g_open = false;
int g_index = 0;

std::string ValueText(int i)
{
    if (kItems[i].field) return settings.*kItems[i].field ? str::On : str::Off;
    char buf[32];
    _snprintf_s(buf, _TRUNCATE, str::PercentFmt, settings.*kItems[i].value);
    return buf;
}

std::string Describe(int i)
{
    char pos[32];
    _snprintf_s(pos, _TRUNCATE, str::PositionFmt, i + 1, kCount);
    return std::string(kItems[i].label) + ", " + ValueText(i) + ", " + pos;
}

void Adjust(int dir)
{
    int &v = settings.*kItems[g_index].value;
    int nv = v + dir * 10;
    nv = nv < 0 ? 0 : nv > 100 ? 100 : nv;
    if (nv == v) {
        Speak(ValueText(g_index));
        return;
    }
    v = nv;
    SettingsSave();
    Speak(ValueText(g_index));
    static Sound *preview = SoundLoad("turn", SoundSynthBlip);
    Play(preview, v / 100.0f, 0, 1);
}

void Toggle()
{
    if (!kItems[g_index].field) return;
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
        if (!repeat) Toggle();
        break;
    case VK_LEFT:
    case VK_RIGHT:
        if (kItems[g_index].value)
            Adjust(vk == VK_LEFT ? -1 : 1);
        else if (!repeat)
            Toggle();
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
