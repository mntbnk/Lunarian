param(
    [string]$ElfPath = "local\decrypted\main.elf",
    [string]$GeneratedDir = "local\auto-generated",
    [string]$BuildDir = "build\runner",
    [int]$Jobs = 6,
    [int]$GeneratedOptLevel = 1,
    [switch]$ReleaseOpt,
    [switch]$Regenerate,
    [switch]$Run,
    [string]$IsoPath = "",
    [string[]]$RunnerArgs = @()
)

if ($ReleaseOpt -and $GeneratedOptLevel -lt 2) {
    $GeneratedOptLevel = 2
}

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Cmake = Join-Path $RepoRoot "tools\cmake-3.31.6-windows-x86_64\bin\cmake.exe"
$DevkitBin = Join-Path $RepoRoot "tools\w64devkit\bin"
$PspRecomp = Join-Path $RepoRoot "build\framework\psp_recomp.exe"

if (-not (Test-Path $Cmake)) { throw "CMake not found at $Cmake" }
if (-not (Test-Path $DevkitBin)) { throw "w64devkit bin not found at $DevkitBin" }
$env:PATH = "$DevkitBin;$env:PATH"

$ElfFull = if ([System.IO.Path]::IsPathRooted($ElfPath)) { $ElfPath } else { Join-Path $RepoRoot $ElfPath }
$GenFull = if ([System.IO.Path]::IsPathRooted($GeneratedDir)) { $GeneratedDir } else { Join-Path $RepoRoot $GeneratedDir }
$BuildFull = if ([System.IO.Path]::IsPathRooted($BuildDir)) { $BuildDir } else { Join-Path $RepoRoot $BuildDir }

if ($Regenerate -or -not (Test-Path (Join-Path $GenFull "generated_registry.cpp"))) {
    if (-not (Test-Path $PspRecomp)) {
        & (Join-Path $PSScriptRoot "Build-Framework.ps1")
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    if (-not (Test-Path $ElfFull)) { throw "Decrypted ELF not found at $ElfFull" }
    Write-Host "[Build-Runner] Running psp_recomp --auto into $GenFull ..."
    & $PspRecomp $ElfFull --auto $GenFull 0x08804000 0x4000
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$RunnerSrc = Join-Path $RepoRoot "runner"
Write-Host "[Build-Runner] Configuring CMake in $BuildFull (opt=-O$GeneratedOptLevel, jobs=$Jobs) ..."
& $Cmake -S $RunnerSrc -B $BuildFull -G "MinGW Makefiles" `
    -DCMAKE_BUILD_TYPE=Release `
    "-DFF4_GENERATED_DIR=$GenFull" `
    "-DFF4_GENERATED_OPT_LEVEL=$GeneratedOptLevel"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "[Build-Runner] Building test_gpu, test_audio, test_utility, test_psmf, and lunarian_runtime.exe ..."
$sw = [System.Diagnostics.Stopwatch]::StartNew()
& $Cmake --build $BuildFull --target test_gpu test_audio test_utility test_psmf lunarian_runtime --parallel $Jobs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
$sw.Stop()
Write-Host ("[Build-Runner] Build succeeded in {0:F1}s: {1}" -f $sw.Elapsed.TotalSeconds, (Join-Path $BuildFull "lunarian_runtime.exe"))
& (Join-Path $BuildFull "test_gpu.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $BuildFull "test_audio.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $BuildFull "test_utility.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& (Join-Path $BuildFull "test_psmf.exe")
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if ($Run) {
    $Exe = Join-Path $BuildFull "lunarian_runtime.exe"
    $ArgsList = @("--elf", $ElfFull)
    if ($IsoPath) { $ArgsList += @("--iso", $IsoPath) }
    if ($RunnerArgs.Count -gt 0) { $ArgsList += $RunnerArgs }
    Write-Host "[Build-Runner] Running: $Exe $($ArgsList -join ' ')"
    & $Exe @ArgsList
    exit $LASTEXITCODE
}
