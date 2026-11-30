# ACNA BREAKS - build the Windows installer and portable package
# The installer lets the user choose the VST3 folder and defaults to
# C:\Program Files\Common Files\VST3.
#
# Usage:
#   .\scripts\package.ps1
#   .\scripts\package.ps1 -SkipBuild
#   .\scripts\package.ps1 -ZipOnly
#   .\scripts\package.ps1 -InstallInnoSetup
#
# Requires Inno Setup 6 for the .exe installer. If it is missing, use
# -InstallInnoSetup (winget) or install it from https://jrsoftware.org/isdl.php
# A portable .zip is always produced.

[CmdletBinding()]
param(
    [switch]$SkipBuild,
    [switch]$ZipOnly,
    [switch]$InstallInnoSetup,
    [string]$Version = "0.6.0"
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$releaseDir = Join-Path $root "build\ACNABreaks_artefacts\Release"
$vst3Dir = Join-Path $releaseDir "VST3\ACNA BREAKS.vst3"
$standaloneExe = Join-Path $releaseDir "Standalone\ACNA BREAKS.exe"
$distDir = Join-Path $root "dist"
$issFile = Join-Path $root "installer\ACNA_BREAKS.iss"

function Find-Iscc {
    $onPath = Get-Command iscc -ErrorAction SilentlyContinue
    if ($onPath) { return $onPath.Source }

    $candidates = @(
        (Join-Path ${env:LOCALAPPDATA} "Programs\Inno Setup 6\ISCC.exe"),
        (Join-Path ${env:ProgramFiles(x86)} "Inno Setup 6\ISCC.exe"),
        (Join-Path $env:ProgramFiles "Inno Setup 6\ISCC.exe")
    )

    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) { return $candidate }
    }

    return $null
}

function New-PortableZip {
    $stage = Join-Path $distDir "ACNA-BREAKS-$Version-portable"

    if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
    New-Item -ItemType Directory -Path (Join-Path $stage "VST3") -Force | Out-Null
    New-Item -ItemType Directory -Path (Join-Path $stage "docs") -Force | Out-Null

    Copy-Item $vst3Dir (Join-Path $stage "VST3\ACNA BREAKS.vst3") -Recurse -Force
    Copy-Item $standaloneExe (Join-Path $stage "ACNA BREAKS.exe") -Force
    Copy-Item (Join-Path $root "README.md") $stage -Force
    Copy-Item (Join-Path $root "docs\*") (Join-Path $stage "docs") -Recurse -Force

    @"
ACNA BREAKS $Version - portable package

1. Copy the folder  VST3\ACNA BREAKS.vst3  to:
   C:\Program Files\Common Files\VST3\ACNA BREAKS.vst3

2. Run ACNA BREAKS.exe for the standalone application.

No registry entries, no uninstaller.
"@ | Set-Content (Join-Path $stage "INSTALL.txt") -Encoding ASCII

    $zip = Join-Path $distDir "ACNA-BREAKS-$Version-portable.zip"

    if (Test-Path $zip) { Remove-Item $zip -Force }

    Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip -CompressionLevel Optimal
    Remove-Item $stage -Recurse -Force

    return $zip
}

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot "build.ps1")
    if ($LASTEXITCODE -ne 0) { throw "Build failed." }
}

if (-not (Test-Path $vst3Dir)) {
    throw "VST3 bundle not found at $vst3Dir. Run the Release build first."
}

if (-not (Test-Path $standaloneExe)) {
    throw "Standalone executable not found at $standaloneExe. Run the Release build first."
}

New-Item -ItemType Directory -Path $distDir -Force | Out-Null

$iscc = if ($ZipOnly) { $null } else { Find-Iscc }

if (-not $iscc -and $InstallInnoSetup -and -not $ZipOnly) {
    $winget = Get-Command winget -ErrorAction SilentlyContinue

    if ($winget) {
        Write-Host "Installing Inno Setup via winget..." -ForegroundColor Cyan
        & winget install --id JRSoftware.InnoSetup -e --silent `
            --accept-package-agreements --accept-source-agreements

        $iscc = Find-Iscc
    } else {
        Write-Warning "winget is not available. Install Inno Setup manually."
    }
}

if ($iscc) {
    Write-Host "Compiling installer with $iscc" -ForegroundColor Cyan
    & $iscc "/Qp" "/DAppVersion=$Version" $issFile

    if ($LASTEXITCODE -ne 0) { throw "Inno Setup failed with exit code $LASTEXITCODE" }

    $setup = Join-Path $distDir "ACNA-BREAKS-Setup-$Version.exe"

    if (-not (Test-Path $setup)) { throw "Installer was not produced at $setup" }

    $hash = (Get-FileHash $setup -Algorithm SHA256).Hash

    Write-Host ""
    Write-Host "Installer ready:" -ForegroundColor Green
    Write-Host "  $setup"
    Write-Host "  SHA256 $hash"
} else {
    Write-Warning "Inno Setup 6 not found - producing a portable package instead."
    Write-Host "Install Inno Setup 6 (https://jrsoftware.org/isdl.php) or rerun with -InstallInnoSetup." -ForegroundColor Yellow
}

$zip = New-PortableZip

Write-Host ""
Write-Host "Portable package:" -ForegroundColor Green
Write-Host "  $zip"
