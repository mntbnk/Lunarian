$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf -Algorithm SHA256).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected decrypted executable'}
$out=Join-Path $root 'local/sas-inspection'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    @('name,address,size','ff4_sas_init_wrapper,0x08A27818,0x100') | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'SAS wrapper recompilation failed'}
    # Instrument only this known wrapper's generated entry. Reject direct
    # GuestMemory operations in its body rather than silently missing a path.
    . "$PSScriptRoot/SasAotGuard.ps1"
    Write-SasGuardedUnit "$out/generated.cpp" "$out/guarded-generated.cpp" 'ff4_sas_init_wrapper'
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/test-sas-aot-memory-guard.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-sas-aot-memory-guard.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS AOT guard test compilation failed'}
    & "$out/test-sas-aot-memory-guard.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS AOT guard behavior tests failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-sas-game-init.cpp" "$out/guarded-generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-sas-game-init.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS game init probe compilation failed'}
    & "$out/probe-sas-game-init.exe" $elf
    if($LASTEXITCODE -ne 0){throw 'SAS game init probe behavior failed'}
}finally{$env:PATH=$previousPath}
