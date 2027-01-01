# Installs (or with -Uninstall removes) RIFE Motion FX for DaVinci Resolve. Touches only our own bundle folder.
# Windows asks for administrator approval because OFX plugins live under Program Files.
param([switch]$Uninstall)
$ErrorActionPreference = 'Stop'

$name = 'RIFEMotionFX.ofx.bundle'
$binary = 'Contents\Win64\RIFEMotionFX.ofx'
$source = Join-Path (Split-Path $PSScriptRoot -Parent) "build\Release\$name"
$target = Join-Path $env:CommonProgramFiles "OFX\Plugins\$name"

if (-not $Uninstall -and -not (Test-Path -LiteralPath "$source\$binary")) {
    throw 'Nothing to install. Run scripts\build.ps1 first.'
}
if (Get-Process -Name Resolve -ErrorAction SilentlyContinue) { throw 'Close DaVinci Resolve first.' }

$identity = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if ($identity.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
    if (-not $Uninstall) {
        New-Item -ItemType Directory -Force (Split-Path $target) | Out-Null
        Copy-Item -LiteralPath $source -Destination $target -Recurse
    }
} else {
    $arguments = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`""
    if ($Uninstall) { $arguments += ' -Uninstall' }
    $process = Start-Process powershell -ArgumentList $arguments -Verb RunAs -WindowStyle Hidden -Wait -PassThru
    if ($process.ExitCode) { throw "The administrator step failed with exit code $($process.ExitCode)." }
}

# Check the result instead of trusting the copy.
if ($Uninstall) {
    if (Test-Path -LiteralPath $target) { throw "Still present: $target" }
    Write-Host "Removed: $target"
} else {
    Get-ChildItem -LiteralPath $source -Recurse -File | ForEach-Object {
        $installed = $target + $_.FullName.Substring($source.Length)
        if ((Get-FileHash -LiteralPath $installed).Hash -ne (Get-FileHash -LiteralPath $_.FullName).Hash) {
            throw "The installed file differs: $installed"
        }
    }
    Write-Host "Installed and verified: $target"
}
