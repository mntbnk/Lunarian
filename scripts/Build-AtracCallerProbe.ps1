$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected decrypted executable'}
$out=Join-Path $root 'local/atrac-caller-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
$ffmpeg=Join-Path $root 'external/framework-1/profiles/vcs/third_party/ffmpeg'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$ffmpeg/bin;$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/inspect-sas-calls.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/inspect-calls.exe"
    if($LASTEXITCODE -ne 0){throw 'ATRAC caller inspection compilation failed'}
    foreach($item in @(@('decode-import','08A2F608','0x0892B6C0'),@('grain-caller','0892B55C','0x0892BD48'),@('manager-constructor','0892BF90','0x0892C3AC'))){
        & "$out/inspect-calls.exe" $elf $item[1] > "$out/$($item[0])-callers.csv"
        if($LASTEXITCODE -ne 0){throw 'ATRAC call scan failed'}
        $calls=@(Import-Csv -LiteralPath "$out/$($item[0])-callers.csv")
        if($calls.Count -ne 1 -or $calls[0].call_site -ne $item[2] -or $calls[0].relocated_mips26 -ne 'true'){throw 'ATRAC caller map differs from review'}
    }
    @('name,address,size','ff4_atrac_grain_caller,0x0892B55C,0x2BC','ff4_atrac_config_getter,0x0892DBA8,0xC','ff4_atrac_byte_copy,0x089FFA28,0x40','ff4_atrac_byte_fill,0x089FFD2C,0x34','ff4_atrac_manager_constructor,0x0892BF90,0x368') | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/dump_function.exe" $elf 0892B55C AF > "$out/caller-disassembly.txt"
    if($LASTEXITCODE -ne 0){throw 'ATRAC caller disassembly failed'}
    foreach($range in @(@('manager-constructor','0892BF90','DA'),@('outer-manager','0892BB30','C4'),@('post-decode','0892B818','C6'))){
        & "$root/build/framework/dump_function.exe" $elf $range[1] $range[2] > "$out/$($range[0])-disassembly.txt"
        if($LASTEXITCODE -ne 0){throw 'ATRAC manager disassembly failed'}
    }
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'ATRAC caller recompilation failed'}
    . "$PSScriptRoot/SasAotGuard.ps1"
    $inputPath="$out/generated.cpp"
    foreach($unit in Import-Csv -LiteralPath "$out/functions.csv"){
        $outputPath="$out/guarded-$($unit.name).cpp"
        Write-SasGuardedUnit $inputPath $outputPath $unit.name
        $inputPath=$outputPath
    }
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "-I$ffmpeg/include" "$PSScriptRoot/probe-atrac-caller.cpp" $inputPath "$root/build/framework/libpsprecomp_core.a" "$ffmpeg/lib/avformat.lib" "$ffmpeg/lib/avcodec.lib" "$ffmpeg/lib/avutil.lib" -o "$out/probe-atrac-caller.exe"
    if($LASTEXITCODE -ne 0){throw 'ATRAC native caller probe compilation failed'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "-I$PSScriptRoot" "-I$ffmpeg/include" "$PSScriptRoot/probe-atrac-default-grain.cpp" $inputPath "$root/build/framework/libpsprecomp_core.a" "$ffmpeg/lib/avformat.lib" "$ffmpeg/lib/avcodec.lib" "$ffmpeg/lib/avutil.lib" -o "$out/probe-atrac-default-grain.exe"
    if($LASTEXITCODE -ne 0){throw 'ATRAC default-grain probe compilation failed'}
    foreach($sample in @('local/codec-fixtures/PSP_GAME/SND0.AT3','local/archive-audio-probe/PAC1.BIN-align-376.at3','local/archive-audio-probe/PAC1.BIN-align-560.at3','local/archive-audio-probe/PAC1.BIN-align-744.at3')){
        & "$out/probe-atrac-caller.exe" $elf (Join-Path $root $sample)
        if($LASTEXITCODE -ne 0){throw 'ATRAC native caller behavior failed'}
        & "$out/probe-atrac-default-grain.exe" $elf (Join-Path $root $sample)
        if($LASTEXITCODE -ne 0){throw 'ATRAC default-grain behavior failed'}
    }
}finally{$env:PATH=$previousPath}
