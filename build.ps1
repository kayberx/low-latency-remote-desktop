$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force evidence | Out-Null
$env:VSLANG='1033'
cmake --preset release
if ($LASTEXITCODE) {throw "Configure failed"}
cmake --build --preset release
if ($LASTEXITCODE) {throw "Build failed"}
if(!(Test-Path build\release\private)){.\certs.ps1 -Directory build\release\private}
if(!(Test-Path build\release\private\other)){.\certs.ps1 -Directory build\release\private\other}
ctest --preset release -V
if ($LASTEXITCODE) {throw "CTest failed"}



