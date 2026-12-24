@echo off
setlocal
rem Portal 2 Access uninstaller. Usage: Uninstall.bat [path to the folder that holds portal2.exe]
set "GAME=%~1"
if "%GAME%"=="" set "GAME=C:\Program Files (x86)\Steam\steamapps\common\Portal 2"
if not exist "%GAME%\portal2.exe" (
  echo Could not find portal2.exe in "%GAME%".
  exit /b 1
)
del /Q "%GAME%\portal2\addons\portal2_access.vdf" 2>nul
rmdir /S /Q "%GAME%\portal2\addons\portal2_access" 2>nul
echo Removed Portal 2 Access from "%GAME%".
exit /b 0
