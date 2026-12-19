# P4.8C1 + P4.8C2 里程碑 PR

base: `develop`  
compare: `feature/a-core`

标题：`feat(core): suspend and resume card selection chains`

## 实现内容

- 将 ChoiceSession 及选牌规则接入真实 ActionExecutor，支持唯一等待请求及一次性恢复。
- 扩展 StepResult / ResumeInput，在等待期间保留 current_、FIFO、依赖计划及累计步数预算。
- 支持卡牌中 OwnHand 选择与弃牌/消耗配对，非法回应保持等待，阻止双方普通操作。
- 完善 PlayCardSystem::Resume、TurnManager::ResumePlay，确保不重复扣费、抽牌和普通结算。
- 将 CardResolved 移入原出牌根链，恢复后正确处理终局、施放者死亡、敌人意图和 Ready 门槛。
- 新增 22 项真实集成检查，并修复 TestMain 遗漏四组旧测试退出码汇总的问题。

## 测试与基线

- 基于实际上传 P48C2-core-context.zip（真实 Core 源码）；非重建参考工程。
- Linux GCC 14.2/C++17：原 255 项、新增 22 项，共 277 项检查通过，CTest 1/1 通过。
- 本地 Windows/MSVC Core 测试：[填写实际结果]
- 完整 Cocos2d-x 构建：[填写实际结果]

## 对 B、C、D 的影响

B 可定义 `Actor + RequestChoiceSpec(OwnHand)` 紧接 `ChoiceTargets + MoveChosenCardsSpec(Discard/Exhaust)` 的选牌效果。C/D 暂可在内部测试使用等待请求副本和 ResumePlay，正式命令、事件和快照仍由 P5 提供。候选不足默认跳过本对选牌效果；对于支付型效果需共同核对规则。尚不支持选实体、钩子/自定义规则等待、网络认证与去重、正式中止和宿主信号。

## 后续计划

P5 正式 BattleSystem、开战建堆、命令受理、事件和快照、联机一致性及胜利复活。
