# Default tests use qa_ice. -Ravenholm runs the installed mod without loading a user save.
param([switch]$Range,[switch]$Ravenholm,[switch]$Blob,[switch]$BlobOrders,[ValidateSet("hl2","BlobNext")][string]$TestProfile="hl2")
if (($Blob -or $BlobOrders) -and ($Range -or $Ravenholm)) { throw 'Run -Blob separately in the isolated profile.' }
$ErrorActionPreference = 'Stop'
$root = Join-Path $PSScriptRoot '..\build\qa_ice\game'
$testLogs = Join-Path $PSScriptRoot '..\build\qa_ice'
$profile = $TestProfile
if ($Ravenholm) {
    $root = Join-Path $PSScriptRoot '..\build'
    $profile = 'EP3'
    $gameExe = (Resolve-Path "$root\hl2.exe").Path
    if (Get-Process hl2 -ErrorAction SilentlyContinue | Where-Object { !$_.HasExited -and $_.Path -eq $gameExe }) {
        throw 'Close the running game before starting Ravenholm tests.'
    }
}
$game = Join-Path $root $profile
$exe = Join-Path $root 'hl2.exe'
foreach ($file in $exe, "$game\bin\client.dll", "$game\bin\server.dll", "$game\scripts\weapon_icegun.txt") {
    if (!(Test-Path -LiteralPath $file)) { throw "Missing Ice Gun test runtime file $file" }
}

function Invoke-IceGunScenario($level, $name, $events, $frames, $checks) {
    $log = "$game\console.log"
    if (Test-Path $log) {
        Move-Item -LiteralPath $log -Destination "$testLogs\previous-$name.log" -Force
    }
    $lines = @('developer 1','con_notifytime 0','cl_mouseenable 0','host_framerate 15',
        'Test_RunFrame','sv_cheats 1','icegun_debug 1')
    for ($i = 1; $i -le $frames; $i++) {
        $lines += 'Test_RunFrame'
        if ($events.ContainsKey($i)) { $lines += $events[$i] }
    }
    $lines += @('echo ICEGUN_TEST_COMPLETE','quit')
    [IO.File]::WriteAllLines("$game\testscripts\icegun.txt",$lines,[Text.Encoding]::ASCII)
    $arguments = "-game $profile -ep3range " + '-novid -backgroundtest -nomouse -windowed -w 640 -h 400 ' +
        '-nosound -russian_voice -condebug -shader stdshader_dx9.dll +fps_max 150 ' +
        "+host_framerate 15 +developer 1 +con_notifytime 0 $level -TestScript icegun.txt"
    $process = Start-Process -FilePath $exe -WorkingDirectory $root -ArgumentList $arguments -WindowStyle Hidden -PassThru
    $timeout = if ($frames -gt 1000) { 190000 } else { 90000 }
    if (!$process.WaitForExit($timeout)) {
        $process.Kill()
        throw "$name timed out"
    }
    if ($process.ExitCode -ne 0) { throw "$name exited with code $($process.ExitCode)" }
    $output = Get-Content -LiteralPath $log -Raw
    Copy-Item $log "$testLogs\icegun-$name.log" -Force
    foreach ($pattern in @('ICEGUN_TEST_COMPLETE') + $checks) {
        if ($output -notmatch $pattern) { throw "$name missing expected result $pattern" }
    }
    Write-Output "PASS $name"
}

if ($Ravenholm) {
    function Test-Field($map,$iceAim,$scanAim,$material) {
        Invoke-IceGunScenario "+map $map" $map @{
            114='weaponizer_debug 1';120='status';123='ep3_status'
            136=$iceAim;141='+attack';147='ep3_status';153='-attack';163='+attack2';165='-attack2'
            171='use weapon_weaponizer';194='ep3_status';195=$scanAim;201='+reload';205='ep3_status'
            207='-reload';216='+attack';218='ep3_status';220='-attack';225='ep3_refill';233='ep3_status'
        } 254 @("map\s+:\s+$map\b",'Range model models/ep3/v_icegun.mdl sequence 3',
            'IceGun dart hit ice_sculpture','IceGun shatter','Range model models/ep3/v_weaponizer.mdl sequence 6',
            "Weaponizer scan $material 8","Weaponizer fire $material 7")
    }
    Test-Field 'unwelcome_company' 'setang 36 270 0' 'setang 6 270 0' 'Metal'
    Test-Field 'gm_warren_spectors_ravenholm' 'setang 30 45 0' 'setang 50 0 0' 'Metal'
    Test-Field 'styleguide_ravenholm_01_2_fix' 'setang 45 0 0' 'setang 65 0 0' 'Concrete'
    # Trigger the two original vehicle templates in an isolated map session.
    # The first APC's exit must dispatch the second one without a direct order.
    $corners = @('test_apc_path1','test_apc_path2','test_apc_exit')
    $corners += 0,6,7,5,1,2,17,4,14,15,16,3 | ForEach-Object { "apc_track$_" }
    $route = ($corners | ForEach-Object { "passed $_\b" }) -join '.*'
    Invoke-IceGunScenario '+map styleguide_ravenholm_01_2_fix' junctionConvoy @{
        110='developer 2';113='apc_debug 1';116='god';121='ent_fire apc_first_template ForceSpawn'
        127='ent_fire test_apc_driver GotoPathCorner test_apc_path1'
        133='noclip';136='setpos -600 -3220 -900';138='setang 29 350 0'
        188='ent_fire test_apc_driver DisableFiring';202='ent_fire test_apc_driver EnableFiring'
        206='ent_fire apc_template ForceSpawn';208='ent_fire test_apc_driver GotoPathCorner test_apc_exit'
        244='notarget';257='setpos -910 -2300 -776';259='setang 52 149 0'
        400='setpos -620 -2160 -744';402='setang -23 20 0'
        # Leave room for the driver to reverse around the van before
        # dropping the tank. The route check still requires the final stop.
        # Fire a player grenade into the left support. A forced Break
        # bypasses the damage filter and misses weapon regressions.
        684='give weapon_smg1';691='ep3_refill';704='use weapon_smg1'
        1237='setpos -658 -2286 -1002';1243='setang -38.5 35.75 0'
        1260='+attack2';1264='-attack2';1281='setang 0 24 0'
    } 1470 @('APC test_apc fired burst attachment=[1-9]',
        "(?s)$route.*PhysImpact jp_tower_impact hit watertower2_tower.*APC church_assault_apc destroyed.*jp_demo_end\.ShowHudHint")
    # Follow the normal player route without cheats for movement or forced map inputs.
    Invoke-IceGunScenario '+map styleguide_ravenholm_01_2_fix' junctionWarehouse @{
        # Leave the boarded office and descend to the warehouse floor.
        110='developer 2';116='use weapon_egon';125='setang 0 296.7 0';154='+attack'
        163='setang 6 296.7 0';174='setang 13 296.7 0';185='-attack';197='setang 0 296.7 0'
        199='+forward';232='-forward';240='setang 8 180 0';246='+forward'
        299='-forward'
        # Turn towards the valve and wait for Scooter to remove the broken wheel.
        310='setang 8 0 0';313='+forward';333='-forward';337='setang 6 238 0'
        # Open the storeroom door and enter.
        491='setang 8 153 0';496='+forward';515='-forward';524='setang 13 145 0'
        530='+forward';538='-forward';547='setang 14 112 0';552='+use'
        555='-use';584='setang 4 105 0';588='+forward';597='-forward'
        616='setang 15 0 0'
        # Take the wheel and back out before turning through the doorway.
        636='setang 17 13 0';640='+forward';645='-forward';655='setang 43 9 0'
        662='+use';665='-use';681='setang 20 4 0';684='+back'
        689='-back';694='setang 10 335 0';699='setang 9 300 0';704='setang 10 270 0'
        713='+forward';722='-forward';730='setang 8 300 0'
        # Carry it around the cage.
        761='setang 0 332 0';765='setang 0 350 0';767='+forward';791='-forward'
        800='setang 3 315 0';807='setang 3 270 0';813='+forward';831='-forward'
        837='setang 3 227 0';855='setang 2 194 0'
        # Fit the wheel and operate the valve.
        888='setang 0 220 0';894='setang 0 245 0';900='+forward';904='-forward'
        906='setang 3 270 0';908='setang 0 267 0';932='setang 6 260 0';940='setang 13 246 0'
        965='+use';970='-use'
        # Cross the floor and go up the stairs.
        1020='setang 8 90 0';1025='+forward';1045='-forward';1050='setang 4 180 0'
        1055='+forward';1076='-forward';1080='setang 0 90 0';1090='+forward'
        1100='-forward';1105='setang -10 180 0';1115='+forward';1140='-forward'
        1150='setang 4 45 0'
        # Walk to the keypad and wait for Scooter.
        1195='setang 0 90 0';1200='+forward';1207='-forward';1214='setang 6 0 0'
        1217='+forward';1245='-forward';1254='setang 9 90 0';1278='setang 10 180 0'
        1480='setang 10 90 0'
        # Crouch under the shutter and step into the yard.
        1510='+duck';1520='+forward';1540='-forward';1544='-duck'
        # Jump slightly right onto the broken catwalk. Picking up the
        # pistol starts the train and spawns the soldiers by the tracks.
        1570='setang 22 75 0';1583='+speed';1584='+forward';1587='+jump'
        1588='+duck';1591='-jump';1595='-forward';1596='-speed';1598='-duck'
        # Walk back over the near lip in case the blast carried us past the pistol.
        1604='setang 28 -104 0';1607='+forward';1615='-forward'
        1622='setang 9 68 0';1755='setang 8 103 0'
    } 1855 @('(?s)input : jp_office_link\.TurnOn\(\).*valve_lookat_trigger: scooter_break_valve_ss.BeginSequence.*input <NULL>: break_valve_logic\.Trigger\(\).*new_valve.Use.*warehouse_valve_rotator.Unlock.*new_valve.Kill',
        '(?s)warehouse_valve_rotator.Use.*steam_hurt.Disable.*scooter_works_keypad.BeginSequence.*warehouse_inside_door.Open.*Junction hint JPS_Exit.*assault_wave_1_spawn.Enable',
        'input : trainyard_combat_soundscape.Enable',
        '(?s)output: \(weapon_pistol,\) -> \(trainyard_train1,StartForward.*trainyard_train1.StartForward\(\).*combine_train_maker.Enable\(\).*trainyard_train1_path7.InPass\(\).*input trainyard_train1_path7: traincar1.DisableMotion\(\)',
        '(?s)\A(?!.*weapon_pistol\.ConstraintBroken\(\))',
        '(?s)\A(?!.*(No such sound raven_m1|Can.t find soundscape: ravenholm.m1|scooter: unknown scripted sequence|Junction hint JPS_Office|Assertion Failed))')
    # Start just beyond the timed gate and round the corner on foot.
    # No direct inputs to the NPCs, rocket target, supports or tank.
    Invoke-IceGunScenario '+map styleguide_ravenholm_01_2_fix' junctionStreet @{
        110='developer 2';148='setang 2 3 0';151='setpos 146 -4610 -1465'
        192='setang 0 -3 0';193='+forward';244='-forward';245='setang -21 79 0'
        344='setang -10 88 0'
    } 430 @('(?s)rpg_citizen_maker\.Enable.*kate_move_for_shot_ss\.BeginSequence.*w_missile.*watertower_legs_phys\.Break',
        '(?s)PhysImpact jp_street_impact hit watertower_tower.*input jp_street_hit: combine_watertower_street\.SetHealth\(0\)',
        '(?s)\A(?!.*(Assertion Failed|combine_watertower_street #\d+\) Schedule \(SCHED_COMBINE_(?:HIDE_AND_RELOAD|TAKE_COVER1)\) Failed))')
    # Approach each ambush on foot. Leave the first squad alive to
    # catch accidental reassignment by the attic maker on the way up.
    Invoke-IceGunScenario '+map styleguide_ravenholm_01_2_fix' junctionStairs @{
        110='developer 2';161='setang -14 90 0';164='setpos 530 -3300 -1370'
        169='+forward';178='-forward';179='setang -20 90 0'
        262='setang -25 90 0';264='setpos 644 -3340 -1119'
        271='+forward';296='-forward';298='setang 2 225 0'
    } 333 @('(?s)lower_stairs_combine_maker\.Enable\(\).*"lower_stairs_combine_aiss" using NPC "lower_stairs_combine".*upper_stairs_combine_maker\.Enable\(\).*"upper_stairs_combine_aiss" using NPC "upper_stairs_combine"',
        'input : rooftop_combine_maker\.Enable\(\)',
        '(?s)\A(?!.*(Assertion Failed|Can.t execute script (upper|lower)_stairs_combine_aiss|"upper_stairs_combine_aiss" using NPC "lower_stairs_combine"|upper_stairs_combine #\d+\) Schedule \(SCHED_COMBAT_WALK\) Failed))')
    # Cross the catwalk and enter the storeroom. Only the destination
    # outside the closed door should issue the initial rush order.
    Invoke-IceGunScenario '+map styleguide_ravenholm_01_2_fix' junctionCatwalk @{
        110='developer 2';165='setpos 340 -3154 -989';168='setang 0 185 0'
        171='+forward';182='-forward';206='setang 1 128 0';211='+forward'
        228='-forward';232='setang 3 35 0'
    } 288 @('(?s)upper_building_combine_maker\.Enable.*input upper_building_combine_destination: upper_combine0_aiss\.StartSchedule.*"upper_combine0_aiss" using NPC "upper_building_combine0".*input : upper_combine_aiss\.StartSchedule',
        '(?s)\A(?!.*(Assertion Failed|Can.t execute script upper_combine0?_aiss|upper_combine0_aiss" can.t find NPC|upper_building_combine0? #\d+\) Schedule \(SCHED_COMBAT_WALK\) Failed at 0|material "(snow/(blendgrasssnow001d|grassfloor003a_snow02)|decals/vinesdead_0[23])" not found))')
    # Missing Junction Point voice rules. Let the first reminder fire naturally
    # and break the actual boards. Exercise the later speakers independently.
    if (!(Test-Path "$game\scripts\talker\fall_map01_nags.txt") -and !(Test-Path "$root\hl2\scripts\talker\fall_map01_nags.txt")) {
        Invoke-IceGunScenario '+map styleguide_ravenholm_01_2_fix' junctionHints @{
            116='use weapon_egon';121='setang 0 296.7 0';241='+attack';250='setang 6 296.7 0'
            261='setang 13 296.7 0';272='-attack';276='ent_fire valve_nags TurnOn';284='ent_fire valve_nags TurnOff'
            290='ent_fire slam_nags TurnOn';297='ent_fire slam_nags TurnOff';302='ent_fire post_slam_nags TurnOn'
            310='ent_fire post_slam_nags TurnOff';316='ent_fire water_tower_nags TurnOn'
            325='ent_fire water_tower_nags TurnOff';332='ent_fire post_water_tower_nags TurnOn'
            340='ent_fire post_water_tower_nags TurnOff'
        } 550 @('(?s)Junction hint JPS_Office.*JPS_Valve.*JPS_Wall.*JPS_Passage.*JPS_Tower.*JPS_Church',
            '(?s)\A(?!.*(failed to load scripts/talker/fall_map01_nags|JPS_Office.*JPS_Office))')
    }
    return
}

if ($Blob -or $BlobOrders) {
    Invoke-IceGunScenario '+map ep3_range' blob @{
        113='blob_debug 1';120='notarget';124='setpos -80 -248 60';126='setang 42 79 0'
        133='ep3_blob';168='save blob_test_cling';201='ep3_blob_split'
    } 271 @('Range Blob ready','Blob \d+ tentacle','Blob \d+ sieve enter','Blob \d+ sieve exit',
        'Blob \d+ cling','Blob \d+ consumed','Blob \d+ split hp=200 points=16','Blob \d+ merged hp=400 points=30')
    # Save while the prey is enveloped. Use a single 300 damage Egon pulse
    # to expose the core, wait out the normal 15 seconds, then finish it.
    Invoke-IceGunScenario '+load blob_test_cling' blobRestore @{
        3='blob_debug 1';113='blob_debug 1';125='setpos -52 -160 -138';126='setang 16 90 0'
        130='use weapon_egon';150='sk_plr_dmg_egon_wide 300';167='+attack';170='-attack'
        410='sk_plr_dmg_egon_wide 100';427='+attack';440='-attack'
    } 483 @('Loading game from SAVE\\blob_test_cling','Blob \d+ consumed',
        '(?s)Blob \d+ exposed hp=100 points=5.*Blob \d+ regenerated hp=400 points=30.*Blob \d+ removed hp=0')
    Invoke-IceGunScenario '+map ep3_range' blobBrain @{
        113='blob_debug 1';117='notarget';120='setang 22 0 0';125='blob_regeneration_time 2'
        127='ep3_blob_brain';131='ent_fire ep3_blob_test EnableAutoRegeneration 0'
        170='save ep3_core';186='ent_fire ep3_blob_test EnableAutoRegeneration 1'
        201='ent_fire ep3_blob_test EnableTentacleAttack 0';204='ent_fire ep3_blob_test EnableLeap 1';208='notarget'
    } 294 @('(?s)brain exposed hp=100 points=6.*auto regen disabled.*Saving game to SAVE\\ep3_core.*auto regen enabled hp=100.*brain hidden hp=400.*tentacle disabled.*leap enabled.*leap launch.*leap hit')
    Invoke-IceGunScenario '+load ep3_core' blobBrainRestore @{
        3='blob_debug 1';113='blob_debug 1';135='ent_fire ep3_blob_test RegenerateParticles 0.5'
        141='ent_fire ep3_blob_test RegenerateParticles 1';151='ep3_blob_split'
    } 223 @('Loading game from SAVE\\ep3_core','(?s)brain hidden hp=250 points=18.*regenerated hp=400 points=30.*split hp=200.*merged hp=400',
        '(?s)\A(?!.*brain hidden.*brain hidden)')
    Invoke-IceGunScenario '+map ep3_range' blobOrders @{
        113='blob_debug 1';116='notarget';120='setang 20 20 0';127='ep3_blob_here'
        131='setang 8.3 45 0';133='ep3_blob_order';154='save ep3_move'
        198='setang 1.5 34.3 0';200='ep3_blob_order';211='save ep3_stalk'
    } 278 @('(?s)order move.*Saving game to SAVE\\ep3_move.*order arrived.*order attack.*Saving game to SAVE\\ep3_stalk.*tentacle hp.*order hit.*cling')
    Invoke-IceGunScenario '+load ep3_move' blobMoveRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 165 @('Loading game from SAVE\\ep3_move','order arrived')
    Invoke-IceGunScenario '+load ep3_stalk' blobOrderRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 186 @('Loading game from SAVE\\ep3_stalk','(?s)tentacle hp.*order hit.*cling')
    if ($BlobOrders) { return }
    Invoke-IceGunScenario '+map ep3_range' blobSpit @{
        113='blob_debug 1';121='setang 10 0 0';130='ep3_blob_here';145='save blob_test_spit'
    } 200 @('Blob spit launched=6','Blob spit impact player damage=2.50','Blob \d+ tentacle')
    Invoke-IceGunScenario '+load blob_test_spit' blobSpitRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 178 @('Loading game from SAVE\\blob_test_spit','Blob spit impact player')
    Invoke-IceGunScenario '+map ep3_range' blobWall @{
        113='blob_debug 1';117='setpos 250 0 8';127='ep3_blob';230='save blob_test_wall'
    } 276 @('(?s)Blob \d+ wall start.*Saving game to SAVE\\blob_test_wall.*Blob \d+ wall landed.*Blob \d+ contact')
    Invoke-IceGunScenario '+load blob_test_wall' blobWallRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 164 @('Loading game from SAVE\\blob_test_wall','Blob \d+ wall landed','Blob \d+ contact')
    # The rail over the south lip blocks the same maneuver.
    Invoke-IceGunScenario '+map ep3_range' blobRail @{
        113='blob_debug 1';117='setpos -52 -271 4';127='ep3_blob'
    } 276 @('Blob \d+ player','Blob spit launched','(?s)\A(?!.*Blob \d+ (wall start|contact))')
    Invoke-IceGunScenario '+map ep3_range' blobLeaper @{
        113='blob_debug 1';120='setang 22 0 0';127='ep3_blob_leaper';147='save ep3_leap_windup'
    } 191 @('(?s)leap windup hp=300.*Saving game to SAVE\\ep3_leap_windup.*leap launch.*leap hit.*leap end')
    Invoke-IceGunScenario '+load ep3_leap_windup' blobLeapRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 158 @('Loading game from SAVE\\ep3_leap_windup','(?s)leap launch.*leap hit.*leap end')
    Invoke-IceGunScenario '+map ep3_range' blobDodge @{
        113='blob_debug 1';120='setang 22 0 0';127='ep3_blob_leaper';151='+moveright';162='-moveright'
    } 195 @('(?s)leap launch.*leap end','(?s)\A(?!.*leap hit)')
    Invoke-IceGunScenario '+map ep3_range' blobSpitter @{
        113='blob_debug 1';121='setang 10 0 0';130='ep3_blob_spitter'
    } 227 @('(?s)Blob spit launched=6.*Blob spit impact player.*Blob spit launched=6','(?s)\A(?!.*Blob \d+ (tentacle|leap|cling))')
    Invoke-IceGunScenario '+map ep3_range' blobSpawner @{
        113='blob_debug 1';120='setang 12 0 0';127='ep3_blob_spawner';147='save ep3_shaking'
    } 224 @('(?s)shake windup hp=300.*tiny spawn.*tiny spawn.*tiny spawn.*shake done.*tiny hop.*tiny acid.*tiny pop')
    Invoke-IceGunScenario '+load ep3_shaking' blobShakeRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 172 @('Loading game from SAVE\\ep3_shaking','(?s)tiny spawn.*shake done.*tiny acid')
    Invoke-IceGunScenario '+map ep3_range' blobTiny @{
        113='blob_debug 1';120='setang 12 0 0';127='ep3_blob_tiny';129='ep3_blob_split'
    } 210 @('(?s)tiny spawn hp=1.*tiny split.*tiny acid.*tiny pop.*tiny acid.*tiny pop')
    Invoke-IceGunScenario '+map ep3_range' blobPipe @{
        113='blob_debug 1';125='ep3_blob_pipe';166='save ep3_pipe_test'
    } 218 @('(?s)pipe forced.*pipe enter.*pipe first arrival.*Saving game to SAVE\\ep3_pipe_test.*pipe drained.*pipe complete hp=400 points=30')
    Invoke-IceGunScenario '+load ep3_pipe_test' blobPipeRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 153 @('Loading game from SAVE\\ep3_pipe_test','(?s)pipe drained.*pipe complete hp=400 points=30')
    Invoke-IceGunScenario '+map ep3_range' blobShortcut @{
        113='blob_debug 1';117='setpos -84 -433 4';119='setang 5.8 180 0';127='ep3_blob_here'
    } 233 @('(?s)pipe shortcut.*pipe enter.*pipe complete hp=400 points=30.*tentacle')
    Invoke-IceGunScenario '+map ep3_range' blobPipeCancel @{
        113='blob_debug 1';125='ep3_blob_pipe';154='ent_fire ep3_pipe_out Disable'
        170='ent_fire ep3_pipe_out Enable';177='ep3_blob_pipe';207='ep3_blob'
    } 277 @('(?s)pipe enter.*pipe cancelled hp=400 points=30.*pipe enter.*sieve enter.*consumed','(?s)\A(?!.*pipe complete)')
    Invoke-IceGunScenario '+map ep3_range' blobFrost @{
        113='blob_debug 1';116='use weapon_icegun';120='setang 12 0 0';127='ep3_blob_spawner'
        130='setang 8 0 0';135='+attack';174='-attack';177='ep3_blob_split';180='save ep3_frost'
    } 260 @('(?s)frozen hp=300.*Saving game to SAVE\\ep3_frost.*thawed hp=300.*shake done','(?s)\A(?!.*(split hp|frozen.*tiny spawn.*thawed))')
    Invoke-IceGunScenario '+load ep3_frost' blobFrostRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 180 @('Loading game from SAVE\\ep3_frost','(?s)thawed hp=300.*shake done')
    Invoke-IceGunScenario '+map ep3_range' blobNest @{
        113='blob_debug 1';120='setang 12 0 0';127='ep3_blob_regenerator';163='save ep3_nest'
    } 285 @('(?s)nest growing.*exposed hp=100.*Saving game to SAVE\\ep3_nest.*nest ready hp=100.*nest healed hp=400 points=30.*nest ready hp=100')
    Invoke-IceGunScenario '+load ep3_nest' blobNestRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 216 @('Loading game from SAVE\\ep3_nest','(?s)nest ready hp=100.*nest healed hp=400 points=30.*nest ready hp=100')
    Invoke-IceGunScenario '+map ep3_range' blobNestDestroy @{
        113='blob_debug 1';116='use weapon_egon';118='sk_plr_dmg_egon_wide 100'
        120='setang 12 0 0';127='ep3_blob_regenerator';129='setang 6 0 0';151='+attack';173='-attack'
    } 220 @('nest destroyed','(?s)\A(?!.*nest (ready|healed))')
    Invoke-IceGunScenario '+map ep3_range' blobMine @{
        113='blob_debug 1';120='setang 22 0 0';127='ep3_blob_mine';142='save ep3_mine'
    } 222 @('(?s)mine spawn hp=5.*mine armed.*Saving game to SAVE\\ep3_mine.*mine burst drops=1[0-4]\b.*mine pop.*spit impact')
    Invoke-IceGunScenario '+load ep3_mine' blobMineRestore @{
        3='blob_debug 1';113='blob_debug 1'
    } 180 @('Loading game from SAVE\\ep3_mine','(?s)mine burst drops=1[0-4]\b.*mine pop.*spit impact','(?s)\A(?!.*mine armed)')
    Invoke-IceGunScenario '+map ep3_range' blobMineDefuse @{
        113='blob_debug 1';115='use weapon_egon';120='setang 22 0 0';127='ep3_blob_mine'
        134='setang 21 0 0';140='+attack';147='-attack';183='setang 27 0 0';187='ep3_blob_mine'
        192='+forward';201='-forward'
    } 238 @('(?s)mine armed.*mine pop hp=0.*mine armed.*mine acid.*mine pop','(?s)\A(?!.*mine burst)')
    Invoke-IceGunScenario '+map ep3_range' blobMineLaunch @{
        113='blob_debug 1';115='give weapon_physcannon';121='use weapon_physcannon';145='setang 22 0 0'
        147='ep3_blob_mine';150='setang 21 0 0';155='+attack2';159='-attack2'
        167='setang 0 0 0';170='+attack';173='-attack'
    } 217 @('(?s)mine armed.*mine held.*mine launched.*mine pop','(?s)\A(?!.*mine burst)')
    return
}

if ($Range) {
    $weapons = 'icegun','teleport','proto1','flechettegun','egon','ep3_gauss','pipebomblauncher','flamethrower','weaponizer'
    $checks = @('Range target 3 ready','Teleport launch','Teleport landed')
    $events = @{
        118='teleport_debug 1';122='ep3_refill';123='ep3_targets'
        349='use weapon_teleport';373='setang -10 0 0';378='+attack';380='-attack'
    }
    for ($i=0; $i -lt $weapons.Count; $i++) {
        $events[128+24*$i] = "use weapon_$($weapons[$i])"
        $events[147+24*$i] = 'ep3_status'
        $checks += "Range active weapon_$($weapons[$i])\b"
    }
    Invoke-IceGunScenario '+map ep3_range' range $events 427 $checks
    Invoke-IceGunScenario '+map ep3_range' streams @{
        122='weaponizer_debug 1';125='ep3_stream_debug 1';128='use weapon_weaponizer'
        149='setang 0 74 0';154='+reload';159='-reload'
        166='setang 0 106 0';168='+alt1';173='-alt1'
        181='setang 23 0 0';185='+attack2';190='-attack2';196='+attack';202='-attack'
        217='setang 0 -74 0';220='+reload';225='-reload'
        235='setang 0 -106 0';238='+reload';244='-reload'
        251='setang 23 0 0';253='+attack';257='-attack';260='+attack2';265='-attack2'
        282='setang 24 30 0';285='+reload';290='-reload';295='+attack';298='-attack'
        307='setang 0 90 0';310='+reload';315='-reload';321='+attack';324='-attack'
    } 345 @('Weaponizer scan Fire','Weaponizer scan Fuel','Flame fuel deposited','Flame ignition 1',
        'Weaponizer fire Electricity','Weaponizer fire Water','Weaponizer fire Concrete','Weaponizer fire Metal')
    Invoke-IceGunScenario '+map ep3_range' models @{
        120='ep3_status';134='setang 22 0 0';144='+attack';147='ep3_status';155='-attack'
        163='+attack2';165='ep3_status';168='-attack2';179='+reload';182='ep3_status';187='-reload'
        205='setang 0 0 0';212='use weapon_weaponizer';215='ep3_status';235='ep3_status'
        247='setang 27 0 0';252='+reload';255='ep3_status';259='-reload'
        272='setang 0 0 0';277='+attack';279='ep3_status';281='-attack'
        295='setang 0 -106 0';301='+reload';306='-reload'
        317='setang 18 0 0';323='+attack2';325='ep3_status';331='-attack2';349='ep3_status'
    } 355 @('Range model models/ep3/v_icegun.mdl sequence 0',
        'Range model models/ep3/v_icegun.mdl sequence 3','Range model models/ep3/v_icegun.mdl sequence 4',
        'Range model models/ep3/v_icegun.mdl sequence 5','Range model models/ep3/v_weaponizer.mdl sequence 1',
        'Range model models/ep3/v_weaponizer.mdl sequence 0','Range model models/ep3/v_weaponizer.mdl sequence 6',
        'Range model models/ep3/v_weaponizer.mdl sequence 3','Range model models/ep3/v_weaponizer.mdl sequence 4')
    return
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
