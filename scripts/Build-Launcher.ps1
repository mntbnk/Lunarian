param(
    [string]$BuildDir = "build\launcher",
    [int]$Jobs = 6
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Cmake = Join-Path $RepoRoot "tools\cmake-3.31.6-windows-x86_64\bin\cmake.exe"
$DevkitBin = Join-Path $RepoRoot "tools\w64devkit\bin"

if (-not (Test-Path $Cmake)) { throw "CMake not found at $Cmake. Run .\scripts\Bootstrap.ps1 first." }
if (-not (Test-Path $DevkitBin)) { throw "w64devkit bin not found at $DevkitBin. Run .\scripts\Bootstrap.ps1 first." }
$env:PATH = "$DevkitBin;$env:PATH"

$LauncherSrc = Join-Path $RepoRoot "launcher"
$BuildFull = if ([System.IO.Path]::IsPathRooted($BuildDir)) { $BuildDir } else { Join-Path $RepoRoot $BuildDir }

Write-Host "[Build-Launcher] Configuring CMake in $BuildFull ..."
& $Cmake -S $LauncherSrc -B $BuildFull -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[Build-Launcher] Building Lunarian.exe and test_launcher ..."
$sw = [System.Diagnostics.Stopwatch]::StartNew()
& $Cmake --build $BuildFull --target Lunarian test_launcher --parallel $Jobs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$sw.Stop()
Write-Host ("[Build-Launcher] Build succeeded in {0:F1}s: {1}" -f $sw.Elapsed.TotalSeconds, (Join-Path $BuildFull "Lunarian.exe"))

& (Join-Path $BuildFull "test_launcher.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
