# 进程刚退出时，系统仍可能短暂占用程序文件；只重试读取，不重跑测试。
function Get-FrontierBuildFingerprint {
    param([Parameter(Mandatory=$true)][string]$LiteralPath)
    for($attempt=1;$attempt -le 8;$attempt++){
        try{return (Get-FileHash -LiteralPath $LiteralPath -Algorithm SHA256 -ErrorAction Stop).Hash}
        catch [System.IO.IOException]{
            if($attempt -eq 8){throw}
            if($attempt -eq 1){Write-Host '程序指纹暂时无法读取，正在进行有界重试'}
            Start-Sleep -Milliseconds 250
        }
    }
}

# 新档必须是源码声明的当前版本；旧档仍由各专项在对应功能引入的版本以上验收。
function Get-FrontierSaveVersion {
    $source=Join-Path (Split-Path $PSScriptRoot -Parent) 'Source/CreatureFrontier/FrontierSaveGame.h'
    $version=[regex]::Match((Get-Content -LiteralPath $source -Raw),'(?m)^inline\s+constexpr\s+int32\s+FrontierCurrentSaveVersion\s*=\s*(\d+)\s*;')
    if(!$version.Success){throw '无法确认当前存档版本'}
    return [int]$version.Groups[1].Value
}
