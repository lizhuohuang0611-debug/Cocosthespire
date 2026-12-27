#include "Content/Cards/AdvancedCards.h"
#include "Content/Cards/Definitions.h"

#include <map>
#include <string>
#include <utility>

namespace cts::content::cards {
namespace {
using battle::CardDefinitionId;
using battle::CardResponse;
using battle::RepeatSource;
using std::to_string;

constexpr CardDefinitionId I(std::uint16_t number) {
  return CardId(CardPool::Ironclad, number);
}
constexpr CardDefinitionId S(std::uint16_t number) {
  return CardId(CardPool::Silent, number);
}

CardForm Ability(CardResponse response, int amount) {
  return Self(0, {PrimitiveEffectSpec{
                     TargetBinding::Actor,
                     battle::CardTriggerSpec{battle::CardTiming::Immediate,
                                             response, amount}}});
}

struct ScalingForm {
  CardForm form;
  std::string text;
};
using Forms = std::map<CardDefinitionId, ScalingForm>;

// 数值与文案共用同一形态的参数。费用由原目录给出，不反查正在初始化的目录。
Forms BuildForms(bool up) {
  Forms forms;
  const auto add = [&](CardDefinitionId id, CardForm form, std::string text) {
    forms.emplace(id, ScalingForm{std::move(form), std::move(text)});
  };
  const int base = 10, growth = up ? 10 : 5;
  add(I(209),
      Enemy(0, {PrimitiveEffectSpec{
                   TargetBinding::CommandTargets,
                   battle::RepeatedAttackSpec{
                       RepeatSource::Growing, base, growth, {}, {}}}}),
      "造成" + to_string(base) +
          "点伤害。本场战斗中，每次打出后，此牌伤害增加" + to_string(growth) +
          "点。");

  const int midnight = up ? 72 : 60;
  auto form = Enemy(0, {Hit(midnight)});
  form.reduction = battle::CostReduction::TeamExhausted;
  add(I(404), std::move(form),
      "造成" + to_string(midnight) +
          "点伤害。本场战斗中，全队每消耗1张牌，此牌减1费。");
  add(I(502), Ability(CardResponse::Corruption, 1),
      "你的非X费技能牌变为0费。每打出1张技能牌，将其消耗。");

  const int slash = up ? 13 : 10;
  add(S(203),
      Self(0, {PrimitiveEffectSpec{
                  TargetBinding::AllLivingEnemies,
                  battle::RepeatedAttackSpec{
                      RepeatSource::EchoKills, slash, 0, {}, {}}}}),
      "对所有敌人造成" + to_string(slash) +
          "点伤害。此牌每直接击杀1名敌人或使1名食尸鬼假死，就重复1次群攻。");
  const int bonus = up ? 6 : 4, first = up ? 12 : 9;
  add(S(230), Ability(CardResponse::ShivBonus, bonus),
      "你的【小刀】额外造成" + to_string(bonus) + "点伤害。");
  add(S(234), Ability(CardResponse::FirstShivBonus, first),
      "你的【小刀】获得保留，每回合你打出的第一张【小刀】额外造成" +
          to_string(first) + "点伤害。");
  return forms;
}

const Forms& Templates(bool up) {
  static const Forms base = BuildForms(false);
  static const Forms plus = BuildForms(true);
  return up ? plus : base;
}
}  // namespace

void RegisterScalingCards(std::vector<CardInfo>& entries) {
  const auto& forms = Templates(false);
  for (auto& card : entries) {
    if (card.playable) continue;
    const auto it = forms.find(card.id);
    if (it == forms.end()) continue;
    auto base = it->second.form;
    auto plus = Templates(true).at(card.id).form;
    base.energyCost = card.baseCost.value();
    plus.energyCost = card.upgradedCost.value();
    card.playable = battle::CardDefinition{card.id, std::string(card.name),
                                           std::move(base), std::move(plus)};
  }
}

std::string DescribeScalingCards(battle::CardDefinitionId id, bool upgraded) {
  const auto& forms = Templates(upgraded);
  const auto it = forms.find(id);
  return it == forms.end() ? std::string{} : it->second.text;
}
}  // namespace cts::content::cards
