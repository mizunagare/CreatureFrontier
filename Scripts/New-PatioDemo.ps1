param(
    [Parameter(Mandatory)][string]$BuildRoot,
    [ValidateCount(5,10)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string[]]$Runs,
    [ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string]$RestRun,
    [ValidateCount(3,3)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string[]]$RestockRuns,
    [ValidateCount(3,3)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string[]]$PickupRuns,
    [ValidateCount(4,4)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string[]]$PassageRuns,
    [ValidateCount(5,5)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string[]]$LatchRuns,
    [ValidateCount(3,3)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string[]]$MealRuns,
    [ValidateCount(4,4)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string[]]$CrewRuns,
    [ValidateCount(3,3)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string[]]$DuoRuns,
    [ValidateCount(5,5)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string[]]$FarmRuns
)
$ErrorActionPreference='Stop'
if($FarmRuns){
    if($Runs -or $RestRun -or $RestockRuns -or $PickupRuns -or $PassageRuns -or $LatchRuns -or $MealRuns -or $CrewRuns -or $DuoRuns){
        throw '返圃试玩是独立分支，只需提供本次缺料、在途、返岗、留种和收获五段记录'
    }
}elseif($Runs.Count -notin @(5,7,10)){throw '请提供完整的侧院五段、帮工七段或制作台供料十段记录'}
if($RestRun -and $Runs.Count -ne 10){throw '携料休息只能接续第九段在途存档，请提供完整十段记录'}
if($RestockRuns -and !$RestRun){throw '补料三段需要同时提供完整十段和第十一段携料休息'}
if($PickupRuns -and !$RestockRuns){throw '单趟备料必须从第十四段的原栅栏建成档接续'}
if($PassageRuns -and !$PickupRuns){throw '北门改建只能从第十七段的四份建材档接续'}
if($MealRuns -and !$LatchRuns){throw '送餐必须从第二十六段的制作台完工档开始'}
if($CrewRuns -and !$MealRuns){throw '伙伴装门从第23段分支，请先提供完整的前29段记录'}
if($DuoRuns -and !$CrewRuns){throw '双伙伴补料从第23段分支，请先提供完整的前33段记录'}
if($LatchRuns -and !$PassageRuns){throw '安装木门必须接续第二十一段的饭后档'}
. (Join-Path $PSScriptRoot 'BuildFingerprint.ps1')
$qa=Join-Path (Split-Path $PSScriptRoot -Parent) 'Saved/ExpansionSupplyQA'
$BuildRoot=(Resolve-Path -LiteralPath $BuildRoot).ProviderPath
$launcher=Join-Path $BuildRoot 'CreatureFrontier.exe'
$exe=Join-Path $BuildRoot 'CreatureFrontier/Binaries/Win64/CreatureFrontier.exe'
$buildHash=Get-FrontierBuildFingerprint $exe
$demoName=if($FarmRuns){'FarmDemo'}else{'PatioDemo'}
$demo=Join-Path (Split-Path $BuildRoot -Parent) $demoName
if((Split-Path $BuildRoot -Leaf) -ne 'Windows' -or !(Test-Path -LiteralPath $launcher -PathType Leaf)){throw '需要完整的 Windows 开发包'}
if(Test-Path -LiteralPath $demo){throw '已有试玩进度，拒绝覆盖'}
$chapters=@(
    @{Folder='PatioMoved';Title='01 制作台搬入侧院，向内挪一格'},
    @{Folder='PatioWorking';Title='02 伙伴制种中，接手派工'},
    @{Folder='PatioSeeds';Title='03 种子在路上，观察收获'},
    @{Folder='PatioHarvest';Title='04 收获入仓，进屋取粮'},
    @{Folder='PatioDinner';Title='05 粮食在背包，继续自由生活'}
)
if($FarmRuns){
    # 同一缺料档两条独立路线。留种从缺料重新出发，不接已返岗的完工档。
    $chapters=@(
        @{Folder='PatioDuoGap';Title='34 装门缺三份，去农圃找苔跳兽';Run=$FarmRuns[0];Supply='DuoGap'},
        @{Folder='PatioDuoHaul';Title='37 苔跳兽送完门料会回农圃';Run=$FarmRuns[1];Parent=0;Supply='DuoPick'},
        @{Folder='PatioDuoDone';Title='38 木门装好，农工已经返岗';Run=$FarmRuns[2];Parent=1;Supply='DuoDone'},
        @{Folder='PatioFarmSeeded';Title='39 等苔跳兽送完门料回来播种';Run=$FarmRuns[3];Parent=0;Supply='DuoSow'},
        @{Folder='PatioFarmFed';Title='40 农圃已收获，按 O 取粮';Run=$FarmRuns[4];Parent=3;Supply='DuoHarvest'}
    )
}
if($Runs.Count -ge 7){
    $chapters+=@(
        @{Folder='PatioHelping';Title='06 临时帮工中，观察自动返岗'},
        @{Folder='PatioHelpDone';Title='07 原农工播种，继续照料新一茬'}
    )
}
if($Runs.Count -eq 10){
    $chapters+=@(
        @{Folder='PatioWeaving';Title='08 编织建材中，完工后选制作台'},
        @{Folder='PatioSupplyLoad';Title='09 伙伴正运建材，观察东栅栏完工'},
        @{Folder='PatioBuilt';Title='10 东栅栏已建成，自由探索家园'}
    )
}
if($RestRun){
    # 由第九段正常按 T 生成，不允许替换主线第十段或使用故障夹具。
    $chapters+=@{Folder='PatioResting';Title='11 携料休息中，观察醒来续工';Run=$RestRun;Parent=8;Supply='Break'}
}
if($RestockRuns){
    # 缺料从第八段再下一单开始，不能接在普通建成档或携料休息档后面。
    $chapters+=@(
        @{Folder='PatioHeld';Title='12 工地缺一份，出门采料';Run=$RestockRuns[0];Parent=7;Supply='Reserve'},
        @{Folder='PatioRestock';Title='13 材料在背包，给制作台补料';Run=$RestockRuns[1];Parent=11;Supply='Refill'},
        @{Folder='PatioWalked';Title='14 栅栏已建好，保留编织委托';Run=$RestockRuns[2];Parent=12;Supply='Deposit'}
    )
}
if($PickupRuns){
    $chapters+=@(
        @{Folder='PatioOne';Title='15 河岸采到一份，观察伙伴备料';Run=$PickupRuns[0];Parent=13;Supply='Pickup'},
        @{Folder='PatioCollected';Title='16 伙伴运回两份，回制作台派工';Run=$PickupRuns[1];Parent=14;Supply='Return'},
        @{Folder='PatioWoven';Title='17 台内已有四份建材，继续建设';Run=$PickupRuns[2];Parent=15;Supply='Fulfill'}
    )
}
if($PassageRuns){
    # 取消改建支线不接入正线；第十八段起依次检查台内四份、施工中途、刚退料和饭后。
    $chapters+=@(
        @{Folder='PatioHalfGate';Title='18 北墙已交四份，出门采料';Run=$PassageRuns[0];Parent=16;Supply='Gate'},
        @{Folder='PatioGateWork';Title='19 北墙改建中，等候完工';Run=$PassageRuns[1];Parent=17;Supply='GateStock'},
        @{Folder='PatioOpened';Title='20 新门已开，做饭进屋';Run=$PassageRuns[2];Parent=18;Supply='GateDone'},
        @{Folder='PatioSupper';Title='21 伙伴吃过饭，一起回家';Run=$PassageRuns[3];Parent=19;Supply='GateMeal'}
    )
}
if($LatchRuns){
    # 撤单与放行共用同一个双门关闭档；只有放行并真正开工后才能进入第二十五段。
    $chapters+=@(
        @{Folder='PatioDoorStock';Title='22 制作台挡门，先搬台';Run=$LatchRuns[0];Parent=20;Supply='LatchWood'},
        @{Folder='PatioDoorClear';Title='23 门前已清空，装上木门';Run=$LatchRuns[1];Parent=21;Supply='LatchMove'},
        @{Folder='PatioDoorHeld';Title='24 伙伴等在屋里，开北门';Run=$LatchRuns[2];Parent=22;Supply='LatchFit'},
        @{Folder='PatioDoorWorking';Title='25 伙伴在屋外加工，等候收货';Run=$LatchRuns[3];Parent=23;Supply='LatchOpen'},
        @{Folder='PatioDoorDone';Title='26 双门已关，台上有一份食物';Run=$LatchRuns[4];Parent=24;Supply='LatchFinish'}
    )
}
if($MealRuns){
    # 送达和召回是同一餐的两种选择。只把未经过故障注入的自然现场交给玩家。
    $chapters+=@(
        @{Folder='PatioMealHeld';Title='27 伙伴在门外送餐，开北门';Run=$MealRuns[0];Parent=25;Supply='MealPack'},
        @{Folder='PatioMealDone';Title='28 饭后，伙伴回到农圃';Run=$MealRuns[1];Parent=26;Supply='MealServe'},
        @{Folder='PatioMealOff';Title='29 改主意了，找伙伴取回餐食';Run=$MealRuns[2];Parent=25;Supply='MealRecall'}
    )
}
if($CrewRuns){
    # 23 是分支点；30～33 是另一条安装路线，不继承上一条路线的退料和晚餐。
    $chapters+=@(
        @{Folder='PatioCrewLoad';Title='30 伙伴正送第二批门料';Run=$CrewRuns[0];Parent=22;Supply='CrewCarry'},
        @{Folder='PatioCrewWait';Title='31 站在门口，走进屋让伙伴装门';Run=$CrewRuns[1];Parent=29;Supply='CrewWait'},
        @{Folder='PatioCrewDone';Title='32 伙伴已装好门，开门出屋做饭';Run=$CrewRuns[2];Parent=30;Supply='CrewFinish'},
        @{Folder='PatioCrewMeal';Title='33 伙伴做好晚餐，去制作台收货';Run=$CrewRuns[3];Parent=31;Supply='CrewOpen'}
    )
}
if($DuoRuns){
    # 从同一个开放门框重新起步，背包保留三份，台里留足做饭材料。
    $chapters+=@(
        @{Folder='PatioDuoGap';Title='34 装门缺三份，去农圃找苔跳兽';Run=$DuoRuns[0];Parent=22;Supply='DuoGap'},
        @{Folder='PatioDuoHaul';Title='35 苔跳兽正给制作台送建材';Run=$DuoRuns[1];Parent=33;Supply='DuoPick'},
        @{Folder='PatioDuoDone';Title='36 两位伙伴装好门，预留的饭料还在';Run=$DuoRuns[2];Parent=34;Supply='DuoDone'}
    )
}
# 核对同一构建、各段正常来源及输出相接；受阻诊断档、休息夹具不能做成试玩入口。
$previous=$null
for($i=0;$i -lt $chapters.Count;++$i){
    $chapter=$chapters[$i]
    $run=if($chapter.Run){$chapter.Run}else{$Runs[$i]}
    if($chapter.ContainsKey('Parent')){$previous=$chapters[$chapter.Parent]}
    $dir=Join-Path $qa $run
    $rows=@(Import-Csv -LiteralPath (Join-Path $dir 'Results.csv'))
    $result=$rows[0]
    $assistMode=if($i -eq 5){'Start'}elseif($i -eq 6){'Resume'}else{''}
    $supplyMode=if($chapter.Supply){$chapter.Supply}elseif($i -ge 7){@('Gather','Weave','Carry')[$i-7]}else{''}
    if($rows.Count -ne 1 -or $result.Pass -ne 'True' -or $result.BuildSHA256 -ne $buildHash -or !$result.BuildRoot -or
       (Resolve-Path -LiteralPath $result.BuildRoot).ProviderPath -ne $BuildRoot -or
       $result.QuickLoad -ne 'True' -or $result.Patio -ne 'True' -or $result.PatioRange -ne 'False' -or
       $result.PatioBlocked -ne 'False' -or $result.Entrance -ne 'False' -or $result.Resume -ne 'False' -or
       [string]$result.PatioAssist -ne $assistMode -or [string]$result.PatioSupply -ne $supplyMode -or
       $result.MealReturn -eq 'True' -or
       ($FarmRuns -and ($result.Preview -ne 'True' -or $result.FarmRelief -ne ($i -gt 0).ToString())) -or
       (!$FarmRuns -and $result.FarmRelief -eq 'True') -or
       $result.PatioProduce -ne (!$FarmRuns -and $i -gt 0 -and $i -lt 5).ToString() -or $result.PatioWorking -ne (!$FarmRuns -and $i -eq 2).ToString() -or
       $result.PatioSeeds -ne (!$FarmRuns -and $i -eq 3).ToString() -or $result.PatioHarvest -ne (!$FarmRuns -and $i -eq 4).ToString()){
        throw ('构建或阶段不符：'+$run)
    }
    if((Get-FrontierBuildFingerprint $result.Source) -ne $result.SourceSHA256 -or
       ($previous -and ((Resolve-Path -LiteralPath $result.Source).ProviderPath -ne (Resolve-Path -LiteralPath $previous.File).ProviderPath -or $result.SourceSHA256 -ne $previous.Hash))){
        throw '使用的不是上一阶段的原始输出'
    }
    $chapter.File=Join-Path $dir ($chapter.Folder+'-generated.sav')
    $chapter.Hash=$result.OutputSHA256
    if((Get-FrontierBuildFingerprint $chapter.File) -ne $chapter.Hash){throw '存档副本指纹不符'}
    $previous=$chapter
}
$shell=New-Object -ComObject WScript.Shell
New-Item -Path $demo -ItemType Directory | Out-Null
foreach($scene in $chapters){
    $userDir=Join-Path $demo $scene.Folder
    $slots=Join-Path $userDir 'Saved/SaveGames'
    New-Item -ItemType Directory -Path $slots | Out-Null
    $copy=Join-Path $slots 'FrontierSlot.sav'
    [IO.File]::Copy($scene.File,$copy,$false)
    if((Get-FrontierBuildFingerprint $copy) -ne $scene.Hash){throw '演示存档核对失败'}
    $path=Join-Path $demo ($scene.Title+'.lnk')
    $arguments='-UserDir="'+$userDir+'"'
    $link=$shell.CreateShortcut($path)
    $link.TargetPath=$launcher
    $link.WorkingDirectory=$BuildRoot
    $link.Arguments=$arguments
    $link.Description='进入游戏按 F9、回车、Esc。F5 仅覆盖本演示副本。'
    $link.Save()
    $check=$shell.CreateShortcut($path)
    if($check.TargetPath -ne $launcher -or $check.Arguments -ne $arguments -or $check.WorkingDirectory -ne $BuildRoot){
        throw '快捷方式核对失败'
    }
    [pscustomobject]@{Entry=$path;Save=$copy;SHA256=$scene.Hash;Build=$buildHash}
}
