#include "Content/Cards/Definitions.h"

#include <map>
#include <string>
#include <utility>

namespace cts::content::cards {
namespace {
using battle::CardClass;
using battle::CardDefinitionId;
using battle::CardTriggerSpec;
using battle::CardZone;
using battle::RepeatSource;
using Timing = battle::CardTiming;
using Response = battle::CardResponse;
using std::to_string;

constexpr CardDefinitionId I(std::uint16_t number) {
  return CardId(CardPool::Ironclad, number);
}
constexpr CardDefinitionId S(std::uint16_t number) {
  return CardId(CardPool::Silent, number);
}

PrimitiveEffectSpec Actor(battle::PrimitiveEffect effect) {
  return {TargetBinding::Actor, std::move(effect)};
}
PrimitiveEffectSpec On(Timing timing, Response response, int amount = 1) {
  return Actor(CardTriggerSpec{timing, response, amount});
}
PrimitiveEffectSpec ThisTurn(Timing timing, Response response, int amount,
                             CardClass filter = CardClass::Other) {
  CardTriggerSpec trigger{timing, response, amount, filter};
  trigger.thisTurn = true;
  return Actor(trigger);
}
PrimitiveEffectSpec NextTurn(Response response, int amount) {
  CardTriggerSpec trigger{Timing::TurnStart, response, amount};
  trigger.delay = 1;
  trigger.once = true;
  return Actor(trigger);
}
PrimitiveEffectSpec Repeat(
    RepeatSource source, int damage, int extra = 0,
    TargetBinding target = TargetBinding::CommandTargets) {
  return {target, battle::RepeatedAttackSpec{source, damage, extra, {}, {}}};
}
PrimitiveEffectSpec Modify(battle::CardSet set, battle::CardChange change,
                           battle::ChangeDuration duration) {
  return Actor(battle::ModifyCardsSpec{set, change, duration});
}

std::string DamageText(int amount) {
  return "造成" + to_string(amount) + "点伤害。";
}
std::string BlockText(int amount) {
  return "获得" + to_string(amount) + "点格挡。";
}
std::string DrawText(int count) { return "抽" + to_string(count) + "张牌。"; }

struct HeroForm {
  CardForm form;
  std::string description;
  std::string choice;
};
using Forms = std::map<CardDefinitionId, HeroForm>;

// 一次生成该阶的效果和文字。费用以目录为准，模板不反查正在初始化的目录。
Forms BuildForms(bool up) {
  using battle::CardChange;
  using battle::CardSet;
  using battle::ChangeDuration;
  Forms forms;
  const auto add = [&](CardDefinitionId id, CardForm form, std::string text,
                       std::string choice = {}) {
    if (form.innate) text = "固有。" + text;
    if (form.exhaustOnPlay) text += "本牌消耗。";
    forms.emplace(
        id, HeroForm{std::move(form), std::move(text), std::move(choice)});
  };

  // 战士
  {
    const int block = 5;
    auto form = Self(0, {Block(block)});
    std::string choice;
    if (!up) {
      choice = "选1张手牌在本场战斗中升级";
      form.effects.push_back(ChooseHand());
      form.effects.push_back(PrimitiveEffectSpec{
          TargetBinding::ChoiceTargets,
          battle::MoveChosenCardsSpec{CardZone::Discard, true}});
    }
    form.effects.push_back(Modify(up ? CardSet::Hand : CardSet::LastSelection,
                                  CardChange::Upgrade, ChangeDuration::Battle));
    add(I(114), std::move(form),
        BlockText(block) + (up ? "本场战斗中升级所有手牌。" : choice + "。"),
        choice);
  }
  add(I(116), Self(0, {Actor(battle::AutoPlaySpec{1, false, true})}),
      "自动打出抽牌堆顶1张牌，随机选合法目标，结算后消耗该牌。");
  {
    const int damage = up ? 15 : 12;
    auto form = Self(0, {HitAll(damage)});
    form.reduction = battle::CostReduction::AttacksThisRound;
    add(I(211), std::move(form),
        "对所有敌人" + DamageText(damage) +
            "本回合此前每打出1张攻击牌，本牌费用减1点，最低为0。");
  }
  const auto freeNext = [&](CardDefinitionId id, Response response) {
    const int damage = up ? 20 : 14;
    add(id, Enemy(0, {Hit(damage), On(Timing::Immediate, response)}),
        DamageText(damage) + "下一张打出的非X费" +
            (response == Response::FreeAttack ? "攻击牌" : "技能牌") +
            "免费，可跨回合。");
  };
  freeNext(I(212), Response::FreeAttack);
  {
    const int damage = up ? 8 : 5;
    add(I(214),
        Self(0, {Repeat(RepeatSource::X, damage, 0,
                        TargetBinding::AllLivingEnemies)}),
        "攻击X次，每次对所有敌人" + DamageText(damage));
  }
  const auto noDraw = On(Timing::Immediate, Response::NoDraw);
  {
    const auto count = up ? 4u : 3u;
    add(I(215), Self(0, {Draw(count), noDraw}),
        DrawText(count) + "本回合不能再抽牌。");
  }
  {
    const auto count = 2u;
    const int energy = up ? 3 : 2;
    auto form = Self(0, {Draw(count)});
    form.energyOnExhaust = energy;
    add(I(219), std::move(form),
        DrawText(count) + "此牌被消耗时，获得" + to_string(energy) +
            "点能量。");
  }
  {
    const int block = up ? 16 : 12, damage = up ? 6 : 4;
    add(I(222),
        Self(0, {Block(block),
                 ThisTurn(Timing::Attacked, Response::Retaliate, damage)}),
        BlockText(block) + "本回合每受一段攻击，对攻击者" + DamageText(damage));
  }
  {
    const int block = up ? 5 : 3;
    add(I(225),
        Self(0, {ThisTurn(Timing::Played, Response::Block, block,
                          CardClass::Attack)}),
        "本回合每再打出1张攻击牌，" + BlockText(block));
  }
  {
    const int block = up ? 4 : 3;
    add(I(228), Self(0, {On(Timing::Exhausted, Response::Block, block)}),
        "你每消耗1张牌，" + BlockText(block));
  }
  {
    const int strength = up ? 3 : 2;
    add(I(230), Self(0, {Gain(battle::kStrengthStatus, strength)}),
        "获得" + to_string(strength) + "点力量。");
  }
  {
    const int damage = up ? 12 : 10, hp = up ? 4 : 3;
    // 斩杀必须在命中前登记，末敌死亡时也能写入结算奖励。
    CardTriggerSpec kill{Timing::Killed, Response::GrowMaxHp, hp};
    kill.once = kill.thisTurn = true;
    add(I(302), Exhaust(Enemy(0, {Actor(kill), Hit(damage)})),
        DamageText(damage) + "此击若杀死目标，永久增加" + to_string(hp) +
            "点最大生命值。");
  }
  {
    const int damage = up ? 7 : 5;
    add(I(306), Enemy(0, {Repeat(RepeatSource::TimesHurt, damage, 1)}),
        DamageText(damage) + "本场战斗中每失去过一次生命，额外攻击1次。");
  }
  const auto extra = up ? 1u : 0u;
  const std::string x = extra ? "X+" + to_string(extra) : "X";
  add(I(309), Self(0, {Actor(battle::AutoPlaySpec{extra, true, false})}),
      "依次自动打出抽牌堆顶" + x + "张牌，随机选合法目标。");
  const auto replay = [&](CardDefinitionId id, Response response) {
    const int count = up ? 2 : 1;
    add(id, Self(0, {On(Timing::Immediate, response, count)}),
        "本回合接下来打出的" + to_string(count) + "张" +
            (response == Response::ReplayAttack ? "攻击牌" : "技能牌") +
            "各额外结算1次。");
  };
  replay(I(314), Response::ReplayAttack);
  add(I(318), Self(0, {On(Timing::TurnStart, Response::KeepBlock)}),
      "每回合开始时保留剩余格挡。");
  {
    const int loss = 1, block = up ? 10 : 7;
    add(I(319),
        Self(0, {On(Timing::TurnStart, Response::LoseHp, loss),
                 On(Timing::TurnStart, Response::Block, block)}),
        "每回合开始时，先失去" + to_string(loss) + "点生命，存活则" +
            BlockText(block));
  }
  {
    const int count = 1;
    add(I(320), Self(0, {On(Timing::Exhausted, Response::Draw, count)}),
        "你每消耗1张牌，" + DrawText(count));
  }
  {
    const int strength = up ? 4 : 3;
    add(I(321), Self(0, {On(Timing::TurnStart, Response::Strength, strength)}),
        "每回合开始时，获得" + to_string(strength) + "点力量。");
  }
  {
    const int damage = up ? 8 : 6;
    add(I(323),
        Self(0, {On(Timing::GainedBlock, Response::DamageRandom, damage)}),
        "每次获得格挡，对1名随机敌人造成" + to_string(damage) + "点伤害。");
  }
  {
    const int energy = up ? 2 : 1;
    add(I(324), Self(0, {On(Timing::TurnStart, Response::Energy, energy)}),
        "每回合开始时额外获得" + to_string(energy) + "点能量。");
  }

  // 猎手
  {
    const int damage = up ? 20 : 15, count = 2;
    add(S(106), Enemy(0, {Hit(damage), NextTurn(Response::Draw, count)}),
        DamageText(damage) + "下回合开始时额外" + DrawText(count));
  }
  {
    const int block = up ? 6 : 4;
    add(S(116), Self(0, {Block(block), NextTurn(Response::Block, block)}),
        BlockText(block) + "下回合开始时再" + BlockText(block));
  }
  {
    const int damage = up ? 8 : 6;
    add(S(204), Enemy(0, {Repeat(RepeatSource::AttacksBefore, damage)}),
        "本回合此前每打出1张攻击牌，对目标" + DamageText(damage));
  }
  {
    const int damage = up ? 19 : 15;
    auto form = Enemy(0, {Hit(damage)});
    form.reduction = battle::CostReduction::SkillsThisRound;
    add(S(207), std::move(form),
        DamageText(damage) +
            "本回合此前每打出1张技能牌，本牌费用减1点，最低为0。");
  }
  freeNext(S(208), Response::FreeSkill);
  {
    const int damage = up ? 11 : 8;
    add(S(210), Enemy(0, {Repeat(RepeatSource::X, damage)}),
        "攻击目标X次，每次" + DamageText(damage));
  }
  {
    const int block = up ? 8 : 5;
    add(S(213),
        Self(0, {Block(block), On(Timing::Immediate, Response::KeepBlock)}),
        BlockText(block) + "下回合开始时保留剩余格挡。");
  }
  {
    const auto count = up ? 3u : 2u;
    add(S(218),
        Self(0, {Draw(count), Modify(CardSet::LastDrawn, CardChange::RetainTurn,
                                     ChangeDuration::Turn)}),
        DrawText(count) + "本回合结束时保留本次抽到的牌。");
  }
  {
    const int vulnerable = up ? 3 : 2;
    add(S(219),
        Exhaust(Enemy(
            0, {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                    battle::ClearBlockSpec{}},
                PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                    battle::RemoveStatusSpec{
                                        battle::kArtifactStatus, std::nullopt}},
                Give(battle::kVulnerableStatus, vulnerable)})),
        "清空目标格挡，移除其全部人工制品，再给予其" + to_string(vulnerable) +
            "层易伤。");
  }
  {
    const int energy = up ? 2 : 1;
    add(S(226), Self(0, {NextTurn(Response::Energy, energy)}),
        "下回合开始时额外获得" + to_string(energy) + "点能量。");
  }
  {
    const int dexterity = up ? 3 : 2;
    add(S(231), Self(0, {Gain(battle::kDexterityStatus, dexterity)}),
        "获得" + to_string(dexterity) + "点敏捷。");
  }
  {
    CardTriggerSpec blade{Timing::TurnStart, Response::Generate, 1};
    blade.generated = {CardId(CardPool::Special, 2), false};
    auto form = Self(0, {Actor(blade)});
    form.innate = up;
    add(S(232), std::move(form),
        "每回合开始时，将" + to_string(blade.amount) + "张【小刀】加入手牌。");
  }
  {
    const int poison = up ? 3 : 2;
    add(S(233), Self(0, {On(Timing::TurnStart, Response::PoisonAll, poison)}),
        "每回合开始时，给予所有敌人" + to_string(poison) + "层中毒。");
  }
  add(S(307),
      Self(0,
           {Modify(CardSet::Hand, CardChange::CostFree, ChangeDuration::Turn),
            noDraw}),
      "当前手牌中的固定费用牌本回合免费。本回合不能再抽牌。");
  replay(S(308), Response::ReplaySkill);
  {
    const int poison = up ? 3 : 2;
    add(S(309), Self(0, {ThisTurn(Timing::Drew, Response::PoisonAll, poison)}),
        "本回合每再抽到1张牌，给予所有敌人" + to_string(poison) + "层中毒。");
  }
  add(S(311),
      Exhaust(Enemy(0, {PrimitiveEffectSpec{
                           TargetBinding::CommandTargets,
                           battle::WeakenXSpec{static_cast<int>(extra)}}})),
      "使目标失去" + x + "点力量，并给予其" + x + "层虚弱。");
  {
    const int poison = up ? 12 : 9;
    add(S(313),
        Self(0, {GiveAll(battle::kPoisonStatus, poison),
                 PrimitiveEffectSpec{TargetBinding::AllLivingEnemies,
                                     battle::TriggerPoisonSpec{}}}),
        "给予所有敌人" + to_string(poison) +
            "层中毒，再立即各结算1次中毒伤害。");
  }
  add(S(314), Self(0, {On(Timing::Immediate, Response::DoubleBlock)}),
      "本回合新获得的格挡翻倍，已有格挡不变。");
  add(S(315),
      Self(0, {AllHand(CardZone::Discard), NextTurn(Response::AttackBoost, 1)}),
      "弃置所有手牌。下回合你的攻击伤害翻倍。");
  {
    const int block = 1;
    auto form = Self(0, {On(Timing::Played, Response::Block, block)});
    form.innate = up;
    add(S(318), std::move(form), "此后每打出1张牌，" + BlockText(block));
  }
  {
    const int poison = up ? 2 : 1;
    add(S(319), Self(0, {On(Timing::EnemyHit, Response::PoisonSource, poison)}),
        "你的每段攻击若使敌人失去生命，给予该敌人" + to_string(poison) +
            "层中毒。");
  }
  {
    const int damage = up ? 6 : 4;
    add(S(322), Self(0, {On(Timing::Played, Response::DamageRandom, damage)}),
        "此后每打出1张牌，对1名随机敌人" + DamageText(damage));
  }
  add(S(325), Self(0, {On(Timing::TurnEnd, Response::KeepHand)}),
      "每回合结束时不自动弃置手牌，主动弃牌仍生效。");
  return forms;
}

const Forms& HeroForms(bool upgraded) {
  static const Forms base = BuildForms(false);
  static const Forms plus = BuildForms(true);
  return upgraded ? plus : base;
}

CardForm Priced(CardForm form, int cost) {
  form.xCost = cost == kXCost;
  form.energyCost = form.xCost ? 0 : cost;
  return form;
}
}  // namespace

void RegisterAdvancedHeroes(std::vector<CardInfo>& entries) {
  const auto& base = HeroForms(false);
  for (auto& card : entries) {
    if (card.playable) continue;
    const auto it = base.find(card.id);
    if (it == base.end()) continue;
    card.playable = battle::CardDefinition{
        card.id, std::string(card.name),
        Priced(it->second.form, card.baseCost.value()),
        Priced(HeroForms(true).at(card.id).form, card.upgradedCost.value())};
  }
}

std::string DescribeAdvancedHero(battle::CardDefinitionId id, bool upgraded) {
  const auto& forms = HeroForms(upgraded);
  const auto it = forms.find(id);
  return it == forms.end() ? std::string{} : it->second.description;
}

std::string AdvancedHeroChoice(battle::CardDefinitionId id, bool upgraded,
                               std::size_t index) {
  if (index != 0) return {};
  const auto& forms = HeroForms(upgraded);
  const auto it = forms.find(id);
  return it == forms.end() ? std::string{} : it->second.choice;
}
}  // namespace cts::content::cards
