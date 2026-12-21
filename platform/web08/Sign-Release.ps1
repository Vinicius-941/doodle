param([string]$Package,[switch]$Initialize)
$ErrorActionPreference='Stop'
$dir=Join-Path $env:LOCALAPPDATA 'DoodleSigning'
New-Item -ItemType Directory -Path $dir -Force|Out-Null
$private=Join-Path $dir 'release.dpapi'
$key=[Security.Cryptography.RSACryptoServiceProvider]::new(3072)
$key.PersistKeyInCsp=$false
if($Initialize){
 if(Test-Path $private){throw 'Existing signing key'}
 [IO.File]::WriteAllBytes($private,[Security.Cryptography.ProtectedData]::Protect($key.ExportCspBlob($true),$null,[Security.Cryptography.DataProtectionScope]::CurrentUser))
 [IO.File]::WriteAllText((Join-Path $PSScriptRoot '../host/release.pub'),$key.ToXmlString($false))
 return
}
$key.ImportCspBlob([Security.Cryptography.ProtectedData]::Unprotect([IO.File]::ReadAllBytes($private),$null,[Security.Cryptography.DataProtectionScope]::CurrentUser))
$zip=Get-Item -LiteralPath $Package
if($zip.Name -notmatch '^Doodle-(\d+\.\d+\.\d+[a-z]?)-([UD])-Windows\.zip$'){throw 'Unexpected package'}
$version=$Matches[1];$edition=$Matches[2]
$hash=(Get-FileHash $zip.FullName -Algorithm SHA256).Hash
$msg=[Text.Encoding]::ASCII.GetBytes("$version|$edition|$hash")
$sig=[Convert]::ToBase64String($key.SignData($msg,'SHA256'))
[IO.File]::WriteAllText((Join-Path $zip.DirectoryName "$edition.manifest"),"$version|$edition|$hash|$sig")
