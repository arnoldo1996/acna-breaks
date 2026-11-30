# ACNA BREAKS - copy the built VST3 bundle into a VST3 folder
# Requires an elevated PowerShell session when writing to Program Files.
#
# Usage:
#   .\scripts\install-vst3.ps1
#   .\scripts\install-vst3.ps1 -Vst3Root "D:\VST3"

[CmdletBinding()]
param(
    [string]$Vst3Root = (Join-Path $env:ProgramFiles "Common Files\VST3")
)

$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$source = Join-Path $root "build\ACNABreaks_artefacts\Release\VST3\ACNA BREAKS.vst3"

if (-not (Test-Path $source)) {
    throw "Built plugin not found at $source. Run .\scripts\build.ps1 first."
}

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)

if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "Administrator rights are required to write to $Vst3Root. Reopen PowerShell as Administrator."
}

$destination = Join-Path $Vst3Root "ACNA BREAKS.vst3"

if (Test-Path $destination) {
    Remove-Item $destination -Recurse -Force
}

Copy-Item $source $destination -Recurse -Force

Write-Host "Installed: $destination" -ForegroundColor Green
