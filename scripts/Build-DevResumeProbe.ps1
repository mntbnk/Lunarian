param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-UmdCallbackSleepProbe.ps1" -IsoPath $IsoPath
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$elf = Join-Path $root 'local/decrypted/main.elf'
$out = Join-Path $root 'local/dev-resume-probe'
New-Item -ItemType Directory -Force $out | Out-Null
Get-Content "$root/local/umd-callback-sleep-probe/functions.csv" | Set-Content "$out/functions.csv"
'utility_module_id,0x0891D32C,0x2C' | Add-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'DevModule resume generation failed' }
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/dev-resume-probe.exe"
if ($LASTEXITCODE -ne 0) { throw 'DevModule resume compilation failed' }
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$root/local/umd-callback-sleep-probe/umd-callback-sleep-probe.exe" $elf --dev-resume
    if ($LASTEXITCODE -ne 10) { throw 'DevModule pre-mapper checkpoint failed' }
    & "$out/dev-resume-probe.exe" $elf --dev-resume
    if ($LASTEXITCODE -ne 10) { throw 'DevModule resume execution probe failed' }
} finally { $env:FF4_ISO_PATH=$previousIsoPath }
