param([switch]$Editor,[string]$BuildRoot='',[string]$EngineRoot='D:\Epic\UE_5.8')
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'BuildFingerprint.ps1')
$projectRoot=Split-Path $PSScriptRoot -Parent
if($Editor){
    $exe=Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    $module=Join-Path $projectRoot 'Binaries\Win64\UnrealEditor-CreatureFrontier.dll'
}else{
    if(!$BuildRoot){throw '请指定 Editor 或 BuildRoot'}
    $exe=Join-Path $BuildRoot 'CreatureFrontier\Binaries\Win64\CreatureFrontier.exe'
    $module=$exe
}
$hash=Get-FrontierBuildFingerprint -LiteralPath $module
$run=Join-Path $projectRoot ('Saved\DoorQA\'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[Guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $run | Out-Null
Write-Host "实体门专项证据：$run"
# 七个进程共用本次新目录，不覆盖正式存档，也不复用上次可能残留的测试档。
$userDir=Join-Path $run 'Isolated'
$saveRoot=Join-Path $userDir 'Saved/SaveGames'
New-Item -ItemType Directory -Path $saveRoot | Out-Null
$results=@()
foreach($case in @(@('CFDoorTest','CF_DOOR PASS'),@('CFDoorOpenRead','CF_DOOR_OPEN_READ PASS'),@('CFDoorClosedRead','CF_DOOR_CLOSED_READ PASS'),@('CFDoorNavigationTest','CF_DOOR_NAV PASS yaw=0'),@('CFDoorNavigationRotatedTest','CF_DOOR_NAV PASS yaw=90'),@('CFDoorPlayerTest','CF_DOOR_PLAYER PASS yaw=0'),@('CFDoorPlayerRotatedTest','CF_DOOR_PLAYER PASS yaw=90'))){
    $log=Join-Path $run ($case[0]+'.log')
    $arguments=@(('-UserDir="'+$userDir+'"'),'-game',('-'+$case[0]),'-nullrhi','-nosound','-unattended','-nop4',('-abslog="'+$log+'"'))
    $openInput=Join-Path $saveRoot 'DoorOpen.sav';$closedInput=Join-Path $saveRoot 'DoorGood.sav'
    $inputHashes=if($case[0] -ne 'CFDoorTest'){@((Get-FileHash -LiteralPath $openInput).Hash,(Get-FileHash -LiteralPath $closedInput).Hash)}else{@()}
    if($Editor){$arguments=@((Join-Path $projectRoot 'CreatureFrontier.uproject'))+$arguments}
    $process=Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    if(!$process.WaitForExit(60000)){$process.Kill();$process.WaitForExit();throw '实体门专项超时'}
    if($process.ExitCode -ne 0 -or !(Select-String -LiteralPath $log -SimpleMatch $case[1] -Quiet) -or
        !(Select-String -LiteralPath $log -SimpleMatch 'LogExit: Exiting.' -Quiet) -or
        (Select-String -LiteralPath $log -Pattern 'CF_\w+ FAIL|Fatal error|Assertion failed|Ensure condition failed' -Quiet)){throw "实体门专项未通过：$log"}
    if($case[0] -eq 'CFDoorTest' -and !(Select-String -LiteralPath $log -SimpleMatch 'CF_DOOR_FRAME PASS' -Quiet)){throw '缺少开门侧地板工地存读与净空检查'}
    if($case[0] -like 'CFDoorNavigation*' -and !(Select-String -LiteralPath $log -SimpleMatch 'CF_DOOR_NAV_CLOSED PASS' -Quiet)){throw '缺少真实闭门等待成功标记'}
    if($inputHashes.Count -and ((Get-FileHash -LiteralPath $openInput).Hash -ne $inputHashes[0] -or (Get-FileHash -LiteralPath $closedInput).Hash -ne $inputHashes[1])){throw '跨进程读取改写了实体门输入存档'}
    if((Get-FrontierBuildFingerprint -LiteralPath $module) -ne $hash){throw '专项期间程序模块发生变化'}
    $results+=[pscustomobject]@{Case=$case[0];Pass=$true;BuildSHA256=$hash;Log=$log}
    $results | Export-Csv -LiteralPath (Join-Path $run 'Results.csv') -NoTypeInformation
    Write-Host ($case[0]+' 已通过')
}
foreach($slot in @('DoorLegacy29','DoorGood','DoorBad','DoorOpen','DoorFrame')){
    $path=Join-Path $saveRoot ($slot+'.sav')
    if(!(Test-Path -LiteralPath $path -PathType Leaf)){throw ("未生成实体门测试存档："+$slot)}
    $archive=Join-Path $run ($slot+'.sav')
    [IO.File]::Copy($path,$archive,$false)
    if((Get-FrontierBuildFingerprint $path) -ne (Get-FrontierBuildFingerprint $archive)){throw '实体门存档副本核对失败'}
}
Write-Host '实体门七进程专项通过；图形与扩展导航样本另行验收'
