# EP3 uses the small Episode Two hive. Keep the model and its materials local to the mod.
param([ValidateSet("EP3","BlobNext")][string]$Profile = "EP3")
$ErrorActionPreference = 'Stop'
$build = (Resolve-Path "$PSScriptRoot\..\build").Path
$game = "$build\qa_ice\game"
$dest = if ($Profile -eq "EP3") { "$build\EP3" } else { "$game\$Profile" }
foreach ($subdir in '','models','models\props_hive','materials','materials\models','materials\models\props_hive') {
    $dir = Join-Path $dest $subdir
    if (!(Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Path $dir | Out-Null }
    if ((Get-Item -LiteralPath $dir).LinkType) { throw "Unexpected shared folder $dir" }
}
foreach ($ext in 'mdl','vvd','dx80.vtx','dx90.vtx','sw.vtx') {
    Copy-Item -LiteralPath "$game\ob_content\models\props_hive\nest_sm_flat.$ext" "$dest\models\props_hive" -Force
}
foreach ($ext in 'albedo.vmt','albedo.vtf','normal.vtf') {
    Copy-Item -LiteralPath "$game\ob_content\materials\models\props_hive\nest_sm_flat_$ext" "$dest\materials\models\props_hive" -Force
}
