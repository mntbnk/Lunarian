$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$ffmpeg = Join-Path $root 'external/framework-1/profiles/vcs/third_party/ffmpeg'
$bin = Join-Path $root 'tools/w64devkit/bin'
$out = Join-Path $root 'local/audio-codec-probe'
New-Item -ItemType Directory -Force $out | Out-Null
$previousPath=$env:PATH
try {
    $env:PATH="$ffmpeg/bin;$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 "-I$ffmpeg/include" "$PSScriptRoot/probe-audio-codecs.cpp" "$ffmpeg/lib/avcodec.lib" "$ffmpeg/lib/avutil.lib" -o "$out/probe-audio-codecs.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Audio codec dependency probe compilation failed' }
    & "$out/probe-audio-codecs.exe"
    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne 2) { throw 'Audio codec dependency probe execution failed' }
    if ($LASTEXITCODE -eq 2) { Write-Output 'Partial codec availability recorded; FFIV stream compatibility remains untested' }
} finally { $env:PATH=$previousPath }
