@echo off
setlocal
cd /d "%~dp0..\build\qa_ice\game" || exit /b 1
if not exist "hl2\maps\ep3_range.bsp" (
    echo Run tools\build_ep3_range.ps1 in the isolated Ice Gun build first.
    pause
    exit /b 1
)
copy /Y "%~dp0ep3_range.cfg" "hl2\cfg\ep3_range.cfg" >nul || exit /b 1
hl2.exe -ep3range -game hl2 -novid -windowed -w 1280 -h 720 -mat_antialias 0 -condebug -skip_gman_intro -russian_voice -shader stdshader_dx9.dll +mat_picmip 0 +mat_forceaniso 8 +r_mdl44_precache 1 +cl_mouseenable 1 +host_framerate 0 +icegun_debug 0 +developer 0 +map ep3_range
