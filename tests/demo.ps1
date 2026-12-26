param([string]$Bin="$PSScriptRoot\..\build\release",[switch]$Control,[switch]$Record)
$ErrorActionPreference="Stop"
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes
$root=[System.Windows.Automation.AutomationElement]::RootElement
function Find-Window([int]$procId){
    $filter=[System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ProcessIdProperty,$procId)
    $root.FindFirst([System.Windows.Automation.TreeScope]::Children,$filter)
}
function Get-Elements($window){
    $window.FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.Condition]::TrueCondition)
}
function Wait-Item($win,$regex){
    foreach($attempt in 1..60){
        foreach($item in (Get-Elements $win)){
            if($item.Current.IsEnabled -and $item.Current.Name -match $regex){return $item}
        }
        Start-Sleep -Milliseconds 100
    }
    throw "UI not ready $regex / $((Get-Elements $win).Current.Name -join ',')"
}
function Press-Button($win,$name){
    $item=Wait-Item $win "^$name$"
    $item.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    if($Record){
        $n=(Get-ChildItem demo-frames -Filter *.png).Count
        "$n,$name" | Add-Content actions.csv -Encoding utf8
        Start-Sleep -Milliseconds 750
    }
    Write-Output "click $name"
    Start-Sleep -Milliseconds 250
}
function Assert-Text($win,$pattern){
    $item=Wait-Item $win $pattern
    Write-Output "PASS $($item.Current.Name)"
}
$children=@()
try {
    foreach($name in 'test_scene','host','viewer'){
        $arguments=@{}
        if($name -eq 'test_scene' -and $Record){$arguments.ArgumentList='--record-demo'}
        $p=Start-Process -FilePath "$Bin\$name.exe" -WorkingDirectory $PWD.Path -PassThru @arguments
        $children+=$p
        Start-Sleep -Milliseconds 800
    }
    $children | Select-Object Id,HasExited,MainWindowTitle
    $hostWin=Find-Window $children[1].Id
    $viewWin=Find-Window $children[2].Id
    Press-Button $hostWin '选取测试窗口所在屏幕'
    Press-Button $hostWin '开启共享'
    Assert-Text $hostWin '等待连接'
    Press-Button $viewWin '连接'
    Assert-Text $viewWin '等待本地确认观看$'
    Press-Button $hostWin '拒绝'
    Assert-Text $viewWin 'denied'
    Press-Button $hostWin '开启共享'
    Assert-Text $hostWin '等待连接'
    Press-Button $viewWin '连接'
    Assert-Text $hostWin '等待本地确认观看'
    Press-Button $hostWin '同意观看'
    Assert-Text $viewWin '只读观看.*#[1-9][0-9]'
    if($Control){
        Press-Button $viewWin '申请控制'
        Press-Button $hostWin '拒绝或收回控制'
        Assert-Text $viewWin '只读观看'
        Press-Button $viewWin '申请控制'
        Press-Button $hostWin '批准控制'
        Assert-Text $viewWin '已授权控制'
        Press-Button $viewWin '点击画面中心'
        Assert-Text $viewWin 'E1$'
        Press-Button $viewWin '演示拖动和滚动'
        Start-Sleep -Milliseconds 1800
        Assert-Text $viewWin 'E2$'
        Press-Button $hostWin '拒绝或收回控制'
        Assert-Text $viewWin '只读观看'
    }
    Press-Button $hostWin '停止共享'
    Assert-Text $hostWin '已停止'
    Press-Button $hostWin '选取测试窗口所在屏幕'
    Press-Button $hostWin '开启共享'
    Assert-Text $hostWin '等待连接'
    Press-Button $viewWin '连接'
    Assert-Text $viewWin '等待本地确认观看$'
    Press-Button $hostWin '同意观看'
    Assert-Text $viewWin '只读观看.*#[1-9][0-9]'
    Press-Button $viewWin '断开'
    Write-Output "PASS desktop"
} finally {
    foreach($p in $children){
        if(!$p.HasExited){$null=$p.CloseMainWindow();if(!$p.WaitForExit(4000)){$p.Kill()}}
    }
}







