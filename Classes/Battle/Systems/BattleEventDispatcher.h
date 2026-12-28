/***************************************************************************
  文件名称：BattleEventDispatcher.h
  功    能：记录战斗变化，按发布批次整理卡牌与选择事件。
  调用关系：BattleState按值持有；规则层记录；BattleSystem发布或丢弃。
  说    明：不执行行为、不调用UI、不持有战斗状态引用；默认禁用。复制战斗用于预检时，事件缓冲也是独立副本。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BATTLE_EVENT_DISPATCHER_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BATTLE_EVENT_DISPATCHER_H_

#include <vector>

#include "Core/Contracts/BattleProtocol.h"

namespace cts::battle {
struct BattleState;

/***************************************************************************
  类型名称：BattleEventDispatcher
  功    能：区分尚未公开的事实与已发布事件序号。
  说    明：内容库只读借用且整场有效；核心单线程访问。
 ***************************************************************************/
class BattleEventDispatcher {
 public:
  /***************************************************************************
    函数名称：Enable
    功    能：为一场新战斗启用收集。
    输入参数：content：可信内容库。
    返 回 值：无。
    说    明：在首次行为执行前调用；不可重置已启用的收集器。
   ***************************************************************************/
  void Enable(const ContentRegistry& content);

  /***************************************************************************
    函数名称：Record
    功    能：保存一个已生效事件的独立值副本。
    输入参数：data：事件载荷。
    返 回 值：无。
    说    明：默认禁用时不保存；不在此处分配公开版本或序号。
   ***************************************************************************/
  void Record(BattleEventData data);
  /***************************************************************************
    函数名称：RecordCardChange
    功    能：记录牌变化。
    输入参数：data：待处理的数据；reportHidden：是否报告隐藏牌区的变化。
    返 回 值：无。
    说    明：由 BattleEventDispatcher 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RecordCardChange(CardChangedEvent data, bool reportHidden);

  /***************************************************************************
    函数名称：RecordCardMove
    功    能：依据当前实例和实际形态产生移牌、抽牌或出牌事件。
    输入参数：state：战斗状态；owner：玩家身份；id：卡牌实例编号；from：起始位置；to：目标位置；
              draw_event：是否记录抽牌事件，默认为 true。
    返 回 值：无。
    说    明：由 BattleEventDispatcher 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RecordCardMove(const BattleState& state, PlayerId owner,
                      CardInstanceId id, CardZone from, CardZone to,
                      bool draw_event = true);
  /***************************************************************************
    函数名称：RecordChoiceRequested
    功    能：根据真实实例补齐选牌候选的值视图并记录一次选择事件。
    输入参数：state：战斗状态；choice：本次选择。
    返 回 值：无。
    说    明：仅已签发候选，不公开抽牌堆顺序。
   ***************************************************************************/
  void RecordChoiceRequested(const BattleState& state, ChoiceView choice);
  /***************************************************************************
    函数名称：RecordCardPlayed
    功    能：记录牌已打出的牌。
    输入参数：state：战斗状态；owner：玩家身份；id：卡牌实例编号；cost：本次所需的费用。
    返 回 值：无。
    说    明：由 BattleEventDispatcher 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RecordCardPlayed(const BattleState& state, PlayerId owner,
                        CardInstanceId id, int cost);

  // 编号前保留公开变化，汇总需要隐藏的结果。
  /***************************************************************************
    函数名称：FinalizeCardChanges
    功    能：完成牌变化。
    输入参数：state：战斗状态。
    返 回 值：无。
    说    明：由 BattleEventDispatcher 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void FinalizeCardChanges(const BattleState& state);

  /***************************************************************************
    函数名称：BuildBatch
    功    能：从当前待发布事件生成完整批次，不修改收集器。
    输入参数：stamp：本次将发布的战斗标记（新版本）。
    返 回 值：连续编号的BattleEvent列表。
    说    明：先检查溢出；若分配失败，待发布事件及上次序号仍不变。
   ***************************************************************************/
  std::vector<BattleEvent> BuildBatch(BattleViewStamp stamp) const;

  /***************************************************************************
    函数名称：CommitBatch
    功    能：提交已成功构造的批次，推进序号并释放缓冲。
    输入参数：无。
    返 回 值：无。
    说    明：仅在BuildBatch成功且期间没有Record时调用。
   ***************************************************************************/
  void CommitBatch() noexcept;

  /***************************************************************************
    函数名称：Discard
    功    能：丢弃尚未发布事件；查询最后已发布序号。
    输入参数：无。
    返 回 值：无。
    说    明：由 BattleEventDispatcher 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void Discard() noexcept;
  /***************************************************************************
    函数名称：lastPublished
    功    能：读取上一次已发布。
    输入参数：无。
    返 回 值：事件序号。
    说    明：直接访问成员 last_published_。
   ***************************************************************************/
  EventSequence lastPublished() const noexcept { return last_published_; }

 private:
  const ContentRegistry* content_ = nullptr;
  EventSequence last_published_ = 0;
  /***************************************************************************
    类型名称：PendingEvent
    功    能：记录待处理时产生的战斗事件。
    说    明：包含 data、reportHiddenCardChange 字段。
   ***************************************************************************/
  struct PendingEvent {
    BattleEventData data;
    bool reportHiddenCardChange = false;
  };
  std::vector<PendingEvent> pending_;
};

/***************************************************************************
  函数名称：SameIntent
  功    能：逐字段比较两个公开敌人意图。
  输入参数：a：第一个比较对象；b：可能为空的意图。
  返 回 值：相同时true。
  说    明：不比较内部策略对象或随机流；用于抑制无变化事件。
 ***************************************************************************/
bool SameIntent(const std::optional<EnemyIntent>& a,
                const std::optional<EnemyIntent>& b);

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BATTLE_EVENT_DISPATCHER_H_
