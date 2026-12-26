param([string]$ReadInputPath='',[string]$BuildRoot='',
      [switch]$Read,[switch]$Preview,[switch]$Occupancy,[switch]$BlockedRead,[switch]$FinishWait,[switch]$FinishResume,[switch]$Trace,[ValidateSet('960x540','1280x720')][string]$Resolution='1280x720')
$ErrorActionPreference='Stop'
if(($Occupancy -and ($Read -or $Preview -or $ReadInputPath -or $BlockedRead)) -or (!$Occupancy -and !$ReadInputPath) -or ($BlockedRead -and $Preview)){throw '占位单元不可混用读档或预览；原家园模式必须指定独立输入副本，阻塞退出复现暂不预览'}
if($FinishResume){$FinishWait=$true}
if($FinishWait -and ($Occupancy -or $BlockedRead)){throw '完工等待必须独立使用改建中途档或等待档'}
if($BlockedRead -or $FinishWait){$Read=$true}
$projectRoot=Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot 'BuildFingerprint.ps1')
$header=Get-Content -LiteralPath (Join-Path $projectRoot 'Source/CreatureFrontier/FrontierSaveGame.h') -Raw -Encoding UTF8
$versionMatch=[regex]::Match($header,'(?m)^inline\s+constexpr\s+int32\s+FrontierCurrentSaveVersion\s*=\s*(\d+)\s*;')
if(!$versionMatch.Success){throw '无法核对当前存档版本'}
$currentVersion=[int]$versionMatch.Groups[1].Value
$inputHash='';if($ReadInputPath){$ReadInputPath=(Resolve-Path -LiteralPath $ReadInputPath).Path;$inputHash=Get-FrontierBuildFingerprint -LiteralPath $ReadInputPath}
$module=if($BuildRoot){Join-Path $BuildRoot 'CreatureFrontier\Binaries\Win64\CreatureFrontier.exe'}else{Join-Path $projectRoot 'Binaries\Win64\UnrealEditor-CreatureFrontier.dll'}
$hash=Get-FrontierBuildFingerprint -LiteralPath $module
$run=Join-Path $projectRoot ('Saved\RenovationQA\'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[Guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $run | Out-Null
$userDir=Join-Path $run 'Isolated'
$saved=Join-Path $userDir 'Saved'
$log=Join-Path $run 'Renovation.log'
$started=$null
$mutex=[Threading.Mutex]::new($false,'Local\CreatureFrontierRenovationQA')
if(!$mutex.WaitOne(0)){$mutex.Dispose();throw '原位改建专项正在运行'}
try{
    $slotRoot=Join-Path $saved 'SaveGames';New-Item -ItemType Directory -Path $slotRoot -Force | Out-Null
    if($ReadInputPath){Copy-Item -LiteralPath $ReadInputPath -Destination (Join-Path $slotRoot 'RenovationInput.sav')}
    $flag=if($Occupancy){'-CFRenovationOccupancy'}elseif($BlockedRead){'-CFRenovationBlockedRead'}elseif($Read){'-CFRenovationRead'}else{'-CFRenovationTest'}
    $arguments=@($flag,'-nullrhi','-nosound','-unattended','-nop4',('-UserDir="'+$userDir+'"'),('-abslog="'+$log+'"'))
    if($FinishWait){$arguments+='-CFFinishWait'}
    if($FinishResume){$arguments+='-CFFinishResume'}
    if($Trace){$arguments+='-CFRenovationTrace'}
    if($Preview){$size=$Resolution.Split('x');$arguments=@($arguments|Where-Object {$_ -ne '-nullrhi'})+@('-CFRenovationPreview','-RenderOffscreen','-ForceRes',('-ResX='+$size[0]),('-ResY='+$size[1]),'-norhithread','-forcerhibypass','-ExecCmds="t.MaxFPS 60,r.MotionBlurQuality 0,r.AntiAliasingMethod 1"')}
    $exe=if($BuildRoot){$module}elseif($Preview){'D:\Epic\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe'}else{'D:\Epic\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'}
    if(!$BuildRoot){$arguments=@(('"'+(Join-Path $projectRoot 'CreatureFrontier.uproject')+'"'),'-game')+$arguments}
    $started=[DateTime]::UtcNow;Write-Host ('原家园原位改建专项：'+$run)
    [pscustomobject]@{Occupancy=[bool]$Occupancy;FinishWait=[bool]$FinishWait;FinishResume=[bool]$FinishResume;BlockedRead=[bool]$BlockedRead;Trace=[bool]$Trace;Read=[bool]$Read;Preview=[bool]$Preview;Resolution=$Resolution;BuildSHA256=$hash;ReadInputSHA256=$inputHash;Module=$module;StartedUTC=$started.ToString('o')}|Export-Csv -LiteralPath (Join-Path $run 'Run.csv') -NoTypeInformation
    $process=Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if(!$process.WaitForExit(180000)){$process.Kill();$process.WaitForExit();throw '原位改建专项超时'}
    $raw=Get-Content -LiteralPath $log -Raw
    if($process.ExitCode -ne 0 -or $raw -match '\bFAIL\b|Fatal error|Assertion failed' -or !$raw.Contains('LogExit: Exiting.')){throw ('原位改建专项失败：'+$log)}
    $restoredVersion=0
    if($Read -and !$FinishWait){
        $prefix=if($BlockedRead){'CF_RENOVATION_BLOCK_RESTORE'}else{'CF_RENOVATION_RESTORE'}
        $version=[regex]::Match($raw,($prefix+' PASS version=([0-9]+) '))
        if(!$version.Success -or [int]$version.Groups[1].Value -lt 36 -or [int]$version.Groups[1].Value -gt $currentVersion){throw '缺少受支持的实际改建恢复版本'}
        $restoredVersion=$version.Groups[1].Value
    }
    $markers=if($Occupancy){@('CF_RENOVATION_REFUND_CAPACITY PASS stock=6 oldCost=8 bag=64 retained=1','CF_OWNER_YIELD_CLEARANCE PASS stepDown=1 highDrop=1 box=1 penetrating=1','CF_RENOVATION_OCCUPANCY_DONE PASS','CF_RENOVATION_OCCUPANCY PASS reason=complete')}else{@("CF_RENOVATION_COMPLETED PASS version=$currentVersion modules=19 material=5 cost=8 refund=5 sameId=1 support=1",'CF_RENOVATION_LIFE PASS entered=1 petEntered=1 exited=1 petExited=1 food=0 seed=1 bond=9 material=5 retained=18','CF_RENOVATION PASS reason=complete')}
    $waitHash=''
    if($FinishWait){
        $source=[regex]::Match($raw,'CF_FINISH_SOURCE PASS version=([0-9]+) waiting=([01]) stock=([0-9]+) carried=([0-9]+) supplied=([0-9]+) oldPaid=10')
        if(!$source.Success -or [int]$source.Groups[1].Value -lt 36 -or [int]$source.Groups[1].Value -gt $currentVersion){throw '改建来源版本不受支持'}
        $markers=@('CF_FINISH_IDLE PASS staminaStable=1 nutritionPaid=1 feedbackKept=1 oldPaid=10 supplied=8 bag=995',
            'CF_FINISH_SPACE PASS input=1 spent=3 bag=992 deviceAdded=1',
            'CF_FINISH_SETTLED PASS cost=8 refund=5 bag=997 oldWall=0 identity=1',
            'CF_FINISH_ONCE PASS saved=1 reloaded=1 bag=997 modules=19 retained=18 sameWorker=1','CF_FINISH_WAIT PASS reason=complete')
        if($FinishResume){
            if($raw.Contains('CF_FINISH_FIXTURE')){throw '读取等待档时错误地重复加入占位材料'}
            $markers+="CF_FINISH_SOURCE PASS version=$currentVersion waiting=1 stock=0 carried=0 supplied=8 oldPaid=10"
        }else{
            $markers+=@('waiting=0 stock=5 carried=3 supplied=0 oldPaid=10','CF_FINISH_FIXTURE bag=995 supplied=8')
        }
        if([regex]::Matches($raw,'CF_FINISH_SETTLED PASS').Count -ne 1){throw '退料结算次数不符'}
        $waitHash=Get-FrontierBuildFingerprint -LiteralPath (Join-Path $slotRoot 'RenovationWaiting.sav')
    }
    elseif($BlockedRead){$markers=@("CF_RENOVATION_BLOCK_RESTORE PASS version=$restoredVersion phase=exitOnly",'CF_RENOVATION_EXIT_REPRO PASS moved=1 exited=1 petExited=1 material=5 food=0 seed=1 bond=9','CF_RENOVATION PASS reason=complete')}
    elseif(!$Occupancy){$markers+=if($Read){"CF_RENOVATION_RESTORE PASS version=$restoredVersion stock=5 carried=3 retained=1"}else{@('CF_RENOVATION_HARVEST count=6 material=8','CF_RENOVATION_FAILURES PASS cases=7 cancel=1 fullBagRetained=1 oldCost=10 inventory=8 support=1','CF_RENOVATION_QUEUED PASS modules=19 paid=10 supplied=0 stock=8 material=0 support=1 mapped=1',"CF_RENOVATION_MID PASS version=$currentVersion material=0 stock=5 carried=3 retained=1")}}
    foreach($marker in $markers){if(!$raw.Contains($marker)){throw ('原位改建行为标记缺失：'+$marker)}}
    if($BlockedRead -and $Trace -and $raw -notmatch 'CF_OWNER_YIELD [^\r\n]* fallback=1'){throw '阻塞快照未实际使用新的通道前方让行'}
    if((Get-FrontierBuildFingerprint -LiteralPath $module) -ne $hash -or ($ReadInputPath -and (Get-FrontierBuildFingerprint -LiteralPath $ReadInputPath) -ne $inputHash)){throw '原位改建程序或源副本改变'}
    $midHash=if(!$Read -and !$Occupancy){Get-FrontierBuildFingerprint -LiteralPath (Join-Path $slotRoot 'RenovationMid.sav')}else{''}
    $doneHash=if(!$Occupancy){Get-FrontierBuildFingerprint -LiteralPath (Join-Path $slotRoot 'RenovationDone.sav')}else{''}
    if($Preview){
        $match=[regex]::Match($raw,'CF_RENOVATION_PREVIEW_ROOT [^\r\n]*[/\\]([A-F0-9]{32})');if(!$match.Success){throw '没有原位改建新截图目录'}
        $scenes=if($FinishWait){@('Waiting')}elseif($Read){@('Retained','Completed')}else{@('Planning','Retained','Completed')}
        foreach($scene in $scenes){
            $source=Join-Path $saved ('RenovationPreview\'+$match.Groups[1].Value+'\'+$scene+'.png')
            if(!(Test-Path -LiteralPath $source) -or (Get-Item -LiteralPath $source).LastWriteTimeUtc -lt $started){throw '原位改建截图缺失或不是本轮生成'}
            $bytes=[IO.File]::ReadAllBytes($source);if($bytes.Length -lt 1000 -or $bytes[0] -ne 137 -or $bytes[1] -ne 80){throw '原位改建PNG文件头或大小无效'}
            $width=[int]$bytes[16]*16777216+[int]$bytes[17]*65536+[int]$bytes[18]*256+[int]$bytes[19];$height=[int]$bytes[20]*16777216+[int]$bytes[21]*65536+[int]$bytes[22]*256+[int]$bytes[23]
            if(($width.ToString()+'x'+$height) -ne $Resolution){throw '原位改建PNG实际尺寸不符'}
            Copy-Item -LiteralPath $source -Destination (Join-Path $run ($scene+'.png'))
        }
    }
    [pscustomobject]@{Occupancy=[bool]$Occupancy;FinishWait=[bool]$FinishWait;FinishResume=[bool]$FinishResume;BlockedRead=[bool]$BlockedRead;Trace=[bool]$Trace;Read=[bool]$Read;Preview=[bool]$Preview;Resolution=$Resolution;Pass=$true;BuildSHA256=$hash;ReadInputSHA256=$inputHash;MidSaveSHA256=$midHash;WaitingSHA256=$waitHash;DoneSaveSHA256=$doneHash;Log=$log}|Export-Csv -LiteralPath (Join-Path $run 'Results.csv') -NoTypeInformation
    if($FinishWait){Write-Host '限定容量的改建等待、走到设施制作腾位、单次退料与读档通过；995份容量占用是隔离夹具，并非采集所得'}
    elseif($Occupancy){Write-Host '门洞工人按真实导航离开未来墙体并完工的限定占位单元通过；不代表原家园整链或图形验收'}
    elseif($BlockedRead){Write-Host '真实阻塞快照的退出段复现通过；不代表本进程重新完成采集、改建或进入，完整整链另验'}
    else{Write-Host '原家园原位改建、原伙伴实际供料、承重保留及新入口生活往返通过；图形仍须逐图目视，不代表任意布局或自然风险验收'}
}finally{
    try{
        if($started){foreach($name in @('RenovationMid','RenovationWaiting','RenovationDone','RenovationBlocked')){$path=Join-Path $slotRoot ($name+'.sav');if((Test-Path -LiteralPath $path) -and (Get-Item -LiteralPath $path).LastWriteTimeUtc -ge $started){Copy-Item -LiteralPath $path -Destination (Join-Path $run ($name+'-generated.sav'))}}}
    }finally{$mutex.ReleaseMutex();$mutex.Dispose()}
}
