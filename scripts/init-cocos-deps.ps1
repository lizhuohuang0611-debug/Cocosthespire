# ***************************************************************************
# 文件名称：init-cocos-deps.ps1
# 功    能：校验引擎版本并准备 Win32 依赖。
# 调用关系：在项目目录定位子模块，下载指定版本的依赖归档。
# 说    明：校验 SHA-256 和必需文件后复制依赖，最后清理临时目录。
# ***************************************************************************
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$engineCommit = 'e3438ed3fd10a304b7ca2cd3dad9b29fead818d2'
$depsCommit = '14040dbbcc14c12e5783c43003d9e5890c82de26'
$depsArchiveHash = '85b2b652af0dba06660c270adb9032bd3586f4f0a16c210a41a36913fe5d89c4'
$depsRepo = 'cocos2d-x-3rd-party-libs-bin'
$depsUrl = "https://codeload.github.com/cocos2d/$depsRepo/zip/$depsCommit"

$projectRoot = Split-Path -Parent $PSScriptRoot
$engineDir = Join-Path $projectRoot 'third_party/cocos2d-x'
if (-not (Test-Path -LiteralPath (Join-Path $engineDir '.git'))) {
  throw 'Initialize the engine with: git submodule update --init -- third_party/cocos2d-x'
}
$checkedOutCommit = git -C $engineDir rev-parse HEAD
if ($LASTEXITCODE -ne 0 -or $checkedOutCommit -ne $engineCommit) {
  throw "Expected Cocos2d-x 4.0 at commit $engineCommit."
}

$externalDir = Join-Path $engineDir 'external'
$stamp = Join-Path $externalDir '.cocosthespire-deps'
$requiredFiles = @(
  'CMakeLists.txt'
  'glfw3/prebuilt/win32/glfw3.lib'
  'win32-specific/gles/prebuilt/glew32.dll'
  'win32-specific/OpenalSoft/prebuilt/OpenAL32.dll'
)
$missingFiles = $requiredFiles | Where-Object {
  -not (Test-Path -LiteralPath (Join-Path $externalDir $_) -PathType Leaf)
}
if (-not $missingFiles -and
  (Test-Path -LiteralPath $stamp -PathType Leaf) -and
  (Get-Content -LiteralPath $stamp -Raw).Trim() -eq $depsCommit) {
  Write-Output 'Cocos2d-x Win32 dependencies are already installed.'
  return
}

$tempRoot = Get-Item -LiteralPath (Join-Path ([System.IO.Path]::GetTempPath()) '.')
$scratchName = "cts-$([System.IO.Path]::GetRandomFileName())"
$scratchDir = New-Item -ItemType Directory -Path (Join-Path $tempRoot.FullName $scratchName)
if ($scratchDir.Parent.FullName -ne $tempRoot.FullName) {
  throw 'The download workspace is outside the system temporary directory.'
}

try {
  $archivePath = Join-Path $scratchDir.FullName 'cocos-deps.zip'
  Write-Output 'Downloading the official Cocos2d-x 4.0 dependency archive...'
  Invoke-WebRequest -Uri $depsUrl -UseBasicParsing -OutFile $archivePath -TimeoutSec 300
  if ((Get-FileHash -LiteralPath $archivePath -Algorithm SHA256).Hash -ne $depsArchiveHash) {
    throw 'The downloaded dependency archive did not match the expected SHA-256.'
  }

  Add-Type -AssemblyName System.IO.Compression.FileSystem
  [System.IO.Compression.ZipFile]::ExtractToDirectory($archivePath, $scratchDir.FullName)
  $packageDir = Join-Path $scratchDir.FullName "$depsRepo-$depsCommit"
  foreach ($file in $requiredFiles) {
    if (-not (Test-Path -LiteralPath (Join-Path $packageDir $file) -PathType Leaf)) {
      throw "The dependency archive is missing $file."
    }
  }

  # 应用使用引擎依赖库，可选 FBX 转换器位于 external/ 目录之外。
  foreach ($item in Get-ChildItem -LiteralPath $packageDir -Force) {
    if ($item.Name -ne 'fbx-conv') {
      Copy-Item -LiteralPath $item.FullName -Destination $externalDir -Recurse -Force
    }
  }
  Set-Content -LiteralPath $stamp -Value $depsCommit -Encoding Ascii
  Write-Output 'Installed the Cocos2d-x Win32 dependencies.'
}
finally {
  Remove-Item -LiteralPath $scratchDir.FullName -Recurse -Force
}
