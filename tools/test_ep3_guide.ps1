# Verify the shipped player reference without starting the game.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..").Path
$source = "$PSScriptRoot\EP3_GUIDE.md"
$guide = Get-Content -LiteralPath $source -Raw -Encoding UTF8
$missing = @()
foreach ($cfg in 'ep3_range','ep3_field') {
    foreach ($line in Get-Content "$PSScriptRoot\$cfg.cfg") {
        if ($line -match '^\s*bind\s+"([^"]+)"\s+"([^"]+)"') {
            $key = $Matches[1]
            $action = $Matches[2]
            if (!$guide.Contains(('| **{0}** | `{1}` |' -f $key,$action))) { $missing += "$cfg.cfg $line" }
        }
    }
}
foreach ($line in Get-Content "$root\src_main\dlls\hl2_dll\ep3_range.cpp") {
    if ($line -match 'ConCommand\s+\w+\s*\(\s*"(ep3_\w+)"' -and !$guide.Contains(('`{0}`' -f $Matches[1]))) {
        $missing += $Matches[1]
    }
}
$launchers = Get-ChildItem "$root\build\EP3*.bat" -File
foreach ($bat in $launchers) {
    $cmd = Get-Content -LiteralPath $bat.FullName -Raw
    if ($cmd -notmatch '\+map\s+(\w+)') { continue }
    $map = $Matches[1]
    if (!$guide.Contains(('`{0}`' -f $bat.Name)) -or !$guide.Contains(('`map {0}`' -f $map))) {
        $missing += "$($bat.Name) -> $map"
    }
}
if ($missing.Count) { throw "Missing from EP3_GUIDE.md: $($missing -join ', ')" }
$copy = "$root\build\EP3_GUIDE.md"
if ((Get-FileHash $source).Hash -ne (Get-FileHash $copy).Hash) {
    throw 'The installed EP3_GUIDE.md is out of date.'
}
Write-Output "PASS EP3 guide (2 input profiles, range commands, $($launchers.Count) launchers)"
