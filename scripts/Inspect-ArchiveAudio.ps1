param([Parameter(Mandatory)][string]$IsoPath)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/archive-audio-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
$ffmpeg=Join-Path $root 'external/framework-1/profiles/vcs/third_party/ffmpeg'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$ffmpeg/bin;$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O2 -Wall -Wextra "-I$root/external/framework-1/include" "-I$ffmpeg/include" "$PSScriptRoot/inspect-archive-audio.cpp" "$root/build/framework/libpsprecomp_core.a" "$ffmpeg/lib/avformat.lib" "$ffmpeg/lib/avcodec.lib" "$ffmpeg/lib/avutil.lib" -lbcrypt -o "$out/inspect-archive-audio.exe"
    if($LASTEXITCODE -ne 0){throw 'Archive audio inspection compilation failed'}
    & "$out/inspect-archive-audio.exe" (Resolve-Path -LiteralPath $IsoPath).Path $out > "$out/riff-inventory.csv"
    if($LASTEXITCODE -ne 0){throw 'Archive audio inspection failed'}
    $elf=Join-Path $root 'local/decrypted/main.elf'
    if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected decrypted executable'}
    & "$bin/g++.exe" -std=c++20 -O0 -Wall -Wextra "-I$root/external/framework-1/include" "$PSScriptRoot/inspect-sas-calls.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/inspect-calls.exe"
    if($LASTEXITCODE -ne 0){throw 'ATRAC call inspection compilation failed'}
    $calls=foreach($item in @(
        @('08A2F5F0','0E2A73AB','SetData'),@('08A2F5F8','36FAABFB','GetNextSample'),
        @('08A2F600','61EB33F5','ReleaseAtracID'),@('08A2F608','6A8C3CD5','DecodeData'),
        @('08A2F610','780F88D1','GetAtracID'),@('08A2F618','868120B5','SetLoopNum'),
        @('08A2F620','9AE849A7','GetRemainFrame'),@('08A2F628','A2BBA8BE','GetSoundSample'),
        @('08A2F630','B3B5D042','GetOutputChannel'),@('08A2F638','ECA32A99','IsSecondBufferNeeded')
    )){
        & "$out/inspect-calls.exe" $elf $item[0] > "$out/$($item[2])-callers.csv"
        if($LASTEXITCODE -ne 0){throw 'ATRAC call map inspection failed'}
        foreach($call in Import-Csv -LiteralPath "$out/$($item[2])-callers.csv"){
            [pscustomobject]@{api=$item[2];nid=$item[1];stub=$item[0];call_site=$call.call_site;relocated_mips26=$call.relocated_mips26}
        }
    }
    $calls | Export-Csv -LiteralPath "$out/atrac-callers.csv" -NoTypeInformation
    & "$root/build/framework/dump_function.exe" $elf 0892A328 79 > "$out/atrac-setup-disassembly.txt"
    if($LASTEXITCODE -ne 0){throw 'ATRAC setup disassembly failed'}
    foreach($align in @(376,560,744)){
        & "$PSScriptRoot/Test-MemoryAtrac.ps1" -SamplePath "$out/PAC1.BIN-align-$align.at3"
    }
}finally{$env:PATH=$previousPath}
