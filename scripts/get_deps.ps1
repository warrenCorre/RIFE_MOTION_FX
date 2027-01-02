# Downloads the pinned sources for the RIFE worker into build\deps and builds ncnn there. Nothing is installed.
#   ncnn 20261020, BSD-3-Clause: https://github.com/Tencent/ncnn
#   rife-ncnn-vulkan a7532fc, MIT: https://github.com/nihui/rife-ncnn-vulkan (source only, without its models)
# The Vulkan SDK is not needed: ncnn brings its own Vulkan loader and shader compiler.
param([ValidateRange(1, 64)][int]$Jobs = 6)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$deps = Join-Path (Split-Path $PSScriptRoot -Parent) 'build\deps'
$archive = Join-Path $deps 'download\ncnn-src.zip'
$ncnnUrl = 'https://github.com/Tencent/ncnn/releases/download/20261020/ncnn-20261020-full-source.zip'
$ncnnHash = '699D9ACC67489EEE0993A551CA1EBC247BBF0F4E33BABE1DEC810E6A9A52B988'
$rifeCommit = 'a7532fc3f9f8f008cd6eecd6f2ffe2a9698e0cf7'

New-Item -ItemType Directory -Force (Split-Path $archive) | Out-Null
if (-not (Test-Path $archive)) { Invoke-WebRequest $ncnnUrl -OutFile $archive -UseBasicParsing }
if ((Get-FileHash $archive -Algorithm SHA256).Hash -ne $ncnnHash) { throw "Wrong checksum: $archive" }
if (-not (Test-Path "$deps\ncnn-src\CMakeLists.txt")) { Expand-Archive $archive "$deps\ncnn-src" }

if (-not (Test-Path "$deps\rife-src\src\rife.cpp")) {
    git clone -q --no-checkout --filter=blob:none --sparse https://github.com/nihui/rife-ncnn-vulkan.git "$deps\rife-src"
    git -C "$deps\rife-src" sparse-checkout set src
    git -C "$deps\rife-src" checkout -q $rifeCommit
}
if ((git -C "$deps\rife-src" rev-parse HEAD) -ne $rifeCommit) { throw 'rife-src is not at the pinned commit.' }

. "$PSScriptRoot\msvc_env.ps1"
# OpenMP is off so that the worker needs no extra runtime DLL; it does its heavy work on the GPU.
cmake -S "$deps\ncnn-src" -B "$deps\ncnn-build" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$deps\ncnn" `
    -DNCNN_BUILD_WITH_STATIC_CRT=ON -DNCNN_VULKAN=ON -DNCNN_SIMPLEVK=ON -DNCNN_OPENMP=OFF -DNCNN_AVX512=OFF `
    -DNCNN_BUILD_TOOLS=OFF -DNCNN_BUILD_EXAMPLES=OFF -DNCNN_BUILD_BENCHMARK=OFF -DNCNN_BUILD_TESTS=OFF
if ($LASTEXITCODE) { throw 'Configuring ncnn failed.' }
cmake --build "$deps\ncnn-build" --target install -j $Jobs
if ($LASTEXITCODE) { throw 'Building ncnn failed.' }
Write-Host "Ready: $deps\ncnn"
