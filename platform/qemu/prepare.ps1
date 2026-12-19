param(
    [string] $Tools = (Join-Path $PSScriptRoot '../../../v03-tools'),
    [string] $SevenZip = (Join-Path $env:ProgramFiles '7-Zip/7z.exe')
)
$ErrorActionPreference = 'Stop'
$origin = 'https://qemu.weilnetz.de/w64/2026/qemu-w64-setup-20260811.exe'
$sha512 = '5bcf9eed634e8575a37b74f445af41a2fe4106da512d0c30c368301d4c105037fdfab40a5287367a28a957624cddebbc8c07e16c88ab6634f554cdf3d16bf543'
$work = Join-Path $Tools 'qemu-tmp'
$out = Join-Path $Tools 'qemu'
New-Item -ItemType Directory -Path $work,$out -Force | Out-Null
$archive = Join-Path $work 'setup.exe'
if (-not (Test-Path -LiteralPath $archive)) {
    Invoke-WebRequest -Uri $origin -OutFile $archive -UseBasicParsing
}
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA512).Hash -ne $sha512) {
    throw 'QEMU archive SHA-512 mismatch'
}
# Never run the installer. Extract only the x86 system emulator and supporting files.
& $SevenZip x $archive "-o$out" -y 'qemu-system-i386.exe' 'COPYING*' '*.dll' 'share/bios*.bin' 'share/linuxboot*.bin' 'share/kvmvapic.bin' 'share/vgabios*.bin' 'share/multiboot*.bin' 'share/README*' 'share/doc/about/license.html'
if ($LASTEXITCODE -ne 0) { throw 'QEMU extraction failed' }
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'ORIGEM.md') -Destination $out
& (Join-Path $out 'qemu-system-i386.exe') --version
if ($LASTEXITCODE -ne 0) { throw 'QEMU version check failed' }
