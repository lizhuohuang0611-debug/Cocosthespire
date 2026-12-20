# P7 收尾：M1/R1、V1（基线 6996e8a）

## 为什么先做这一步

远端 develop 的 PR #28 已合入 E1 和 K1，但尚未包含 B 交付单中的 M1/R1、V1。P8-M2 批量移牌也需要复用本次真实选择结果，因此先完成这两个 P0 缺口，而不是另建一套选择系统。

## 接口和调用顺序

`EffectReadView` 增加：

- `std::optional<std::size_t> resolvingHandIndex`：出牌离手前的本人手牌下标（从 0 开始）；不是实例 ID，也不是结算后的位置。
- `std::optional<CardSelectionReadResult> lastSelection`：当前根链最近一次选择结果。包含 `source`、可选 `destination` 和 `cards`（按实际提交顺序的 `CardView`）。P7 的选择都是实际移牌；为 P8 预留 `destination == nullopt` 表达仅选择。

`PlayerState` 只记录相应的实例 ID、原始位置和牌区；`RuntimeEffectSystem::BuildReadView` 按现有可信注册表解析普通/升级形态及费用，并将值副本交给 B 的规则。P7/P8 尚未引入战斗内改费或变牌，因此这里只保证当前静态定义的读值；未来实例会变更时，必须在实际选择时保存快照，不可将当前读值当成历史快照。

`PlayCardAction` 在 `Hand -> Resolving` 之前获取实际下标，在移牌成功后登记；`CardPileSystem` 在本牌离开 Resolving 时清空，死亡清牌时也清空。新根链重新初始化，视图只在当前实例仍处于 Resolving 时暴露。正常拒绝不会执行这些写入。

`RequestChoiceAction` 每次开始新选择就初始化本组空结果；无候选、候选不足、满手、合法选零都保留空结果而不是上一组数据。真实移牌子行为必须成功后才覆盖有序 ID。非法回应仍由 `ChoiceSession` 拒绝，不消费请求，也不重新计算后续效果。现有 MoveSelectedHandCards 的原子提交和弃置/消耗计数未改。

B 可通过 `view.lastSelection->cards.size()` 读取本组实际张数（先检查 optional），通过定义 ID 判断本次置顶是否为攻击牌，通过 `view.resolvingHandIndex == 0` 判断最左手牌。建议 B 为每张正式牌另加规则测试。不要利用手牌末尾、旧堆顶或本轮累计次数猜测本次选择。

## 修改及验收

涉及 ContentProvider、PlayerState、PlayCardAction、CardPileSystem、BattleLifecycle、ChoiceActions、RuntimeEffectSystem；新增 `cts_p7_selection_tests`。测试通过真实 `BattleSystem` 命令入口和自定义规则，验证：

1. 两张不同实例（含升级）按回应顺序移动；错误重复选项拒绝，原请求与版本保持。
2. 同一根链第二次选择零张，不能重复使用前一组结果；无候选自动跳过仍执行后续效果。
3. 本牌离手前下标在选择暂停/恢复期间稳定；同定义不同实例实际下标不同。
4. 下一张牌没有旧选择结果。

仅添加内部值字段与规则读取，不更改协议 v5 的数据形状。测试源代码已提供，C++ 尚未在用户本机实际编译运行；不能据此标记测试通过。技术停止后整场不再运行，不增加任意执行中断点恢复能力。
