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

IVEngineClient: 11 Con_IsVisible, 104 ExecuteClientCmd (SAR). ExecuteClientCmd runs the command at once;
called from inside the Paint hook, a `load` or `map` started there stopped the frame loop for good (paint
and GameFrame both stopped; the game alone survived the same load). The mod now queues commands with
Cbuf_AddText(slot, text, 0), read from ExecuteClientCmd's body: call GetSlot at +9, call Cbuf_AddText at
+0Fh. (SAR's +74 into ClientCmd is for another build; here ClientCmd calls it at +2Dh.)

ILocalize ("Localize_001", localize.dll): Find is index 10 (after 8 IAppSystem slots, AddFile, RemoveAll).
Its tables are empty when the plugin loads and filled by the time a map runs.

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

## Captions and on-screen messages (client.dll, found by byte pattern, inline-hooked)

- `CHudCloseCaption::_ProcessCaption(const wchar_t *caption, float duration, bool fromplayer, bool
  direct)`, thiscall, `ret 10h`, starts `55 8B EC B8 C8 53 00 00 E8`. Every caption reaches it with its
  final text and tags. It returns early unless `closecaption` is on (or direct), and drops `<sfx>` lines
  when `cc_subtitles` is on; the hook runs before both checks. Upstream callers still need
  `closecaption 1`, so the mod sets it (and `cc_subtitles 0` for sound captions).
- Dialogue lives in `resource/subtitles_english.txt` (2,751 lines, "Name: text", `<clr:>` tags); sound
  captions in `closecaption_english.txt` (268, all `<sfx>`, some `<norepeat:N>` and `<len:N>`). The mod
  does `<norepeat>` itself since it hooks before the game's own check.
- Captions fire on the hidden test desktop with `-nosound`, and from `cc_emit <token>`.
- `CHudMessage::MessageAdd(const char *name)`, thiscall, `ret 4`, starts `55 8B EC 51 A1 ? ? ? ? F3 0F 10
  40 0C`. HudText (env_message), HudMsg (game_text) and GameTitle all call it. It calls TextMessageGet at
  +20h; the returned client_textmessage_t has pMessage at +2Ch (font +24h, name +28h). game_text text is
  a localization token ("#portal2_Chapter2_Title" = "CHAPTER 2").
- Chapter titles: `scripts/vscripts/transitions/sp_transition_list.nut` CHAPTER_TITLES sets
  `@chapter_title_text` / `@chapter_subtitle_text` (game_text) and fires them; chapter 1 and 9 only when
  triggered, the rest on spawn.
- Chamber signs: vgui_screen "sp_progress_sign"; the client draws it from
  `scripts/vscripts/transitions/sp_lightboard_icons.txt` (per map: level_number, total_levels, icons
  with 0/1). The mod reads that file and speaks it 1.5 s after ClientActive (new map, level change or
  loaded save). The sign in the map itself turns on later (trigger), so this can come a little early.

## View angles and sound

- IVEngineClient 18 GetViewAngles(QAngle&), 19 SetViewAngles(QAngle&) (SAR); pitch is negative looking
  up, clamped at 89. Yaw 90 is +Y, called north.
- sp_a1_intro1's "look up at the ceiling" is an ai_script_conditions (`stare_at_ceiling_aisc`): enabled
  when the "[BUZZER]" scene ends, satisfied when `look_at_ceiling_target` (about 1,580 units above, nearly
  straight up) is inside a 110 degree true cone of the view for 0.25 s.
- Mod sounds go through a small waveOut mixer (44.1 kHz stereo, 4 x 512 frames), never opened in silent
  test runs; each blip is logged to nav.log instead.

## Live synth cues (cuesynth.dll)
- `src/cuesynth` is a Rust cdylib over CalmSynth's engine and patchfile crates (GPL-3.0-only), x86,
  cdecl: cs_open(patch text, rate, err, len), cs_close, cs_note_on/off, cs_macro, cs_bend, cs_process
  (replaces L/R), cs_idle, cs_sounding. Control calls are queued under a mutex and applied at sample 0
  of the next cs_process, which runs on the mixer thread.
- `calmsynth` beside Cargo.toml is a junction to a checkout (gitignored). The engine assumes a 64-bit
  usize in wavetable.rs (`(seed as usize) << 32`); `x86.patch` is the fix applied to the checkout in
  build\calmsynth-x86. On x86 the oscillator's own seed no longer reaches the random phase's upper bits.
- Build: `cargo build --release` in src/cuesynth (.cargo/config.toml targets i686 and puts the output in
  build\cuesynth-target). About 4 minutes from clean with -j 2. The DLL is 15 MB (all Airwindows).
- tools/cuetest.c times it: first cs_open about 185 ms (one-time engine set-up), later patches 2 ms; a
  512-frame block of these patches renders in 0.05 ms (11.6 ms of audio), worst 0.15 ms.
- cs_process glides bend and macros toward what was set (one-pole, 30 ms, a value every 16
  samples); without it the look tone stepped audibly when looking with the arrow keys.
- Cue patches use a 12 semitone bend range: the mod sets pitch with cs_bend(semitones / 12). The look
  tone holds A4 while the view pitch changes, bend = -pitch / 89; off 0.15 s after it stops moving.
- With -p2a_nospeech/-p2a_nosound the mixer runs on a thread with no device and logs "mix peak" to
  nav.log, so tests can see that sound was made.

## Server entities (ents.cpp)
- VSERVERTOOLS001 (server.dll) vtable[1] GetIServerEntity; the dword at +61 in its body is the address
  of the CEntInfo array (gEntList + 4), 0x2000 slots of 24 bytes (SAR's m_EntPtrArray). Handles:
  index = h & 0xFFFF, serial = h >> 16.
- Fields by name from the data description map: CBaseEntity vtable[11] GetDataDescMap (SAR
  S_GetDataDescMap). typedescription_t is 60 bytes on Windows. Used: m_iClassname, m_iName,
  m_target, m_vecAbsOrigin, m_vecViewOffset; ai_script_conditions m_fDisabled, m_hTarget,
  m_flPlayerTargetProximity, m_flPlayerTargetFOV. The player is slot 1, classname "player".
- Single player runs the server on the main thread, so reading from the Paint tick is safe.
- ai_script_conditions with a player-target test is how the opening exercises wait: sp_a1_intro1
  stare_at_ceiling_aisc / stare_at_floor_aisc (FOV 110 true cone, 0.25 s) and stare_at_art_aisc
  (within 140 units of stare_at_art_target at -8532 1649 96, FOV 60, 0.5 s). Scene OnCompletion
  outputs enable them; each kills itself in OnConditionsSatisfied.
- Objective pad (objective.cpp): the first enabled one with a target. Closeness runs from 8x the
  required proximity (at least 1000 units) down to it; FOV-only checks use 1 - angle off / 180.
  Macro 1 = closeness (filter); notes F3 C4 G4 Bb4 C5 come in at 0, .25, .5, .72, .92 (.04 hysteresis).
- Done = the followed condition's slot no longer holds it (a Disable only silences the pad). Then G4
  and Bb4 are let go, A3 F4 A4 come in over the shared F3 C4 C5, filter fully open, and
  sounds\bell.calmsynth strums F4 A4 C5 F5 A5 C6 70 ms apart; held 1.8 s, released (pad release 0.8 s).
  Logged to scan.log.
- Traces (trace.cpp): EngineTraceServer004 from engine.dll, TraceRay at vtable 5 (SAR's offset),
  called __fastcall with a Ray_t of four 16-byte aligned vectors, a filter object whose vtable is
  ShouldHitEntity, GetTraceType. Box traces set extents and isRay false. Heard(): a thing is heard when
  a MASK_VISIBLE line from the eye reaches it (or stops within 40 units: portals on walls).
- Surface scan (sonar.cpp): TraceLine with MASK_SHOT_PORTAL (solid, moveable, window, monster;
  grates let portal shots through). Portalable = hit entity is the world (slot 0), surface flags
  lack SURF_NOPORTAL 0x20 and SURF_SKY 0x4, contents lack CONTENTS_WINDOW. CGameTrace surface flags
  at csurface_t+6. Checked on sp_a1_intro4 by firing the gun along scan directions: plain gave no
  portal, portalable gave one. F is bound to +mouse_menu by default (co-op only); the mod reads the
  key, the bind still runs.
- Tutorial portal spots (objective.cpp TutorialActive, maps sp_a1_intro3..6): info_placement_helper
  origins while no player portal sits within 80; else a fixed open orange portal you cannot walk
  into + gun without m_bCanFirePortal2 -> nearest portalable wall (sweep from the eye, pitch -15..40)
  whose hit is 45..75 above the floor in front of it, reached by a floor walk (steps of 24, drops
  fine, climbs over 18 not). sp_a1_intro3: the pit floor is about 113 below the gun platform; the
  fixed orange (portal_orange_2) opens onto a ledge at -256; walking on after coming out drops you
  back in. Test aid: inbox "spots" logs every portalable spot in sight to logs\spots.log.
- Walking into a portal on a leaning pit wall (sp_a1_intro3, portal pitch -12.5): the player stops
  34 out and needs a jump; at pitch -10 on another part of the wall walking in works. A box trace
  stops 33.5 out at both, so it cannot tell: things.cpp marks a portal "needs a jump" after 0.3 s of
  pushing forward on its line at under 40 u/s. Ledges: a line trace down misses narrow ledges the
  player still stands on; use a 32 unit box (bump.cpp FloorAt). sp_a1_intro3 orange_2 opens onto a
  ledge from y 2296 to about 2150 at z -256; walking out at 175 u/s you are off it in 0.8 s.
  Test aid: inbox "track N" logs position, velocity and yaw every tick to logs\track.log.
- Map audit (2026-12-24, research/audit, gitignored): per-map routes, mechanics, gaps for all 63 SP
  maps. Act 4 departure elevators start from an unnamed trigger_multiple over the teleport (no
  trigger_once). Most maps have arrival and departure source_elevator_door_open_trigger: use the
  one nearest the departure teleport. Negative ai_script_conditions FOV = player must NOT look.
  Cube types in game: a3 cubes read m_nCubeType 4 (antique). Route data: src/plugin/route_data.h
  (229 steps, 28 maps); a step ends when its "*N" model entity is gone or, ROUTE_BOX, stood in.
- Portal shots (portalshot.cpp): a rising IN_ATTACK (1) / IN_ATTACK2 (2048) in player m_nButtons
  with weapon_portalgun m_bCanFirePortal1/2; the gun places the portal in the same frame as the
  shot, so compare against the previous tick's snapshot. A prop_portal's origin is the middle of
  its hole; m_vecMins/Maxs are in its own space and their middle sits 32 units off (EntCentre put
  the xylophone beside the hole on a 45 degree wall). Walking in: the player is a 32 unit AABB
  that does not turn, the hole 64 wide, so the room either side of the middle line is
  32 - 16(|nx|+|ny|): 16 on a square wall, 9.4 at 45 degrees. Player portals: prop_portal with
  m_hFiredByPlayer = the player; the entity is made on the first shot, so rescan every tick.
  Checked on sp_a1_intro4: plain walls report no portal, portalable walls the placement.
- Wall bump (bump.cpp): player m_nButtons (IN_FORWARD 8, IN_BACK 16, IN_MOVELEFT 512,
  IN_MOVERIGHT 1024) gives the push direction; a 31x31x32 box at origin+38 swept 6 units that way
  hitting a surface with |normal.z| < 0.7, while m_vecAbsVelocity along it is under 60.
- Heard(): MASK_SOLID (walls, glass, grates) for everything but portals, MASK_VISIBLE for portals.
- Portal facing: m_angAbsRotation; forward z > 0.7 is a floor portal, |z| < 0.5 a wall portal.
- Portal reachable (things.cpp): m_hLinkedPortal's m_bActivated, and a MASK_PLAYERSOLID line from
  the eye that reaches the portal (or stops within 40 units of it). Cube pickup: m_bPickupDisabled.
- Way on (objective.cpp WayActive): doors = all prop_testchamber_door, passed when the feet come
  within 56 flat and 120 up/down of the centre; in sight = Heard() with MASK_SOLID. Portal gun =
  prop_dynamic whose m_ModelName contains prop_portalgun, while player m_hActiveWeapon is empty.
  Doors in sight beat the gun (sp_a1_intro3 shows the gun through the floor from door_0).
- Exit door goal: the prop_testchamber_door nearest the elevator teleport (within 1500), pointed at
  while the opener trigger exists and the player is within 1500 flat and 600 up/down of it.
- Exit elevator (objective.cpp): trigger_teleport "*elevator_1_player_teleport" (37 sp maps); the
  step-in trigger_once is the one centred over it; armed once the trigger_once
  "*source_elevator_door_open_trigger" (at the exit grill) is gone. Noclip does not touch triggers;
  fire @exit_door-door_open_relay to get through a chamber door in a test.
- Things (things.cpp): prop_weighted_cube m_nCubeType 0 = regular; player m_hAttachedObject = the
  held object (handle). prop_floor_button pressed when m_nSequence == m_DownSequence (up 1, down 3
  on button_1-button). prop_portal m_bActivated = open, m_bIsPortal2 = orange. Test: ent_fire
  portal_blue_1 setactivatedstate 1; ent_fire button_1-button pressin.
- tools/run_test.sh refuses to start while a portal2.exe without -p2a_test runs (player_game_running.ps1).
- Scripted goals (objective.cpp kGoals): story steps with only dialogue. sp_a1_intro1 after the
  container ride: armed by the scene openingwallhitthree01 ("I'll meet you up ahead", scene 359 from
  exit_wall_break_case), pad aimed at -1232 4400 2800, done when the trigger_once with m_ModelName
  "*4" (it calls sp_a1_intro_good_luck) is used up. Scenes are watched every tick, so a goal arms even
  while another objective plays. Test: ent_fire @glados runscriptcode "sp_a1_intro_cognitive_gauntlet()".
- Test: sv_cheats 1, ent_fire <aisc> enable / kill, noclip, setpos, setang (inbox "cmd").

## Markers (markers.cpp) and the fields behind them
- `fields <classname>` in the test inbox writes the data map, with values, of up to three entities
  to logs\fields.log.
- prop_button / prop_under_button (CPropButton): m_bLocked, m_flDelayBeforeReset, m_flGoalTime,
  m_hActivator. func_button (CBaseButton): m_bLocked, m_spawnflags & 1024 = use activates.
  npc_personality_core: m_bPickupEnabled, m_bHasBeenPickedUp. prop_testchamber_door: m_bIsOpen,
  m_bIsLocked, m_bIsAnimating. Centre = m_vecAbsOrigin + (m_vecMins + m_vecMaxs) / 2 (brush
  entities have origin 0).
- Use: the key bound to +use (Key_LookupBinding) going down in the window proc; the nearest active
  use target within 120 units and 60 degrees of view counts as used (quiet for the reset delay + 0.5 s).
  A core counts when it stops being pickable. A door counts when the eye is within 56 units across
  and 120 up or down of its middle; it stays done for the level.
- Rhythms run on the mixer thread to the sample (SynthLoop, cs_note_at): beat F4 F5 F4 F5 every
  0.5 s; door C5 at 0 and 0.16 s every second. Dialogue (a non-sfx caption, for its duration) halves them.
- In reach (within 120 units and 60 degrees, as for Use): a second beat instance plays F6 eighths,
  synced to the beat's loop grid (SynthLoop syncWith; past steps are skipped).
- Scripted doors (kScripted): sp_a1_intro1 container_entry_door (func_door, m_toggle_state 1 = closed)
  is armed when the scene whose m_iszSceneFile contains openinghello01 has m_bIsPlayingBack, from
  sp_a1_intro1_open_door_sequence (glados_scenetable_include_manual.nut, scene -600). One-shot
  ambient_generic never sets m_fActive, so the knock sounds cannot be watched.
- The chamber sign is the vgui_screen named ...info_panel (panel sp_progress_sign). All 44 start
  SetInactive at map spawn and a trigger activates them: m_fScreenFlags & 1 (VGUI_SCREEN_ACTIVE).
  The sign is read when it turns on.

## Keyboard looking
- CInput::AdjustPitch applies +lookup/+lookdown only when cl_mouselook is 0, and cl_mouselook 0 also
  snaps pitch to 0 for the mouse, so in normal play the default UPARROW/DOWNARROW binds do nothing
  (checked: 0.6 s of +lookup moved pitch 0.001 degrees).
- The mod asks IVEngineClient::Key_LookupBinding (index 21) for the keys bound to +lookup and
  +lookdown every 3 s, maps the key name to a virtual key, tracks it in the window proc (key down
  without modifiers, key up, focus loss) and moves pitch at 90 degrees a second with SetViewAngles.
  The key still reaches the game.

## Input

- The game window (class Valve001, Unicode) is subclassed. WM_KEYDOWN for mod keys is eaten so the game
  never sees it, and the WM_CHAR after it too (Ctrl+M makes a carriage return). Key-ups always pass, so a
  held game key (Ctrl is duck) is released. While the Ctrl+M menu is open every key-down is eaten.
- hdrun's PostMessage keys go through the same proc, so tests now press the mod keys for real, except
  modifier chords (GetKeyState does not see posted modifiers); the test inbox has `modmenu` for Ctrl+M.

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

## Tutorial far-side stage (sp_a1_intro3 exit ledge)
- Standing on the ledge by portal_orange_2 (96 2296 -200), the floor ahead is a drop; the only way on is a blue
  portal on the observation room's back wall (around -300..-500, 1920..1984, z -40..-60), then walking into the
  orange (with a jump: the orange's lip stops you 16 units out). You come out at about -310 2096 -128.
- objective.cpp kTutDest lists such stages: map, the trigger_once that marks the stage (*19 here, deleted when you
  reach room 2), the floor to come out on and a radius. SweepDestSpot sweeps from the eye for a wall that takes a
  whole portal (PortalFits) and whose exit (ExitFloor: floor 40..80 below the hole, standing box clear at 20 and 44
  units out) lands near that floor. Once your blue is there, the pad points at the orange. Arriving there ends
  the stage and the way on takes over.
