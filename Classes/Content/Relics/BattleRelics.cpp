#include "Content/Relics/BattleRelics.h"

#include <cstdint>
#include <utility>
#include <vector>

#include "Content/Relics/RelicCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Core/Contracts/StatusIds.h"

namespace cts::content {
namespace {
using namespace cts::battle;

constexpr ContentRuleId kRoundBlock{5001}, kBlockIfNone{5002}, kHandBlock{5003}, kEmptyDraw{5004};

struct DrawOnEmpty final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view, const std::vector<std::int32_t>& args) const override {
    // 只在一次有效手牌出牌及其派生动作全部结束后检查一次；抽空不触发递归。
    if (view.hook != HookPoint::CardResolved || !args.empty() || !view.ownHand.empty()) return {};
    return {{TargetBinding::Actor, DrawCardsSpec{1}}};
  }
};

PrimitiveEffectSpec Enemies(StatusTypeId status, int stacks) {
  return {TargetBinding::AllLivingEnemies, ApplyStatusSpec{status, stacks}};
}

struct RoundBlock final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view, const std::vector<std::int32_t>& args) const override {
    if (view.hook != HookPoint::TurnStarting || args.size() != 2 || args[0] <= 0 ||
        view.stamp.round != static_cast<std::uint32_t>(args[0]) || args[1] <= 0) return {};
    return {{TargetBinding::Actor, GainBlockSpec{args[1]}}};
  }
};

struct BlockIfNone final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view, const std::vector<std::int32_t>& args) const override {
    if (view.hook != HookPoint::TurnEnding || args.size() != 1 || args[0] <= 0) return {};
    for (const auto& owner : view.combatants) {
      if (owner.id == view.actor && owner.block == 0) {
        return {{TargetBinding::Actor, GainBlockSpec{args[0]}}};
      }
    }
    return {};
  }
};

struct HandBlock final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view, const std::vector<std::int32_t>& args) const override {
    if (view.hook != HookPoint::TurnEnding || !args.empty() || view.ownHand.empty()) return {};
    return {{TargetBinding::Actor, GainBlockSpec{static_cast<std::int32_t>(view.ownHand.size())}}};
  }
};

RelicDefinition On(RelicDefinitionId id, HookPoint point, EffectSpec effect, int priority = 0) {
  return {id, {{point, priority, {std::move(effect)}}}};
}
}  // namespace

const battle::RelicDefinition* FindBattleRelic(battle::RelicDefinitionId id) {
  static const RelicDefinition relics[] = {
      On(CommonRelic(1), HookPoint::TurnStarting, CustomEffectSpec{kRoundBlock, {1, 10}}),
      On(CommonRelic(2), HookPoint::BattleStarted, PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{2}}),
      // 斗篷扣先给盾，奥利哈钢再读取当前格挡，不依赖获得顺序。
      On(CommonRelic(9), HookPoint::TurnEnding, CustomEffectSpec{kBlockIfNone, {6}}, 10),
      On(CommonRelic(15), HookPoint::BattleStarted,
         PrimitiveEffectSpec{TargetBinding::Actor, ApplyStatusSpec{kStrengthStatus, 1}}),
      On(CommonRelic(21), HookPoint::BattleStarted, Enemies(kVulnerableStatus, 1)),
      On(CommonRelic(27), HookPoint::BattleStarted, Enemies(kWeakStatus, 1)),
      On(kTwistedFunnel, HookPoint::BattleStarted, Enemies(kPoisonStatus, 4)),
      {BossRelicId(StageBoss::Minotaur, 2), {{HookPoint::BattleStarted, 0, {
          PrimitiveEffectSpec{TargetBinding::Actor, ApplyStatusSpec{kStrengthStatus, 4}},
          Enemies(kStrengthStatus, 2)}}}},
      On(UncommonRelic(2), HookPoint::TurnStarting, CustomEffectSpec{kRoundBlock, {2, 14}}),
      On(RareRelic(1), HookPoint::CardResolved, CustomEffectSpec{kEmptyDraw, {}}),
      On(RareRelic(10), HookPoint::TurnEnding, CustomEffectSpec{kHandBlock, {}}),
      On(RareRelic(13), HookPoint::TurnStarting, CustomEffectSpec{kRoundBlock, {3, 18}})};
  for (const auto& relic : relics) {
    if (relic.id == id) return &relic;
  }
  return nullptr;
}

const battle::IContentRule* FindRelicRule(battle::ContentRuleId id) {
  static const RoundBlock roundBlock;
  static const BlockIfNone blockIfNone;
  static const HandBlock handBlock;
  static const DrawOnEmpty drawOnEmpty;
  if (id == kEmptyDraw) return &drawOnEmpty;
  if (id == kRoundBlock) return &roundBlock;
  if (id == kBlockIfNone) return &blockIfNone;
  if (id == kHandBlock) return &handBlock;
  return nullptr;
}

}  // namespace cts::content
