# Findings

Everything learned about Portal 2's engine for this mod. Build: PatchVersion 2.0.0.1, engine.dll linked
2025-01-17, all modules x86.

## Loading

- `portal2\addons\portal2_access.vdf` with `"file" "addons/portal2_access/portal2_access"` loads the plugin
  at startup, before the main menu. Answering `ISERVERPLUGINCALLBACKS002` is enough (as SAR does).
- The plugin's `Load` runs on the main thread. Prism is loaded with `LoadLibraryEx(...,
  LOAD_WITH_ALTERED_SEARCH_PATH)` from the plugin folder, never in DllMain.

## Interfaces (CreateInterface names on this build)

| Interface | Module | Name |
| --- | --- | --- |
| IPanel | vgui2.dll | VGUI_Panel009 |
| IInput | vgui2.dll | VGUI_Input005 |
| ISurface | vguimatsurface.dll | VGUI_Surface031 |
| IEngineVGui | engine.dll | VEngineVGui001 |
| IVEngineClient | engine.dll | VEngineClient015 |
| KeyValuesSystem() | vstdlib.dll export | |
| g_pMemAlloc | tier0.dll export | |

## Vtable indices (Windows)

IPanel (VPanelWrapper, 67 entries), checked by disassembling the vtable: 0 dtor, 3 GetPos, 5 GetSize,
9 GetZPos, 10 GetAbsPos, 15 IsVisible, 17 GetChildCount, 18 GetChild, 20 GetParent, 23 HasParent,
24 IsPopup, 33 IsKeyBoardInputEnabled, 36 GetName, 37 GetClassName, 38 SendMessage, 41 PaintTraverse, 47 RequestInfo,
55 GetPanel, 56 IsEnabled. Matches the AlliedModders hl2sdk `portal2` branch header.

IInput: 4 GetFocus, 6 GetMouseOver, 19 GetAppModalSurface (header order; GetFocus confirmed in game).

ISurface (CMatSystemSurface, 176 entries), read from the running game's vtable and disassembled:
15 DrawFilledRect, 22 DrawSetTextFont, 23 DrawSetTextColor(Color), 24 DrawSetTextColor(r,g,b,a),
25 DrawSetTextPos, 26 DrawGetTextPos, 27 DrawPrintText, 28 DrawUnicodeChar, 29 DrawFlushText,
132 GetFontName (from SAR). The hl2sdk header drifts from the binary before index 22; don't trust it there.

IEngineVGui: 1 GetPanel, 2 IsGameUIVisible, 14 Paint (SAR). Paint is hooked: it runs every frame on the
main thread, in menus and in game, so the mod's tick lives there.

IVEngineClient: 11 Con_IsVisible, 104 ExecuteClientCmd (SAR).

IKeyValuesSystem: 3 GetSymbolForString, 4 GetStringForSymbol, 9 GetSymbolForStringCaseSensitive.
IMemAlloc: 5 Free(void*) (verified: `ret 4`; index 4 is the debug Free with `ret 0Ch`).

## Reading text

- `IPanel::RequestInfo(vpanel, kv)` with a KeyValues named "GetText" makes a vgui Label fill a "text"
  subkey with its wide text. The KeyValues is built by hand (layout in `sdk.h`); the name needs both the
  case-insensitive and case-sensitive symbols. The game allocates the wide string with its allocator, so
  it is freed through `g_pMemAlloc->Free`.
- Hybrid buttons answer GetText with their label. Key-binding rows (CItemButton) answer "< unset >" and
  draw the real text, so a label is only trusted when it is also drawn.
- Values are not labels: option choices, the slider fill and window titles are drawn directly. The mod
  hooks IPanel::PaintTraverse (to know which panel is painting) and the ISurface text and rectangle calls,
  and keeps what each panel drew in its last paint.
- Labels draw one character per DrawSetTextPos call. Each label paint starts with DrawSetTextFont and
  DrawSetTextColor, so runs are grouped by those calls; within a group, characters on one line join.
  Without the grouping, "Use Item (Buttons, Machines, ...)" ran into its key column "E".
- Marlett is used for arrows and marks ("3", "4", "u", "t"); runs in symbol fonts are dropped from speech.
- Sliders (SliderControl) draw their bar in the child "PrgValue": first rect is the full-width
  background, the second is the fill. Fill width / panel width = value (checked: 165/195 after three
  0.05 steps down from 1.0).

## BaseModUI structure

- Windows are children of `CBaseModPanel` (under the GameUI root). Each draws its title at about (15,13)
  in its own paint ("AUDIO", "LOAD GAME"); MainMenu and InGameMainMenu draw none.
- The footer (`FooterPanel`) holds CFooterBitmapButton Btn0..Btn4. Btn0 is Enter, Btn1 is Escape. In
  KeyBindings, Btn2 (Edit key) is Enter and Btn3 (Clear key) is Delete (both tried in game).
- GenericConfirmation and GenericWaitScreen take focus on the window itself; the message is in LblMessage.
- Lists (GenericPanelList) hide rows that are out of view, and hidden rows keep stale positions, and the
  focused row is moved to the end of the child list. The row index is tracked from move to move and
  clamped by what is visible.
- Detail panels next to lists (SaveGameInfo, ChapterText, InfoText) update a frame or two after focus
  moves, so list announcements wait 0.15 s and later detail changes must hold for 0.25 s.
- Dropdowns cycle with Left, Right and Enter; there is no flyout on PC.
- When the game window loses activation, focus drops to 0 and comes back; the reader ignores 0.
- Video and Advanced Video (client.dll OnKeyCodePressed, vtable slot 93): controller A or Y applies the
  changes and closes, B (Escape) asks to discard them, X resets to defaults. Enter is taken by the focused
  setting, so on the keyboard the apply is only the footer button.
- Key codes in BaseModUI handlers: 0x72 KEY_XBUTTON_A, 0x73 B, 0x74 X, 0x75 Y. The frame's
  OnKeyCodeTyped turns Enter and Space into A and Escape into B.

## Robot Enrichment (econ UI)

- `CPortal2EconUI` ("portal2_econ_ui", resource/ui/econui.res) is a mouse UI outside BaseModUI. Without
  a Steam connection, keyboard focus sits on NoSteamBackgroundImage, the game ignores Escape, and the
  CExButtons (StoreButton, BackpackButton, CloseButton "BACK") can't be reached with keys.
- The mod presses CloseButton on Escape by sending it the vgui message "PressButton" through
  IPanel::SendMessage (hand-built KeyValues, delivered at once). Tested: back to the main menu.

## Testing without disturbing the player

- `tools\hdrun.exe` starts the game on a separate, invisible desktop: no focus change, nothing on screen.
  The launcher must keep its desktop handle until the game window exists, or Windows destroys the desktop
  and the game exits with code 0.
- D3D9 cannot start there (VendorID 0, quiet exit); `-vulkan` works. `-nosound` keeps it silent.
- Window calls from another desktop fail quietly (garbage class names): hdrun switches its own thread to
  the test desktop first.
- Keys are posted to the game window (`Valve001`) with PostMessage and reach the menus without activation.
- `-p2a_test` makes the plugin read commands from `logs\test_in.txt` (dump, screen, cmd ...).
  `-p2a_nospeech` keeps Prism from speaking; every line still goes to speech.log.
- `tools\run_test.sh` rebuilds the test copy's plugin and restarts the game; `tools\t.sh` sends keys.
