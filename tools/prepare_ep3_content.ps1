# Reserve local ep3 folders without following the range's shared content junctions.
$ErrorActionPreference = 'Stop'
$build = (Resolve-Path "$PSScriptRoot\..\build").Path
$game = "$build\qa_ice\game\hl2"
foreach ($folder in 'qa_ice','qa_ice\game','qa_ice\game\hl2') {
    if ((Get-Item -LiteralPath "$build\$folder").LinkType) { throw "Unexpected link at $folder" }
}
foreach ($kind in 'models','materials') {
    $source = "$build\hl2\$kind"
    $dest = "$game\$kind"
    $item = Get-Item -LiteralPath $dest
    if ($item.LinkType) {
        if ($item.LinkType -ne 'Junction' -or [string]$item.Target -ne $source) {
            throw "Unexpected shared path $dest"
        }
        $stage = "$game\$kind.local"
        if ((Test-Path $stage) -or (Test-Path "$dest.shared")) { throw "Check previous staging for $kind" }
        New-Item -ItemType Directory -Path $stage | Out-Null
        foreach ($child in Get-ChildItem -LiteralPath $source -Force) {
            if ($child.Name -eq 'ep3') { continue }
            if ($child.PSIsContainer) {
                New-Item -ItemType Junction -Path "$stage\$($child.Name)" -Target $child.FullName | Out-Null
            } else {
                Copy-Item -LiteralPath $child.FullName -Destination $stage
            }
        }
        Rename-Item -LiteralPath $dest -NewName "$kind.shared"
        try { Rename-Item -LiteralPath $stage -NewName $kind }
        catch {
            Rename-Item -LiteralPath "$dest.shared" -NewName $kind
            throw
        }
    }
    if ((Get-Item -LiteralPath $dest).LinkType) { throw "Refusing to install into $dest" }
    if (!(Test-Path "$dest\ep3")) { New-Item -ItemType Directory -Path "$dest\ep3" | Out-Null }
    if ((Get-Item -LiteralPath "$dest\ep3").LinkType) { throw "Unexpected EP3 link" }
}
