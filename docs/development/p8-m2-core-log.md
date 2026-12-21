# P8.1 M2：筛选、自动选择、批量移动、仅选择

## 目标与范围

复用 P7 M1/R1 的本组实际结果以及原 P4.8/P6 的 ChoiceSession、CardPileSystem、ActionExecutor。A 决定权威候选、写入和随机源；B 决定哪些定义属于攻击、技能、某品质及卡牌数值；C 展示房主签发的候选，D 继续同步既有 ChoiceView、命令回执和牌区事件。没有为每张牌新增独立动作。

### 1. 交互选择筛选

`RequestChoiceSpec` 追加 `std::optional<std::vector<CardDefinitionId>> allowedDefinitions`。`nullopt` 意味不筛选，显式空列表意味着没有合法定义。B 可从自己已有的 CardCatalog 类型/品质元数据生成允许 ID 列表；Core 不依赖 Content，也不复制分类表。此筛选粒度是定义 ID，不能区分同 ID 的普通/升级形态。

房主在执行到 RequestChoiceAction 时，依据真实所属牌区筛选候选。WaitForChoice、PendingChoice 内部传递可信白名单；ChoiceSession::Submit 重新应用同一过滤后校验原候选和实时状态。客户端只提交实例 ID，不能提交白名单，也不能选择同定义的队友牌。公开 ChoiceView 已包含合法 options 和 cardOptions，因此无需增加网络字段。

### 2. 仅选择

`MoveChosenCardsSpec` 追加 `selectOnly`（默认 false）。true 时仍必须紧邻 RequestChoiceSpec，选择通过后只登记本组结果，不移动牌、不计抽牌/弃置/消耗。`lastSelection.destination == nullopt` 表示仅选择。M2 保留已有交互选择与移动的顺序及校验。

### 3. 自动选择/批量移牌

新增 `AutomaticCardSelectionSpec`：

```cpp
AutomaticCardSelectionSpec spec;
spec.domain = TargetDomain::OwnHand;
spec.mode = CardSelectionMode::RandomOne;
spec.destination = CardZone::Exhaust;
// 可选：spec.allowedDefinitions = std::vector<CardDefinitionId>{...};
// PrimitiveEffectSpec{TargetBinding::Actor, spec}
```

`RandomOne` 在执行时均匀挑选一张合法实例；`All` 按候选稳定顺序处理全部。来源可为本人手、抽、弃、消耗堆，不含 Resolving。抽牌堆候选按实例 ID 排列，保持现有搜寻行为，不把堆顶顺序当成选择顺序。目的可为抽、弃、消耗堆；RandomOne 另可入手。`destination.reset()` 代表自动仅选择，不移动牌。

随机选择使用现有每席位 effectRandom（和随机敌人相同拒绝采样算法），不触碰洗牌、敌人规划或队友的随机流。0 或 1 候选不推进随机；All 不推进随机。先用随机源副本选择，移牌整批成功后再提交随机流与本组结果。整批移牌继续复用 CardPileSystem::Move 和旧 ChoiceSystem 的状态副本提交：牌区、实际弃置/消耗计数及事件一起提交。不创建虚假的 ChoiceRequestId。RandomOne 入手遇满手时本组为空，All 批量入手目前预检拒绝，避免未约定的截断规则。所有检索均不算抽牌。

### 4. 示例接法

- 战士 #104 余烬：先声明攻击，再追加 RandomOne 本人手牌 -> Exhaust。无剩余手牌时本组为空，先前伤害保留。
- 战士 #120 坚毅：普通版 RandomOne 消耗；升级版保留既有 RequestChoice/Move 交互选牌。具体数值仍按 B 设计。
- 猎手 #216 计算下注：All 手牌 -> Discard，再由自定义规则读取 lastSelection.cards 的实际数量并返回 DrawCardsSpec。若已有保留等定义标记可继续使用。
- 战士 #226 重振精神：B 提供全部非攻击定义 ID 列表，All 选择并消耗匹配的本人手牌，随后按实际张数给盾。
- 检索牌：B 按技能/攻击/品质生成白名单，RequestChoiceSpec 的 domain 指向 OwnDraw，配对移入 Hand 或 selectOnly；满手与数量约束沿用原系统。

以上只是 Core 接法，未修改或发布任何正式卡牌，不代表对应牌已能进入奖励池。

## 测试与剩余缺口

新增 `cts_p8_m2_tests`：真实公共入口验证候选过滤、同定义多实例、非法/跨席位选项拒绝、仅选择不移牌、随机消耗、全部弃置、空白名单和命令重发；直接规则测试验证稳定顺序、记录实际结果、RNG 隔离、零/一候选不耗随机、All 不耗随机、Resolving 不入选。

本轮明确不实现：随机抽取 K 个候选再展示给玩家、任意同区重排/置底、主动洗牌、动态费用/升级形态筛选、自动出牌、生成/复制/变形，以及 All 批量入手的溢出策略。随机子集展示需要固定抽样结果与恢复校验，不应通过临时修改公开候选或重复抽样实现。

协议 v5 的消息/事件结构保持不变，新增 primitive 规格仅用于可信内容，不由客户端发送。需全量编译回归 Core、Content、Network 和 Cocos UI；当前未在完整 Windows 仓库实际编译测试。
