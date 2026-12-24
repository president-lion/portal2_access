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

mk glass "if(h == 1, 1, if(h == 2, 0.35, if(h == 3, 0.12, if(h == 4, 0.28, if(h == 6, 0.1, if(h == 8, 0.14, 0))))))" 3 0.09 0.25 1 1 0.6 0.3 2.5 "Cube Glass Pad"
mk pulse "abs(sin(pi * h * 0.25)) / h" 1 0 0.001 0.12 0 0.05 0.15 0.8 "Floor Button Pulse"
mk hum_blue "if(h == 1, 1, if(h == 2, 0.3, if(h == 3, 0.1, 0)))" 2 0.06 0.3 1 1 0.4 0.1 1.5 "Blue Portal Hum"
mk hum_orange "1 / h ^ 1.6" 2 0.08 0.3 1 1 0.4 0.1 1.5 "Orange Portal Hum"

render() {
  CALMSYNTH_PATCH=$1.calmsynth $CS render --out ../build/$1.wav --notes "$2" --png ../build/$1.png 2>&1 | grep loudness
}
render glass "C#4+G#4+D#5:2.5"
render pulse "G#4:0.125 C#5:0.125 D#5:0.125 C#5:0.125 G#4:0.125 C#5:0.125 D#5:0.125 C#5:0.125"
render hum_blue "A2:2"
render hum_orange "E3:2"
