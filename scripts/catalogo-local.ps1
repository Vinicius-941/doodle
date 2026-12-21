# Lista ou instala jogos de um catálogo publicado em uma pasta local, sem rede.
# Formato aceito: o mesmo catalogo.txt e as mesmas pastas produzidas por publicar.ps1.
#
#   .\scripts\catalogo-local.ps1 -Catalogo .\store-backend\loja
#   .\scripts\catalogo-local.ps1 -Instalar quadrado -Catalogo D:\Doodle\catalogo
#   .\scripts\catalogo-local.ps1 -Instalar quadrado -Catalogo D:\Doodle\catalogo -Destino D:\MeuConsole\games
[CmdletBinding(DefaultParameterSetName = 'Listar')]
param(
    [Parameter(ParameterSetName = 'Listar')]
    [switch]$Listar,
    [Parameter(ParameterSetName = 'Instalar', Mandatory = $true)]
    [string]$Instalar,
    [string]$Catalogo = '',
    [string]$Destino = '',
    [string]$Binario = ''
)

$ErrorActionPreference = 'Stop'
$raiz = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($Catalogo)) { $Catalogo = Join-Path $raiz 'store-backend\loja' }
if ([string]::IsNullOrWhiteSpace($Destino)) { $Destino = Join-Path $raiz 'games' }
if ([string]::IsNullOrWhiteSpace($Binario)) {
    $desenvolvimento = Join-Path $raiz 'build\Release\doodle.exe'
    $empacotado = Join-Path $raiz 'doodle.exe'
    if (Test-Path -LiteralPath $desenvolvimento) { $Binario = $desenvolvimento }
    elseif (Test-Path -LiteralPath $empacotado) { $Binario = $empacotado }
}

function Test-NomeJogo([string]$Nome) {
    return $Nome -cmatch '^[A-Za-z0-9][A-Za-z0-9_.-]{0,119}$' -and $Nome -notmatch '\.\.'
}

function Test-CaminhoArquivo([string]$Nome) {
    if ([string]::IsNullOrEmpty($Nome) -or $Nome.Contains('\') -or $Nome.Contains(':') -or $Nome.StartsWith('/')) { return $false }
    foreach ($parte in $Nome.Split('/')) {
        if ($parte -notmatch '^[A-Za-z0-9_.-]+$' -or $parte -eq '.' -or $parte -eq '..') { return $false }
    }
    return $true
}

$catalogoPath = (Resolve-Path -LiteralPath $Catalogo).Path
if (-not (Test-Path -LiteralPath $catalogoPath -PathType Container)) { throw "catálogo local não é uma pasta: $catalogoPath" }
$catalogoArquivo = Join-Path $catalogoPath 'catalogo.txt'
if (-not (Test-Path -LiteralPath $catalogoArquivo -PathType Leaf)) { throw "falta catalogo.txt em $catalogoPath" }
if ((Get-Item -LiteralPath $catalogoArquivo).Length -gt 1MB) { throw 'catalogo.txt passou do limite de 1 MiB' }

$itens = [System.Collections.Generic.List[object]]::new()
$atual = $null
foreach ($linha in [IO.File]::ReadAllLines($catalogoArquivo, [Text.Encoding]::UTF8)) {
    $tab = $linha.IndexOf("`t")
    if ($tab -lt 0) { continue }
    $chave = $linha.Substring(0, $tab)
    $valor = $linha.Substring($tab + 1)
    if ($chave -eq 'jogo') {
        if (-not (Test-NomeJogo $valor)) { throw "id de jogo inválido no catálogo: $valor" }
        if (@($itens | Where-Object { $_.Id -eq $valor }).Count -gt 0) { throw "id repetido no catálogo: $valor" }
        $atual = [pscustomobject]@{ Id = $valor; Titulo = $valor; Info = ''; Arquivos = [System.Collections.Generic.List[object]]::new(); Tamanho = [long]0 }
        $itens.Add($atual)
        continue
    }
    if ($null -eq $atual) { continue }
    if ($chave -eq 'titulo') { $atual.Titulo = $valor; continue }
    if ($chave -eq 'info') { $atual.Info = $valor; continue }
    if ($chave -eq 'arquivo') {
        $tab2 = $valor.IndexOf("`t")
        if ($tab2 -lt 0) { throw "linha de arquivo inválida para $($atual.Id)" }
        $nome = $valor.Substring(0, $tab2)
        $tamanhoTexto = $valor.Substring($tab2 + 1)
        [long]$tamanho = 0
        if (-not (Test-CaminhoArquivo $nome) -or -not [long]::TryParse($tamanhoTexto, [Globalization.NumberStyles]::None, [Globalization.CultureInfo]::InvariantCulture, [ref]$tamanho) -or $tamanho -lt 0 -or $tamanho -gt 64MB) {
            throw "arquivo ou tamanho inválido no catálogo de $($atual.Id): $nome"
        }
        if (@($atual.Arquivos | Where-Object { $_.Nome -eq $nome }).Count -gt 0) { throw "arquivo repetido em $($atual.Id): $nome" }
        $atual.Arquivos.Add([pscustomobject]@{ Nome = $nome; Tamanho = $tamanho })
        $atual.Tamanho += $tamanho
    }
}

foreach ($item in $itens) {
    if ($item.Arquivos.Count -eq 0) { throw "catálogo sem arquivos para $($item.Id)" }
    if (-not ($item.Arquivos.Nome -contains 'jogo.doobc' -or $item.Arquivos.Nome -contains 'main.doo')) { throw "jogo $($item.Id) precisa conter jogo.doobc ou main.doo" }
}

if (-not $PSBoundParameters.ContainsKey('Instalar')) {
    if ($itens.Count -eq 0) { 'catálogo local vazio'; exit 0 }
    foreach ($item in $itens) {
        $status = 'disponível'
        if (Test-Path -LiteralPath (Join-Path $Destino $item.Id) -PathType Container) { $status = 'instalado' }
        '{0,-20} {1,-12} {2,8:N0} bytes  {3}' -f $item.Id, $status, $item.Tamanho, $item.Titulo
    }
    exit 0
}

if (-not (Test-NomeJogo $Instalar)) { throw "id de jogo inválido: $Instalar" }
$item = $itens | Where-Object { $_.Id -eq $Instalar } | Select-Object -First 1
if ($null -eq $item) { throw "jogo não encontrado no catálogo local: $Instalar" }
$destinoPath = [IO.Path]::GetFullPath($Destino)
$final = Join-Path $destinoPath $item.Id
if (Test-Path -LiteralPath $final) { throw "já existe uma pasta para '$($item.Id)'; não vou substituir jogo nem save" }
$quotaJogos = [uint64](2048 * 1024 * 1024)
$usoJogos = [uint64]0
if (Test-Path -LiteralPath $destinoPath) {
    foreach ($pastaInstalada in Get-ChildItem -LiteralPath $destinoPath -Directory -Force) {
        if ($pastaInstalada.Name -notmatch '^[A-Za-z0-9_-]{1,80}$' -or ($pastaInstalada.Attributes -band [IO.FileAttributes]::ReparsePoint)) { continue }
        foreach ($arquivoInstalado in Get-ChildItem -LiteralPath $pastaInstalada.FullName -File -Recurse -Force) {
            if ($arquivoInstalado.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
            if ([uint64]$arquivoInstalado.Length -gt ([uint64]::MaxValue - $usoJogos)) { $usoJogos = [uint64]::MaxValue; break }
            $usoJogos += [uint64]$arquivoInstalado.Length
        }
    }
}
$entradaJogos = [uint64]15 # bytes of the .loja marker written below
foreach ($arquivoCatalogo in $item.Arquivos) {
    if ([uint64]$arquivoCatalogo.Tamanho -gt ([uint64]::MaxValue - $entradaJogos)) { $entradaJogos = [uint64]::MaxValue; break }
    $entradaJogos += [uint64]$arquivoCatalogo.Tamanho
}
if ($usoJogos -gt $quotaJogos -or $entradaJogos -gt ($quotaJogos - $usoJogos)) {
    $livre = if ($usoJogos -ge $quotaJogos) { [uint64]0 } else { $quotaJogos - $usoJogos }
    throw "sem espaço na cota de 2048 MiB para jogos (livre: $livre bytes)"
}
New-Item -ItemType Directory -Path $destinoPath -Force | Out-Null
$parcial = Join-Path $destinoPath ($item.Id + '.local-parcial-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $parcial | Out-Null

try {
    $base = [IO.Path]::GetFullPath($catalogoPath).TrimEnd([IO.Path]::DirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar
    foreach ($arquivo in $item.Arquivos) {
        $relativoWindows = $arquivo.Nome.Replace('/', [IO.Path]::DirectorySeparatorChar)
        $origem = [IO.Path]::GetFullPath((Join-Path (Join-Path $catalogoPath $item.Id) $relativoWindows))
        if (-not $origem.StartsWith($base, [StringComparison]::OrdinalIgnoreCase)) { throw "caminho escapou da pasta do catálogo: $($arquivo.Nome)" }
        $origemResolvida = (Resolve-Path -LiteralPath $origem).Path
        if (-not $origemResolvida.StartsWith($base, [StringComparison]::OrdinalIgnoreCase)) { throw "arquivo aponta para fora da pasta do catálogo: $($arquivo.Nome)" }
        $info = Get-Item -LiteralPath $origemResolvida
        if ($info.PSIsContainer) { throw "não é arquivo: $($arquivo.Nome)" }
        if ($info.Length -ne $arquivo.Tamanho) { throw "tamanho divergente em $($arquivo.Nome): catálogo $($arquivo.Tamanho), disco $($info.Length)" }
        $destinoArquivo = Join-Path $parcial $relativoWindows
        $pai = Split-Path -Parent $destinoArquivo
        New-Item -ItemType Directory -Path $pai -Force | Out-Null
        Copy-Item -LiteralPath $origemResolvida -Destination $destinoArquivo
    }

    # Mantém a regra atual: se o console tiver chave configurada, um pacote local precisa ser assinado.
    $chavePublica = Join-Path $raiz 'loja.pub'
    if (Test-Path -LiteralPath $chavePublica) {
        $jogoBinario = Join-Path $parcial 'jogo.doobc'
        $assinatura = Join-Path $parcial 'jogo.sig'
        if (-not (Test-Path -LiteralPath $Binario) -or -not (Test-Path -LiteralPath $jogoBinario) -or -not (Test-Path -LiteralPath $assinatura)) {
            throw 'há chave loja.pub: o pacote precisa de jogo.doobc/jogo.sig e de doodle.exe (ou use -Binario)'
        }
        & $Binario --verify $jogoBinario $assinatura $chavePublica
        if ($LASTEXITCODE -ne 0) { throw "assinatura inválida para $($item.Id)" }
    }

    [IO.File]::WriteAllText((Join-Path $parcial '.loja'), "catalogo local`n", (New-Object Text.UTF8Encoding($false)))
    Move-Item -LiteralPath $parcial -Destination $final
    "instalado localmente: $($item.Id) ($($item.Titulo)) em $final"
} catch {
    if (Test-Path -LiteralPath $parcial) { Remove-Item -LiteralPath $parcial -Recurse -Force }
    throw
}
