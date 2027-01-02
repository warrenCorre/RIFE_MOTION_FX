# Tells the plugin which RIFE model to use. Usage: scripts\set_model.ps1 "<folder with flownet.param and flownet.bin>"
# Writes one line to %LOCALAPPDATA%\RIFEMotionFX\model_folder.txt. The plugin reads it for each frame; no restart needed.
param([Parameter(Mandatory)] [string]$Folder)
$ErrorActionPreference = 'Stop'
$path = (Resolve-Path -LiteralPath $Folder).ProviderPath.TrimEnd('\')
foreach ($file in 'flownet.param', 'flownet.bin') {
    if (-not (Test-Path -LiteralPath "$path\$file" -PathType Leaf)) { throw "Not a RIFE v4 model folder, $file is missing: $path" }
}
if (Test-Path -LiteralPath "$path\contextnet.param") { throw "This model is older than RIFE v4 and cannot be used: $path" }
if ($path.Length -gt 200) { throw 'The folder path is too long: RIFE allows 200 characters.' }
$settings = Join-Path $env:LOCALAPPDATA 'RIFEMotionFX'
New-Item -ItemType Directory -Force $settings | Out-Null
[IO.File]::WriteAllText("$settings\model_folder.txt", "$path`r`n")  # UTF-8
Write-Host "RIFE model: $path"
