# B → C｜战斗与局外卡面、选牌和费用

`feature/b-content` 本地扩卡交接，协议已升到 v20。以当前工作树的卡面和 UI 入口为准，**不要再应用旧的 `content-card-ui-c.patch`**。[当前卡面表](content-card-descriptions-c.tsv) 与本轮卡面导出一致，游戏不读取该文件。[旧显示对比](content-card-display-c.tsv) 仅作历史参考；本页不声明本轮测试通过。

## 卡面从哪里取

| 用途 | 正式入口 | 约束 |
|---|---|---|
| 奖励、商店、牌组、火堆和事件 | [GameSession::BuildCardData](../../Classes/Common/GameSession.cpp) → [ToCardData](../../Classes/Common/BattleFacadeAdapter.cpp) | 以 `DeckEntry.definition + upgraded` 查形态。T21 是 11→12→13、21→22→23 的独立定义，升级候选请查 `NextCardUpgrade`。 |
| 单机、联机战斗 | [AdventureBattleView](../../Classes/Integration/AdventureBattleView.cpp)、[OnlineBattleView](../../Classes/Integration/OnlineBattleView.cpp) → `ToCardData` → `ProjectCard` | 按最新定义和升级形态取卡面，再叠加当前 `CardView.energyCost`。原位变化可保留实例 ID，不能按实例 ID 永久缓存。 |
| 正文与状态 | [CardDescriptions.h](../../Classes/Content/CardDescriptions.h) | `DescribeCard(id, upgraded)` 或 `DescribeCard(entry)`；`StatusName` 和 `DescribeStatus` 取状态名与说明。不要再按效果数组拼接、重复加关键词或把未知状态统一写成“状态”。 |
| 费用与可用性 | [GameTypes.h](../../Classes/Common/GameTypes.h)、[CardView](../../Classes/UI/CardView.cpp) | `CostLabel()` 返回固定报价、`X` 或 `禁打`。`ListLabel()` 用于候选列表。能量与出牌校验仍由房主执行。 |
| 选牌弹窗 | [BattleFacadeAdapter::TrackChoice](../../Classes/Common/BattleFacadeAdapter.cpp)、[BattleScene::RefreshChoicePanel](../../Classes/Scenes/BattleScene.cpp) | 实际请求决定归属、牌区、实例及上下限；提示文字不能替代校验。 |

`CanPlayForm` 是登记门槛，不是当前出牌许可。**317 个定义、622 个形态**（战士180、猎手182、浪人128、无色116、特殊10、事件6）。节律两形态、熔化金属、灼伤、铃铛的诅咒及残留诅咒共六个禁打形态。未知定义及不存在的升级形态不得回退为普通版。

### 费用、目标与状态

- X 费显示 `X` 而非负数或固定数。手动消耗当前能量；自动打出可取当前 X 而不扣能；重放沿用第一次的 X。战斗内降费、免费、变牌和升级后刷新当前帧。不公开临时关键词、重放层数、能力栏或私有触发列表字段，不能靠客户端猜出这些值。
- 华丽收场看**本人**抽牌堆，未空时显示“抽牌堆尚未清空”。单体或群体取决于当前形态和公开状态，不能按牌名写死。按 [BattleFacadeAdapter](../../Classes/Common/BattleFacadeAdapter.cpp) 读取持有者 `combatant.statuses`：**刀扇（19）**把小刀投影成全体敌人；否则有**目中无人（20）**时，单敌目标牌显示“随机选敌”，不打开选敌。两者都提交空目标列表；自身、队友及本来就是全体的牌不变。UI 不猜命中目标、不抽随机数；房主验证并结算。
- [状态说明](../../Classes/Content/CardDescriptions.cpp)与[状态栏](../../Classes/UI/StatusRow.cpp)使用实际状态。特殊 #6【诱惑】为 0 费、可打出的保留状态牌。蛇瞳与美杜莎共用牌面；发牌不算实抽。主菜单「Boss 测试」从同一正式阵容启动。
- 中文说明写基础伤害与公式，不是扣完盾后的生命损失。2 点专注时，6 点基础攻击对普通敌人每段为 8，对有撕裂目标每段为 10（无其他修正）。撕裂在持有者行动结束时减 1。实际敌方攻击造成失血才清空专注，不动心可保护。
- 落井下石在第一段前锁定目标是否有撕裂。普通版两段各 3 点并有条件抽 1；升级版两段各 4 点并有条件抽 2。非末敌死亡仍可抽，末敌死亡则立即停止普通后续。能力牌离场不进入弃牌堆或消耗堆；不要用动画补发移动命令。

## 选择流程

1. `pendingChoice.options` 决定候选顺序和可提交 ID；`cardOptions` 提供这些候选的形态与报价。**C048 探寻打击**在伤害后，由房主无放回锁定最多 3 个实际抽牌堆实例，不足 3 取现有，空堆跳过；展示按稳定实例 ID，不是牌堆顺序。同名不同实例可同场展示，拒绝、重发不重抽。沿用原有请求与 `ChooseCardsCommand`，不传整堆顺序或内部采样字段。战斗提交实例 ID，局外使用原牌组下标，不用翻页后的可见序号。
2. 有可靠来源时调用 `DescribeCardChoice(id, upgraded, choiceIndex, &rule)`，其中 `choiceIndex` 从 0 开始，**不是**请求号。没有可靠来源或请求域不符时使用 `DescribeCardChoice(rule)`。计策是洗牌时触发的检索，不是能力牌打出时的第一组选牌。
3. 同一请求刷新、翻页和重发不清除已选实例；新请求再重置。按实际 `minCount/maxCount` 控制确认，最少为 0 才能空选。无候选由核心跳过，不人为制造一张候选。队友请求只读。
4. 自动打出子牌也可能等待。确认后继续原执行链，不能重新发父牌出牌命令。拒绝后仍以房主快照为准。正式手牌、抽弃牌堆和弹窗均需保留升级标识与费用显示。

| 场景 | 应观察到的结果 |
|---|---|
| 预备、燕返 | 正文与弹窗明确“选 1 张手牌放到抽牌堆顶”；确认后按实例置顶。 |
| 生存者、早有准备+、隐秘匕首 | 选弃用途明确。连续两次选择看到新的候选和步骤，不重复扣费。 |
| 纳刀、净化 | 允许 0 张；纳刀只按本次实际弃牌数给盾。 |
| 头槌、秘密技法、秘密武器 | 分别从弃牌、抽牌技能、抽牌攻击中选择；检索不算抽牌。 |
| 坚毅、武装 | 坚毅基础随机、升级指定；武装基础指定升级、升级版全手处理，不凭空弹窗。 |
| 计策、深呼吸 | 实际洗牌后先检索再续抽，检索不替代原请求；也不能覆盖外层消耗记录。 |
| 探寻打击 C048 | 只显示本次 3 个候选（牌堆不足时更少），确认 1 张；满手转弃，不算抽牌；非法回应不能更换候选。 |
| 预谋 C023、手上技法 S220、夜魇 S312 | 预谋按提交顺序置底，升级版可空选；手上技法从技能手牌中选，原牌不离区；夜魇选中的原牌留手，下一轮按快照生成 3 张。 |
| 必备工具 S323、奇巧 | 正常补牌后额外抽 1 再选弃；主动弃置有奇巧的牌可自动打出，子牌还可挂起；通常清手、打出归弃不触发。 |
| 刀扇 S320、目中无人 R309 | 依据最新公开状态调整出牌交互；小刀全体优先于随机单体，客户端不填占位目标。 |
| 猎手首领奖励 | 按当前角色和人数从正式稀有池取；默认三选一，问号牌四候选。不足不得跨池凑数，重开不重抽。 |

| 发现 C002 | `GeneratedCards` 是定义候选。保留当前请求中的候选 ID，不能拿它查询实际牌区；只在确认后生成所选牌。 |
| 真假难辨 / 熵 | 从正常补牌后的实牌中选择，原位变化应刷新同一实例的卡面。 |
| 卡牌实例效果 | 卡面显示当前实例新获得的虚无、消耗、保留、奇巧和重放次数；「重放×2」是额外执行两次。印刷关键词不重复显示。 |
| 墨影 / 幽魂 | 用 `CardView.inky` 显示墨影，新状态号 33 显示幽魂；不要与药水的旧无实体状态合并。 |
| 狩猎 S304 | 本地胜利后先显示主组，再显示独立的追加组；每组单独确认或跳过。 |

## 复验与维护

`cts_card_description_tests` 是形态、动态文案、选择步骤和状态文字的回归入口，并逐行对照 UTF-8 BOM、六列的 [TSV](content-card-descriptions-c.tsv)。列依次为卡池、局部编号、定义 ID、卡名、是否升级、正文；唯一键为定义 ID 与升级标记。本轮卡面导出有 **622 条数据行**。S323 等运行时插入的选牌，以实际请求为准，不能靠卡面表推断。

```powershell
cmake --build build/cards-local --config Debug --target cts_card_description_tests
# 正常测试只读；确认修改了正式卡面后才主动重新导出。
.\build\cards-local\Classes\Content\Debug\cts_card_description_tests.exe --export-tsv
ctest --test-dir build/cards-local -C Debug -R 'cts_(card_description|card|advanced_cards|advanced_hero|content_network)_tests' --output-on-failure
```

独立开局夹具的真实窗口实测：生存者支付 1 能量获得 8 格挡，手选弃置显示 3 费的战术大师后免费打出，实际回 1 能量。随后刀扇生成 4 张小刀；牌面变为全体攻击，点击小刀不需要指定敌人，对本场唯一敌人实际造成 4 点伤害并移入消耗堆。多敌群攻另由实战回归覆盖。定制开局与截图入口不在正式包中。

本机 TCP 回环验证 C048 固定候选、非法回应与重发，以及真实报价、双席消耗和自动出牌；本机回环不替代两机 LAN 或 GUI 逐形态验收。本轮结算边界见[卡牌缺口清单](../../Classes/Content/卡牌接口缺口.md)。
