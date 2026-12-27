#include "Content/Cards/AdvancedCards.h"
#include "Content/Cards/Definitions.h"

#include <map>
#include <string>
#include <utility>

namespace cts::content::cards {
namespace {
using battle::CardDefinitionId;
using battle::CardTriggerSpec;
using Timing = battle::CardTiming;
using Response = battle::CardResponse;
using std::to_string;

constexpr CardDefinitionId I(std::uint16_t number) {
  return CardId(CardPool::Ironclad, number);
}

PrimitiveEffectSpec Immediate(Response response, int amount = 1) {
  return {TargetBinding::Actor,
          CardTriggerSpec{Timing::Immediate, response, amount}};
}

struct DefenseForm {
  CardForm form;
  std::string text;
};
using Forms = std::map<CardDefinitionId, DefenseForm>;

// 效果和说明共用每阶数值，费用沿用原目录（含只降费的升级形态）。
Forms BuildForms(bool up) {
  Forms forms;
  const auto add = [&](CardDefinitionId id, CardForm form, std::string text) {
    forms.emplace(id, DefenseForm{std::move(form), std::move(text)});
  };
  const int block = up ? 7 : 4;
  add(I(218), Self(0, {Block(block), Immediate(Response::Colossus)}),
      "获得" + to_string(block) +
          "点格挡。本回合，易伤敌人对你的攻击伤害降低50%。");
  const int percent = up ? 50 : 25;
  add(I(227), Self(0, {Immediate(Response::Cruelty, percent)}),
      "攻击易伤敌人时，额外增伤" + to_string(percent) +
          "%，与易伤的50%加成相加。");
  const auto plating = [&](CardDefinitionId id, int stacks) {
    add(id, Self(0, {Gain(battle::kPlatingStatus, stacks)}),
        "获得" + to_string(stacks) + "层覆甲。");
  };
  plating(I(234), up ? 6 : 4);
  plating(CardId(CardPool::Colorless, 61), up ? 12 : 9);
  const int draw = up ? 2 : 1;
  add(I(235),
      Self(0, {PrimitiveEffectSpec{TargetBinding::Actor,
                                   CardTriggerSpec{Timing::AppliedVulnerable,
                                                   Response::Draw, draw}}}),
      "每成功给予敌人一次易伤，抽" + to_string(draw) + "张牌。");
  add(I(325), Self(0, {Immediate(Response::FirstCardBlock)}),
      "每回合你首次从卡牌获得的格挡翻倍。");
  add(I(405), Self(0, {Immediate(Response::Bodyguard)}),
      "敌人对你的攻击伤害增加50%，对队友的降低50%。");
  const int dexterity = up ? 3 : 2;
  add(CardId(CardPool::Ronin, 112),
      Self(0, {Immediate(Response::AttackDexterity, dexterity), Draw(2)}),
      "获得" + to_string(dexterity) +
          "点敏捷（打出下一张攻击牌前失去）。抽2张牌。");
  add(CardId(CardPool::Silent, 404),
      Enemy(0, {PrimitiveEffectSpec{
                   TargetBinding::CommandTargets,
                   CardTriggerSpec{Timing::Immediate, Response::Flank, 1}}}),
      "本回合，其他玩家对目标的攻击伤害翻倍。");
  const int damage = up ? 7 : 5;
  add(CardId(CardPool::Colorless, 33),
      Self(0, {PrimitiveEffectSpec{
                  TargetBinding::Actor,
                  CardTriggerSpec{Timing::AppliedDebuff, Response::DamageSource,
                                  damage}}}),
      "每成功给予敌人一次减益，对该敌人造成" + to_string(damage) + "点伤害。");
  return forms;
}

const Forms& DefenseForms(bool upgraded) {
  static const auto base = BuildForms(false);
  static const auto plus = BuildForms(true);
  return upgraded ? plus : base;
}
}  // namespace

void RegisterDefenseCards(std::vector<CardInfo>& entries) {
  const auto& base = DefenseForms(false);
  for (auto& card : entries) {
    if (card.playable) continue;
    const auto it = base.find(card.id);
    if (it == base.end()) continue;
    auto normal = it->second.form;
    auto upgraded = DefenseForms(true).at(card.id).form;
    normal.energyCost = card.baseCost.value();
    upgraded.energyCost = card.upgradedCost.value();
    card.playable =
        battle::CardDefinition{card.id, std::string(card.name),
                               std::move(normal), std::move(upgraded)};
  }
}

std::string DescribeDefenseCards(battle::CardDefinitionId id, bool upgraded) {
  const auto& forms = DefenseForms(upgraded);
  const auto it = forms.find(id);
  return it == forms.end() ? std::string{} : it->second.text;
}
}  // namespace cts::content::cards
