param([string]$Directory = "$PSScriptRoot\private")
$ErrorActionPreference='Stop'

$exe=if(Test-Path "$PSScriptRoot\openssl.exe"){"$PSScriptRoot\openssl.exe"}else{"openssl.exe"}
if(Test-Path $Directory){throw "Choose a new directory. Existing credentials are never replaced."}
New-Item -ItemType Directory -Path $Directory | Out-Null
$who=[System.Security.Principal.WindowsIdentity]::GetCurrent().User.Value
icacls.exe $Directory /inheritance:r /grant:r "*${who}:(OI)(CI)F" | Out-Null
if($LASTEXITCODE){throw "ACL setup failed"}
foreach($role in 'host','viewer'){
    $usage=if($role -eq 'host'){'serverAuth'}else{'clientAuth'}
    & $exe req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 30 -sha256 -config "$PSScriptRoot\local.cnf" -subj "/CN=LoopDesk-$role" -addext "subjectAltName=IP:127.0.0.1" -addext "extendedKeyUsage=$usage" -addext 'basicConstraints=critical,CA:FALSE' -keyout "$Directory\$role.key" -out "$Directory\$role.pem"
    if($LASTEXITCODE){throw "Certificate generation failed"}
}

