# B → A｜卡牌核心接入与剩余机制

`feature/b-content` 根工作树，本地扩卡交接。本轮涉及 Core、Battle、Model、内容与展示，**线格式已升到 v24**。集成时应把契约、动作、注册、展示、测试及 CMake 源列表一起核对，不要只取注册表。下文是源码与本地注册表导出的核对，不是测试通过报告。

## 发布范围

317 个定义、622 个登记形态；无整张未发布定义。各池数量、21 张新接牌和两张返牌修正见[主表](../../Classes/Content/卡牌接口缺口.md)。`CanPlayForm` 只表示形态存在，不表示允许主动出牌。

### 本轮核心契约

- **v14** 合并联机角色、先古遗物与路线抽取状态，拒绝旧客户端。
- **v13 起** 支持联机仿制印章选择本人牌组中的合法下标，并同步敌方机制状态。
- **v12 起** 同步已经公开的获得／变化卡牌结果及房主事件结算卡面。
- **v11 起** 联机整局冒险按席同步会员报价和 T27 交易目标。
- **v10 起** 在开战消息里附带只读地图（节点、连线、当前位置、已走房间），供战斗内查看；不含种子、具体敌人或奖励。
- **v9 起** 增加 `CardView.addedKeywords` 与 `CardView.replay`，投影当前实例新增的虚无、消耗、保留、奇巧，以及首次执行之外的重放次数。
- **v8 起** 扩展 `TargetDomain::GeneratedCards` 和 `CardView::inky`。发现选项 ID 属于单个请求，不是隐藏牌堆实例；只能在当前请求由所属席位提交。确认后由核心生成一张牌；拒绝和重发不重抽。墨影是战斗实例字段，非永久牌组字段。
- `DamageRequest::deferredFocusLoss` 只供权威延迟兑现，原攻击的策略在命中时确定。原请求只消耗格挡，兑现时走真实失血、复生及死亡链。袈裟斩只增加专注乘数；卡牌幽魂不覆盖药水的旧行为。
- `KillReward::extraCardGroups` 只从胜利取出；按战斗、席位、奖励组独立签发和核销。组号 0 是旧主组；跳过额外组不会重复触发主组遗物。旧档格式未因战斗临时字段变更。

## 契约与结算边界

| 入口 | 已有实现与应保留的边界 |
|---|---|
| [装配与出牌](../../Classes/Battle/Systems/PlayCardSystem.cpp)、[公开状态号](../../Classes/Core/Contracts/StatusIds.h) | 房主按身份、形态、费用和条件校验。S302 只看本人抽牌堆是否空。S320 刀扇（19）改本人的小刀为全体，不许传显式目标；R309 目中无人（20）改需选一名敌人的牌为房主随机选敌，不影响自身、友方或全体牌。兼容 R309 下合法的旧式显式选敌输入，但不用它指定结果；拒绝不提交随机流。仍用公开状态字段表达。 |
| [选择](../../Classes/Battle/Systems/ChoiceSystem.cpp)、[牌区操作](../../Classes/Battle/Systems/PileOperations.cpp) | C048 伤害后从抽牌堆无放回锁定最多 3 个实例，不足取全部，空堆跳过；`options/cardOptions` 按稳定实例 ID，不传原堆顺序；拒绝/重发不重抽。C035/C048/C056 检索溢出按顺序转弃，C023 置底按提交顺序；都不算抽牌。仅选不移与移牌结果分开；计策恢复外层选择组。 |
| [报价](../../Classes/Battle/Systems/CardCostSystem.cpp)、[实例](../../Classes/Model/CardInstance.h) | 快照、候选与手动支付共用当前报价。I404 按全队本场实耗减费；I502 仅固定费技能报价为 0，技能打出后消耗。C023 免费不影响 X/禁打，I224 只令新造攻击本轮免费。X 取首次执行前能量；自动不扣能；R306 按实抽时费用快照，X/禁打计 0。I209 成长按当前实例，不写永久，同名副本不继承。 |
| [出牌子链](../../Classes/Battle/Systems/AutoPlaySystem.cpp)、[出牌收尾](../../Classes/Battle/Actions/PlayCardAction.cpp) | 堆顶按需洗回；I207 消耗区、I233 手牌、I322 实抽打击、奇巧主动弃置实例、S310 锁定消耗区小刀都复用原链，不递归开 `TryPlay`。清手、打出归堆不算奇巧；只有非法堆顶尝试会转弃。子牌归宿和触发后恢复父上下文；重放沿用首次 X 与指定目标，费用、离手、归堆各一次，能力离场不算消耗。C065 按首次入结算的攻击/技能占本轮资格，消耗优先于置顶。 |
| [触发](../../Classes/Battle/Systems/CardTriggers.cpp)、[伤害](../../Classes/Battle/Actions/DamageAction.cpp) | I229/I232 按**本人回合的每次实际失血**，不是仅付血、也不是每损失 1 点；敌方行动阶段、队友失血和全挡排除。I229 轮初先失 1，再按实际结果触发；I235/C033 只认对敌成功施加，人工制品抵消不触发。I323 每次实际获正盾给随机敌 6/8 非攻击伤害。S211 绑定敌人直接失血、R213 认绑定敌人的每段攻击（含全挡），S402 只认指定队友令敌人实际失血的攻击段。 |
| [攻击](../../Classes/Battle/Systems/AdvancedAttack.cpp)、[属性](../../Classes/Battle/Systems/StatusSystem.cpp) | S203 每次群攻只按该轮扫中的实际攻击击杀、或本牌直接打出的食尸鬼假死追加；假死不触发其他击杀效果，巨龙转阶段及附带非攻击补刀均不追加。I218/I227/I405/S404 是攻击数值修正，合并倍率后统一取整；I325 先确认实际正格挡且源于卡牌，再占每轮首次资格。R112 限下次攻击前有效，可跨轮。已有施毒、反击、格挡等特例不等于全局扣血前拦截。 |
| [结毒与回合](../../Classes/Battle/Actions/StatusActions.cpp)、[补牌](../../Classes/Battle/Systems/TurnManager.cpp) | 敌方中毒触发（含即时触毒）首段汇总**存活玩家** S229 的额外次数（每份 +1/+2）；后续逐段按当前层数结算并减 1，不重复汇总、不乘毒层、不增加玩家毒伤次数，死亡/无毒/锁胜即止。覆甲（17）轮末先按层给盾再减 1；石化（18）只减正常补牌且不自然衰减。 |
| [诱惑与蛇瞳](../../Classes/Content/Relics/BattleRelics.cpp)、[钩子生成校验](../../Classes/Battle/Systems/RuntimeEffectSystem.cpp) | 特殊 #6 是 0 费可打出的战斗专属保留状态牌；抽 3 后加 1 层石化并消耗，无升级。蛇瞳补牌后入手；美杜莎随机插入抽牌堆。非通用造牌授权。 |
| [跨战](../../Classes/Content/AdventureRun.cpp)、[存档](../../Classes/Content/AdventureSave.cpp) | I302、R301 按本次执行号、实例与实际攻击击杀入账，终局前记录、胜利后按席兑现。非攻击补刀和转阶段不领；取消不发、不吞旧开场收益。永久上限 +3/4 或下战首轮 +1 能量和额外抽 1/2；扩展 v1 保存，旧档默认零。 |

`BattleState::content` 借用注册表，生命周期须覆盖整场战斗。内容规则不私存权威可变状态；`paidEnergy`、`playDamage` 等是结算上下文，不是公开网络字段。新增公开状态只使用既有 `StatusTypeId`；不要把私有随机流、抽牌堆顺序或内部实例修饰加进战斗快照。界面规则见 [B → C](content-card-handoff-c.md)。

## 联调与复验入口

`cts_card_tests`、`cts_card_reward_tests`、`cts_card_description_tests`、`cts_content_network_tests`；实战专项 `cts_missing_colorless_tests`、`cts_ronin_card_runtime_tests`、`cts_silent_ironclad_cards_tests`；冒险层 `cts_card_carry_tests`、`cts_adventure_run_tests`、`cts_full_run_tests`。本机 TCP 与两台机器的 LAN 是不同验收项。
