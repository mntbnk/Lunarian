param([string]$SamplePath)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
if(-not $SamplePath){$SamplePath=Join-Path $root 'local/codec-fixtures/PSP_GAME/SND0.AT3'}
$ffmpeg=Join-Path $root 'external/framework-1/profiles/vcs/third_party/ffmpeg'
$bin=Join-Path $root 'tools/w64devkit/bin'
$out=Join-Path $root 'local/audio-codec-probe'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try {
    $env:PATH="$ffmpeg/bin;$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "-I$ffmpeg/include" "$PSScriptRoot/test-memory-atrac.cpp" "$root/build/framework/libpsprecomp_core.a" "$ffmpeg/lib/avformat.lib" "$ffmpeg/lib/avcodec.lib" "$ffmpeg/lib/avutil.lib" -o "$out/test-memory-atrac.exe"
    if($LASTEXITCODE -ne 0){throw 'Memory ATRAC test compilation failed'}
    & "$out/test-memory-atrac.exe" (Resolve-Path -LiteralPath $SamplePath).Path
    if($LASTEXITCODE -ne 0){throw 'Memory ATRAC test failed'}
}finally{$env:PATH=$previousPath}
