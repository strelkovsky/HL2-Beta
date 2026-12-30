@echo off
setlocal
pushd "%~dp0..\..\.." || exit /b 1
rem Isolate the helper DLLs from an installed or running copy of the game.
set "testRoot=%CD%\build\dx12_test"
for %%p in (tier0\tier0 vstdlib\vstdlib materialsystem\shaderdx12\shaderdx12) do (
    msbuild "src_main\%%p.vcxproj" "/p:HL2OutputRoot=%testRoot%\\" /p:Platform=Win32 /p:Configuration=Release /nologo /v:quiet /clp:ErrorsOnly || goto failed
)
cl /nologo /EHsc /std:c++17 /MD /DNDEBUG /DSHADERAPIDX12 /DPROTECTED_THINGS_ENABLE /Isrc_main\public /Isrc_main\common /Isrc_main\materialsystem ^
    src_main\materialsystem\shadervulkan\smoke.cpp /Fobuild\dx12_smoke.obj /Fe"%testRoot%\bin\dx12_smoke.exe" user32.lib || goto failed
"%testRoot%\bin\dx12_smoke.exe" %* || goto failed
popd
exit /b 0
:failed
popd
exit /b 1
