@echo off
setlocal
set VS=C:\Program Files\Microsoft Visual Studio\18\Community
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist build mkdir build
set CFLAGS=/nologo /O2 /MT /EHa /W3 /std:c++17 /utf-8 /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Isrc\third_party\prism /Fobuild\
cl %CFLAGS% /LD src\plugin\plugin.cpp src\plugin\game.cpp src\plugin\log.cpp src\plugin\speech.cpp src\plugin\menu.cpp src\plugin\paintcap.cpp src\plugin\detour.cpp src\plugin\settings.cpp src\plugin\captions.cpp src\plugin\input.cpp src\plugin\modmenu.cpp src\plugin\audio.cpp src\plugin\nav.cpp src\plugin\synth.cpp src\plugin\ents.cpp src\plugin\objective.cpp src\plugin\markers.cpp src\plugin\things.cpp src\plugin\trace.cpp src\plugin\bump.cpp src\plugin\sonar.cpp src\plugin\portalshot.cpp /Fe:build\portal2_access.dll /link /MACHINE:X86 user32.lib || exit /b 1
cl /nologo /O2 /MT /W3 /Fobuild\ tools\hdrun.c /Fe:build\hdrun.exe /link user32.lib || exit /b 1
cl /nologo /O2 /MT /W3 /Fobuild\ tools\cuetest.c /Fe:build\cuetest.exe || exit /b 1
if not exist dist\addons\portal2_access mkdir dist\addons\portal2_access
copy /Y build\portal2_access.dll dist\addons\portal2_access\ >nul || exit /b 1
set "CUE=build\cuesynth-target\i686-pc-windows-msvc\release\cuesynth.dll"
if exist "%CUE%" copy /Y "%CUE%" dist\addons\portal2_access\ >nul
if not exist dist\addons\portal2_access\sounds mkdir dist\addons\portal2_access\sounds
copy /Y sounds\*.calmsynth dist\addons\portal2_access\sounds\ >nul
if exist src\third_party\prism\prism.dll copy /Y src\third_party\prism\prism.dll dist\addons\portal2_access\ >nul
> dist\addons\portal2_access.vdf echo "Plugin"
>> dist\addons\portal2_access.vdf echo {
>> dist\addons\portal2_access.vdf echo 	"file"	"addons/portal2_access/portal2_access"
>> dist\addons\portal2_access.vdf echo }
echo BUILD_OK
