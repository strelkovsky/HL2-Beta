@echo off
setlocal
cd /d "%~dp0" || exit /b 1
if not exist "EP3\maps\ep3_range.bsp" exit /b 1
hl2.exe -game EP3 -ep3range -novid -windowed -w 1280 -h 720 -mat_antialias 0 -condebug -skip_gman_intro -russian_voice -shader stdshader_dx9.dll +mat_picmip 0 +mat_forceaniso 8 +r_mdl44_precache 1 +cl_mouseenable 1 +host_framerate 0 +developer 0 +map ep3_range %*
