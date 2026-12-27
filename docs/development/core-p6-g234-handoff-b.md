# 给 B：G1–G4 Core 能力交付与待办

**发送条件：A 已在最新本地工程依次完成 G1、G2、G3、G4 回归，并在下方填写实际结果。** 当前包的历史 Core 已验证，最新工程未在生成环境全量运行。

## 可接入的能力

G1：`GainEnergySpec`、`HealSpec`、`RemoveStatusSpec`、敏捷/脆弱/人工制品与有符号力量、手牌置顶、`AdjustNormalDrawSpec`、`AfterNormalDraw`、轮初旧盾与牌堆张数视图。

G2：临时力量 ID8、专注 ID9、撕裂 ID10、临时敏捷 ID11。临时属性独立于永久属性，到自身回合结束移除；专注每层对有撕裂目标 +2 基础伤害，敌方普通攻击实际失血才清除。确认 B 现有编号、撕裂持续时间、队友格挡语义。

- `TargetBinding::AllLivingEnemies / OtherLivingEnemies / RandomLivingEnemy` 用于攻击与状态；随机段独立求值。
- `TargetBinding::AllLivingPlayers / CommandPlayer` 用于格挡、回能、治疗与状态。`TargetDomain::OtherLivingPlayers` 排除本人。
- `RequestChoiceSpec` 可选 `OwnHand / OwnDiscard / OwnExhaust / OwnDraw`，接 `MoveChosenCardsSpec` 移动到其他合法牌区（Hand/Draw/Discard/Exhaust）。检索不算抽牌；禁止同区和 Resolving。

G3：`EffectReadView.roundHistory / previousRoundHistory / battleHistory`、`resolvingCard`、`paidEnergy`、`lastDrawn / lastDrawnCards`、`ownDraw / ownDiscard / ownExhaust`、`lastDamage`。本轮出牌数含当前已付费的牌；末段伤害不等于整招总伤。`DirectDamageSpec` 非攻击可格挡伤害，不加力量、虚弱、易伤修正；支持本人或单命令目标。

G4：`EnemyDefinition.secondPhaseHp` 配置第二生命；`EnemyDecisionView.phase / phaseOpeningPending` 用于策略判断。第一条归零恢复第二生命、丢弃本段溢出、清临时属性、保留永久力量；不发首次死亡或胜利。第二条归零才真正击杀。请在 B 的巨龙策略中让 phaseOpeningPending 时返回 W1，实际行动消费该标志。`lastDamage.killed` 区别归零与击杀。仍需完整巨龙内容与机制测试。

## B 接下来的任务

尽快提交现有正式 BattleContent、AdventureRun、AdventureResources 和群攻实现；与 A 合并重复群攻逻辑，不保留两套解析器。优先补浪人真实开局参数及初始牌组，验证预备和专注/撕裂、心眼；以实际可玩卡牌清单决定新增机制，不追求全部310张。可以使用既有资源/状态/钩子实现遗物，补实际数值和双人用例。完成正式巨龙遭遇及策略、阶段 W1 与真实最终胜利。尚未支持的动态触发、拦截/救援、生成/能力牌/自动出牌、药水使用不要标成已实现；提交具体最小机制需求，A 与 B 按需协作扩展。

局外 A02–A06（首领奖励门槛、经济、事件、商店、投放）由 B 继续主导。与 D 一起提供唯一 AdventureRun/AdventureResources 的快照、版本及入房前检查点和原子终局交接，药水品种与库存语义先定稿，不要独立修改第二份权威冒险数据。

实际验收：G2 ___；G3 ___；G4 ___；全量 CTest ___；正式内容测试 ___。未填的项目不能写为通过。
