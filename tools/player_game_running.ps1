# Exit 0 (and print its PID) when a Portal 2 without the mod's test flag is running: the player's game.
$p = Get-CimInstance Win32_Process -Filter "Name='portal2.exe'" | Where-Object { $_.CommandLine -notmatch 'p2a_test' } | Select-Object -First 1
if ($p) { Write-Output $p.ProcessId; exit 0 }
exit 1
