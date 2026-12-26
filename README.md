# Portal 2 Access

A screen reader mod for Portal 2. It speaks the game's menus through your screen reader (NVDA, JAWS and
others, via [Prism](https://github.com/ethindp/prism)), so a blind player can get through every menu on
their own.

This first release covers the menus. Gameplay features (aiming, a scanner, captions and more) come next.

## What it reads

- Every window as it opens: its title, and for messages and confirmations, the whole message and which
  key does what ("Enter: Quit. Escape: Cancel").
- The item you move to, with its value and position: "Speaker Configuration, Headphones, 3 of 9".
- Sliders as percentages, and every change you make with Left and Right.
- Lists: saved games with their chapter, the chapter list, extras, the key bindings with section names
  and the key bound to each action ("ACTIONS, Fire Blue Portal, MOUSE1, 7 of 31").
- The pause menu, saving, loading screens and the "please wait" screens.

In game it speaks:

- Subtitles, with the speaker's name ("Announcer: Good morning...").
- Sound captions ("[Clock Ticking]").
- Chapter titles and other on-screen game messages ("CHAPTER 2", "THE COLD BOOT", "Saved.").
- The chamber sign when you arrive: number and icons ("Chamber 1 of 22. Sign shows laser receiver").

While you turn, a short blip plays every 250 ms. North is the reference: the blip pans to where north
is (facing east it is on the left) and is a fifth higher facing north, a fifth lower facing south. The
mod calls +Y north, as Hammer's top view does.

Portal 2 ignores its own look up and look down keys while mouse look is on, which it always is by
default, so the mod turns the view itself while the keys bound to them are held (Up and Down
arrows by default), at 90 degrees a second.

While you look up or down, a tone plays, higher the further up you look: an octave above the middle
looking straight up, an octave below straight down. It stops a moment after the view settles.

When the game waits for you to stand somewhere or look at something (the painting in the first
room, the ceiling and floor checks), a pad plays from that direction: a chord that builds up from F3
as you get nearer, and its filter opens. For a spot to put a portal on (tutorial maps only, below) it
is instead a single note on the look tone's scale, set to the spot's height: when your look tone
matches the pad, you are looking straight at it. Looking-only checks count
nearer as looking closer to the spot. A few story steps that only have dialogue are marked the
same way, such as getting out of the container after Wheatley's "I'll meet you up ahead". When the check is done, the pad resolves into F major
(F A C F A C) with a bell strummed up the same chord, and fades.

Smaller objectives have their own sounds, from their direction and louder nearer; only the nearest
of each kind plays, and both drop back while dialogue is on screen:
- Switches (pedestal and wall buttons): a guitar-like pluck at 120 BPM, every switch in the area at
  once, each on its own note: the switches in one place, in name order, get F, G, A, B flat, C and
  on up the scale, and roll one after another within the beat.
- Cores you can pick up: a plucked bell beat at 120 BPM, F4 F5 F4 F5.
- For both: Pressing Use on it stops the beat and rings the completion bell. A pedestal button
  comes back once it pops up again. While one is in reach from where you stand and you face it,
  an F6 bell plays eighth notes over the beat.
- Open test chamber doors: a soft "da da" pluck. Walking through rings the completion bell. The
  relaxation vault door plays it from Wheatley's first "Hello?" until it opens.

Things in the chamber, the nearest of each, the same way:
- Regular cubes: a glass pad (C#4 G#4 D#5), unfiltered, while one is about and you are not holding
  it. While you are close enough and facing it to pick it up, the chord is also plucked in 8th
  notes. Picking one up blooms the full glass chord.
- Floor buttons not pressed: a pulse pluck in 16th notes, G# C# D# C#. When one goes down, the
  full chord.
- Open portals: blue hums softly, orange a little brighter. A portal you can walk into now (its
  partner is open and nothing like glass or a grate is in the way) sounds bright; one that is
  closed off sounds muffled. When you are lined up to go into one on foot (a wall portal at walking
  height or a floor portal at or below you, within about 6 metres, nothing in the way), its note
  plays on a xylophone from the way in. The hole is only a little wider than you, so you have to
  come at it along its middle: while you are off that line, the xylophone plays in 8ths from a point
  out on the line in front of the portal, so heading for it brings you onto the line. Once you are on
  the line and facing in, it switches to 16ths from the portal itself: walk straight forward. On a
  wall at an angle the line is narrower.

Only things in the area you are in are heard (in a clear line you could walk or reach along, or in
one the last two seconds, or right next to you): walls, glass and grates all cut them off, so the
next room, and whatever is on the far side of a portal, stays quiet until you go there. Portals
themselves are still heard through glass, muffled.

When nothing else is the objective, the pad points the way on, in any map: the nearest chamber
door in sight that you have not been through yet; when no door is in sight, the portal gun if you
have no gun yet; else the chamber's exit door once you are in its part of the map. After the exit
grill it points at the exit elevator; stepping in resolves it. Once you have the portal gun, the
exit door is pointed at from anywhere in the map. Home says what the pad is pointing at and where:
"The exit door: 50 metres ahead left, 3 metres up."

F runs the surface scan: a beam sweeps once all the way round you, clockwise from front left, at
the height you are looking (look up or down during the scan to change it). Plain surfaces play a
dark metallic lead; portalable surfaces switch it to a bright electrical buzz for as long as the beam
is on them. Both play the look tone's note for where you are looking, so the pitch tells the
height being scanned. It is louder the nearer the surface, softer behind you, and everything is placed
relative to the way you faced when you pressed F. F again stops it. Its volume and speed (8 seconds
a turn at 0 %, 1.5 seconds at 100 %) are in Ctrl+M.

Maps with no test chamber doors or standard elevator (the wake-up, the escape behind the scenes, the
core, the old facility, the finale) have a route: the pad points at each checkpoint along the way in
turn, and Home names it ("follow Wheatley", "the lift", "the way on"). In a puzzle area on a route it
points at the area, never at a solution.

In the first portal gun chambers (sp_a1_intro3 to sp_a1_intro6), which act as a tutorial, the pad
also shows where a portal goes: a spot the map marks for one, or, when a fixed orange portal is out of
reach and your gun fires only blue, the nearest wall at walking height you can get to; once your blue
is there, the pad points at it to walk in. The spot stays put as you move and turn. While your gun
points right at it, the surface scanner's electrical buzz plays at the pad's note: fire then. Later
chambers give no portal spots.

Each portal gun shot is reported: "Blue portal: wall, 5 metres ahead" (floor, ceiling or wall, with
the height when it is well above or below you), or a dull thud and "No portal there" when the surface
would not take a portal.

Walking into a wall plays a kick from the wall's side, and again every 0.7 seconds while you keep
pushing.

Edges: while there is a drop (more than a jump's height) within about 3 metres in any direction, a
held electric supersaw bass on E plays from the nearest edge's side, stronger the nearer you are.

Height changes: whenever the floor you stand on is higher or lower than the last one (steps, ramps,
landing after a fall), a soft mallet plays E then a note above or below it, a semitone for every 8
units (a step is about 2 semitones, a big fall up to an octave).

Both follow the wall bump setting and volume.

Edge stop (on by default, Ctrl+M): when you walk to the very edge of such a drop, your movement keys
are let go, with a double knock. Press forward again to step off on purpose; it won't stop you again
until you've moved away from every edge.

Coming out of a portal plays a quick rising run on the xylophone. Exits often open onto a small
ledge, so let go of forward when you hear it.

If you walk straight at a portal (the xylophone in 16ths) and stop short of it, because the wall
leans or there is a lip below the hole, the xylophone switches to a quick rising run up the portal's
note (four notes up to the octave, then a short rest, over and over), and Home says to jump into it:
hold forward and jump.

The chamber sign is read when the map switches it on, as you come to it, not when the level loads.

All three cues are synthesized live by CalmSynth's engine (`cuesynth.dll`), from the patches
`sounds\turn.calmsynth`, `sounds\look.calmsynth` and `sounds\objective.calmsynth`, `sounds\bell.calmsynth`, `sounds\beat.calmsynth`, `sounds\door.calmsynth`, `sounds\glass.calmsynth`, `sounds\pulse.calmsynth`, `sounds\hum_blue.calmsynth`, `sounds\hum_orange.calmsynth`, `sounds\kick.calmsynth`; edit those with CalmSynth to change the sound. A
`sounds\locate.calmsynth` (N) is StaticMaster's Acoustic Guitar CL from the Static Master Expansion,
with its bend range set to an octave and made mono (no stereo widening or key panning) so the mod
places it. A `sounds\turn.wav` replaces the turn blip with a recording. Without cuesynth.dll the turn blip falls
back to a built-in one and the look tone is silent.

Each of these can be switched off in the Ctrl+M settings, which are kept in
`portal2\addons\portal2_access\settings.ini`. Everything captioned is also written to `logs\captions.log`.
While subtitles or sound captions are on, the mod turns the game's closed captions on, so they show on
screen too.

## Keys

| Key | What it does |
| --- | --- |
| F1 | Say facing (compass and degrees) and how far up or down you look |
| Home | Say what the objective pad points at, how far, which way and how high |
| N | Play an acoustic guitar note at the pad's note, from where the objective is |
| F | Surface scan: plain vs portalable, swept round you |
| Shift+Up / Shift+Down | Look up / down in 45 degree steps (level, 45, straight) |
| F2 | Caption history: back one line per press |
| Shift+F2 | Caption history: forward one line |
| F3 | Repeat the last thing spoken |
| F4 | Read the whole current window, top to bottom |
| Shift+F4 | Write the menu layout to `logs\dump.log` (for bug reports) |
| Ctrl+M | Mod settings (Up, Down, Enter to switch, Escape to close) |

Menus are driven with the game's own keys: arrows to move, Enter to choose, Escape to go back. Left and
Right change values. In the key bindings list, Enter starts editing a key and Delete clears it.

## Install

1. Close Portal 2.
2. Run `Install.bat`. If the game is not in the default Steam folder, give its folder:
   `Install.bat "D:\SteamLibrary\steamapps\common\Portal 2"`
3. Start the game. You should hear "Portal 2 Access loaded".

`Uninstall.bat` removes it again.

The mod is a Source server plugin (`portal2\addons\portal2_access.vdf`), so the game loads it at startup.

## Building

Needs Visual Studio with the C++ x86 tools. Run `build.bat`; the plugin lands in `build\` and a ready
folder in `dist\addons\`. Prism is built separately as a 32-bit DLL.

## How it works

The plugin follows VGUI keyboard focus and reads label text through the panel interface. Values that the
game only draws (option choices, slider fill, window titles) are captured from the drawing calls each
panel makes. Details are in `FINDINGS.md`.

## Licence

MIT. Prism is under its own licence; see `THIRD-PARTY.txt`.
