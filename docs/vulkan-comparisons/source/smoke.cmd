@echo off
setlocal
pushd "%~dp0..\..\.." || exit /b 1
for %%p in (tier0\tier0 vstdlib\vstdlib materialsystem\shadervulkan\shadervulkan) do (
    msbuild "src_main\%%p.vcxproj" /p:Platform=Win32 /p:Configuration=Release /nologo /v:quiet /clp:ErrorsOnly || goto failed
)
cl /nologo /EHsc /std:c++17 /MD /DNDEBUG /DPROTECTED_THINGS_ENABLE /Isrc_main\public /Isrc_main\common /Isrc_main\materialsystem ^
    src_main\materialsystem\shadervulkan\smoke.cpp /Fobuild\vulkan_smoke.obj /Febuild\bin\vulkan_smoke.exe user32.lib || goto failed
build\bin\vulkan_smoke.exe %* || goto failed
popd
exit /b 0
:failed
popd
exit /b 1
