# Builds the cube, floor button and portal cue patches in sounds/ with CalmSynth's command line.
CS=/e/pypy/calmsynth-engine/target/release/calmsynth.exe
cd /e/modgames/portal2/mod/sounds || exit 1

mk() {
  name=$1; table=$2; unison=$3; detune=$4; att=$5; dec=$6; sus=$7; rel=$8; mix=$9; rdec=${10}; title=${11}
  export CALMSYNTH_PATCH=$name.calmsynth
  $CS new $name.calmsynth > /dev/null 2>&1
  $CS table harmonics WT1 "$table" > /dev/null || echo "table failed: $name"
  $CS setting WT1 unison $unison > /dev/null
  $CS set WT1 detune $detune > /dev/null
  $CS setting WT1 "random phase" 1 > /dev/null
  $CS insert modulators/envelope --name amp before "voice sum" "minimixer output amplitude" > /dev/null 2>&1
  m=$($CS show amp | grep -o 'by "mod[0-9]*"' | grep -o 'mod[0-9]*')
  $CS depth $m 0 1 > /dev/null
  $CS set amp attack $att > /dev/null
  $CS set amp decay $dec > /dev/null
  $CS set amp sustain $sus > /dev/null
  $CS set amp release $rel > /dev/null
  $CS setting amp "decay shape" exponential > /dev/null
  c=$($CS show | grep '"voice sum" audio to "master"' | grep -o 'connection [0-9]*' | grep -o '[0-9]*')
  $CS insert "lush reverb (Surge XT)" --name space between $c > /dev/null 2>&1
  $CS set space mix $mix > /dev/null
  $CS set space decay $rdec > /dev/null
  $CS name "$title" > /dev/null
  $CS author president-lion > /dev/null
}

db() { CALMSYNTH_PATCH=$1.calmsynth $CS set "voice sum" "minimixer output dB" $2 > /dev/null; }
MKONLY=${MKONLY:-all}
[ "$MKONLY" = portals ] || mk glass "if(h == 1, 1, if(h == 2, 0.35, if(h == 3, 0.12, if(h == 4, 0.28, if(h == 6, 0.1, if(h == 8, 0.14, 0))))))" 3 0.09 0.25 1 1 0.6 0.3 2.5 "Cube Glass Pad"
# The glass timbre plucked: plays over the pad while a cube can be picked up.
[ "$MKONLY" = portals ] || mk glass_pluck "if(h <= 16, (1 / h) * (1 + 0.6 * (h % 2)), 0)" 1 0 0.0005 0.16 0 0.1 0.2 1.2 "Cube Pluck"
[ "$MKONLY" = portals ] || mk pulse "abs(sin(pi * h * 0.25)) / h" 1 0 0.001 0.12 0 0.05 0.15 0.8 "Floor Button Pulse"
# Portals you can walk into: brighter. Behind glass or leading nowhere: muffled (few harmonics).
mk hum_blue "if(h <= 14, 1 / h ^ 1.25, 0)" 2 0.06 0.3 1 1 0.4 0.1 1.5 "Blue Portal Hum"
mk hum_orange "if(h <= 28, 1 / h ^ 1.05, 0)" 2 0.08 0.3 1 1 0.4 0.1 1.5 "Orange Portal Hum"
mk hum_blue_closed "if(h == 1, 1, if(h == 2, 0.12, 0))" 2 0.06 0.4 1 1 0.4 0.15 1.5 "Blue Portal Hum, Closed Off"
mk hum_orange_closed "if(h == 1, 1, if(h == 2, 0.25, if(h == 3, 0.06, 0)))" 2 0.08 0.4 1 1 0.4 0.15 1.5 "Orange Portal Hum, Closed Off"

# A xylophone bar for "lined up to enter a portal": bar partials near 1, 3 and 6, hard and short.
[ "$MKONLY" = portals ] || mk xylo "if(h == 1, 1, if(h == 3, 0.4, if(h == 6, 0.12, if(h == 10, 0.04, 0))))" 1 0 0.001 0.22 0 0.12 0.18 1.0 "Portal Xylophone"
# Surface scan (F): a dark, metallic held lead for plain surfaces and a bright electrical buzz for
# portalable ones.
[ "$MKONLY" = portals ] || mk sonar_dark "if(h <= 9, if(h % 2 == 1, 1 / h, 0.25 / h), 0)" 2 0.12 0.02 1 1 0.06 0.12 1.0 "Surface Scan Plain"
[ "$MKONLY" = portals ] || mk sonar_buzz "if(h <= 48, 1 / h ^ 0.75, 0)" 3 0.35 0.01 1 1 0.05 0.08 0.8 "Surface Scan Portalable"
# Edge warning: a held supersaw bass (E2), louder as an edge nears. Height changes: a soft mallet.
if [ "$MKONLY" = edge ]; then
  mk edge "if(h <= 64, 1 / h, 0)" 7 0.32 0.04 1 1 0.15 0.08 0.6 "Edge Warning"
  mk step "if(h == 1, 1, if(h == 4, 0.35, if(h == 10, 0.12, 0)))" 1 0 0.002 0.3 0 0.15 0.15 0.8 "Height Step"
  db edge -4; db step 4
  exit 0
fi
# Levels set by ear after the first renders.
[ "$MKONLY" = portals ] || { db glass -10; db glass_pluck 0; db pulse 4; db xylo 6; db sonar_buzz -6; for b in sonar_dark sonar_buzz; do CALMSYNTH_PATCH=$b.calmsynth $CS setting note "bend range" 12 > /dev/null; done; }
{ [ "$MKONLY" = pluck ] || [ "$MKONLY" = xylo ] || [ "$MKONLY" = sonar ]; } && exit 0

render() {
  CALMSYNTH_PATCH=$1.calmsynth $CS render --out ../build/$1.wav --notes "$2" --png ../build/$1.png 2>&1 | grep loudness
}
[ "$MKONLY" = portals ] || render glass "C#4+G#4+D#5:2.5"
[ "$MKONLY" = portals ] || render pulse "G#4:0.125 C#5:0.125 D#5:0.125 C#5:0.125 G#4:0.125 C#5:0.125 D#5:0.125 C#5:0.125"
render hum_blue "A2:2"
render hum_orange "E3:2"
render hum_blue_closed "A2:2"
render hum_orange_closed "E3:2"

# guitar.calmsynth (switches) was made from door.calmsynth: LP cutoff 24 res 0.15, filter env decay 0.35
# depth 60, amp decay 0.9 release 0.25, reverb mix 0.18 decay 1.2, table
# "if(h <= 40, sin(pi * h * 0.18) ^ 2 / h, 0)", voice sum +8 dB.
