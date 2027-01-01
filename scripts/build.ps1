# Builds the plugin and runs the tests. Usage: scripts\build.ps1 [-Config Release|Debug] [-Clean]
param(
    [ValidateSet('Release', 'Debug')] [string]$Config = 'Release',
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$build = Join-Path $root "build\$Config"

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw 'Visual Studio Build Tools are not installed.' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'The C++ x64 compiler is not installed.' }

# Load the compiler environment into this process only.
if (-not $env:VSCMD_VER) {
    $env:Path = "$(Split-Path $vswhere);$env:Path"
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
        $name, $value = $_ -split '=', 2
        if ($value) { Set-Item -LiteralPath "env:$name" -Value $value }
    }
}

if ($Clean -and (Test-Path $build)) { Remove-Item -LiteralPath $build -Recurse -Force }
cmake -S $root -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$Config"
if ($LASTEXITCODE) { throw 'Configure failed.' }
cmake --build $build
if ($LASTEXITCODE) { throw 'Build failed.' }
ctest --test-dir $build --output-on-failure --no-tests=error
if ($LASTEXITCODE) { throw 'Tests failed.' }
Write-Host "Built: $build\RIFEMotionFX.ofx.bundle"
