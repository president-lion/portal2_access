# test helper: t.sh <keys...>  keys: down up left right enter esc tab space f4 dump wait:N or 0xVK
H=/e/modgames/portal2/mod/build/hdrun.exe
P=$(cat /e/modgames/portal2/mod/research/test.pid)
L=/e/modgames/portal2/testgame/portal2/addons/portal2_access/logs
# Only drive the test game, and never while the player's own game runs.
if PG=$(powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w /e/modgames/portal2/mod/tools/player_game_running.ps1)"); then
  echo "REFUSED: the player's Portal 2 is running (pid $PG)"; exit 1
fi
for k in "$@"; do
  case $k in
    down) $H key $P 0x28;; up) $H key $P 0x26;; left) $H key $P 0x25;; right) $H key $P 0x27;;
    enter) $H key $P 0x0D;; esc) $H key $P 0x1B;; tab) $H key $P 0x09;; space) $H key $P 0x20;;
    home) $H key $P 0x24;; end) $H key $P 0x23;; pgdn) $H key $P 0x22;; pgup) $H key $P 0x21;;
    dump) echo dump >> $L/test_in.txt;; modesc) echo escape >> $L/test_in.txt;; mm) echo modmenu >> $L/test_in.txt;; hist) echo history >> $L/test_in.txt;; hist+) echo history+ >> $L/test_in.txt;; screen) echo screen >> $L/test_in.txt;;
    wait:*) sleep ${k#wait:};;
    0x*) $H key $P $k;;
    *) echo "cmd $k" >> $L/test_in.txt;;
  esac
  sleep 0.6
done
