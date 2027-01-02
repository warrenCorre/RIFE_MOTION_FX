# Builds the plugin and runs the tests. Usage: scripts\build.ps1 [-Config Release|Debug] [-Clean]
param(
    [ValidateSet('Release', 'Debug')] [string]$Config = 'Release',
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$build = Join-Path $root "build\$Config"

. "$PSScriptRoot\msvc_env.ps1"

if ($Clean -and (Test-Path $build)) { Remove-Item -LiteralPath $build -Recurse -Force }
cmake -S $root -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$Config"
if ($LASTEXITCODE) { throw 'Configure failed.' }
cmake --build $build
if ($LASTEXITCODE) { throw 'Build failed.' }
ctest --test-dir $build --output-on-failure --no-tests=error -j 4
if ($LASTEXITCODE) { throw 'Tests failed.' }
Write-Host "Built: $build\RIFEMotionFX.ofx.bundle"
