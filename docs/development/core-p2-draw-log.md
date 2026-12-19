# P2 开发日志：抽牌、洗牌与牌组循环

> 本阶段提供可接入 P1 的增量代码。实际仓库的 `feature/a-core` 与 `develop` 读取均返回 404，当前环境未取得上一阶段 ZIP 的原始字节，因此不能声称已经在真实 P1 工程中编译或回归测试。本次使用聊天中交付的 P1 接口和项目设计文档，重建独立的参考依赖，运行新增规则与行为测试；另提供必须在真实项目中运行的 3 项出牌集成测试。不要把参考工程中的替身文件复制到正式仓库。

## 1. 为什么现在需要 P2？

P0 解决了核心能否独立构建、如何表示战斗、怎样调度行为，以及如何造成伤害。P1 将静态卡牌定义、实际卡牌实例、牌区和出牌串联起来。现在玩家已经可以打出手里的牌，扣掉能量，产生伤害，再把牌放进弃牌堆。然而如果每打一张牌就少一张手牌，没有办法补充手牌或重新利用弃牌堆，玩家很快就会无牌可打。

P2 解决的是牌组循环：抽牌堆 → 手牌 → 结算区 → 弃牌堆 → 洗回抽牌堆。它不仅是几个 vector 的增删操作，更重要的是：何时才允许洗牌？抽牌途中触发了洗牌，原来的请求还剩多少张？怎样保证抽牌行为的所有派生步骤先于下一项卡牌效果或普通出牌收尾完成？

P2 沿用 P0.3 的同步行为框架，不另写调度器，也不把完整抽洗过程塞进 `PlayCardAction`。将规则判断和行为对象拆开，正是前几个阶段建立架构的意义。

## 2. 规则来源及实现范围

依据 `card-pile-rules.md` 第 2、3、5 节、`action-flow.md` 第 2 节、`action-system.md` 第 3 节及 `core-api.md` 第 5 节：抽牌堆的末端为堆顶；各玩家独立牌区；手牌最多 10 张；有未满足需求且还有空间、抽牌堆为空、弃牌堆非空时才洗牌；结算区和消耗堆不参加普通洗牌；洗牌完成后继续剩余数量；房主按稳定席位维护独立随机流。

| 子阶段 | 本次实现 | 主要成果 |
|---|---|---|
| P2.1 | 抽牌规则 | DrawSystem::Inspect、DrawOne |
| P2.2 | 抽牌行为 | DrawCardsAction，保存施放者与剩余数量 |
| P2.3 | 洗牌行为 | ReshuffleAction、DrawSystem::Reshuffle、每席位 RNG |
| P2.4 | 依赖续接 | 洗牌→剩余请求；抽一张→剩余减一 |
| P2.5 | 容量控制 | 共用 CardPiles::kMaxHandSize = 10 |
| P2.6 | 数据驱动接入 | EffectResolver 支持 Actor + DrawCardsSpec |
| P2.7 | 测试 | 22 项参考运行检查 + 3 项实际项目集成检查 |

本次实现普通抽洗及其出牌接入，不实现开战自动从永久牌组构建实例、初始洗牌、角色常规抽牌数配置、回合结束批量弃置、保留、事件发布、敌人随机决策流。随机流初始化接口已经提供，未来 `BattleSystem::start` 必须在初始洗牌之前按实际战斗种子调用；本阶段测试手动构造状态并调用。`CardDrawnEvent`、`PileReshuffledEvent` 仍未实现，不能声称已有事件序列或快照同步；当前验证的是行为顺序和数据变化。后续事件接入点分别在成功 DrawOne 后、Reshuffle 成功后，不能在零抽、满手或无牌时虚报事件。

## 3. 文件与依赖关系

```text
Classes/
├── Model/
│   ├── CardPiles.h                  手动补充共用上限
│   └── PlayerState.h                手动补充洗牌随机引擎
└── Battle/
    ├── Actions/
    │   ├── DrawCardsAction.h        新增
    │   ├── DrawCardsAction.cpp      新增
    │   ├── ReshuffleAction.h        新增
    │   └── ReshuffleAction.cpp      新增
    └── Systems/
        ├── DrawSystem.h             新增
        ├── DrawSystem.cpp           新增
        ├── CardPileSystem.cpp       手动统一手牌上限
        ├── EffectResolver.h         可选更新说明注释
        └── EffectResolver.cpp       ZIP 含基于 P1 的替换参考版本

tests/core/
├── DrawTests.cpp                    新增，规则、行为与依赖测试
├── DrawPlayTests.cpp                新增，真实 P1 出牌入口测试
├── CMakeLists.txt                   手动注册测试
└── TestMain.cpp                     手动调用测试
Classes/Core/CMakeLists.txt          手动注册 Core 新源文件
```

ZIP 包含 8 个新增 C++ 文件、1 个修改参考文件、此日志。不直接覆盖公共模型和 CMakeLists。所有正式新增文件采用项目中文块注释，文件头说明用途与调用关系；类、枚举、函数采用结构化说明，关键成员和实现采用行注释。C++17，尽量沿用 Google C++ Style（保留已有字段命名）。

调用关系如下：

```text
PlayCardSystem::TryPlay
    ├─ EffectResolver::Resolve
    │     └─ 创建 DrawCardsAction(actor, count)
    └─ ActionExecutor::begin/runUntilBlocked
          └─ PlayCardAction::advance
               ├─ Hand → Resolving、扣费
               ├─ DrawCardsAction::advance
               │    ├─ DrawSystem::Inspect
               │    ├─ DrawSystem::DrawOne → CardPileSystem::Move
               │    └─ scheduleFollowUp（依赖计划）
               │          ├─ ReshuffleAction::advance → DrawSystem::Reshuffle
               │          └─ DrawCardsAction（剩余请求）
               └─ FinishPlayCardAction
                    └─ Resolving → Discard / Exhaust
```

这里没有新的每帧循环，也没有线程或回调。所有动作由现有执行器按规则同步推进；外层未来仍由房主负责接收命令。

## 4. P2.1：DrawSystem 为什么要拆成 Inspect、DrawOne、Reshuffle？

`DrawSystem` 是规则层，无需长期持有任何成员数据。它通过引用读取或修改权威 `BattleState`。行为对象则负责何时执行，以及下一步的依赖顺序。把“判断”和“实际变更”区分开后，可以保证满手、零请求等情况下绝不提前洗牌。

`Inspect(state, player, remaining)` 的四种结果：

| 结果 | 意义 | 下一步 |
|---|---|---|
| Stop | 请求完成、终局、玩家死亡、手牌满或两个可抽堆均空 | 正常完成 |
| DrawOne | 抽牌堆有可取的堆顶且有空间 | 抽一张 |
| Reshuffle | 有需求、有空间、抽牌堆空、弃牌堆非空 | 洗牌后继续 |
| Fault | 未知玩家或手牌已非法超过上限 | 内部故障 |

判断顺序十分重要：先检查剩余数量和战斗是否关闭，再检查玩家存在与存活，然后检查手牌容量，最后看两个牌堆。如果先看抽牌堆是否为空并洗牌，再判断手牌是否满，那么即使最后一张都不抽，仍会错误地消耗随机数并改变牌堆顺序。

`DrawOne` 再确认决策为 DrawOne，取得 `piles.draw.back()`，随后交给已有的 `CardPileSystem::Move(state, player, id, CardZone::Draw, CardZone::Hand)`。因此抽牌不会创建新卡牌，不复制定义，不修改升级状态，也不会改变所属玩家；它只是把一个实例 ID 从一个 vector 移到另一个 vector。Move 对未知实例、重复归属和手牌上限的原有保护继续生效。移动失败是核心内部数据错误，不是玩家正常命令拒绝。

### 为什么抽牌堆的 back() 是堆顶？

如果牌堆是 `[a,b,c]`，抽一张就取 c，再抽 b。vector 末端删除高效；不用让后面元素全部向前挪动。已有 CardPileSystem 为了统一受检移牌，通过 find 与 erase 移除 ID；对于堆顶，erase 不会移动其他元素。查找仍是线性的，这符合当前小规模课程项目，不需要急着引入复杂索引。

## 5. P2.2 与 P2.4：DrawCardsAction 怎样在洗牌后继续？

在 P1 的 EffectResolver 中，来源使用 EntityId；而牌区系统以 PlayerId 标识拥有者。为保持已有 Resolve 签名不变，`DrawCardsAction` 保存 `EntityId actor_` 和 `std::uint32_t remaining_`。每次推进重新查找 actor 对应的 PlayerState，再取得其 PlayerId。不要保存玩家指针跨行为使用：以后容器变化、死亡或重新开战时，旧指针可能失效。一个敌人不是玩家，没有普通玩家牌区；非玩家 actor 被当成内部错误，当前仅支持角色的普通抽牌。

假设需要抽 3 张：

```cpp
switch (DrawSystem::Inspect(state, player, remaining_)) {
  case DrawStep::Stop:
    return StepCompleted{};
  case DrawStep::Fault:
    return ActionFault{ActionFaultCode::StateInvariant};
  case DrawStep::DrawOne:
    if (remaining_ > 1) {
      context.scheduleFollowUp(std::make_unique<DrawCardsAction>(
          actor_, remaining_ - 1));
    }
    if (!DrawSystem::DrawOne(state, player)) {
      return ActionFault{ActionFaultCode::StateInvariant};
    }
    return StepCompleted{};
  case DrawStep::Reshuffle:
    context.scheduleFollowUp(std::make_unique<ReshuffleAction>(player));
    context.scheduleFollowUp(
        std::make_unique<DrawCardsAction>(actor_, remaining_));
    return StepCompleted{};
}
```

这里有两类续接。第一，已经抽到一张，剩余数量应该减一，所以登记 `DrawCardsAction(actor, remaining-1)`。为了避免分配后续行为失败时当前抽牌已发生，代码先登记、后移牌；登记到的是本次 advance 的局部计划，并不会立刻执行。若移牌失败，执行器将丢弃局部计划，停止链。第二，如果只是洗牌，没有实际抽到牌，剩余数量就不能减少。于是登记两个兄弟步骤：ReshuffleAction，再 DrawCardsAction(actor, remaining)。

最容易误解的是：这不是在 `advance()` 中递归调用自己的 `advance()`，也不是把同一个对象重新塞回队列。当前行为完成后释放；后续是新对象，保存“尚需处理几张”的值数据。执行器通过计划栈展开，直到没有后续动作。每次处理至多一张牌，因此未来每张抽牌可挂接自己的派生效果；本次尚未实现触发系统。若将来加入触发，必须先登记本次抽牌触发，再登记剩余请求，保证时序。

为什么不会一直洗牌？只有实际存在可洗的牌时才安排洗牌；洗牌成功会把非空弃牌堆搬到空抽牌堆，因此下一步至少可以抽一张或按规则停止。每次抽牌减少剩余数量并占一个手牌位置。当前无抽牌触发，手牌最多 10 张，即使 count 为 uint32 最大值也不会产生数十亿步。执行器原有步数限制仍是最终保险。

## 6. P2.3：ReshuffleAction 与随机流

`ReshuffleAction` 只负责一次洗牌。它不需要知道原来要抽 3 张还是 1 张；数量由后续 DrawCardsAction 保存。`advance` 调用 DrawSystem::Reshuffle，正常跳过和成功都返回 StepCompleted，数据不变量故障才返回 ActionFault。终局、死亡和满手时不执行洗牌。如果一个内部洗牌行为在抽牌堆仍非空时被错误执行，返回 Fault，不把原抽牌堆覆盖。

### 6.1 为什么需要对整堆牌预检查？

如果把弃牌堆的牌逐张移入抽牌堆，前 3 张可能成功，最后 1 张却是队友的牌或重复 ID。此时已经留下半套洗牌结果，且可能错误地改变随机状态。现在先检查待洗的每张牌：实例表存在且唯一，owner 是本人，在所有玩家五个牌区中恰好出现一次。全部验证通过后才执行：

```cpp
owner->piles.draw.swap(owner->piles.discard);
Shuffle(owner->piles.draw, owner->shuffleRandom);
```

由于前提是 draw 为空，swap 后弃牌堆自然为空，全部弃牌都转到 draw。vector::swap 交换容器所持内容，不需要逐个复制卡牌。手牌、结算区、消耗堆及队友牌区不参与这一操作。批量预检查与 CardPileSystem 的单牌检查存在少量重复，是当前为保证整堆验证而做的取舍；以后可抽出共用牌区不变量检查，不需要现在重构所有移牌接口。

### 6.2 随机数保存在哪？

新增 `PlayerState::shuffleRandom`，类型为 `std::mt19937_64`。随机数生成器实际上是一个有内部状态的对象；每次调用 `engine()`，状态推进，再生成下一个值。

如果所有玩家都共用一个全局生成器，那么 A 多洗一次牌就会消耗 B 将来要用的随机数。于是同样的 B 牌组可能因为 A 的行为变得不同，诊断和重现困难。项目设计已经要求每位玩家独立随机流，所以本阶段把引擎保存在每位 PlayerState 中（它们都由 BattleState 拥有）。选择 mt19937_64 是本次实现决策，而非公共契约要求；其状态约数 KB，当前两人规模无需优化。将来敌人随机决策需要独立引擎，不能从任意玩家的 shuffleRandom 取值。

`SeedShuffleRandom(player, seed, seat)` 将战斗种子的低 32 位、高 32 位、稳定席位编号及洗牌领域标签交给 `std::seed_seq`，然后初始化随机引擎。注意 seat 使用开场固定席位 0、1，而非随意的 UI 顺序或当前存活人数。只在开战时初始化一次。**不要每次洗牌重新 seed！** 否则每次相同长度的牌堆会重复同一种排列。默认构造的引擎有固定默认状态，尚未接入正式开场时必须像测试一样显式调用 SeedShuffleRandom；不能把默认状态当成两席位已正确派生的随机流。

### 6.3 Fisher–Yates 洗牌是什么？

对于 `cards=[a,b,c,d]`，先从 0 到 3 随机选一个位置，与 d 所在最后位置交换；再从 0 到 2 选一个位置，与倒数第二个位置交换；再处理剩下两个位置。每个位置确定一次，时间复杂度 O(n)，额外空间 O(1)。在每次选择均匀的前提下，每种排列概率相同。0 或 1 张牌无需交换，因此无需消耗随机数；单张弃牌仍然会实际转移到 draw，只是不需要随机选择。

这里不直接用 `std::shuffle`，因为虽然它也能正确洗牌，但不同标准库可以选用不同的随机数映射算法。为了让固定初始种子和相同输入更容易在不同编译环境下复现，我们显式实现 Fisher–Yates 与无偏整数索引。`engine()` 输出均匀的 64 位伪随机数，若直接 `value % count`，当 2^64 不是 count 的倍数时，一些结果会比另一些多出现一次。`threshold = (uint64_t{0} - bound) % bound` 利用无符号整数的模 2^64 运算计算 2^64 对 bound 的余数；拒绝小于 threshold 的值后，剩余值数量恰好为 bound 的整数倍，再取模。实际只会在 count >= 2 时调用。此算法为独立实现，未复制游戏源码。不同平台结果一致仍需后续 MSVC/GCC 的交叉验证；当前只验证 GCC 同环境的可复现性。

## 7. P2.5：统一手牌上限

`CardPileSystem` 中原先的局部常量 10 应替换为 `CardPiles::kMaxHandSize`。DrawSystem 使用同一个值，避免未来两套系统对上限的理解不同。例如 DrawSystem 认为能抽第 11 张，Move 又拒绝，就会把正常的满手情况错误地报告成故障。

`static constexpr` 定义在 CardPiles 中不占用每个牌区对象的实例空间，仍可像静态成员那样 `CardPiles::kMaxHandSize` 访问。与成员 vector 的顺序无关，不改变聚合初始化的非静态字段顺序。手牌已经等于 10 时是正常停止；如果出现超过 10 的手牌，是内部不变量损坏，不主动丢弃牌来“修复”。

## 8. P2.6：让 B 通过数据定义抽牌卡

普通抽牌牌的样例（仅测试，不加入正式 B 的卡库）：

```cpp
CardDefinition card;
card.id = CardDefinitionId{1};
card.base.energyCost = 1;
card.base.playTargets = {TargetDomain::None, 0, 0};
card.base.effects.push_back(PrimitiveEffectSpec{
    TargetBinding::Actor, DrawCardsSpec{3}});
```

`TargetDomain::None` 说明打出它时不需要选目标。`TargetBinding::Actor` 说明抽牌效果作用于施放者。这两件事仍不同。如果一张牌先攻击敌人再自己抽牌，出牌目标规则是 LivingEnemies,1,1，伤害规格绑定 CommandTargets，抽牌规格绑定 Actor；解析器不能因 command_targets 非空而拒绝 Actor 抽牌。

EffectResolver 只新增 DrawCardsSpec 的类型分派，仍保留 P1 的攻击和烧血分支。抽牌绑定非 Actor 时明确拒绝（目前不支持为队友抽牌的规格），抽 0 是合法空操作。DrawCardsSpec 的 count 已为无符号类型，外部配置读取时必须在转换之前校验负数；不能把 -1 转成一个很大的无符号数再假装内容合法。当前没有正式配置加载器，运行时以容量限制保证推进有限。解析整张牌仍发生在扣费前，不修改牌区或随机状态。

## 9. 完整执行推演：为什么会先洗再抽，而不是先弃置当前牌？

严格复现 `action-flow.md` 中的案例。玩家 A 出牌前有 9 张手牌（含这张抽牌卡），draw 1 张、discard 4 张；使用 1 费抽 3 张的牌。B 的状态独立。

| 步骤 | A 能量 | Hand | Resolving | Draw | Discard | 尚需抽 |
|---|---:|---:|---:|---:|---:|---:|
| 开始 | 3 | 9 | 0 | 1 | 4 | — |
| PlayCardAction | 2 | 8 | 1 | 1 | 4 | 3 |
| DrawCardsAction(3) 抽一张 | 2 | 9 | 1 | 0 | 4 | 2 |
| DrawCardsAction(2) 登记洗牌和续接 | 2 | 9 | 1 | 0 | 4 | 2 |
| ReshuffleAction | 2 | 9 | 1 | 4 | 0 | 2 |
| DrawCardsAction(2) 抽一张 | 2 | 10 | 1 | 3 | 0 | 1 |
| DrawCardsAction(1) 检查满手 | 2 | 10 | 1 | 3 | 0 | 结束 |
| FinishPlayCardAction | 2 | 10 | 0 | 3 | 1 | — |

最后 discard 里的 1 张就是刚使用的牌。这张牌没有参加洗牌。如果它在根行为开始时就进入弃牌堆，本次洗牌就会把它也洗回去，甚至有可能抽到自己。这就是 Resolving 的意义。抽牌的所有后续步骤都应先于 FinishPlayCardAction。注意 P2 目前不发布事件，下图的顺序是实际执行过程，不是已实现的 BattleEvent 输出。

```text
PlayCardAction
├─ DrawCardsAction(3) [抽一张]
│  └─ DrawCardsAction(2) [需要洗牌]
│     ├─ ReshuffleAction
│     └─ DrawCardsAction(2) [抽一张]
│        └─ DrawCardsAction(1) [满手，结束]
└─ FinishPlayCardAction
```

如果仅用全局 FIFO 并把新动作都直接追加到队尾，根行为的 FinishPlayCardAction 可能先于洗牌或续接执行。之前 P0.3 的计划栈就是为了避免这个问题：当前父步骤的孩子及其派生全部完成，才将下一个兄弟步骤放进可执行 FIFO。P2 不修改 ActionExecutor，只是首次大量使用其已有能力。

## 10. 本阶段需要理解的 C++ 和算法知识

| 知识点 | 项目中的用途 |
|---|---|
| `vector::back()`、`swap()` | 堆顶读取、整堆交换 |
| 引用与 const | Inspect 只读，DrawOne/Reshuffle 修改原状态 |
| `enum class` 与 switch | 用明确的决策结果替代散落在行为中的规则判断 |
| `unique_ptr`、`make_unique` | 创建后续动作并转移所有权，不直接执行子行为 |
| `std::mt19937_64`、`std::seed_seq` | 保存和派生每席位确定性随机流 |
| Fisher–Yates 与拒绝采样 | 均匀随机排列及索引选择 |
| `std::count`、线性遍历 | 预检查整堆的 ID 与唯一归属 |
| 指向成员的指针 `CardPiles::*` | 仅测试辅助函数 AddCards 使用，选择任意 vector 成员而不复制构造代码 |

## 11. 测试与实际验证结果

GCC 14.2.0、CMake 3.31.6、C++17、严格警告 `-Wall -Wextra -Wpedantic -Werror` 和 UndefinedBehaviorSanitizer。当前真实仓库读取失败，因此参考工程重建了模型、内容接口、CardPileSystem、BattleLifecycle 及符合文档依赖顺序的 ActionExecutor 测试替身；DamageAction 是仅供解析器链接的占位（不测试伤害）。真实新增 P2 源文件与 DrawTests.cpp 在参考工程中编译并运行，CTest 1/1 通过，22 项 PASS。另有真实出牌测试 DrawPlayTests.cpp 基于已知 P1 接口完成语法检查，但未链接实际 PlayCardSystem、未运行，必须由用户本地执行。

| 参考测试 | 目的 |
|---|---|
| 堆顶正常抽牌 | 顺序为 back，随机流不变 |
| 恰好抽最后一张 | 不提前洗牌 |
| 零张请求 | 牌区和 RNG 不变 |
| 满手请求 | 不移牌、不洗牌、不消费 RNG |
| 单张弃牌与部分满足 | 洗入并抽出唯一合法牌，排除其他区域 |
| 单张洗牌 RNG | 不做无意义随机选择 |
| 无可抽牌 | 正常结束，不从消耗/结算区抽 |
| 跨洗牌边界 | 只继续剩余两张，不重抽三张 |
| 同种子同输入 | 牌堆顺序和 RNG 状态可复现 |
| 第十张填满 | 手牌满后弃牌堆保持原样 |
| 抽牌规格解析 | 生成动作不提前改变状态 |
| 子链与收尾顺序 | 洗牌和剩余抽牌完成才执行收尾探针 |
| 队友隔离 | 对方牌区和 RNG 完全不变 |
| 三次洗牌循环 | 所有实例始终守恒 |
| A 洗牌次数不同 | B 的抽牌顺序和 RNG 状态仍一致 |
| 不同席位派生 | 初始引擎状态不同 |
| 玩家已死 | 普通抽牌跳过 |
| VictorySettlement | 终局锁定时不抽、不洗 |
| 弃牌归属损坏 | 批量预检查失败，牌区和 RNG 不变 |
| 抽牌实例未知 | Move 失败，停止剩余请求 |
| 极大请求数 | 受手牌容量限制，不进行无穷推进 |
| 非 Actor 抽牌 | 解析明确拒绝 |

实际仓库额外 3 项集成测试：真实 PlayCardSystem 的 9 手牌案例，攻击+抽牌+消耗组合，击杀最后敌人后取消后续抽牌且 RNG 保持原样。若此前本地已有 P0—P1 的 92 项检查全部通过，并且新增 25 项全部通过，则预期本地累计 117 次 PASS；这是预期而非当前实测。若本地已有其他组员新增测试或修改过测试数量，以实际输出为准。

## 12. 本地接入：依次修改这些文件

继续使用 `feature/a-core`，本阶段依赖已接入 P1.1—P1.8。先提交或妥善暂存当前修改，在工作区干净时同步 develop：

```powershell
git switch feature/a-core
git status -sb
git fetch origin
git merge --no-edit origin/develop
```

如果当前 P1 尚未验收，不要跳过：先在原代码上运行 Core 测试，确认基线，再应用本补丁。ZIP 中 8 个新增文件按原目录复制。EffectResolver.cpp 是根据上一批交付版本重写的参考替换文件，如果本地已有新增效果，只合并下面的 include 和分支，不覆盖其他逻辑。不要将单独提供的参考工程 ZIP 覆盖到正式项目。

### 12.1 Classes/Model/CardPiles.h

添加标准头文件 `#include <cstddef>`。在已有 CardPiles 内新增静态常量，不修改五个 vector：

```cpp
// 所有普通抽牌及手牌转移共用的每玩家容量上限。
static constexpr std::size_t kMaxHandSize = 10;
```

### 12.2 Classes/Model/PlayerState.h

添加 `#include <random>`，在已有非静态数据成员最后追加：

```cpp
// 本玩家独立的洗牌随机引擎，只在开战时按战斗种子和席位初始化。
// 由 DrawSystem 推进；不与队友或敌人的随机决策共享。
std::mt19937_64 shuffleRandom{};
```

不删除已有字段，也不改变其初始化顺序。未来正式战斗开场需要对每席位调用（seat 为固定开场索引）：

```cpp
DrawSystem::SeedShuffleRandom(state.players[seat], battle_seed,
                              static_cast<std::uint32_t>(seat));
```

这段是将来开场接入示例，不要求现在创建完整 BattleSystem。当前测试已有此调用。

### 12.3 Classes/Battle/Systems/CardPileSystem.cpp

找到之前的局部常量 `constexpr std::size_t kMaxHandSize = 10;`，删除该局部常量，并把手牌容量条件替换为：

```cpp
if (to == CardZone::Hand &&
    destination->size() >= CardPiles::kMaxHandSize) {
  return CardMoveResult::HandFull;
}
```

其余 ID 校验与移动顺序保持不变。

### 12.4 EffectResolver.cpp / EffectResolver.h

若本地文件与 P1 交付版本一致，可使用 ZIP 的参考替换文件；若已经扩展，在已有 include 处增加：

```cpp
#include "Battle/Actions/DrawCardsAction.h"
```

在基础效果的类型判断链中、最终不支持的 `else` 之前增加：

```cpp
} else if (const auto* draw =
               std::get_if<DrawCardsSpec>(&primitive->effect)) {
  if (primitive->targets != TargetBinding::Actor) {
    return ActionFault{ActionFaultCode::InvalidEffect};
  }
  // 只保存施放者及张数，实际执行时再读取牌堆。
  actions.push_back(std::make_unique<DrawCardsAction>(actor, draw->count));
```

保持现有攻击、烧血及其他已经实现的类型处理。上述片段的首尾花括号应与原判断链配对，完整参考实现可直接查看 ZIP。EffectResolver.h 不改函数签名，只需将旧的支持范围注释更新为“单目标攻击、Actor 烧血及 Actor 普通抽牌”。若 ContentTypes.h 中 DrawCardsSpec 写着“P2 执行”，可更新成“P2 支持 Actor 普通抽牌”。若旧测试用 Actor + DrawCardsSpec 检查不支持效果，应更新为仍未支持的规格，例如 GainBlockSpec。之前 CardFoundationTests 中非 Actor 的 DrawCardsSpec 拒绝测试仍应通过。

### 12.5 Classes/Core/CMakeLists.txt

在已有 cts_core 目标建立后追加（原有源文件保留）：

```cmake
# P2：普通抽牌规则、抽牌行为、洗牌行为。
target_sources(cts_core PRIVATE
    ../Battle/Systems/DrawSystem.h
    ../Battle/Systems/DrawSystem.cpp
    ../Battle/Actions/DrawCardsAction.h
    ../Battle/Actions/DrawCardsAction.cpp
    ../Battle/Actions/ReshuffleAction.h
    ../Battle/Actions/ReshuffleAction.cpp
)
```

EffectResolver 已在 P1 注册，不需重复添加。不修改根 CMakeLists，不改变 Cocos2d-x 或网络的编译依赖。保留 /utf-8。

### 12.6 tests/core/CMakeLists.txt

```cmake
# P2：普通抽洗及实际出牌的集成检查。
target_sources(cts_core_tests PRIVATE
    DrawTests.cpp
    DrawPlayTests.cpp
)
```

### 12.7 tests/core/TestMain.cpp

在已有 `namespace cts::test` 中追加：

```cpp
/***************************************************************************
  函数名称：runDrawTests
  功    能：运行普通抽牌、洗牌和依赖调度测试。
  输入参数：无。
  返 回 值：全部检查通过为 true。
  说    明：由主测试入口调用，定义在 DrawTests.cpp。
 ***************************************************************************/
bool runDrawTests();

/***************************************************************************
  函数名称：runDrawPlayTests
  功    能：运行真实 P1 出牌入口与 P2 的集成测试。
  输入参数：无。
  返 回 值：全部检查通过为 true。
  说    明：由主测试入口调用，定义在 DrawPlayTests.cpp。
 ***************************************************************************/
bool runDrawPlayTests();
```

在原 main 最终返回前独立执行：

```cpp
const bool draw_passed = cts::test::runDrawTests();
const bool draw_play_passed = cts::test::runDrawPlayTests();
```

将两个 bool 加进原来的 `&&` 汇总，保留原有每一组测试的独立调用。不要新增第二个 main 或只运行 P2 而丢弃原回归测试。

### 12.8 构建验收

在仓库根目录运行单行命令，PowerShell 和 CMD 都适用：

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_core_tests
ctest --test-dir build/core-vs2026 -C Debug -V
```

Core 通过后再执行：

```powershell
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
```

之前上传的 Windows 日志显示完整游戏曾因 `winsock.h` 与 `WinSock2.h` 重复声明而构建失败，并伴随 main.cpp 的 C4819 编码警告；当前不确定是否已修复。P2 仅标准库代码，不碰 main、网络或 Cocos2d-x，不能声称解决该既有问题。若游戏仍无法构建，应将 Core 测试与完整游戏问题分开记录，联络相关模块负责人，避免在 P2 修改引擎源码或共享第三方库。正式 PR 前仍应按团队规范完成全游戏构建验收。

### 12.9 提交与合并

```powershell
git status -sb
git diff --stat
git add Classes/Battle/Actions/DrawCardsAction.h Classes/Battle/Actions/DrawCardsAction.cpp Classes/Battle/Actions/ReshuffleAction.h Classes/Battle/Actions/ReshuffleAction.cpp Classes/Battle/Systems/DrawSystem.h Classes/Battle/Systems/DrawSystem.cpp Classes/Battle/Systems/EffectResolver.cpp Classes/Battle/Systems/CardPileSystem.cpp Classes/Model/CardPiles.h Classes/Model/PlayerState.h Classes/Core/CMakeLists.txt tests/core/DrawTests.cpp tests/core/DrawPlayTests.cpp tests/core/CMakeLists.txt tests/core/TestMain.cpp docs/development/core-p2-draw-log.md
git diff --cached --stat
git diff --cached
git commit -m "feat(core): implement draw and deterministic reshuffle"
git push
```

若修改了 EffectResolver.h 或 ContentTypes.h 的说明，也检查后暂存。验收通过再发 PR：base develop，compare feature/a-core；合并后保留长期分支。未实际操作 Git，不虚构提交号与合并状态。

## 13. P2 仍未解决的事情与 P3 衔接

本次提供普通抽牌、按需洗牌、随机隔离、续接和效果接入。没有在真实 P1 上完成回归验收，也没有更改公共网络接口。随机数保存和算法是本次选定的内部实现，正式开场需要从种子和席位初始化并建立初始牌堆；还需要在敌人系统建立独立决策随机流。未来若需要存档重放，应记录引擎状态（或严格重放确定性输入）；不能把随机顺序暴露给客户端。

P3 可以在这些抽牌行为之上设计 TurnManager、EndTurnAction、CancelEndTurnAction、EndPlayerTurnAction、回合末保留/弃牌、轮初准备，以及能量重置和首轮/下一轮抽牌。先建立最小真实回合，再逐渐接入敌人计划、状态与触发、胜利复活和公共命令入口；格挡获得也需补齐才能真正实现基础防御牌。开场建堆、随机流初始化及初始洗牌应该和正式战斗初始化统一实现，而不是让各张卡牌自行创建实例。

P2 的关键理解：**牌堆是状态，DrawSystem 是规则，DrawCardsAction/ReshuffleAction 是一次待执行工作，ActionExecutor 负责依赖与生命周期。** 普通抽牌只有在真正有需求时才改变牌区；在本次抽牌效果的所有后续动作完成前，出牌尚未完成。
