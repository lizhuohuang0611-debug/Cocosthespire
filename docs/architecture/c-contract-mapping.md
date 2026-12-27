# C 侧对接 `cts::battle` 契约的现状与缺口

对应文档：[模块接口契约](module-contracts.md)、[核心 API](core-api.md)。

## 1. 已完成的对接

`develop` 里的接口目前只有文档，没有头文件。为了让 C 的界面能按契约编译，本次提交做了三件事：

| 文件 | 作用 |
| --- | --- |
| `Classes/Common/BattleApi.h` | 按 `core-api.md` 第 1/3/4 节镜像的**客户端子集**（id、快照、命令、事件、`IBattleClient`） |
| `Classes/Mock/MockBattleClient.{h,cpp}` | 原型期 `IBattleClient` 实现：内部仍用旧的 Mock 规则，对外产出 `BattleSnapshot` + `BattleEvent` |
| `Classes/Common/BattleFacadeAdapter.{h,cpp}` | 过渡适配器：`IBattleClient` → 界面现有 `IBattleFacade`，让 `BattleScene` 不改动 |

`BattleScene` 的构造已改为：

```cpp
facade_ = std::make_unique<BattleFacadeAdapter>(std::make_unique<MockBattleClient>(
    session.current_node_type(), session.deck(), session.hp(), session.max_hp()));
```

A 提交正式头文件后：

1. 删除 `Classes/Common/BattleApi.h`，改为 include A 的头文件（`cts::battle` 保持不变）。
2. 新增 `Classes/Battle/LocalBattleClient` 实现 `IBattleClient`，替换 `MockBattleClient`。
3. 删除 `MockBattleClient`、`MockBattleFacade`、`MockContent`。
4. 长期看应删除 `BattleFacadeAdapter` 与 `IBattleFacade`，让 `BattleScene` 直接消费 `BattleSnapshot`。

## 2. 契约 → 界面映射

| 契约字段 | 界面位置 |
| --- | --- |
| `PlayerView.combatant.hp/maxHp/block` | 左下血条、护盾徽章 |
| `PlayerView.energy` | 能量球 |
| `PlayerView.hand[].energyCost` | 卡牌左上费用 |
| `PlayerView.hand[].id` | 出牌命令的 `CardInstanceId`（不再用下标） |
| `PlayerView.piles` | 抽牌堆 / 弃牌堆数字 |
| `PlayerView.ready` | 双人「已结束行动」标记（待实现） |
| `EnemyView.intent.previews[].amount` | 敌人头顶意图数字 |
| `BattleSnapshot.phase` | 手牌可用性、结束回合按钮状态 |
| `BattleSnapshot.pendingChoice` | 选择面板（待实现） |
| `BattleEvent` 序列 | `PresentationQueue`：飘字、抖动、日志、死亡淡出 |
| `BattleSnapshot.outcome` | 胜负结算 |

## 3. 契约缺口（需要 A 确认）

按对界面的影响排序：

1. **缺 `BlockGainedEvent`。** 事件集里没有护盾获得，`DamageAppliedEvent` 只带 `blockAbsorbed`。
   界面无法在护盾增加时播「+N 盾」飘字，目前只能在适配器里比对前后快照的 `block` 做差。
   建议补 `BlockGainedEvent { EntityId target; int32_t amount; }`。
2. **`CardView` 没有名称与描述。** 卡面文本只能靠 `CardDefinitionId` 去查内容层，而
   `CardDefinition` 只有 `displayName`，没有 `description`。建议 A/B 约定一个
   `describeCard(const CardDefinition&)`（或给 `CardDefinition` 加 `description`），
   否则每张卡的文案要 C 自己从 `EffectSpec` 拼，容易出现三处不一致。
3. **`EnemyView` 没有 `EnemyDefinitionId`。** 界面拿不到敌人名字，只能靠实体 id 猜。
   建议 `CombatantView` 增加可选的 `definition` 字段，或在 `EnemyView` 里带上。
4. **`StatusTypeId` 只有 `Poison`、`RetainBlock`。** 题目要求演示「护盾/易伤/虚弱/力量」，
   当前界面用 3~7 的扩展编号顶着。需要 A 补全枚举。
5. **`PlayerView` 没有 `maxEnergy`。** 能量球要显示 `3/3`，目前写死 3。
6. **`IntentPreview` 没有目标。** 双人时敌人意图要显示「打谁」，需要 `EntityId` 列表。
7. **缺 `EnergyChangedEvent`、`HealEvent`。** 能量与治疗的动画同样只能靠快照 diff。
   如果 A 认为快照 diff 足够，请明确写进契约，C 就统一用 diff 驱动。

## 4. 尚未接入的能力

- `EndTurnCommand` 已接；`CancelEndTurnCommand` 未接（界面还没有「撤销结束」按钮）。
- `ChooseTargetCommand` / `ChooseCardsCommand` 未接：需要 `ChoiceRequestedEvent` 弹出选择面板。
- `ReadyChangedEvent` 未接：双人「两人都结束才进敌人回合」需要它。
- `BattleResolution` 未接：结算页目前读本地 `GameSession`，A 的 `AdventureSystem` 落地后改为读回执。

## 5. 验证

`cmake --build build --config Debug` 通过（VS2026 / Win32），产物
`build/bin/CocosTheSpire/Debug/CocosTheSpire.exe`。界面流程与之前一致：
主菜单 → 选角 → 地图 → 战斗 → 奖励 → 首领 → 结算。

## 6. 与 A 的 P3 核心合并（2026-12-16）

A 已提交 `Classes/Common/Ids.h`、`Classes/Core/Contracts/BattleTypes.h`、
`Classes/Core/Contracts/ContentTypes.h` 及 `Classes/Battle/`、`Classes/Model/` 的核心实现，
根 `CMakeLists.txt` 新增 `cts_core` 静态库。C 侧相应调整：

| 调整 | 说明 |
| --- | --- |
| `BattleApi.h` 改为 include A 的头文件 | 删除重复的 ID、`BattlePhase`、`BattleOutcome`、`DamageKind`、`BattleViewStamp`、`CardZone` 定义，只保留 A 尚未定义的 `CommandId`/`ChoiceRequestId`/`RunId`/`AdventureRoomId`/`*DefinitionId` 与客户端视图类型 |
| `MockBattleClient` 的状态编号 | A 的 `StatusTypeId` 仍是空枚举，中毒暂用 `StatusTypeId{1}`，其余 3~7 为扩展编号 |
| 构建 | `CocosTheSpire` 链接 `cts_core`，继承其 `cxx_std_17` 与 `/utf-8` |

**仍未落地（P4 计划）**：`BattleSystem` 公开入口、`BattleSnapshot`、`BattleEvent`、
`IBattleClient`、`CommandResult`、`AdventureSystem`。因此界面仍由 `MockBattleClient` 驱动；
A 的 `TurnManager`/`PlayCardSystem` 目前只在核心内部可用，C 不直接调用。

合并后新增的缺口：

- `StatusTypeId` 只有类型、没有枚举值（`Ids.h` 为空枚举），中毒/格挡保留都无法按名字引用。
- `ContentTypes.h` 的 `CardDefinition` 只有 `displayName`，没有 `description`，卡面文案仍需 B 提供。
- 视图类型（`CombatantView`、`PlayerView`、`EnemyView`、`IntentPreview`）尚未出现在 A 的头文件中，
  仍以 `core-api.md` 的文档定义为准。
