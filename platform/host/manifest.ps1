[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Directory)
$ErrorActionPreference = 'Stop'

$root = Get-Item -LiteralPath $Directory -Force
if (!$root.PSIsContainer -or ($root.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'O pacote deve ser uma pasta local sem links.'
}
foreach ($item in 'info.txt','icon.png','jogo.doobc') {
    if (!(Test-Path -LiteralPath (Join-Path $root.FullName $item) -PathType Leaf)) {
        throw "Arquivo ausente no pacote: $item"
    }
}
$lines = [System.Collections.Generic.List[string]]::new()
$pending = [System.Collections.Generic.Stack[string]]::new()
$pending.Push($root.FullName)
while ($pending.Count -gt 0) {
    $folder = $pending.Pop()
    foreach ($file in (Get-ChildItem -LiteralPath $folder -Force)) {
        if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Link recusado: $($file.Name)"
        }
        if ($file.PSIsContainer) {
            $pending.Push($file.FullName)
            continue
        }
        $rel = $file.FullName.Substring($root.FullName.TrimEnd('\','/').Length + 1).Replace('\','/')
        if ($rel -eq 'manifesto.sha256') {continue}
        $sha=[Security.Cryptography.SHA256]::Create()
        $stream=[IO.File]::OpenRead($file.FullName)
        try { $hash=[BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-','').ToLowerInvariant() }
        finally { $stream.Dispose(); $sha.Dispose() }
        $lines.Add("$hash  $rel")
    }
}
$lines.Sort([StringComparer]::Ordinal)
$target = Join-Path $root.FullName 'manifesto.sha256'
$temp = Join-Path $root.FullName ('.manifest-' + [guid]::NewGuid().ToString('N'))
try {
    [IO.File]::WriteAllText($temp, ($lines -join "`n") + "`n", [Text.UTF8Encoding]::new($false))
    if ([IO.File]::Exists($target)) {
        [IO.File]::Replace($temp, $target, [NullString]::Value)
    } else {
        [IO.File]::Move($temp, $target)
    }
} finally {
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force }
}
