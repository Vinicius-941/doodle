function Sources([string]$dir,[bool]$nested=$false) {
    Assert-DirectorySafe $dir
    foreach($f in Get-ChildItem -LiteralPath $dir -Force | Sort-Object Name){
        if($f.PSIsContainer){
            if($nested -or $f.Name -eq 'modules'){ Sources $f.FullName $true }
        }elseif($f.Extension -ceq '.doo'){
            if($f.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Link recusado'}
            $f
        }
    }
}
function Fingerprint($files,$base){
    foreach($f in $files){
        $rel=$f.FullName.Substring($base.TrimEnd('\').Length+1).Replace('\','/')
        "$rel $((Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash)"
    }
}
function ProjectKey([bool]$update){
    $list=@(Fingerprint @(Sources $projectPath) $projectPath)
    $lock=Join-Path $projectPath 'doo.lock.json'
    $pins=ConvertTo-Json -Compress -InputObject ([ordered]@{schema=1;modules=@($list | Where-Object {$_ -like 'modules/*'})})
    if($update){
        if(Test-Path -LiteralPath $lock){if((Get-Item -LiteralPath $lock -Force).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Link recusado'}}
        [IO.File]::WriteAllText($lock,$pins,$utf8)
        return
    }
    if((Test-Path -LiteralPath $lock) -and [IO.File]::ReadAllText($lock) -cne $pins){throw 'Dependencias alteradas. Confirme com doo lock pasta.'}
    $list+=@(Fingerprint @(Sources (Join-Path $kit 'prefabs') $true) $kit)
    $list+=(Get-FileHash -LiteralPath $compiler).Hash
    $sha=[Security.Cryptography.SHA256]::Create()
    try{[Convert]::ToBase64String($sha.ComputeHash($utf8.GetBytes(($list -join '|'))))}finally{$sha.Dispose()}
}
function Query-Doo($op,$file,[int]$row,[int]$col){
    $file=[IO.Path]::GetFullPath($file)
    $dir=Split-Path -Parent $file
    while(!(Test-Path -LiteralPath (Join-Path $dir 'main.doo'))){
        $up=Split-Path -Parent $dir
        if(!$up){$dir=Split-Path -Parent $file;break}
        $dir=$up
    }
    $lines=[IO.File]::ReadAllLines($file)
    if($row -lt 1 -or $row -gt $lines.Count -or $col -lt 1){throw 'Posicao invalida'}
    $s=$lines[$row-1]
    $pos=[Math]::Min($s.Length,($col-1))
    $left=$s.Substring(0,$pos)
    $prefix=[regex]::Match($left,'[\w]+$').Value
    $word=$prefix+[regex]::Match($s.Substring($pos),'^\w+').Value
    if($op -eq 'signature' -and $left -match '(\w+)\([^()]*$'){$word=$Matches[1]}
    $owner=''
    if($left -match '(\w+)\.\w*$'){
        $owner=$Matches[1]
        $before=($lines[0..($row-1)] -join ' ')
        if($before -match ("\b"+[regex]::Escape($owner)+'\s*(?::|=\s*(?:new\s+|spawn\(\s*")?)\s*(\w+)')){$owner=$Matches[1]}
        elseif($owner -eq 'self' -and $before -match 'object\s+(\w+)'){$owner=$Matches[1]}
    }
    if($op -eq 'complete' -and !$owner){ & $compiler --complete $file $row $col }
    $files=@(Sources $dir)+@(Sources (Join-Path $kit 'prefabs') $true)
    $found=@{}
    foreach($item in $files){
        $n=0;$obj=''
        foreach($lineText in [IO.File]::ReadLines($item.FullName)){
            $n++
            $code=[regex]::Replace($lineText,'"(?:\\.|[^"\\])*"|//.*',{param($m) ' '*$m.Length})
            if($code -match '\bobject\s+(\w+)'){$obj=$Matches[1]}
            if($owner -and $obj -cne $owner -and $op -ne 'references'){continue}
            foreach($m in [regex]::Matches($code,'\b[A-Za-z_]\w*')){
                $name=$m.Value
                $decl=$code.Substring(0,$m.Index) -match '\b(function|object|var|const|enum|interface)\s+$'
                if($op -eq 'complete'){
                    if($decl -and $name.StartsWith($prefix) -and !$found[$name]){$found[$name]=1;$name}
                }elseif($word -and $name -ceq $word -and ($op -eq 'references' -or $decl)){
                    if($op -eq 'signature' -and $code -notmatch '\bfunction\s+'){continue}
                    [ordered]@{file=$item.FullName;line=$n;column=($m.Index+1);text=$lineText.Trim()}
                }
            }
        }
    }
}
function Serve-Doo {
    while($null -ne ($msg=[Console]::ReadLine())){
        $req=$null
        try{
            $req=$msg|ConvertFrom-Json
            $result=@(Query-Doo $req.method $req.file $req.line $req.column)
            $response=@{id=$req.id;result=$result}
        }catch{$response=@{id=$req.id;error=$_.Exception.Message}}
        [Console]::WriteLine((ConvertTo-Json -InputObject $response -Compress -Depth 6))
    }
}