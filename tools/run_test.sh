# Restart the silent hidden-desktop test game with a fresh plugin build.
M=/e/modgames/portal2/mod
# Never run beside the player's own game.
if PG=$(powershell.exe -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w $M/tools/player_game_running.ps1)"); then
  echo "REFUSED: the player's Portal 2 is running (pid $PG)"; exit 1
fi
G=/e/modgames/portal2/testgame
OLD=$(cat $M/research/test.pid 2>/dev/null)
if [ -n "$OLD" ]; then
  $M/build/hdrun.exe kill $OLD 2>/dev/null
  for i in $(seq 1 20); do tasklist //FI "PID eq $OLD" | grep -q portal2 || break; sleep 0.5; done
fi
rm -f $G/portal2/addons/portal2_access/logs/menu.log
D=$G/portal2/addons/portal2_access
mkdir -p $D
cp $M/build/portal2_access.dll $D/
[ -f $D/prism.dll ] || cp /e/modgames/setsuna/mod/src/prism/build-x86/prism.dll $D/
[ -d $M/data ] && cp -r $M/data/* $D/ 2>/dev/null
rm -f $D/logs/test_in.txt
PID=$($M/build/hdrun.exe launch 'E:\modgames\portal2\testgame' 'E:\modgames\portal2\testgame\portal2.exe' -game portal2 -novid -nosound -window -vulkan -condebug -p2a_test -p2a_nospeech "$@")
echo $PID > $M/research/test.pid
for i in $(seq 1 60); do sleep 1; grep -q "announce win" $D/logs/menu.log 2>/dev/null && break; done
sleep 2
$M/build/hdrun.exe activate $PID
echo "pid $PID ready after ${i}s"
