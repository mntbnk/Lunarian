$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf -Algorithm SHA256).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected decrypted executable'}
$out=Join-Path $root 'local/power-clock-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/inspect-sas-calls.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/inspect-calls.exe"
    if($LASTEXITCODE -ne 0){throw 'Clock call inspection compilation failed'}
    foreach($item in @(@('set-clock','08A2F4D8','0x088F0FF0'),@('get-cpu','08A2F4E0','0x088F0FD0'),@('clock-wrapper','088F0FC4','0x0880F848'))){
        $report=Join-Path $out ($item[0]+'-callers.csv')
        & "$out/inspect-calls.exe" $elf $item[1] > $report
        if($LASTEXITCODE -ne 0){throw 'Clock call inspection failed'}
        $calls=@(Import-Csv -LiteralPath $report)
        if($calls.Count -ne 1 -or $calls[0].call_site -ne $item[2] -or $calls[0].relocated_mips26 -ne 'true'){throw 'Clock caller map differs from reviewed executable'}
    }
    foreach($range in @(@('argument-caller','0880F838','A'),@('clock-wrapper','088F0FC4','11'),@('argument-reader','089236E0','25'))){
        & "$root/build/framework/dump_function.exe" $elf $range[1] $range[2] > "$out/$($range[0])-disassembly.txt"
        if($LASTEXITCODE -ne 0){throw 'Clock disassembly failed'}
    }
    $entryReport=Join-Path $out 'argument-entry-callers.csv'
    & "$out/inspect-calls.exe" $elf 0880F838 > $entryReport
    if($LASTEXITCODE -ne 0 -or @(Import-Csv -LiteralPath $entryReport).Count -ne 0){throw 'Clock argument entry direct-call map differs from reviewed executable'}
    @('name,address,size','ff4_power_argument_caller,0x0880F838,0x28','ff4_power_clock_wrapper,0x088F0FC4,0x44','ff4_power_read_argument,0x089236E0,0x94') | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'Clock path recompilation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    Write-SasGuardedUnit "$out/generated.cpp" "$out/guarded-caller.cpp" 'ff4_power_argument_caller'
    Write-SasGuardedUnit "$out/guarded-caller.cpp" "$out/guarded-wrapper.cpp" 'ff4_power_clock_wrapper'
    Write-SasGuardedUnit "$out/guarded-wrapper.cpp" "$out/guarded-generated.cpp" 'ff4_power_read_argument'
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-power-clock.cpp" "$out/guarded-generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-power-clock.exe"
    if($LASTEXITCODE -ne 0){throw 'Clock path probe compilation failed'}
    & "$out/probe-power-clock.exe" $elf
    if($LASTEXITCODE -ne 0){throw 'Clock path probe behavior failed'}
}finally{$env:PATH=$previousPath}
