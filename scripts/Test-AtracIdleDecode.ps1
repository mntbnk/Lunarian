$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/atrac-idle-decode-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
$ffmpeg=Join-Path $root 'external/framework-1/profiles/vcs/third_party/ffmpeg'
$elf=Join-Path $root 'local/decrypted/main.elf'
if((Get-FileHash -LiteralPath $elf).Hash -ne '005D936C35EB2390E4F18C0870252CBD70B07589D05473FFD87429629F17A19D'){throw 'Unexpected decrypted executable'}
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$ffmpeg/bin;$bin;$env:PATH"
    'name,address,size' | Set-Content -LiteralPath "$out/functions.csv"
    & "$root/build/framework/psp_recomp.exe" $elf "$out/functions.csv" "$out/generated.cpp"
    if($LASTEXITCODE -ne 0){throw 'ATRAC import trampoline generation failed'}
    & "$bin/g++.exe" -std=c++20 -O2 -Wall -Wextra "-I$root/external/framework-1/include" "-I$ffmpeg/include" "$PSScriptRoot/test-atrac-idle-decode.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" "$ffmpeg/lib/avformat.lib" "$ffmpeg/lib/avcodec.lib" "$ffmpeg/lib/avutil.lib" -o "$out/test-atrac-idle-decode.exe"
    if($LASTEXITCODE -ne 0){throw 'ATRAC idle decode compilation failed'}
    & "$out/test-atrac-idle-decode.exe" "$root/local/archive-audio-probe/PAC1.BIN-align-560.at3" --guards
    if($LASTEXITCODE -ne 0){throw 'ATRAC idle decode guards failed'}
    foreach($sample in @('local/codec-fixtures/PSP_GAME/SND0.AT3','local/archive-audio-probe/PAC1.BIN-align-376.at3','local/archive-audio-probe/PAC1.BIN-align-744.at3')){
        & "$out/test-atrac-idle-decode.exe" (Join-Path $root $sample)
        if($LASTEXITCODE -ne 0){throw 'ATRAC idle decode behavior failed'}
    }
}finally{$env:PATH=$previousPath}
