# B → A｜卡牌核心接入与剩余机制

`feature/b-content` 根工作树，本地扩卡交接。本轮涉及 Core、Battle、Model、内容与展示，**v5 线格式未变**。集成时应把契约、动作、注册、展示、测试及 CMake 源列表一起核对，不要只取注册表。下文是源码与本地注册表导出的核对，不是测试通过报告。

## 发布范围

| 池 | 目录 | 上轮发布 | 本轮新增 | 当前发布 | 形态 | 待接 | 单人常规奖励：普通 / 罕见 / 稀有 | 双人 |
|---|---:|---:|---:|---:|---:|---:|---|---|
| 战士 | 90 | 72 | 17 | 89 | 178 | 1 | 20 / 35 / 24 | 20 / 38 / 26 |
| 猎手 | 91 | 65 | 19 | 84 | 168 | 7 | 20 / 33 / 22 | 20 / 36 / 23 |
| 浪人 | 64 | 54 | 4 | 58 | 116 | 6 | 18 / 26 / 9 | 同单人 |
| 无色 | 58 | 42 | 8 | 50 | 100 | 8 | 独立池 0 / 35 / 15 | 同单人 |
| 特殊 | 7 | 5 | 1 | 6 | 8 | 1 | 不进常规奖励 | 同单人 |
| T21 事件定义 | 6 | 6 | 0 | 6 | 6 | 0 | 不进常规奖励 | 同单人 |

原设计 **287/310**，其中三角色 **231/245**；含 T21 两种牌各三阶，共 **293/316 个定义、576 个形态，23 未发布**。本轮加 48 个双形态和 1 个单形态，共加 49 个定义、97 个形态。283 个定义有双形态，特殊 #3～#6 与六个 T21 定义各一形态。50 个能力定义、12 个 X 费形态、4 个禁打形态：R222 两形态实抽回能，特殊 #4/#5 手牌末伤害。`CanPlayForm` 是登记门槛，不是主动出牌许可。

[正式注册](../../Classes/Content/CardCatalog.cpp)先登记各池，再装配基础、进阶及下表扩展，最后补发依赖完整池的定义并设牌型及打击/小刀/防御标签。`Pending` 行本身不代表未发布；看最终 `BattleContent().findCard()`。`PlayableRewardCards` 与设计 `RewardCards` 不等价；首领默认三候选、问号牌四候选、破碎金冠加问号牌两候选。单人、双人均须按对应池，不许跨池凑数或重复本体。

### 本轮新增（按装配模块）

| 内容模块 | 本轮定义 |
|---|---|
| [自动出牌与奇巧](../../Classes/Content/Cards/AutoCards.cpp) | I207、I233、I322；S103、S107、S120、S220、S225、S227、S310、S317、S321；C065 |
| [伤害与防御](../../Classes/Content/Cards/DefenseCards.cpp) | I218、I227、I234、I235、I325、I405；S404；R112；C033、C061 |
| [牌区操作](../../Classes/Content/Cards/PileCards.cpp) | I224、I317；S312；R205；C023、C035、C048、C056 |
| [触发与绑定](../../Classes/Content/Cards/ReactionCards.cpp) | I229、I231、I232；S211、S229、S320、S323、S402；R213、R309 |
| [成长、减费和小刀](../../Classes/Content/Cards/ScalingCards.cpp) | I209、I404、I502；S203、S230、S234 |
| [无色基础](../../Classes/Content/Cards/Colorless.cpp)、[特殊](../../Classes/Content/Cards/Special.cpp) | C001（不再是未发布负例）；特殊 #6 直视 |

## 契约与结算边界

| 入口 | 已有实现与应保留的边界 |
|---|---|
| [装配与出牌](../../Classes/Battle/Systems/PlayCardSystem.cpp)、[公开状态号](../../Classes/Core/Contracts/StatusIds.h) | 房主按身份、形态、费用和条件校验。S302 只看本人抽牌堆是否空。S320 刀扇（19）改本人的小刀为全体，不许传显式目标；R309 目中无人（20）改需选一名敌人的牌为房主随机选敌，不影响自身、友方或全体牌。兼容 R309 下合法的旧式显式选敌输入，但不用它指定结果；拒绝不提交随机流。v5 原有状态字段即可表达。 |
| [选择](../../Classes/Battle/Systems/ChoiceSystem.cpp)、[牌区操作](../../Classes/Battle/Systems/PileOperations.cpp) | C048 伤害后从抽牌堆无放回锁定最多 3 个实例，不足取全部，空堆跳过；`options/cardOptions` 按稳定实例 ID，不传原堆顺序；拒绝/重发不重抽。C035/C048/C056 检索溢出按顺序转弃，C023 置底按提交顺序；都不算抽牌。仅选不移与移牌结果分开；计策恢复外层选择组。 |
| [报价](../../Classes/Battle/Systems/CardCostSystem.cpp)、[实例](../../Classes/Model/CardInstance.h) | 快照、候选与手动支付共用当前报价。I404 按全队本场实耗减费；I502 仅固定费技能报价为 0，技能打出后消耗。C023 免费不影响 X/禁打，I224 只令新造攻击本轮免费。X 取首次执行前能量；自动不扣能；R306 按实抽时费用快照，X/禁打计 0。I209 成长按当前实例，不写永久，同名副本不继承。 |
| [出牌子链](../../Classes/Battle/Systems/AutoPlaySystem.cpp)、[出牌收尾](../../Classes/Battle/Actions/PlayCardAction.cpp) | 堆顶按需洗回；I207 消耗区、I233 手牌、I322 实抽打击、奇巧主动弃置实例、S310 锁定消耗区小刀都复用原链，不递归开 `TryPlay`。清手、打出归堆不算奇巧；只有非法堆顶尝试会转弃。子牌归宿和触发后恢复父上下文；重放沿用首次 X 与指定目标，费用、离手、归堆各一次，能力离场不算消耗。C065 按首次入结算的攻击/技能占本轮资格，消耗优先于置顶。 |
| [触发](../../Classes/Battle/Systems/CardTriggers.cpp)、[伤害](../../Classes/Battle/Actions/DamageAction.cpp) | I229/I232 按**本人回合的每次实际失血**，不是仅付血、也不是每损失 1 点；敌方行动阶段、队友失血和全挡排除。I229 轮初先失 1，再按实际结果触发；I235/C033 只认对敌成功施加，人工制品抵消不触发。I323 每次实际获正盾给随机敌 6/8 非攻击伤害。S211 绑定敌人直接失血、R213 认绑定敌人的每段攻击（含全挡），S402 只认指定队友令敌人实际失血的攻击段。 |
| [攻击](../../Classes/Battle/Systems/AdvancedAttack.cpp)、[属性](../../Classes/Battle/Systems/StatusSystem.cpp) | S203 每次群攻只按该轮扫中的实际攻击击杀追加，不将转阶段或附带非攻击补刀算成真斩杀。I218/I227/I405/S404 是攻击数值修正，合并倍率后统一取整；I325 先确认实际正格挡且源于卡牌，再占每轮首次资格。R112 限下次攻击前有效，可跨轮。已有施毒、反击、格挡等特例不等于全局扣血前拦截。 |
| [结毒与回合](../../Classes/Battle/Actions/StatusActions.cpp)、[补牌](../../Classes/Battle/Systems/TurnManager.cpp) | 敌方中毒触发（含即时触毒）首段汇总**存活玩家** S229 的额外次数（每份 +1/+2）；后续逐段按当前层数结算并减 1，不重复汇总、不乘毒层、不增加玩家毒伤次数，死亡/无毒/锁胜即止。覆甲（17）轮末先按层给盾再减 1；石化（18）只减正常补牌且不自然衰减。 |
| [直视与蛇瞳](../../Classes/Content/Relics/BattleRelics.cpp)、[钩子生成校验](../../Classes/Battle/Systems/RuntimeEffectSystem.cpp) | 特殊 #6 直视为 0 费、保留、抽 3、加 1 层石化并消耗，无升级。蛇瞳在 1/4/7…轮正常补牌后给本人 1 张，满手转弃，不计抽牌。钩子只能在 `AfterNormalDraw` 向本人发一张许可的基础形态，不开放任意造牌。迟鸣钟舌首轮正常 −1，之后额外抽 2，与蛇瞳同优先级按获得顺序。[首领目标稿](../../Classes/Content/阶段Boss设计.md)拟沿用 #6 改为可主动打出的无保留状态牌【诱惑】；本轮仍是【直视】，美杜莎敌方发牌尚未接。 |
| [跨战](../../Classes/Content/AdventureRun.cpp)、[存档](../../Classes/Content/AdventureSave.cpp) | I302、R301 按本次执行号、实例与实际攻击击杀入账，终局前记录、胜利后按席兑现。非攻击补刀和转阶段不领；取消不发、不吞旧开场收益。永久上限 +3/4 或下战首轮 +1 能量和额外抽 1/2；扩展 v1 保存，旧档默认零。 |

`BattleState::content` 借用注册表，生命周期须覆盖整场战斗。内容规则不私存权威可变状态；`paidEnergy`、`playDamage` 等是结算上下文，不是公开网络字段。新增公开状态只使用既有 `StatusTypeId`；不要把私有随机流、抽牌堆顺序或内部实例修饰加进 v5。界面规则见 [B → C](content-card-handoff-c.md)。

## 待接入索引

以下 23 条与[主缺口表](../../Classes/Content/卡牌接口缺口.md)同口径，逐牌费用和歧义以主表为准。

| 池 | 未发布 ID | 主要边界 |
|---|---|---|
| 战士 · 1 | I307 | 先定读取被消耗攻击牌的多段、成长和修正伤害口径。 |
| 猎手 · 7 | S228、S235、S304、S306、S324、S405、S502 | 实例减费期限、速行者计数、狩猎额外选牌组、墨影、跟踪受益范围、鬼祟跨席触发、无实体。 |
| 浪人 · 6 | R101、R115、R227、R307、R308、R310 | 袈裟斩倍率、置顶来源区、轮初变化选择、战斗药水、专注保护与延迟失血顺序。 |
| 无色 · 8 | C002、C007、C031、C040、C055、C059、C060、C064 | 发现是定义候选选择而非 C048 的实例检索；劫难/大奖仍需按出牌者角色和模式取池。花样百出/磁力不能用现有 50 张替代完整 58 张，熵需同类合法替换；拳斗和药水另有口径。 |
| 特殊 · 1 | #7 铃铛的诅咒 | 不可移除已知，牌面、费用与同类候选仍待定。 |

非卡牌见[机制清单](../../Classes/Content/非卡牌接口缺口机制清单.md)。旧独立怪物补丁不等于公共核心已合入，也不能覆盖本轮攻击、触发及生命周期实现。

## 联调与复验入口

- 目录、奖励、文案和 v5 路径：`cts_card_tests`、`cts_card_reward_tests`、`cts_card_description_tests`、`cts_content_network_tests`。以本轮正式导出对照 576 个形态和 23 个未发布定义；覆盖不能由登记数推出，尤其要核查禁打拒绝、C048 锁定候选/错席位/重发、真实报价与 19/20 的双端目标展示。
- 专项源码：[DefenseCardsTests](../../Classes/Content/Tests/DefenseCardsTests.cpp)、[PileCardsTests](../../Classes/Content/Tests/PileCardsTests.cpp)、[ReactionCardsTests](../../Classes/Content/Tests/ReactionCardsTests.cpp)、[GazeTests](../../Classes/Content/Tests/GazeTests.cpp)。原有 `cts_advanced_hero_tests`、`cts_advanced_cards_tests`、`cts_card_carry_tests`、`cts_card_cost_tests`、`cts_auto_play_tests`、`cts_advanced_attack_tests`、`cts_full_run_tests` 仍是回归入口，固定 35 层路线不替代双端与 GUI 验收。
- 最终工作树的 Win32 Debug 与 Release 均通过 55/55。两套构建均通过 576 形态遍历、真实 TCP 回环与两条 35 层路线。正式剪刀路线使用原种子和奖励流，在实际候选内调整领牌与出牌；保留同一巨龙原地转阶段、同帧后续实伤和仅一次终胜的断言。房主、访客须使用同一份内容和规则，未做两机 LAN 验收。
