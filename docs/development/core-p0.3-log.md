# P0.3 开发日志：最小同步行为执行框架

## 1. 基线与目标

P0.2 的 Windows/MSVC 日志已证明基础战斗状态、静态库链接和 10 项检查通过。P0.3 在此基础上建立能够执行多态行为并访问原始 BattleState 的同步行为链。完整游戏构建和 P0.2 的 Git 提交状态仍需在本地确认。

设计依据：`docs/architecture/action-system.md` 第 3、4、6 节、`action-flow.md` 第 7 节及 `core-api.md` 第 5 节。

## 2. 新增文件

| 文件 | 职责 |
|---|---|
| `Classes/Battle/Actions/ActionTypes.h` | 执行结果、恢复输入的同步子集及故障类型 |
| `Classes/Battle/Actions/GameAction.h` | 抽象基类和统一 advance 接口 |
| `Classes/Battle/Actions/ActionContext.h/.cpp` | 引用权威状态，登记后续行为 |
| `Classes/Battle/Actions/ActionQueue.h/.cpp` | FIFO 与独占所有权 |
| `Classes/Battle/Actions/ActionExecutor.h/.cpp` | 根行为启动、执行、依赖计划及故障清理 |
| `tests/core/ActionQueueTests.cpp` | 队列、所有权、销毁及空指针检查 |
| `tests/core/ActionExecutorTests.cpp` | 行为链、状态修改、故障及步数上限检查 |

## 3. 设计决策

- 保留文档中已约定的 `advance`、`state`、`scheduleFollowUp`、`pushBack`、`popFront`、`begin` 和 `runUntilBlocked` 等名称，新增私有辅助函数遵循 Google C++ Style。注释采用中文，源文件为 UTF-8。
- 执行器引用 BattleState，队列、当前行为及计划独占持有行为对象。ActionContext 只在一次 advance 调用期间有效，不得被行为保存。
- FIFO 只存放满足依赖的行为。一个父步骤登记的兄弟行为依次展开；计划栈先处理子行为的派生步骤，避免全量入队导致顺序错误。当前行为返回 StepCompleted 后不再恢复该对象；后续步骤可由新行为携带剩余参数。
- 暂用 `ResumeInput = std::variant<std::monostate>`、`StepResult = std::variant<StepCompleted, ActionFault>`。不提供假等待、假恢复或空事件分发器。后续引入正式选择和信号值类型、保留挂起对象、恢复验证、事件缓冲、终局与主动中止接口。
- 每链默认最大推进 1024 步（原型参数，可由构造函数调整），故障时清除当前、队列及计划，不允许重启本执行器。意外异常按 StateInvariant 停止；已修改的内部状态不自动回滚。完整快照发布及 InternalFault 对外上报尚未接入。
- 空行为、执行器忙时重复 begin 属于调用方错误，抛出异常；已受理行为返回 ActionFault 则停止整条链。正式 BattleSystem 将负责请求校验，避免把玩家的正常规则拒绝转换成内部故障。

## 4. 接入现有工程

仅复制本补丁中的新增文件，不覆盖既有 P0.2 实现。在仓库现有 `Classes/Core/CMakeLists.txt` 中，在 `add_library(cts_core ...)` 之后加入：

```cmake
# P0.3 行为执行框架。
target_sources(cts_core PRIVATE
    ../Battle/Actions/ActionTypes.h
    ../Battle/Actions/GameAction.h
    ../Battle/Actions/ActionContext.h
    ../Battle/Actions/ActionContext.cpp
    ../Battle/Actions/ActionQueue.h
    ../Battle/Actions/ActionQueue.cpp
    ../Battle/Actions/ActionExecutor.h
    ../Battle/Actions/ActionExecutor.cpp
)
```

保留已有的包含路径、C++17、UTF-8 编译选项等。若尚未设置 MSVC UTF-8，补充 `if(MSVC)` 内的 `target_compile_options(cts_core PUBLIC /utf-8)`。

在 `tests/core/CMakeLists.txt` 的 `add_executable(cts_core_tests ...)` 之后加入：

```cmake
# P0.3 行为队列及执行器测试。
target_sources(cts_core_tests PRIVATE
    ActionQueueTests.cpp
    ActionExecutorTests.cpp
)
```

在 `TestMain.cpp` 已有的 `namespace cts::test` 声明中增加：

```cpp
bool runActionQueueTests();
bool runActionExecutorTests();
```

在 main 中保留原有冒烟和模型测试，在最终 return 前新增：

```cpp
const bool queue_passed = cts::test::runActionQueueTests();
const bool executor_passed = cts::test::runActionExecutorTests();
```

若原变量名为 `smokePassed` 和 `modelPassed`，则最终返回：

```cpp
return smokePassed && modelPassed && queue_passed && executor_passed ? 0 : 1;
```

如本地变量名不同，沿用实际名称。每组测试先单独调用再组合退出码，避免短路导致某些测试未运行。不新增第二个 main，也不修改根 CMakeLists 或游戏入口。

## 5. 测试记录与本地验收

参考环境：Linux、GCC 14.2.0、CMake 3.31.6，C++17 构建，开启 `-Wall -Wextra -Wpedantic -Werror` 与 AddressSanitizer、UndefinedBehaviorSanitizer。使用根据 P0.2 已知接口重建的最小 BattleState、TestSupport 和测试入口（非真实 Windows 仓库）。新测试 17 项检查通过，CTest 1/1 通过。此结果不替代本地集成验收。

| 检查组 | 检查数 | 参考环境结果 |
|---|---:|---|
| ActionQueue | 7 | 通过 |
| ActionExecutor | 10 | 通过 |

本地执行（每行独立命令）：

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_core_tests
ctest --test-dir build/core-vs2026 -C Debug -V
```

若保留 P0.2 的 10 项检查，预期总计 27 个 PASS，CTest 仍为 1/1。本地实际结果：待记录。

另行验证完整游戏构建及启动（若尚未完成）。本阶段不涉及 Cocos2d-x、网络或真实卡牌，不修改其代码。

## 6. 下一步

P0.4 实现 DamageAction、DamageResolver，测试伤害、格挡、HP 下限及目标失效等规则。后续再补全行为等待恢复、事件发布及战斗终局控制。不要将原型同步执行器误认为完整战斗执行器。
