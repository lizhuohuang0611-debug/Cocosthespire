#ifndef COCOSTHESPIRE_CLASSES_CONTENT_CARDS_DEFINITIONS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_CARDS_DEFINITIONS_H_

#include <utility>

#include "Content/CardCatalog.h"
#include "Core/Contracts/StatusIds.h"

namespace cts::content::cards {

using battle::CardForm;
using battle::EffectSpec;
using battle::PrimitiveEffectSpec;
using battle::TargetBinding;

inline constexpr auto Attack = CardKind::Attack;
inline constexpr auto Skill = CardKind::Skill;
inline constexpr auto Power = CardKind::Power;
inline constexpr auto Basic = Rarity::Basic;
inline constexpr auto Common = Rarity::Common;
inline constexpr auto Uncommon = Rarity::Uncommon;
inline constexpr auto Rare = Rarity::Rare;
inline constexpr auto Ancient = Rarity::Ancient;
inline constexpr auto Special = Rarity::Special;

struct Pool {
  CardPool pool;
  std::vector<CardInfo>& entries;

  void Add(std::uint16_t number, const char* name, CardKind kind, Rarity rarity,
           CardForm base, std::optional<CardForm> upgraded);
  void Pending(std::uint16_t number, const char* name, CardKind kind,
               Rarity rarity, std::optional<int> base,
               std::optional<int> upgraded, bool multiplayerOnly = false);
  void Multiplayer(std::uint16_t number, const char* name, CardKind kind,
                   Rarity rarity, CardForm base, CardForm upgraded) {
    Add(number, name, kind, rarity, std::move(base), std::move(upgraded));
    entries.back().multiplayerOnly = true;
  }
  // 仅注册基础版，保留尚未实现的升级版费用。
  void BaseOnly(std::uint16_t number, const char* name, CardKind kind,
                Rarity rarity, CardForm base, int upgradedCost);
};

void Ironclad(Pool cards);
void Silent(Pool cards);
void Ronin(Pool cards);
void Colorless(Pool cards);
void SpecialCards(Pool cards);
void MerchantCards(Pool cards);
// 所有池完成登记后再发布依赖类型白名单或随机候选的形态。
void FinalizePools(std::vector<CardInfo>& entries);
bool HasStrikeTag(battle::CardDefinitionId id);

// Self 无须选目标，Enemy 选择一个敌人。自身与全体敌人效果均独立于命令目标。
inline CardForm Self(int cost, std::vector<EffectSpec> effects) {
  return {cost, {}, false, false, std::move(effects)};
}
inline CardForm Enemy(int cost, std::vector<EffectSpec> effects) {
  return {cost,
          {battle::TargetDomain::LivingEnemies, 1, 1},
          false,
          false,
          std::move(effects)};
}
inline CardForm Ally(int cost, std::vector<EffectSpec> effects) {
  return {cost,
          {battle::TargetDomain::OtherLivingPlayers, 1, 1},
          false,
          false,
          std::move(effects)};
}
inline CardForm Exhaust(CardForm form) {
  form.exhaustOnPlay = true;
  return form;
}
inline CardForm Retain(CardForm form) {
  form.retain = true;
  return form;
}
inline CardForm Innate(CardForm form) {
  form.innate = true;
  return form;
}
inline PrimitiveEffectSpec CopyToDiscard() {
  return {TargetBinding::Actor,
          battle::CopyCardsSpec{battle::CardCopySource::Resolving, 1,
                                battle::CardZone::Discard}};
}
inline PrimitiveEffectSpec Shivs(std::uint32_t count, bool upgraded = false,
                                 TargetBinding targets = TargetBinding::Actor) {
  return {targets, battle::GenerateCardsSpec{
                       {{CardId(CardPool::Special, 2), upgraded}}, count}};
}
inline PrimitiveEffectSpec AllHand(
    std::optional<battle::CardZone> destination,
    std::optional<std::vector<battle::CardDefinitionId>> allowed =
        std::nullopt) {
  return {TargetBinding::Actor,
          battle::AutomaticCardSelectionSpec{battle::TargetDomain::OwnHand,
                                             battle::CardSelectionMode::All,
                                             destination, std::move(allowed)}};
}
inline PrimitiveEffectSpec Hit(int amount) {
  return {TargetBinding::CommandTargets, battle::DealDamageSpec{amount}};
}
inline PrimitiveEffectSpec HitAll(int amount) {
  return {TargetBinding::AllLivingEnemies, battle::DealDamageSpec{amount}};
}
inline PrimitiveEffectSpec Block(int amount) {
  return {TargetBinding::Actor, battle::GainBlockSpec{amount}};
}
inline PrimitiveEffectSpec Draw(std::uint32_t count) {
  return {TargetBinding::Actor, battle::DrawCardsSpec{count}};
}
inline PrimitiveEffectSpec Energy(int amount) {
  return {TargetBinding::Actor, battle::GainEnergySpec{amount}};
}
inline PrimitiveEffectSpec Heal(int amount) {
  return {TargetBinding::Actor, battle::HealSpec{amount}};
}
inline PrimitiveEffectSpec Remove(battle::StatusTypeId id,
                                  std::optional<std::uint32_t> count = {}) {
  return {TargetBinding::Actor, battle::RemoveStatusSpec{id, count}};
}
// 选择须紧邻移牌效果；候选取自执行到此处时的本人牌区。
inline PrimitiveEffectSpec ChooseDiscard() {
  return {TargetBinding::Actor,
          battle::RequestChoiceSpec{{battle::TargetDomain::OwnDiscard, 1, 1}}};
}
inline PrimitiveEffectSpec ChooseHand(std::uint8_t minCount = 1,
                                      std::uint8_t maxCount = 1) {
  return {TargetBinding::Actor,
          battle::RequestChoiceSpec{
              {battle::TargetDomain::OwnHand, minCount, maxCount}}};
}
inline PrimitiveEffectSpec DiscardChosen() {
  return {TargetBinding::ChoiceTargets,
          battle::MoveChosenCardsSpec{battle::CardZone::Discard}};
}
inline PrimitiveEffectSpec ExhaustChosen() {
  return {TargetBinding::ChoiceTargets,
          battle::MoveChosenCardsSpec{battle::CardZone::Exhaust}};
}
inline PrimitiveEffectSpec TopChosen() {
  return {TargetBinding::ChoiceTargets,
          battle::MoveChosenCardsSpec{battle::CardZone::Draw}};
}
inline PrimitiveEffectSpec LoseHp(int amount) {
  return {TargetBinding::Actor, battle::PayHpSpec{amount}};
}
inline PrimitiveEffectSpec Give(battle::StatusTypeId id, int stacks) {
  return {TargetBinding::CommandTargets, battle::ApplyStatusSpec{id, stacks}};
}
inline PrimitiveEffectSpec GiveAll(battle::StatusTypeId id, int stacks) {
  return {TargetBinding::AllLivingEnemies, battle::ApplyStatusSpec{id, stacks}};
}
inline PrimitiveEffectSpec Gain(battle::StatusTypeId id, int stacks) {
  return {TargetBinding::Actor, battle::ApplyStatusSpec{id, stacks}};
}

enum class Rule : std::uint32_t {
  BlockDamage = 1001,
  DoubleVulnerable = 1002,
  VulnerableDamage = 1003,
  ExtraHitIfVulnerable = 1004,
  StrengthBlock = 1005,
  VulnerableStrength = 1006,
  ContinueOnAttack = 1007,
  ExhaustDamage = 1008,
  ExhaustThreshold = 1009,
  AllyBlock = 1010,
  ExtraHitsAfterHpLoss = 1011,
  BlockAfterExhaust = 1012,
  StrikeDamage = 1013,
  BlockPerExhaust = 1014,
  HitsPerExhaust = 1015,
  GeneratePerExhaust = 1016,
  PoisonIfPoisoned = 2001,
  HitsPerSkill = 2002,
  HandPenalty = 2003,
  BlockOnDrawnSkill = 2004,
  EnemyPoisonBlock = 2005,
  BattleDrawDamage = 2006,
  RoundDiscardDamage = 2007,
  DrawPerDiscard = 2008,
  ShivsPerDiscard = 2009,
  FocusBlock = 3001,
  HitWithoutFocus = 3002,
  FocusPenalty = 3003,
  FocusOnKill = 3004,
  DrawOnRend = 3005,
  GainWithoutFocus = 3006,
  SpendFocus = 3007,
  ConvertFocus = 3008,
  DrawnEnergy = 3009,
  TopCardBonus = 3010,
  BlockPerDiscard = 3011,
  LeftmostDamage = 3012,
  DrawWithoutAttack = 4001,
  DebuffDamage = 4002,
  EmptyHandBonus = 4003,
  PriorPlays = 4004,
  DrawPileDamage = 4005
};
inline battle::CustomEffectSpec Dynamic(Rule rule,
                                        std::vector<std::int32_t> args = {}) {
  return {static_cast<battle::ContentRuleId>(rule), std::move(args)};
}

}  // namespace cts::content::cards

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDS_DEFINITIONS_H_
