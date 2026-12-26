param([string]$BuildRoot='',[string]$ReadInputPath='',[switch]$Farm,[switch]$Prepare,[switch]$Scout,[switch]$Rescue,[switch]$Recovery,[switch]$Rearm,[switch]$Flank,[switch]$Melee,[switch]$Dodge,[switch]$Defeat,[switch]$CombatTrace,[switch]$Resume,[switch]$Preview,[ValidateSet('960x540','1280x720')][string]$Resolution='1280x720')
$ErrorActionPreference='Stop'
if($Defeat -and (!$Flank -or (!$Resume -and (!$Melee -or !$Dodge)))){throw '完整击败验证须接在共同近战／跳跃流程中；恢复只读胜利完成档'}
if($Rearm -and !$Recovery){throw '战后补给必须使用原恢复流程'}
if($Dodge -and !$Melee){throw '跳跃应对专项必须接在完整共同近战流程中'}
if($Melee -and (!$Flank -or !$CombatTrace -or $Resume)){throw '近战整合仅用于开启追踪的完整北侧接敌链；中途恢复不重复攻击'}
if($CombatTrace -and !$Flank){throw '战斗结算追踪仅用于真实绕行接敌或自身中途恢复'}
$projectRoot=Split-Path $PSScriptRoot -Parent
$header=Get-Content -LiteralPath (Join-Path $projectRoot 'Source/CreatureFrontier/FrontierSaveGame.h') -Raw -Encoding UTF8
$versionMatch=[regex]::Match($header,'(?m)^inline\s+constexpr\s+int32\s+FrontierCurrentSaveVersion\s*=\s*(\d+)\s*;')
if(!$versionMatch.Success){throw '无法核对当前存档版本'}
$version=[int]$versionMatch.Groups[1].Value
. (Join-Path $PSScriptRoot 'BuildFingerprint.ps1')
if($ReadInputPath){$ReadInputPath=(Resolve-Path -LiteralPath $ReadInputPath).Path}
if(([int][bool]$Farm+[int][bool]$Prepare+[int][bool]$Scout+[int][bool]$Rescue+[int][bool]$Recovery+[int][bool]$Flank) -gt 1){throw '农业、装备、接敌、救援、恢复与绕行模式不能同时指定'}
if($Rescue){$Scout=$true}
if(($Farm -or $Prepare -or $Scout -or $Recovery -or $Flank) -and !$ReadInputPath){throw '农业、装备、接敌、恢复或绕行段必须提供真实完成档'}
if($Resume -and !$Farm -and !$Prepare -and !$Scout -and !$Recovery -and !$Flank){throw 'Resume仅用于农业、装备、接敌、基地或绕行中途恢复；原开局恢复仍只需ReadInputPath'}
$readMode=if($Farm -or $Prepare -or $Scout -or $Recovery -or $Flank){[bool]$Resume}else{[bool]$ReadInputPath}
$prefix=if($Flank){'StarterFlank'}elseif($Recovery){'StarterRecovery'}elseif($Rescue){'StarterRescue'}elseif($Scout){'StarterScout'}elseif($Prepare){'StarterPrep'}elseif($Farm){'StarterFarm'}else{'StarterJourney'}
$module=if($BuildRoot){Join-Path $BuildRoot 'CreatureFrontier/Binaries/Win64/CreatureFrontier.exe'}else{Join-Path $projectRoot 'Binaries/Win64/UnrealEditor-CreatureFrontier.dll'}
$hash=Get-FrontierBuildFingerprint -LiteralPath $module;$sourceHash=if($ReadInputPath){Get-FrontierBuildFingerprint -LiteralPath $ReadInputPath}else{''}
$run=Join-Path $projectRoot ('Saved/'+$prefix+'QA/'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[Guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $run|Out-Null
$userDir=Join-Path $run 'Isolated'
$saved=Join-Path $userDir 'Saved'
$started=$null;$log=Join-Path $run 'StarterJourney.log'
$mutex=[Threading.Mutex]::new($false,'Local\CreatureFrontierStarterJourneyQA')
if(!$mutex.WaitOne(0)){$mutex.Dispose();throw '正常开局旅程专项正在运行'}
try{
    $slots=Join-Path $saved 'SaveGames';New-Item -ItemType Directory -Path $slots -Force|Out-Null
    if($ReadInputPath){Copy-Item -LiteralPath $ReadInputPath -Destination (Join-Path $slots ($prefix+'Input.sav'))}
    $flag='-CF'+$prefix+$(if($readMode){'Read'}else{'Test'})
    $arguments=@($flag,'-nullrhi','-nosound','-unattended','-nop4',('-UserDir="'+$userDir+'"'),('-abslog="'+$log+'"'))
    if($CombatTrace){$arguments+='-CFCombatTrace'}
    if($Melee){$arguments+='-CFStarterFlankMelee'}
    if($Dodge){$arguments+='-CFStarterFlankDodge'}
    if($Rearm){$arguments+='-CFStarterRecoveryRearm'}
    if($Defeat){$arguments+='-CFStarterFlankDefeat'}
    if($Preview){$size=$Resolution.Split('x');$arguments=@($arguments|Where-Object {$_ -ne '-nullrhi'})+@(('-CF'+$prefix+'Preview'),'-RenderOffscreen','-ForceRes',('-ResX='+$size[0]),('-ResY='+$size[1]),'-norhithread','-forcerhibypass','-ExecCmds="t.MaxFPS 60,r.MotionBlurQuality 0,r.AntiAliasingMethod 1"')}
    $exe=if($BuildRoot){$module}elseif($Preview){'D:/Epic/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe'}else{'D:/Epic/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'}
    if(!$BuildRoot){$arguments=@(('"'+(Join-Path $projectRoot 'CreatureFrontier.uproject')+'"'),'-game')+$arguments}
    $started=[DateTime]::UtcNow
    [pscustomobject]@{BuildRoot=$BuildRoot;Farm=[bool]$Farm;Prepare=[bool]$Prepare;Scout=[bool]$Scout;Rescue=[bool]$Rescue;Recovery=[bool]$Recovery;Rearm=[bool]$Rearm;Flank=[bool]$Flank;Melee=[bool]$Melee;Dodge=[bool]$Dodge;Defeat=[bool]$Defeat;CombatTrace=[bool]$CombatTrace;Resume=$readMode;ReadInputPath=$ReadInputPath;InputSHA256=$sourceHash;Preview=[bool]$Preview;Resolution=$Resolution;BuildSHA256=$hash}|Export-Csv (Join-Path $run 'Run.csv') -NoTypeInformation
    Write-Host ('正常开局伙伴旅程：'+$run)
    $p=Start-Process -FilePath $exe -ArgumentList $arguments -WindowStyle Hidden -PassThru
    $timeout=if($Farm){300000}else{240000}
    if(!$p.WaitForExit($timeout)){$p.Kill();$p.WaitForExit();throw '开局旅程超时'}
    $raw=Get-Content -LiteralPath $log -Raw
    if($p.ExitCode -ne 0 -or $raw -match '\bFAIL\b|Fatal error|Assertion failed' -or !$raw.Contains('LogExit: Exiting.')){throw ('开局旅程失败：'+$log)}
    $markers=@('CF_STARTER_SOURCE PASS','CF_STARTER_RESOURCE PASS sourcePaid=3 experience=3','CF_STARTER_PRODUCTION PASS materialPaid=0 produced=3 rewards=24 material=33 claimed=3',"CF_STARTER_LIFE PASS version=$version positionRetained=1 claimed=3 material=33 food=0 ecology=3",'CF_STARTER_JOURNEY PASS reason=complete')
    if(!$ReadInputPath){
        $markers+='CF_STARTER_JOIN PASS input=1 foodPaid=3 material=18 capture=7 samePet=1'
        $offer=[regex]::Matches($raw,'CF_STARTER_OFFER pet=([0-9a-fA-F-]+) distance=([\d.]+)')
        if($offer.Count -ne 1 -or [double]$offer[0].Groups[2].Value -gt 250 -or !$raw.Contains('CF_STARTER_SOURCE PASS read=0 defaultSupplies=1 pet='+$offer[0].Groups[1].Value)){throw '未对同一只野生生物在有效距离内单次分享'}
    }elseif($prefix -eq 'StarterJourney'){
        $mid=[regex]::Match($raw,'CF_STARTER_INPUT version=(\d+) pet=([0-9a-fA-F-]+)')
        if(!$mid.Success -or [int]$mid.Groups[1].Value -lt 38 -or [int]$mid.Groups[1].Value -gt $version -or !$raw.Contains('CF_STARTER_SOURCE PASS read=1 defaultSupplies=0 pet='+$mid.Groups[2].Value) -or $raw.Contains('CF_STARTER_OFFER')){throw '未恢复受支持的开局中途档与原伙伴，或重复分享'}
    }
    if($Farm){
        $markers=@('CF_STARTER_FARM_SOURCE PASS','CF_STARTER_FARM_SEEDS PASS foodPaid=1 fiberPaid=1 seeds=3 input=1','CF_STARTER_FARM_ASSIGN PASS input=1 seedsStored=2 seedsRetained=1 samePet=1','CF_STARTER_FARM_HARVEST PASS farmFood=2 experience=5 claimed=4 medicine=3','CF_STARTER_FARM_LIFE PASS version=38 positionRetained=1 material=13 food=2 storedFood=0 seeds=1 claimed=4','CF_STARTER_FARM PASS reason=complete')
        if(!$readMode){$markers+=@('CF_STARTER_FARM_BUILD PASS input=1 paid=18 material=13','CF_STARTER_FARM_GATHER PASS fiber=1 nodePaid=1 input=1')}
    }
    if($Prepare){
        $markers=@('CF_STARTER_PREP_SOURCE PASS','CF_STARTER_PREP_VEST PASS input=1 cost=12 material=0 advisoryOnly=1','CF_STARTER_PREP_HINTS PASS states=5 toggles=2','CF_STARTER_PREP_LIFE PASS version=38 positionRetained=1 material=0 food=2 seeds=1 medicine=3 gear=2 claimed=4','CF_STARTER_PREP PASS reason=complete')
        if(!$readMode){$markers+=@('CF_STARTER_PREP_SPEAR PASS input=1 cost=8 material=5 vestRejected=1','CF_STARTER_PREP_RESOURCE PASS produced=7 sourcePaid=7 experience=12')}
    }
    if($Scout){
        $markers=@('CF_STARTER_SCOUT_SOURCE PASS','CF_STARTER_SCOUT_LIFE PASS version=38 positionRetained=1 homeRetained=1 suppliesRetained=1 claimed=4 bossAlive=1 avoid=1','CF_STARTER_SCOUT PASS reason=complete')
        if(!$readMode -and !$Rescue){$markers+=@('CF_STARTER_SCOUT_COMMAND PASS focus=1 special=1 samePet=1','CF_STARTER_SCOUT_CONTACT PASS')}
        if($Rescue -and !$readMode){$markers+='CF_STARTER_RESCUE_HEAL PASS input=1 medicinePaid=1 restored=40 samePet=1 avoid=1'}
        if($Rescue){$markers+=@('CF_PLACED_HABITAT_SOURCE PASS count=2 positionRetained=1 healthRetained=1 originalRanges=1','CF_PLACED_HABITAT_LIFE PASS count=2 positionRetained=1 homePersisted=1 safeSeconds=2','CF_STARTER_RESCUE_BUDGET PASS')}
    }
    if($Recovery){
        $markers=@('CF_STARTER_RECOVERY_SOURCE PASS','CF_STARTER_RECOVERY_GATHER PASS input=1 material=10 sourcePaid=10 experience=12','CF_STARTER_RECOVERY_MEDICINE PASS crafted=2 materialPaid=10 selfUsed=1 retained=1 fullHealthReject=1','CF_STARTER_RECOVERY_LIFE PASS version=38 positionRetained=1 heroHP=100 petFull=1 medicine=1 material=0 claimed=4','CF_STARTER_RECOVERY PASS reason=complete')
        if($Rearm){$markers=@('CF_STARTER_RECOVERY_SOURCE PASS','CF_STARTER_RECOVERY_GATHER PASS input=1 material=5 sourcePaid=5 experience=12','CF_STARTER_RECOVERY_MEDICINE PASS crafted=1 materialPaid=5 selfUsed=1 retained=1 fullHealthReject=1','CF_STARTER_RECOVERY_LIFE PASS version=38 positionRetained=1 heroHP=100 petFull=1 medicine=1 material=0 claimed=4','CF_STARTER_RECOVERY PASS reason=complete','CF_STARTER_RECOVERY_HINTS PASS states=2')}
        else{$markers+='CF_STARTER_RECOVERY_HINTS PASS states=3'}
        if(!$readMode){$markers+='CF_STARTER_RECOVERY_REST PASS input=1 samePet=1 facility=1'}
    }
    if($Flank){
        $claimed=if($Defeat){5}else{4}
        $medicine=if($Defeat){2}else{1}
        $markers=@('CF_STARTER_FLANK_SOURCE PASS',('CF_STARTER_FLANK_LIFE PASS version=38 positionRetained=1 homeRetained=1 medicine='+$medicine+' claimed='+$claimed+' safeSeconds=2'),'CF_STARTER_FLANK PASS reason=complete')
        if($Defeat){$markers+='CF_STARTER_VICTORY PASS bossDown=1 claimed=5 materialReward=20 captureReward=3 duplicateReject=1 loot=1'}
        $markers+='CF_STARTER_FLANK_COOLDOWN_SOURCE PASS'
        if(!$readMode){$markers+='CF_STARTER_FLANK_COOLDOWN_MID PASS revision=1 positive='}
        if(!$readMode){$markers+=@('CF_STARTER_FLANK_COMMAND PASS focus=1 specialBinding=1 samePet=1 avoid=1','CF_STARTER_FLANK_CONTACT PASS')}
    }
    if($Defeat -and $Resume){$markers=@('CF_STARTER_VICTORY_READ PASS version=38 claimed=5 alpha=1 duplicateReject=1 positionRetained=1')}
    foreach($marker in $markers){if(!$raw.Contains($marker)){throw ('缺少开局旅程证据：'+$marker)}}
    if($Melee){
        $match=[regex]::Match($raw,'CF_STARTER_FLANK_MELEE PASS input=1 pending=1 boss=([A-F0-9]+) pet=([A-F0-9]+)')
        if(!$match.Success){throw '缺少实际左键近战结算证据'}
        $boss=$match.Groups[1].Value;$pet=$match.Groups[2].Value
        if($raw -notmatch ('CF_PLAYER_MELEE_TRACE target='+$boss+' raw=35\.00 applied=35\.00 spear=1') -or $raw -notmatch ('CF_CREATURE_DAMAGE_TRACE victim='+$boss+' attacker='+$pet+' raw=')){throw '缺少玩家长矛和原伙伴对同一首领的独立伤害来源'}
        if($Defeat -and [regex]::Matches($raw,('CF_PLAYER_MELEE_TRACE target='+$boss+' raw=35\.00 applied=35\.00 spear=1')).Count -lt 2){throw '缺少连续多次实际长矛命中，不能只算攻击请求'}
        if($Dodge -and (!$raw.Contains('CF_STARTER_DODGE PASS input=1 inRange=1 above=1 healthRetained=1') -or $raw -notmatch ('CF_ALPHA_PLAYER_TRACE boss='+$boss+' distance=\S+ height=\S+ inRange=1 above=1 sight=1 applied=0\.00'))){throw '缺少圈内原跳跃实际避开震地伤害的结算证据'}
    }
    if($CombatTrace -and !$readMode -and (!$raw.Contains('CF_SKILL_TRACE_BEGIN') -or (!$raw.Contains('CF_SKILL_TRACE_RESOLVE') -and !$raw.Contains('CF_SKILL_TRACE_CANCEL')) -or !$raw.Contains('CF_CREATURE_DAMAGE_TRACE'))){throw '战斗追踪缺少实际蓄力、结算或取消及真实伤害记录'}
    if($Preview){
        $pattern=if($Scout){'CF_STARTER_SCOUT_PREVIEW_ROOT [^\r\n]*[/\\]([A-F0-9]{32})'}elseif($Prepare){'CF_STARTER_PREP_PREVIEW_ROOT [^\r\n]*[/\\]([A-F0-9]{32})'}elseif($Farm){'CF_STARTER_FARM_PREVIEW_ROOT [^\r\n]*[/\\]([A-F0-9]{32})'}else{'CF_STARTER_PREVIEW_ROOT [^\r\n]*[/\\]([A-F0-9]{32})'}
        if($Recovery){$pattern='CF_STARTER_RECOVERY_PREVIEW_ROOT [^\r\n]*[/\\]([A-F0-9]{32})'}
        if($Flank){$pattern='CF_STARTER_FLANK_PREVIEW_ROOT [^\r\n]*[/\\]([A-F0-9]{32})'}
        $root=[regex]::Match($raw,$pattern);if(!$root.Success){throw '缺少独立截图目录'}
        $scenes=if($ReadInputPath){@('Working','ReadyForFarm')}else{@('Approach','Joined','Working','ReadyForFarm')}
        if($Farm){$scenes=if($readMode){@('Crafting','Assigned','Harvested','Home')}else{@('Planning','Built','Fiber','Crafting','Assigned','Harvested','Home')}}
        if($Prepare){$scenes=if($readMode){@('VestReady','SpearOff','VestOff','Prepared')}else{@('NeedSpear','Spear','Collecting','VestReady','SpearOff','VestOff','Prepared')}}
        if($Scout){$scenes=if($readMode){@('Returned')}else{@('Departure','Contact','Engaged','Returned')}}
        if($Rescue){$scenes=@('Returned')}
        if($Recovery){$scenes=@('Resting','Gathered','MedicineReady','Resupplied','Recovered')}
        if($Flank){$scenes=if($readMode){@('Returned')}else{@('Departure','Contact','Engaged','Returned')}}
        foreach($name in $scenes){
            $path=Join-Path $saved ($prefix+'Preview/'+$root.Groups[1].Value+'/'+$name+'.png')
            if(!(Test-Path $path) -or (Get-Item $path).LastWriteTimeUtc -lt $started){throw '缺少本轮新图'}
            $bytes=[IO.File]::ReadAllBytes($path);if($bytes.Length -lt 1000 -or $bytes[0] -ne 137 -or $bytes[1] -ne 80){throw '截图格式错误'}
            $w=[int]$bytes[16]*16777216+[int]$bytes[17]*65536+[int]$bytes[18]*256+[int]$bytes[19];$h=[int]$bytes[20]*16777216+[int]$bytes[21]*65536+[int]$bytes[22]*256+[int]$bytes[23]
            if(($w.ToString()+'x'+$h) -ne $Resolution){throw '截图尺寸错误'};Copy-Item -LiteralPath $path -Destination (Join-Path $run ($name+'.png'))
        }
    }
    if((Get-FrontierBuildFingerprint -LiteralPath $module) -ne $hash -or ($ReadInputPath -and (Get-FrontierBuildFingerprint -LiteralPath $ReadInputPath) -ne $sourceHash)){throw '程序或输入源改变'}
    [pscustomobject]@{Pass=$true;BuildSHA256=$hash;DoneSHA256=(Get-FrontierBuildFingerprint -LiteralPath (Join-Path $slots ($prefix+'Done.sav')));Log=$log}|Export-Csv (Join-Path $run 'Results.csv') -NoTypeInformation
    if($Defeat -and $Resume){Write-Host '真实胜利完成档冷启动恢复、位置／奖励保持与重复领奖拒绝通过';return}
    if($Defeat){Write-Host '真实持续共同战斗、首领击败、掉落／第五项领奖及返家存读通过；图形仍须目视';return}
    if($Flank){Write-Host '真实恢复档的绕行接敌、伙伴实际伤害、避战返家及存读通过；图形仍须目视，不代表首领击败';return}
    if($Recovery){Write-Host '真实返家来源的伙伴休息、实际采料、制作补药和玩家治疗存读通过；图形仍须目视，不代表再次战斗通过'}elseif($Rescue){Write-Host '真实倒地来源的药品救援、有限补给支援、避战返家及存读通过；图形仍须目视，不代表首领击败'}elseif($Scout){Write-Host '真实来源接敌撤离、家园补给保留与存读通过；图形仍须目视，不代表首领击败或倒地救援通过'}elseif($Prepare){Write-Host '真实农业档的装备制作、原料守恒、准备提示与存读通过；不证明首领战斗通过'}elseif($Farm -and $readMode){Write-Host '自身采纤维中途档恢复、返基地制种、伙伴两次收获及第四项领奖通过'}elseif($Farm){Write-Host '真实开局档经原预览建圃、实际采纤维、制种、伙伴两次收获及第四项领奖通过；图形仍须目视'}elseif($ReadInputPath){Write-Host '自身结交中途档独立恢复、实际返基地生产、第三项领奖和存读通过；农业段仍待继续'}else{Write-Host '正常默认补给下实际走近、结交、返基地生产和前三项奖励通过；农业段仍待继续'}
}finally{
    try{
        if($started){
            foreach($suffix in @('Mid','Done','Blocked')){
                $path=Join-Path $slots ($prefix+$suffix+'.sav')
                if((Test-Path -LiteralPath $path) -and (Get-Item -LiteralPath $path).LastWriteTimeUtc -ge $started){
                    Copy-Item -LiteralPath $path -Destination (Join-Path $run ($prefix+$suffix+'-generated.sav'))
                }
            }
        }
    }finally{$mutex.ReleaseMutex();$mutex.Dispose()}
}
