# P0.2 开发日志：基础战斗数据模型

- 记录日期：2026-12-14
- 负责模块：A — Core / Model / Battle / tests
- 计划开发分支：`feature/a-core`（本地实际分支需核对）
- 前置任务：P0.1 独立 Core 静态库与控制台测试目标（已由开发者反馈 push）
- 状态：P0.2 注释版参考代码已生成并通过独立 Linux 验证；本地 Windows 构建、合并与推送待确认。

## 1. 开发目标

为战斗核心提供最小的内存数据模型，能够表示两名玩家、一名或多名敌人及当前战斗阶段。支持通过强类型 ID 查找对象，确保玩家资源互相独立，并为后续行为执行框架提供统一的状态访问入口。本阶段不实现伤害计算或回合推进。

## 2. 文件变更

| 路径 | 变更内容 |
| --- | --- |
| `Classes/Common/Ids.h` | 定义 BattleId、PlayerId、EntityId 和 BattleVersion |
| `Classes/Core/Contracts/BattleTypes.h` | 定义战斗阶段、结果与状态版本标记 |
| `Classes/Model/PlayerState.h` | 保存玩家身份、生命值、格挡、能量、Ready 状态 |
| `Classes/Model/EnemyState.h` | 保存敌人战斗身份、生命值及格挡 |
| `Classes/Model/BattleState.h` | 持有玩家与敌人容器，并声明可变及只读查询接口 |
| `Classes/Model/BattleState.cpp` | 实现按 ID 线性查询，找不到时返回 nullptr |
| `tests/core/ModelTests.cpp` | 构造固定战斗并验证模型行为 |
| `tests/core/TestMain.cpp` | 保留原构建冒烟测试，接入模型测试 |
| `Classes/Core/CMakeLists.txt` | 将模型文件加入原有 cts_core 静态库 |
| `tests/core/CMakeLists.txt` | 将模型测试加入原有 cts_core_tests 目标 |

根目录 CMakeLists.txt、CoreSmoke.h/.cpp、TestSupport.h 以及 proj.win32/main.cpp 不属于本次 P0.2 变更范围。

## 3. 关键设计决策

1. 强类型 ID：使用带固定底层整数类型的 enum class，防止混用战斗、玩家与战斗实体身份。PlayerId 和 EntityId 分别对应玩家身份和其本场实体身份。
2. 状态组合：BattleState 通过 vector 按值持有 PlayerState、EnemyState；不为简单数据模型提前引入继承体系。
3. 单一权威来源：HP、格挡等状态由核心持有；存活状态通过 hp > 0 推导，避免重复保存 alive。
4. 查询接口：小规模战斗采用线性查找，提供 const 与非 const 重载。返回的指针不拥有对象，可能因 vector 重分配等操作失效；跨行为或等待阶段应保存 ID 并重新查找。
5. 状态与规则分离：当前只定义 BattlePhase 与 BattleOutcome，尚不执行状态机转移、死亡清理或版本递增。
6. 注释与风格：说明性注释统一使用中文，遵循 Google C++ Style Guide 的注释习惯、两空格缩进、头文件保护宏及命名空间结束注释。保留英文代码标识符、标准结构标记与测试输出。C++ 文件采用带 BOM 的 UTF-8 编码，便于 MSVC 正确识别中文注释。保留现有公共命名（如 findPlayer、isAlive、maxHp）以避免无关接口变更；新局部变量使用下划线命名。不进行全仓库风格迁移。

## 4. 测试和验证记录

测试构造：玩家 1 为 50 HP、3 能量；玩家 2 为 40 HP、3 能量；共享敌人为 40 HP。

| 检查 | 预期结果 | 独立验证结果 |
| --- | --- | --- |
| P0.1 冒烟函数 | 返回 42 | PASS |
| 玩家数量 | 2 | PASS |
| 敌人数量 | 1 | PASS |
| 玩家查询 | 找到玩家 1，HP 为 50 | PASS |
| 敌人查询 | 找到敌人，HP 为 40 | PASS |
| 不存在的玩家 | nullptr | PASS |
| 不存在的敌人 | nullptr | PASS |
| 玩家资源隔离 | 玩家 1 能量降至 2，玩家 2 仍为 3 | PASS |
| 死亡状态推导 | 敌人 HP 为 0 时 isAlive() 为 false | PASS |
| 只读玩家查询 | const BattleState 可以查询玩家 2 | PASS |

验证环境：独立 Linux 临时工程，GCC、CMake 3.31.6，C++17，-Wall -Wextra -Wpedantic。使用上一阶段示例重建的 CoreSmoke 与 TestSupport，以及本次生成的两个子目录 CMakeLists，实际构建静态库和测试程序。CTest 结果为 1/1 通过，内部 10 项检查全部通过。该验证不是用户本地 MSVC/Win32 工程的验收，也没有核验当前 Git 工作树。本次中文注释版仅调整注释和文件编码，未修改可执行逻辑；下方记录仍为原注释版的验证结果。

本地验收命令（仓库根目录，PowerShell）：

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_core_tests
ctest --test-dir build/core-vs2026 -C Debug -V
```

本阶段仍需本地确认：

- [ ] 将参考代码与本地 P0.2 文件逐一比对，合并注释与格式调整。
- [ ] MSVC/Win32 独立构建通过。
- [ ] CTest 通过，并保留真实输出。
- [ ] `git diff` 确认没有覆盖其他成员修改。
- [ ] 提交并推送至负责分支。

## 5. 已知限制与后续计划

当前模型未实现卡牌实例、牌区、状态效果、随机数、入场基准、冒险状态、战斗初始化校验及胜负规则；默认值或直接赋值本身不能保证合法状态。现有测试未覆盖重复 ID 校验、const 敌人查询及完整终局不变量。后续在对应功能切片中补充。

下一阶段 P0.3：实现 GameAction、ActionContext、ActionQueue、ActionExecutor 和最小执行结果类型；先通过测试验证 FIFO、对象所有权以及执行顺序，再逐步加入后续行为调度、等待与恢复。P0.4 在此基础上加入 DamageAction 与 DamageResolver。

建议提交信息（本地验收通过后使用）：

- P0.2 尚未提交：`feat(core): introduce basic battle state models`
- P0.2 已提交，仅补充注释与风格：`style(core): document basic battle state models`
