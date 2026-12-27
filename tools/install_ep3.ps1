param([ValidateSet("Debug","Release")][string]$Configuration = "Debug")
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..").Path
$build = "$root\build"
$qa = "$build\qa_ice"
$mod = "$build\EP3"
$assets = "$qa\modelbuild\content"
if (!(Test-Path "$build\hl2.exe")) { throw "Missing base game" }
foreach ($subdir in '','bin','cfg','maps','maps\graphs','sound','sound\ep3','models','models\ep3','materials','materials\ep3','scripts','resource','save','testscripts','screenshots') {
    $dir = Join-Path $mod $subdir
    if (!(Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
    if ((Get-Item -LiteralPath $dir).LinkType) { throw "Unexpected shared folder $dir" }
}
# A crashed game may still have the client mapped even after its window closed.
# Check the entire pair before updating any content for the new protocol.
foreach ($source in "$qa\$Configuration\client.dll","$qa\$Configuration\server.dll","$build\hl2\bin\GameUI.dll") {
    if (!(Test-Path -LiteralPath $source -PathType Leaf)) { throw "Missing game library $source" }
    $target = Join-Path "$mod\bin" (Split-Path -Leaf $source)
    if (Test-Path -LiteralPath $target) {
        try {
            $handle = [IO.File]::Open($target,'Open','ReadWrite','None')
            $handle.Dispose()
        } catch { throw "Cannot update $target. Close EP3 before installation. $($_.Exception.Message)" }
    }
}
& "$PSScriptRoot\install_ep3_nest.ps1"
$weapons = 'icegun','teleport','proto1','flechettegun','egon','ep3_gauss','pipebomblauncher','flamethrower','weaponizer'
foreach ($name in 'v_icegun','v_weaponizer','w_icegun','w_weaponizer') {
    foreach ($extension in 'mdl','vvd','dx90.vtx','dx80.vtx','sw.vtx') {
        Copy-Item -LiteralPath "$assets\models\ep3\$name.$extension" -Destination "$mod\models\ep3" -Force
    }
}
Copy-Item "$assets\materials\ep3\trim.vmt","$assets\materials\ep3\instrument.vmt","$assets\materials\ep3\instrument.vtf" -Destination "$mod\materials\ep3" -Force
foreach ($key in $weapons) {
    Copy-Item -LiteralPath "$root\game\hl2\scripts\weapon_$key.txt" -Destination "$mod\scripts" -Force
}
Copy-Item "$root\game\hl2\scripts\cancelled*.txt" "$mod\scripts" -Force
# The keypad animation emits Buttons.snd27. Prefer its actual Orange Box wave
# and keep an existing local lever sound usable on builds without the extract.
$lever = @("$qa\game\ob_content\sound\buttons\lever7.wav","$build\hl2\sound\buttons\lever7.wav",
           "$build\hl2\sound\buttons\lever8.wav") | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (!$lever) { throw 'No lever sound for the Junction Point keypad' }
Copy-Item -LiteralPath $lever -Destination "$mod\sound\ep3\keypad.wav" -Force
foreach ($language in 'russian','english') {
    $file = "EP3Hints_$language.txt"
    $hints = [IO.File]::ReadAllText("$PSScriptRoot\$file",[Text.Encoding]::UTF8)
    [IO.File]::WriteAllText("$mod\resource\$file",$hints,[Text.Encoding]::Unicode)
}
Copy-Item "$root\src_main\cl_dll\hl2_hud\HudWeaponIcons.res" "$mod\resource" -Force
Copy-Item "$qa\game\hl2\maps\ep3_range.bsp" "$mod\maps" -Force
Copy-Item "$PSScriptRoot\ep3_range.cfg","$PSScriptRoot\ep3_field.cfg" "$mod\cfg" -Force
Copy-Item "$build\hl2\bin\GameUI.dll" "$mod\bin" -Force
foreach ($name in 'client','server') {
    Copy-Item "$qa\$Configuration\$name.dll" "$mod\bin" -Force
}
Copy-Item "$PSScriptRoot\EP3.bat" $build -Force

# Keep the isolated regression profile on the same assets and scripts as the playable mod.
& "$PSScriptRoot\prepare_ep3_content.ps1"
$testGame = "$qa\game\hl2"
foreach ($kind in 'models','materials') {
    Copy-Item "$mod\$kind\ep3\*" "$testGame\$kind\ep3" -Force
}
Copy-Item "$mod\scripts\cancelled*.txt","$mod\scripts\weapon_icegun.txt","$mod\scripts\weapon_weaponizer.txt" "$testGame\scripts" -Force
Copy-Item -LiteralPath "$PSScriptRoot\EP3_GUIDE.md" -Destination "$build\EP3_GUIDE.md" -Force
