param(
    [switch]$SkipBuild,
    [switch]$Installer,
    [string]$OutDir = ""
)

$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot

# 1. Verify synchronized Semantic Version between Cargo.toml and native/CMakeLists.txt
$cargoToml = Get-Content (Join-Path $RepoRoot "Cargo.toml") -Raw
$cmakeTxt = Get-Content (Join-Path $RepoRoot "native\CMakeLists.txt") -Raw

if ($cargoToml -notmatch '(?m)^version\s*=\s*"([^"]+)"') {
    throw "Could not parse workspace version from Cargo.toml"
}
$cargoVer = $Matches[1]

if ($cmakeTxt -notmatch 'project\s*\(\s*SwiftNoteS\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
    throw "Could not parse project version from native/CMakeLists.txt"
}
$cmakeVer = $Matches[1]

if ($cargoVer -ne $cmakeVer) {
    throw "Version mismatch: Cargo.toml ($cargoVer) != native/CMakeLists.txt ($cmakeVer)"
}

Write-Host "[Package] Swift Note S v$cargoVer (win64 portable)" -ForegroundColor Cyan

# 2. Build & test unless -SkipBuild
if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot "build-win.ps1") -Test
    if ($LASTEXITCODE -ne 0) { throw "build-win.ps1 -Test failed" }
}

$buildDir = Join-Path $RepoRoot "native\build-win"
$exePath = Join-Path $buildDir "SwiftNoteS.exe"
if (-not (Test-Path $exePath)) {
    throw "Missing built binary at $exePath"
}

if ([string]::IsNullOrWhiteSpace($OutDir)) {
    $OutDir = Join-Path $RepoRoot "dist"
}
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null

$bundleName = "SwiftNoteS-v$cargoVer-win64"
$stageDir = Join-Path $OutDir $bundleName
if (Test-Path $stageDir) { Remove-Item -Path $stageDir -Recurse -Force }
New-Item -ItemType Directory -Path $stageDir -Force | Out-Null

# 3. Stage portable files (binary + OFL fonts + license notices + .swnote association helper)
Copy-Item -Path $exePath -Destination (Join-Path $stageDir "SwiftNoteS.exe") -Force
Copy-Item -Path (Join-Path $RepoRoot "native\assets\fonts") -Destination (Join-Path $stageDir "fonts") -Recurse -Force
Copy-Item -Path (Join-Path $RepoRoot "LICENSE") -Destination (Join-Path $stageDir "LICENSE") -Force
Copy-Item -Path (Join-Path $RepoRoot "THIRD_PARTY_NOTICES.md") -Destination (Join-Path $stageDir "THIRD_PARTY_NOTICES.md") -Force
Copy-Item -Path (Join-Path $PSScriptRoot "register-swnote-assoc.ps1") -Destination (Join-Path $stageDir "register-swnote-assoc.ps1") -Force

# 4. Compress to portable ZIP & emit SHA-256 checksum
$zipPath = Join-Path $OutDir "$bundleName.zip"
if (Test-Path $zipPath) { Remove-Item -Path $zipPath -Force }
Compress-Archive -Path "$stageDir\*" -DestinationPath $zipPath -CompressionLevel Optimal

$hash = (Get-FileHash -Path $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
$shaPath = "$zipPath.sha256"
"$hash  $bundleName.zip" | Set-Content -Path $shaPath -Encoding ascii

$zipSizeMb = [math]::Round((Get-Item $zipPath).Length / 1MB, 2)
Write-Host "[OK] Packaged: $zipPath ($zipSizeMb MB)" -ForegroundColor Green
Write-Host "[OK] SHA-256 : $hash" -ForegroundColor Green

# 5. Optional One-Click Windows Setup .exe (NSIS makensis) alongside portable ZIP
if ($Installer) {
    $makensisPath = ""
    $makensisCmd = Get-Command makensis -ErrorAction SilentlyContinue
    if ($makensisCmd -and $makensisCmd.Source) {
        $makensisPath = $makensisCmd.Source
    } else {
        $candidates = @(
            "${env:ProgramFiles(x86)}\NSIS\makensis.exe",
            "${env:ProgramFiles}\NSIS\makensis.exe"
        )
        foreach ($c in $candidates) {
            if (Test-Path $c) {
                $makensisPath = $c
                break
            }
        }
    }
    if ([string]::IsNullOrWhiteSpace($makensisPath)) {
        throw "NSIS makensis.exe not found in PATH or Program Files (required for -Installer)."
    }

    $nsiScript = Join-Path $PSScriptRoot "installer-win.nsi"
    $iconFile = Join-Path $RepoRoot "native\assets\swiftnote_s.ico"
    $setupName = "$bundleName-setup.exe"
    $setupPath = Join-Path $OutDir $setupName
    if (Test-Path $setupPath) { Remove-Item -Path $setupPath -Force }

    Write-Host "[Installer] Building $setupName via NSIS..." -ForegroundColor Cyan
    & $makensisPath `
        "/DAPP_VERSION=$cargoVer" `
        "/DSTAGE_DIR=$stageDir" `
        "/DOUT_FILE=$setupPath" `
        "/DICON_FILE=$iconFile" `
        $nsiScript
    if ($LASTEXITCODE -ne 0) { throw "NSIS makensis failed with exit code $LASTEXITCODE" }

    $setupHash = (Get-FileHash -Path $setupPath -Algorithm SHA256).Hash.ToLowerInvariant()
    "$setupHash  $setupName" | Set-Content -Path "$setupPath.sha256" -Encoding ascii
    $setupSizeMb = [math]::Round((Get-Item $setupPath).Length / 1MB, 2)
    Write-Host "[OK] Installer: $setupPath ($setupSizeMb MB)" -ForegroundColor Green
    Write-Host "[OK] SHA-256  : $setupHash" -ForegroundColor Green
}
