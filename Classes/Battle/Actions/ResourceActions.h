/***************************************************************************
  文件名称：ResourceActions.h
  功    能：处理能量、治疗、移除状态与常规抽牌数调整。
  调用关系：EffectResolver创建，ActionExecutor推进；TurnManager消费抽牌修正。
  说    明：所有写入在权威战斗线程发生；不依赖B、C或D。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_RESOURCE_ACTIONS_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_RESOURCE_ACTIONS_H_

#include <cstdint>
#include <optional>

#include "Battle/Actions/GameAction.h"
#include "Common/Ids.h"

namespace cts::battle {

/***************************************************************************
  类型名称：GainEnergyAction
  功    能：给指定存活玩家增加非负能量。
  说    明：不修改基础能量；溢出属于内容故障，不截断。
 ***************************************************************************/
class GainEnergyAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：GainEnergyAction
    功    能：保存回能目标和增量。
    输入参数：target：实体编号；amount：本次数值变化量。
    返 回 值：无。
    说    明：执行时检查能量上限。
   ***************************************************************************/
  GainEnergyAction(EntityId target, std::int32_t amount)
      : target_(target), amount_(amount) {}
  /***************************************************************************
    函数名称：advance
    功    能：在存活目标上应用实际回能并登记事件。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：目标死亡或增量为零时跳过，溢出时报告故障。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override;

 private:
  EntityId target_;
  std::int32_t amount_;
};

/***************************************************************************
  类型名称：HealAction
  功    能：治疗指定存活玩家，封顶于当前最大生命。
  说    明：不复活、不改变最大生命，不直接写永久冒险记录。
 ***************************************************************************/
class HealAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：HealAction
    功    能：保存治疗目标和请求量。
    输入参数：target：实体编号；amount：本次数值变化量。
    返 回 值：无。
    说    明：实际回复量按执行时的生命缺口计算。
   ***************************************************************************/
  HealAction(EntityId target, std::int32_t amount)
      : target_(target), amount_(amount) {}
  /***************************************************************************
    函数名称：advance
    功    能：计算实际恢复量并修改当前生命值。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：仅实际回复生命时登记治疗事件。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override;

 private:
  EntityId target_;
  std::int32_t amount_;
};

/***************************************************************************
  类型名称：RemoveStatusAction
  功    能：减少指定状态的绝对层数，或全部清除该状态。
  说    明：与施加减益不同，显式清除不会触发人工制品。
 ***************************************************************************/
class RemoveStatusAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：RemoveStatusAction
    功    能：保存状态移除请求。
    输入参数：target：实体编号；type：状态类型编号；count：本次处理的数量；source：操作来源，
              默认为 std::nullopt。
    返 回 值：无。
    说    明：来源用于判断是否受敌人转阶段保护限制。
   ***************************************************************************/
  RemoveStatusAction(EntityId target, StatusTypeId type,
                     std::optional<std::uint32_t> count,
                     std::optional<EntityId> source = std::nullopt)
      : target_(target), type_(type), count_(count), source_(source) {}
  /***************************************************************************
    函数名称：advance
    功    能：执行指定状态清除或减层。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：受转阶段保护的敌人忽略来自其他实体的清除。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override;

 private:
  EntityId target_;
  StatusTypeId type_;
  std::optional<std::uint32_t> count_;
  std::optional<EntityId> source_;
};

/***************************************************************************
  类型名称：AdjustNormalDrawAction
  功    能：修正本轮常规补牌请求数量。
  说    明：只在TurnStarting已初始化补牌请求时有效；不触发实际抽牌。
 ***************************************************************************/
class AdjustNormalDrawAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：AdjustNormalDrawAction
    功    能：保存常规抽牌数修正。
    输入参数：target：实体编号；delta：变化量。
    返 回 值：无。
    说    明：在轮初抽牌请求生效期间执行。
   ***************************************************************************/
  AdjustNormalDrawAction(EntityId target, std::int32_t delta)
      : target_(target), delta_(delta) {}
  /***************************************************************************
    函数名称：advance
    功    能：修改已初始化的常规补牌数量。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：完成、取消或故障。
    说    明：需已有待处理的常规抽牌请求，修正量允许为负。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override;

 private:
  EntityId target_;
  std::int32_t delta_;
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_RESOURCE_ACTIONS_H_
