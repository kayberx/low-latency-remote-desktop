$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot\.."
& {
 foreach($case in 'soft','qsv'){
    foreach($crop in '480:1000:12:60','1380:1000:520:60'){
        "$case $crop"
        ffmpeg.exe -hide_banner -i "evidence/quality/$case/source.png" -i "evidence/quality/$case/decoded.png" -lavfi "[0]crop=$crop,format=gray[a];[1]crop=$crop,format=gray[b];[a][b]ssim" -f null - 2>&1 | ForEach-Object { "$_" } | Where-Object {$_ -match 'SSIM Y'}
    }
 }
} | Tee-Object evidence\quality\edge.log
