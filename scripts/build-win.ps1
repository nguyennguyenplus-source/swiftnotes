param(
    [switch]$Run,
    [switch]$Test,
    [switch]$Reconfigure
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot

Write-Host "[1/3] Building Rust core FFI staticlib (release)..." -ForegroundColor Cyan
Push-Location $RepoRoot
try {
    cargo build --release -p swiftnote-ffi
    if ($LASTEXITCODE -ne 0) { throw "cargo build --release -p swiftnote-ffi failed" }

    $vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vsPath = & $vsWhere -latest -property installationPath
    if (-not $vsPath) { throw "Visual Studio 2022 not found" }
    $vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
    if (-not (Test-Path $vcvars)) { throw "vcvars64.bat not found at $vcvars" }

    $buildDir = Join-Path $RepoRoot "native\build-win"
    $nativeDir = Join-Path $RepoRoot "native"
    $rustLibDir = Join-Path $RepoRoot "target\release"
    $ninjaFile = Join-Path $buildDir "build.ninja"

    Write-Host "[2/3] Compiling SwiftNoteS.exe & SwiftNoteS_Tests.exe (MSVC C++20 + Direct2D 1.3)..." -ForegroundColor Cyan
    if ($Reconfigure -or -not (Test-Path $ninjaFile)) {
        $cmd = "`"$vcvars`" && cmake -S `"$nativeDir`" -B `"$buildDir`" -G Ninja -DCMAKE_BUILD_TYPE=Release -DRUST_LIB_DIR=`"$rustLibDir`" && cmake --build `"$buildDir`""
    } else {
        $cmd = "`"$vcvars`" && cmake --build `"$buildDir`""
    }
    cmd /c $cmd
    if ($LASTEXITCODE -ne 0) { throw "CMake/MSVC build failed" }

    $exePath = Join-Path $buildDir "SwiftNoteS.exe"
    Write-Host "[3/3] Built successfully: $exePath" -ForegroundColor Green

    if ($Test) {
        $testExe = Join-Path $buildDir "SwiftNoteS_Tests.exe"
        Write-Host "[Test] Running $testExe..." -ForegroundColor Cyan
        & $testExe
        if ($LASTEXITCODE -ne 0) { throw "SwiftNoteS_Tests.exe failed" }
    }

    if ($Run) {
        Start-Process $exePath
    }
} finally {
    Pop-Location
}
