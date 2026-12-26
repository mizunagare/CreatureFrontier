param(
    [Parameter(Mandatory)][string]$BuildRoot,
    [Parameter(Mandatory)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string]$SupplyRun,
    [Parameter(Mandatory)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string]$YardRun,
    [Parameter(Mandatory)][ValidatePattern('^\d{8}-\d{6}-[a-f0-9]{8}$')][string]$ResumeRun
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'BuildFingerprint.ps1')
$root=Split-Path $PSScriptRoot -Parent
$qa=Join-Path $root 'Saved/ExpansionSupplyQA'
$BuildRoot=(Resolve-Path -LiteralPath $BuildRoot).ProviderPath
$launcher=Join-Path $BuildRoot 'CreatureFrontier.exe'
$exe=Join-Path $BuildRoot 'CreatureFrontier/Binaries/Win64/CreatureFrontier.exe'
$buildHash=Get-FrontierBuildFingerprint $exe
$demo=Join-Path (Split-Path $BuildRoot -Parent) 'CourtyardDemo'
if((Split-Path $BuildRoot -Leaf) -ne 'Windows' -or !(Test-Path -LiteralPath $launcher -PathType Leaf)){throw '需要完整的 Windows 归档'}
if(Test-Path -LiteralPath $demo){throw '演示目录已存在，保留已有进度，不覆盖'}
function Read-VerifiedRun([string]$Id,[bool]$Yard,[bool]$Resume) {
    $dir=Join-Path $qa $Id
    $rows=@(Import-Csv -LiteralPath (Join-Path $dir 'Results.csv'))
    $result=$rows[0]
    if($rows.Count -ne 1 -or $result.Pass -ne 'True' -or $result.Entrance -ne 'False' -or $result.BuildSHA256 -ne $buildHash -or
       !$result.BuildRoot -or (Resolve-Path -LiteralPath $result.BuildRoot).ProviderPath -ne $BuildRoot -or
       $result.Courtyard -ne $Yard.ToString() -or $result.Resume -ne $Resume.ToString() -or
       ($Yard -and $result.QuickLoad -ne 'True')){throw "构建、阶段或快捷读档验收不符：$Id"}
    $output=if($Yard){'WorkshopExpansionDone-generated.sav'}else{'WorkshopExpansionSupplied-generated.sav'}
    $file=Join-Path $dir $output
    if((Get-FrontierBuildFingerprint $file) -ne $result.OutputSHA256 -or
       (Get-FrontierBuildFingerprint $result.Source) -ne $result.SourceSHA256){throw "归档或输入内容变化：$Id"}
    [pscustomobject]@{Result=$result;File=$file;Dir=$dir}
}
$supply=Read-VerifiedRun $SupplyRun $false $false
$yard=Read-VerifiedRun $YardRun $true $false
$resume=Read-VerifiedRun $ResumeRun $true $true
$carry=Join-Path $yard.Dir 'WorkshopExpansionCarry-generated.sav'
if($yard.Result.Source -ne $supply.File -or $resume.Result.Source -ne $carry -or
   $supply.Result.OutputSHA256 -ne $yard.Result.SourceSHA256 -or $yard.Result.CarrySHA256 -ne $resume.Result.SourceSHA256 -or
   (Get-FrontierBuildFingerprint $carry) -ne $yard.Result.CarrySHA256){throw '备料、施工及续建不是同一条存档链'}
# 只在打包目录旁新建，快捷方式不传测试参数，F5 只写各自目录。
$shell=New-Object -ComObject WScript.Shell
New-Item -Path $demo -ItemType Directory | Out-Null
$scenes=@(
    @{Folder='Ready';Title='01 备料完成，自由扩建';File=$supply.File;Hash=$supply.Result.OutputSHA256},
    @{Folder='Carrying';Title='02 伙伴运料中，接着施工';File=$carry;Hash=$yard.Result.CarrySHA256},
    @{Folder='Built';Title='03 侧院完工，探索家园';File=$resume.File;Hash=$resume.Result.OutputSHA256}
)
foreach($scene in $scenes){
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
