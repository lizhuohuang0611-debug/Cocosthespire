#include "Content/Events/EventBenefits.h"

#include <cstdint>
#include <utility>
#include <vector>

#include "Content/CardCatalog.h"
#include "Core/Contracts/StatusIds.h"

namespace cts::content {
namespace {
using namespace cts::battle;
using Id = EventId;

// 按事件编号和选项分配稳定的战斗专用 ID；相同数值的不同来源也能同时装配。
constexpr std::uint32_t kRelicBase = 810000, kRuleBase = 820000;
// 事件编号从 1 起，保留个位给不依赖事件的单场开局收益。
constexpr std::uint32_t kCardEnergy = 1, kCardDraw = 2;

struct Benefit final : IContentRule {
  std::optional<EventId> event;
  std::uint32_t option;
  HookPoint point;
  PrimitiveEffectSpec reward;
  std::uint32_t lastRound;
  ContentRuleId rule{};
  RelicDefinition relic{};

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

  Benefit(EventId source, std::uint32_t choice, DragonRelicEffect effect)
      : Benefit(source, choice, HookPoint::BattleStarted, GainBlockSpec{}) {
    relic.hooks.clear();
    relic.dragonEffect = effect;
  }

  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (view.hook != point || !args.empty() || !view.stamp.round ||
        view.stamp.round > lastRound)
      return {};
    return {reward};
  }
};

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

void AppendCardBenefits(std::vector<battle::RelicDefinitionId>& relics,
                        int energy, int draw) {
  if (energy > 0)
    relics.insert(relics.end(), energy,
                  battle::RelicDefinitionId{kRelicBase + kCardEnergy});
  if (draw > 0)
    relics.insert(relics.end(), draw,
                  battle::RelicDefinitionId{kRelicBase + kCardDraw});
}

const battle::RelicDefinition* FindEventBenefit(battle::RelicDefinitionId id) {
  for (const auto& item : Benefits()) {
    if (item.relic.id == id) return &item.relic;
  }
  return nullptr;
}

const battle::IContentRule* FindEventBenefitRule(battle::ContentRuleId id) {
  for (const auto& item : Benefits()) {
    if (item.point != battle::HookPoint::BattleStarted && item.rule == id)
      return &item;
  }
  return nullptr;
}

}  // namespace cts::content
