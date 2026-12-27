/***************************************************************************
  文件名称：BattleEventDispatcher.h
  功    能：收集已经生效的值事件，在公开边界生成连续编号的批次。
  调用关系：BattleState 按值持有；规则层记录；BattleSystem 发布或丢弃。
  说    明：不执行行为、不调用 UI、不持有战斗状态引用；默认禁用。
            复制战斗用于预检时，事件缓冲也是独立副本。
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
  void RecordCardChange(CardChangedEvent data, bool reportHidden);

  /***************************************************************************
    函数名称：RecordCardMove / RecordCardPlayed
    功    能：依据当前实例和实际形态产生移牌、抽牌或出牌事件。
    输入参数：state、owner、id、from/to 或实际支付费用 cost。
    返 回 值：无。
    说    明：Hand→Resolving 由扣费后的 RecordCardPlayed 单独记录；
              Draw→Hand 只产生抽牌事件，不重复产生通用移牌事件。
   ***************************************************************************/
  void RecordCardMove(const BattleState& state, PlayerId owner,
                      CardInstanceId id, CardZone from, CardZone to, bool draw_event = true);
  /***************************************************************************
    函数名称：RecordChoiceRequested
    功    能：根据真实实例补齐选牌候选的值视图并记录一次选择事件。
    输入参数：state、choice。
    返 回 值：无。
    说    明：仅已签发候选，不公开抽牌堆顺序。
   ***************************************************************************/
  void RecordChoiceRequested(const BattleState& state, ChoiceView choice);
  void RecordCardPlayed(const BattleState& state, PlayerId owner,
                        CardInstanceId id, int cost);

  // Before numbering: preserve public changes and summarize opted-in hidden results.
  void FinalizeCardChanges(const BattleState& state);

  /***************************************************************************
    函数名称：BuildBatch
    功    能：从当前待发布事件生成完整批次，不修改收集器。
    输入参数：stamp：本次将发布的战斗标记（新版本）。
    返 回 值：连续编号的 BattleEvent 列表。
    说    明：先检查溢出；若分配失败，待发布事件及上次序号仍不变。
   ***************************************************************************/
  std::vector<BattleEvent> BuildBatch(BattleViewStamp stamp) const;

  /***************************************************************************
    函数名称：CommitBatch
    功    能：提交已成功构造的批次，推进序号并释放缓冲。
    输入参数：无。
    返 回 值：无。
    说    明：仅在 BuildBatch 成功且期间没有 Record 时调用。
   ***************************************************************************/
  void CommitBatch() noexcept;

  /***************************************************************************
    函数名称：Discard / lastPublished
    功    能：丢弃尚未发布事件；查询最后已发布序号。
    输入参数：无。
    返 回 值：Discard 无；lastPublished 为序号。
    说    明：故障不消耗公开事件序号，也不影响旧帧。
   ***************************************************************************/
  void Discard() noexcept;
  EventSequence lastPublished() const noexcept { return last_published_; }

 private:
  const ContentRegistry* content_ = nullptr;
  EventSequence last_published_ = 0;
  struct PendingEvent {
    BattleEventData data;
    bool reportHiddenCardChange = false;
  };
  std::vector<PendingEvent> pending_;
};

/***************************************************************************
  函数名称：SameIntent
  功    能：逐字段比较两个公开敌人意图。
  输入参数：a、b：可能为空的意图。
  返 回 值：相同时 true。
  说    明：不比较内部策略对象或随机流；用于抑制无变化事件。
 ***************************************************************************/
bool SameIntent(const std::optional<EnemyIntent>& a,
                const std::optional<EnemyIntent>& b);

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_BATTLE_EVENT_DISPATCHER_H_
