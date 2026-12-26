param([string]$Name='LoopDesk-x64')
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
if($Name -notmatch '^[a-zA-Z0-9_-]+$'){throw 'Use a simple release name'}
$dest="$PWD\dist\$Name"
if((Test-Path $dest) -or (Test-Path "$dest.zip")){throw "New release name required"}
New-Item -ItemType Directory -Path "$dest\platforms" | Out-Null
Copy-Item -Path start.ps1,certs.ps1,local.cnf,qt.conf,docs\单机使用.md -Destination $dest
foreach($app in 'test_scene','host','viewer'){Copy-Item "build\release\$app.exe" $dest}
Copy-Item "$env:QT_PLUGIN_PATH\platforms\qwindows.dll" "$dest\platforms"
Copy-Item "$env:CPP_AV_ROOT\Library\bin\openssl.exe" $dest
$roots=@("$env:FFMPEG_ROOT\bin","$env:VCToolsRedistDir\x64\Microsoft.VC143.CRT","$env:CPP_AV_ROOT\Library\bin","$env:CPP_AV_ROOT\Library\lib\qt6\bin")
$queue=[System.Collections.Generic.Queue[string]]::new()
Get-ChildItem $dest -Recurse -File | Where-Object Extension -in '.exe','.dll' | ForEach-Object {$queue.Enqueue($_.FullName)}
while($queue.Count){
    $file=$queue.Dequeue()
    $lines=dumpbin.exe /dependents $file
    if($LASTEXITCODE){throw "Dependency scan failed"}
    foreach($line in $lines){
        if($line -notmatch '^\s+([\w+.-]+\.dll)\s*$'){continue}
        $dll=$Matches[1]
        if($dll -match '^(api-ms-|ext-ms-)' -or (Test-Path "$dest\$dll")){continue}
        $path=$roots | ForEach-Object {Join-Path $_ $dll} | Where-Object {Test-Path -LiteralPath $_} | Select-Object -First 1
        if($path){
            Copy-Item -LiteralPath $path -Destination $dest
            $queue.Enqueue("$dest\$dll")
        }elseif(!(Test-Path "$env:SystemRoot\System32\$dll")){throw "Missing $dll"}
    }
}
$files=Get-ChildItem $dest -File -Recurse
if($files | Where-Object Extension -notin '.exe','.dll','.ps1','.md','.cnf','.conf'){throw 'Unexpected file'}
if($files | Where-Object Extension -notin '.exe','.dll' | Select-String -Pattern 'PRIVATE KEY|[A-Z]:[\\/]'){throw 'Sensitive content or absolute path'}
[IO.Compression.ZipFile]::CreateFromDirectory($dest,"$dest.zip")
$files | ForEach-Object {$_.FullName.Substring($dest.Length+1)} | Set-Content "evidence\$Name.files.txt"
Get-Item "$dest.zip" | Select-Object Name,Length
Get-FileHash "$dest.zip" | Select-Object -ExpandProperty Hash

