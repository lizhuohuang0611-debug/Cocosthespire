# P0.4 开发日志：第一个真实战斗行为（伤害结算）

本文用于记录本阶段目标、文件职责、实现取舍、接入方式和测试结果；由开发者在合并及本地验收时查阅。基线为 P0.2 的数据模型和 P0.3 的同步行为执行框架。

## 1. 目标和设计依据

让 `DamageAction` 经过 `ActionExecutor` 实际修改 `BattleState`，验证状态模型、行为调度与游戏规则形成完整闭环。设计依据为 `core-api.md` 第 1、5 节，`battle-flow.md` 第 4、5 节以及 `action-system.md` 第 3、6 节。

本阶段不实现完整出牌、状态叠加、回合、事件发布及终局处理。

## 2. 文件及调用关系

| 文件 | 职责 | 调用者 |
|---|---|---|
| `Classes/Battle/Systems/DamageResolver.h` | 声明请求、结果和伤害计算接口 | DamageAction、伤害规则测试 |
| `Classes/Battle/Systems/DamageResolver.cpp` | 根据实体 ID 查找目标并计算格挡和 HP 变化 | DamageResolver::Resolve |
| `Classes/Battle/Actions/DamageAction.h` | 定义继承 GameAction 的具体伤害行为 | 测试；未来 EffectResolver、其他内部行为 |
| `Classes/Battle/Actions/DamageAction.cpp` | 实现构造和 advance，调用规则层并反馈故障 | ActionExecutor 通过 GameAction 虚函数调用 |
| `tests/core/DamageTests.cpp` | 验证伤害规则和执行器集成 | TestMain.cpp |
| `Classes/Core/Contracts/BattleTypes.h` | 增加公共伤害类别 DamageKind | 规则层、行为层、未来事件层 |

调用关系：

```text
测试（未来为 EffectResolver / BattleSystem）
    → 创建 DamageAction
    → ActionExecutor::begin()
    → ActionQueue
    → ActionExecutor::runUntilBlocked()
    → DamageAction::advance(context, input)
    → DamageResolver::Resolve(context.state(), request_)
    → 原地修改 PlayerState 或 EnemyState 的 HP / Block
    → DamageResult 或 ActionFault
    → DamageAction 返回 StepCompleted 或 ActionFault
```

构造行为并不修改状态。真正的修改发生在执行器调用 advance 时。

## 3. 规则与实现决策

- `DamageKind` 沿用公共契约的 `Attack`、`Poison`、`HpCost`，普通攻击先扣格挡，中毒和 HP 消耗绕过格挡。P0.4 只验证伤害类别的扣血语义，不实现中毒层数变化或付费合法性。
- 普通攻击的格挡吸收为 `min(block, amount)`；实际 HP 损失为 `min(hp, amount - block_absorbed)`。HP 不会降到负数。零伤害合法；负数不是治疗，作为内部无效效果处理。
- `DamageAction` 保存请求参数而非战斗对象指针；使用 `ActionContext` 获取原始战斗状态。`DamageResolver` 不持有状态，没有成员数据，采用静态函数 `Resolve()`，便于规则独立测试。
- 玩家和敌人都由 EntityId 标识，暂时在两组 vector 中线性查找。利用 `int&` 直接操作共有字段，避免过早引入实体父类；沿用同场实体 ID 唯一的初始化约束。
- 已死亡目标正常跳过，不重复报告死亡；已受理的内部行为指向不存在的实体则返回 StateInvariant。外部请求的非法目标应该由未来 BattleSystem 在入队之前拒绝，而不是将玩家误操作当作内部故障。
- HP、maxHp、block 不满足基本状态约束时返回 StateInvariant，不修改目标；未识别类别或负数请求返回 InvalidEffect。P0.3 的执行器将据此停止整条链。
- `DamageResult` 保存实际格挡消耗、实际 HP 损失、是否新死亡及是否跳过。当前 DamageAction 仅向执行器反馈完成或故障；将来接入 DamageAppliedEvent、死亡事件和终局控制时再消费具体结果。
- `source` 暂仅保留伤害来源数据，不校验攻击者身份、是否存活或来源权限；这些检查需由出牌、效果与敌人行动规则处理。P0.4 不保证烧血死亡时取消剩余效果，也不保证敌人全灭时取消后续行为。正式卡牌与战斗终局接入前必须补齐这些约束。
- 所有新增代码使用 C++17、Google C++ Style、中文注释；每个文件开头说明用途、职责和调用关系。保留 P0.2/P0.3 已有命名与函数签名。代码以 UTF-8 保存，沿用 MSVC `/utf-8` 配置。

## 4. 接入现有工程（只做增量修改）

先确认 P0.3 已集成、测试通过，再复制本压缩包中的新增文件至仓库对应目录。不覆盖 P0.3 的现有代码。以下四个文件需手动修改，以保留你当前工程的其他变更。

### 4.1 `Classes/Core/Contracts/BattleTypes.h`

若还未定义 DamageKind，在已有 `namespace cts::battle` 中加入（只定义一次）：

```cpp
// 区分普通攻击、中毒和 HP 消耗，以决定是否由格挡吸收伤害。
enum class DamageKind { Attack, Poison, HpCost };
```

### 4.2 `Classes/Core/CMakeLists.txt`

在 `add_library(cts_core ...)` 后、目标已经创建的位置增加：

```cmake
# P0.4：把伤害行为和实际伤害规则编译进 Core 静态库。
target_sources(cts_core PRIVATE
    ../Battle/Actions/DamageAction.h
    ../Battle/Actions/DamageAction.cpp
    ../Battle/Systems/DamageResolver.h
    ../Battle/Systems/DamageResolver.cpp
)
```

保留原有 P0.2/P0.3 源文件及 `/utf-8` 编译选项。

### 4.3 `tests/core/CMakeLists.txt`

在 `add_executable(cts_core_tests ...)` 后增加：

```cmake
# P0.4：将伤害规则和行为集成测试加入测试程序。
target_sources(cts_core_tests PRIVATE
    DamageTests.cpp
)
```

### 4.4 `tests/core/TestMain.cpp`

在已有 `namespace cts::test` 的测试函数声明中增加：

```cpp
// 运行 P0.4 的伤害规则与行为执行测试。
bool runDamageTests();
```

在 main() 内最终 return 之前加入：

```cpp
const bool damage_passed = cts::test::runDamageTests();
```

将 `damage_passed` 加入原有最终结果的逻辑与条件。保留原有每组测试的独立调用（避免短路导致漏跑），不新增第二个 main。若使用之前的 TestMain.cpp，则最终返回如下：

```cpp
return smoke_passed && model_passed && queue_passed && executor_passed &&
               damage_passed
           ? 0
           : 1;
```

现有文件若尚无文件头说明，可按“文件职责 / 调用关系”补充：BattleTypes.h 为战斗共用枚举及值类型，Core CMakeLists 由根配置 add_subdirectory 加载并组织静态库，测试 CMakeLists 负责注册测试可执行目标，TestMain.cpp 是 CTest 运行的控制台测试入口。不要借补注释修改现有接口或实现。

## 5. 实际参考环境测试

Linux / GCC 14.2.0 / CMake 3.31.6 / C++17；启用 `-Wall -Wextra -Wpedantic -Werror`、AddressSanitizer 和 UndefinedBehaviorSanitizer。使用此前 P0.3 ZIP 中的真实行为框架和测试，加上按 P0.2 已知接口重建的模型及测试入口。没有原始 P0.2 测试文件，也没有直接访问 Windows 本地仓库。

| 测试组 | 检查数 | 结果 |
|---|---:|---|
| P0.3 ActionQueue | 7 | 通过 |
| P0.3 ActionExecutor | 10 | 通过 |
| P0.4 DamageResolver | 13 | 通过 |
| P0.4 DamageAction 集成 | 6 | 通过 |
| 合计 | 36 | 通过 |

新增检查涵盖：普通伤害、全额与部分格挡、敌人攻击玩家、超量伤害、新死亡与死亡目标跳过、中毒和 HP 消耗、零/负数伤害、未知类别/目标、无效状态、入队时不扣血、执行与重复推进、双人共享敌人顺序、故障清理。

CTest 1/1 通过。参考环境结果不代表真实 Windows 工程已验收。

## 6. 本地验收与提交

在仓库根目录运行（使用现有 Core-only 构建目录）：

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_core_tests
ctest --test-dir build/core-vs2026 -C Debug -V
```

如果 P0.1/P0.2 原有 10 项、P0.3 原有 17 项及 P0.4 新增 19 项全部集成，预期输出 46 项 PASS，CTest 仍显示 1/1。

本地实际结果：待开发者运行后记录。完整游戏构建及启动另行验证，不修改游戏入口或 Cocos2d-x 源码。

```powershell
git status -sb
git add Classes/Battle/Actions/DamageAction.h Classes/Battle/Actions/DamageAction.cpp Classes/Battle/Systems/DamageResolver.h Classes/Battle/Systems/DamageResolver.cpp Classes/Core/Contracts/BattleTypes.h Classes/Core/CMakeLists.txt tests/core/DamageTests.cpp tests/core/CMakeLists.txt tests/core/TestMain.cpp docs/development/core-p0.4-log.md
git diff --cached
git commit -m "feat(core): implement damage action and damage resolution"
git push
```

## 7. 下一步

P1：实现最小 CardDefinition、CardInstance、牌区、EffectSpec、EffectResolver 与 PlayCardAction，跑通第一张普通打击卡。接入可能造成终局的完整卡牌链之前，必须增加死亡处理、终局锁定和取消普通后续步骤的机制；后续逐步扩展事件发布、回合及中途选择。保持独立实现，不复制参考游戏或开源项目的具体代码。
