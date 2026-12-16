# 开发环境

## 工具与平台

| 工具 | 团队配置 |
|---|---|
| 系统 | Windows 11 x64 |
| Visual Studio | 2026，安装「使用 C++ 的桌面开发」及 Windows SDK |
| 编译器 | MSVC 19.51，目标架构 Win32（x86） |
| CMake | 4.5.1，生成器 `Visual Studio 18 2026` |
| 编辑器 | VS Code，建议安装 Microsoft C/C++ 和 CMake Tools |
| 版本管理 | Git for Windows |
| 引擎 | Cocos2d-x 4.0，`cocos2d-x-4.0` 对应提交 `e3438ed3fd10a304b7ca2cd3dad9b29fead818d2` |

用 `cmake --version` 和 `git --version` 核对工具版本。若要直接运行 `cl`，请打开 Developer PowerShell for VS 2026。普通终端仍可让 Visual Studio 生成器定位已安装的 MSVC。

Windows 11 x64 可以运行 Win32 游戏程序。Cocos2d-x 4.0 的原版编辑框实现含 `GWL_WNDPROC` 和 `GWL_USERDATA`，按团队约定显式传入 `-A Win32`。

## 获取引擎和依赖

按照 [README](../README.md) 初始化 `third_party/cocos2d-x` 直接子模块和官方预编译依赖。项目记录引擎 Git 提交，依赖脚本固定 `metal-support-22` 对应提交 `14040dbbcc14c12e5783c43003d9e5890c82de26`，下载后会校验 SHA-256。预编译依赖放在子模块忽略的 `external/` 下。

Win32 应用只构建 `cocos2d` 库和项目目标。引擎自身的控制台、绑定生成器和 `cpp-tests` 资源可以按需要单独准备。项目的依赖脚本使用 PowerShell，资源复制使用 CMake。引擎自带的旧版 `download-deps.py` 需要 Python 2。

如本机已有带依赖的同版本引擎，可指定 `COCOS2DX_ROOT_PATH`，并为该覆盖使用独立构建目录。

```powershell
$localEnginePath = Read-Host '输入本机 Cocos2d-x 4.0 引擎目录'
cmake -S . -B build/win32-vs2026-local `
    -G "Visual Studio 18 2026" -A Win32 `
    "-DCOCOS2DX_ROOT_PATH=$localEnginePath"
```

## 构建与编辑器

- 首次构建按 [README](../README.md) 执行。Visual Studio 是多配置生成器，Debug 和 Release 使用同一生成目录，通过 `--config` 选择。
- VS Code 使用 CMake Tools 时，确保配置采用 `Visual Studio 18 2026` 和 `Win32`。`amd64_x86` 表示工具运行在 x64 主机，生成 x86 程序。
- 构建目标为 `CocosTheSpire`。构建目录中的 `bin/CocosTheSpire/<配置>/` 包含可执行文件、必需 DLL 和 `Resources/`。

## 常见问题

| 现象 | 检查方式 |
|---|---|
| CMake 找不到 VS2026 生成器 | 用 `cmake --help` 查看生成器列表，并核对是否安装 CMake 4.5.1 及 Visual Studio 的 C++ 桌面开发组件。 |
| 出现 `GWL_WNDPROC` 等 Win32 兼容性错误 | 检查生成目录的 `CMAKE_GENERATOR_PLATFORM`。使用新生成目录和 `-A Win32`。 |
| 找不到引擎或预编译库 | 重新核对 README 的两条依赖初始化命令。若使用本机引擎，核对 `COCOS2DX_ROOT_PATH` 和该引擎的 `external/`。 |
| 直接启动时缺少 DLL 或资源 | 从构建输出目录启动，保留可执行文件旁的 DLL 和 `Resources/`。 |

## 环境验收

每位组员从团队仓库检出后，独立完成依赖初始化、Win32 Debug 构建和启动。确认窗口与场景内都显示 `CocosTheSpire`，分别验证 **Exit** 和窗口关闭按钮能正常结束进程。
