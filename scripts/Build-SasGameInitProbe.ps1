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
    $generated=[IO.File]::ReadAllText("$out/generated.cpp")
    $entryPattern='(?s)(void ff4_sas_init_wrapper_entry\([^\{]+GuestMemory::AotFastView &)aot_mem(\) \{)(.*?)(?=\nvoid ff4_sas_init_wrapper\()'
    $entryMatch=[regex]::Match($generated,$entryPattern)
    if(-not $entryMatch.Success){throw 'Unreviewed generated entry signature'}
    $body=$entryMatch.Groups[3].Value.Replace('rt.memory().aot_','aot_mem.aot_').Replace('&aot_mem','&raw_aot_view')
    if($body -match '\brt\s*\.\s*memory\s*\('){throw 'Unreviewed generated entry memory path'}
    $methods=@([regex]::Matches($body,'aot_mem\.([a-zA-Z0-9_]+)') | ForEach-Object {$_.Groups[1].Value} | Sort-Object -Unique)
    if(-not $methods.Count -or @($methods | Where-Object {$_ -notin @('aot_load8','aot_load16','aot_load32','aot_store8','aot_store16','aot_store32')}).Count){throw 'Unreviewed AOT view operation'}
    $replacement=$entryMatch.Groups[1].Value+'raw_aot_view'+$entryMatch.Groups[2].Value+"`n    ff4::SasAotMemoryGuard aot_mem(raw_aot_view);"+$body
    $guarded=$generated.Substring(0,$entryMatch.Index)+$replacement+$generated.Substring($entryMatch.Index+$entryMatch.Length)
    [IO.File]::WriteAllText("$out/guarded-generated.cpp",("#include `"sas-aot-memory-guard.hpp`"`n"+$guarded),[Text.UTF8Encoding]::new($false))
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/test-sas-aot-memory-guard.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-sas-aot-memory-guard.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS AOT guard test compilation failed'}
    & "$out/test-sas-aot-memory-guard.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS AOT guard behavior tests failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "$PSScriptRoot/probe-sas-game-init.cpp" "$out/guarded-generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/probe-sas-game-init.exe"
    if($LASTEXITCODE -ne 0){throw 'SAS game init probe compilation failed'}
    & "$out/probe-sas-game-init.exe" $elf
    if($LASTEXITCODE -ne 0){throw 'SAS game init probe behavior failed'}
}finally{$env:PATH=$previousPath}
