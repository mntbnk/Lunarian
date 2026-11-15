$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf -Algorithm SHA256).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected decrypted executable'}
$out=Join-Path $root 'local/sas-outer-render-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    @('name,address,size','ff4_sas_api_cluster,0x08A2775C,0x700','ff4_sas_render_callers,0x08A212E0,0x1B8','ff4_sas_update_controls,0x08A22494,0x1F8') | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'SAS outer caller recompilation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    Write-SasGuardedUnit "$out/generated.cpp" "$out/guarded-api.cpp" 'ff4_sas_api_cluster'
    Write-SasGuardedUnit "$out/guarded-api.cpp" "$out/guarded-callers.cpp" 'ff4_sas_render_callers'
    Write-SasGuardedUnit "$out/guarded-callers.cpp" "$out/guarded-generated.cpp" 'ff4_sas_update_controls'
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra -DFF4_SAS_GUARDED_PROBE "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-sas-outer-render.cpp" "$out/guarded-generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-sas-outer-render.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS outer render compilation failed'}
    & "$out/probe-sas-outer-render.exe" $elf
    if($LASTEXITCODE -ne 0){throw 'SAS outer render behavior failed'}
    & "$out/probe-sas-outer-render.exe" $elf --idle
    if($LASTEXITCODE -ne 0){throw 'SAS exclusive idle render behavior failed'}
    & "$out/probe-sas-outer-render.exe" $elf --timing222
    if($LASTEXITCODE -ne 0){throw 'SAS reference-timing probe failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/test-lwmutex-services.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-lwmutex-services.exe"
    if($LASTEXITCODE -ne 0){throw 'Lightweight mutex regression compilation failed'}
    & "$out/test-lwmutex-services.exe"
    if($LASTEXITCODE -ne 0){throw 'Lightweight mutex regression failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra -DFF4_SAS_GUARDED_PROBE "-I$root/external/framework-1/include" "$PSScriptRoot/test-sas-idle-render.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-sas-idle-render.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS idle-event tests compilation failed'}
    & "$out/test-sas-idle-render.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS idle-event tests failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/test-sas-vag-timing.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-sas-vag-timing.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS VAG timing tests compilation failed'}
    & "$out/test-sas-vag-timing.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS VAG timing tests failed'}
}finally{$env:PATH=$previousPath}
