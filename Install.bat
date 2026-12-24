@echo off
setlocal
rem Portal 2 Access installer. Usage: Install.bat [path to the folder that holds portal2.exe]
set "GAME=%~1"
if "%GAME%"=="" set "GAME=C:\Program Files (x86)\Steam\steamapps\common\Portal 2"
if not exist "%GAME%\portal2.exe" (
  echo Could not find portal2.exe in "%GAME%".
  echo Run it again with the game folder, for example:
  echo   Install.bat "D:\steamlib\steamapps\common\Portal 2"
  exit /b 1
)
tasklist /FI "IMAGENAME eq portal2.exe" | find /I "portal2.exe" >nul && (
  echo Portal 2 is running. Close it first, then run this again.
  exit /b 1
)
set "SRC=%~dp0addons"
if not exist "%SRC%\portal2_access\portal2_access.dll" set "SRC=%~dp0dist\addons"
if not exist "%SRC%\portal2_access\portal2_access.dll" (
  echo The mod files are missing next to this installer.
  exit /b 1
)
if not exist "%GAME%\portal2\addons\portal2_access" mkdir "%GAME%\portal2\addons\portal2_access"
copy /Y "%SRC%\portal2_access.vdf" "%GAME%\portal2\addons\" >nul || exit /b 1
copy /Y "%SRC%\portal2_access\portal2_access.dll" "%GAME%\portal2\addons\portal2_access\" >nul || exit /b 1
copy /Y "%SRC%\portal2_access\prism.dll" "%GAME%\portal2\addons\portal2_access\" >nul || exit /b 1
if exist "%SRC%\portal2_access\cuesynth.dll" copy /Y "%SRC%\portal2_access\cuesynth.dll" "%GAME%\portal2\addons\portal2_access\" >nul
if not exist "%GAME%\portal2\addons\portal2_access\sounds" mkdir "%GAME%\portal2\addons\portal2_access\sounds"
copy /Y "%SRC%\portal2_access\sounds\*.calmsynth" "%GAME%\portal2\addons\portal2_access\sounds\" >nul
echo Installed into "%GAME%\portal2\addons".
echo Start the game normally. You will hear "Portal 2 Access loaded".
echo Keys: F3 repeats the last line. F4 reads the whole screen.
exit /b 0
