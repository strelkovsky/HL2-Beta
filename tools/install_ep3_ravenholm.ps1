param([string]$Archives = "$PSScriptRoot\..\build\qa_ice\ravenholm")
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..").Path
$build = "$root\build"
$mod = "$build\EP3"
$converted = "$build\qa_ice\ravenholm\converted"
if (!(Test-Path "$mod\maps\ep3_range.bsp")) { throw 'Install EP3 first' }
foreach ($subdir in 'EP3','EP3\maps','EP3\cfg','EP3\bin') {
    if ((Get-Item -LiteralPath "$build\$subdir").LinkType) { throw "Unexpected shared folder $subdir" }
}
python -B "$PSScriptRoot\install_ravenholm.py" --archives "$Archives" --dest "$converted"
if ($LASTEXITCODE) { throw 'Ravenholm conversion failed' }
foreach ($name in 'server','client') {
    $from = "$build\qa_ice\Debug\$name.dll"
    if ((Get-FileHash $from).Hash -ne (Get-FileHash "$mod\bin\$name.dll").Hash) {
        Copy-Item $from "$mod\bin" -Force
    }
}
Copy-Item "$PSScriptRoot\ep3_field.cfg" "$mod\cfg" -Force
$template = Get-Content -LiteralPath "$PSScriptRoot\EP3.bat" -Raw
$maps = [ordered]@{
    'Ravenholm' = 'gm_warren_spectors_ravenholm'
    'Unwelcome_Company' = 'unwelcome_company'
    'Junction_Point' = 'styleguide_ravenholm_01_2_fix'
}
foreach ($entry in $maps.GetEnumerator()) {
    Copy-Item -LiteralPath "$converted\$($entry.Value).bsp" -Destination "$mod\maps" -Force
    $file = "$build\EP3_$($entry.Key).bat"
    [IO.File]::WriteAllText($file,$template.Replace('ep3_range',$entry.Value),[Text.Encoding]::ASCII)
    Write-Output $file
}
Copy-Item -LiteralPath "$PSScriptRoot\EP3_GUIDE.md" -Destination "$build\EP3_GUIDE.md" -Force
