/***************************************************************************
  文件名称：EventBenefits.cpp
  功    能：实现把事件收益转换为战斗配置及特殊规则。
  调用关系：AdventureRewards、AdventureRun、BattleContent 引用本文件的实现，
            主要使用 CardCatalog、StatusIds 中的声明。
  说    明：对应 EventBenefits.h 的接口，文件内辅助逻辑服务于把事件收益转换为战斗配置及特殊规则。
 ***************************************************************************/
#include "Content/Events/EventBenefits.h"

#include <cstdint>
#include <utility>
#include <vector>

#include "Content/CardCatalog.h"
#include "Core/Contracts/StatusIds.h"

namespace cts::content {
namespace {
using namespace cts::battle;
/***************************************************************************
  类型名称：Id
  功    能：为编号定义类型别名。
  说    明：对应 EventId，用于游戏内容中的编号。
 ***************************************************************************/
using Id = EventId;

// 按事件编号和选项分配稳定的战斗专用 ID；相同数值的不同来源也能同时装配。
constexpr std::uint32_t kRelicBase = 810000, kRuleBase = 820000;
// 事件编号从 1 起，保留个位给不依赖事件的单场开局收益。
constexpr std::uint32_t kCardEnergy = 1, kCardDraw = 2;

/***************************************************************************
  类型名称：Benefit
  功    能：保存收益相关的事件、选项、位置。
  说    明：继承 IContentRule，实现 evaluate。
 ***************************************************************************/
struct Benefit final : IContentRule {
  std::optional<EventId> event;
  std::uint32_t option;
  HookPoint point;
  PrimitiveEffectSpec reward;
  std::uint32_t lastRound;
  ContentRuleId rule{};
  RelicDefinition relic{};

  /***************************************************************************
    函数名称：Benefit
    功    能：初始化 Benefit 对象，接收来源、选择、钩子。
    输入参数：source：操作来源；choice：本次选择；hook：当前触发的钩子；effect：当前效果；
              rounds：轮次，默认为 1；target：效果作用的目标，
              默认为 TargetBinding::Actor。
    返 回 值：无。
    说    明：处理过程中调用 event.value_or。
   ***************************************************************************/
  Benefit(std::optional<EventId> source, std::uint32_t choice, HookPoint hook,
          PrimitiveEffect effect, std::uint32_t rounds = 1,
          TargetBinding target = TargetBinding::Actor)
      : event(source),
        option(choice),
        point(hook),
        reward{target, std::move(effect)},
        lastRound(rounds) {
    const auto key =
        static_cast<std::uint32_t>(event.value_or(EventId{})) * 10u + option;
    relic.id = RelicDefinitionId{kRelicBase + key};
    // 真正的开战状态直接交给核心；格挡和能量要等清盾、恢复基础能量之后再发。
    if (point == HookPoint::BattleStarted) {
      relic.hooks.push_back({point, 0, {reward}});
    } else {
      rule = ContentRuleId{kRuleBase + key};
      relic.hooks.push_back({point, 0, {CustomEffectSpec{rule, {}}}});
    }
  }

  /***************************************************************************
    函数名称：Benefit
    功    能：初始化 Benefit 对象，接收来源、选择、效果。
    输入参数：source：事件编号；choice：本次选择；effect：当前效果。
    返 回 值：无。
    说    明：清空已有记录后再处理后续数据。
   ***************************************************************************/
  Benefit(EventId source, std::uint32_t choice, DragonRelicEffect effect)
      : Benefit(source, choice, HookPoint::BattleStarted, GainBlockSpec{}) {
    relic.hooks.clear();
    relic.dragonEffect = effect;
  }

  /***************************************************************************
    函数名称：evaluate
    功    能：根据效果上下文计算基础效果序列。
    输入参数：view：待补充的公开视图；args：32 位有符号整数列表参数。
    返 回 值：按执行顺序组织的效果规格列表。
    说    明：由调用方解释生成的规格并执行实际结算。
   ***************************************************************************/
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (view.hook != point || !args.empty() || !view.stamp.round ||
        view.stamp.round > lastRound)
      return {};
    return {reward};
  }
};

/***************************************************************************
  函数名称：Benefits
  功    能：获取收益信息。
  输入参数：无。
  返 回 值：自动的引用。
  说    明：处理过程中调用 CardId。
 ***************************************************************************/
const auto& Benefits() {
  // 额外抽牌不改变正常补牌量；两者由核心分别统计，且都受实际手牌上限约束。
  static const Benefit items[] = {
      {std::nullopt, kCardEnergy, HookPoint::TurnStarting, GainEnergySpec{1}},
      {std::nullopt, kCardDraw, HookPoint::AfterNormalDraw, DrawCardsSpec{1}},
      {Id::T04, 2, HookPoint::TurnStarting, GainBlockSpec{8}},
      {Id::T05, 2, HookPoint::TurnStarting, GainBlockSpec{10}},
      {Id::T11, 1, HookPoint::BattleStarted,
       CardTriggerSpec{CardTiming::Shuffled, CardResponse::Draw, 2,
                       CardClass::Other, 1, 0, true}},
      {Id::T15, 0, HookPoint::BattleStarted,
       ApplyStatusSpec{kStrengthStatus, 1}},
      {Id::T20, 1, HookPoint::AfterNormalDraw, DrawCardsSpec{2}},
      {Id::T22, 1, HookPoint::TurnStarting, GainBlockSpec{6}},
      {Id::Y04, 0, HookPoint::TurnStarting, GainEnergySpec{1}},
      {Id::Y05, 1, HookPoint::TurnStarting, GainBlockSpec{5}},
      {Id::Y07, 1, HookPoint::AfterNormalDraw,
       PileOperationSpec{PileOperation::FetchSkills, 1}},
      {Id::Z01, 1, HookPoint::TurnStarting, GainEnergySpec{1}, 2},
      {Id::Z06, 1, HookPoint::BattleStarted,
       ApplyStatusSpec{kArtifactStatus, 1}},
      {Id::Z07, 0, HookPoint::AfterNormalDraw, DrawCardsSpec{3}},
      {Id::Z07, 1, HookPoint::BattleStarted,
       CardTriggerSpec{CardTiming::PaidFixedCard, CardResponse::Energy, 2,
                       CardClass::Other, 1, 0, true}},
      {Id::D02, 1, HookPoint::TurnStarting, GainBlockSpec{8}},
      {Id::D05, 1, HookPoint::BattleStarted, ApplyStatusSpec{kWeakStatus, 1}, 1,
       TargetBinding::AllLivingEnemies},
      {Id::D06, 1, HookPoint::TurnStarting,
       CardTriggerSpec{CardTiming::Immediate, CardResponse::ReplayFirstAttack,
                       1}},
      {Id::D07, 1, HookPoint::BattleStarted,
       ApplyStatusSpec{kArtifactStatus, 2}},
      {Id::F01, 0, HookPoint::TurnStarting, GainEnergySpec{2}},
      {Id::F01, 1, DragonRelicEffect::G2Shield},
      {Id::F02, 0, HookPoint::AfterNormalDraw,
       GenerateCardsSpec{{{CardId(CardPool::Special, 3), false}}}},
      {Id::F02, 1, DragonRelicEffect::Seal},
      {Id::F03, 0, DragonRelicEffect::W1Shield},
      {Id::F03, 1, DragonRelicEffect::EndHandGuard},
      {Id::F04, 0, HookPoint::BattleStarted,
       ApplyStatusSpec{kArtifactStatus, 1}},
      {Id::F04, 1, HookPoint::BattleStarted,
       ApplyStatusSpec{kStrengthStatus, 2}},
      {Id::F05, 0, HookPoint::BattleStarted,
       GenerateCardsSpec{{{CardId(CardPool::Colorless, 10), true}}}},
      {Id::F05, 1, HookPoint::BattleStarted,
       GenerateCardsSpec{{{CardId(CardPool::Colorless, 12), false}}}},
  };
  return items;
}
}  // namespace

/***************************************************************************
  函数名称：EventBenefitRelic
  功    能：取得事件收益遗物。
  输入参数：id：事件编号；option：选项下标；dragon：是否为巨龙战。
  返 回 值：遗物定义编号，未取得结果时为空。
  说    明：处理过程中调用 Benefits。
 ***************************************************************************/
std::optional<battle::RelicDefinitionId> EventBenefitRelic(EventId id,
                                                           std::size_t option,
                                                           bool dragon) {
  if (!dragon && id >= EventId::F01 && id <= EventId::F05) return std::nullopt;
  for (const auto& item : Benefits()) {
    if (item.event == id && item.option == option) return item.relic.id;
  }
  // T12-1 在胜利写回时兑现。没有对应触发点、选牌或生成牌能力的分支不发占位遗物。
  return std::nullopt;
}

/***************************************************************************
  函数名称：AppendCardBenefits
  功    能：追加牌收益。
  输入参数：relics：遗物；energy：能量；draw：抽牌。
  返 回 值：无。
  说    明：用于游戏内容中的把事件收益转换为战斗配置及特殊规则。
 ***************************************************************************/
void AppendCardBenefits(std::vector<battle::RelicDefinitionId>& relics,
                        int energy, int draw) {
  if (energy > 0)
    relics.insert(relics.end(), energy,
                  battle::RelicDefinitionId{kRelicBase + kCardEnergy});
  if (draw > 0)
    relics.insert(relics.end(), draw,
                  battle::RelicDefinitionId{kRelicBase + kCardDraw});
}

/***************************************************************************
  函数名称：FindEventBenefit
  功    能：查找事件收益。
  输入参数：id：遗物定义编号。
  返 回 值：遗物及其触发配置指针，未找到时返回 nullptr。
  说    明：处理过程中调用 Benefits。
 ***************************************************************************/
const battle::RelicDefinition* FindEventBenefit(battle::RelicDefinitionId id) {
  for (const auto& item : Benefits()) {
    if (item.relic.id == id) return &item.relic;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：FindEventBenefitRule
  功    能：查找事件收益规则。
  输入参数：id：待定位的内容规则编号。
  返 回 值：I内容规则指针，未找到时返回 nullptr。
  说    明：处理过程中调用 Benefits。
 ***************************************************************************/
const battle::IContentRule* FindEventBenefitRule(battle::ContentRuleId id) {
  for (const auto& item : Benefits()) {
    if (item.point != battle::HookPoint::BattleStarted && item.rule == id)
      return &item;
  }
  return nullptr;
}

}  // namespace cts::content
