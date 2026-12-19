param(
    [string]$BuildDir = '',
    [string]$Destino = '',
    [string]$GuiaDestino = ''
)

$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent $PSScriptRoot
if (-not $BuildDir) {
    $BuildDir = Join-Path $raiz 'build\Release'
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDir 'doodle.exe'))) { $BuildDir = Join-Path $raiz 'build-hotfix-win' }
}
$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
$saida = Join-Path $raiz 'dist\Doodle-Studio'
if (-not $Destino) { $Destino = Join-Path $raiz 'dist\Doodle-Studio.zip' }
if (-not $GuiaDestino) { $GuiaDestino = Join-Path $raiz 'dist\primeiro-jogo.md' }

foreach ($name in @('doodle.exe','doo-tool.exe')) {
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDir $name))) { throw "Falta $name em $BuildDir; compile os alvos doodle e doo-tool antes." }
}
if (Test-Path -LiteralPath $saida) { Remove-Item -LiteralPath $saida -Recurse -Force }
New-Item -ItemType Directory -Path $saida -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $BuildDir 'doodle.exe') -Destination $saida
Copy-Item -LiteralPath (Join-Path $BuildDir 'doo-tool.exe') -Destination $saida
Get-ChildItem -LiteralPath $BuildDir -Filter '*.dll' -File | Where-Object { $_.Name -notmatch '^(api-ms-win-|ext-ms-win-|SDL2_ttf\.dll$)' } | Copy-Item -Destination $saida -Force

# Copy the transitive non-Windows DLL closure for portable MinGW builds. The
# packager runs in the developer's build environment; the delivered kit does
# not need objdump or MSYS2 on the recipient's machine.
$objdump = Get-Command objdump -ErrorAction SilentlyContinue
if ($objdump) {
    $searchDirs = @($BuildDir) + @($env:PATH -split ';' | Where-Object { $_ -and (Test-Path -LiteralPath $_) -and $_ -notmatch '(?i)\\(system32|syswow64)(\\|$)' })
    if (Test-Path -LiteralPath 'C:\msys64\mingw64\bin') { $searchDirs += 'C:\msys64\mingw64\bin' }
    $searchDirs = @($searchDirs | Select-Object -Unique)
    $queue = [Collections.Generic.Queue[string]]::new()
    $visited = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach ($exe in @('doodle.exe','doo-tool.exe')) { $queue.Enqueue((Join-Path $BuildDir $exe)) }
    $systemDll = '^(api-ms-win-|ext-ms-win-|kernel32|user32|gdi32|opengl32|advapi32|bcrypt|crypt32|iphlpapi|secur32|ws2_32|wldap32|ole32|oleaut32|setupapi|shell32|version|winmm|imm32|ntdll|msvcrt|comdlg32|shcore|dwmapi|rpcrt4|normaliz|dwrite|winhttp|combase|userenv|usp10|gdiplus|uxtheme|shlwapi|comctl32|dnsapi|netapi32)\.dll$'
    while ($queue.Count -gt 0) {
        $image = $queue.Dequeue()
        if (-not $visited.Add($image)) { continue }
        $imports = & $objdump.Source -p $image 2>$null | ForEach-Object { if ($_ -match '^\s*DLL Name:\s*(\S+)') { $Matches[1] } }
        foreach ($dll in $imports) {
            if ($dll -match $systemDll) { continue }
            $found = $null
            foreach ($dir in $searchDirs) { $candidate = Join-Path $dir $dll; if (Test-Path -LiteralPath $candidate) { $found = $candidate; break } }
            if (-not $found) {
                throw "Dependência nativa não encontrada para o kit: $dll (importada por $image)."
            }
            $destination = Join-Path $saida $dll
            if (-not (Test-Path -LiteralPath $destination)) { Copy-Item -LiteralPath $found -Destination $destination -Force }
            $queue.Enqueue($destination)
        }
    }
}

foreach ($dir in @('firmware','sdk\prefabs','docs','games\quadrado','games\test-3d')) {
    $source = Join-Path $raiz $dir
    $leaf = switch ($dir) {
        'sdk\prefabs' { 'sdk\prefabs' }
        'games\quadrado' { 'templates\quadrado' }
        'games\test-3d' { 'templates\test-3d' }
        default { $dir }
    }
    Copy-Item -LiteralPath $source -Destination (Join-Path $saida $leaf) -Recurse
}
Remove-Item -LiteralPath (Join-Path $saida 'docs\ecossistema.md') -Force -ErrorAction SilentlyContinue
Copy-Item -LiteralPath (Join-Path $raiz 'tools\DoodleStudio.ps1') -Destination (Join-Path $saida 'DoodleStudio.ps1')
Copy-Item -LiteralPath (Join-Path $raiz 'DoodleStudio.bat') -Destination $saida
Copy-Item -LiteralPath (Join-Path $raiz 'docs\primeiro-jogo.md') -Destination (Join-Path $saida 'primeiro-jogo.md')
@'
Doodle Studio - kit offline para Windows

Abra DoodleStudio.bat. Nao requer compilador, Python ou conexao de rede nesta maquina.
Os modelos estao em templates\quadrado e templates\test-3d.
Leia primeiro-jogo.md para compilar, executar, depurar e empacotar um jogo.
O depurador interativo abre uma janela de terminal; seus comandos sao help, b arquivo:linha,
continue, step, inspect e q. F3 no jogo mostra a estimativa viva da VM.
'@ | Set-Content -LiteralPath (Join-Path $saida 'LEIA-ME.txt') -Encoding UTF8

$destParent = Split-Path -Parent $Destino
New-Item -ItemType Directory -Path $destParent -Force | Out-Null
if (Test-Path -LiteralPath $Destino) { Remove-Item -LiteralPath $Destino -Force }
Compress-Archive -Path (Join-Path $saida '*') -DestinationPath $Destino -CompressionLevel Optimal
$guiaParent = Split-Path -Parent $GuiaDestino
New-Item -ItemType Directory -Path $guiaParent -Force | Out-Null
Copy-Item -LiteralPath (Join-Path $raiz 'docs\primeiro-jogo.md') -Destination $GuiaDestino -Force
Write-Output "SDK ZIP: $Destino"
Write-Output "Guia: $GuiaDestino"
Write-Output "Pasta montada: $saida"
