$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf -Algorithm SHA256).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected decrypted executable'}
$out=Join-Path $root 'local/sas-wrapper-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$PSScriptRoot/Test-SasGuardInstrumentation.ps1"
    @('name,address,size','ff4_sas_api_cluster,0x08A2775C,0x700') | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'SAS wrapper cluster recompilation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    Write-SasGuardedUnit "$out/generated.cpp" "$out/guarded-generated.cpp" 'ff4_sas_api_cluster'
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-sas-wrappers.cpp" "$out/guarded-generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-sas-wrappers.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS wrapper probe compilation failed'}
    & "$out/probe-sas-wrappers.exe" $elf "$out/covered-calls.csv"
    if($LASTEXITCODE -ne 0){throw 'SAS wrapper probe behavior failed'}
}finally{$env:PATH=$previousPath}
