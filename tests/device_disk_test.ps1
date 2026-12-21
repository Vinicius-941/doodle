[CmdletBinding()]
param([string]$Compiler='g++.exe')
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$root = Join-Path ([IO.Path]::GetTempPath()) ('Doodle teste '+[char]0x00e7+' ' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
$exe = Join-Path $root 'device_disk_test.exe'
$utf8 = [Text.UTF8Encoding]::new($false)
Push-Location -LiteralPath $project
try {
    & $Compiler -O2 -Wall -Wextra -std=c++17 -Isdk -Iplatform/host tests/device_disk_test.cpp platform/host/disk.cpp -lbcrypt -o $exe
    if ($LASTEXITCODE) {throw 'Compilation failed'}
    Set-Location -LiteralPath $root
    New-Item -ItemType File -Path 'isolated-test.flag' | Out-Null
    foreach ($id in 'catalog/alpha','catalog/beta','catalog/gamma','update') {
        $folder = (New-Item -ItemType Directory -Path $id -Force).FullName
        $version = if ($id -eq 'update') {'2.0'} else {'1.0'}
        $title = 'A'+[char]0xe7+[char]0xe3+'o & caf'+[char]0xe9
        [IO.File]::WriteAllText((Join-Path $folder 'info.txt'), "titulo: $title`r`nversao: $version`r`ndescricao: Demo`r`n", $utf8)
        [IO.File]::WriteAllBytes((Join-Path $folder 'jogo.doobc'), ([byte[]](68,79,79,66,67,0,1,0)+[byte[]]::new(24)))
        $size = if ($id -eq 'update') {20} else {10}
        [IO.File]::WriteAllBytes((Join-Path $folder 'icon.png'), [byte[]]::new($size))
        [IO.File]::WriteAllText((Join-Path $folder ($title+'.txt')), 'data', $utf8)
        & (Join-Path $project 'platform/host/manifest.ps1') -Directory $folder
        & (Join-Path $project 'platform/host/manifest.ps1') -Directory $folder
    }
    & $exe
    if ($LASTEXITCODE) {throw 'Device test failed'}
} finally {
    Pop-Location
    $actual = (Resolve-Path -LiteralPath $root).Path
    if ($actual -eq $root -and (Split-Path -Parent $actual) -eq ([IO.Path]::GetTempPath().TrimEnd('\')) -and
        (Split-Path -Leaf $actual) -match '^Doodle teste . [0-9a-f]{32}$') {
        Remove-Item -LiteralPath $actual -Recurse -Force
    }
}
