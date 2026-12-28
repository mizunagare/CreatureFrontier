# 从第 23 段只读存档出发。每一步启动独立进程；任一分支失败即停，保留现场。
param(
    [Parameter(Mandatory=$true)][string]$ReadInputPath,
    [string]$BuildRoot='',
    [switch]$FarmRelief,
    [ValidateSet('960x540','1280x720')][string]$Resolution='1280x720'
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'BuildFingerprint.ps1')
$root=Split-Path $PSScriptRoot -Parent
$source=(Resolve-Path -LiteralPath $ReadInputPath).ProviderPath
$sourceHash=Get-FrontierBuildFingerprint -LiteralPath $source
$module=if($BuildRoot){Join-Path $BuildRoot 'CreatureFrontier/Binaries/Win64/CreatureFrontier.exe'}else{Join-Path $root 'Binaries/Win64/UnrealEditor-CreatureFrontier.dll'}
$buildHash=Get-FrontierBuildFingerprint -LiteralPath $module
$folder=Join-Path $root ('Saved/WorkshopDuoQA/'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -Path $folder -ItemType Directory | Out-Null
Write-Host ('双伙伴验收证据：'+$folder)
$steps=@(
    # 模式、读取哪步。分支不能串用其他分支的结果。
    @('Gap','Start'),
    @('Pick','Gap'),
    @('Done','Pick'),
    @('Cancel','Pick'),
    @('Recall','Pick'),
    @('Share','Pick'),
    @('Full','Pick'),
    @('Fault','Pick'),
    @('Verify','Done'),
    @('Stop','Pick'),
    @('Rest','Pick'),
    @('Resume','Rest'),
    @('Bare','Gap'),
    @('BareDone','Bare')
)
if($FarmRelief){
    $steps+=@(
        @('Guard','Gap'),
        @('Sow','Gap'),
        @('Harvest','Sow'),
        @('Pantry','Harvest'),
        @('Move','Sow'),
        @('Moved','Move')
    )
}
$inputs=@{Start=$source}
$hashes=@{Start=$sourceHash}
$results=@()
foreach($step in $steps){
    $name,$parent=$step
    $mode='Duo'+$name
    $preview=$name -in @('Gap','Pick','Done','Cancel','Share','Full','Sow','Harvest')
    $params=@{
        PatioSupply=$mode;ReadInputPath=$inputs[$parent];BuildRoot=$BuildRoot
        FarmRelief=($FarmRelief -and $name -ne 'Gap')
        Preview=$preview;Resolution=$Resolution;Trace=$true;PassThru=$true
    }
    $row=& (Join-Path $PSScriptRoot 'Test-WorkshopExpansionSupply.ps1') @params
    if(@($row).Count -ne 1 -or !$row.Pass -or $row.PatioSupply -ne $mode -or $row.BuildSHA256 -ne $buildHash -or
       $row.FarmRelief -ne $params.FarmRelief -or
       $row.Source -ne $inputs[$parent] -or $row.SourceSHA256 -ne $hashes[$parent] -or
       $row.OutputSHA256 -ne (Get-FrontierBuildFingerprint -LiteralPath $row.Generated)){
        throw ('分支来源、结果或程序不符：'+$mode)
    }
    $inputs[$name]=$row.Generated
    $hashes[$name]=$row.OutputSHA256
    $results+=$row
    $results | Export-Csv -LiteralPath (Join-Path $folder 'Results.csv') -NoTypeInformation -Encoding UTF8
}
if(($results.Log | Sort-Object -Unique).Count -ne $steps.Count -or
   (Get-FrontierBuildFingerprint -LiteralPath $source) -ne $sourceHash){throw '重复场次或输入发生变化'}
Write-Host ('双伙伴 '+$results.Count+' 项通过；截图仍需目视检查。')
