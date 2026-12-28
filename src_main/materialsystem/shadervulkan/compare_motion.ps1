# Capture the same simulation frames in the original renderer and Vulkan.
# Run from a built checkout with the HL2 content installed.
$ErrorActionPreference = 'Stop'
$out = (Resolve-Path "$PSScriptRoot/../../../build").Path
$tests = Join-Path $out 'hl2/testscripts'
New-Item -ItemType Directory -Force -Path $tests | Out-Null

function New-MotionScript($scene, $renderer) {
    $canal = $scene -eq 'canal'
    'host_framerate 60'
    if ($canal) { 'map d1_canals_06' } else { 'map d1_trainstation_02' }
    # Test_Wait measures wall time. Advance one simulation frame per checkpoint.
    $warmup = if ($canal) { 45 } else { 63 }
    $settle = if ($canal) { 25 } else { 30 }
    $interval = if ($canal) { 18 } else { 27 }
    @('Test_RunFrame') * $warmup
    'sv_cheats 1'
    'cl_drawhud 0'
    'r_drawvgui 0'
    'mat_fullbright 0'
    'mat_specular 1'
    'mat_fastnobump 0'
    'mat_normalmaps 0'
    'r_shadows 1'
    'noclip'
    if ($canal) {
        'setpos 5710 5070 -564'
        'setang -7 274 0'
    } else {
        'setpos -2224 -2328 -16'
        'setang 4 28 0'
    }
    @('Test_RunFrame') * $settle
    for ($i = 0; $i -lt 3; ++$i) {
        if ($i) { @('Test_RunFrame') * $interval }
        'clear'
        "screenshot vulkan_sync_${renderer}_$scene$i"
    }
    @('Test_RunFrame') * 6
    'r_drawvgui 1'
    'cl_drawhud 1'
    'host_framerate 0'
    'sv_cheats 0'
    'quit'
}

foreach ($scene in 'canal', 'station') {
    foreach ($renderer in 'dx', 'vk') {
        $test = "vulkan_sync_${renderer}_$scene.vtest"
        New-MotionScript $scene $renderer | Set-Content -LiteralPath "$tests/$test" -Encoding ASCII
        $options = "-windowed -w 960 -h 720 -nosound -nojoy -novid -condebug -game hl2 -noassert -nomouse -backgroundtest -TestScript $test"
        if ($renderer -eq 'vk') { $options += ' -vulkan' }
        $start = Get-Date
        $game = Start-Process -FilePath "$out/hl2.exe" -WorkingDirectory $out -WindowStyle Hidden -ArgumentList $options -PassThru
        if (!$game.WaitForExit(120000)) { throw "$test timed out (PID $($game.Id))" }
        if ($game.ExitCode) { throw "$test failed with exit code $($game.ExitCode)" }
        foreach ($i in 0..2) {
            $shot = Get-Item -LiteralPath "$out/hl2/screenshots/vulkan_sync_${renderer}_$scene$i.tga"
            if ($shot.LastWriteTime -lt $start -or $shot.Length -lt 18) { throw "Missing capture $shot" }
            $shot.FullName
        }
    }
}
