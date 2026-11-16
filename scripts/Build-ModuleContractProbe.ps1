param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
& "$PSScriptRoot/Build-DevResumeProbe.ps1" -IsoPath $IsoPath
$bin=Join-Path $root 'tools/w64devkit/bin'
$env:PATH="$bin;$env:PATH"
$out=Join-Path $root 'local/module-contract-probe'
$fixture=Join-Path $root 'local/codec-fixtures'
New-Item -ItemType Directory -Force $out,$fixture | Out-Null
# The preceding chain verifies the user's exact ISO; keep the private sample
# under local/, never in source or a public test fixture.
& 7z x (Resolve-Path -LiteralPath $IsoPath).Path "-o$fixture" 'PSP_GAME\SND0.AT3' -y
if($LASTEXITCODE -ne 0){throw 'Private codec sample extraction failed'}
& "$PSScriptRoot/Test-MemoryAtrac.ps1" -SamplePath "$fixture/PSP_GAME/SND0.AT3"
& "$PSScriptRoot/Inspect-ArchiveAudio.ps1" -IsoPath $IsoPath
& "$PSScriptRoot/Test-BufferedAtrac.ps1"
& "$PSScriptRoot/Test-AtracBufferInterface.ps1"
& "$PSScriptRoot/Test-AtracDecodeJob.ps1"
& "$PSScriptRoot/Test-AtracSetDataJob.ps1"
& "$PSScriptRoot/Build-AtracSetupProbe.ps1"
& "$PSScriptRoot/Test-AtracIdleDecode.ps1"
& "$PSScriptRoot/Build-AtracManagerContextProbe.ps1"
& "$PSScriptRoot/Build-PlayerConstructionProbe.ps1"
& "$PSScriptRoot/Build-Output2ReserveProbe.ps1"
& "$PSScriptRoot/Test-Output2Idle.ps1"
& "$PSScriptRoot/Test-Output2Timeline.ps1"
& "$PSScriptRoot/Test-Output2TimedIdle.ps1"
& "$PSScriptRoot/Test-SasPcmMixer.ps1"
& "$PSScriptRoot/Test-VagDecoder.ps1"
& "$PSScriptRoot/Test-SasEnvelope.ps1"
& "$PSScriptRoot/Test-SasVoices.ps1"
& "$PSScriptRoot/Test-SasQuantization.ps1"
& "$PSScriptRoot/Test-SasEnvelopeControls.ps1"
& "$PSScriptRoot/Test-SasCoreServices.ps1"
& "$PSScriptRoot/Build-SasGameInitProbe.ps1"
& "$PSScriptRoot/Build-SasHostCoreProbe.ps1"
& "$PSScriptRoot/Build-SasOuterRenderProbe.ps1"
& "$PSScriptRoot/Build-PowerClockProbe.ps1"
& "$PSScriptRoot/Build-BootScriptProbe.ps1"
& "$PSScriptRoot/Test-SasRenderJob.ps1"
& "$PSScriptRoot/Inspect-SasMemory.ps1"
& "$PSScriptRoot/Inspect-SasCallsites.ps1"
& "$bin/g++.exe" -std=c++20 "-I$root/external/framework-1/include" "$PSScriptRoot/test-utility-modules.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-utility-modules.exe"
if($LASTEXITCODE -ne 0){throw 'Module contract test compilation failed'}
& "$out/test-utility-modules.exe"
if($LASTEXITCODE -ne 0){throw 'Module contract tests failed'}
& "$bin/g++.exe" -std=c++20 -O0 -DFF4_MEDIA_PROBE -DFF4_MODULE_CONTRACT "-I$root/external/framework-1/include" "$PSScriptRoot/boot-probe.cpp" "$root/local/dev-resume-probe/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -lbcrypt -o "$out/module-contract-probe.exe"
if($LASTEXITCODE -ne 0){throw 'Module contract native compilation failed'}
$previousIsoPath=$env:FF4_ISO_PATH
try {
    $env:FF4_ISO_PATH=(Resolve-Path -LiteralPath $IsoPath).Path
    & "$out/module-contract-probe.exe" "$root/local/decrypted/main.elf" --dev-resume
    if($LASTEXITCODE -ne 10){throw 'Module contract native checkpoint failed'}
}finally{$env:FF4_ISO_PATH=$previousIsoPath}
