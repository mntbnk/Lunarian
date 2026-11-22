$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $root 'local/keyboard-input-probe'
$bin=Join-Path $root 'tools/w64devkit/bin'
New-Item -ItemType Directory -Force $out | Out-Null
$previous=$env:PATH
try{
    $env:PATH="$bin;$env:PATH"
    & "$bin/g++.exe" -std=c++20 -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/test-keyboard-input.cpp" -o "$out/test-keyboard-input.exe"
    if($LASTEXITCODE -ne 0){throw 'Keyboard test compilation failed'}
    & "$out/test-keyboard-input.exe"
    if($LASTEXITCODE -ne 0){throw 'Keyboard state tests failed'}
    & "$bin/g++.exe" -std=c++20 -mwindows -Wall -Wextra -Wpedantic "-I$root/external/framework-1/include" "$PSScriptRoot/keyboard-input-probe.cpp" -luser32 -lgdi32 -o "$out/keyboard-input-probe.exe"
    if($LASTEXITCODE -ne 0){throw 'Keyboard window compilation failed'}
}finally{$env:PATH=$previous}
