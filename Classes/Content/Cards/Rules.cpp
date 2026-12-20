/***************************************************************************
  规则只读执行时视图，返回基础规格。伤害修正、死亡、抽牌和归堆仍由 core 结算。
 ***************************************************************************/
#include "Content/Cards/Definitions.h"

#include <algorithm>
#include <limits>

namespace cts::content::cards {
namespace {
using namespace cts::battle;

const CombatantView* Find(const EffectReadView& view, EntityId id) {
  const auto it = std::find_if(view.combatants.begin(), view.combatants.end(),
                               [id](const auto& item) { return item.id == id; });
  return it == view.combatants.end() ? nullptr : &*it;
}

int Stacks(const CombatantView* target, StatusTypeId type) {
  if (target && target->hp > 0) {
    for (const auto& status : target->statuses) {
      if (status.type == type) return status.stacks;
    }
  }
  return 0;
}

// 出牌已经离手，按定义而非牌名或费用识别其余手牌（包含升级与重复实例）。
int CountInHand(const EffectReadView& view, CardKind kind) {
  return static_cast<int>(std::count_if(view.ownHand.begin(), view.ownHand.end(),
      [kind](const auto& card) {
        const auto* info = FindCardInfo(card.definition);
        return info && info->kind == kind;
      }));
}

// 以项目卡池的稳定编号标记打击，不从本地化显示名推断。重复副本逐张计数。
bool IsStrike(const CardView& card) {
  switch (card.definition) {
    case CardId(CardPool::Ironclad, 1):
    case CardId(CardPool::Ironclad, 108):
    case CardId(CardPool::Ironclad, 109):
    case CardId(CardPool::Ironclad, 110):
    case CardId(CardPool::Ironclad, 113):
    case CardId(CardPool::Ironclad, 201):
    case CardId(CardPool::Silent, 1):
    case CardId(CardPool::Silent, 104):
    case CardId(CardPool::Ronin, 1):
    case CardId(CardPool::Ronin, 108):
    case CardId(CardPool::Ronin, 110):
    case CardId(CardPool::Ronin, 203):
    case CardId(CardPool::Ronin, 205):
    case CardId(CardPool::Colorless, 27):
    case CardId(CardPool::Colorless, 48):
    case CardId(CardPool::Colorless, 53):
      return true;
    default:
      return false;
  }
}

// 统一检查数值范围，超出 int32 时交由核心的负值校验拒绝。
int Amount(std::uint64_t value) {
  return value <= std::numeric_limits<std::int32_t>::max() ? static_cast<int>(value) : -1;
}

// 参数为 [基础值, 每单位增量]。
int Scaled(const std::vector<std::int32_t>& args, std::int64_t units) {
  const auto value = args[0] + args[1] * units;
  if (value > std::numeric_limits<std::int32_t>::max()) return -1;
  return static_cast<int>(std::max<std::int64_t>(value, 0));
}

class CardRule final : public IContentRule {
 public:
  CardRule(Rule rule, std::size_t arity) : rule_(rule), arity_(arity) {}
  ContentRuleId id() const { return static_cast<ContentRuleId>(rule_); }

  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view, const std::vector<std::int32_t>& args) const override {
    if (args.size() != arity_ || std::any_of(args.begin(), args.end(), [](int n) { return n < 0; })) {
      return {};
    }
    const auto* actor = Find(view, view.actor);
    const auto* enemy = view.targets.size() == 1 ? Find(view, view.targets.front()) : nullptr;
    const int vulnerable = Stacks(enemy, kVulnerableStatus);
    const int focus = Stacks(actor, kFocusStatus);
    switch (rule_) {
      case Rule::BlockDamage:
        if (actor) return {Hit(actor->block)};
        break;
      case Rule::DoubleVulnerable:
        if (vulnerable) return {Give(kVulnerableStatus, vulnerable)};
        break;
      case Rule::VulnerableDamage:
        return {Hit(Scaled(args, vulnerable))};
      case Rule::ExtraHitIfVulnerable:
        if (vulnerable) return {Hit(args[0])};
        break;
      case Rule::StrengthBlock: {
        const auto strength = static_cast<std::int64_t>(Stacks(actor, kStrengthStatus)) +
                              Stacks(actor, kTemporaryStrengthStatus);
        return {Block(Scaled(args, strength))};
      }
      case Rule::VulnerableStrength:
        if (vulnerable) return {Gain(kStrengthStatus, vulnerable)};
        break;
      case Rule::ContinueOnAttack:
      case Rule::BlockOnDrawnSkill:
        if (!view.lastDrawnCards.empty()) {
          const auto* last = FindCardInfo(view.lastDrawnCards.back().definition);
          if (rule_ == Rule::ContinueOnAttack && last && last->kind == Attack) return {Draw(1)};
          if (rule_ == Rule::BlockOnDrawnSkill && last && last->kind == Skill) return {Block(args[0])};
        }
        break;
      case Rule::ExhaustDamage:
        return {Hit(Amount(args[0] + static_cast<std::uint64_t>(args[1]) * view.ownExhaustCount))};
      case Rule::ExhaustThreshold:
        if (view.ownExhaustCount >= static_cast<std::size_t>(args[0])) return {HitAll(args[1])};
        break;
      case Rule::AllyBlock:
        if (actor) return {{TargetBinding::CommandPlayer, GainBlockSpec{actor->block}}};
        break;
      case Rule::ExtraHitsAfterHpLoss:
        if (view.roundHistory.hpLost) {
          return std::vector<PrimitiveEffectSpec>(args[1], Hit(args[0]));
        }
        break;
      case Rule::BlockAfterExhaust:
        if (view.roundHistory.cardsExhausted) return {Block(args[0])};
        break;
      case Rule::StrikeDamage: {
        // 结算中的完美打击已离手，本身单独计一次。
        std::int64_t count = 1;
        for (const auto* pile : {&view.ownHand, &view.ownDraw, &view.ownDiscard, &view.ownExhaust}) {
          count += std::count_if(pile->begin(), pile->end(), IsStrike);
        }
        return {Hit(Scaled(args, count))};
      }
      case Rule::RoundDiscardDamage: {
        const int discarded = Amount(view.roundHistory.cardsDiscarded);
        return {Hit(discarded < 0 ? -1 : Scaled(args, discarded))};
      }
      case Rule::BattleDrawDamage: {
        // 按本人本场实抽计数，包含开场额外抽牌；不把检索、置顶或抽牌请求计入。
        const auto& history = view.battleHistory;
        constexpr auto limit = std::numeric_limits<std::int32_t>::max();
        if (history.normalDrawn >= limit || history.extraDrawn >= limit - history.normalDrawn) {
          return {Hit(-1)};  // 交由核心拒绝，避免无符号加法回绕。
        }
        return {Hit(Amount(1 + history.normalDrawn + history.extraDrawn))};
      }
      case Rule::PoisonIfPoisoned:
        if (Stacks(enemy, kPoisonStatus) > 0) return {Give(kPoisonStatus, args[0])};
        break;
      case Rule::HitsPerSkill:
        // 零段返回空列表；不能用一段 0 基础伤害代替，否则力量仍会加伤。
        return std::vector<PrimitiveEffectSpec>(CountInHand(view, Skill), Hit(args[0]));
      case Rule::HandPenalty:
        return {Hit(Scaled(args, -static_cast<int>(view.ownHand.size())))};
      case Rule::EnemyPoisonBlock: {
        std::uint64_t poison = 0;
        for (const auto& target : view.enemies) poison += Stacks(&target, kPoisonStatus);
        return {Block(Amount(poison))};
      }
      case Rule::FocusBlock:
        return {Block(focus)};
      case Rule::HitWithoutFocus:
        if (!focus) return {Hit(args[0])};
        break;
      case Rule::FocusPenalty:
        return {Block(std::max(0, args[0] - focus))};
      case Rule::FocusOnKill:
        if (enemy && view.lastDamage && view.lastDamage->target == enemy->id &&
            view.lastDamage->killed) return {Gain(kFocusStatus, args[0])};
        break;
      case Rule::DrawOnRend:
        if (Stacks(enemy, kRendStatus)) return {Draw(static_cast<std::uint32_t>(args[0]))};
        break;
      case Rule::GainWithoutFocus:
        if (!focus) return {Gain(kFocusStatus, args[0])};
        break;
      case Rule::SpendFocus: {
        const auto spent = std::min(focus, args[0]);
        if (spent) return {Remove(kFocusStatus, spent),
                           Block(Amount(static_cast<std::uint64_t>(spent) * args[1]))};
        break;
      }
      case Rule::ConvertFocus:
        if (focus) return {Remove(kFocusStatus), Gain(kStrengthStatus, focus)};
        break;
      case Rule::DrawnEnergy: {
        std::uint64_t energy = 0;
        for (const auto& card : view.lastDrawnCards) energy += std::max(card.energyCost, 0);
        return {Energy(Amount(energy))};
      }
      case Rule::EmptyHandBonus:
        if (view.ownHand.empty()) return {Draw(static_cast<std::uint32_t>(args[0])), Energy(args[0])};
        break;
      case Rule::PriorPlays: {
        // P6 已登记本次成功付费的出牌。按本人的整场次数计，不计本次。
        const auto played = view.battleHistory.cardsPlayed;
        return {Hit(Amount(played ? played - 1 : 0))};
      }
      case Rule::DrawWithoutAttack:
        if (!CountInHand(view, Attack)) return {Draw(static_cast<std::uint32_t>(args[0]))};
        break;
      case Rule::DebuffDamage: {
        // 与 P6 的人工制品分类一致，负属性按独立状态 ID 计种，不数层数。
        const int types = (vulnerable > 0) + (Stacks(enemy, kWeakStatus) > 0) +
                          (Stacks(enemy, kPoisonStatus) > 0) + (Stacks(enemy, kFrailStatus) > 0) +
                          (Stacks(enemy, kRendStatus) > 0) + (Stacks(enemy, kStrengthStatus) < 0) +
                          (Stacks(enemy, kDexterityStatus) < 0) +
                          (Stacks(enemy, kTemporaryStrengthStatus) < 0) +
                          (Stacks(enemy, kTemporaryDexterityStatus) < 0);
        return {Hit(Scaled(args, types))};
      }
    }
    return {};
  }

 private:
  Rule rule_;
  std::size_t arity_;
};

const CardRule kRules[] = {
    {Rule::BlockDamage, 0}, {Rule::DoubleVulnerable, 0}, {Rule::VulnerableDamage, 2},
    {Rule::ExtraHitIfVulnerable, 1}, {Rule::StrengthBlock, 2}, {Rule::VulnerableStrength, 0},
    {Rule::ContinueOnAttack, 0}, {Rule::PoisonIfPoisoned, 1}, {Rule::HitsPerSkill, 1},
    {Rule::HandPenalty, 2}, {Rule::ExhaustDamage, 2}, {Rule::ExhaustThreshold, 2},
    {Rule::AllyBlock, 0}, {Rule::ExtraHitsAfterHpLoss, 2}, {Rule::BlockAfterExhaust, 1},
    {Rule::StrikeDamage, 2}, {Rule::BlockOnDrawnSkill, 1}, {Rule::EnemyPoisonBlock, 0},
    {Rule::BattleDrawDamage, 0}, {Rule::RoundDiscardDamage, 2},
    {Rule::FocusBlock, 0}, {Rule::HitWithoutFocus, 1}, {Rule::FocusPenalty, 1},
    {Rule::FocusOnKill, 1}, {Rule::DrawOnRend, 1}, {Rule::GainWithoutFocus, 1},
    {Rule::SpendFocus, 2}, {Rule::ConvertFocus, 0}, {Rule::DrawnEnergy, 0},
    {Rule::DrawWithoutAttack, 1}, {Rule::DebuffDamage, 2}, {Rule::EmptyHandBonus, 1},
    {Rule::PriorPlays, 0}};

}  // namespace
}  // namespace cts::content::cards

namespace cts::content {

const battle::IContentRule* CardRegistry::findRule(battle::ContentRuleId id) const {
  for (const auto& rule : cards::kRules) {
    if (rule.id() == id) return &rule;
  }
  return nullptr;
}

}  // namespace cts::content
