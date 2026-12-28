# ***************************************************************************
# 文件名称：snapshot-smoke.ps1
# 功    能：记录安卓真机的界面截图与前后台切换情况。
# 调用关系：使用指定序列号的 ADB 设备，按步骤获取应用状态。
# 说    明：注入触摸前核对前台应用，坐标采用横屏截图像素。
# ***************************************************************************
# 在已安装游戏的安卓真机上复核主页、教程、选角和后台恢复。
# 先从桌面启动游戏，按步骤核对截图。坐标采用横屏截图像素。
param(
  [Parameter(Mandatory)] [string]$Serial,
  [Parameter(Mandatory)] [string]$EvidenceDir,
  [string]$Adb = 'adb',
  [ValidateSet('Menu', 'Tutorial', 'Next', 'Back', 'Select', 'Resume')]
  [string]$Step = 'Menu',
  [int]$X = -1,
  [int]$Y = -1
)

$ErrorActionPreference = 'Stop'
$adbPath = (Get-Command $Adb -CommandType Application).Source
$package = 'org.cocosthespire.game'
$activity = "$package/.AppActivity"
New-Item -ItemType Directory -Force -Path $EvidenceDir | Out-Null

# 确认目标窗口处于前台，避免在其他应用上注入触摸。
# ***************************************************************************
# 函数名称：Assert-GameForeground
# 功    能：核对游戏是否在设备前台。
# 输入参数：无。
# 返 回 值：游戏进程编号。
# 说    明：活动不在前台或进程不存在时抛出异常。
# ***************************************************************************
function Assert-GameForeground {
  $state = & $adbPath -s $Serial shell dumpsys activity activities
  if ($LASTEXITCODE -ne 0 -or !($state -match "(topResumedActivity|mResumedActivity|ResumedActivity).*${package}")) {
    throw '游戏未处于前台。'
  }
  $processId = & $adbPath -s $Serial shell pidof $package
  if ($LASTEXITCODE -ne 0 -or !$processId) {
    throw '游戏进程不存在。'
  }
  return $processId
}

$before = Assert-GameForeground
if ($Step -eq 'Resume') {
  & $adbPath -s $Serial shell input keyevent KEYCODE_HOME
  if ($LASTEXITCODE -ne 0) { throw '切换后台失败。' }
  Start-Sleep -Seconds 3
  $state = & $adbPath -s $Serial shell dumpsys activity activities
  if ($LASTEXITCODE -ne 0 -or ($state -match "ResumedActivity.*${package}")) {
    throw '未确认游戏已退到后台。'
  }
  & $adbPath -s $Serial shell am start -W -n $activity
  if ($LASTEXITCODE -ne 0) { throw '返回游戏失败。' }
} elseif ($Step -ne 'Menu') {
  if ($X -lt 0 -or $Y -lt 0) { throw '请根据上一张截图提供按钮中心坐标。' }
  & $adbPath -s $Serial shell input touchscreen tap $X $Y
  if ($LASTEXITCODE -ne 0) { throw '触摸注入失败。' }
}

Start-Sleep -Seconds 2
$after = Assert-GameForeground
if ($before -ne $after) { throw '游戏进程已重启。' }
$screen = Join-Path (Resolve-Path $EvidenceDir) "$Step.png"
# 使用原生输出重定向，避免 PowerShell 将 PNG 转成文本。
$capture = Start-Process -FilePath $adbPath -ArgumentList "-s $Serial exec-out screencap -p" `
  -WindowStyle Hidden -RedirectStandardOutput $screen -Wait -PassThru
if ($capture.ExitCode -ne 0 -or (Get-Item $screen).Length -eq 0) {
  throw '截图失败。'
}
Write-Output "$Step PID=$after $screen"
