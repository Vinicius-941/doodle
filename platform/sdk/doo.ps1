param(
    [Parameter(Position=0)][string]$Action='help',
    [Parameter(Position=1)][string]$Project='.',
    [Parameter(Position=2)][string]$Model='2d',
    [Parameter(Position=3)][string]$GameId='',
    [Parameter(Position=4)][string]$Slot='',
    [Parameter(Position=5)][string]$ConfirmSlot='',
    [Alias('-line')][int]$Line=1,
    [Alias('-column')][int]$Column=1,
    [Alias('-release')][switch]$Release,
    [Alias('dry-run','-dry-run')][switch]$DryRun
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
    $options=@()
    if($Release -or $Action -eq 'pack'){$options+=@('--release')}
    $key=(ProjectKey $false)+($options -join '')
    $stampFile="$Destination.cache"
    if($Action -ne 'check' -and (Test-Path -LiteralPath $Destination) -and (Test-Path -LiteralPath $stampFile)){
        if([IO.File]::ReadAllText($stampFile) -ceq ($key+(Get-FileHash -LiteralPath $Destination).Hash)){return}
    }
    & $compiler --build $projectPath $Destination $console @options
    if(!$LASTEXITCODE -and $Action -ne 'check'){
        if((Test-Path -LiteralPath $stampFile) -and ((Get-Item -LiteralPath $stampFile -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)){throw 'Link recusado'}
        [IO.File]::WriteAllText($stampFile,($key+(Get-FileHash -LiteralPath $Destination).Hash),$utf8)
    }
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
    $packages=Join-Path $console 'packages.exe'
    . (Join-Path $kit 'analysis.ps1')
    if($Action -eq 'gltf'){
        if($Model -eq '2d'){$Model='0'}
        & (Join-Path $kit 'gltf.exe') $projectPath $Model $GameId $Slot
        exit $LASTEXITCODE
    }
    if($Action -eq 'help'){Write-Host '  doo gltf arquivo.glb [indice] | doo version'}
    if($Action -eq 'version'){ & $compiler --version;exit $LASTEXITCODE }
    if($Action -eq 'storefront'){ & $packages shelf $projectPath; exit $LASTEXITCODE }
    if($Action -eq 'help'){ Write-Host '  doo storefront pasta-com-jogos-dgame' }
    if($Action -eq 'lock'){ ProjectKey $true; exit 0 }
    if($Action -eq 'serve'){ Serve-Doo; exit 0 }
    if($Action -in 'complete','references','definition','signature'){
        $rows=@(Query-Doo $Action $projectPath $Line $Column)
        if($Action -eq 'complete'){$rows | Sort-Object -Unique}
        else{ConvertTo-Json -InputObject $rows -Compress}
        exit 0
    }
    if ($Action -eq 'doc') {
        & $compiler --api | Where-Object { $_.StartsWith($Project) }
        Get-ChildItem $kit -Filter '*.md' | Select-String -SimpleMatch $Project | ForEach-Object { $_.Line }
        exit 0
    }
    if ($Action -eq 'test') {
        & $compiler --test $projectPath $console
        exit $LASTEXITCODE
    }
    if ($Action -eq 'lint') {
        foreach($src in Sources $projectPath){
            $n=0
            foreach($ln in [IO.File]::ReadAllLines($src.FullName,$utf8)){
                $n++
                $warning=''
                if($ln -cmatch '^\s*(var|const)\s+(\w+)\s*=\s*\2\s*$'){$warning='D101 inicializacao com o proprio nome'}
                if($ln -match '^\s*if\s*\(\s*(true|false)\s*\)'){$warning='D102 condicao constante'}
                if($ln -match '^\s*while\s*\(\s*true\s*\)\s*\{\s*\}'){$warning='D103 loop vazio infinito'}
                if($warning){Write-Warning "$($src.FullName):$n $warning"}
            }
        }
        $Action='check'
    }
    if ($Action -eq 'fmt') {
        foreach($file in Get-ChildItem -LiteralPath $projectPath -File | Where-Object Extension -eq '.doo'){
            $original=[IO.File]::ReadAllText($file.FullName,[Text.UTF8Encoding]::new($false,$true))
            if($original.Contains('"""')){continue}
            $formatted=($original -replace '[ \t]+(?=\r?$|[\r\n])','').TrimEnd()+[Environment]::NewLine
            if($formatted -cne $original){[IO.File]::WriteAllText($file.FullName,$formatted,$utf8)}
        }
        exit 0
    }
    if ($Action -in 'verify','install') {
        & $packages $Action $projectPath
        exit $LASTEXITCODE
    }
    if ($Action -eq 'save') {
        $argv=@('save',$Project,$Model,[IO.Path]::GetFullPath([IO.Path]::Combine((Get-Location).ProviderPath,$GameId)))
        if($Slot){$argv+=$Slot}
        if($ConfirmSlot){$argv+=$ConfirmSlot}
        & $packages @argv
        exit $LASTEXITCODE
    }
    if ($Action -in 'help','-h','--help','ajuda') {
        & $compiler --version
        Write-Host '  doo new "pasta do projeto" [2d|3d] [id-do-jogo]'
        Write-Host '  doo check|build|pack|run|debug|profile|watch "pasta do projeto"'
        Write-Host '  doo bench doo-craft'
        Write-Host '  doo migrate "pasta do projeto" [--dry-run]'
        Write-Host '  doo lock pasta | serve | definition|references|signature arquivo --line N --column N'
        Write-Host '  doo complete main.doo --line 4 --column 7 | doc nome | fmt|lint|test pasta'
        Write-Host '  doo verify|install arquivo.dgame'
        Write-Host '  doo save export|import ID arquivo.dsave [slot] [--replace]'
        Write-Host '  Guia em sdk\LEIA-ME.md'
        exit 0
    }
    if ($Action -eq 'bench') {
        if ($Project -notin 'doo-craft','quadrado','test-3d') { Assert-GameIdentity $Project }
        & (Join-Path $kit 'bench.ps1') -GameId $Project
        exit 0
    }
    if ($Action -eq 'migrate') {
        Assert-DirectorySafe $projectPath
        if ($Model -ne '2d') { throw 'Use migrate PROJETO [--dry-run].' }
        $destination = $projectPath.TrimEnd('\','/') + '-d'
        $legacy = @(Get-ChildItem -LiteralPath $projectPath -File -Filter '*.du')
        if (!$legacy.Count) { throw 'Nenhum rascunho .du encontrado na raiz do projeto.' }
        foreach ($source in $legacy) {
            $newName = [IO.Path]::ChangeExtension($source.Name, '.doo')
            if (Test-Path -LiteralPath (Join-Path $projectPath $newName)) { throw "Conflito com $newName." }
            Write-Host "$($source.Name) -> $newName"
        }
        if (Test-Path -LiteralPath $destination) { throw "Destino ja existe: $destination" }
        Write-Host "Copia: $destination"
        if ($DryRun) { exit 0 }
        Copy-GameAssets $projectPath $destination
        foreach ($source in $legacy) {
            [IO.File]::Move((Join-Path $destination $source.Name), (Join-Path $destination ([IO.Path]::ChangeExtension($source.Name, '.doo'))))
        }
        Write-Host 'Copia criada; arquivos originais preservados.'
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
    if ($Action -notin 'check','build','pack','run','debug','profile','watch') { throw 'Comando invalido. Use doo help.' }
    Assert-DirectorySafe $projectPath
    if (!(Test-Path -LiteralPath (Join-Path $projectPath 'main.doo') -PathType Leaf)) { throw 'Falta main.doo. Para converter um rascunho .du use migrate.' }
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
    if ($Action -eq 'pack') {
        $file=Join-Path $outDir "$GameId.dgame"
        & $packages pack (Join-Path $console "catalog/$GameId") $GameId $file
        if($LASTEXITCODE){throw 'Falha ao criar .dgame'}
        Write-Host $file
        exit 0
    }
    $launch = @('--launch',$GameId)
    if ($Action -eq 'watch') {
        function ProjectStamp {
            $items=Get-ChildItem -LiteralPath $projectPath -File -Recurse | Where-Object { $_.FullName -notmatch '[\\/]\.doodle[\\/]' }
            return (($items | ForEach-Object { "$($_.FullName) $($_.LastWriteTimeUtc.Ticks) $($_.Length)" }) -join '|')
        }
        $signal=Join-Path $console "catalog/$GameId.reload"
        if(Test-Path -LiteralPath $signal){Remove-Item -LiteralPath $signal}
        $stamp=ProjectStamp
        $proc=Start-Process -FilePath (Join-Path $console 'doodle.exe') -ArgumentList "--watch --launch $GameId" -WorkingDirectory $console -WindowStyle Hidden -PassThru
        while(!$proc.HasExited){
            Start-Sleep -Milliseconds 500
            $next=ProjectStamp
            if($stamp -eq $next){continue}
            $stamp=$next
            try {
                Invoke-DooCompiler $program
                Publish-LocalGame $GameId $program
                [IO.File]::WriteAllText($signal,'reload')
                Write-Host 'Atualizacao enviada. Confira console.log.'
            } catch { Write-Warning $_.Exception.Message }
        }
        exit $proc.ExitCode
    }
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

