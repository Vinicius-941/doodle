# Monta o console para entregar: uma pasta (e um zip) com tudo o que ele precisa para rodar em qualquer
# Windows, sem instalar nada.
#
#   .\scripts\empacotar.ps1              jogos compilados (sem o codigo-fonte)
#   .\scripts\empacotar.ps1 -Fonte       jogos com os .doo, para quem for mexer neles
#   .\scripts\empacotar.ps1 -SemZip      so a pasta
#
# Sai em dist\Doodle\ e dist\Doodle.zip.
param([switch]$Fonte, [switch]$SemZip, [string]$BuildDir = '', [string]$OutputDir = '')

$ErrorActionPreference = "Stop"
$raiz = Split-Path -Parent $PSScriptRoot
if (-not $BuildDir) {
    $BuildDir = Join-Path $raiz "build\Release"
    if (-not (Test-Path (Join-Path $BuildDir "doodle.exe"))) { $BuildDir = Join-Path $raiz "build-hotfix-win" }
}
if (-not $OutputDir) { $OutputDir = Join-Path $raiz "dist" }
$doodle = Join-Path $BuildDir "doodle.exe"
$compilador = Join-Path $BuildDir "doo-tool.exe"
$destino = Join-Path $OutputDir "Doodle"

if (-not (Test-Path $doodle)) { throw "compile antes: cmake --build build --config Release (falta $doodle)" }
if (-not (Test-Path $compilador)) { throw "compile antes: cmake --build build --config Release (falta $compilador)" }

if (Test-Path $destino) { Remove-Item $destino -Recurse -Force }
New-Item -ItemType Directory $destino -Force | Out-Null

Copy-Item $doodle $destino
if ($IsWindows -or $env:OS -eq "Windows_NT") {
    # vcpkg app-local deployment places SDL/cURL/OpenSSL runtime DLLs beside the executable.
    Get-ChildItem (Split-Path -Parent $doodle) -Filter "*.dll" -File | Where-Object { $_.Name -notmatch '^(api-ms-win-|ext-ms-win-|SDL2_ttf\.dll$)' } | Copy-Item -Destination $destino -Force
    $objdump = Get-Command objdump -ErrorAction SilentlyContinue
    if ($objdump) {
        $searchDirs = @((Split-Path -Parent $doodle)) + @($env:PATH -split ';' | Where-Object { $_ -and (Test-Path -LiteralPath $_) -and $_ -notmatch '(?i)\\(system32|syswow64)(\\|$)' })
        if (Test-Path -LiteralPath 'C:\msys64\mingw64\bin') { $searchDirs += 'C:\msys64\mingw64\bin' }
        $searchDirs = @($searchDirs | Select-Object -Unique)
        $queue = [Collections.Generic.Queue[string]]::new()
        $visited = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
        $queue.Enqueue($doodle)
        $queue.Enqueue($compilador)
        $systemDll = '^(api-ms-win-|ext-ms-win-|kernel32|user32|gdi32|opengl32|advapi32|bcrypt|crypt32|iphlpapi|secur32|ws2_32|wldap32|ole32|oleaut32|setupapi|shell32|version|winmm|imm32|ntdll|msvcrt|comdlg32|shcore|dwmapi|rpcrt4|normaliz|dwrite|winhttp|combase|userenv|usp10|gdiplus|uxtheme|shlwapi|comctl32|dnsapi|netapi32)\.dll$'
        while ($queue.Count -gt 0) {
            $image = $queue.Dequeue()
            if (-not $visited.Add($image)) { continue }
            $imports = & $objdump.Source -p $image 2>$null | ForEach-Object { if ($_ -match '^\s*DLL Name:\s*(\S+)') { $Matches[1] } }
            foreach ($dll in $imports) {
                if ($dll -match $systemDll) { continue }
                $found = $null
                foreach ($dir in $searchDirs) { $candidate = Join-Path $dir $dll; if (Test-Path -LiteralPath $candidate) { $found = $candidate; break } }
                if (-not $found) { throw "Dependência nativa não encontrada para o console: $dll (importada por $image)." }
                $runtimeCopy = Join-Path $destino $dll
                if (-not (Test-Path -LiteralPath $runtimeCopy)) { Copy-Item -LiteralPath $found -Destination $runtimeCopy -Force }
                $queue.Enqueue($runtimeCopy)
            }
        }
    }
}
New-Item -ItemType Directory (Join-Path $destino "scripts") -Force | Out-Null
Copy-Item (Join-Path $PSScriptRoot "catalogo-local.ps1") (Join-Path $destino "scripts\catalogo-local.ps1")
if (Test-Path (Join-Path $raiz "loja.pub")) { Copy-Item (Join-Path $raiz "loja.pub") $destino }
Copy-Item (Join-Path $raiz "firmware") (Join-Path $destino "firmware") -Recurse
if (Test-Path (Join-Path $raiz "store-backend\loja\catalogo.txt")) {
    Copy-Item (Join-Path $raiz "store-backend\loja") (Join-Path $destino "catalogo") -Recurse
}
New-Item -ItemType Directory (Join-Path $destino "sdk") -Force | Out-Null
Copy-Item (Join-Path $raiz "sdk\prefabs") (Join-Path $destino "sdk\prefabs") -Recurse
New-Item -ItemType Directory (Join-Path $destino "games") -Force | Out-Null
New-Item -ItemType Directory (Join-Path $destino "saves") -Force | Out-Null

foreach ($pasta in Get-ChildItem (Join-Path $raiz "games") -Directory) {
    $id = $pasta.Name
    if (-not (Test-Path (Join-Path $pasta.FullName "main.doo"))) { continue }
    $alvo = Join-Path $destino "games\$id"
    Copy-Item $pasta.FullName $alvo -Recurse
    Get-ChildItem $alvo -Recurse -File | Where-Object { $_.Extension -eq '.loja' } | Remove-Item
    if (-not $Fonte) {
        $saida = & $compilador --build "games/$id" (Join-Path $alvo "jogo.doobc") $raiz
        if ($LASTEXITCODE -ne 0) { throw "nao compilou $id`n$saida" }
        # extensao exata: o -Filter *.doo do Windows tambem pega jogo.doobc (pelo nome curto 8.3)
        Get-ChildItem $alvo -Recurse -File | Where-Object { $_.Extension -eq '.doo' } | Remove-Item
    }
    "incluido: $id"
}

$leiame = @"
Doodle - console caseiro

Para ligar, e so abrir doodle.exe. Nao precisa instalar nada.

  Direcional: setas          A / B / X / Y: Z / X / A / S
  L / R: Q / W               Gatilhos: E / R
  Start / Select: Enter / Backspace      HOME (sai do jogo): Esc
  Analogico esquerdo: setas  Analogico direito: I / J / K / L
  Controle de XInput (Xbox) funciona plugado, ate dois jogadores.

  F11 ou Alt+Enter: tela cheia       F3: contadores de desempenho
  Depurador: doodle.exe --debug (continue, step, inspect, breakpoint por arquivo/linha)

A lista de botoes tambem esta no console, em Configuracoes > Controles.
Para fechar o console, use "Desligar o console", na coluna Configuracoes.

A tela do console tem 320 x 180 pixels. Cada jogo pode escolher seu ritmo com o campo fps: em info.txt; não há teto global de quadros por segundo.
Os jogos ficam em games\, um por pasta; os saves, em saves\.
A loja usa primeiro o catálogo local empacotado em catalogo\; se não existir, usa o endereço gravado em saves\sistema.sav (fallback http://localhost:8080). Configurações aceita file:///C:/... para trocar o catálogo.

Para instalar um catalogo gratuito sem internet, copie o catalogo e suas pastas para esta pasta e rode:
  powershell -ExecutionPolicy Bypass -File scripts\catalogo-local.ps1 -Catalogo .\catalogo -Listar
  powershell -ExecutionPolicy Bypass -File scripts\catalogo-local.ps1 -Catalogo .\catalogo -Instalar quadrado
"@
$leiame | Out-File (Join-Path $destino "LEIAME.txt") -Encoding utf8

if (-not $SemZip) {
    $zip = Join-Path $OutputDir "Doodle.zip"
    if (Test-Path $zip) { Remove-Item $zip }
    Compress-Archive -Path $destino -DestinationPath $zip
    "zip: $zip"
}
"pronto: $destino"
