# Loads the Visual Studio C++ x64 environment into the calling script's process only. Dot-source it.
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
