param([string]$Projeto,[string]$CapturePath,[string]$PacoteDestino)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[System.Windows.Forms.Application]::EnableVisualStyles()
$script:Kit = Split-Path -Parent $PSCommandPath
$script:Compiler = Join-Path $script:Kit 'doo-tool.exe'
$script:Console = Join-Path $script:Kit 'doodle.exe'
$script:CurrentProject = ''
$script:CurrentFile = ''
$script:Dirty = $false

function Write-Log([string]$Text) {
    if ($script:LogBox.IsDisposed) { return }
    $script:LogBox.AppendText($Text.TrimEnd() + [Environment]::NewLine)
    $script:LogBox.SelectionStart = $script:LogBox.TextLength
    $script:LogBox.ScrollToCaret()
}

function Get-ProjectId([string]$Path) {
    $id = [IO.Path]::GetFileName(([IO.Path]::GetFullPath($Path)).TrimEnd([char[]]@([char]92,[char]47))).ToLowerInvariant()
    $id = [regex]::Replace($id.Normalize([Text.NormalizationForm]::FormD), '\p{Mn}', '')
    $id = [regex]::Replace($id, '[^a-z0-9_-]+', '-')
    $id = $id.Trim('-')
    if (-not $id) { $id = 'jogo-novo' }
    return $id
}

function Invoke-Compiler([string[]]$Arguments) {
    if (-not (Test-Path -LiteralPath $script:Compiler)) { throw "Compilador ausente: $script:Compiler" }
    $psi = [Diagnostics.ProcessStartInfo]::new()
    $psi.FileName = $script:Compiler
    $psi.WorkingDirectory = $script:Kit
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.Arguments = (($Arguments | ForEach-Object { '"' + ([string]$_).Replace('"','\"') + '"' }) -join ' ')
    $process = [Diagnostics.Process]::Start($psi)
    $stdout = $process.StandardOutput.ReadToEnd()
    $stderr = $process.StandardError.ReadToEnd()
    $process.WaitForExit()
    if ($stdout) { Write-Log $stdout }
    if ($stderr) { Write-Log $stderr }
    return $process.ExitCode
}

function Start-Console([string]$Stage,[string]$Id,[switch]$DebugMode) {
    $argsLine = '"' + $script:Console + '" --root "' + $Stage + '" --launch "' + $Id + '"' + $(if($DebugMode){' --debug'}else{''})
    if ($DebugMode) { Start-Process -FilePath $env:ComSpec -ArgumentList @('/k',$argsLine) -WorkingDirectory $script:Kit | Out-Null }
    else { Start-Process -FilePath $script:Console -ArgumentList $argsLine.Substring($argsLine.IndexOf(' --root ')+1) -WorkingDirectory $script:Kit | Out-Null }
}

function Save-CurrentFile {
    if ($script:CurrentFile -and $script:Dirty) {
        [IO.File]::WriteAllText($script:CurrentFile, $script:Editor.Text, [Text.UTF8Encoding]::new($false))
        $script:Dirty = $false
    }
}

function Refresh-ProjectFiles {
    $script:FileList.Items.Clear()
    if (-not $script:CurrentProject) { return }
    Get-ChildItem -LiteralPath $script:CurrentProject -Recurse -File |
        Where-Object { $_.Extension -in @('.doo','.txt','.png','.wav','.obj','.mtl','.bmp') } |
        Sort-Object FullName | ForEach-Object {
            [void]$script:FileList.Items.Add($_.FullName.Substring($script:CurrentProject.TrimEnd('\').Length + 1))
        }
    Update-ProjectSummary
}

function Update-ProjectSummary {
    if (-not $script:CurrentProject) { $script:Summary.Text = 'Crie ou abra um projeto.'; return }
    $files = Get-ChildItem -LiteralPath $script:CurrentProject -Recurse -File
    $sourceBytes = ($files | Where-Object Extension -EQ '.doo' | Measure-Object Length -Sum).Sum
    $mediaBytes = ($files | Where-Object { $_.Extension -ne '.doo' } | Measure-Object Length -Sum).Sum
    $line1 = 'Projeto: ' + [IO.Path]::GetFileName($script:CurrentProject) + '  |  Código Doo no disco: ' + [math]::Round($sourceBytes / 1KB,1) + ' KB  |  Recursos em disco: ' + [math]::Round($mediaBytes / 1KB,1) + ' KB'
    $line2 = 'Perfil oficial: 32 MiB por jogo. Use F3 durante a execução para ver a estimativa da VM; ela não é um teto físico do processo. A medição não inclui bytecode, temporários, alocações do host nem GPU. Jogos instalados compartilham 2048 MiB de espaço em disco; saves e sistema ficam separados.'
    $script:Summary.Text = $line1 + [Environment]::NewLine + $line2
}

function Open-Project([string]$Path) {
    if (-not (Test-Path -LiteralPath (Join-Path $Path 'main.doo'))) { [void][Windows.Forms.MessageBox]::Show('A pasta escolhida não contém main.doo.','Projeto Doodle'); return }
    Save-CurrentFile
    $script:CurrentProject = (Resolve-Path -LiteralPath $Path).Path
    $script:CurrentFile = ''
    $script:Editor.Clear()
    Refresh-ProjectFiles
    $mainIndex = $script:FileList.Items.IndexOf('main.doo')
    if ($mainIndex -ge 0) { $script:FileList.SelectedIndex = $mainIndex }
    Write-Log ('Projeto aberto: ' + $script:CurrentProject)
}

function Select-ProjectFile([string]$RelativePath) {
    if (-not $script:CurrentProject -or -not $RelativePath) { return }
    Save-CurrentFile
    $script:CurrentFile = Join-Path $script:CurrentProject $RelativePath
    $script:Editor.Text = [IO.File]::ReadAllText($script:CurrentFile, [Text.Encoding]::UTF8)
    $script:Dirty = $false
    $script:FileLabel.Text = $RelativePath
}

function New-Project {
    $picker = [Windows.Forms.FolderBrowserDialog]::new()
    $picker.Description = 'Escolha a pasta onde o Doodle Studio criará o projeto'
    $picker.ShowNewFolderButton = $true
    if ($picker.ShowDialog($script:Form) -ne 'OK') { return }
    $target = $picker.SelectedPath
    if ((Get-ChildItem -LiteralPath $target -Force -ErrorAction SilentlyContinue | Measure-Object).Count) {
        [void][Windows.Forms.MessageBox]::Show('Escolha uma pasta vazia para preservar os arquivos existentes.','Projeto Doodle'); return
    }
    $choice = [Windows.Forms.MessageBox]::Show(('Sim: projeto 2D básico' + [Environment]::NewLine + 'Não: exemplo 3D de blocos' + [Environment]::NewLine + 'Cancelar: não criar'),'Modelo inicial',[Windows.Forms.MessageBoxButtons]::YesNoCancel)
    if ($choice -eq 'Cancel') { return }
    $template = if ($choice -eq 'Yes') { 'quadrado' } else { 'test-3d' }
    $templateDir = Join-Path (Join-Path $script:Kit 'templates') $template
    Copy-Item -Path (Join-Path $templateDir '*') -Destination $target -Recurse -Force
    Open-Project $target
}

function Get-RunStage {
    if (-not $script:CurrentProject) { throw 'Crie ou abra um projeto primeiro.' }
    Save-CurrentFile
    $id = Get-ProjectId $script:CurrentProject
    $stage = Join-Path (Join-Path $env:LOCALAPPDATA 'DoodleStudio\exec') ([guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path (Join-Path $stage 'games') -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $script:Kit 'firmware') -Destination $stage -Recurse
    Copy-Item -LiteralPath (Join-Path $script:Kit 'sdk') -Destination $stage -Recurse
    $target = Join-Path (Join-Path $stage 'games') $id
    New-Item -ItemType Directory -Path $target -Force | Out-Null
    Copy-Item -Path (Join-Path $script:CurrentProject '*') -Destination $target -Recurse -Force
    return @{ Stage=$stage; Id=$id }
}

function Run-Project([switch]$Debug) {
    try {
        $compiled = Join-Path ([IO.Path]::GetTempPath()) ('doodle-studio-' + [guid]::NewGuid().ToString('N') + '.doobc')
        if ((Invoke-Compiler @('--build',$script:CurrentProject,$compiled,$script:Kit)) -ne 0) { Write-Log 'Compilação falhou; veja os diagnósticos acima.'; return }
        $run = Get-RunStage
        $gameDir = Join-Path (Join-Path $run.Stage 'games') $run.Id
        Get-ChildItem -LiteralPath $gameDir -Recurse -File -Filter '*.doo' | Remove-Item -Force
        Copy-Item -LiteralPath $compiled -Destination (Join-Path $gameDir 'jogo.doobc')
        Remove-Item -LiteralPath $compiled -Force -ErrorAction SilentlyContinue
        if ($Debug) {
            Start-Console $run.Stage $run.Id -DebugMode
            Write-Log 'Depurador aberto em uma janela de terminal. No primeiro prompt, use help; defina b main.doo:linha e continue.'
        } else {
            Start-Console $run.Stage $run.Id
            Write-Log 'Jogo aberto no host do console, com saves isolados nesta execução.'
        }
    } catch { Write-Log ('ERRO: ' + $_.Exception.Message) }
}

function Build-Project {
    if (-not $script:CurrentProject) { Write-Log 'Crie ou abra um projeto primeiro.'; return }
    Save-CurrentFile
    $out = Join-Path $script:CurrentProject 'jogo.doobc'
    if ((Invoke-Compiler @('--build',$script:CurrentProject,$out,$script:Kit)) -eq 0) { Write-Log 'Bytecode pronto. O arquivo jogo.doobc é usado pelo console sem os fontes.' }
}

function Create-GamePackage([string]$Destination) {
    if (-not $script:CurrentProject) { throw 'Crie ou abra um projeto primeiro.' }
    Save-CurrentFile
    try {
        $compiled = Join-Path ([IO.Path]::GetTempPath()) ('doodle-studio-' + [guid]::NewGuid().ToString('N') + '.doobc')
        if ((Invoke-Compiler @('--build',$script:CurrentProject,$compiled,$script:Kit)) -ne 0) { Write-Log 'Pacote cancelado: compile com sucesso antes.'; return }
        $stage = Join-Path ([IO.Path]::GetTempPath()) ('doodle-pacote-' + [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $stage -Force | Out-Null
        Copy-Item -Path (Join-Path $script:CurrentProject '*') -Destination $stage -Recurse -Force
        Get-ChildItem -LiteralPath $stage -Recurse -File -Filter '*.doo' | Remove-Item -Force
        Copy-Item -LiteralPath $compiled -Destination (Join-Path $stage 'jogo.doobc')
        ('Instalação: extraia esta pasta em Doodle\games\' + (Get-ProjectId $script:CurrentProject) + '. O console requer o firmware e o SDK já presentes no pacote Doodle.') | Set-Content -LiteralPath (Join-Path $stage 'INSTALAR.txt') -Encoding UTF8
        $destinationParent = Split-Path -Parent $Destination
        New-Item -ItemType Directory -Path $destinationParent -Force | Out-Null
        if (Test-Path -LiteralPath $Destination) { Remove-Item -LiteralPath $Destination -Force }
        Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $Destination
        Remove-Item -LiteralPath $stage -Recurse -Force
        Remove-Item -LiteralPath $compiled -Force
        Write-Log ('Pacote instalável criado: ' + $Destination)
    } catch { Write-Log ('ERRO no pacote: ' + $_.Exception.Message) }
}

function Package-Project {
    if (-not $script:CurrentProject) { Write-Log 'Crie ou abra um projeto primeiro.'; return }
    $dialog = [Windows.Forms.SaveFileDialog]::new()
    $dialog.Filter = 'Pacote ZIP (*.zip)|*.zip'
    $dialog.FileName = [IO.Path]::GetFileName($script:CurrentProject) + '.zip'
    if ($dialog.ShowDialog($script:Form) -eq 'OK') { Create-GamePackage $dialog.FileName }
}
$script:Form = [Windows.Forms.Form]::new()
$script:Form.Text = 'Doodle Studio'
$script:Form.BackColor = [Drawing.Color]::FromArgb(12,14,18)
$script:Form.ForeColor = [Drawing.Color]::White
$script:Form.Font = [Drawing.Font]::new('Segoe UI',9)
$script:Form.Size = [Drawing.Size]::new(1180,780)
$script:Form.MinimumSize = [Drawing.Size]::new(920,650)
$script:Form.StartPosition = 'CenterScreen'

$top = [Windows.Forms.Panel]::new(); $top.Dock='Top'; $top.Height=56; $top.BackColor=[Drawing.Color]::FromArgb(255,196,0)
$brand = [Windows.Forms.Label]::new(); $brand.Text='●  DOODLE STUDIO'; $brand.ForeColor=[Drawing.Color]::FromArgb(8,9,10); $brand.Font=[Drawing.Font]::new('Consolas',18,[Drawing.FontStyle]::Bold); $brand.AutoSize=$true; $brand.Location=[Drawing.Point]::new(18,12); $top.Controls.Add($brand)
$buttons = [Windows.Forms.FlowLayoutPanel]::new(); $buttons.Dock='Top'; $buttons.Height=44; $buttons.Padding=[Windows.Forms.Padding]::new(8,4,4,2); $buttons.BackColor=[Drawing.Color]::FromArgb(22,24,29)
function Add-Action([string]$Title,[scriptblock]$Action) {
    $button=[Windows.Forms.Button]::new(); $button.Text=$Title; $button.AutoSize=$true; $button.FlatStyle='Flat'; $button.BackColor=[Drawing.Color]::FromArgb(37,40,47); $button.ForeColor=[Drawing.Color]::White; $button.FlatAppearance.BorderColor=[Drawing.Color]::FromArgb(255,196,0); $button.Margin=[Windows.Forms.Padding]::new(3); $button.Add_Click($Action); $buttons.Controls.Add($button)
}
Add-Action 'Novo projeto' { New-Project }
Add-Action 'Abrir pasta' { $d=[Windows.Forms.FolderBrowserDialog]::new(); if($d.ShowDialog($script:Form) -eq 'OK'){Open-Project $d.SelectedPath} }
Add-Action 'Salvar' { Save-CurrentFile; Write-Log 'Arquivo salvo.' }
Add-Action 'Compilar e validar' { Build-Project }
Add-Action 'Executar' { Run-Project }
Add-Action 'Depurar' { Run-Project -Debug }
Add-Action 'Empacotar ZIP' { Package-Project }

$script:Summary=[Windows.Forms.Label]::new(); $script:Summary.Dock='Top'; $script:Summary.Height=54; $script:Summary.Padding=[Windows.Forms.Padding]::new(12,4,12,4); $script:Summary.BackColor=[Drawing.Color]::FromArgb(18,20,24); $script:Summary.ForeColor=[Drawing.Color]::FromArgb(218,222,230); $script:Summary.Text='Crie ou abra um projeto.'
$split=[Windows.Forms.SplitContainer]::new(); $split.Dock='Fill'; $split.SplitterDistance=230; $split.BackColor=[Drawing.Color]::FromArgb(12,14,18)
$script:Split = $split
$script:FileList=[Windows.Forms.ListBox]::new(); $script:FileList.Dock='Fill'; $script:FileList.BackColor=[Drawing.Color]::FromArgb(18,20,24); $script:FileList.ForeColor=[Drawing.Color]::White; $script:FileList.BorderStyle='None'; $script:FileList.Add_SelectedIndexChanged({ if($script:FileList.SelectedItem){Select-ProjectFile ([string]$script:FileList.SelectedItem)} }); $split.Panel1.Controls.Add($script:FileList)
$script:FileLabel=[Windows.Forms.Label]::new(); $script:FileLabel.Dock='Top'; $script:FileLabel.Height=26; $script:FileLabel.Padding=[Windows.Forms.Padding]::new(8,4,0,0); $script:FileLabel.ForeColor=[Drawing.Color]::FromArgb(255,196,0); $split.Panel2.Controls.Add($script:FileLabel)
$script:Editor=[Windows.Forms.TextBox]::new(); $script:Editor.Dock='Fill'; $script:Editor.Multiline=$true; $script:Editor.AcceptsTab=$true; $script:Editor.WordWrap=$false; $script:Editor.ScrollBars='Both'; $script:Editor.Font=[Drawing.Font]::new('Consolas',11); $script:Editor.BackColor=[Drawing.Color]::FromArgb(8,10,13); $script:Editor.ForeColor=[Drawing.Color]::FromArgb(230,232,236); $script:Editor.BorderStyle='None'; $script:Editor.Add_TextChanged({ if($script:CurrentFile){$script:Dirty=$true} }); $split.Panel2.Controls.Add($script:Editor); $script:Editor.BringToFront()
$bottom=[Windows.Forms.Panel]::new(); $bottom.Dock='Bottom'; $bottom.Height=180; $bottom.BackColor=[Drawing.Color]::FromArgb(18,20,24)
$script:LogBox=[Windows.Forms.TextBox]::new(); $script:LogBox.Dock='Fill'; $script:LogBox.Multiline=$true; $script:LogBox.ReadOnly=$true; $script:LogBox.ScrollBars='Vertical'; $script:LogBox.Font=[Drawing.Font]::new('Consolas',9); $script:LogBox.BackColor=[Drawing.Color]::FromArgb(8,10,13); $script:LogBox.ForeColor=[Drawing.Color]::FromArgb(215,220,230); $bottom.Controls.Add($script:LogBox)
$script:Form.Controls.Add($split); $script:Form.Controls.Add($bottom); $script:Form.Controls.Add($script:Summary); $script:Form.Controls.Add($buttons); $script:Form.Controls.Add($top)
$script:Form.Add_Shown({ if($script:Split.Width -gt 300){$script:Split.SplitterDistance=[Math]::Min(230,[int]($script:Split.Width/3))} })
if ($Projeto) { Open-Project $Projeto; Select-ProjectFile 'main.doo' }
if ($PacoteDestino) { Create-GamePackage $PacoteDestino; return }
if ($CapturePath) {
    $script:Form.Show()
    [Windows.Forms.Application]::DoEvents()
    if($split.Width -gt 300){$split.SplitterDistance=[Math]::Min(230,[int]($split.Width/3))}
    [Windows.Forms.Application]::DoEvents()
    Write-Output ('Studio render: project=' + $script:CurrentProject + '; source=' + $script:Editor.TextLength + ' chars; split=' + $split.SplitterDistance + '; pane=' + $split.Panel1.Width + 'x' + $split.Panel2.Width)
    $bitmap = [Drawing.Bitmap]::new($script:Form.Width,$script:Form.Height)
    $script:Form.DrawToBitmap($bitmap,[Drawing.Rectangle]::new(0,0,$bitmap.Width,$bitmap.Height))
    $captureParent = Split-Path -Parent $CapturePath
    New-Item -ItemType Directory -Path $captureParent -Force | Out-Null
    $bitmap.Save($CapturePath,[Drawing.Imaging.ImageFormat]::Png)
    $bitmap.Dispose()
    $script:Form.Close()
    return
}
[void][Windows.Forms.Application]::Run($script:Form)
