param(
    [string]$Blender = "$env:ProgramFiles\Blender Foundation\Blender 5.2\blender.exe",
    [string]$HL2 = "${env:ProgramFiles(x86)}\Steam\steamapps\common\Half-Life 2",
    [switch]$RebuildArt
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..").Path
$work = "$root\build\qa_ice\modelbuild"
New-Item -ItemType Directory -Force $work | Out-Null
function Invoke-ModelScript($file) {
    & $Blender --background --factory-startup --threads 6 --python-exit-code 1 --python "$PSScriptRoot\$file.py" *> "$work\$file.log"
    if ($LASTEXITCODE) { Get-Content "$work\$file.log" -Tail 16; throw "$file failed" }
}
if ($RebuildArt -or !(Test-Path "$work\..\art\cryo01.blend")) { Invoke-ModelScript blender_cryo }
if ($RebuildArt -or !(Test-Path "$work\..\art\mix02.blend")) { Invoke-ModelScript blender_weaponizer }
Invoke-ModelScript export_ep3_models
Get-Content "$work\export_ep3_models.log" | Select-String 'triangles'
foreach ($name in 'v_icegun','v_weaponizer','w_icegun','w_weaponizer') {
    Push-Location "$work\$name"
    try {
        & "$HL2\bin\studiomdl.exe" -nop4 -game "$work\content" "$work\$name\weapon.qc" *> "$work\$name.log"
        if ($LASTEXITCODE -or !(Test-Path "$work\content\models\ep3\$name.mdl")) {
            Get-Content "$work\$name.log" -Tail 18
            throw "Failed to compile $name"
        }
    } finally { Pop-Location }
}
