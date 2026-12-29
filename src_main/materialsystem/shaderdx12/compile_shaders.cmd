@echo off
setlocal
set "bin=%~1"
set "out=%~2"
for %%t in (glslc spirv-cross dxc) do if not exist "%bin%\%%t.exe" (
    echo Missing %bin%\%%t.exe. Set VULKAN_SDK to the shader toolchain directory.
    exit /b 1
)
call :compile mesh.vert vs_6_0 vertexCode || exit /b 1
call :compile mesh.frag ps_6_0 pixelCode || exit /b 1
call :compile shadow.frag ps_6_0 shadowCode || exit /b 1
"%bin%\dxc.exe" -T vs_6_0 -E VS -Fh "%out%\copyVS.h" -Vn copyVS copy.hlsl || exit /b 1
"%bin%\dxc.exe" -T ps_6_0 -E ClearPS -Fh "%out%\clearPS.h" -Vn clearPS copy.hlsl || exit /b 1
"%bin%\dxc.exe" -T ps_6_0 -E PS -Fh "%out%\copyPS.h" -Vn copyPS copy.hlsl || exit /b 1
exit /b 0

:compile
rem Keep projected UVs in Source screen space. Only flip the final clip-space position.
"%bin%\glslc.exe" -DSHADERAPIDX12 "..\shadervulkan\%1" -o "%out%\%1.spv" || exit /b 1
"%bin%\spirv-cross.exe" "%out%\%1.spv" --hlsl --shader-model 60 --hlsl-enable-compat --flip-vert-y --output "%out%\%1.hlsl" || exit /b 1
"%bin%\dxc.exe" -T %2 -E main -HV 2016 -O3 -Fh "%out%\%3.h" -Vn %3 "%out%\%1.hlsl" || exit /b 1
exit /b 0
