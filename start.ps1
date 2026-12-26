$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
if(!(Test-Path private)){ & .\certs.ps1 }
foreach($name in 'test_scene','host','viewer'){
    Start-Process -FilePath "$PSScriptRoot\$name.exe" -WorkingDirectory $PSScriptRoot
    Start-Sleep -Milliseconds 400
}
