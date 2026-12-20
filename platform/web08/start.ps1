$ErrorActionPreference='Stop'
$base=Join-Path $env:LOCALAPPDATA Doodle08
New-Item -ItemType Directory -Force $base|Out-Null
$env:DOODLE_HOME=$base
if(!(Test-Path "$base/public/catalog.json")){
 $source=Join-Path (Split-Path $PSScriptRoot) 'portal'
 if(!(Test-Path "$source/catalog.json")){throw 'Use a pasta web08 da edicao D ao lado de portal.'}
 New-Item -ItemType Directory -Force "$base/public"|Out-Null
 Copy-Item "$source/*" -Destination "$base/public"
}
if(!(Test-Path "$PSScriptRoot/node_modules/mysql2")){
 Push-Location $PSScriptRoot
 try{npm.cmd ci --ignore-scripts --no-fund --no-audit;if($LASTEXITCODE){throw 'npm ci'}}finally{Pop-Location}
}
$bin=(Get-Command mysqld.exe).Source
$root=Split-Path (Split-Path $bin)
$data=Join-Path $base 'db'
$config=Join-Path $base 'mysql.ini'
$enc=[Text.UTF8Encoding]::new($false)
function New-DoodleSecret {
 $bytes=New-Object byte[] 32
 [Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($bytes)
 return [BitConverter]::ToString($bytes).Replace('-','').ToLowerInvariant()
}
if(!(Test-Path $data)){
 $dbpass=New-DoodleSecret
 $admin=New-DoodleSecret
 $init=Join-Path $base 'init.sql'
 [IO.File]::WriteAllText($config,("[mysqld]"+[Environment]::NewLine+"basedir=$root"+[Environment]::NewLine+"datadir=$data"+[Environment]::NewLine+"port=3307
bind-address=127.0.0.1
mysqlx=0
local-infile=0
secure-file-priv=NULL
max_allowed_packet=64M
innodb_buffer_pool_size=64M
skip-log-bin
").Replace('\','/'),$enc)
 [IO.File]::WriteAllText($init,"ALTER USER 'root'@'localhost' IDENTIFIED BY '$admin';
CREATE DATABASE doodle08 CHARACTER SET utf8mb4;
CREATE USER 'doodle'@'127.0.0.1' IDENTIFIED BY '$dbpass';
GRANT SELECT,INSERT,UPDATE,DELETE,CREATE,INDEX ON doodle08.* TO 'doodle'@'127.0.0.1';
",$enc)
 [IO.File]::WriteAllText("$base/app.key",$dbpass,$enc)
 [IO.File]::WriteAllText("$base/mysql-admin.key",$admin,$enc)
 & $bin "--defaults-file=$config" --initialize "--init-file=$init"
 if($LASTEXITCODE){throw 'MySQL initialization failed'}
 Remove-Item -LiteralPath $init
}
if(!(Get-NetTCPConnection -LocalPort 3307 -State Listen -ErrorAction SilentlyContinue)){
 Start-Process $bin -ArgumentList "--defaults-file=`"$config`"" -WindowStyle Hidden
 for($i=0;$i -lt 30;$i++){Start-Sleep -Milliseconds 500;if(Get-NetTCPConnection -LocalPort 3307 -State Listen -ErrorAction SilentlyContinue){break}}
}
if(!(Get-NetTCPConnection -LocalPort 17808 -State Listen -ErrorAction SilentlyContinue)){
 Start-Process (Get-Command node.exe).Source -WorkingDirectory $PSScriptRoot -ArgumentList 'server.js' -WindowStyle Hidden -RedirectStandardOutput "$base/web.log" -RedirectStandardError "$base/error.log"
}