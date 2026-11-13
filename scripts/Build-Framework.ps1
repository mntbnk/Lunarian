$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$cmake = Join-Path $root 'tools/cmake-3.31.6-windows-x86_64/bin/cmake.exe'
$ctest = Join-Path $root 'tools/cmake-3.31.6-windows-x86_64/bin/ctest.exe'
$compilerBin = Join-Path $root 'tools/w64devkit/bin'
$env:PATH = "$compilerBin;$env:PATH"
# Keep child-process generation/rename tests within the writable workspace.
$tempDir = Join-Path $root 'local/tmp'
New-Item -ItemType Directory -Force $tempDir | Out-Null
$env:TEMP = $tempDir
$env:TMP = $tempDir
$source = Join-Path $root 'external/framework-1'
$expected = 'f6e7d415c7f447b934cc3865a31eb725f353d659'
if ((& git -C $source rev-parse HEAD) -ne $expected) { throw 'Framework revision differs from reviewed pin' }
$actualPatch = (& git -C $source diff --binary) -join "`n"
$expectedPatch = (Get-Content (Join-Path $root 'patches/framework-fixes.patch')) -join "`n"
if ($actualPatch.TrimEnd() -ne $expectedPatch.TrimEnd()) { throw 'Framework modifications differ from reviewed patch' }
if (@(& git -C $source ls-files --others --exclude-standard).Count -gt 0) { throw 'Unexpected untracked framework files' }
$build = Join-Path $root 'build/framework'
& $cmake -S $source -B $build -G 'MinGW Makefiles' '-DPSPRECOMP_PROFILE=' '-DCMAKE_BUILD_TYPE=Release'
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }
& $cmake --build $build --parallel 2
if ($LASTEXITCODE -ne 0) { throw 'Framework build failed' }
& $ctest --test-dir $build --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Framework tests failed' }
& "$compilerBin/g++.exe" -std=c++20 "-I$source/include" "$PSScriptRoot/test-module-info.cpp" "$build/libpsprecomp_core.a" -o "$build/test-module-info.exe"
if ($LASTEXITCODE -ne 0) { throw 'Module metadata regression build failed' }
& "$build/test-module-info.exe"
if ($LASTEXITCODE -ne 0) { throw 'Module metadata regression failed' }
