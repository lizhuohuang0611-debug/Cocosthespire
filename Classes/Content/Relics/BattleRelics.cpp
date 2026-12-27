#include "Content/Relics/BattleRelics.h"

#include <cstdint>
#include <utility>
#include <vector>

#include "Content/CardCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/RelicCatalog.h"
#include "Core/Contracts/StatusIds.h"

namespace cts::content {
namespace {
using namespace cts::battle;

constexpr ContentRuleId kRoundBlock{5001}, kBlockIfNone{5002}, kHandBlock{5003},
    kEmptyDraw{5004};
constexpr ContentRuleId kWhiteRobe{5005}, kRampart{5006}, kNormalDraw{5007},
    kGiantPillow{5008};
constexpr ContentRuleId kSnakeEye{5009}, kBell{5011};  // 5010 为初始遗物心眼。

struct WhiteRobe final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (!args.empty() || view.hook != HookPoint::TurnStarting ||
        (view.stamp.round != 1 && view.stamp.round != 2))
      return {};
    return {{TargetBinding::Actor, GainEnergySpec{2}}};
  }
};

struct Rampart final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    // 只看本人清盾前的快照，不能计入其他轮初钩子刚获得的格挡。
    if (!args.empty() || view.hook != HookPoint::TurnStarting ||
        view.stamp.round < 2 || view.blockBeforeTurn < 5)
      return {};
    return {{TargetBinding::Actor, GainEnergySpec{1}}};
  }
};

struct NormalDraw final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    // 参数分别为首轮、后续轮的正常抽牌修正；核心合并修正后统一封底。
    if (args.size() != 2 || view.hook != HookPoint::TurnStarting ||
        !view.stamp.round)
      return {};
    const auto delta = view.stamp.round == 1 ? args[0] : args[1];
    if (!delta) return {};
    return {{TargetBinding::Actor, AdjustNormalDrawSpec{delta}}};
  }
};

struct SnakeEye final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (!args.empty() || view.hook != HookPoint::AfterNormalDraw ||
        view.stamp.round % 3 != 1)
      return {};
    return {{TargetBinding::Actor,
             GenerateCardsSpec{{{CardId(CardPool::Special, 6), false}}, 1}}};
  }
};

struct Bell final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (!args.empty() || view.hook != HookPoint::AfterNormalDraw ||
        view.stamp.round < 2)
      return {};
    return {{TargetBinding::Actor, DrawCardsSpec{2}}};
  }
};

struct GiantPillow final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (!args.empty() || view.hook != HookPoint::TurnEnding ||
        view.roundHistory.cardsPlayed > 4)
      return {};
    return {{TargetBinding::Actor, GainBlockSpec{10}}};
  }
};

struct DrawOnEmpty final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    // 只在一次有效手牌出牌及其派生动作全部结束后检查一次；抽空不触发递归。
    if (view.hook != HookPoint::CardResolved || !args.empty() ||
        !view.ownHand.empty())
      return {};
    return {{TargetBinding::Actor, DrawCardsSpec{1}}};
  }
};

PrimitiveEffectSpec Enemies(StatusTypeId status, int stacks) {
  return {TargetBinding::AllLivingEnemies, ApplyStatusSpec{status, stacks}};
}

struct RoundBlock final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (view.hook != HookPoint::TurnStarting || args.size() != 2 ||
        args[0] <= 0 ||
        view.stamp.round != static_cast<std::uint32_t>(args[0]) || args[1] <= 0)
      return {};
    return {{TargetBinding::Actor, GainBlockSpec{args[1]}}};
  }
};

struct BlockIfNone final : IContentRule {
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (view.hook != HookPoint::TurnEnding || args.size() != 1 || args[0] <= 0)
      return {};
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
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    if (view.hook != HookPoint::TurnEnding || !args.empty() ||
        view.ownHand.empty())
      return {};
    return {{TargetBinding::Actor,
             GainBlockSpec{static_cast<std::int32_t>(view.ownHand.size())}}};
  }
};

RelicDefinition On(RelicDefinitionId id, HookPoint point, EffectSpec effect,
                   int priority = 0) {
  return {id, {{point, priority, {std::move(effect)}}}};
}

RelicDefinition BossEnergy(std::uint8_t number) {
  return On(GeneralBossRelicId(number), HookPoint::TurnStarting,
            PrimitiveEffectSpec{TargetBinding::Actor, GainEnergySpec{1}});
}
}  // namespace

const battle::RelicDefinition* FindBattleRelic(battle::RelicDefinitionId id) {
  static const RelicDefinition relics[] = {
      On(CommonRelic(1), HookPoint::TurnStarting,
         CustomEffectSpec{kRoundBlock, {1, 10}}),
      On(CommonRelic(2), HookPoint::BattleStarted,
         PrimitiveEffectSpec{TargetBinding::Actor, DrawCardsSpec{2}}),
      // 斗篷扣先给盾，奥利哈钢再读取当前格挡，不依赖获得顺序。
      On(CommonRelic(9), HookPoint::TurnEnding,
         CustomEffectSpec{kBlockIfNone, {6}}, 10),
      On(CommonRelic(15), HookPoint::BattleStarted,
         PrimitiveEffectSpec{TargetBinding::Actor,
                             ApplyStatusSpec{kStrengthStatus, 1}}),
      On(CommonRelic(21), HookPoint::BattleStarted,
         Enemies(kVulnerableStatus, 1)),
      On(CommonRelic(27), HookPoint::BattleStarted, Enemies(kWeakStatus, 1)),
      On(kTwistedFunnel, HookPoint::BattleStarted, Enemies(kPoisonStatus, 4)),
      // 这些正式事件遗物的触发点由 EventRelicRuntime 装配，无需声明通用静态效果。
      {RelicDefinitionId{4001}, {}},
      {RelicDefinitionId{4002}, {}},
      {RelicDefinitionId{4003}, {}},
      {RelicDefinitionId{4004}, {}},
      {RelicDefinitionId{4005}, {}},
      {RelicDefinitionId{4007}, {}},
      // 空冠仍由房主在首次单段穿盾 >= 15 时沿既有路径结算。
      {RelicDefinitionId{4008}, {}, DragonRelicEffect::None, true},
      {RelicDefinitionId{4009}, {}},
      On(BossRelicId(StageBoss::Medusa, 1), HookPoint::AfterNormalDraw,
         CustomEffectSpec{kSnakeEye, {}}),
      {BossRelicId(StageBoss::Medusa, 2),
       {{HookPoint::TurnStarting,
         0,
         {PrimitiveEffectSpec{TargetBinding::Actor, GainEnergySpec{1}},
          CustomEffectSpec{kNormalDraw, {-1, 0}}}}}},
      On(BossRelicId(StageBoss::Giant, 1), HookPoint::TurnStarting,
         CustomEffectSpec{kRampart, {}}),
      // 首轮减正常抽牌；后续与蛇瞳同优先级，按获得顺序生成或额外抽牌。
      {BossRelicId(StageBoss::Giant, 2),
       {{HookPoint::TurnStarting, 0, {CustomEffectSpec{kNormalDraw, {-1, 0}}}},
        {HookPoint::AfterNormalDraw, 0, {CustomEffectSpec{kBell, {}}}}}},
      On(BossRelicId(StageBoss::Giant, 3), HookPoint::TurnEnding,
         CustomEffectSpec{kGiantPillow, {}}),
      On(BossRelicId(StageBoss::Angel, 3), HookPoint::TurnStarting,
         CustomEffectSpec{kWhiteRobe, {}}),
      // 诅咒钥匙的战斗回能与实际开箱的入组代价分开执行。
      BossEnergy(1),
      BossEnergy(2),
      BossEnergy(3),
      BossEnergy(4),
      BossEnergy(5),
      BossEnergy(8),
      BossEnergy(18),
      {GeneralBossRelicId(6),
       {{HookPoint::BattleStarted, 0, {Enemies(kStrengthStatus, 1)}},
        {HookPoint::TurnStarting,
         0,
         {PrimitiveEffectSpec{TargetBinding::Actor, GainEnergySpec{1}}}}}},
      {BossRelicId(StageBoss::Minotaur, 2),
       {{HookPoint::BattleStarted,
         0,
         {PrimitiveEffectSpec{TargetBinding::Actor,
                              ApplyStatusSpec{kStrengthStatus, 4}},
          Enemies(kStrengthStatus, 2)}}}},
      On(UncommonRelic(2), HookPoint::TurnStarting,
         CustomEffectSpec{kRoundBlock, {2, 14}}),
      On(RareRelic(1), HookPoint::CardResolved,
         CustomEffectSpec{kEmptyDraw, {}}),
      On(RareRelic(10), HookPoint::TurnEnding,
         CustomEffectSpec{kHandBlock, {}}),
      On(RareRelic(13), HookPoint::TurnStarting,
         CustomEffectSpec{kRoundBlock, {3, 18}})};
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
  static const WhiteRobe whiteRobe;
  static const Rampart rampart;
  static const NormalDraw normalDraw;
  static const SnakeEye snakeEye;
  static const Bell bell;
  static const GiantPillow giantPillow;
  if (id == kSnakeEye) return &snakeEye;
  if (id == kBell) return &bell;
  if (id == kWhiteRobe) return &whiteRobe;
  if (id == kRampart) return &rampart;
  if (id == kNormalDraw) return &normalDraw;
  if (id == kGiantPillow) return &giantPillow;
  if (id == kEmptyDraw) return &drawOnEmpty;
  if (id == kRoundBlock) return &roundBlock;
  if (id == kBlockIfNone) return &blockIfNone;
  if (id == kHandBlock) return &handBlock;
  return nullptr;
}

}  // namespace cts::content
