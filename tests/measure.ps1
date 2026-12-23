param([string]$Program=(Join-Path $PSScriptRoot '..\build\CodexGameMode.exe'),[ValidateRange(5,600)][int]$Duration=30)
$exe=(Resolve-Path -LiteralPath $Program -ErrorAction Stop).Path
function Measure-CgmRun([int]$seconds) {
    $old=@{}
    $cpu=0
    $clock=[Diagnostics.Stopwatch]::StartNew()
    $rows=foreach($i in 0..$seconds){
        if ($i -gt 0) { Start-Sleep -Milliseconds 1000 }
        $ps=@(Get-Process -Name CodexGameMode -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe})
        $ws=0;$commit=0;$handles=0
        foreach($app in $ps){
            $ws+=$app.WorkingSet64;$commit+=$app.PrivateMemorySize64;$handles+=$app.HandleCount
            $value=$app.TotalProcessorTime.TotalSeconds
            if($old.ContainsKey($app.Id)){$cpu+=$value-$old[$app.Id]}
            $old[$app.Id]=$value
        }
        [pscustomobject]@{n=$ps.Count;sumWS=[Math]::Round($ws/1MB,2);sumCommit=[Math]::Round($commit/1MB,2);handles=$handles}
    }
    $elapsed=$clock.Elapsed.TotalSeconds
    "Seconds={0:N2} CpuSeconds={1:N5} Percent={2:N4}" -f $elapsed,$cpu,($cpu/$elapsed/[Environment]::ProcessorCount*100)
    $rows|Measure-Object n,sumWS,sumCommit,handles -Average -Minimum -Maximum | Format-Table Property,Count,Average,Minimum,Maximum
    $cmids=@(Get-Process -Name CodexGameMode -ErrorAction SilentlyContinue |Where-Object {$_.Path -eq $exe} |Select-Object -ExpandProperty Id)
    $private=(Get-Counter -Counter '\Process(CodexGameMode*)\Working Set - Private','\Process(CodexGameMode*)\ID Process' -ErrorAction SilentlyContinue).CounterSamples
    $paths=@($private|Where-Object {$_.Path.EndsWith('\id process') -and [int]$_.CookedValue -in $cmids}|ForEach-Object {$_.Path.Split('\')[-2]})
    [double]$sum=($private|Where-Object {$_.Path.EndsWith('\working set - private') -and $_.Path.Split('\')[-2] -in $paths}|Measure-Object CookedValue -Sum).Sum
    "PrivateWSMiB={0:N2}" -f ($sum/1MB)
}
& $exe --status | Out-String
Measure-CgmRun $Duration
& $exe --status | Out-String
