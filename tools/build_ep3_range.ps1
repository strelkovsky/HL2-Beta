param([string]$HL2 = "${env:ProgramFiles(x86)}\Steam\steamapps\common\Half-Life 2")
$ErrorActionPreference = 'Stop'
$root = Resolve-Path "$PSScriptRoot\.."
$work = "$root\build\qa_ice\map"
$maps = "$root\build\qa_ice\game\hl2\maps"
New-Item -ItemType Directory -Force $work,$maps | Out-Null
python "$PSScriptRoot\make_ep3_range.py" "$work\ep3_range.vmf"
if ($LASTEXITCODE) {throw 'VMF generation failed'}
Push-Location $work
try {
    foreach ($tool in 'vbsp','vvis','vrad') {
        $options = @('-game',"$HL2\hl2")
        if ($tool -eq 'vrad') { $options = @('-ldr','-bounce','2','-threads','6') + $options }
        if ($tool -eq 'vvis') { $options = @('-fast','-threads','6') + $options }
        & "$HL2\bin\$tool.exe" @options "$work\ep3_range" *> "$work\$tool.log"
        if ($LASTEXITCODE) { throw "$tool failed. See $work\$tool.log" }
    }
    python "$PSScriptRoot\pack_ep3_range.py" "$work\ep3_range.bsp" "$maps\ep3_range.bsp"
    if ($LASTEXITCODE) {throw 'BSP packing failed'}
} finally {
    Pop-Location
}
