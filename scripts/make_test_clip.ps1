# Makes build\test-media\probe_<fps>fps.mp4: 10 s, 1080p, a large frame number, a block that moves every frame, and a
# strip of black and white cells that the plugin can read. src\core\frame_code.h describes the strip.
param([ValidateRange(1, 60)][int]$Fps = 24)
$ErrorActionPreference = 'Stop'
$folder = Join-Path (Split-Path $PSScriptRoot -Parent) 'build\test-media'
New-Item -ItemType Directory -Force $folder | Out-Null
$clip = Join-Path $folder "probe_${Fps}fps.mp4"
$font = 'C\:/Windows/Fonts/consola.ttf'

# 16 columns of 120 px: cell 0 white, cells 1-10 bits, cell 11 parity, cell 12 black, cell 13 white.
$cell = { param($index, $enable) "drawbox=x=$(120 * ($index + 1)):y=960:w=120:h=80:color=white:t=fill:enable='$enable'" }
$bits = 0..9 | ForEach-Object { "mod(floor(n/$([Math]::Pow(2, 9 - $_))),2)" }
$strip = @('drawbox=x=120:y=960:w=1680:h=80:color=black:t=fill', (& $cell 0 '1'), (& $cell 13 '1'))
$strip += 0..9 | ForEach-Object { & $cell ($_ + 1) $bits[$_] }
$strip += & $cell 11 "not(mod($($bits -join '+'),2))"

$filter = "drawtext=fontfile='$font':text='%{frame_num}':start_number=0:fontsize=360:fontcolor=white:" +
          "x=(w-text_w)/2:y=260,$($strip -join ',')[numbered];[numbered][1:v]overlay=x='mod(n*16\,W-w)':y=760"
ffmpeg -hide_banner -loglevel error -y -f lavfi -i "color=c=0x404040:s=1920x1080:r=${Fps}:d=10" `
    -f lavfi -i "color=c=orange:s=120x120:r=${Fps}:d=10" -filter_complex $filter `
    -c:v libx264 -crf 12 -pix_fmt yuv420p -bf 0 $clip
if ($LASTEXITCODE) { throw 'FFmpeg failed.' }
Write-Host "Made: $clip"
