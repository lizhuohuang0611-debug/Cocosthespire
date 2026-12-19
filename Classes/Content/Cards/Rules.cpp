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

// 参数为 [基础值, 每单位增量]。超出 int32 时交由核心的负值校验拒绝，避免有符号溢出。
int Scaled(const std::vector<std::int32_t>& args, int units) {
  const auto value = args[0] + static_cast<std::int64_t>(args[1]) * units;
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
      case Rule::StrengthBlock:
        return {Block(Scaled(args, Stacks(actor, kStrengthStatus)))};
      case Rule::VulnerableStrength:
        if (vulnerable) return {Gain(kStrengthStatus, vulnerable)};
        break;
      case Rule::ContinueOnAttack:
        if (!view.ownHand.empty()) {
          const auto* last = FindCardInfo(view.ownHand.back().definition);
          if (last && last->kind == Attack) return {Draw(1)};
        }
        break;
      case Rule::PoisonIfPoisoned:
        if (Stacks(enemy, kPoisonStatus) > 0) return {Give(kPoisonStatus, args[0])};
        break;
      case Rule::HitsPerSkill:
        // 零段返回空列表；不能用一段 0 基础伤害代替，否则力量仍会加伤。
        return std::vector<PrimitiveEffectSpec>(CountInHand(view, Skill), Hit(args[0]));
      case Rule::HandPenalty:
        return {Hit(Scaled(args, -static_cast<int>(view.ownHand.size())))};
      case Rule::DrawWithoutAttack:
        if (!CountInHand(view, Attack)) return {Draw(static_cast<std::uint32_t>(args[0]))};
        break;
      case Rule::DebuffDamage: {
        // 当前四种状态中只有这三种属于减益；按种类而非层数计数。
        const int types = (vulnerable > 0) + (Stacks(enemy, kWeakStatus) > 0) +
                          (Stacks(enemy, kPoisonStatus) > 0);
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
    {Rule::HandPenalty, 2},
    {Rule::DrawWithoutAttack, 1}, {Rule::DebuffDamage, 2}};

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
