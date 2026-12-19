param(
    [Parameter(Position=0)][string]$Action='help',
    [Parameter(Position=1)][string]$Project='.',
    [Parameter(Position=2)][string]$Model='2d',
    [Parameter(Position=3)][string]$GameId=''
)
$ErrorActionPreference='Stop'
$kit = $PSScriptRoot
$console = Split-Path -Parent $kit
$compiler = Join-Path $kit 'doo-tool.exe'
$manifest = Join-Path $kit 'manifest.ps1'
$utf8 = [System.Text.UTF8Encoding]::new($false)
$projectPath = [IO.Path]::GetFullPath([IO.Path]::Combine((Get-Location).ProviderPath,$Project))

function Assert-DirectorySafe([string]$Path) {
    $folder = Get-Item -LiteralPath $Path -Force
    if (!$folder.PSIsContainer -or ($folder.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Diretorio invalido ou link recusado: $Path"
    }
}

function Assert-GameIdentity([string]$Id) {
    if ($Id -notmatch '^[a-zA-Z0-9_-]{1,64}$' -or
        $Id -match '^(con|prn|aux|nul|com[0-9]|lpt[0-9]|quadrado|test-3d|doo-craft)$') {
        throw 'ID invalido ou reservado. Use 1 a 64 letras ASCII, algarismos, - e _.'
    }
}

function Remove-PackageScratch([string]$Path) {
    $full = [IO.Path]::GetFullPath($Path)
    if ([IO.Path]::GetDirectoryName($full) -ne [IO.Path]::GetFullPath($console) -or
        [IO.Path]::GetFileName($full) -notmatch '^\.(pack|previous)-[0-9a-f]{32}$') {
        throw 'Caminho temporario inesperado.'
    }
    Assert-DirectorySafe $full
    $pending = [System.Collections.Generic.Stack[string]]::new()
    $pending.Push($full)
    while ($pending.Count) {
        $folder = $pending.Pop()
        foreach ($entry in (Get-ChildItem -LiteralPath $folder -Force)) {
            if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) {
                throw "Link recusado: $($entry.Name)"
            }
            if ($entry.PSIsContainer) { $pending.Push($entry.FullName) }
        }
    }
    Remove-Item -LiteralPath $full -Force -Recurse
}

function Copy-GameAssets([string]$Source,[string]$Target) {
    Assert-DirectorySafe $Source
    [void][IO.Directory]::CreateDirectory($Target)
    foreach ($entry in (Get-ChildItem -LiteralPath $Source -Force)) {
        if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Link recusado: $($entry.Name)"
        }
        $dest = Join-Path $Target $entry.Name
        if ($entry.PSIsContainer) { Copy-GameAssets $entry.FullName $dest }
        else { [IO.File]::Copy($entry.FullName,$dest) }
    }
}

function Invoke-DooCompiler([string]$Destination) {
    & $compiler --build $projectPath $Destination $console
    if ($LASTEXITCODE -ne 0) { throw 'Falha de compilacao. Confira o arquivo e a linha informados acima.' }
}

function Publish-LocalGame([string]$Id,[string]$Bytecode) {
    $catalog = Join-Path $console 'catalog'
    [void][IO.Directory]::CreateDirectory($catalog)
    Assert-DirectorySafe $catalog
    $destination = Join-Path $catalog $Id
    $owner = [IO.File]::ReadAllText((Join-Path $projectPath 'project.key')).Trim()
    if ($owner -notmatch '^[a-zA-Z0-9]{32}$') { throw 'Identificador de projeto invalido.' }
    $existing = Test-Path -LiteralPath $destination
    if ($existing) {
        Assert-DirectorySafe $destination
        $oldKey = Join-Path $destination 'project.key'
        if (!(Test-Path -LiteralPath $oldKey -PathType Leaf) -or
            [IO.File]::ReadAllText($oldKey).Trim() -cne $owner) {
            throw "O ID $Id ja pertence a outro pacote. Escolha outro em id.txt."
        }
    }
    $token = [guid]::NewGuid().ToString('N')
    $stage = Join-Path $console ('.pack-' + $token)
    $backup = Join-Path $console ('.previous-' + $token)
    [void][IO.Directory]::CreateDirectory($stage)
    try {
        foreach ($name in 'info.txt','icon.png','project.key') {
            $entry = Get-Item -LiteralPath (Join-Path $projectPath $name) -Force
            if ($entry.PSIsContainer -or ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                throw "Arquivo de jogo invalido: $name"
            }
            [IO.File]::Copy($entry.FullName,(Join-Path $stage $name))
        }
        [IO.File]::Copy($Bytecode,(Join-Path $stage 'jogo.doobc'))
        $assets = Join-Path $projectPath 'assets'
        if (Test-Path -LiteralPath $assets) { Copy-GameAssets $assets (Join-Path $stage 'assets') }
        & $manifest -Directory $stage
        if ($existing) { [IO.Directory]::Move($destination,$backup) }
        try { [IO.Directory]::Move($stage,$destination) }
        catch {
            if ($existing -and !(Test-Path -LiteralPath $destination)) {
                [IO.Directory]::Move($backup,$destination)
            }
            throw
        }
        if ($existing) { Remove-PackageScratch $backup }
        Write-Host "Pacote local: $destination"
    } finally {
        if (Test-Path -LiteralPath $stage) { Remove-PackageScratch $stage }
    }
}

try {
    if ($Action -in 'help','-h','--help','ajuda') {
        Write-Host 'Doodle 0.4 D'
        Write-Host '  doo new "pasta do projeto" [2d|3d] [id-do-jogo]'
        Write-Host '  doo check|build|pack|run|debug|profile "pasta do projeto"'
        Write-Host '  doo bench doo-craft'
        Write-Host '  Guia em sdk\LEIA-ME.md'
        exit 0
    }
    if ($Action -eq 'bench') {
        if ($Project -notin 'doo-craft','quadrado','test-3d') { Assert-GameIdentity $Project }
        & (Join-Path $kit 'bench.ps1') -GameId $Project
        exit 0
    }
    if ($Action -in 'new','init') {
        if ($Project -in '2d','3d' -and $Model -notin '2d','3d') {
            $projectPath=[IO.Path]::GetFullPath([IO.Path]::Combine((Get-Location).ProviderPath,$Model))
            $Model=$Project
        }
        if ($Model -notin '2d','3d') { throw 'Use o modelo 2d ou 3d.' }
        if (Test-Path -LiteralPath $projectPath) { throw 'Escolha uma pasta nova para proteger arquivos existentes.' }
        if (!$GameId) {
            $simple = [IO.Path]::GetFileName($projectPath.TrimEnd('\','/')).Normalize([Text.NormalizationForm]::FormD)
            $GameId = (($simple -replace '\p{Mn}','') -replace '[^a-zA-Z0-9_-]+','-').Trim('-').ToLowerInvariant()
        }
        Assert-GameIdentity $GameId
        $template = Join-Path (Join-Path $kit 'templates') $Model
        Copy-GameAssets $template $projectPath
        [void][IO.Directory]::CreateDirectory((Join-Path $projectPath 'assets'))
        [IO.File]::WriteAllText((Join-Path $projectPath 'id.txt'),$GameId,$utf8)
        [IO.File]::WriteAllText((Join-Path $projectPath 'project.key'),[guid]::NewGuid().ToString('N'),$utf8)
        Write-Host "Projeto $GameId criado em $projectPath"
        exit 0
    }
    if ($Action -notin 'check','build','pack','run','debug','profile') { throw 'Comando invalido. Use doo help.' }
    Assert-DirectorySafe $projectPath
    if (!(Test-Path -LiteralPath (Join-Path $projectPath 'main.doo') -PathType Leaf)) { throw 'Falta main.doo no projeto.' }
    if ($Action -eq 'check') {
        $scratch = Join-Path ([IO.Path]::GetTempPath()) ('doo-' + [guid]::NewGuid().ToString('N') + '.doobc')
        try { Invoke-DooCompiler $scratch }
        finally { if (Test-Path -LiteralPath $scratch) { Remove-Item -LiteralPath $scratch -Force } }
        Write-Host 'Verificacao concluida.'
        exit 0
    }
    $outDir = Join-Path $projectPath '.doodle'
    [void][IO.Directory]::CreateDirectory($outDir)
    Assert-DirectorySafe $outDir
    $program = Join-Path $outDir 'jogo.doobc'
    Invoke-DooCompiler $program
    if ($Action -eq 'build') { exit 0 }
    $GameId = [IO.File]::ReadAllText((Join-Path $projectPath 'id.txt')).Trim()
    Assert-GameIdentity $GameId
    Publish-LocalGame $GameId $program
    if ($Action -eq 'pack') { exit 0 }
    $launch = @('--launch',$GameId)
    if ($Action -eq 'profile') { $launch += '--profile' }
    if ($Action -eq 'debug') { $launch += '--debug' }
    Push-Location -LiteralPath $console
    try {
        & (Join-Path $console 'doodle.exe') @launch
        $code=$LASTEXITCODE
    } finally { Pop-Location }
    exit $code
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}

