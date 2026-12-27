# Run only against the isolated CancelledEpisodes game directory.
# The separate save, log and test script stay under build\qa_ice.
$ErrorActionPreference = 'Stop'
$root = Join-Path $PSScriptRoot '..\build\qa_ice\game'
$game = Join-Path $root 'hl2'
$exe = Join-Path $root 'hl2.exe'
foreach ($file in $exe, "$game\bin\client.dll", "$game\bin\server.dll", "$game\scripts\weapon_icegun.txt") {
    if (!(Test-Path -LiteralPath $file)) { throw "Missing Ice Gun test runtime file $file" }
}

function Invoke-IceGunScenario($level, $name, $events, $frames, $checks) {
    $log = "$game\console.log"
    if (Test-Path $log) {
        Move-Item -LiteralPath $log -Destination "$root\..\previous-$name.log" -Force
    }
    $lines = @('developer 1','con_notifytime 0','cl_mouseenable 0','host_framerate 15',
        'Test_RunFrame','sv_cheats 1','icegun_debug 1')
    for ($i = 1; $i -le $frames; $i++) {
        $lines += 'Test_RunFrame'
        if ($events.ContainsKey($i)) { $lines += $events[$i] }
    }
    $lines += @('echo ICEGUN_TEST_COMPLETE','quit')
    [IO.File]::WriteAllLines("$game\testscripts\icegun.txt",$lines,[Text.Encoding]::ASCII)
    $arguments = '-game hl2 -novid -backgroundtest -nomouse -windowed -w 640 -h 400 ' +
        '-nosound -russian_voice -condebug -shader stdshader_dx9.dll +fps_max 150 ' +
        "+host_framerate 15 +developer 1 +con_notifytime 0 $level -TestScript icegun.txt"
    $process = Start-Process -FilePath $exe -WorkingDirectory $root -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit(90000)) {
        $process.Kill()
        throw "$name timed out"
    }
    if ($process.ExitCode -ne 0) { throw "$name exited with code $($process.ExitCode)" }
    $output = Get-Content -LiteralPath $log -Raw
    Copy-Item $log "$root\..\icegun-$name.log" -Force
    foreach ($pattern in @('ICEGUN_TEST_COMPLETE') + $checks) {
        if ($output -notmatch $pattern) { throw "$name missing expected result $pattern" }
    }
    Write-Output "PASS $name"
}

$give = @{127='give weapon_icegun';131='use weapon_icegun'}
$map = '+map d3_c17_12b'
Invoke-IceGunScenario $map wall ($give + @{
    144='setang 34 176 0';148='save ice_ready';151='+attack';158='setang 24 176 0'
    161='setang 14 176 0';164='setang 4 176 0';167='setang -8 176 0';171='-attack'
    175='setang 10 176 0';190='+attack2';191='-attack2';195='save ice_test_delay'
}) 232 @('IceGun stroke=1 cells=60','IceGun dart hit ice_sculpture','IceGun shatter stroke=1',
    'IceGun regen darts=10','IceGun page gone stroke=1')
Invoke-IceGunScenario '+load ice_test_delay' restore @{140='status'} 170 @(
    'IceGun restored page stroke=1','IceGun page gone stroke=1')
Invoke-IceGunScenario $map freeze ($give + @{
    144='setang 36 176 0';146='npc_create npc_combine_s';148='setang 12 176 0'
    153='+attack';184='-attack';191='+attack2';194='-attack2'
}) 218 @('IceGun statue formed','IceGun dart hit ice_statue','IceGun statue shattered')
