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
    foreach($unit in @('test-sas-reference-audit','inspect-sas-memory')){
        & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/$unit.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/$unit.exe"
        if($LASTEXITCODE -ne 0){throw 'SAS memory inspector compilation failed'}
    }
    & "$out/test-sas-reference-audit.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS reference audit tests failed'}
    & "$out/inspect-sas-memory.exe" $elf > "$out/core-references.csv"
    if($LASTEXITCODE -ne 0){throw 'SAS reference inspection failed'}
    $refs=Import-Csv -LiteralPath "$out/core-references.csv"
    $paired=@($refs | Where-Object {$_.kind -eq 'pair'})
    $candidates=@($refs | Where-Object {$_.kind -eq 'unresolved_low'})
    $words=@($refs | Where-Object {$_.kind -eq 'word'})
    if($paired.Count -ne 21 -or @($paired | Where-Object {$_.object_offset -ne '0' -or $_.operation -ne 'addiu' -or $_.matching_base_register -ne 'true'}).Count){
        throw 'Core relocation pairs differ from the reviewed baseline'
    }
    if($words.Count -ne 0 -or $candidates.Count -ne 505 -or @($paired | Where-Object {$_.destination_register -ne '4'}).Count){
        throw 'Core reference coverage differs from the reviewed baseline'
    }
    & "$root/build/framework/dump_function.exe" $elf 08A27750 1CC > "$out/core-api-contexts.txt"
    if($LASTEXITCODE -ne 0){throw 'Core API context disassembly failed'}
    "21 paired base constructions; $($candidates.Count) unresolved low-half candidates retained for review (not confirmed object accesses)"
}finally{$env:PATH=$previousPath}
