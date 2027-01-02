# Installs (or with -Uninstall removes) the plug-in for After Effects 2026. Touches only our own folder below its plug-in folder.
# Windows asks for administrator approval because that folder lies under Program Files.
param([switch]$Uninstall)
$ErrorActionPreference = 'Stop'

$source = Join-Path (Split-Path $PSScriptRoot -Parent) 'build\Release\RIFEMotionFX'
$plugins = (Get-ItemProperty 'HKLM:\SOFTWARE\Adobe\After Effects\26.0' -ErrorAction SilentlyContinue).PluginInstallPath
if (-not $plugins -or -not (Test-Path -LiteralPath $plugins)) { throw 'After Effects 2026 was not found.' }
$target = Join-Path $plugins 'RIFEMotionFX'

if (-not $Uninstall -and -not (Test-Path "$source\*.aex")) { throw 'Nothing to install. Run scripts\build.ps1 first.' }
if (Get-Process -Name AfterFX -ErrorAction SilentlyContinue) { throw 'Close After Effects first.' }

$identity = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if ($identity.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    if ($Uninstall) {
        if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
    } else {
        New-Item -ItemType Directory -Force $target | Out-Null
        Get-ChildItem -LiteralPath $source -File | Copy-Item -Destination $target -Force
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
    foreach ($file in Get-ChildItem -LiteralPath $source -File) {
        $installed = Join-Path $target $file.Name
        if ((Get-FileHash -LiteralPath $installed).Hash -ne (Get-FileHash -LiteralPath $file.FullName).Hash) {
            throw "The installed file differs: $installed"
        }
    }
    Write-Host "Installed and verified: $target"
}
