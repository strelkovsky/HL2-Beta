# Reproduce the playable EP3 build in the hidden BlobNext profile.
# Never copy user settings, saves, screenshots or test logs.
param([switch]$CheckOnly)
$ErrorActionPreference = 'Stop'
$build = (Resolve-Path "$PSScriptRoot\..\build").Path
$source = "$build\EP3"
$game = "$build\qa_ice\game"
$dest = "$game\BlobNext"
if (!(Test-Path -LiteralPath "$game\hl2.exe")) { throw "Missing isolated runtime at $game" }
if (!$CheckOnly -and (Get-Process hl2 -ErrorAction SilentlyContinue | Where-Object { !$_.HasExited -and $_.Path -eq "$game\hl2.exe" })) {
    throw 'The isolated game is in use.'
}
$files = @('bin\client.dll','bin\server.dll','bin\GameUI.dll','cfg\ep3_field.cfg','cfg\ep3_range.cfg',
    'resource\HudWeaponIcons.res','resource\EP3Hints_english.txt','resource\EP3Hints_russian.txt',
    'maps\ep3_range.bsp','sound\ep3\keypad.wav','models\props_hive\nest_sm_flat.mdl',
    'materials\models\props_hive\nest_sm_flat_albedo.vmt')
foreach ($mask in 'scripts\cancelled*.txt','scripts\weapon_*.txt','models\ep3\*','materials\ep3\*',
    'models\props_hive\nest_sm_flat.*','materials\models\props_hive\nest_sm_flat_*') {
    $items = Get-ChildItem "$source\$mask" -File
    if (!$items) { throw "Missing EP3 files for $mask" }
    foreach ($item in $items) { $files += $item.FullName.Substring($source.Length+1) }
}
$files = @($files | Sort-Object -Unique)
foreach ($file in $files) {
    if (!(Test-Path -LiteralPath "$source\$file" -PathType Leaf)) { throw "Missing installed EP3 file $file" }
}
foreach ($subdir in '','bin','cfg','maps','maps\graphs','sound','sound\ep3','models','models\ep3','models\props_hive',
    'materials','materials\ep3','materials\models','materials\models\props_hive','scripts','resource','save','testscripts','screenshots') {
    $dir = Join-Path $dest $subdir
    if (!$CheckOnly -and !(Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
    if ((Get-Item -LiteralPath $dir).LinkType) { throw "Unexpected shared folder $dir" }
}
foreach ($file in $files) {
    $target = "$dest\$file"
    if ((Test-Path -LiteralPath $target) -and (Get-Item -LiteralPath $target).LinkType) { throw "Unexpected link at $target" }
    if (!$CheckOnly) { Copy-Item -LiteralPath "$source\$file" -Destination $target -Force }
    if ((Get-FileHash -LiteralPath "$source\$file").Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
        throw "BlobNext differs from EP3 at $file"
    }
}
Write-Output "PASS BlobNext matches EP3 ($($files.Count) files)"
