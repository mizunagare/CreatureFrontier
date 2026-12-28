param(
    [Parameter(Mandatory=$true)][string]$ReadInputPath,
    [string]$BuildRoot='',
    [switch]$Courtyard,
    [switch]$Patio,
    [switch]$PatioRange,
    [switch]$PatioProduce,
    [switch]$PatioWorking,
    [switch]$PatioBlocked,
    [switch]$PatioSeeds,
    [switch]$PatioHarvest,
    [ValidateSet('Start','Resume','Rules','Rest','Bank')][string]$PatioAssist,
    [ValidateSet('Gather','Weave','Carry','Brush','Rules','Reserve','Wait','Refund','Break','Rest','Reassign','Crossing','Refill','Deposit','TakeBack','Pickup','Return','Fulfill','PickupRules','PickupSight','NearScreen','Share','Stop','Late','Screen','HandScreen','GateCancel','GateStock','GateDone','GateMeal','Gate','LatchWood','LatchMove','LatchFit','LatchOpen','LatchFinish','LatchCancel','MealPack','MealServe','MealRecall','MealReturn','MealAfter','MealRules','MealFull','MealPre','MealRest','LatchTake','CrewCarry','CrewUndo','CrewWait','CrewFinish','CrewOpen','CrewFault','CrewWest','DuoGap','DuoPick','DuoDone','DuoCancel','DuoRecall','DuoShare','DuoFull','DuoFault','DuoRest','DuoResume','DuoStop','DuoBare','DuoBareDone','DuoVerify','DuoGuard','DuoSow','DuoHarvest','DuoPantry','DuoMove','DuoMoved')][string]$PatioSupply,
    [switch]$Resume,
    [switch]$FarmRelief,
    [switch]$Preview,
    [switch]$QuickLoad,
    [switch]$Entrance,
    [switch]$Trace,
    [switch]$MealReturn,
    [switch]$PassThru,
    [ValidateSet('960x540','1280x720')][string]$Resolution='1280x720'
)
$ErrorActionPreference='Stop'
if($FarmRelief -and ($PatioSupply -notlike 'Duo*' -or $PatioSupply -eq 'DuoGap')){throw '借调农工需要从缺料或在途档开始'}
if(!$FarmRelief -and $PatioSupply -in @('DuoGuard','DuoSow','DuoHarvest','DuoPantry','DuoMove','DuoMoved')){throw '请添加 -FarmRelief 验证借调农工'}
if($PatioHarvest -and ($PatioBlocked -or $PatioWorking -or $PatioSeeds)){throw '收粮后的存档只能作为独立起点'}
if($PatioHarvest){$PatioProduce=$true}
if($PatioBlocked -and ($PatioWorking -or $PatioSeeds)){throw '仅可读取一份原始受阻现场'}
if($PatioBlocked -or $PatioWorking -or $PatioSeeds){$PatioProduce=$true}
if(($PatioRange -and $PatioProduce) -or ($PatioWorking -and $PatioSeeds)){throw '请只选择侧院生产中的一个起点'}
if($PatioAssist -and ($PatioRange -or $PatioProduce)){throw '单次帮工只接受一个独立起点'}
if($PatioAssist -eq 'Rules' -and $Preview){throw '故障档核验不与画面验收混用'}
if($PatioSupply -and ($PatioRange -or $PatioProduce -or $PatioAssist)){throw '制作台供料只接受一个独立起点'}
if($PatioRange -or $PatioProduce -or $PatioAssist -or $PatioSupply){$Patio=$true}
if($Patio){
    if($Resume -or $Entrance -or $MealReturn){throw '侧院设施搬迁需要原版侧院完工档'}
    $Courtyard=$true
    $QuickLoad=$true
}
if($Resume){$Courtyard=$true}
if($PatioSupply -in @('CrewWest','CrewFault','DuoGuard','DuoPantry','DuoMove','DuoMoved','DuoFault','DuoRest','DuoResume','DuoStop','DuoBare','DuoBareDone','DuoVerify','DuoRecall','MealAfter','MealRules','MealFull','MealRest','MealPre') -and $Preview){throw '隔离规则及冷读复核不生成试玩画面'}
if($PatioSupply -eq 'GateMeal'){$Trace=$true}
if($MealReturn){
    if(!$Courtyard -or $Resume -or !$QuickLoad){throw '进食返程复现只接受指定的完整侧院快捷读档流程'}
    $Trace=$true
}
if($Entrance -and ($Courtyard -or $QuickLoad -or $Preview)){throw '回屋受阻现场验证仅接受未修改的独立来源'}
if($QuickLoad -and !$Courtyard){throw '快捷读档须指定 -Courtyard 或 -Resume'}
if($Preview -and !$Courtyard){throw '图形验收须指定 -Courtyard 或 -Resume'}
$root=Split-Path $PSScriptRoot -Parent
. (Join-Path $PSScriptRoot 'BuildFingerprint.ps1')
$currentVersion=Get-FrontierSaveVersion
$ReadInputPath=(Resolve-Path -LiteralPath $ReadInputPath).ProviderPath
$module=if($BuildRoot){Join-Path $BuildRoot 'CreatureFrontier/Binaries/Win64/CreatureFrontier.exe'}else{Join-Path $root 'Binaries/Win64/UnrealEditor-CreatureFrontier.dll'}
$hash=Get-FrontierBuildFingerprint -LiteralPath $module
$sourceHash=Get-FrontierBuildFingerprint -LiteralPath $ReadInputPath
$run=Join-Path $root ('Saved/ExpansionSupplyQA/'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[guid]::NewGuid().ToString('N').Substring(0,8))
# 每一轮只使用本轮新建的用户目录；快捷槽和故障快照均不接触玩家目录。
$userDir=Join-Path $run 'Isolated'
$saved=Join-Path $userDir 'Saved'
$slots=Join-Path $saved 'SaveGames'
New-Item -ItemType Directory -Path $run | Out-Null
New-Item -ItemType Directory -Path $slots | Out-Null
$started=$null
$log=Join-Path $run 'Supply.log'
$scope='加工完成现场实采灌木3、石料5，取出加工材料4，存入原箱并读回；未施工'
if($Courtyard){$scope='从原箱12材料继续，原工人搬料、侧院地板与栅栏施工、原门通行及恢复'}
if($Resume){$scope='从原工人携料3、原箱9的未交料工地独立续建；不重播选址及初次派工'}
if($Entrance){$scope='原堵路现场：背包12、设施0、箱0；仅回屋存料、出门和恢复，不重播采集或加工'}
if($Patio){$scope='侧院完工档：制作台原库存搬迁、取消、转向、地板支撑及原屋核对'}
if($PatioRange){$scope='侧院原制作台无委托合法、制种委托禁止搬出基地加工范围'}
if($PatioProduce){$scope='原委托侧院内移一格、实采两材料补粮，派原伙伴加工至中段'}
if($PatioWorking){$scope='接续加工档独立完成制种，派原伙伴到运输站取货'}
if($PatioSeeds){$scope='携种独立恢复，送种、原农工照料及收粮进入食槽'}
if($PatioBlocked){$scope='原玩家和制作台间受阻档：保持玩家静止，核对安全绕行与继续加工'}
if($PatioHarvest){$scope='原收获档恢复，进屋取一份、核对农工实际进食和空槽后读回'}
if($PatioAssist){
    $scope=switch($PatioAssist){
        'Start' {'原收粮档，实采纤维、备料、单选运输伙伴帮工后保存'}
        'Bank' {'河岸视线受挡原档，等生物离开、只按一次采集并交接帮工'}
        'Resume' {'帮工中段独立恢复，完工返岗、运种和农圃播种'}
        'Rules' {'异常帮工档拒读、拒写，范围、排他、撤单、改派及缺料返岗'}
        'Rest' {'休息中独立恢复，续工、返岗、运种和农圃播种'}
    }
}
if($PatioSupply){
    $scope=switch($PatioSupply){
        'CrewUndo' {'读回第二批在途，退已交三份，恢复门框，取回随身三份且不能重复'}
        'CrewWait' {'原供料档继续四批交料，站入门扇范围等待，保留做饭委托、体力和通道'}
        'CrewFinish' {'重启门边等待，走进屋让开门扇，装好原门、退四份，关门检查阻断'}
        'CrewOpen' {'重启已装好木门，开门出屋，亲自再派同一伙伴用两份预留原料完成一餐'}
        'CrewWest' {'重启双门关闭现场，仅开西门，工人从西门绕行回家'}
        'CrewFault' {'独立装门故障档，拒绝异常读写并比对原存档'}
        'CrewCarry' {'第23段存入12份，留2份给做饭，原门框装门，第二批在途保存'}
        'DuoGap' {'工人运完三批，台内仅留两份做饭，原门框还差三份'}
        'DuoGuard' {'隔离拒绝检查：种子、作物、存粮均保留工作'}
        'DuoSow' {'河岸实采、做饭制种，农工外出时保护原圃并存一份种子'}
        'DuoHarvest' {'带种档独立重启，运料、返岗、播种、收粮和装门'}
        'DuoPantry' {'原圃粮食、完工门独立恢复，取粮一次，不重复'}
        'DuoMove' {'携料期间搬迁已留种的原农圃，不换编号、不丢种子'}
        'DuoMoved' {'搬迁档独立重启，农工只在新址播种、收粮'}
        'DuoPick' {'单选田间伙伴，真实走到灌木，按缺口采三份，在途保存'}
        'DuoDone' {'重启原台交料，首位伙伴继续施工，退回四份并保留做饭委托'}
        'DuoCancel' {'采集者带料时取消装门，退九份、恢复原门框、三份实物仅能取回一次'}
        'DuoRecall' {'只召回采集者，工人和原工地保留，取回三份不重复'}
        'DuoShare' {'玩家先补一份，重新派同一人，采集者只交两份，剩下一份取回'}
        'DuoFull' {'玩家补齐三份，采集者保留全批，未重复向台内交付'}
        'DuoFault' {'采集、工地和制作台错配，拒绝异常读写并核对原存档'}
        'DuoVerify' {'完工档重启，无重复退料，闭门阻断，开门恢复通行'}
        'DuoRest' {'只让采集者携三份休息，保留工人和送达目标'}
        'DuoResume' {'休息档重启后继续原工地补料、交付和装门'}
        'DuoStop' {'单独召回工人，采集单联动结束，保留九份和三份实物'}
        'DuoBare' {'撤销制作委托，释放两份工料，无配方只采剩余一份'}
        'DuoBareDone' {'无配方重启，交一份，原位装门退四份'}
        'MealPack' {'从双门关好的加工档选台、选伙伴，取一份后保留受阻任务'}
        'MealServe' {'读回携餐伙伴，开北门，交入食槽并实际用餐'}
        'MealRecall' {'单独召回受阻伙伴，保留餐食和农圃岗位'}
        'MealReturn' {'读回已撤销的送餐，隔门不能取回，开门后仅可取回一次'}
        'MealAfter' {'独立读回餐后现场，不再重复发餐'}
        'MealRules' {'独立注入满槽及制种委托，验证保留粮、撤单、重读、拆槽保护和异常档'}
        'MealFull' {'隔离满槽，伙伴携餐到位，等待玩家取一份后仅补回一份'}
        'MealPre' {'从扣粮前一刻的实际派单档冷启动，唯一一份进餐盒'}
        'MealRest' {'取餐前主动休息，读回目标并恢复送餐'}
        'LatchWood' {'从屋内晚餐档出发，留伙伴休息，出西门采十三份木料、下单并备料'}
        'LatchMove' {'门扇受阻拒绝扣料，带着委托和两份原料搬走制作台'}
        'LatchFit' {'原位改装北门，双门关闭时伙伴不能隔墙加工'}
        'LatchOpen' {'读回受阻委托，开门放行，过门时拒绝关门，开始加工'}
        'LatchFinish' {'半程读回，只结算一单并核对门扇占位'}
        'LatchCancel' {'读回受阻委托，主动撤单后开门，不再加工'}
        'LatchTake' {'从完工档出门取货，只能取到一份，重复空取不产生物资'}
        'GateCancel' {'取消只退四份，原地再排再撤不重复退款，原木墙恢复存读'}
        'GateStock' {'半墙现场实走采四份，原台整组补料，原施工伙伴续工，保存施工中段'}
        'GateDone' {'原位改建中段重启、完工退料、门柱与屋顶碰撞和原编号读回'}
        'GateMeal' {'消耗两份旧墙退料制粮，玩家和工人穿过新门，唯一饥饿伙伴取食、农工返岗并读回'}
        'Gate' {'从四份建材档原位改建北墙，制作台交四份、旧墙承重、等料保存'}
        'Screen' {'实体遮挡专项：先确认被挡，原伙伴自行走至侧面再采集'}
        'NearScreen' {'近岸实体遮挡：原尺寸挡板留足双方间隙，备料伙伴绕行再采一份'}
        'Late' {'回程途中玩家补一份，伙伴限量入台，存档后取回多余纤维'}
        'Share' {'伙伴已有一份，玩家手采再送回一份，交货不多采'}
        'Stop' {'玩家撤销委托，保留已采资源，重下同配方不续旧任务'}
        'PickupRules' {'单趟备料损坏读写、普通派工保护、休息召回和直接取回'}
        'PickupSight' {'近岸伙伴挡住资源：派工和采集不穿透，侧移后验证备料、休息与召回'}
        'Pickup' {'原栅栏完工后，单选伙伴并选台，走到河边派单趟备料，采到第一份纤维'}
        'Return' {'单趟采集中独立恢复，采到第二份即送回制作台，走上归途后保存'}
        'Fulfill' {'单趟回程独立恢复，原台交货跟随，玩家再派工编织建材，原屋和存档读回'}
        'Brush' {'原灌木受阻档：原地拒绝、保护储量，向东实走换位后采集一份'}
        'HandScreen' {'玩家采第一份后实体遮挡，停采留料、侧移再按键'}
        'Gather' {'原农工照料第二茬、实采材料和纤维、运输者帮工编织至中段'}
        'Crossing' {'原农工和施工伙伴迎面受阻实档，双方实走回岗，供料完成东栅栏'}
        'Weave' {'编织续工，台内成品4，V选料源并规划东栅栏，首趟携料3'}
        'Rules' {'异常料源、携物、重复派工、休息复原及召回取料'}
        'Reserve' {'编织后再委托一单，只送未预留的三份材料，等待时不消耗体力'}
        'Refund' {'缺料等待时取消工地，仅退回已交三份，保留制作台委托与原料'}
        'Refill' {'缺料档保留原委托与工人，实走采一份材料回台存档'}
        'TakeBack' {'取回委托预留后补回，核对总缺口、优先留料、施工不冒进和读回'}
        'Deposit' {'回台档独立启动，库存存一份、原工人续工、确认预留与原屋'}
        'Wait' {'缺料等待中冷启动，走近制作台撤单，原工人自动取料完工'}
        'Break' {'制作台运料 3 份时按 T，休息存读及单选命令保护'}
        'Reassign' {'携料休息独立恢复，F召回、拒绝带货去运输站、Z取料、重新派工并读回'}
        'Rest' {'携料休息独立恢复，实走运输站尝试改派，原工人自动醒来施工'}
        'Carry' {'制作台取料中独立重启，两次交料、完成东栅栏和保存读回'}
    }
}
$record=[ordered]@{PatioSupply=$PatioSupply;PatioAssist=$PatioAssist;PatioHarvest=[bool]$PatioHarvest;PatioBlocked=[bool]$PatioBlocked;PatioProduce=[bool]$PatioProduce;PatioWorking=[bool]$PatioWorking;PatioSeeds=[bool]$PatioSeeds;PatioRange=[bool]$PatioRange;Patio=[bool]$Patio;Entrance=[bool]$Entrance;Trace=[bool]$Trace;MealReturn=[bool]$MealReturn;Courtyard=[bool]$Courtyard;QuickLoad=[bool]$QuickLoad;Resume=[bool]$Resume;Preview=[bool]$Preview;Resolution=$Resolution;BuildSHA256=$hash;SourceSHA256=$sourceHash;Source=$ReadInputPath;BuildRoot=$BuildRoot;Scope=$scope;Log=$log}
if($FarmRelief){$record.Scope='原农工临时补料（不先按 F 召回）：'+$scope}
$record.FarmRelief=[bool]$FarmRelief
try {
    [pscustomobject]$record | Export-Csv (Join-Path $run 'Run.csv') -NoTypeInformation
    $sourceSlot=if($QuickLoad){'FrontierSlot.sav'}else{'SeedSupplyInput.sav'}
    $inputCopy=Join-Path $slots $sourceSlot
    [IO.File]::Copy($ReadInputPath,$inputCopy,$false)
    if((Get-FrontierBuildFingerprint -LiteralPath $inputCopy) -ne $sourceHash){throw '来源副本校验失败'}
    $argsList=@('-CFWorkshopExpansionSupply','-nullrhi','-nosound','-unattended','-nop4',('-abslog="'+$log+'"'))
    $argsList+=('-UserDir="'+$userDir+'"')
    if($FarmRelief){$argsList+='-CFFarmRelief'}
    if($Entrance){$argsList+=@('-CFWorkshopEntrance','-CFRenovationTrace','-CFFarmApproachTrace')}
    if($Trace){$argsList+=@('-CFRenovationTrace','-CFFarmApproachTrace','-CFFeedingApproachTrace')}
    if($QuickLoad){$argsList+='-CFWorkshopQuickLoad'}
    if($Courtyard){$argsList+='-CFWorkshopCourtyard'}
    if($PatioProduce -or $PatioAssist -or $PatioSupply){$argsList+='-CFPatioProduce'}
    if($PatioSupply){
        $argsList+='-CFPatioSupply'
        if($PatioSupply -in @('Pickup','Return','Fulfill')){$argsList+='-CFPatioPickup'}
        if($PatioSupply -in @('Screen','NearScreen')){$argsList+=@('-CFPatioPickup','-CFPatioOne','-CFPatioScreen','-CFRenovationTrace')}
        if($PatioSupply -eq 'NearScreen'){$argsList+='-CFPatioNearScreen'}
        if($PatioSupply -eq 'Late'){$argsList+='-CFPatioLate'}
        if($PatioSupply -in @('Share','Stop','Late')){$argsList+=@('-CFPatioPickup','-CFPatioOne','-CFPatioGap')}
        if($PatioSupply -eq 'Stop'){$argsList+='-CFPatioStop'}
        if($PatioSupply -in @('PickupRules','PickupSight')){$argsList+=@('-CFPatioPickup','-CFPatioOne','-CFPatioPickupRules')}
        if($PatioSupply -eq 'PickupSight'){$argsList+='-CFPatioPickupSight'}
        if($PatioSupply -eq 'Return'){$argsList+='-CFPatioOne'}
        if($PatioSupply -eq 'Fulfill'){$argsList+='-CFPatioLoaded'}
        if($PatioSupply -eq 'Crossing'){$argsList+=@('-CFPatioCrossing','-CFPatioLoad','-CFFarmApproachTrace')}
        if($PatioSupply -in @('MealReturn','CrewFinish','CrewOpen','CrewWest','DuoPick','DuoDone') -and $Trace){$argsList+='-CFHollowDetourTrace'}
        if($PatioSupply -like 'Meal*'){$argsList+=@('-CFPatioPassage','-CFPatioMeal','-CFFeedingApproachTrace','-CFFarmApproachTrace',('-CF'+$PatioSupply))}
        if($PatioSupply -like 'Crew*'){$argsList+=@('-CFPatioPassage','-CFPatioDoorCrew',('-CF'+$PatioSupply))}
        if($PatioSupply -like 'Duo*'){$argsList+=@('-CFPatioPassage','-CFPatioDuo',('-CF'+$PatioSupply))}
        if($PatioSupply -like 'Latch*'){$argsList+=@('-CFPatioPassage','-CFPatioLatch',('-CF'+$PatioSupply))}
        if($PatioSupply -eq 'GateCancel'){$argsList+=@('-CFPatioPassage','-CFPassageCancel')}
        if($PatioSupply -eq 'GateStock'){$argsList+=@('-CFPatioPassage','-CFPassageStock')}
        if($PatioSupply -eq 'GateDone'){$argsList+=@('-CFPatioPassage','-CFPassageDone')}
        if($PatioSupply -eq 'GateMeal'){$argsList+=@('-CFPatioPassage','-CFPassageMeal')}
        if($PatioSupply -eq 'Gate'){$argsList+='-CFPatioPassage'}
        if($PatioSupply -eq 'HandScreen'){$argsList+=@('-CFPatioHandScreen','-CFRenovationTrace')}
        if($PatioSupply -eq 'Brush'){$argsList+='-CFPatioBrush'}
        if($PatioSupply -in @('Weave','Reserve')){$argsList+='-CFPatioWeaving'}
        if($PatioSupply -eq 'Break'){$argsList+='-CFPatioBreak'}
        if($PatioSupply -eq 'Reassign'){$argsList+='-CFPatioReassign'}
        if($PatioSupply -in @('Rest','Reassign')){$argsList+='-CFPatioColdRest'}
        if($PatioSupply -in @('Carry','Rules','Wait','Refund','Break','Rest','Reassign','Refill','Deposit','TakeBack')){$argsList+='-CFPatioLoad'}
        if($PatioSupply -eq 'Rules'){$argsList+='-CFPatioSupplyRules'}
        if($PatioSupply -eq 'Reserve'){$argsList+='-CFPatioReserve'}
        if($PatioSupply -eq 'Refill'){$argsList+='-CFPatioRefill'}
        if($PatioSupply -in @('Deposit','TakeBack')){$argsList+='-CFPatioDeposit'}
        if($PatioSupply -eq 'TakeBack'){$argsList+='-CFPatioTakeBack'}
        if($PatioSupply -in @('Wait','Refund','Refill','Deposit','TakeBack')){$argsList+='-CFPatioSupplyWait'}
        if($PatioSupply -eq 'Refund'){$argsList+='-CFPatioRefund'}
    }
    if($PatioAssist){
        $argsList+='-CFPatioAssist'
        if($PatioAssist -notin @('Start','Bank')){$argsList+='-CFPatioAssistResume'}
        if($PatioAssist -eq 'Bank'){$argsList+='-CFPatioAssistBank'}
        if($PatioAssist -eq 'Rules'){$argsList+='-CFPatioAssistRules'}
        if($PatioAssist -eq 'Rest'){$argsList+='-CFPatioAssistRest'}
    }
    if($PatioHarvest){$argsList+='-CFPatioHarvest'}
    if($PatioBlocked){$argsList+='-CFPatioBlocked'}
    if($PatioWorking){$argsList+='-CFPatioWorking'}
    if($PatioSeeds){$argsList+='-CFPatioSeeds'}
    if($PatioRange){$argsList+='-CFPatioRange'}
    if($Patio){$argsList+='-CFPatioLife'}
    if($Resume){$argsList+='-CFWorkshopCourtyardResume'}
    if($Preview){
        $size=$Resolution.Split('x')
        $argsList=@($argsList | Where-Object {$_ -ne '-nullrhi'})+@('-CFExpansionPreview','-RenderOffscreen','-ForceRes',
            ('-ResX='+$size[0]),('-ResY='+$size[1]),'-norhithread','-forcerhibypass',
            '-ExecCmds="t.MaxFPS 60,r.MotionBlurQuality 0,r.AntiAliasingMethod 1"')
    }
    $exe=if($BuildRoot){$module}elseif($Preview){'D:/Epic/UE_5.8/Engine/Binaries/Win64/UnrealEditor.exe'}else{'D:/Epic/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'}
    if(!$BuildRoot){$argsList=@(('"'+$root+'/CreatureFrontier.uproject"'),'-game')+$argsList}
    Write-Host ('扩建备料证据：'+$run)
    $started=[DateTime]::UtcNow
    $p=Start-Process -FilePath $exe -ArgumentList $argsList -WindowStyle Hidden -PassThru
    if(!$p.WaitForExit(215000)){$p.Kill();$p.WaitForExit();throw '扩建备料超时'}
    $raw=Get-Content -LiteralPath $log -Raw
    if($p.ExitCode -ne 0 -or $raw -match '\bFAIL\b|Fatal error|Assertion failed|Ensure condition failed' -or
       !$raw.Contains('LogExit: Exiting.')){throw ('扩建验证失败：'+$log)}
    if(($PatioSupply -like 'Duo*' -or $PatioSupply -like 'Crew*' -or $PatioSupply -like 'Gate*' -or $PatioSupply -like 'Latch*' -or $PatioSupply -like 'Meal*') -and $raw.Contains('will be loaded empty because it has been built with different navmesh settings')){throw '地图导航参数不匹配'}
    if((Get-FrontierBuildFingerprint -LiteralPath $inputCopy) -ne $sourceHash){throw '只读输入槽发生变化'}
    if($QuickLoad){
        $loader=[regex]::Match($raw,'CF_WORKSHOP_QUICK PASS F9=1 confirm=1 continued=1 saved=([^\r\n]+)')
        if(!$loader.Success -or [IO.Path]::GetFullPath($loader.Groups[1].Value.Trim()).TrimEnd('\') -ne $saved){throw '未在独立用户目录完成暂停、确认和继续'}
    }
    $done=if($Courtyard){'WorkshopExpansionDone'}else{'WorkshopExpansionSupplied'}
    if($PatioSupply -like 'Duo*' -and $PatioSupply -notin @('DuoGap','DuoVerify','DuoHarvest','DuoPantry','DuoMove','DuoMoved')){
        $match=[regex]::Match($raw,'CF_DUO_SOURCE PASS version=(\d+) ')
        $duoVersion=[int]$match.Groups[1].Value
        if(!$match.Success -or $duoVersion -lt 42 -or $duoVersion -gt $currentVersion){throw '双伙伴来源版本不符'}
        if($FarmRelief){
            if($PatioSupply -in @('DuoPick','DuoBare','DuoGuard','DuoSow')){
                if(!$raw.Contains('CF_FARM_SHIFT_SOURCE PASS assigned=1 linked=0 revision=2') -or
                   !$raw.Contains('CF_FARM_SHIFT_SELECT PASS empty=1 at_post=1 recalled=0')){throw '未证明农工在岗且没有召回'}
            }elseif($duoVersion -ne $currentVersion -or !$raw.Contains('CF_FARM_SHIFT_SOURCE PASS assigned=0 linked=1 revision=6')){
                throw '借调档没有保留双向原圃关系'
            }
        }
    }
    if($PatioSupply -like 'Meal*'){
        $sourceVersion=[regex]::Match($raw,'CF_MEAL_SOURCE PASS active=[01] packed=[01] version=(\d+) ')
        $minVersion=if($PatioSupply -in @('MealPack','MealRecall','MealRules')){39}else{40}
        if(!$sourceVersion.Success -or [int]$sourceVersion.Groups[1].Value -lt $minVersion -or [int]$sourceVersion.Groups[1].Value -gt $currentVersion){throw '送餐来源版本不符'}
        $mealSourceVersion=$sourceVersion.Groups[1].Value
    }
    $markers=if($PatioSupply -eq 'Pickup'){
        $done='PatioOne'
        'CF_PICKUP_LOAD PASS count=0 returning=0 revision=2'
        'CF_PICKUP_ASSIGN PASS single=1 selected=1 limit=2 held=0 farmer=1'
        'CF_PICKUP_HARVEST PASS taken=1 held=1 reed=6'
        'CF_PICKUP_ONE PASS cargo=1 reed=6 table=0 returning=0'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-one'
    }elseif($PatioSupply -eq 'DuoGuard'){
        $done='PatioFarmGuard'
        'CF_SHIFT_GUARD PASS seed=1 planted=1 food=1 unchanged=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=garden-guard'
    }elseif($PatioSupply -eq 'DuoSow'){
        $done='PatioFarmSeeded'
        'CF_SHIFT_SEEDS PASS reed=4 bag=1 table=2 fiber=0 meal=0 seeds=3 paid=9'
        'CF_DUO_ORDER PASS selected=1 bench=1 limit=3 door=1 keep=2'
        'CF_SHIFT_SEEDED PASS guarded=1 deposited=1 carry=3 left=2 xp=53 bagSeeds=2'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=garden-seeded'
    }elseif($PatioSupply -eq 'DuoMove'){
        $done='PatioFarmMoved'
        'CF_SHIFT_GARDEN PASS planted=0 seeds=1 food=0 bag=1 held=3 linked=1'
        'CF_SHIFT_MOVE PASS same=1 kept=1 cargo=3 paid=9 distance=447.2'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=garden-moved'
    }elseif($PatioSupply -in @('DuoHarvest','DuoMoved')){
        if($PatioSupply -eq 'DuoMoved'){'CF_SHIFT_RELOCATED PASS same=1 old=0 new=1 food=1'}
        $done='PatioFarmFed'
        'CF_SHIFT_GARDEN PASS planted=0 seeds=1 food=0 bag=1 held=3 linked=1'
        'CF_SHIFT_SPROUT PASS returned=1 seed=0 food=0 xp=53'
        'CF_SHIFT_HARVEST PASS food=1 xp=54 seed=0 paid=12 refund=4 table=2 bag=5 linked=0'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=garden-fed'
    }elseif($PatioSupply -eq 'DuoPantry'){
        $done='PatioFarmTaken'
        'CF_SHIFT_GARDEN PASS planted=0 seeds=0 food=1 bag=5 held=0 linked=0'
        'CF_SHIFT_TAKEN PASS food=1 seeds=2 farm=0 twice=0 closed=1 table=2 bag=5'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=garden-taken'
    }elseif($PatioSupply -in @('DuoRecall','DuoCancel')){
        "CF_DUO_SOURCE PASS version=$duoVersion builder=1 collected=3 load=3"
        if($PatioSupply -eq 'DuoRecall'){
            $done='PatioDuoBack'
            'CF_DUO_RECALL PASS selected=1 stopped=1 kept=3 builder=1'
            'CF_DUO_RECOVER PASS twice=0 xp=53 stock=2 bag=6'
            'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-back'
        }else{
            $done='PatioDuoOff'
            'CF_DUO_CANCEL PASS restored=1 paid=8 refunded=9 held=3 stopped=2'
            'CF_DUO_RECOVER PASS twice=0 xp=53 stock=2 bag=15'
            'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-off'
        }
    }elseif($PatioSupply -in @('DuoShare','DuoFull')){
        $done=if($PatioSupply -eq 'DuoShare'){'PatioDuoSplit'}else{'PatioDuoFull'}
        $added=if($PatioSupply -eq 'DuoShare'){1}else{3}
        $need=3-$added
        "CF_DUO_PREFILL PASS repeated=1 keep=2 added=$added need=$need"
        "CF_DUO_SURPLUS PASS moved=$need held=$added follow=1"
        'CF_DUO_SHARED PASS door=1 stock=2 bag=7 held=0'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-shared'
    }elseif($PatioSupply -eq 'DuoFault'){
        $done='PatioDuoSafe'
        if($FarmRelief){'CF_DUO_SAFE PASS read=28 write=6 unchanged=1'}else{'CF_DUO_SAFE PASS read=20 write=4 unchanged=1'}
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-safe'
    }elseif($PatioSupply -eq 'DuoVerify'){
        $done='PatioDuoOpen'
        if($FarmRelief){'CF_DUO_VERIFY PASS sealed=1 open=1 follow=1 reserve=2 bag=7 duplicate=0 farm=1'}else{'CF_DUO_VERIFY PASS sealed=1 open=1 follow=2 reserve=2 bag=7 duplicate=0'}
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-open'
    }elseif($PatioSupply -eq 'DuoStop'){
        $done='PatioDuoStop'
        'CF_DUO_STOP PASS builder=0 follow=2 held=3 paid=9 reserve=2'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-stop'
    }elseif($PatioSupply -eq 'DuoRest'){
        $done='PatioDuoRest'
        'CF_DUO_REST PASS held=3 delivery=1 resume=1 builder=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-rest'
    }elseif($PatioSupply -eq 'DuoBare'){
        $done='PatioDuoOne'
        'CF_DUO_ORDER PASS selected=1 bench=1 limit=1 door=1 keep=0'
        'CF_DUO_SINGLE PASS claimed=2 taken=1 left=4 recipe=0'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-one'
    }elseif($PatioSupply -eq 'DuoBareDone'){
        $done='PatioDuoBareDone'
        "CF_DUO_SOURCE PASS version=$duoVersion builder=1 collected=1 load=1 bench=0 delivered=11 bag=3"
        if($FarmRelief){'CF_DUO_DROP PASS qty=1 follow=0'
            'CF_FARM_SHIFT_BACK PASS at_post=1 held=0 ready=1'
        }else{'CF_DUO_DROP PASS qty=1 follow=1'}
        if($FarmRelief){'CF_DUO_DONE PASS door=1 supplied=12 reserve=0 refund=4 bag=7 follow=1 farm=1'}else{'CF_DUO_DONE PASS door=1 supplied=12 reserve=0 refund=4 bag=7 follow=2'}
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-done'
    }elseif($PatioSupply -eq 'DuoGap'){
        $done='PatioDuoGap'
        'CF_CREW_PLAN PASS open=1 table=11 keep=2 spent=0 old=8 new=12'
        'CF_CREW_DROP PASS paid=9 held=0 stock=2'
        'CF_DUO_GAP PASS trips=3 reserve=2 need=3 transit=0 idle=1'
        "CF_CREW_SAVE PASS version=$currentVersion same=1 modules=10 original=1 door=1 stock=2 carried=0 paid=9 bag=3"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-gap'
    }elseif($PatioSupply -eq 'DuoPick'){
        $done='PatioDuoHaul'
        "CF_DUO_SOURCE PASS version=$duoVersion builder=1 collected=0 load=0 bench=2 delivered=9 bag=3"
        'CF_DUO_ORDER PASS selected=1 bench=1 limit=3 door=1 keep=2'
        'CF_DUO_PICK PASS qty=3 left=2 held=3 xp=53'
        if($FarmRelief){'CF_FARM_SHIFT_PICK PASS out=1 linked=1'}
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-haul'
    }elseif($PatioSupply -in @('DuoDone','DuoResume')){
        $done=if($PatioSupply -eq 'DuoResume'){'PatioDuoWake'}else{'PatioDuoDone'}
        "CF_DUO_SOURCE PASS version=$duoVersion builder=1 collected=3 load=3 bench=2 delivered=9 bag=3"
        if($FarmRelief){'CF_DUO_DROP PASS qty=3 follow=0'
            'CF_FARM_SHIFT_BACK PASS at_post=1 held=0 ready=1'
        }else{'CF_DUO_DROP PASS qty=3 follow=1'}
        if($FarmRelief){'CF_DUO_DONE PASS door=1 supplied=12 reserve=2 refund=4 bag=7 follow=1 farm=1'}else{'CF_DUO_DONE PASS door=1 supplied=12 reserve=2 refund=4 bag=7 follow=2'}
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=duo-done'
    }elseif($PatioSupply -eq 'CrewUndo'){
        $done='PatioCrewOff'
        'CF_CREW_SOURCE PASS step=1'
        'CF_CREW_CANCEL PASS frame=1 returned=3 held=3 stock=8 task=0'
        'CF_CREW_RECOVER PASS bag=6 held=0 twice=0 paid=8 stock=8'
        "CF_CREW_SAVE PASS version=$currentVersion same=1 modules=10 original=0 door=0 stock=8 carried=0 paid=0 bag=6"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=crew-off'
    }elseif($PatioSupply -eq 'CrewWait'){
        $done='PatioCrewWait'
        'CF_CREW_SOURCE PASS step=2'
        'CF_CREW_DROP PASS paid=6 held=0 stock=8'
        'CF_CREW_TAKE PASS batch=3 held=3 stock=5'
        'CF_CREW_DROP PASS paid=9 held=0 stock=5'
        'CF_CREW_TAKE PASS batch=4 held=3 stock=2'
        'CF_CREW_DROP PASS paid=12 held=0 stock=2'
        'CF_CREW_WORK PASS batches=4 paid=12 table=2 reserve=2 open=1'
        'CF_CREW_WAIT PASS blocked=1 open=1 work=6 stock=2 held=0 paid=12 bag=0 stamina=1 nutrition=1'
        "CF_CREW_SAVE PASS version=$currentVersion same=1 modules=10 original=1 door=1 stock=2 carried=0 paid=12 bag=0"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=crew-wait'
    }elseif($PatioSupply -eq 'CrewFinish'){
        $done='PatioCrewDone'
        'CF_CREW_SOURCE PASS step=3'
        'CF_CREW_RESTORED PASS work=6 stock=2 open=1 held=0 paid=12 bag=0'
        'CF_CREW_FITTED PASS same=1 paid=12 refund=4 roof=1 closed=1 worker=1'
        'CF_CREW_SEALED PASS nav=0 stock=2 single=1'
        "CF_CREW_SAVE PASS version=$currentVersion same=1 modules=10 original=0 door=1 stock=2 carried=0 paid=0 bag=4"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=crew-done'
    }elseif($PatioSupply -eq 'CrewOpen'){
        $done='PatioCrewMeal'
        'CF_CREW_SOURCE PASS step=4'
        'CF_CREW_REOPEN PASS nav=1 leaf=2 stock=2 bag=4'
        'CF_CREW_SELECT PASS visible=1 single=1'
        'CF_CREW_COOK PASS stock=0 food=1 xp=35 bag=4 paid=12'
        "CF_CREW_SAVE PASS version=$currentVersion same=1 modules=10 original=0 door=2 stock=0 carried=0 paid=0 bag=4"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=crew-meal'
    }elseif($PatioSupply -eq 'CrewWest'){
        $done='PatioCrewWest'
        'CF_CREW_SOURCE PASS step=6'
        'CF_CREW_WEST_CROSS PASS north=1 west=2 x=-200'
        'CF_CREW_WEST PASS inside=1 follow=1 stock=2 bag=4'
        "CF_CREW_SAVE PASS version=$currentVersion same=1 modules=10 original=0 door=1 stock=2 carried=0 paid=0 bag=4"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=crew-west'
    }elseif($PatioSupply -eq 'CrewFault'){
        $done='PatioCrewSafe'
        'CF_CREW_SOURCE PASS step=5'
        'CF_CREW_BAD PASS read=11 write=3 unchanged=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=crew-fault'
    }elseif($PatioSupply -eq 'CrewCarry'){
        $done='PatioCrewLoad'
        'CF_CREW_SOURCE PASS step=0'
        'CF_CREW_PLAN PASS open=1 table=14 keep=2 spent=0 old=8 new=12'
        'CF_CREW_THROUGH PASS y=-200'
        'CF_CREW_TAKE PASS batch=1 held=3 stock=11'
        'CF_CREW_DROP PASS paid=3 held=0 stock=11'
        'CF_CREW_TAKE PASS batch=2 held=3 stock=8'
        "CF_CREW_SAVE PASS version=$currentVersion same=1 modules=10 original=1 door=1 stock=8 carried=3 paid=3 bag=0"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=crew-load'
    }elseif($PatioSupply -eq 'MealPack'){
        $done='PatioMealHeld'
        'CF_MEAL_SOURCE PASS active=0 packed=0'
        'CF_MEAL_ORDER PASS single=1 spare=1 taken=0 repeated=0 stock=0'
        'CF_MEAL_HELD PASS sealed=1 table=0 carried=1 trough=0'
        "CF_MEAL_SAVED PASS version=$currentVersion active=1 packed=1 stock=0 bag=0 eaten=0"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=meal-held'
    }elseif($PatioSupply -eq 'MealServe'){
        $done='PatioMealDone'
        "CF_MEAL_SOURCE PASS active=1 packed=1 version=$mealSourceVersion"
        'CF_MEAL_OPEN PASS restored=1 held=1 north=2 west=1'
        'CF_MEAL_CROSS PASS y=-200'
        'CF_MEAL_DROP PASS table=0 held=0 stock=1 xp=35'
        'CF_FEED_SERVED id='
        'CF_MEAL_EAT PASS diner='
        'CF_MEAL_SHARE PASS'
        'CF_MEAL_DONE PASS eaten=1 farmer=1 north=2 west=1 food=0 xp=35'
        "CF_MEAL_SAVED PASS version=$currentVersion active=0 packed=0 stock=0 bag=0 eaten=1"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=meal-done'
    }elseif($PatioSupply -eq 'MealRecall'){
        $done='PatioMealOff'
        'CF_MEAL_HELD PASS sealed=1 table=0 carried=1 trough=0'
        'CF_MEAL_RECALL PASS held=1 target=0 farmer=1'
        "CF_MEAL_SAVED PASS version=$currentVersion active=0 packed=1 stock=0 bag=0 eaten=0"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=meal-off'
    }elseif($PatioSupply -eq 'MealReturn'){
        $done='PatioMealBack'
        "CF_MEAL_SOURCE PASS active=0 packed=1 version=$mealSourceVersion"
        'CF_MEAL_RETURN PASS cold=1 wall=0 stock=0 twice=0 bag=1'
        "CF_MEAL_SAVED PASS version=$currentVersion active=0 packed=0 stock=0 bag=1 eaten=0"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=meal-back'
    }elseif($PatioSupply -eq 'MealAfter'){
        $done='PatioMealAfter'
        "CF_MEAL_SOURCE PASS active=0 packed=0 version=$mealSourceVersion"
        'CF_MEAL_AFTER PASS cold=1 resumed=0 eaten=1 farmer=1'
        "CF_MEAL_SAVED PASS version=$currentVersion active=0 packed=0 stock=0 bag=0 eaten=1"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=meal-after'
    }elseif($PatioSupply -eq 'MealRules'){
        $done='PatioMealGuard'
        'CF_MEAL_COST PASS reserved=1 spare=1 full=30 unchanged=1'
        'CF_MEAL_REST PASS before=1 cancel=1 restored=1'
        'CF_MEAL_LATE PASS table=1 carried=0 canceled=1 restored=1'
        'CF_MEAL_HELPER PASS sameBench=1 twoJobs=1 conflict=0'
        'CF_MEAL_INVALID PASS read=14 write=3 unchanged=1'
        'CF_MEAL_GUARD PASS trough=1 protected=1 xp=35'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=meal-guard'
    }elseif($PatioSupply -eq 'MealFull'){
        $done='PatioMealFull'
        'CF_MEAL_FULL PASS before=30 carried=1 opened=29 after=30 bag=1 xp=35'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=meal-full'
    }elseif($PatioSupply -eq 'MealPre'){
        $done='PatioMealFetch'
        "CF_MEAL_SOURCE PASS active=1 packed=0 version=$mealSourceVersion"
        'CF_MEAL_HELD PASS sealed=1 table=0 carried=1 trough=0'
        "CF_MEAL_SAVED PASS version=$currentVersion active=1 packed=1 stock=0 bag=0 eaten=0"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=meal-fetch'
    }elseif($PatioSupply -eq 'MealRest'){
        $done='PatioMealWake'
        "CF_MEAL_SOURCE PASS active=1 packed=0 version=$mealSourceVersion"
        'CF_MEAL_RESUME PASS target=1 started=1'
        'CF_MEAL_HELD PASS sealed=1 table=0 carried=1 trough=0'
        "CF_MEAL_SAVED PASS version=$currentVersion active=1 packed=1 stock=0 bag=0 eaten=0"
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=meal-wake'
    }elseif($PatioSupply -eq 'LatchWood'){
        $done='PatioDoorStock'
        'CF_LATCH_SOURCE PASS stage=0'
        'CF_LATCH_CUT PASS picked=13 bag=14 left=5'
        'CF_LATCH_STOCK PASS west=1 rest=1 table=2 bag=12 work=0'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=latch-stock'
    }elseif($PatioSupply -eq 'LatchMove'){
        $done='PatioDoorClear'
        'CF_LATCH_SOURCE PASS stage=1'
        'CF_LATCH_OCCUPIED PASS frame=1 table=2 bag=12 work=0'
        'CF_LATCH_CREW_BLOCK PASS frame=1 table=2 bag=12 work=0'
        'CF_LATCH_MOVED PASS same=1 stock=2 work=0 post='
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=latch-clear'
    }elseif($PatioSupply -eq 'LatchFit'){
        $done='PatioDoorHeld'
        'CF_LATCH_SOURCE PASS stage=2'
        'CF_LATCH_FIT PASS direct=1 same=1 paid=12 refund=4 bag=4 roof=1 pillars=2 west=1 north=1'
        'CF_LATCH_HOLD PASS both=1 blocked=1 stock=2 work=0 farmer=1 stamina=1 seconds='
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=latch-held'
    }elseif($PatioSupply -eq 'LatchOpen'){
        $done='PatioDoorWorking'
        'CF_LATCH_SOURCE PASS stage=3'
        'CF_LATCH_UNLOCK PASS same=1 work=0 stock=2 west=1 north=2'
        'CF_LATCH_CROSS PASS y=-200 x='
        'CF_LATCH_SAFE PASS refused=1 worker=1 north=2 work=0'
        'CF_LATCH_WORK PASS stock=2 XP=34 work='
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=latch-work'
    }elseif($PatioSupply -eq 'LatchCancel'){
        $done='PatioDoorOff'
        'CF_LATCH_SOURCE PASS stage=5'
        'CF_LATCH_CANCEL PASS rest=1 table=2 food=0 work=0 XP=34 north=2 seconds='
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=latch-off'
    }elseif($PatioSupply -eq 'LatchFinish'){
        $done='PatioDoorDone'
        'CF_LATCH_SOURCE PASS stage=4'
        'CF_LATCH_PRODUCT PASS spent=2 food=1 XP=35 progress='
        'CF_LATCH_SELF PASS blocked=1 north=2'
        'CF_LATCH_DONE PASS inside=1 north=1 west=1 food=1 XP=35 bag=4'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=latch-done'
    }elseif($PatioSupply -eq 'LatchTake'){
        $done='PatioDoorTaken'
        'CF_LATCH_SOURCE PASS stage=6'
        'CF_LATCH_CLAIM PASS cold=1 bag=1 table=0 twice=0 XP=35'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=latch-taken'
    }elseif($PatioSupply -eq 'GateCancel'){
        $done='PatioWallBack'
        'CF_PASSAGE_SOURCE PASS branch=1'
        'CF_PASSAGE_NAV PASS open=0 sweeps=2 full=1 direct=0'
        'CF_PASSAGE_REPLAN PASS noLoad=1 empty=1 refund=0 bag=4'
        'CF_PASSAGE_UNDO PASS refund=4 paid=6 idle=1 wall=1 blocked=1 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=north-restored'
    }elseif($PatioSupply -eq 'GateStock'){
        $done='PatioGateWork'
        'CF_PASSAGE_SOURCE PASS branch=2'
        'CF_PASSAGE_NAV PASS open=0 sweeps=2 full=1 direct=0'
        'CF_PASSAGE_RESUME PASS worker=1 stored=4 table=0 blocked=1'
        'CF_PASSAGE_BRUSH PASS brush=18 bag=4 paid=4 work=0'
        'CF_PASSAGE_STOCK PASS table=4 paid=4 bag=0 original=1'
        'CF_PASSAGE_CARRY PASS held=3 table=1 paid=4'
        'CF_PASSAGE_DROP PASS held=0 paid=7'
        'CF_PASSAGE_CARRY PASS held=1 table=0 paid=7'
        'CF_PASSAGE_DROP PASS held=0 paid=8'
        'CF_PASSAGE_MID PASS paid=8 table=0 bag=0 blocked=1 trips=2'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=north-ready'
    }elseif($PatioSupply -eq 'GateDone'){
        $done='PatioOpened'
        'CF_PASSAGE_SOURCE PASS branch=3'
        'CF_PASSAGE_NAV PASS open=1 sweeps=2 full=1 direct=1'
        'CF_PASSAGE_BUILD PASS sameWall=1 stored=8'
        'CF_PASSAGE_FINISH PASS paid=8 refund=3 frame=1 roof=1 pillars=2 empty=1 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=north-open'
    }elseif($PatioSupply -eq 'GateMeal'){
        $done='PatioSupper'
        $hungry=[regex]::Matches($raw,'CF_PASSAGE_HUNGRY PASS diner=(worker|farmer) id=([A-F0-9]{32}) ')
        $eater=[regex]::Matches($raw,'CF_FEED_SERVED id=([A-F0-9]{32}) ')
        if($hungry.Count -ne 1 -or $eater.Count -ne 1 -or $eater[0].Groups[1].Value -ne $hungry[0].Groups[2].Value -or
            [regex]::Matches($raw,'CF_PASSAGE_CROSS PASS').Count -ne 2 -or
            [regex]::Matches($raw,'CF_PASSAGE_SERVED PASS').Count -ne 1){throw '预期饥饿伙伴、进食身份、次数或过门记录不符'}
        $record.Diner=$hungry[0].Groups[1].Value
        $record.DinerId=$eater[0].Groups[1].Value
        'CF_PASSAGE_SOURCE PASS branch=4'
        'CF_PASSAGE_NAV PASS open=1 sweeps=2 full=1 direct=1'
        'CF_PASSAGE_FOOD PASS refund=3 spent=2 bag=1 food=1'
        'CF_PASSAGE_CROSS PASS who=hero'
        'CF_PASSAGE_CROSS PASS who=worker'
        'CF_PASSAGE_PANTRY PASS heroInside=1 stored=1 bag=0'
        'CF_FEED_SERVED id='
        'CF_PASSAGE_SERVED PASS stock=0'
        ('CF_PASSAGE_DUTY PASS diner='+$record.Diner+' atFarm=1 following=1')
        'CF_PASSAGE_SUPPER PASS player=1 worker=1 eaten=1 material=1 food=0 trough=0 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=north-supper'
    }elseif($PatioSupply -eq 'Gate'){
        $done='PatioHalfGate'
        'CF_PASSAGE_SOURCE PASS branch=0'
        'CF_PASSAGE_NAV PASS open=0 sweeps=2 full=1 direct=0'
        'CF_PASSAGE_PLAN PASS table=4 spent=0 old=6 new=8 blocked=1 single=1'
        'CF_PASSAGE_CARRY PASS held=3 table=1 paid=0'
        'CF_PASSAGE_DROP PASS held=0 paid=3'
        'CF_PASSAGE_CARRY PASS held=1 table=0 paid=3'
        'CF_PASSAGE_DROP PASS held=0 paid=4'
        'CF_PASSAGE_WAIT PASS paid=4 table=0 missing=4 work=0 refund=0 blocked=1 trips=2'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=north-half'
    }elseif($PatioSupply -in @('Screen','NearScreen')){
        $done='PatioSideGather'
        'CF_PICKUP_LOAD PASS count=1 returning=0 revision=4'
        if($PatioSupply -eq 'NearScreen'){'CF_PICKUP_CLOSE PASS no_overlap=1'}
        'CF_PICKUP_SCREEN PASS blocked=1 held=1 reed=6'
        'CF_GATHER_SIDE blocker=StaticMeshActor'
        'CF_PICKUP_HARVEST PASS taken=2 held=2 reed=5'
        'CF_PICKUP_SIDE PASS visible=1 held=2 reed=5 gained=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-side-gather'
    }elseif($PatioSupply -eq 'Late'){
        $done='PatioSpare'
        'CF_PICKUP_LOAD PASS count=1 returning=0 revision=4'
        'CF_PICKUP_CHANGE PASS cancel=0 byHand=1 held=2 table=1 reed=4'
        'CF_PICKUP_SHARED PASS cancel=0 table=2 bag=1 held=0 reed=4 xpGain=2 follow=1 saved=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-spare'
    }elseif($PatioSupply -eq 'Share'){
        $done='PatioShared'
        'CF_PICKUP_LOAD PASS count=1 returning=0 revision=4'
        'CF_PICKUP_CHANGE PASS cancel=0 byHand=1 held=1 table=1 reed=5'
        'CF_PICKUP_SHARED PASS cancel=0 table=2 bag=0 held=0 reed=5 xpGain=1 follow=1 saved=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-shared'
    }elseif($PatioSupply -eq 'Stop'){
        $done='PatioStopped'
        'CF_PICKUP_LOAD PASS count=1 returning=0 revision=4'
        'CF_PICKUP_CHANGE PASS cancel=1 byHand=1 held=1 table=0 reed=5'
        'CF_PICKUP_SHARED PASS cancel=1 table=0 bag=2 held=0 reed=5 xpGain=1 follow=1 saved=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-stopped'
    }elseif($PatioSupply -in @('PickupRules','PickupSight')){
        $done='PatioRetrieved'
        'CF_PICKUP_LOAD PASS count=1 returning=0 revision=4'
        if($PatioSupply -eq 'PickupSight'){
            'CF_PICKUP_VIEW PASS camera=worker body=worker keys=3 held=1 reed=6 farmer=1'
            'CF_PICKUP_VIEW_SIDE PASS camera=reed reach=1 held=1 reed=6'
        }
        'CF_PICKUP_INVALID PASS read=22 write=3 unchanged=1'
        'CF_PICKUP_REAIM PASS visible=1'
        'CF_PICKUP_RULES PASS protected=1 rest=1 recall=1 recover=1 duplicate=0 regular=1 bag=1 held=0 reed=6'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-retrieved'
    }elseif($PatioSupply -eq 'Return'){
        $done='PatioCollected'
        'CF_PICKUP_LOAD PASS count=1 returning=0 revision=4'
        'CF_PICKUP_HARVEST PASS taken=2 held=2 reed=5'
        'CF_PICKUP_ROAD PASS cargo=2 reed=5 table=0 returning=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-collected'
    }elseif($PatioSupply -eq 'Fulfill'){
        $done='PatioWoven'
        'CF_PICKUP_LOAD PASS count=2 returning=1 revision=4'
        'CF_PICKUP_DROP PASS cargo=0 fiber=2 material=1 follow=1 order=1'
        'CF_PICKUP_WOVEN PASS stock=4 cargo=0 fiber=0 reed=5 xpGain=3 resting=1 house=10 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-woven'
    }elseif($PatioSupply -eq 'Brush'){
        $done='PatioBrush'
        'CF_BENCH_OBSTACLE PASS'
        'retained=24'
        'CF_BENCH_SIDE PASS stock=23 bag=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-side'
    }elseif($PatioSupply -eq 'HandScreen'){
        $done='PatioHand'
        'CF_HAND_SCREEN PASS interrupted=1 bag=1 reed=8'
        'CF_GATHER_STOP cause=check allowed=1 held=1'
        'CF_HAND_STOP PASS bag=1 reed=8 cooled=1 stopped=1'
        'CF_HAND_AGAIN PASS bag=2 reed=7 visible=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-hand'
    }elseif($PatioSupply -eq 'Gather'){
        $done='PatioWeaving'
        'CF_BENCH_SOURCE PASS weave=0 carry=0 rules=0'
        'CF_BENCH_GATHER PASS material=1 fiber=2'
        'CF_BENCH_RESIDENTS PASS crops=3'
        'CF_BENCH_RESERVED PASS input=1 fiber=2 available=0 held=1'
        'CF_BENCH_WEAVE PASS'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-weaving'
    }elseif($PatioSupply -eq 'Weave'){
        $done='PatioSupplyLoad'
        'CF_BENCH_SOURCE PASS weave=1 carry=0 rules=0'
        'CF_BENCH_READY PASS woven=4 crate=0 selected=1'
        'CF_BENCH_ASSIGN PASS'
        'CF_BENCH_LOAD PASS table=1 cargo=3 delivered=0 crate=0'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-load'
    }elseif($PatioSupply -eq 'Rules'){
        $done='PatioBuilderRest'
        'CF_BENCH_SOURCE PASS weave=0 carry=1 rules=1'
        'CF_BENCH_REJECT PASS bad=18 protected=3 unchanged=1'
        'CF_BENCH_PROTECT PASS exclusive=1 dismantle=1 rest=1 restored=1'
        'CF_BENCH_REST_X PASS rest=1 resume=0 refund=0 cargo=3 stock=1'
        'CF_BENCH_RECALL PASS cargo=3 recovered=3 table=1 workerReleased=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-supply-rules'
    }elseif($PatioSupply -eq 'Reserve'){
        $done='PatioHeld'
        'CF_BENCH_SOURCE PASS weave=1 carry=0 rules=0'
        'CF_BENCH_READY PASS woven=4 crate=0 selected=1'
        'CF_BENCH_ASSIGN PASS'
        'CF_BENCH_PARTIAL PASS stock=4 held=1 taken=3'
        'CF_BENCH_HOLD PASS stored=3 stock=1 reserved=1 cargo=0'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-held'
    }elseif($PatioSupply -eq 'Refund'){
        $done='PatioRefunded'
        'CF_BENCH_SOURCE PASS weave=0 carry=1 rules=0'
        'CF_BENCH_REFUND PASS cancel=1 bag=3 order=1 table=1 cargo=0 crate=0 modules=9 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-refunded'
    }elseif($PatioSupply -eq 'Refill'){
        $done='PatioRestock'
        'CF_BENCH_SOURCE PASS weave=0 carry=1 rules=0'
        'CF_BENCH_WAIT PASS stored=3 reserved=1 stationary=1'
        'CF_BENCH_EXTRA PASS brush=23->22 bag=1 held=1 stored=3'
        'CF_BENCH_RETURN PASS bag=1 stored=3 held=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-restock'
    }elseif($PatioSupply -eq 'TakeBack'){
        $done='PatioReheld'
        'CF_BENCH_SOURCE PASS weave=0 carry=1 rules=0'
        'CF_BENCH_EMPTY PASS rejected=1 held=1 stored=3 bag=1'
        'CF_BENCH_REHELD PASS gap=2->1 stored=3 order=1 bag=1 held=1 unchanged=1 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-reheld'
    }elseif($PatioSupply -eq 'Deposit'){
        $done='PatioWalked'
        'CF_BENCH_SOURCE PASS weave=0 carry=1 rules=0'
        'CF_BENCH_EMPTY PASS rejected=1 held=1 stored=3 bag=1'
        'CF_BENCH_DEPOSIT PASS bag=0 stock=2 held=1 available=1 stored=3 reassigned=0'
        'CF_BENCH_RELOAD PASS table=1 cargo=1 delivered=3 trips=2'
        'CF_BENCH_DROP PASS amount=1 delivered=4'
        'CF_BENCH_PANEL PASS shortage=1 available=1 transit=1 delivered=4 held=1'
        'CF_BENCH_BUILT PASS modules=10 cost=4 trips=2 stock=1 crate=0 restored=1'
        'CF_BENCH_RAILS PASS beams=2 posts=2 gap=1 restored=1'
        'CF_BENCH_ROOM PASS entered=1 crate=0 closed=1'
        'CF_BENCH_KEPT PASS paid=4 order=1 stock=1 fiber=0 cargo=0 restored=1'
        'CF_BENCH_EXIT PASS exited=1 followed=1 farmer=1 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-walked'
    }elseif($PatioSupply -eq 'Wait'){
        $done='PatioWalked'
        'CF_BENCH_SOURCE PASS weave=0 carry=1 rules=0'
        'CF_BENCH_WAIT PASS stored=3 reserved=1 stationary=1'
        'CF_BENCH_RELEASE PASS cancelled=1 available=1 reassigned=0'
        'CF_BENCH_RELOAD PASS table=0 cargo=1 delivered=3 trips=2'
        'CF_BENCH_DROP PASS amount=1 delivered=4'
        'CF_BENCH_BUILT PASS modules=10 cost=4 trips=2 stock=0 crate=0 restored=1'
        'CF_BENCH_RAILS PASS beams=2 posts=2 gap=1 restored=1'
        'CF_BENCH_ROOM PASS entered=1 crate=0 closed=1'
        'CF_BENCH_EXIT PASS exited=1 followed=1 farmer=1 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-walked'
    }elseif($PatioSupply -eq 'Break'){
        $done='PatioResting'
        'CF_BENCH_SOURCE PASS weave=0 carry=1 rules=0'
        'CF_BENCH_NEAREST PASS work=1 cargo=3 unchanged=1'
        'CF_BENCH_BREAK PASS cargo=3 delivered=0 table=1 selected=0'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-resting'
    }elseif($PatioSupply -eq 'Reassign'){
        $done='PatioReassigned'
        'CF_BENCH_SOURCE PASS weave=0 carry=1 rules=0'
        'CF_BENCH_SLEEP PASS cargo=3 stock=1'
        'CF_BENCH_FIELD PASS supply=4 cargo=3 rest=1 unchanged=1'
        'CF_BENCH_REDIRECT PASS guard=1 rest=1 cargo=3 farmer=1'
        'CF_BENCH_UNLOAD PASS transport=0 follow=1 cargo=3 detached=1'
        'CF_BENCH_GIVE PASS bag=3 table=1 cargo=0'
        'CF_BENCH_REASSIGNED PASS transport=1 cargo=0 bag=3 table=1 frame=1 stored=0 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-reassigned'
    }elseif($PatioSupply -in @('Carry','Rest','Crossing')){
        if($PatioSupply -eq 'Crossing'){
            'CF_CROSSING_START PASS table=4 trough=1'
            'CF_FARM_CROSSING farmer='
            'CF_CROSSING_FARM PASS'
            'CF_CROSSING_LOAD PASS cargo=3 table=1'
        }
        if($PatioSupply -eq 'Rest'){
            'CF_BENCH_SLEEP PASS cargo=3 stock=1'
            'CF_BENCH_FIELD PASS supply=4 cargo=3 rest=1 unchanged=1'
            'CF_BENCH_REDIRECT PASS guard=1 rest=1 cargo=3 farmer=1'
            'CF_BENCH_WAKE PASS resumed=1 cargo=3'
            'CF_BENCH_TRIP PASS home=1'
        }
        $done='PatioBuilt'
        'CF_BENCH_SOURCE PASS weave=0 carry=1 rules=0'
        'CF_BENCH_DROP PASS amount=3 delivered=3'
        'CF_BENCH_RELOAD PASS table=0 cargo=1 delivered=3 trips=2'
        'CF_BENCH_DROP PASS amount=1 delivered=4'
        'CF_BENCH_BUILT PASS modules=10 cost=4 trips=2 stock=0 crate=0 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-built'
    }elseif($PatioAssist -in @('Start','Bank')){
        $done='PatioHelping'
        if($PatioAssist -eq 'Bank'){'CF_ASSIST_SIGHT PASS blocked=1'}
        'CF_ASSIST_SIGHT PASS'
        'CF_ASSIST_SOURCE PASS resume=0 rest=0 rules=0'
        'CF_ASSIST_REED PASS gathered=1'
        'CF_ASSIST_SELECT PASS idle=1'
        'CF_ASSIST_SHORT PASS unchanged=1'
        'CF_ASSIST_ORDER PASS shift=1 single=1 food=1 fiber=1'
        'CF_ASSIST_WORK PASS xp=27'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-helping'
    }elseif($PatioAssist -eq 'Rules'){
        $done='PatioHelpRest'
        'CF_ASSIST_SOURCE PASS resume=1 rest=0 rules=1'
        'CF_ASSIST_REJECT PASS bad=14 unchanged=1 protected=1'
        'CF_ASSIST_CANCEL PASS rest=1 returned=1 exclusive=1 range=1'
        'CF_ASSIST_OVERRIDE PASS recall=1 ordinary=1 resource=1'
        'CF_ASSIST_RELEASE PASS withdrawn=1 returned=1 order=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-help-rules'
    }elseif($PatioAssist){
        $done='PatioHelpDone'
        if($PatioAssist -eq 'Rest'){'CF_ASSIST_SOURCE PASS resume=1 rest=1 rules=0'}else{'CF_ASSIST_SOURCE PASS resume=1 rest=0 rules=0'}
        'CF_ASSIST_RETURN PASS xp=28 seeds=3'
        'manual=0'
        'CF_ASSIST_CARRY PASS seeds=3 stock=0'
        'CF_ASSIST_GROW PASS reserved=2 planted=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-help-done'
    }elseif($PatioHarvest){
        $done='PatioDinner'
        'CF_PATIO_COLD_HARVEST PASS'
        'CF_PATIO_FARMER_MEAL PASS'
        'CF_PATIO_DINNER PASS player=1 eaten=2 farm=0 carried=0 trough=0 restored=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-dinner'
    }elseif($PatioSeeds){
        $done='PatioHarvest'
        'CF_PATIO_COLD_SEEDS PASS'
        'CF_PATIO_SOWN PASS'
        'CF_PATIO_HARVEST PASS'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-harvest'
    }elseif($PatioWorking){
        $done='PatioSeeds'
        'CF_PATIO_COLD_WORK PASS'
        'CF_PATIO_MADE PASS'
        'CF_PATIO_TAKEN PASS'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-seeds'
    }elseif($PatioBlocked){
        $done='PatioWorking'
        'CF_PATIO_BLOCKED_SOURCE PASS'
        'CF_PATIO_WORKING PASS'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-working'
    }elseif($PatioProduce){
        $done='PatioWorking'
        'CF_PATIO_CONNECTED PASS'
        'CF_PATIO_ACCESS PASS'
        'CF_PATIO_STOCK PASS'
        'CF_PATIO_WORKING PASS'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-working'
    }elseif($PatioRange){
        $done='PatioRangeSafe'
        'CF_PATIO_RANGE PASS free=1 protected=1 sameActor=1 order=1'
        'CF_PATIO_WRITE_GUARD PASS rejected=1 bytesSame=1 reloaded=1'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-range'
    }elseif($Patio){
        $done='PatioMoved'
        'CF_PATIO_REJECT PASS original=1 cancelled=1'
        'CF_PATIO_POST PASS'
        'CF_PATIO_MOVED PASS'
        'CF_WORKSHOP_EXPANSION_YARD PASS reason=patio-relocated'
    }elseif($Courtyard){
        if($Resume){
            if($raw -match 'CF_WORKSHOP_EXPANSION_(?:CARRY PASS|ASSIGN part=0|OCCUPIED PASS|FRAME PASS)'){throw '中途恢复不应从头派工'}
            'CF_WORKSHOP_EXPANSION_RESUME PASS carried=3 crate=9 paid=0'
            'CF_WORKSHOP_EXPANSION_RESELECT PASS worker=1 crate=1 stock=4'
        }else{
            'CF_WORKSHOP_EXPANSION_CRATE PASS retained=1 stock=12'
            if($MealReturn){
                $worker=[regex]::Match($raw,'CF_WORKSHOP_EXPANSION_SOURCE worker=([0-9A-F]{32}) ').Groups[1].Value
                if(!$worker -or $raw -notmatch "(?s)CF_FEED_SERVED id=$worker [^\r\n]*stock=0 .*?CF_REST_YIELD pet=$worker [^\r\n]*carried=0 pending=0 atStation=0.*?CF_WORKSHOP_EXPANSION_CRATE PASS retained=1 stock=12 worker=$worker "){
                    throw '没有证明原伙伴实际进食后在返程中让行并保留任务'
                }
            }
            'CF_WORKSHOP_EXPANSION_DOOR PASS close=1 reopen=1'
            'CF_WORKSHOP_EXPANSION_OCCUPIED PASS station=1 blocked=1 stock=12 modules=7'
            'CF_WORKSHOP_EXPANSION_FRAME PASS noSupport=1 solids=2'
            'CF_WORKSHOP_EXPANSION_CARRY PASS carried=3 crate=9'
            $carry=Get-Item -LiteralPath (Join-Path $slots 'WorkshopExpansionCarry.sav')
            if($carry.LastWriteTimeUtc -lt $started -or !$carry.Length){throw '未生成本轮携料存档'}
            $record.CarrySHA256=Get-FrontierBuildFingerprint -LiteralPath $carry.FullName
        }
        'CF_WORKSHOP_EXPANSION_ROUTE PASS modules=9 original=7 floor=8 fence=4 stock=0 entered=1 exited=1 farmer=1 restored=1'
        @('CF_WORKSHOP_EXPANSION_BUILT PASS part=0 paid=8 stock=4',
          'CF_WORKSHOP_EXPANSION_BUILT PASS part=1 paid=4 stock=0','CF_WORKSHOP_EXPANSION_YARD PASS reason=courtyard-restored')
    }elseif($Entrance){
        @('CF_WORKSHOP_ENTRANCE_SOURCE bag=12 crate=0 workshop=0 resting=1',
          'CF_WORKSHOP_ENTRANCE_SWEEP worker=1','CF_REST_YIELD pet=','CF_WORKSHOP_ENTRANCE PASS bag=0 crate=12 retained=1 restored=1',
          'CF_WORKSHOP_EXPANSION_SUPPLY PASS reason=blocked-to-crate')
    }else{
        @('CF_WORKSHOP_EXPANSION_SUPPLY PASS reason=supplied-original-crate',
          'CF_WORKSHOP_EXPANSION_LEDGER PASS crafted=4 gathered=8 crate=12 houseUntouched=1 brush=3 stone=5 restored=1')
    }
    foreach($marker in $markers){if(!$raw.Contains($marker)){throw ('扩建验证缺少证据：'+$marker)}}
    $out=Get-Item -LiteralPath (Join-Path $slots ($done+'.sav'))
    if($out.LastWriteTimeUtc -lt $started -or !$out.Length){throw '未生成新备料档'}
    if((Get-FrontierBuildFingerprint -LiteralPath $module) -ne $hash -or
        (Get-FrontierBuildFingerprint -LiteralPath $ReadInputPath) -ne $sourceHash){throw '程序或来源指纹变化'}
    $record.OutputSHA256=Get-FrontierBuildFingerprint -LiteralPath $out.FullName
    if($Preview){
        $shots=[regex]::Match($raw,'CF_WORKSHOP_EXPANSION_PREVIEW_ROOT [^\r\n]*[/\\]([0-9A-F]{32})')
        if(!$shots.Success){throw '缺少本轮扩建截图目录'}
        $folder=Join-Path $saved ('ExpansionPreview/'+$shots.Groups[1].Value)
        $scenes=@('FloorWork','FencePlan','FenceWork','Courtyard')
        if($PatioSupply -eq 'Pickup'){$scenes=@('MissingFiber','RiverOrder','Ordered')}
        elseif($PatioSupply -eq 'DuoGap'){$scenes=@('DuoStock','DuoGap','DuoDoor')}
        elseif($PatioSupply -eq 'DuoSow'){$scenes=@('FarmFiber','FarmSeeds','DuoHint','DuoOrder','FarmReserved','FarmWaiting')}
        elseif($PatioSupply -eq 'DuoHarvest'){$scenes=@('FarmGrowth','FarmHarvest')}
        elseif($PatioSupply -eq 'DuoPick' -and $FarmRelief){$scenes=@('FarmReady','DuoHint','DuoOrder','DuoTransit')}
        elseif($PatioSupply -eq 'DuoPick'){$scenes=@('DuoHint','DuoOrder','DuoTransit')}
        elseif($PatioSupply -eq 'DuoDone' -and $FarmRelief){$scenes=@('FarmDrop','DuoPaid','DuoDone')}
        elseif($PatioSupply -eq 'DuoDone'){$scenes=@('DuoPaid','DuoDone')}
        elseif($PatioSupply -in @('DuoShare','DuoFull')){$scenes=@('DuoExtra')}
        elseif($PatioSupply -eq 'DuoCancel'){$scenes=@('DuoCancel','DuoTaken')}
        elseif($PatioSupply -eq 'CrewUndo'){$scenes=@('CrewUndo','CrewTaken')}
        elseif($PatioSupply -eq 'CrewWait'){$scenes=@('CrewBuild','CrewWait')}
        elseif($PatioSupply -eq 'CrewFinish'){$scenes=@('CrewFitted')}
        elseif($PatioSupply -eq 'CrewOpen'){$scenes=@('CrewOpen','CrewCook','CrewMeal')}
        elseif($PatioSupply -eq 'CrewCarry'){$scenes=@('CrewBench','CrewPrice','CrewPlan')}
        elseif($PatioSupply -eq 'MealPack'){$scenes=@('MealSource','MealChoice','MealPacked','MealHeld')}
        elseif($PatioSupply -eq 'MealServe'){$scenes=@('MealOpen','MealServed','MealEaten')}
        elseif($PatioSupply -eq 'MealRecall'){$scenes=@('MealSource','MealChoice','MealPacked','MealHeld','MealRecalled')}
        elseif($PatioSupply -eq 'MealReturn'){$scenes=@('MealReturn','MealBack')}
        elseif($PatioSupply -eq 'LatchWood'){$scenes=@('LatchStock')}
        elseif($PatioSupply -eq 'LatchMove'){$scenes=@('LatchPrice','LatchBusy','LatchPreview','LatchMoved')}
        elseif($PatioSupply -eq 'LatchFit'){$scenes=@('LatchDirect','LatchFitted','LatchStranded')}
        elseif($PatioSupply -eq 'LatchOpen'){$scenes=@('LatchPassing','LatchWorking')}
        elseif($PatioSupply -eq 'LatchCancel'){$scenes=@('LatchRevoked','LatchStillOff')}
        elseif($PatioSupply -eq 'LatchFinish'){$scenes=@('LatchMeal','LatchStepBack','LatchClosed')}
        elseif($PatioSupply -eq 'LatchTake'){$scenes=@('LatchReady','LatchOnce')}
        elseif($PatioSupply -eq 'GateCancel'){$scenes=@('GateCancelled','GateReplanned')}
        elseif($PatioSupply -eq 'GateStock'){$scenes=@('GateBrush','GateNeed','GateWork')}
        elseif($PatioSupply -eq 'GateDone'){$scenes=@('GateResumed','GateRefund')}
        elseif($PatioSupply -eq 'GateMeal'){$scenes=@('GateFood','GatePantry','GateTogether')}
        elseif($PatioSupply -eq 'Gate'){$scenes=@('GatePrice','GatePlan','GateWait')}
        elseif($PatioSupply -in @('Screen','NearScreen')){$scenes=@('Screen','SideGather')}
        elseif($PatioSupply -eq 'Late'){$scenes=@('HandFiber','WaitingTrip','OneLeft','SpareFiber','TwoHere')}
        elseif($PatioSupply -eq 'Share'){$scenes=@('HandFiber','WaitingTrip','OneLeft','TwoHere')}
        elseif($PatioSupply -eq 'Stop'){$scenes=@('HandFiber','WaitingTrip','NewOrder','BothBack')}
        elseif($PatioSupply -eq 'PickupRules'){$scenes=@('KeepTrip','RestTrip','TakeTrip')}
        elseif($PatioSupply -eq 'PickupSight'){$scenes=@('BlockedAim','ClearAim','KeepTrip','RestTrip','TakeTrip')}
        elseif($PatioSupply -eq 'Return'){$scenes=@('FirstFiber','OnRoad')}
        elseif($PatioSupply -eq 'Fulfill'){$scenes=@('ReadyAgain','SecondWeave','WovenAgain')}
        elseif($PatioSupply -eq 'Brush'){$scenes=@('BlockedBrush','ClearBrush')}
        elseif($PatioSupply -eq 'HandScreen'){$scenes=@('HandStopped','HandAgain')}
        elseif($PatioSupply -eq 'Gather'){$scenes=@('Reserved','Weaving')}
        elseif($PatioSupply -eq 'Weave'){$scenes=@('Supply','EastPlan','StockReady','Dispatch')}
        elseif($PatioSupply -eq 'Rules'){$scenes=@('BuilderRest')}
        elseif($PatioSupply -eq 'Reserve'){$scenes=@('Supply','EastPlan','StockReady','Dispatch','ReservedWait')}
        elseif($PatioSupply -eq 'Refund'){$scenes=@('Refunded')}
        elseif($PatioSupply -eq 'Refill'){$scenes=@('ColdWait','ExtraWood')}
        elseif($PatioSupply -eq 'TakeBack'){$scenes=@('NeedOne','TwoMissing','OneMissing')}
        elseif($PatioSupply -eq 'Deposit'){$scenes=@('NeedOne','Supplied','Building','Finished','Reopened','OldRoom','Reunited')}
        elseif($PatioSupply -eq 'Wait'){$scenes=@('ColdWait','Released','Building','Finished','Reopened','OldRoom','Reunited')}
        elseif($PatioSupply -eq 'Break'){$scenes=@('Reselect')}
        elseif($PatioSupply -eq 'Reassign'){$scenes=@('RestoredRest','Protected','Unload','TakenBack')}
        elseif($PatioSupply -eq 'Rest'){$scenes=@('RestoredRest','Protected','Loaded','Building','Finished')}
        elseif($PatioSupply -in @('Carry','Crossing')){$scenes=@('Loaded','Building','Finished')}
        elseif($PatioAssist -in @('Start','Bank')){$scenes=@('Reed','HelpReady','HelpOrder','Helping')}
        elseif($PatioAssist -eq 'Rest'){$scenes=@('HelpRest','HelpComplete','HelpCarry')}
        elseif($PatioAssist -eq 'Resume'){$scenes=@('HelpComplete','HelpCarry')}
        elseif($PatioRange){$scenes=@('Range')}
        elseif($PatioHarvest){$scenes=@('Pantry','Dinner')}
        elseif($PatioSeeds){$scenes=@('Growing')}
        elseif($PatioWorking){$scenes=@('Produced','Sending')}
        elseif($PatioBlocked){$scenes=@('Working')}
        elseif($PatioProduce){$scenes=@('Inside','TooFar','Stocked','Working')}
        elseif($Patio){$scenes=@('Rejected','Patio','Moved')}
        elseif(!$Resume){$scenes=@('Occupied','FloorPlan','Frame')+$scenes}
        foreach($scene in $scenes){
            $shot=Get-Item -LiteralPath (Join-Path $folder ($scene+'.png'))
            if($shot.LinkType -or $shot.Length -lt 1024 -or $shot.LastWriteTimeUtc -lt $started){throw ('截图非本轮正常输出：'+$scene)}
            $bytes=[IO.File]::ReadAllBytes($shot.FullName)
            if([BitConverter]::ToString($bytes,0,8) -ne '89-50-4E-47-0D-0A-1A-0A'){throw ('截图格式错误：'+$scene)}
            $width=[Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($bytes,16))
            $height=[Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($bytes,20))
            if(($width.ToString()+'x'+$height) -ne $Resolution){throw ('截图尺寸不符：'+$scene)}
            Copy-Item -LiteralPath $shot.FullName -Destination (Join-Path $run $shot.Name)
        }
        $record.Images=$scenes -join ','
        Write-Host '截图完整性和分辨率已核对，画面与中文仍须逐张检查'
    }
} finally {
    foreach($name in @('PatioFarmMoved','PatioFarmSeeded','PatioFarmFed','PatioFarmTaken','PatioFarmGuard','PatioDuoGap','PatioDuoHaul','PatioDuoDone','PatioDuoOpen','PatioDuoRest','PatioDuoStop','PatioDuoWake','PatioDuoOne','PatioDuoBareDone','PatioDuoBack','PatioDuoSplit','PatioDuoOff','PatioDuoFull','PatioDuoSafe','PatioBlockedCrossing','PatioReassigned','PatioResting','PatioRefunded','PatioWalked','PatioRestock','PatioReheld','PatioSideGather','PatioSpare','PatioShared','PatioStopped','PatioRetrieved','PatioOne','PatioCollected','PatioWoven','PatioHeld','PatioBuilderRest','PatioBrush','PatioHand','PatioWallBack','PatioGateWork','PatioOpened','PatioSupper','PatioCrewWest','PatioCrewLoad','PatioCrewDone','PatioCrewMeal','PatioCrewSafe','PatioCrewOff','PatioCrewWait','PatioDoorStock','PatioDoorClear','PatioDoorHeld','PatioDoorWorking','PatioDoorDone','PatioDoorOff','PatioMealOrder','PatioMealHeld','PatioMealDone','PatioMealOff','PatioMealBack','PatioMealAfter','PatioMealRest','PatioMealGuard','PatioMealFull','PatioMealFetch','PatioMealWake','PatioDoorTaken','PatioHalfGate','PatioWeaving','PatioSupplyLoad','PatioBuilt','PatioHelping','PatioHelpRest','PatioHelpDone','PatioRangeSafe','PatioValid','PatioInvalid','PatioMoved','PatioWorking','PatioSeeds','PatioHarvest','PatioDinner','WorkshopExpansionSupplied','WorkshopExpansionBlocked','WorkshopExpansionCarry','WorkshopExpansionDone')){
        $outputFile=Join-Path $slots ($name+'.sav')
        if($started -and (Test-Path -LiteralPath $outputFile) -and (Get-Item -LiteralPath $outputFile).LastWriteTimeUtc -ge $started){
            [IO.File]::Copy($outputFile,(Join-Path $run ($name+'-generated.sav')),$false)
        }
    }
}
if((Get-FrontierBuildFingerprint -LiteralPath (Join-Path $run ($done+'-generated.sav'))) -ne $record.OutputSHA256){throw '输出存档副本不匹配'}
if($record.CarrySHA256 -and (Get-FrontierBuildFingerprint -LiteralPath (Join-Path $run 'WorkshopExpansionCarry-generated.sav')) -ne $record.CarrySHA256){throw '携料档副本不匹配'}
$record.Pass=$true
[pscustomobject]$record | Export-Csv (Join-Path $run 'Results.csv') -NoTypeInformation
Write-Host ($scope+'：验证通过')
if($PassThru){
    $record.Generated=Join-Path $run ($done+'-generated.sav')
    [pscustomobject]$record
}
