# P4.8A 开发日志：可信内容装配、敌人策略与意图

## 0. 本次交付的范围和验证基线

本次承接 P4 状态与基础触发，完成原计划 P4.8.1—P4.8.4 的同步原型：从 ContentRegistry 读取角色、遗物、卡牌、敌人与策略；自动登记角色/遗物 Hook；生成敌人计划和可展示的意图；执行真实计划而不局限于固定攻击。P4.8.5 的 CustomEffectSpec、选择与复杂效果尚未执行，不能把本包当作全部 P4 或 P5 已完成。P5 的正式 BattleSystem::start、公共命令、事件、快照、胜利复活等也没有实现。

本次依据项目中的 `core-api.md`、`module-contracts.md`、`battle-flow.md`、`action-system.md`，以及已实际读取的前次 P4 交付 ZIP 和参考工程 ZIP 独立编写。真实 GitHub `feature/a-core` 仍返回 404，未取得用户最新本地仓库以及 B 正式内容实现。测试使用 P4 参考工程中的已交付 P4 模块和重建的旧依赖；P3 参考入口的占位测试不算实际检查。已通过 GCC/C++17 参考环境 56 项检查，其中 30 项 P4 回归、26 项本阶段新增。Windows/MSVC 和正式 B 内容联调仍需本地完成。所有增量及接入工具均在 ZIP 内，不手工覆盖原有共享文件。

## 1. 为什么 P4.8 不能继续停留在固定攻击？

P3 为了验证回合顺序，使用 `EnemyTurnConfig { enemy, attack }`。这只能让一个敌人每次造成固定伤害，选择第一个活着的玩家，无法表达攻击后防御、施毒、根据场面改变目标、不同轮次切换招式等内容。

若直接把怪物的所有具体 AI 写进 A 的 `TurnManager.cpp`，每次 B 新增敌人，都必须回来改 A 的核心。更糟糕的是，若把 `BattleState&` 交给 B 的敌人类，B 可能直接改 HP、抽牌堆或阶段，绕开 ActionExecutor、死亡、终局和联机权威约束。因此这次明确将内容定义和状态修改分离：

```text
B：IEnemyPolicy::plan(只读视图, 房主随机接口)
                  ↓ 返回值
               EnemyPlan
                  ↓
A：EnemyPlanning（验证、目标确认、生成意图）
                  ↓
   ExecuteEnemyPlanAction（创建基础动作）
                  ↓
   ActionExecutor → StatusDamageAction / GainBlockAction / ApplyStatusAction
                  ↓
   原有规则系统与 BattleState
```

`EnemyPlan` 是计划，不是已发生的事实。`EnemyIntent` 是从计划生成的展示信息，不是另一个伤害系统。`GameAction` 才是真正进入执行器的工作。B 不持有权威状态可写引用，C/D 将来只读公开快照及事件。

## 2. 文件和职责

| 文件 | 修改方式 | 职责 |
|---|---|---|
| Core/Contracts/ContentProvider.h | 自动生成 | 汇总已存在的公共类型，按 core-api.md 补齐缺失的声明 |
| Battle/Systems/ContentAssembly.h/.cpp | 新增 | 从注册表组装旧 TurnConfig，验证基础内容引用、登记 Hook |
| Battle/Systems/EnemyPlanning.h/.cpp | 新增 | 决策视图、策略调用、目标选择、预览、计划行为执行 |
| Model/EnemyState.h | 增量修改 | 增加 intent、plannedMove 值数据（已有兼容字段则复用） |
| Model/BattleState.h | 增量修改 | 增加敌人专属随机引擎 |
| Battle/Systems/TurnManager.h | 增量修改 | EnemyTurnConfig 添加只读策略指针，TurnConfig 添加战斗种子 |
| Battle/Systems/TurnManager.cpp | 增量修改 | 开战种子、轮初规划、毒伤后执行、出牌后刷新四处接入 |
| Classes/Core/CMakeLists.txt | 自动追加 | 编译新增模块 |
| tests/core/ContentPlanningTests.cpp | 新增 | 26 项新检查 |
| tests/core/CMakeLists.txt、TestMain.cpp | 自动修改 | 注册及执行新测试，不删除旧测试 |

公共头文件使用 `ContentProvider.h` 作为汇总入口。生成器扫描 `Classes/Core` 和 `Classes/Common` 中已有定义，找到兼容契约时包含原头文件；没有定义时才按项目自己的文档补齐。这里没有引入另一个叫 EnemyPlan 的内部同名类型，也不重写已有 ContentTypes.h。如果原仓库已经在其他公共目录定义这些类型而结构与文档不同，自动预检或编译可能停止；需要核对实际契约，不能直接复制参考版本覆盖。`integration/contracts.json` 保存来自项目文档的原声明；它不是运行时资源。

## 3. P4.8.1：ContentRegistry 到 TurnConfig

原来的 TurnConfig 由测试手工构造。例如两名玩家分别配置能量、抽牌量、每个敌人的固定攻击以及卡牌库。现在采用 `ContentAssembly::Build`，输入是已经建堆的 BattleState、可信注册表、每个席位的角色及遗物 ID、每个敌人的定义 ID、战斗种子。Build 返回 `std::optional<TurnConfig>`，失败时没有配置交付，也没有修改权威状态。

```cpp
const auto config = ContentAssembly::Build(
    state, registry,
    {{PlayerId{1}, CharacterDefinitionId{1}, {RelicDefinitionId{1}}},
     {PlayerId{2}, CharacterDefinitionId{2}, {}}},
    {{EntityId{201}, EnemyDefinitionId{1}}}, battle_seed);
if (!config) {
  // 可信开场内容校验失败。未来映射到 SetupError::InvalidContent。
  return;
}
TurnManager turns(executor, *config);
const auto result = turns.StartFirstRound();
```

上例是装配层的调用示意，不是要求你把这几行加进 main.cpp。它需要真实的 registry、state 和 executor；具体构造放在后续 BattleSystem::start。测试中的 TestRegistry 和 TestPolicy 只是模拟 B 的内容提供者，不应加入 B 的正式卡牌库。

Build 的基本顺序：

1. 确认 `Initialization` 且 round 为 0，参战人数为 1 或 2，绑定数与实体数一致。输入绑定可逆序传入，实际处理始终按 BattleState 固定席位和敌人站位。重复玩家、重复实体或重复绑定拒绝。
2. 根据绑定查询 CharacterDefinition，读取基础能量及抽牌量；最大 HP 必须为正，但不强行覆盖已经装配的冒险 HP 或最大 HP，因为后续冒险可能改过这些属性。
3. 查询遗物及 HookSpec，按角色先、遗物输入顺序后登记。依据现有 HookSystem 校验时机和基础效果。
4. 查询 EnemyDefinition 及其 IEnemyPolicy，拒绝缺失策略、错误返回 ID 和不合法基础 HP 定义。`EnemyTurnConfig::policy` 保存只读策略地址，旧固定攻击值设为 0。
5. 扫描本场 `cardInstances`，按定义 ID 去重查询 CardDefinition，验证升级引用和支持的形态。当前只接受无目标或一个确定实体目标的普通出牌，以及现有 EffectResolver 能解析的基础效果。暂不接受多选手牌、自定义规则、等待选择及可选数量范围。以占位实体 ID 调用解析器做规格形状检查，不执行动作或检查真实命令目标；真实目标合法性仍由 P1 入口在出牌时检查。
6. 返回完整 TurnConfig，由 TurnManager 保存其不可变副本。

角色、遗物和卡牌定义按值复制。策略本身是通过虚函数实现的多态对象，不能像普通数据结构一样复制（否则可能切片或丢失派生类型）。所以保存 `const IEnemyPolicy*`，要求 registry 提供者持有策略并在整场战斗内保持它的地址有效、定义不变。P5 需要把这个生命周期约束放在应用装配层；不能将临时 registry 的指针保存到超出其生命周期的战斗里。

边界：Build 不创建 PlayerState、EnemyState，不初始化永久牌组或初始洗牌，不验证所有运行时牌区不变量，沿用 P3 的状态验证和 P1 的具体规则；当前只复制本场已经出现的卡牌定义，不支持战斗中引入未登记新定义。正式 SetupError、冒险基准、牌组构建留给 P5。内容接口规定的 `CustomEffectSpec`/`IContentRule` 尚不执行。

## 4. P4.8.2：角色和遗物自动登记

P4 已经实现 `RegisteredHook { EntityId owner; HookSpec hook; }` 和稳定排序。之前每次构造配置都要手工设置 `config.hooks`。本次只改变注册项的来源，完全复用 HookDispatchAction：

```text
CharacterDefinition::hooks → 按声明顺序登记给该玩家
RelicDefinition[0]::hooks → 继续登记
RelicDefinition[1]::hooks → 继续登记
......
```

每条注册项保存实际 owner 的 EntityId，不保存角色 ID 当实体 ID。同一个遗物定义可以被两个玩家共享，但注册时变成两个拥有者不同的钩子。

例如 A 的角色开战获得力量 2，遗物轮初获得格挡 3；B 使用相同角色但没有遗物。Build 登记 A 的两条、B 的一条。首轮 `BattleStarted` 先执行开战力量；每名存活玩家轮初清除格挡、处理中毒、恢复能量，再执行 TurnStarting 的遗物效果，然后抽牌。A 最终 3 格挡，B 0 格挡，两人力量均为 2。这些效果没有塞进 TurnManager 的具体角色判断。

现有钩子仍只支持 Actor 格挡、抽牌、状态应用，避免在整链取消机制尚未局部化时引入会杀死拥有者、需要等待的复杂钩子。`CardResolved` 仍沿用 P4 同一同步命令内第二条根链的实现；本次增加的 BoardChanged 刷新也是稳定点同步根链，不等同于 P5 的单一发布事务。

## 5. P4.8.3：IEnemyPolicy、EnemyPlan 与只读视图

`IEnemyPolicy` 是 B 负责实现的抽象接口，不是 A 的敌人基类。示例策略如下：

```cpp
class ExampleEnemyPolicy final : public IEnemyPolicy {
 public:
  EnemyPlan plan(const EnemyDecisionView& view,
                 DecisionRandom& random) const override {
    EnemyPlan result{};
    result.moveId = view.round % 2 == 1 ? 1 : 2;
    result.targetPolicy = EnemyTargetPolicy::LowestHp;
    if (result.moveId == 1) {
      result.effects.push_back(PrimitiveEffectSpec{
          TargetBinding::IntentTargets, DealDamageSpec{6}});
      result.effects.push_back(PrimitiveEffectSpec{
          TargetBinding::IntentTargets, ApplyStatusSpec{kPoisonStatus, 2}});
    } else {
      result.effects.push_back(PrimitiveEffectSpec{
          TargetBinding::Actor, GainBlockSpec{5}});
    }
    // 这个策略是固定交替，实际不需要随机数。
    (void)random;
    return result;
  }
};
```

示例只是展示扩展方式，实际 B 可自行定义招式、ID、策略与敌人。重要的是 `plan` 的输入是 `const EnemyDecisionView&`，它由 A 将当前 players、enemies 的实体 ID、HP、格挡、状态层数等复制成 CombatantView 后传入。策略可以根据当前轮次、`DecisionReason` 和 `previous` 意图改变计划，却不能改真实 HP、牌区或事件。它应尽量保持无状态，把招式变化放到传入的 `previous`、轮次和权威数据上；测试夹具的 mutable 调用计数器仅供断言，不是正式 AI 存储方式。

### 5.1 计划先验证，后执行

`ValidPlan` 先检查目标策略枚举，偏好目标是否为本场玩家实体、是否重复；随后检查所有规格。当前正式敌人计划支持：

| 规格 | 允许的绑定 | 实际动作 |
|---|---|---|
| DealDamageSpec | IntentTargets | StatusDamageAction |
| GainBlockSpec | Actor | GainBlockAction |
| ApplyStatusSpec | Actor 或 IntentTargets | ApplyStatusAction |

负数、不支持状态、未知绑定、CustomEffectSpec、PayHp、DrawCards、等待选择、AllLivingPlayers/Enemies 等未实现绑定均明确拒绝，不会默默忽略非法定义。若敌人确实需要多目标，使用 `Specified` 加一组合法偏好玩家 ID。本阶段所有 IntentTargets 使用同一目标列表，按效果声明顺序、目标列表顺序展开，每项动作继续检查实时存活。某个目标中途死亡，其余已声明的对该目标动作按 P4 规则跳过；不会在同一多段计划中偷偷重选另一个玩家。这与下一个敌人开始时重新确认目标不同。

注意 `AppendEffects` 并没有调用 EffectResolver 的旧签名来伪装 CommandTargets。因为旧解析器只支持玩家的单目标与 Actor 语义，敌人需要显式的 IntentTargets 和多目标。此次采用单独的敌人基础规格分派作为过渡，复用同一套 P4 行为与伤害规则。以后 P5/P4.8.5 应将二者统一到可描述来源和目标绑定的效果上下文，避免永久维护两套规格分派。

### 5.2 独立决策随机流

在 `BattleState` 里保存 `std::mt19937_64 enemyDecisionRandom{}`，首轮进入 BeginBattleHooksAction 时一次性使用 `enemyDecisionSeed ^ 0x454E454D59524E47ULL` 初始化（这是领域标签派生的实现选择）。两个玩家原有的 `shuffleRandom` 仍归各自 PlayerState 所有。

`DecisionRandom` 是 B 能调用的抽象随机接口；`RandomAdapter` 持有敌人随机引擎的临时引用，只暴露 `uniformIndex(count)`。候选为 0 报错，候选为 1 直接返回 0，其他采用无偏拒绝采样。为什么不能用 `rand()` 或共享牌组 RNG？因为 A 是否多抽洗一次牌不应改变敌人选择，调试时相同战斗种子和相同受理顺序应可以复现。`std::mt19937_64` 只是伪随机引擎，不保证不同领域数学上绝对独立，本阶段测试的是消费状态不互相干扰。

`RefreshOne` 在本地复制 RNG，向策略提供副本。计划合法、目标确定且意图构造成功之后才把引擎的新状态提交回 BattleState；策略返回非法计划或抛异常时，该次决策不消费真实 RNG。注意一次多敌人刷新不是数据库事务：前面已成功的敌人可能已经提交计划，后面出错就停止本场，P5 应不发布此次失败的中间状态。

## 6. P4.8.4：EnemyIntent 的产生与更新

### 6.1 为什么不能把伤害值等同于敌人意图？

假设 E1 返回 `moveId=77`，效果为攻击 6、自己获得格挡 4、目标中毒 2。A 将这份计划保存在 `EnemyState::plannedMove`，并生成以下值数据：

```text
EnemyState(E1)
  plannedMove：moveId 77；LowestHp；三个原始效果
  intent：moveId 77；targets [B]
    Attack amount 6, repetitions 1
    Block  amount 4, repetitions 1
    Status amount 2, status Poison
```

IntentPreview 的 amount 是基础规格数值，而不是承诺最终扣血。力量、虚弱、易伤和格挡会影响实际伤害。现有预览结构无法表达不同受击者的不同最终数值，本阶段每个效果一条 preview，repetitions=1 表示一次声明，多个目标共享这条规格而不是乘出总伤害。以后 C 展示时应该把它标记为基础意图，并按需要扩展更准确的显示字段；D 不应传输 plannedMove 或 RNG 内部状态。现在 intent 已保存于模型，但 **尚未发布 EnemyIntentChangedEvent 或生成 BattleSnapshot**。

### 6.2 四种目标策略

| 策略 | 本次规则 |
|---|---|
| Fixed | 没有偏好时取首个存活席位；有偏好时按偏好顺序取首个存活目标；偏好全失效则无目标 |
| RandomLiving | 从全部当前存活玩家中均匀选一位；一位存活时不消耗 RNG |
| LowestHp | 选择当前 HP 最低的存活玩家，同值按固定席位顺序 |
| Specified | 过滤声明偏好列表中的死亡目标，保留全部存活目标及声明顺序；无存活偏好则无目标 |

只含 Actor 效果的计划不选择目标，也不消耗目标选择随机数。需要目标而没有合法目标时，跳过目标绑定效果，不影响该计划的 Actor 格挡/状态效果。若有偏好 ID 根本不属于本场玩家，则是内容错误而非正常死亡，拒绝整份计划。

这四种选择规则和空目标语义是本次依据契约落地的具体取舍，需与 B 确认。尤其 Fixed 的偏好全死并不自动攻击其他玩家，若 B 希望那样，应返回新的合法计划、用无偏好 Fixed 或选其他策略。

### 6.3 三个决策时机

| DecisionReason | 调用时机 | 何时调用 B 的 plan |
|---|---|---|
| RoundPlanning | 所有存活席位轮初抽牌与触发完成、开放 PlayerAction 前 | 每个存活正式策略敌人一次 |
| BoardChanged | 一张合法牌及 CardResolved 完成，Ready 门槛前 | 有缓存且目标仍存活时保留；缺少缓存或目标失效时重新调用 |
| BeforeAction | 敌人自己的格挡清除及毒伤完成后 | 同上，确保前一个敌人的攻击造成的死亡已反映到下一名的目标选择 |

不在每次普通出牌时重新抽取随机目标：否则玩家 A 打出纯防御牌都可能导致敌人原本针对 B 的意图无故改变，UI 显示将不可信。当前 BoardChanged 只处理目标合法性与死亡敌人的缓存清理；不会因目标 HP 排名改变或格挡改变主动更换仍然合法的意图，也不会对任意状态变化重新选择招式。若 B 确实需要这种状态驱动的意图刷新，需再明确触发条件和稳定策略，不能简单地每次重新随机规划。

### 6.4 回合中的行为依赖

```text
BeginBattleHooksAction
├─ 初始化敌人决策 RNG（只首轮）
├─ BattleStarted
└─ PrepareRoundAction
   ├─ StartPlayerTurn(A) → 轮初触发、抽牌/洗牌
   ├─ StartPlayerTurn(B) → 轮初触发、抽牌/洗牌
   ├─ RefreshEnemyPlansAction(RoundPlanning)
   └─ OpenPlayerPhaseAction

合法出牌及 CardResolved
└─ RefreshEnemyPlansAction(BoardChanged)
   └─ AdvanceIfReady

EnemySequenceAction(0)
├─ EnemyAction(E1) → 清除格挡、PoisonTickAction
│  └─ PerformEnemyAttackAction(E1)
│     ├─ ExecuteEnemyPlanAction(E1)
│     │  ├─ StatusDamageAction
│     │  ├─ GainBlockAction
│     │  └─ ApplyStatusAction
│     └─ DecayTimedStatusesAction(E1)
└─ EnemySequenceAction(1)
   └─ EnemyAction(E2) → 重新确认实际合法目标
```

与 P3/P4 一致：真正状态修改在 GameAction 内发生，敌人一个行动的所有派生工作必须先于下一名敌人。不能直接 `execute.advance(...)`，也不能在轮初把所有目标绑定成不可修改的旧实体地址。中毒杀死 E1 后，PerformEnemyAttackAction 重新确认存活并跳过；最后一个敌人中毒死亡时，原终局取消机制停止整个普通链。若战斗直接锁定终局，刷新可能因终局取消没有机会清空旧意图；P5 的终局快照需屏蔽死亡敌人的过时意图。

## 7. 完整执行例子

战斗有 A（50 HP，轮初遗物 3 格挡）、B（1 HP），E1、E2 都采用 `LowestHp`，攻击 6、自身获得 4 格挡。为突出顺序，本例敌人没有施毒。

| 步骤 | E1 意图 | E2 意图 | A HP/Block | B HP |
|---|---|---|---|---:|
| 首轮规划 | B | B | 50/3 | 1 |
| A Ready，B Ready | B | B | 50/3 | 1 |
| E1 攻击并获得格挡 | B | B | 50/3 | 0 |
| E2 行动前确认 | B（已经执行） | A（重选） | 50/3 | 0 |
| E2 攻击 | B | A | 47/0 | 0 |
| 新一轮准备与规划 | A | A | 47/3 | 0 |

E2 不能因为旧意图仍然保存 B 的 ID 就攻击尸体。它在自己的实际行动前调用 `RefreshOne`，发现 B 死亡后把 `BeforeAction` 和 `previous` 交给 B 的策略，生成新计划与合法目标。A 消耗 3 格挡，实际扣 3 HP。下一轮 B 不恢复能量、不抽牌，A 仍可独立行动。这样整个机制依旧与 P1 死亡、P3 Ready、P4 中毒兼容。

## 8. 最值得学习的 C++ 知识

- 抽象类与依赖倒置：`IEnemyPolicy`/`ContentRegistry` 是 A 定义的行为契约，B 实现；A 不依赖 B 的具体敌人类。
- 多态对象生命周期：`const IEnemyPolicy*` 只借用稳定对象，不拥有；registry 必须活过战斗。`shared_ptr<const TurnConfig>` 则拥有不可变配置，供派生行为共享。
- 值语义与 const：EnemyDecisionView 和 EnemyIntent 是值对象，不直接暴露 BattleState 的可写引用。
- `std::variant`、`std::get_if`：安全识别每一条效果的实际类型，而不是把技能名写进核心的 if-else。
- `std::optional`：表达查找失败、尚未规划和没有状态；与指针的借用语义不同。
- `std::min_element` 和稳定遍历：最低 HP 同值按席位顺序，无需对玩家列表重新排序。
- 随机引擎值复制、拒绝采样：无效决策不提交 RNG 状态；目标选择与洗牌消费隔离。
- 行为组合与预检查：计划一整份先验证，再创建动作队列；每一步仍以实时状态判断，不把展示意图当成实际伤害。

推荐阅读顺序：ContentProvider.h → ContentAssembly.h/.cpp → EnemyPlanning.h → EnemyPlanning.cpp 的 MakeView/ValidPlan/ChooseTargets → RefreshOne/AppendEffects → TurnManager 的四处新增标记 → ContentPlanningTests.cpp。

## 9. 测试及结果

本阶段使用 GCC 14.2.0、C++17、`-Wall -Wextra -Wpedantic -Werror`、UndefinedBehaviorSanitizer。新的模块及集成测试在先前真实 P4 增量所用的参考基线上运行；旧 P0/P1/P2/P3 调度器、伤害、抽牌、出牌部分由重建替身提供，P3 入口有占位测试。不能把参考测试写成真实 Windows 工程全部通过。

| 新检查组 | 数量 | 覆盖 |
|---|---:|---|
| 内容装配与启动 | 7 | 绑定顺序、定义去重、无状态修改、角色/遗物登记、升级、策略、遗物及费用/重复绑定拒绝（部分组合检查） |
| 意图与目标 | 11 | 最低 HP、预览、仍合法不重抽、合法出牌、Fixed、Specified、多目标、无目标、死亡清理、同值顺序、BoardChanged |
| 随机与错误 | 4 | 洗牌隔离、单候选不消费 RNG、非法计划、空随机域 |
| 完整敌人/出牌回合 | 4 | 复合效果、前后敌人换目标、中毒致死、出牌烧血后意图更新（部分组合检查） |
| 合计 | 26 | 实际日志中的每条 PASS 为准 |

实际运行：30 项旧 P4 + 26 项新 P4.8A = 56 项 PASS，CTest 1/1 通过。上表是按主要目的归类，不表示一个 check 只测一种状态。`verification/p48-reference-test.txt` 保存实际运行结果。自动接入工具另做 dry-run、重复执行、冲突不覆盖、已有公共契约复用等测试，见 `verification/p48-integration-test.txt`。如果本地 P4 全部 180 项（此前预期值）已通过且没有改变数量，本次应额外增加 26 项，合计约 206；以实际日志为准，不用预期数字冒充真实结果。

## 10. 本地一次接入

前提：已经接入并验收 P4 状态/钩子，位于 `feature/a-core`。先妥善保存本地代码、同步 develop。解压正式 ZIP 到仓库外，执行：

```powershell
python apply_p48.py --repo "E:\work\Cocosthespire" --test
```

它自动预检所有文件，生成/复用 ContentProvider.h，追加模型字段，接入 TurnManager 的四处结构，更新构建和测试入口，复制新增代码与文档，备份原文件，然后构建现有 Core 目标并运行 CTest。`--dry-run` 仅查看修改列表，`--build-dir` 可改构建目录。若本地类结构、公共类型或测试入口已与交付版本不同，脚本会报出冲突；不自动覆盖本地同名改动。发生编译失败保留修改和备份供诊断，不自动 Git reset 或强制推送。不要把参考工程中的旧替身覆盖正式仓库。

本地 Core 通过后按团队规定构建完整游戏：

```powershell
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
```

本包未修改 UI、网络、Cocos2d-x、根 CMakeLists；此前 WinSock 冲突是否解决不在此次验证范围。随后查看 Git diff，确认暂存本阶段的 A 模块与文档，提交并推送：

```powershell
git status -sb
git diff --stat
git add Classes/Battle Classes/Core Classes/Model tests/core docs/development/core-p48-content-log.md docs/development/core-p48-pr.md
git diff --cached
git commit -m "feat(core): integrate content providers and enemy planning"
git push
```

通过本地回归并与 B 核对 API、目标策略、状态 ID 后发 PR，base develop，compare feature/a-core。若 P4 尚未合入 develop，PR 需同时说明 P4 状态与触发内容，避免遗漏实际 diff 范围。PR 文案在 `core-p48-pr.md`。持续保留长期分支。

## 11. 后续：P4.8.5 与 P5 的边界

现在 B 已经可以通过正式契约提供基础角色、遗物、卡牌和复合敌人计划，而不需要把每一种敌人的策略写进 TurnManager。但正式接入仍有两处重要限制：`CustomEffectSpec` 的解释需要含 `EffectReadView` 的运行时上下文，不能预先在 P1 扣费前求出所有动态效果；复杂选择又会跨暂停恢复，需要真实 P1 的根行为、作用域取消和等待机制。当前拿不到真实 P1/P4 本地源码，先不通过伪造等待或偷偷直接执行 B 的代码来完成它。因此 P4.8.5 尚未完成，IContentRule 只是保留契约。

下一次优先检查真实核心源码，以统一玩家/敌人效果分派、CardResolved 根链与复杂效果；随后进入 P5：正式 BattleSystem::start 从 BattleSetup 构造实体/永久牌组基准和独立 RNG、ContentAssembly 装配、主客命令入口、BattleEventDispatcher、权威快照（包括 EnemyIntent）、命令去重、胜利复活以及联机联合测试。固定攻击的旧 P3 路径暂保留给已有测试及最小原型，正式 ContentAssembly 永远要求非空策略。
