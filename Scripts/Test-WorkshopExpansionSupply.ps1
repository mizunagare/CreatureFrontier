param(
    [Parameter(Mandatory=$true)][string]$ReadInputPath,
    [string]$BuildRoot=''
)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot 'BuildFingerprint.ps1')
$ReadInputPath=(Resolve-Path -LiteralPath $ReadInputPath).ProviderPath
$module=if($BuildRoot){Join-Path $BuildRoot 'CreatureFrontier/Binaries/Win64/CreatureFrontier.exe'}else{Join-Path $root 'Binaries/Win64/UnrealEditor-CreatureFrontier.dll'}
$saved=if($BuildRoot){Join-Path $BuildRoot 'CreatureFrontier/Saved'}else{Join-Path $root 'Saved'}
$hash=Get-FrontierBuildFingerprint -LiteralPath $module
$sourceHash=Get-FrontierBuildFingerprint -LiteralPath $ReadInputPath
$run=Join-Path $root ('Saved/ExpansionSupplyQA/'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[guid]::NewGuid().ToString('N').Substring(0,8))
$slots=Join-Path $saved 'SaveGames'
New-Item -ItemType Directory -Path $run | Out-Null
New-Item -ItemType Directory -Path $slots -Force | Out-Null
$mutex=[Threading.Mutex]::new($false,'Local\CreatureFrontierSeedPersistenceQA')
if(!$mutex.WaitOne(0)){$mutex.Dispose();throw '另一个测试正在使用相同存档槽'}
$protected=@()
$started=$null
$log=Join-Path $run 'Supply.log'
$scope='加工完成现场实采灌木3、石料5，取出加工材料4，存入原箱并读回；未施工'
$record=[ordered]@{BuildSHA256=$hash;SourceSHA256=$sourceHash;Source=$ReadInputPath;BuildRoot=$BuildRoot;Scope=$scope;Log=$log}
try {
    [pscustomobject]$record | Export-Csv (Join-Path $run 'Run.csv') -NoTypeInformation
    foreach($name in @('SeedSupplyInput','WorkshopExpansionSupplied','WorkshopExpansionBlocked')){
        $path=Join-Path $slots ($name+'.sav')
        if([IO.Path]::GetFullPath($path) -eq $ReadInputPath){throw '测试需要独立的来源副本'}
        $backup=Join-Path $run ($name+'-before.sav')
        $before=''
        if(Test-Path -LiteralPath $path){
            $entry=Get-Item -LiteralPath $path -Force
            if($entry.PSIsContainer -or $entry.LinkType){throw '拒绝覆盖非常规存档槽'}
            $before=Get-FrontierBuildFingerprint -LiteralPath $path
            Copy-Item -LiteralPath $path -Destination $backup
            if((Get-FrontierBuildFingerprint -LiteralPath $backup) -ne $before){throw '备份校验失败'}
        }
        $protected+=@{Name=$name;Path=$path;Backup=$backup;Hash=$before}
    }
    $inputCopy=Join-Path $slots 'SeedSupplyInput.sav'
    Copy-Item -LiteralPath $ReadInputPath -Destination $inputCopy
    if((Get-FrontierBuildFingerprint -LiteralPath $inputCopy) -ne $sourceHash){throw '来源副本校验失败'}
    $argsList=@('-CFWorkshopExpansionSupply','-nullrhi','-nosound','-unattended','-nop4',('-abslog="'+$log+'"'))
    $exe=if($BuildRoot){$module}else{'D:/Epic/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'}
    if(!$BuildRoot){$argsList=@(('"'+$root+'/CreatureFrontier.uproject"'),'-game')+$argsList}
    Write-Host ('扩建备料证据：'+$run)
    $started=[DateTime]::UtcNow
    $p=Start-Process -FilePath $exe -ArgumentList $argsList -WindowStyle Hidden -PassThru
    if(!$p.WaitForExit(190000)){$p.Kill();$p.WaitForExit();throw '扩建备料超时'}
    $raw=Get-Content -LiteralPath $log -Raw
    if($p.ExitCode -ne 0 -or $raw -match '\bFAIL\b|Fatal error|Assertion failed|Ensure condition failed' -or
       !$raw.Contains('CF_WORKSHOP_EXPANSION_SUPPLY PASS reason=supplied-original-crate') -or
       !$raw.Contains('CF_WORKSHOP_EXPANSION_LEDGER PASS crafted=4 gathered=8 crate=12 houseUntouched=1 brush=3 stone=5 restored=1') -or
       !$raw.Contains('LogExit: Exiting.')){throw ('扩建备料失败：'+$log)}
    $out=Get-Item -LiteralPath (Join-Path $slots 'WorkshopExpansionSupplied.sav')
    if($out.LastWriteTimeUtc -lt $started -or !$out.Length){throw '未生成新备料档'}
    if((Get-FrontierBuildFingerprint -LiteralPath $module) -ne $hash -or
        (Get-FrontierBuildFingerprint -LiteralPath $ReadInputPath) -ne $sourceHash){throw '程序或来源指纹变化'}
    $record.OutputSHA256=Get-FrontierBuildFingerprint -LiteralPath $out.FullName
} finally {
    try {
        $issues=@()
        foreach($entry in $protected){
            try {
                if($started -and $entry.Name -ne 'SeedSupplyInput' -and (Test-Path -LiteralPath $entry.Path) -and
                   (Get-Item -LiteralPath $entry.Path).LastWriteTimeUtc -ge $started){
                    Copy-Item -LiteralPath $entry.Path -Destination (Join-Path $run ($entry.Name+'-generated.sav'))
                }
            } catch {$issues+=$_.Exception.Message}
            try {
                if($entry.Hash){
                    Copy-Item -LiteralPath $entry.Backup -Destination $entry.Path
                    if((Get-FrontierBuildFingerprint -LiteralPath $entry.Path) -ne $entry.Hash){throw ('未能恢复原槽 '+$entry.Name)}
                }elseif(Test-Path -LiteralPath $entry.Path){Remove-Item -LiteralPath $entry.Path}
            } catch {$issues+=$_.Exception.Message}
        }
        if($issues.Count){throw ($issues -join '；')}
    } finally {$mutex.ReleaseMutex();$mutex.Dispose()}
}
if((Get-FrontierBuildFingerprint -LiteralPath (Join-Path $run 'WorkshopExpansionSupplied-generated.sav')) -ne $record.OutputSHA256){throw '输出存档副本不匹配'}
$record.Pass=$true
[pscustomobject]$record | Export-Csv (Join-Path $run 'Results.csv') -NoTypeInformation
Write-Host ($scope+'：验证通过')
