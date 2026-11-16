$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected executable'}
$capture=Join-Path $root 'local/atrac-manager-context/ram.bin'
if(!(Test-Path -LiteralPath $capture)){throw 'Run Build-AtracManagerContextProbe.ps1 first to capture checked native boot RAM'}
$out=Join-Path $root 'local/output2-reserve-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$PSScriptRoot/Test-Output2Channel.ps1"
    @('name,address,size','output_setup,0x0892C4EC,0xC8','output_sdk_init,0x08A1E944,0x100','output_sas_init,0x08A27818,0x100') | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'Output setup generation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    $inputPath="$out/generated.cpp"
    foreach($unit in Import-Csv -LiteralPath "$out/functions.csv"){
        $outputPath="$out/guarded-$($unit.name).cpp"
        Write-SasGuardedUnit $inputPath $outputPath $unit.name
        $inputPath=$outputPath
    }
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-output2-reserve.cpp" $inputPath "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-output2-reserve.exe"
    if($LASTEXITCODE -ne 0){throw 'Output reserve compilation failed'}
    & "$out/probe-output2-reserve.exe" $elf $capture
    if($LASTEXITCODE -ne 0){throw 'Native output reserve behavior failed'}
}finally{$env:PATH=$previousPath}
