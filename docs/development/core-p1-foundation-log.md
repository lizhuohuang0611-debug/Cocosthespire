# P1.1—P1.5 开发日志：卡牌模型、牌区与效果解析

> 阶段状态：参考实现已通过独立测试；真实 Windows 仓库尚未验收。P1 尚未整体完成。此次不修改 P0.3 的执行器，也不假装已实现死亡处理、终局取消与完整出牌。

## 1. 为什么现在进入 P1

P0.1 把核心做成独立静态库，P0.2 使我们能在内存里表示一场战斗，P0.3 解决行为的调度和所有权，P0.4 实现真实的伤害规则。现在我们已经可以手动创建 `DamageAction`，交给执行器，让某个敌人损失 HP。但玩家在真正游戏中并不是点击一个“扣 6 点血”的函数，而是选择自己手牌中的一张牌，支付费用，执行牌上写着的效果，然后把牌放入正确的区域。

我们需要在原来的行为框架上建立这层数据。最关键的是将“一种卡牌的定义”和“一张实际的卡牌”分开。B 负责生产内容数据，A 负责解释和执行内容，不能每增加一张普通攻击卡都去修改执行器。此次先完成这些可以独立测试的部分，再在 P1 后半阶段接入出牌命令、终局控制和完整出牌行为。这样既便于理解，也允许 B 提前使用公共数据类型。

## 2. 本阶段的目标与边界

| 子阶段 | 本次交付 | 完成条件 |
|---|---|---|
| P1.1 | CardDefinition、CardForm、TargetRule | 能表达普通/升级卡牌及目标约束 |
| P1.2 | CardInstance、相关 ID、实例表 | 同定义的不同牌可分别追踪 |
| P1.3 | CardPiles、CardPileSystem | 两人牌区独立，单牌转移不丢失身份 |
| P1.4 | EffectSpec 及各类规格 | 数据能够表达已有契约的基础效果与扩展效果 |
| P1.5 | EffectResolver | 普通单目标伤害规格可以生成 DamageAction 并交给 P0 执行器 |
| P1.6—P1.8 | 最小死亡/终局控制、PlayCardAction、出牌测试 | **后续完成** |

当前不实现正式内容注册表 `ContentRegistry`、卡牌实例自动生成、随机洗牌、抽牌、正式费用校验、选择恢复和事件发布。定义了某个类型不意味着该类型已经可以执行。例如 `DrawCardsSpec` 目前只是公共契约的数据，解析器会明确拒绝，绝不会假装抽牌成功。

## 3. 文件与调用关系

```text
Classes/Core/Contracts/ContentTypes.h  静态定义与效果规格（A-B）
Classes/Model/CardInstance.h           战斗内的具体卡牌
Classes/Model/CardPiles.h              一名玩家的五个牌区
Classes/Battle/Systems/CardPileSystem.h/.cpp  受检移牌
Classes/Battle/Systems/EffectResolver.h/.cpp  规格转换为行为
 tests/core/CardFoundationTests.cpp    独立测试
```

新增八个 C++ 文件。修改已有 `Ids.h`、`BattleTypes.h`、`PlayerState.h`、`BattleState.h`、两个子目录 CMakeLists、`TestMain.cpp`，详见第 8 节。无需修改根 CMakeLists、Cocos2d-x、main.cpp 或网络模块。所有新文件采用项目指定的中文块注释，代码采用 Google C++ Style 的两空格缩进等约定，保留契约中的 camelCase 字段名。

## 4. 逐文件说明：卡牌到底是什么？

### 4.1 ContentTypes.h：一本卡牌说明书

以打击为例：B 只需要提供一条定义，定义 ID 为 1，显示名 Strike，普通形态 1 费、选 1 个存活敌人、造成 6 点伤害；升级形态为 9 点伤害。`CardDefinition` 保存两个形态，而不是为每一份打击重新建一份内容数据。`CardForm::effects` 是 vector，允许一张牌表达多个有顺序的效果。注意 `TargetRule` 约束出牌选择的目标，`TargetBinding` 描述某一效果实际取哪组目标。举例：一张牌选中敌人并攻击它，随后给自己格挡，两个效果的 binding 不同，出牌目标规则仍是选一个敌人。

`PrimitiveEffect` 是内层 variant，表示基础效果的一种，例如 `DealDamageSpec`、`DrawCardsSpec`。`EffectSpec` 是外层 variant，可以是带目标来源的基础效果，或者自定义规则。使用嵌套 variant 是为了保留设计文档已有的契约；不需要把所有数据写成字符串或大段 if 比较卡名。以后 B 组合已有规格即可新增普通卡牌；A 增加一种新的规则行为后再扩充解析能力。

```cpp
CardDefinition strike;
strike.id = CardDefinitionId{1};
strike.displayName = "Strike";
strike.base.energyCost = 1;
strike.base.playTargets = {TargetDomain::LivingEnemies, 1, 1};
strike.base.effects.push_back(PrimitiveEffectSpec{
    TargetBinding::CommandTargets, DealDamageSpec{6}});
```

这是 C++17 写法：先创建结构体，再使用点运算符给字段赋值；花括号按成员声明顺序进行聚合初始化。没有使用 C++20 的指定初始化器。`std::optional<CardForm>` 意味着定义可以没有升级形态；后续出牌必须先检查实例是否升级，再确认定义确实提供升级形态。

### 4.2 CardInstance.h：为什么牌需要另一个 ID？

假设玩家 A 的手牌中有两张打击，一张升级、一张未升级，B 也有一张打击。它们共用 CardDefinitionId{1}，但分别拥有 CardInstanceId{11}、{12}、{21}。如果仅用定义 ID 表示出牌，根本无法判断 A 打出的是哪一个副本。因此每一份实例保存独立 ID、定义 ID、owner、upgraded。定义属于内容，实例属于当前战斗；牌区只持有实例 ID。移动牌不会复制卡牌、改变归属或改变定义 ID。

本阶段在 `BattleState` 中新增 `std::vector<CardInstance> cardInstances`。线性查找适合当前小型牌组，后续若实测有必要再引入映射。不要同时在实例里保存 zone：否则手牌 vector 和 zone 字段容易互相矛盾。此阶段用牌区作为唯一位置来源。实例表和牌区目前可由测试直接初始化，未来由正式开战逻辑保证完整不变量。

### 4.3 CardPiles.h：五个 vector 的含义

每个 `PlayerState` 持有自己的 `CardPiles` 值对象，因此 A 的手牌变化不会改到 B 的容器。`draw` 末端是堆顶；`hand` 是当前可选手牌；`resolving` 是离开手牌但尚未完成结算的牌；`discard` 是普通弃牌堆；`exhaust` 是消耗堆。每个有效实例只能出现一次。为什么需要 resolving？例如手牌中的抽牌卡先离开手牌，然后触发洗牌。若一开始就放入 discard，它可能被这一次洗牌又洗回手中；这与约定规则冲突。只有效果链完成才普通收尾。

### 4.4 CardPileSystem：从 A 的 hand 移到 A 的 resolving

`Move(state, PlayerId{1}, CardInstanceId{11}, CardZone::Hand, CardZone::Resolving)` 的工作不是单纯 `push_back`。第一步查玩家；第二步根据枚举取得两个真正的 vector 地址；第三步在实例表确认卡牌存在、没有重复 ID、且 owner 相同；第四步检查该实例在所有牌区的出现次数及源区位置；第五步若目标是 hand，则检查当前手牌数量是否已经达到 10。所有检查通过才移动。

使用 `Zone` 函数返回 vector 指针是因为我们想修改玩家原有的容器，而不是返回一个复制品。用 `std::find` 找到的是迭代器，`erase` 接收迭代器来删除指定元素。为什么先 `destination->push_back(card)` 再 `source->erase(position)`？两个容器彼此独立，目标 vector 扩容不会影响源区迭代器；若内存分配失败，源牌仍然存在。成功后身份和实例数量保持不变。这个内部函数不是对外的出牌 API，不验证战斗阶段、费用和目标，也不限制所有游戏规则允许的转移方向；未来业务规则负责调用它。

### 4.5 EffectResolver：数据怎样变成行为？

此前 P0.4 手写 `std::make_unique<DamageAction>(EntityId{101}, EntityId{201}, 6)`。现在我们已有一种数据描述 `DealDamageSpec{6}`。解析器先通过 `std::get_if<PrimitiveEffectSpec>(&effect)` 读取外层 variant，若是自定义效果会返回 nullptr；然后检查 `TargetBinding::CommandTargets` 和目标数量，再用 `std::get_if<DealDamageSpec>(&primitive->effect)` 读取内层伤害参数。它创建 DamageAction，把 unique_ptr 放入 vector，最后将整个 vector 移入返回值。此过程不访问 BattleState，无法判断目标是否存活；那个检查属于出牌入口，不能放在纯规格转换器里。

如果某张牌的第二个规格不支持，解析器返回 `ActionFault{InvalidEffect}`，局部 vector 析构并销毁前面创建的行为；由于没有调用任何 advance，之前的效果也没有生效。该返回不是玩家命令拒绝回执，而是内部解析结果。后续出牌逻辑会在扣费前进行解析校验，执行器负责处理真正的行为故障。

## 5. 完整的本次测试调用过程

假设 A 有两张打击（11、12），B 有一张（21）；A 能量 3；敌人 40 HP、0 格挡。

```text
CardDefinition.base.effects
  -> EffectResolver::Resolve(effects, EntityId{101}, {EntityId{201}})
     -> 读取 DealDamageSpec{6}
     -> make_unique<DamageAction>(101, 201, 6)
     -> 返回 vector<unique_ptr<GameAction>>（此时敌人仍为 40 HP）
  -> 测试专用 EffectChainProbe 接管该 vector
  -> ActionExecutor::begin(probe)
  -> ActionExecutor::runUntilBlocked()
     -> probe.advance(context, input)
     -> context.scheduleFollowUp(move(action))
     -> 执行器将后续行为入队并取出
     -> DamageAction::advance(context, input)
     -> DamageResolver::Resolve(state, request)
     -> 敌人 HP 40 → 34
     -> StepCompleted
  -> 执行器完成后返回 Idle
```

`EffectChainProbe` 是测试替身，不是正式 `PlayCardAction`。该测试没有扣除能量，也没有移牌，独立的牌区测试验证 hand → resolving → discard。注意区分两条测试链；不能把它们宣称为已完成的真实出牌操作。升级测试再解析升级效果使敌人 HP 34 → 25。

## 6. C++ 学习重点

| 特性 | 本阶段使用原因 |
|---|---|
| `enum class` 固定底层类型 | 避免 CardInstanceId 与 CardDefinitionId 混用 |
| 组合与值类型 | PlayerState 直接拥有五个牌区；复制状态时容器也复制 |
| `std::optional` | 表示可能没有升级形态 |
| `std::variant`、`std::get_if` | 区分效果类型与解析结果，类型不匹配返回 nullptr |
| `std::vector`、迭代器 | 保存有顺序的 ID 与效果列表，支持查找、追加、删除 |
| 指针和引用 | 访问原来的容器与战斗，不复制整个状态 |
| `unique_ptr`、`std::move` | 解析器、调用方、执行器依次移交行为所有权 |
| 匿名命名空间 | `Zone` 等助手只在本 cpp 内可见，不对其他模块公开 |

## 7. 测试与验收

参考工程使用 P0.3 详细注释 ZIP、P0.4 ZIP 中的真实源代码与测试，按聊天中已确认的 P0.2 类型和接口重建模型。Linux GCC 14.2，C++17，开启 `-Wall -Wextra -Wpedantic -Werror` 以及 UndefinedBehaviorSanitizer。并非用户 Windows 仓库的实际构建。CTest 1/1 通过，原 P0.3/P0.4 共 36 项、新增 17 项，共 53 项 PASS。P0.1/P0.2 原始测试文件未用于此次参考验证，因此本地若保留全部 46 项旧检查，预期共 63 项（以实际日志为准）。

新增测试逐项说明：

| 检查 | 为什么验证 |
|---|---|
| 定义和可选升级 | 明确普通/升级数据分别存储 |
| 同定义不同实例 | 同名牌仍能被独立追踪 |
| hand → resolving | 出牌区独立，队友不受影响 |
| resolving → discard | 实例不丢失，owner 不变 |
| 跨玩家移动拒绝 | 不得使用队友牌 |
| 源区错误 | 已离手的牌不能重复从手牌移出 |
| 未知卡牌 | 不能移动不存在的实例 |
| 未知玩家 | 防止访问空指针 |
| 同区移动 | 避免无意义的重复转移 |
| 重复归属 | 即使同一 ID 被写到队友牌区也能检测 |
| 手牌满 | 目标手牌不变，原抽牌堆不丢牌 |
| 解析不扣血 | 创建动作与执行动作是不同阶段 |
| 执行 6 点伤害 | 验证 P0—P1 接口协作 |
| 升级 9 点伤害 | 解析实际读取不同的规格 |
| 缺少目标 | 无法创建普通单目标攻击 |
| 不支持规格 | 不会悄悄忽略尚未实现的效果 |
| 后一个规格负数 | 不会提前执行已解析的前一个效果 |

## 8. 本地集成操作（重要）

ZIP 只含新增文件和本日志，不包含覆盖已有公共头文件的版本。因为 develop 已合并其他成员成果，先检查是否已存在同名类型或文件。若存在，按已约定接口合并，而不是重复定义。以下四个模型修改是必要接入步骤。示例保留现有字段，不删除已有内容。

### 8.1 Classes/Common/Ids.h

在 `cts::battle` 命名空间内增加缺少的类型（已有则不重复）。

```cpp
/***************************************************************************
  类型名称：CardInstanceId
  功    能：唯一标识本场战斗中的一份具体卡牌。
  说    明：牌区、出牌命令和实例表使用该 ID，而不是定义 ID。
 ***************************************************************************/
enum class CardInstanceId : std::uint64_t {};

/***************************************************************************
  类型名称：CardDefinitionId
  功    能：标识静态卡牌定义，同种卡的多份实例可共用。
  说    明：由内容模块登记，核心按 ID 获取定义。
 ***************************************************************************/
enum class CardDefinitionId : std::uint32_t {};

/***************************************************************************
  类型名称：StatusTypeId
  功    能：标识状态效果类型，供 ApplyStatusSpec 引用。
  说    明：当前只定义身份，尚不结算状态。
 ***************************************************************************/
enum class StatusTypeId : std::uint32_t {};

/***************************************************************************
  类型名称：ContentRuleId
  功    能：标识内容扩展规则，供 CustomEffectSpec 引用。
  说    明：当前只定义身份，尚不执行扩展规则。
 ***************************************************************************/
enum class ContentRuleId : std::uint32_t {};
```

### 8.2 Classes/Core/Contracts/BattleTypes.h

在命名空间内增加（如已存在则复用）：

```cpp
/***************************************************************************
  类型名称：CardZone
  功    能：标识战斗中的五个牌区。
  说    明：由 CardPileSystem 将枚举映射到对应玩家的容器。
 ***************************************************************************/
enum class CardZone { Draw, Hand, Resolving, Discard, Exhaust };
```

### 8.3 Classes/Model/PlayerState.h

添加头文件 `#include "Model/CardPiles.h"`，在 PlayerState 内加入：

```cpp
// 本玩家独立的五个牌区。只保存卡牌实例 ID，不复制静态卡牌定义。
CardPiles piles;
```

建议将新增成员放在原有数据成员之后，避免影响原先的聚合初始化顺序。

### 8.4 Classes/Model/BattleState.h

添加头文件 `#include "Model/CardInstance.h"`，在 BattleState 中加入：

```cpp
// 当前战斗的卡牌实例表，统一持有两名玩家的所有战斗卡牌。
// 玩家各牌区通过实例 ID 引用这里的对象。
std::vector<CardInstance> cardInstances;
```

保留原来的查找函数和其它成员；本次不要求修改 BattleState.cpp。

### 8.5 Classes/Core/CMakeLists.txt

在已有 `cts_core` 目标创建之后增加：

```cmake
# P1.1—P1.5：编译卡牌基础模型、受检移牌及效果解析。
target_sources(cts_core PRIVATE
    Contracts/ContentTypes.h
    ../Model/CardInstance.h
    ../Model/CardPiles.h
    ../Battle/Systems/CardPileSystem.h
    ../Battle/Systems/CardPileSystem.cpp
    ../Battle/Systems/EffectResolver.h
    ../Battle/Systems/EffectResolver.cpp
)
```

保留 P0 源文件及 /utf-8 选项。所有新增文件均为 UTF-8。

### 8.6 tests/core/CMakeLists.txt 与 TestMain.cpp

```cmake
# P1：将卡牌基础测试编入已有控制台测试程序。
target_sources(cts_core_tests PRIVATE CardFoundationTests.cpp)
```

在 TestMain.cpp 原有 `namespace cts::test` 中追加声明：

```cpp
/***************************************************************************
  函数名称：runCardFoundationTests
  功    能：执行 P1 前半阶段的卡牌、牌区和效果解析检查。
  输入参数：无。
  返 回 值：全部通过为 true，否则为 false。
  说    明：由 main 调用，与已有 P0 测试一起汇总。
 ***************************************************************************/
bool runCardFoundationTests();
```

在 main 的最终 return 之前新增：

```cpp
const bool card_foundation_passed = cts::test::runCardFoundationTests();
```

将 `card_foundation_passed` 加入原有返回值的逻辑与条件，保持每组测试独立调用，不能因前一项失败而短路跳过其他组。无需增加第二个 main。

已有文件的块注释可增量更新，但不为注释调整破坏现有签名。CMake 使用 `#` 注释或 `#[[ ... ]]` 块注释，不要把 C++ 的 `/* ... */` 放入 CMake 文件。

## 9. Git、构建与验收

继续使用团队约定的长期 `feature/a-core` 分支。P0 合并完成后，先同步公共代码：

```powershell
git status -sb
git switch feature/a-core
git fetch origin
git merge --no-edit origin/develop
git status -sb
```

以上命令假设工作区干净且长期分支存在。如果远程 feature 分支另有更新，先同步自身远程分支；若出现冲突，先解决后再开发。不要强推或重置公共历史。

复制新增文件、完成第 8 节后：

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_core_tests
ctest --test-dir build/core-vs2026 -C Debug -V
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
```

记录本地真实结果，不用参考测试替代 Windows 验收。检查 diff 后只暂存相关文件：

```powershell
git add Classes/Common/Ids.h Classes/Core/Contracts/ContentTypes.h Classes/Core/Contracts/BattleTypes.h Classes/Model/CardInstance.h Classes/Model/CardPiles.h Classes/Model/PlayerState.h Classes/Model/BattleState.h Classes/Battle/Systems/CardPileSystem.h Classes/Battle/Systems/CardPileSystem.cpp Classes/Battle/Systems/EffectResolver.h Classes/Battle/Systems/EffectResolver.cpp Classes/Core/CMakeLists.txt tests/core/CardFoundationTests.cpp tests/core/CMakeLists.txt tests/core/TestMain.cpp docs/development/core-p1-foundation-log.md
git diff --cached --stat
git diff --cached
git commit -m "feat(core): introduce card models and effect resolution"
git push
```

如果 B 需要立即开始使用 `ContentTypes.h`，在本次验收后可以对 develop 提交阶段性 PR；继续使用长期分支，不删除，不必等 P1 全部完成才同步契约。

## 10. 后续 P1.6—P1.8

下一阶段首先补终局与死亡：每次可致终局的伤害后检查是否应停止剩余普通效果；区分正常完成、技术故障与终局，不将死亡伪装成内部故障。死亡者牌区清理、胜利复活等完整处理仍需按入场基准设计。接着实现出牌入口检查（当前阶段、玩家存活、未 Ready、牌属于自己且在手中、能量、合法目标、内容定义及效果解析），合法才创建 `PlayCardAction`。行为扣费、移入 resolving，登记已解析的伤害行为及最终收尾动作；执行器确保派生效果完成才进入弃牌或消耗区。终局中止时不得继续普通效果或伪造 CardResolved。最终测试应包括普通、升级、无效目标、能量不足、错席位、重复出牌、击杀与取消后续效果；本次未实现这些，也不能将当前测试当作完整 P1 验收。

此次依据项目的 core-api.md、action-system.md、card-pile-rules.md 进行独立实现，未复制商业游戏或其他项目的代码。新增内部 CardPileSystem 接口、实例表字段 cardInstances、牌区字段 piles 与单目标解析限制是本次的具体实现决定；若团队已有不同内部命名，先按实际仓库和公共契约协调。Git 提交号与 PR 状态待实际提交后填写。
