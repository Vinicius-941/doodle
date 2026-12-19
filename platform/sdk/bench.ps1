param([Parameter(Mandatory=$true)][ValidatePattern('^[a-zA-Z0-9_-]{1,64}$')][string]$GameId)
$ErrorActionPreference='Stop'
$root=Split-Path -Parent $PSScriptRoot
$game=Join-Path $root "catalog/$GameId"
if(!(Test-Path -LiteralPath "$game/jogo.doobc")){throw 'Jogo ausente no catalogo. Use doo pack primeiro.'}
$folder=Join-Path $root ('profiles/'+$GameId+'-'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($folder)
$temp=[IO.Directory]::CreateDirectory((Join-Path ([IO.Path]::GetTempPath()) ('DoodleBench-'+[guid]::NewGuid().ToString('N')))).FullName
try {
    foreach($file in 'os','qemu','firmware','font','doodle.exe'){Copy-Item -LiteralPath (Join-Path $root $file) -Destination $temp -Recurse}
    Copy-Item "$root/*.dll" -Destination $temp
    [void][IO.Directory]::CreateDirectory("$temp/catalog")
    [void][IO.Directory]::CreateDirectory("$temp/games")
    Copy-Item -LiteralPath $game -Destination "$temp/catalog" -Recurse
    @('331 4096 -','335 0 -') | Set-Content "$temp/bench.txt" -Encoding Ascii
    $p=Start-Process -FilePath "$temp/doodle.exe" -ArgumentList "--launch $GameId --profile --script bench.txt" -WindowStyle Hidden -Wait -PassThru
    foreach($file in 'performance.csv','performance.json','console.log','boot.log','failure.log'){
        if(Test-Path -LiteralPath "$temp/$file"){Copy-Item -LiteralPath "$temp/$file" $folder}
    }
    $rows=@(Import-Csv "$folder/performance.csv" | Where-Object {[int]$_.frame -ge 251 -and [int]$_.frame -le 330 -and $_.game -eq $GameId})
    if($p.ExitCode -or $rows.Count -ne 80 -or !(Select-String -LiteralPath "$folder/console.log" -Pattern 'home status=0$' -Quiet)){throw "Amostra incompleta. Consulte $folder"}
    $ms=@($rows | ForEach-Object {[double]::Parse($_.ms,[Globalization.CultureInfo]::InvariantCulture)} | Sort-Object)
    $mean=($ms | Measure-Object -Average).Average
    $summary='{0} | FPS {1:N1} | media {2:N2} ms | P95 {3:N2} ms' -f $GameId,(1000/$mean),$mean,$ms[75]
    Set-Content "$folder/resumo.txt" $summary
    Write-Host $summary
    Write-Host $folder
} finally {
    $t=[IO.Path]::GetFullPath($temp)
    if([IO.Path]::GetDirectoryName($t) -eq [IO.Path]::GetTempPath().TrimEnd('\') -and [IO.Path]::GetFileName($t) -match '^DoodleBench-[0-9a-f]{32}$'){
        Remove-Item -LiteralPath $t -Recurse -Force
    }
}
