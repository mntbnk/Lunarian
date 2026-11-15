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
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/inspect-pointer-words.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/inspect-pointer-words.exe"
    if($LASTEXITCODE -ne 0){throw 'Clock pointer inspection compilation failed'}
    & "$out/inspect-pointer-words.exe" $elf 0880F838 > "$out/argument-entry-pointer-words.csv"
    if($LASTEXITCODE -ne 0){throw 'Clock pointer inspection failed'}
    $words=@(Import-Csv -LiteralPath "$out/argument-entry-pointer-words.csv" | Where-Object {$_.kind -eq 'word'})
    if($words.Count -ne 1 -or $words[0].site -ne '0x08A30E5C' -or $words[0].value -ne '0x0880F838' -or $words[0].relocated32 -ne 'true' -or $words[0].executable_section -ne 'false'){
        throw 'Clock stored-pointer map differs from reviewed executable'
    }
    & "$out/inspect-pointer-words.exe" $elf 089228A4 > "$out/dispatcher-pointer-words.csv"
    if($LASTEXITCODE -ne 0){throw 'Virtual dispatcher pointer inspection failed'}
    $virtualWords=@(Import-Csv -LiteralPath "$out/dispatcher-pointer-words.csv" | Where-Object {$_.kind -eq 'word'})
    if($virtualWords.Count -ne 1 -or $virtualWords[0].site -ne '0x08AF2500' -or $virtualWords[0].relocated32 -ne 'true'){
        throw 'Virtual dispatcher pointer map differs from reviewed executable'
    }
    & "$out/inspect-pointer-words.exe" $elf 08A30E30 50 > "$out/table-address-references.csv"
    if($LASTEXITCODE -ne 0){throw 'Clock table address inspection failed'}
    $pairs=@(Import-Csv -LiteralPath "$out/table-address-references.csv" | Where-Object {$_.kind -eq 'encoded_pair'})
    if($pairs.Count -ne 2 -or $pairs[0].site -ne '0x08922990' -or $pairs[0].value -ne '0x08A30E40' -or
       $pairs[1].site -ne '0x089229EC' -or $pairs[1].value -ne '0x08A30E58' -or @($pairs | Where-Object {$_.matching_base -ne 'true'}).Count){
        throw 'Clock dispatch address map differs from reviewed executable'
    }
    foreach($item in @(@('set-clock','08A2F4D8','0x088F0FF0'),@('get-cpu','08A2F4E0','0x088F0FD0'),@('clock-wrapper','088F0FC4','0x0880F848'),@('command-loop','08922CBC','0x089262FC'))){
        $report=Join-Path $out ($item[0]+'-callers.csv')
        & "$out/inspect-calls.exe" $elf $item[1] > $report
        if($LASTEXITCODE -ne 0){throw 'Clock call inspection failed'}
        $calls=@(Import-Csv -LiteralPath $report)
        if($calls.Count -ne 1 -or $calls[0].call_site -ne $item[2] -or $calls[0].relocated_mips26 -ne 'true'){throw 'Clock caller map differs from reviewed executable'}
    }
    foreach($range in @(@('argument-caller','0880F838','A'),@('clock-wrapper','088F0FC4','11'),@('argument-reader','089236E0','25'),@('dispatcher','089228A4','7C'),@('command-loop','08922CBC','7E'))){
        & "$root/build/framework/dump_function.exe" $elf $range[1] $range[2] > "$out/$($range[0])-disassembly.txt"
        if($LASTEXITCODE -ne 0){throw 'Clock disassembly failed'}
    }
    $entryReport=Join-Path $out 'argument-entry-callers.csv'
    & "$out/inspect-calls.exe" $elf 0880F838 > $entryReport
    if($LASTEXITCODE -ne 0 -or @(Import-Csv -LiteralPath $entryReport).Count -ne 0){throw 'Clock argument entry direct-call map differs from reviewed executable'}
    @('name,address,size','ff4_power_argument_caller,0x0880F838,0x28','ff4_power_clock_wrapper,0x088F0FC4,0x44','ff4_power_read_argument,0x089236E0,0x94','ff4_power_dispatcher,0x089228A4,0x1F0','ff4_power_read_word,0x08922C84,0x38','ff4_power_command_loop,0x08922CBC,0x1F8','ff4_power_end_command,0x08923934,0x8') | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'Clock path recompilation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    Write-SasGuardedUnit "$out/generated.cpp" "$out/guarded-caller.cpp" 'ff4_power_argument_caller'
    Write-SasGuardedUnit "$out/guarded-caller.cpp" "$out/guarded-wrapper.cpp" 'ff4_power_clock_wrapper'
    Write-SasGuardedUnit "$out/guarded-wrapper.cpp" "$out/guarded-reader.cpp" 'ff4_power_read_argument'
    Write-SasGuardedUnit "$out/guarded-reader.cpp" "$out/guarded-dispatcher.cpp" 'ff4_power_dispatcher'
    Write-SasGuardedUnit "$out/guarded-dispatcher.cpp" "$out/guarded-word.cpp" 'ff4_power_read_word'
    Write-SasGuardedUnit "$out/guarded-word.cpp" "$out/guarded-loop.cpp" 'ff4_power_command_loop'
    # Reviewed two-instruction leaf: jr ra; ori v0, zero, 4. No memory access.
    Write-SasGuardedUnit "$out/guarded-loop.cpp" "$out/guarded-generated.cpp" 'ff4_power_end_command' -AllowMemoryless
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-power-clock.cpp" "$out/guarded-generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-power-clock.exe"
    if($LASTEXITCODE -ne 0){throw 'Clock path probe compilation failed'}
    & "$out/probe-power-clock.exe" $elf
    if($LASTEXITCODE -ne 0){throw 'Clock path probe behavior failed'}
    foreach($opcode in @('80','180','stream')){
        & "$out/probe-power-clock.exe" $elf $opcode
        if($LASTEXITCODE -ne 0){throw 'Indirect clock dispatch behavior failed'}
    }
}finally{$env:PATH=$previousPath}
