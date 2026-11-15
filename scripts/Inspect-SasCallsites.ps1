param([string]$Target)
$ErrorActionPreference='Stop'
if($Target -and $Target -notmatch '^(0x)?[0-9A-Fa-f]{8}$'){throw 'Target must be an eight-digit hexadecimal address'}
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf -Algorithm SHA256).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){
    throw 'Decrypted game executable differs from the inspected USA dump'
}
$bin=Join-Path $root 'tools/w64devkit/bin'
$out=Join-Path $root 'local/sas-inspection'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/inspect-sas-calls.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/inspect-sas-calls.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS inspection compilation failed'}
    $report=if($Target){Join-Path $out ("target-"+($Target -replace '^0x','').ToUpperInvariant()+'.csv')}else{Join-Path $out 'direct-calls.csv'}
    if($Target){& "$out/inspect-sas-calls.exe" $elf $Target > $report}
    else{& "$out/inspect-sas-calls.exe" $elf > $report}
    if($LASTEXITCODE -ne 0){throw 'SAS call-site inspection failed'}
    $calls=Import-Csv -LiteralPath $report
    if(-not $Target -and ($calls.Count -ne 24 -or @($calls.nid | Sort-Object -Unique).Count -ne 18 -or
        @($calls | Where-Object {$_.relocated_mips26 -ne 'true'}).Count)){
        throw 'Direct SAS call map differs from the reviewed executable baseline'
    }
    if($Target){$calls | ForEach-Object {"$($_.call_site) -> $($_.stub)"}}
    else{$calls | Group-Object nid | Sort-Object Name | ForEach-Object {"$($_.Name): $($_.Count) direct calls"}}
    foreach($range in @(@('init-wrapper','08A27818','40'),@('init-caller','08A1E944','18'),@('outer-caller','0892C4EC','D'))){
        & "$root/build/framework/dump_function.exe" $elf $range[1] $range[2] > "$out/$($range[0])-disassembly.txt"
        if($LASTEXITCODE -ne 0){throw 'SAS context disassembly failed'}
    }
}finally{$env:PATH=$previousPath}
