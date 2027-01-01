# Makes build\test-media\frames_24fps.mp4: 10 s, 1080p, a large frame number and a block that moves every frame.
$ErrorActionPreference = 'Stop'
$folder = Join-Path (Split-Path $PSScriptRoot -Parent) 'build\test-media'
New-Item -ItemType Directory -Force $folder | Out-Null
$clip = Join-Path $folder 'frames_24fps.mp4'
$font = 'C\:/Windows/Fonts/consola.ttf'
$filter = "drawtext=fontfile='$font':text='%{frame_num}':start_number=0:fontsize=360:fontcolor=white:" +
          "x=(w-text_w)/2:y=260[numbered];[numbered][1:v]overlay=x='mod(n*16\,W-w)':y=820"
ffmpeg -hide_banner -loglevel error -y -f lavfi -i 'color=c=0x404040:s=1920x1080:r=24:d=10' `
    -f lavfi -i 'color=c=orange:s=120x120:r=24:d=10' -filter_complex $filter `
    -c:v libx264 -crf 12 -pix_fmt yuv420p -bf 0 $clip
if ($LASTEXITCODE) { throw 'FFmpeg failed.' }
Write-Host "Made: $clip"
