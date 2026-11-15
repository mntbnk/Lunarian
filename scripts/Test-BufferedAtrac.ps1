$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/buffered-atrac-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
$ffmpeg=Join-Path $root 'external/framework-1/profiles/vcs/third_party/ffmpeg'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try{
    $env:PATH="$ffmpeg/bin;$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O2 -Wall -Wextra "-I$root/external/framework-1/include" "-I$ffmpeg/include" "$PSScriptRoot/test-buffered-atrac.cpp" "$root/build/framework/libpsprecomp_core.a" "$ffmpeg/lib/avformat.lib" "$ffmpeg/lib/avcodec.lib" "$ffmpeg/lib/avutil.lib" -o "$out/test-buffered-atrac.exe"
    if($LASTEXITCODE -ne 0){throw 'Buffered ATRAC compilation failed'}
    foreach($sample in @('local/codec-fixtures/PSP_GAME/SND0.AT3','local/archive-audio-probe/PAC1.BIN-align-376.at3','local/archive-audio-probe/PAC1.BIN-align-560.at3','local/archive-audio-probe/PAC1.BIN-align-744.at3')){
        & "$out/test-buffered-atrac.exe" (Join-Path $root $sample)
        if($LASTEXITCODE -ne 0){throw 'Buffered ATRAC behavior failed'}
    }
}finally{$env:PATH=$previousPath}
