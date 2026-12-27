/***************************************************************************
  文件名称：ResourceActions.h
  功    能：声明回能、治疗、状态移除、常规抽牌修正行为。
  调用关系：EffectResolver 创建，ActionExecutor 推进；TurnManager 消费抽牌修正。
  说    明：所有写入在权威战斗线程发生；不依赖 B、C 或 D。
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
    函数名称：GainEnergyAction / advance
    功    能：保存目标与增量；执行时查找目标、检查并写入。
    输入参数：target、amount；context、恢复输入（不用）。
    返 回 值：构造无；推进结果。
    说    明：零增量与死亡目标正常跳过；实际回能记录事件。
   ***************************************************************************/
  GainEnergyAction(EntityId target, std::int32_t amount)
      : target_(target), amount_(amount) {}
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
    函数名称：HealAction / advance
    功    能：保存治疗量；执行时计算实际恢复量并发布事实。
    输入参数：target、amount；context、恢复输入（不用）。
    返 回 值：构造无；推进结果。
    说    明：满血或死亡目标不产生恢复事件。
   ***************************************************************************/
  HealAction(EntityId target, std::int32_t amount)
      : target_(target), amount_(amount) {}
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
    函数名称：RemoveStatusAction / advance
    功    能：保存待移除状态，调用 StatusSystem 执行。
    输入参数：target、type、count（空值表示全部）；context、恢复输入。
    返 回 值：构造无；推进结果。
    说    明：由 StatusSystem 统一维护状态记录与事件。
   ***************************************************************************/
  RemoveStatusAction(EntityId target, StatusTypeId type,
                     std::optional<std::uint32_t> count,
                     std::optional<EntityId> source = std::nullopt)
      : target_(target), type_(type), count_(count), source_(source) {}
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
  说    明：只在 TurnStarting 已初始化补牌请求时有效；不触发实际抽牌。
 ***************************************************************************/
class AdjustNormalDrawAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：AdjustNormalDrawAction / advance
    功    能：保存并应用有符号修正量。
    输入参数：target、delta；context、恢复输入。
    返 回 值：构造无；推进结果。
    说    明：最终请求由 TurnManager 封底为零，其他抽牌效果不受影响。
   ***************************************************************************/
  AdjustNormalDrawAction(EntityId target, std::int32_t delta)
      : target_(target), delta_(delta) {}
  StepResult advance(ActionContext& context, const ResumeInput&) override;

 private:
  EntityId target_;
  std::int32_t delta_;
};

}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_ACTIONS_RESOURCE_ACTIONS_H_
