$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $root 'local/vfpu-probe'
New-Item -ItemType Directory -Force $out | Out-Null
$bytes = [byte[]]::new(0xA4)
function Put16([int]$offset,[uint16]$value) { [BitConverter]::GetBytes($value).CopyTo($bytes,$offset) }
function Put32([int]$offset,[uint32]$value) { [BitConverter]::GetBytes($value).CopyTo($bytes,$offset) }
# Standalone synthetic ET_EXEC/MIPS fixture: no game code or assets.
@([byte]0x7f,[byte]0x45,[byte]0x4c,[byte]0x46,[byte]1,[byte]1,[byte]1).CopyTo($bytes,0)
Put16 16 2; Put16 18 8; Put32 20 1; Put32 24 0x08804000; Put32 28 52
Put16 40 52; Put16 42 32; Put16 44 1; Put16 46 40
Put32 52 1; Put32 56 0x80; Put32 60 0x08804000; Put32 64 0x08804000
Put32 68 0x24; Put32 72 0x24; Put32 76 5; Put32 80 16
$words = [uint32[]]@(0x60048088,0xDF3C00FFu,0xD006808Cu,0xD0038090u,0x03E00008,0)
for ($i=0;$i -lt $words.Count;$i++) { Put32 (0x80+4*$i) $words[$i] }
Put32 0xA0 0xD00F0000u # deliberately unsupported VFPU encoding
[IO.File]::WriteAllBytes("$out/synthetic.elf",$bytes)
@('name,address,size','vector_start,0x08804000,0x18','unsupported_vector,0x08804020,0x4') | Set-Content "$out/functions.csv"
& "$root/build/framework/psp_recomp.exe" "$out/synthetic.elf" "$out/functions.csv" "$out/generated.cpp"
if ($LASTEXITCODE -ne 0) { throw 'VFPU fixture generation failed' }
$bin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$bin;$env:PATH"
& "$bin/g++.exe" -std=c++20 -O0 "-I$root/external/framework-1/include" "$PSScriptRoot/test-vfpu-threads.cpp" "$out/generated.cpp" "$root/build/framework/libpsprecomp_core.a" -o "$out/test-vfpu-threads.exe"
if ($LASTEXITCODE -ne 0) { throw 'VFPU fixture compilation failed' }
& "$out/test-vfpu-threads.exe" "$out/synthetic.elf"
if ($LASTEXITCODE -ne 0) { throw 'VFPU thread/AOT tests failed' }
