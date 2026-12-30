# Run in a built checkout with game content installed. Keep all material
# quality settings unchanged and compare the same simulation frames.
param(
    [string]$GameRoot = "$PSScriptRoot/../../../build",
    [ValidateSet('plaza','coast','canals','town','prison','cells','street','shield','breen')]
    [string[]]$Scene = @('plaza','coast','canals','town'),
    [ValidateSet('dx9','dx12','vk')]
    [string[]]$Renderer = @('dx9','dx12'),
    [switch]$Repeat
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $GameRoot).Path
$views = @{
    plaza  = @('d1_trainstation_02', '-2224 -2328 -16', '4 28 0', '-1270 -1785 166', '-4 0 0')
    coast  = @('d2_coast_03', '-1600 800 24', '6 142 0', '-1280 600 90', '10 212 0')
    canals = @('d1_canals_06', '5710 5070 -564', '-7 274 0', '5710 5070 -540', '-14 260 0')
    town   = @('d1_town_02', '-756 809 -3428', '2 180 0', '-919 805 -3370', '8 207 0')
    prison = @('d2_prison_02', '-1130 3473 385', '-4 270 0', '-1114 3150 420', '9 290 0')
    cells  = @('d2_prison_04', '-864 2760 271', '-2 90 0', '-875 3124 247', '-6 270 0')
    street = @('d3_c17_03', '-5322 -4213 0', '0 346 0', '-5080 -4250 36', '7 345 0')
    shield = @('d3_c17_05', '330 -3980 305', '-2 0 0', '414 -3924 320', '0 0 0')
    breen  = @('d3_breen_01')
}
$flags = @{dx9 = ''; dx12 = '-dx12'; vk = '-vulkan'}
$modules = @{dx9 = 'shaderapidx9.dll'; dx12 = 'shaderapidx12.dll'; vk = 'shaderapivulkan.dll'}
New-Item -ItemType Directory -Force -Path "$root/hl2/testscripts" | Out-Null
foreach ($level in $Scene) {
    $map, $p1, $a1, $p2, $a2 = $views[$level]
    foreach ($api in $Renderer) {
        $name = "native_" + $level + "_" + $api
        if ($Repeat) { $name += '_repeat' }
        $suffixes = @('', '_gate')
        $test = @('host_framerate 60') + @('Test_RunFrame') * 70 +
            @('sv_cheats 1','cl_drawhud 0','r_drawvgui 0')
        if ($level -eq 'breen') {
            # Use two moments of the scripted pod ride, which owns the camera.
            $test += @('Test_RunFrame') * 410 + @('clear',"screenshot $name") +
                @('Test_RunFrame') * 240 + @('clear',"screenshot $($name)_gate")
        } else {
            $test += @('noclip',"setpos $p1","setang $a1") +
                @('Test_RunFrame') * 25 + @('clear',"screenshot $name") + @('Test_RunFrame') * 6 +
                @("setpos $p2","setang $a2") + @('Test_RunFrame') * 30 + @('clear',"screenshot $($name)_gate")
        }
        if ($level -in 'prison','street') {
            # The tester emits a second two-second light at t=1s. Wait for both
            # to expire before triggering the explosion and its own flash.
            $suffixes += @('_light','_off','_flash','_fire','_smoke')
            $test += @('Test_RunFrame') * 6 + @('te 1 dynamic') + @('Test_RunFrame') * 14 + @('clear',"screenshot $($name)_light") +
                @('Test_RunFrame') * 215 + @('clear',"screenshot $($name)_off") +
                @('Test_RunFrame') * 6 + @('test_dispatcheffect Explosion 180 0 128 1') +
                @('Test_RunFrame') * 4 + @('clear',"screenshot $($name)_flash") +
                @('Test_RunFrame') * 7 + @('clear',"screenshot $($name)_fire") +
                @('Test_RunFrame') * 20 + @('clear',"screenshot $($name)_smoke")
        }
        $test += @('Test_RunFrame') * 8 + @('r_drawvgui 1','cl_drawhud 1','host_framerate 0','sv_cheats 0','quit')
        $test | Set-Content -LiteralPath "$root/hl2/testscripts/$name.vtest" -Encoding ASCII
        $options = "-windowed -w 960 -h 720 -nosound -nojoy -novid -condebug -game hl2 -noassert -nomouse -backgroundtest -random_invariant -TestScript $name.vtest $($flags[$api]) +map $map"
        $started = Get-Date
        $game = Start-Process -FilePath "$root/hl2.exe" -WorkingDirectory $root -WindowStyle Hidden -ArgumentList $options -PassThru
        $loaded = @{}
        while (!$game.WaitForExit(200)) {
            if ((Get-Date) -gt $started.AddSeconds(120)) {
                $game.Kill()
                throw "$name timed out"
            }
            $game.Refresh()
            foreach ($dll in $game.Modules.ModuleName) { $loaded[$dll] = $true }
        }
        if ($game.ExitCode -or !$loaded[$modules[$api]]) { throw "$name failed, exit $($game.ExitCode)" }
        if ($api -eq 'dx9' -and (!$loaded['d3d9.dll'] -or $loaded['shaderapidx12.dll'] -or
            $loaded['shaderapivulkan.dll'])) { throw "Unexpected DX9 modules for $name" }
        if ($api -eq 'dx12' -and (!$loaded['d3d12.dll'] -or !$loaded['dxgi.dll'] -or $loaded['d3d9on12.dll'] -or
            $loaded['shaderapidx9.dll'] -or $loaded['shaderapivulkan.dll'])) { throw "Unexpected DX12 modules for $name" }
        foreach ($suffix in $suffixes) {
            $shot = Get-Item -LiteralPath "$root/hl2/screenshots/$name$suffix.tga"
            if ($shot.LastWriteTime -lt $started -or $shot.Length -lt 960 * 720 * 3) { throw "Missing $shot" }
            $shot.FullName
        }
    }
}
