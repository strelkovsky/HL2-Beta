# Compare DirectX with classic Vulkan, or both Vulkan modes with -Graphics.
# Run from a built checkout with the HL2 content installed.
param([switch]$Gates, [switch]$Refraction, [switch]$Graphics, [switch]$Post, [switch]$Profiles, [switch]$Bloom)
$ErrorActionPreference = 'Stop'
$gateViews = @(
    @('-2224 -2328 -16', '4 28 0'),
    @('-1270 -1785 166', '-4 0 0'),
    @('-1140 -1604 172', '-3 1 0'),
    @('-3050 -4440 36', '0 180 0'),
    @('-2080 -2260 0', '7 90 0'),
    @('-1400 -1960 10', '-8 14 0')
)
$views = [ordered]@{
    'd1_trainstation_02' = $gateViews
    'd2_coast_03' = @(
        @('-1600 800 24', '6 142 0'),
        @('-1280 600 90', '10 212 0'),
        @('-1600 800 -100', '-12 142 0')
    )
    'd1_town_02' = @(
        @('-756 809 -3428', '2 180 0'),
        @('-919 805 -3370', '8 207 0'),
        @('-1110 730 -3290', '15 139 0')
    )
    'd2_prison_02' = @(
        @('-1130 3473 385', '-4 270 0'),
        @('-1114 3150 420', '9 290 0')
    )
    'd3_c17_03' = @(
        @('-5322 -4213 0', '0 346 0'),
        @('-5080 -4250 36', '7 345 0')
    )
    'd3_breen_01' = @(
        @('40 153 773', '-27 264 0'),
        @('-116 118 517', '-12 7 0'),
        @('-2436 -1406 -1463', '0 0 0')
    )
    'd1_canals_06' = @(
        @('5710 5070 -564', '-7 274 0'),
        @('5710 5070 -540', '-14 260 0')
    )
    'd3_c17_05' = @(
        @('146 -3995 230', '-11 0 0'),
        @('330 -3980 305', '-2 0 0'),
        @('414 -3924 320', '0 0 0'),
        @('762 -3930 316', '0 180 0')
    )
    'd2_prison_04' = @(
        @('-864 2760 271', '-2 90 0'),
        @('-865 2869 257', '0 90 0'),
        @('-875 3124 247', '-6 270 0')
    )
}
if ($Graphics -or $Post -or $Bloom) {
    $prison = $views['d2_prison_02']
    $views = [ordered]@{
        'd1_trainstation_02' = @(
            @('-2224 -2328 -16', '4 28 0'),
            @('-2460 -1980 24', '-8 181 0'),
            @('-2672 -2490 15', '13 60 0'),
            @('-2080 -2260 0', '7 90 0'),
            @('-3050 -4440 36', '0 180 0')
        )
        'd2_coast_03' = $views['d2_coast_03'] + @(
            @('-1400 850 55', '7 185 0'),
            @('-1470 710 10', '20 206 0'),
            @('-1300 360 87', '18 289 0')
        )
        'd1_canals_06' = $views['d1_canals_06']
    }
}
if ($Post -or $Bloom) {
    $views = [ordered]@{
        'd1_trainstation_02' = $views['d1_trainstation_02']
        'd2_prison_02' = $prison
        'd2_coast_03' = $views['d2_coast_03']
    }
}
if ($Profiles) {
    if ($Refraction -or $Gates -or $Graphics -or $Post -or $Bloom) { throw 'Run -Profiles separately' }
    $views = [ordered]@{ 'd2_coast_03' = $views['d2_coast_03'] }
}
$multiMap = $Refraction -or $Graphics -or $Post -or $Profiles -or $Bloom
$out = (Resolve-Path "$PSScriptRoot/../../../build").Path
$tests = Join-Path $out 'hl2/testscripts'
New-Item -ItemType Directory -Force -Path $tests | Out-Null

function New-MotionScript($scene, $renderer) {
    $canal = $scene -eq 'canal'
    'host_framerate 60'
    $map = switch ($scene) {
        'canal'   { 'd1_canals_06' }
        'station' { 'd1_trainstation_02' }
        'gates'   { 'd1_trainstation_02' }
        default   { $scene }
    }
    "map $map"
    # Test_Wait measures wall time. Advance one simulation frame per checkpoint.
    $warmup = if ($canal) { 45 } else { 63 }
    if ($scene -eq 'd1_canals_06') { $warmup = 40 }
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
    if ($map -eq 'd3_breen_01') { 'fadein 0.1' }
    if ($scene -eq 'gates' -or $multiMap) {
        $poses = $views[$map]
        for ($i = 0; $i -lt $poses.Count; ++$i) {
            "setpos $($poses[$i][0])"
            "setang $($poses[$i][1])"
            $delay = if ($i) { 12 } else { $settle }
            @('Test_RunFrame') * $delay
            'clear'
            "screenshot vulkan_sync_${renderer}_$scene$i"
            @('Test_RunFrame') * 4
        }
    } else {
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
    }
    @('Test_RunFrame') * 6
    'r_drawvgui 1'
    'cl_drawhud 1'
    'host_framerate 0'
    'sv_cheats 0'
    'quit'
}

# Check the actual DLL and fresh readback statistics, not just the command line.
function Confirm-Profile($renderer, $log, $offset) {
    $stream = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite')
    try {
        $stream.Position = $offset
        $reader = [IO.StreamReader]::new($stream)
        $stats = $reader.ReadToEnd()
    } finally { $stream.Dispose() }
    if ($renderer -in 'base', 'flag') {
        if ($stats -match 'Vulkan:|Vulkan filtering:') { throw "Unexpected Vulkan in $renderer" }
        return
    }
    $profile = if ($renderer -in 'full', 'tuned') { 'enhanced' } else { 'classic' }
    $water = if ($renderer -eq 'full') { '1440x1080, enhanced 1' } else { '512x512, enhanced 0' }
    $post = switch ($renderer) {
        'full'  { 'FXAA 1, SSAO 1.00' }
        'tuned' { 'FXAA 0, SSAO 0.50' }
        default { 'FXAA 0, SSAO 0.00, begin -1' }
    }
    $glow = if ($renderer -eq 'full') { '1.00' } else { '0.00' }
    foreach ($expected in "profile $profile", "water refraction $water", "Vulkan post: $post", "bloom $glow") {
        if (!$stats.Contains($expected)) { throw "$renderer missing '$expected' in $log" }
    }
}

$renderers = if ($Profiles) { 'base', 'flag', 'plain', 'full', 'override', 'tuned' } elseif ($Bloom) { 'noglow', 'glow' } elseif ($Post) { 'off', 'fxaa', 'ssao', 'both' } elseif ($Graphics) { 'classic', 'gfx' } else { 'dx', 'vk' }
$size = if ($Graphics -or $Post -or $Profiles -or $Bloom) { '-w 1440 -h 1080' } else { '-w 960 -h 720' }
$scenes = if ($multiMap) { $views.Keys } elseif ($Gates) { 'gates' } else { 'canal', 'station' }
foreach ($scene in $scenes) {
    $count = if ($multiMap) { $views[$scene].Count } elseif ($Gates) { $gateViews.Count } else { 3 }
    foreach ($renderer in $renderers) {
        $test = "vulkan_sync_${renderer}_$scene.vtest"
        New-MotionScript $scene $renderer | Set-Content -LiteralPath "$tests/$test" -Encoding ASCII
        $options = "-windowed $size -nosound -nojoy -novid -condebug -game hl2 -noassert -nomouse -backgroundtest -TestScript $test"
        $useVulkan = $renderer -notin 'dx', 'base', 'flag'
        if ($useVulkan) { $options += ' -vulkan' }
        if ($renderer -in 'gfx', 'noglow', 'glow', 'off', 'fxaa', 'ssao', 'both', 'flag', 'full', 'override', 'tuned') {
            $options += ' -vkgfx'
        }
        if ($renderer -eq 'override') { $options += ' -vkclassic -vkfxaa 1 -vkssao 2 -vkwater 1 -vkbloom 2' }
        if ($renderer -eq 'tuned') { $options += ' -vkwater 0 -vkfxaa 0 -vkssao 0.5' }
        if ($renderer -in 'noglow', 'tuned', 'off', 'fxaa', 'ssao', 'both') { $options += ' -vkbloom 0' }
        if ($renderer -in 'off', 'fxaa') { $options += ' -vkssao 0' }
        if ($renderer -in 'off', 'ssao') { $options += ' -vkfxaa 0' }
        $start = Get-Date
        $previousStats = $env:HL2_VULKAN_STATS
        try {
            if ($Profiles) {
                $log = "$out/hl2/console.log"
                $offset = if (Test-Path -LiteralPath $log) { (Get-Item -LiteralPath $log).Length } else { 0 }
                $env:HL2_VULKAN_STATS = '1'
            }
            $game = Start-Process -FilePath "$out/hl2.exe" -WorkingDirectory $out -WindowStyle Hidden -ArgumentList $options -PassThru
        } finally { $env:HL2_VULKAN_STATS = $previousStats }
        if ($Profiles) {
            $dll = if ($useVulkan) { 'shaderapivulkan.dll' } else { 'shaderapidx9.dll' }
            $loaded = $false
            while (!$game.WaitForExit(200) -and (Get-Date) -lt $start.AddSeconds(30)) {
                $game.Refresh()
                if ($game.Modules.ModuleName -contains $dll) { $loaded = $true; break }
            }
        }
        if (!$game.WaitForExit(120000)) { throw "$test timed out (PID $($game.Id))" }
        if ($game.ExitCode) { throw "$test failed with exit code $($game.ExitCode)" }
        if ($Profiles) {
            if (!$loaded) { throw "$test did not load $dll" }
            Confirm-Profile $renderer $log $offset
            Write-Host "$renderer passed ($dll)"
        }
        for ($i = 0; $i -lt $count; ++$i) {
            $shot = Get-Item -LiteralPath "$out/hl2/screenshots/vulkan_sync_${renderer}_$scene$i.tga"
            if ($shot.LastWriteTime -lt $start -or $shot.Length -lt 18) { throw "Missing capture $shot" }
            $shot.FullName
        }
    }
}
