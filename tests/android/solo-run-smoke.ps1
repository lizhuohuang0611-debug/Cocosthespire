# ***************************************************************************
# 文件名称：solo-run-smoke.ps1
# 功    能：记录单机测试包的操作、画面及存档摘要。
# 调用关系：按设备序列号调用 ADB，使用指定目录保存证据。
# 说    明：限定独立测试包，截图名称必须唯一。
# ***************************************************************************
# 真机单机流程检查，所有操作限定在独立测试包中。
# 按截图选择下一次触摸坐标，记录每次操作后的画面、进程与存档摘要。
param(
  [Parameter(Mandatory)] [string]$Serial,
  [Parameter(Mandatory)] [string]$EvidenceDir,
  [Parameter(Mandatory)] [ValidatePattern('^[A-Za-z0-9_-]+$')] [string]$Name,
  [string]$Adb = 'adb',
  [ValidateSet('Launch', 'Capture', 'Tap', 'Swipe', 'Restart', 'Resume')]
  [string]$Action = 'Capture',
  [int]$X = -1,
  [int]$Y = -1,
  [int]$EndX = -1,
  [int]$EndY = -1,
  [int]$Duration = 450,
  [int]$WaitMs = 900
)

$ErrorActionPreference = 'Stop'
$adbPath = (Get-Command $Adb -CommandType Application).Source
$package = 'org.cocosthespire.game.solotest'
$activity = "$package/org.cocosthespire.game.AppActivity"
$directory = (New-Item -Path $EvidenceDir -ItemType Directory -Force).FullName
$screen = Join-Path $directory "$Name.png"
if (Test-Path -LiteralPath $screen) { throw '请使用新的截图名称。' }

# 仅对明确指定的设备执行命令，连接错误时立即停止。
# ***************************************************************************
# 函数名称：Invoke-Device
# 功    能：向指定真机发送 ADB 命令。
# 输入参数：args：传递给 ADB 的命令及参数。
# 返 回 值：ADB 命令的标准输出。
# 说    明：使用外层指定的设备序列号，退出码非零时抛出异常。
# ***************************************************************************
function Invoke-Device {
  & $adbPath -s $Serial @args
  if ($LASTEXITCODE -ne 0) { throw 'ADB 命令执行失败。' }
}

# 注入触摸前确认测试应用仍在前台。
# ***************************************************************************
# 函数名称：Get-ForegroundProcess
# 功    能：核对测试包是否处于前台。
# 输入参数：无。
# 返 回 值：测试包的进程编号。
# 说    明：当前焦点不属于测试包时终止操作。
# ***************************************************************************
function Get-ForegroundProcess {
  $focus = Invoke-Device shell dumpsys window | Select-String 'mCurrentFocus='
  if ($focus -notmatch [regex]::Escape("$package/")) { throw '测试包不在前台。' }
  Invoke-Device shell pidof $package
}

$before = ''
if ($Action -ne 'Launch') { $before = Get-ForegroundProcess }
switch ($Action) {
  'Tap' {
    if ($X -lt 0 -or $Y -lt 0) { throw '需要按钮中心坐标。' }
    Invoke-Device shell input touchscreen tap $X $Y
  }
  'Swipe' {
    if ($X -lt 0 -or $Y -lt 0 -or $EndX -lt 0 -or $EndY -lt 0) { throw '需要滑动起止坐标。' }
    Invoke-Device shell input touchscreen swipe $X $Y $EndX $EndY $Duration
  }
  'Restart' {
    Invoke-Device shell am force-stop $package
    $remaining = & $adbPath -s $Serial shell pidof $package
    if ($remaining) { throw '进程仍在运行。' }
  }
  'Resume' {
    Invoke-Device shell input keyevent KEYCODE_HOME
    Start-Sleep -Seconds 3
    $focus = Invoke-Device shell dumpsys window | Select-String 'mCurrentFocus='
    if (!$focus -or $focus -match [regex]::Escape("$package/")) { throw '未确认切入后台。' }
  }
}
if ($Action -in 'Launch', 'Restart', 'Resume') {
  Invoke-Device shell am start -W -a android.intent.action.MAIN -c android.intent.category.LAUNCHER -n $activity
}
Start-Sleep -Milliseconds $WaitMs
$after = Get-ForegroundProcess
if ($Action -eq 'Restart' -and $before -eq $after) { throw '未观察到进程更换。' }
if ($Action -notin 'Launch', 'Restart' -and $after -ne $before) { throw '游戏进程意外更换。' }

# 通过二进制重定向保存原始 PNG，避免文本编码转换。
$shot = Start-Process -FilePath $adbPath -ArgumentList "-s $Serial exec-out screencap -p" `
  -WindowStyle Hidden -RedirectStandardOutput $screen -Wait -PassThru
if ($shot.ExitCode -ne 0 -or (Get-Item $screen).Length -eq 0) { throw '截图失败。' }
$files = Invoke-Device shell run-as $package ls files
$summary = foreach ($file in 'cts_save.dat', 'cts_run_history.dat') {
  if ($files -contains $file) { Invoke-Device shell run-as $package sha256sum "files/$file" }
}
$entry = "$(Get-Date -Format o) $Name $Action $X,$Y $EndX,$EndY $Duration PID=$before->$after $($summary -join ' ')"
$entry | Tee-Object -FilePath (Join-Path $directory 'steps.log') -Append
