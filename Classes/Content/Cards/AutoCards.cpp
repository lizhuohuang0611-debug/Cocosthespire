#include "Content/Cards/AdvancedCards.h"

#include <map>
#include <string>
#include <utility>
#include <variant>

#include "Content/Cards/Definitions.h"

namespace cts::content::cards {
namespace {
using battle::CardDefinitionId;
using battle::CardResponse;
using battle::CardTiming;
using battle::CardTriggerSpec;
using std::to_string;

constexpr CardDefinitionId I(std::uint16_t number) {
  return CardId(CardPool::Ironclad, number);
}
constexpr CardDefinitionId S(std::uint16_t number) {
  return CardId(CardPool::Silent, number);
}
constexpr auto kNostalgia = CardId(CardPool::Colorless, 65);
constexpr char kSlyChoice[] = "选1张手中的技能牌，使其本回合获得奇巧";

PrimitiveEffectSpec Trigger(CardTiming timing, CardResponse response,
                            int amount = 1) {
  return {TargetBinding::Actor, CardTriggerSpec{timing, response, amount}};
}

struct Entry {
  CardForm form;
  std::string text;
};
using Forms = std::map<CardDefinitionId, Entry>;

Forms BuildForms(bool up) {
  Forms forms;
  const auto add = [&](CardDefinitionId id, CardForm form, std::string text) {
    forms.emplace(id, Entry{std::move(form), std::move(text)});
  };
  const auto sly = [&](CardDefinitionId id, CardForm form, std::string text) {
    form.sly = true;
    add(id, std::move(form), "奇巧。" + text + "主动弃置时免费打出。");
  };
  const int roar = up ? 24 : 18;
  auto fromExhaust = Self(0, {HitAll(roar)});
  fromExhaust.playFromExhaustAtEnd = true;
  add(I(207), std::move(fromExhaust),
      "对所有敌人造成" + to_string(roar) +
          "点伤害。每回合结束时，若本牌在消耗堆中，自动打出。");
  add(I(233),
      Self(0, {Trigger(CardTiming::TurnEnd, CardResponse::PlayRandomAttack)}),
      "每回合结束时，随机打出手中1张攻击牌，目标也随机。");
  add(I(322),
      Self(0, {Trigger(CardTiming::Immediate, CardResponse::AutoPlayStrikes)}),
      "每当你抽到打击类牌，自动对随机敌人打出该牌。");

  const int sweep = up ? 9 : 7;
  sly(S(103), Self(0, {HitAll(sweep)}),
      "对所有敌人造成" + to_string(sweep) + "点伤害。");
  const auto hits = up ? 5u : 4u;
  const PrimitiveEffectSpec randomHit{TargetBinding::RandomLivingEnemy,
                                      battle::DealDamageSpec{3}};
  sly(S(107), Self(0, std::vector<EffectSpec>(hits, randomHit)),
      "攻击" + to_string(hits) + "次，每次对随机敌人造成3点伤害。");
  const int block = up ? 9 : 6;
  sly(S(120), Self(0, {Block(block)}), "获得" + to_string(block) + "点格挡。");
  const int trick = up ? 10 : 7;
  add(S(220),
      Self(0, {Block(trick), ChooseHand(),
               PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                                   battle::MoveChosenCardsSpec{
                                       battle::CardZone::Discard, true}},
               PrimitiveEffectSpec{
                   TargetBinding::Actor,
                   battle::ModifyCardsSpec{battle::CardSet::LastSelection,
                                           battle::CardChange::Sly,
                                           battle::ChangeDuration::Turn}}}),
      "获得" + to_string(trick) + "点格挡。" + kSlyChoice + "。");
  const auto draw = up ? 3u : 2u;
  sly(S(225), Self(0, {Draw(draw)}), "抽" + to_string(draw) + "张牌。");
  const int energy = up ? 2 : 1;
  sly(S(227), Self(0, {Energy(energy)}),
      "获得" + to_string(energy) + "点能量。");
  add(S(310),
      Enemy(0, {PrimitiveEffectSpec{
                   TargetBinding::CommandTargets,
                   CardTriggerSpec{CardTiming::Immediate,
                                   CardResponse::PlayExhaustedShivs,
                                   up ? 1 : 0}}}),
      up ? "升级你消耗堆中的所有【小刀】，再将它们依次对目标打出。"
         : "将你消耗堆中的所有【小刀】依次对目标打出。");
  const int thorns = up ? 6 : 4;
  sly(S(317),
      Self(0, {Gain(battle::kDexterityStatus, 1),
               Trigger(CardTiming::Attacked, CardResponse::Retaliate, thorns)}),
      "获得1点敏捷和" + to_string(thorns) + "点荆棘。");
  add(S(321),
      Self(0, {Trigger(CardTiming::Immediate, CardResponse::SlySkills)}),
      "每打出1张技能牌，该牌在本场战斗中获得奇巧。");
  add(kNostalgia,
      Self(0, {Trigger(CardTiming::Immediate, CardResponse::ReturnFirstCard)}),
      "每回合打出的首张攻击牌或技能牌结算后，若未被消耗，放到抽牌堆顶。");
  return forms;
}

const Forms& ByLevel(bool up) {
  static const Forms base = BuildForms(false);
  static const Forms plus = BuildForms(true);
  return up ? plus : base;
}
}  // namespace

void RegisterAutoCards(std::vector<CardInfo>& entries) {
  // 只从完整目录元数据构造白名单，包括其他卡组和本批次尚未填入形态的技能。
  std::vector<CardDefinitionId> skills;
  for (const auto& card : entries)
    if (card.kind == Skill) skills.push_back(card.id);
  for (auto& card : entries) {
    if (card.playable || !ByLevel(false).count(card.id)) continue;
    const auto priced = [&](bool up) {
      auto form = ByLevel(up).at(card.id).form;
      form.energyCost = (up ? card.upgradedCost : card.baseCost).value();
      if (card.id == S(220)) {
        auto& request = std::get<PrimitiveEffectSpec>(form.effects.at(1));
        std::get<battle::RequestChoiceSpec>(request.effect).allowedDefinitions =
            skills;
      }
      return form;
    };
    card.playable = battle::CardDefinition{card.id, std::string(card.name),
                                           priced(false), priced(true)};
  }
}

std::string DescribeAutoCards(CardDefinitionId id, bool upgraded) {
  const auto& forms = ByLevel(upgraded);
  const auto it = forms.find(id);
  return it == forms.end() ? std::string{} : it->second.text;
}

std::string AutoCardsChoice(CardDefinitionId id, bool, std::size_t index) {
  return id == S(220) && index == 0 ? kSlyChoice : "";
}
}  // namespace cts::content::cards
