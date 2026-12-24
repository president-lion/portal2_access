// Minimal Source engine (Portal 2 branch) declarations the plugin needs.
// Vtable indices were checked against this build's binaries; see FINDINGS.md.
#pragma once
#include <windows.h>
#include <stdint.h>

typedef void *(*CreateInterfaceFn)(const char *name, int *returnCode);
typedef unsigned int VPANEL;

// Call a virtual function by index on a __thiscall interface (x86 MSVC).
// The __fastcall trick puts `obj` in ECX; EDX is an unused dummy.
template <typename R, typename... A>
inline R vcall(void *obj, int index, A... args)
{
    typedef R(__fastcall * Fn)(void *, void *, A...);
    Fn fn = (*reinterpret_cast<Fn **>(obj))[index];
    return fn(obj, nullptr, args...);
}

class IServerPluginCallbacks {
public:
    virtual bool Load(CreateInterfaceFn interfaceFactory, CreateInterfaceFn gameServerFactory) = 0;
    virtual void Unload() = 0;
    virtual void Pause() = 0;
    virtual void UnPause() = 0;
    virtual const char *GetPluginDescription() = 0;
    virtual void LevelInit(char const *pMapName) = 0;
    virtual void ServerActivate(void *pEdictList, int edictCount, int clientMax) = 0;
    virtual void GameFrame(bool simulating) = 0;
    virtual void LevelShutdown() = 0;
    virtual void ClientFullyConnect(void *pEdict) = 0;
    virtual void ClientActive(void *pEntity) = 0;
    virtual void ClientDisconnect(void *pEntity) = 0;
    virtual void ClientPutInServer(void *pEntity, char const *playername) = 0;
    virtual void SetCommandClient(int index) = 0;
    virtual void ClientSettingsChanged(void *pEdict) = 0;
    virtual int ClientConnect(bool *bAllowConnect, void *pEntity, const char *pszName, const char *pszAddress, char *reject, int maxrejectlen) = 0;
    virtual int ClientCommand(void *pEntity, const void *&args) = 0;
    virtual int NetworkIDValidated(const char *pszUserName, const char *pszNetworkID) = 0;
    virtual void OnQueryCvarValueFinished(int iCookie, void *pPlayerEntity, int eStatus, const char *pCvarName, const char *pCvarValue) = 0;
    virtual void OnEdictAllocated(void *edict) = 0;
    virtual void OnEdictFreed(const void *edict) = 0;
};

// vtable indices (Windows, this build)
namespace vt {
// IPanel ("VGUI_Panel009", vgui2.dll), verified by disassembly of VPanelWrapper
constexpr int Panel_GetPos = 3;
constexpr int Panel_GetSize = 5;
constexpr int Panel_GetAbsPos = 10;
constexpr int Panel_IsVisible = 15;
constexpr int Panel_GetChildCount = 17;
constexpr int Panel_GetChild = 18;
constexpr int Panel_GetParent = 20;
constexpr int Panel_HasParent = 23;
constexpr int Panel_IsPopup = 24;
constexpr int Panel_IsKeyBoardInputEnabled = 33;
constexpr int Panel_IsMouseInputEnabled = 34;
constexpr int Panel_GetName = 36;
constexpr int Panel_GetClassName = 37;
constexpr int Panel_SendMessage = 38;   // (VPANEL, KeyValues*, VPANEL from), delivered at once
constexpr int Panel_RequestInfo = 47;
constexpr int Panel_GetCurrentKeyFocus = 51;
constexpr int Panel_IsEnabled = 56;
constexpr int Panel_GetZPos = 9;
// IInput ("VGUI_Input005")
constexpr int Input_GetFocus = 4;
constexpr int Input_GetMouseOver = 6;
constexpr int Input_GetAppModalSurface = 19;
// IEngineVGui ("VEngineVGui001", engine.dll); Paint index from SAR
constexpr int EngineVGui_GetPanel = 1;
constexpr int EngineVGui_IsGameUIVisible = 2;
constexpr int EngineVGui_Paint = 14;
// IVEngineClient ("VEngineClient015"), from SAR
constexpr int EngineClient_GetScreenSize = 5;
constexpr int EngineClient_Con_IsVisible = 11;
// ExecuteClientCmd on this build: mov eax,[ebp+8]; push 0; push eax; call GetSlot (+9); push eax;
// call Cbuf_AddText (+0Fh); ...; call Cbuf_Execute. Read from the running game.
constexpr int EngineClient_GetViewAngles = 18; // (QAngle&) (SAR)
constexpr int EngineClient_SetViewAngles = 19;
constexpr int EngineClient_KeyLookupBinding = 21; // (const char *binding) -> key name, e.g. "UPARROW"
constexpr int EngineClient_ExecuteClientCmd = 104;
constexpr int EngineClient_IsActiveApp = 187;
// IKeyValuesSystem (vstdlib KeyValuesSystem())
constexpr int KVS_GetSymbolForString = 3;
constexpr int KVS_GetStringForSymbol = 4;
constexpr int KVS_GetSymbolForStringCaseSensitive = 9;
// IMemAlloc (tier0 g_pMemAlloc), Free(void*) verified: ret 4
constexpr int MemAlloc_Free = 5;
// ILocalize (localize.dll "Localize_001"): 8 IAppSystem slots, then AddFile 8, RemoveAll 9, Find 10.
constexpr int Localize_Find = 10;
} // namespace vt

enum VGuiPanel_t {
    PANEL_ROOT = 0,
    PANEL_GAMEUIDLL,
    PANEL_CLIENTDLL,
    PANEL_TOOLS,
    PANEL_INGAMESCREENS,
    PANEL_GAMEDLL,
    PANEL_CLIENTDLL_TOOLS,
    PANEL_GAMEUIBACKGROUND,
};

// tier1 KeyValues layout for this branch (32-bit). We build these ourselves and
// let the game fill them via IPanel::RequestInfo.
struct KeyValuesRaw {
    uint32_t keyName; // low 24 bits: case-insensitive symbol; high 8: case-sensitive part 1
    char *sValue;
    wchar_t *wsValue;
    union {
        int iValue;
        float flValue;
        void *pValue;
    };
    char dataType;
    char hasEscapes;
    uint16_t keyNameCaseSensitive2;
    KeyValuesRaw *peer;
    KeyValuesRaw *sub;
    KeyValuesRaw *chain;
    void *exprProc;
    uint32_t pad[4];
};
