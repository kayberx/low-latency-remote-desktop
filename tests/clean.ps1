param([string]$Name='LoopDesk-x64',[string]$Folder="clean-demo")
$ErrorActionPreference='Stop'
$here=(Get-Location).Path
if(Test-Path "build\$Folder"){throw 'Choose an empty test directory'}
[IO.Compression.ZipFile]::ExtractToDirectory("$here\dist\$Name.zip","$here\build\$Folder")
$original=@{}
foreach($key in 'PATH','QT_PLUGIN_PATH','FFMPEG_ROOT','CPP_AV_ROOT','QT_QPA_PLATFORM','OPENSSL_CONF','OPENSSL_MODULES'){
    $original[$key]=[Environment]::GetEnvironmentVariable($key,'Process')
}
$env:PATH="$env:SystemRoot\System32;$env:SystemRoot"
foreach($variable in 'QT_PLUGIN_PATH','FFMPEG_ROOT','CPP_AV_ROOT','QT_QPA_PLATFORM','OPENSSL_CONF','OPENSSL_MODULES'){
    [Environment]::SetEnvironmentVariable($variable,$null,'Process')
}
Push-Location "build\$Folder"
try{
    & .\certs.ps1
    & "$PSScriptRoot\demo.ps1" -Bin $PWD.Path -Control -Record
} finally {
    Pop-Location
    foreach($key in $original.Keys){[Environment]::SetEnvironmentVariable($key,$original[$key],'Process')}
}

