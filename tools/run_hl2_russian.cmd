@echo off
setlocal
set "HL2_BUILD=%~dp0..\build"
start "" /D "%HL2_BUILD%" "%HL2_BUILD%\hl2.exe" -windowed -w 1280 -h 720 -condebug -skip_gman_intro -shader stdshader_dx9.dll -russian_voice
