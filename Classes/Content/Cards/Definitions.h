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
  void Pending(std::uint16_t number, const char* name, CardKind kind, Rarity rarity,
               std::optional<int> base, std::optional<int> upgraded,
               bool multiplayerOnly = false);
  // 仅升级版依赖尚未实现的群体目标。
  void BaseOnly(std::uint16_t number, const char* name, CardKind kind, Rarity rarity,
                CardForm base, int upgradedCost);
};

void Ironclad(Pool cards);
void Silent(Pool cards);
void Ronin(Pool cards);
void Colorless(Pool cards);
void SpecialCards(Pool cards);

// 出牌命令只能无目标或选择一个敌人。自身效果独立绑定 Actor。
inline CardForm Self(int cost, std::vector<EffectSpec> effects) {
  return {cost, {}, false, false, std::move(effects)};
}
inline CardForm Enemy(int cost, std::vector<EffectSpec> effects) {
  return {cost, {battle::TargetDomain::LivingEnemies, 1, 1}, false, false,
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
inline PrimitiveEffectSpec Hit(int amount) {
  return {TargetBinding::CommandTargets, battle::DealDamageSpec{amount}};
}
inline PrimitiveEffectSpec Block(int amount) {
  return {TargetBinding::Actor, battle::GainBlockSpec{amount}};
}
inline PrimitiveEffectSpec Draw(std::uint32_t count) {
  return {TargetBinding::Actor, battle::DrawCardsSpec{count}};
}
inline PrimitiveEffectSpec LoseHp(int amount) {
  return {TargetBinding::Actor, battle::PayHpSpec{amount}};
}
inline PrimitiveEffectSpec Give(battle::StatusTypeId id, int stacks) {
  return {TargetBinding::CommandTargets, battle::ApplyStatusSpec{id, stacks}};
}
inline PrimitiveEffectSpec Gain(battle::StatusTypeId id, int stacks) {
  return {TargetBinding::Actor, battle::ApplyStatusSpec{id, stacks}};
}

enum class Rule : std::uint32_t {
  BlockDamage = 1001, DoubleVulnerable = 1002, VulnerableDamage = 1003,
  ExtraHitIfVulnerable = 1004, StrengthBlock = 1005, VulnerableStrength = 1006,
  ContinueOnAttack = 1007,
  PoisonIfPoisoned = 2001, HitsPerSkill = 2002, HandPenalty = 2003,
  DrawWithoutAttack = 4001, DebuffDamage = 4002
};
inline battle::CustomEffectSpec Dynamic(Rule rule, std::vector<std::int32_t> args = {}) {
  return {static_cast<battle::ContentRuleId>(rule), std::move(args)};
}

}  // namespace cts::content::cards

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDS_DEFINITIONS_H_
