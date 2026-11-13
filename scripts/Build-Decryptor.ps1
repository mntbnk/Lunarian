$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
$src = Join-Path $root 'external/pspdecrypt'
if ((& git -C $src rev-parse HEAD) -ne 'c156627db7634d395c380c0a9589130f603307fc') { throw 'Wrong decryptor revision' }
if (@(& git -C $src status --porcelain).Count -gt 0) { throw 'Unexpected decryptor source modifications' }
$build = Join-Path $root 'build/decryptor'
New-Item -ItemType Directory -Force $build | Out-Null
$objects = @()
foreach ($name in 'AES','SHA1','bn','ec','kirk_engine') {
    $obj = Join-Path $build "$name.o"
    & "$bin/gcc.exe" -O2 -c "$src/libkirk/$name.c" -o $obj
    if ($LASTEXITCODE -ne 0) { throw "Failed compiling $name" }
    $objects += $obj
}
& "$bin/g++.exe" -O2 -std=c++17 "-I$src" "$PSScriptRoot/decrypt-prx.cpp" "$src/PrxDecrypter.cpp" @objects -o "$build/decrypt-prx.exe"
if ($LASTEXITCODE -ne 0) { throw 'Decryptor link failed' }
