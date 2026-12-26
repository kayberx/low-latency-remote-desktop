param([string[]]$Cases=@('matrix','allocate','pool','long','fresh','fifo','latest','soft','qsv'),[string]$Out='evidence/final')
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot\.."
$env:QT_QPA_PLATFORM="offscreen"
New-Item -ItemType Directory -Force $Out | Out-Null
Get-FileHash build\release\measure.exe | Select-Object -ExpandProperty Hash | Set-Content "$Out\bench-version.txt"
powercfg.exe /getactivescheme | Set-Content "$Out\power.txt"
foreach($case in $Cases){
    $duration=switch($case){matrix{900} long{90} fresh{90} default{30}}
    if(Test-Path "$Out/$case"){throw "$case already exists. Select a new output path."}
    Write-Output "$(Get-Date -Format o) $case $duration"
    .\build\release\measure.exe $case $duration "$Out/$case"
    if($LASTEXITCODE){throw "$case failed $LASTEXITCODE"}
}


