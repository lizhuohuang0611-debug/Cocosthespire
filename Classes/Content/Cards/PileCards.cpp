#include "Content/Cards/AdvancedCards.h"
#include "Content/Cards/Definitions.h"

#include <algorithm>
#include <string>

#include "Model/CardPiles.h"

namespace cts::content::cards {
namespace {
using battle::CardDefinitionId;
using battle::PileOperationSpec;
using Op = battle::PileOperation;
constexpr auto kPlan = CardId(CardPool::Colorless, 23);
constexpr auto kViolence = CardId(CardPool::Colorless, 35);
constexpr auto kSeek = CardId(CardPool::Colorless, 48);
constexpr auto kChosen = CardId(CardPool::Colorless, 56);
constexpr auto kScabbard = CardId(CardPool::Ronin, 205);
constexpr auto kBlade = CardId(CardPool::Ironclad, 224);
constexpr auto kAggression = CardId(CardPool::Ironclad, 317);
constexpr auto kNightmare = CardId(CardPool::Silent, 312);
constexpr int kSampleSize = 3, kCopies = 3;
constexpr int AttackCount(bool up) { return up ? 4 : 3; }
constexpr int SeekDamage(bool up) { return up ? 12 : 9; }
constexpr int ScabbardDamage(bool up) { return up ? 16 : 13; }

// 只读已经登记的元数据，不在目录初始化阶段回调 CardCatalog。
PileOperationSpec BladePool(const std::vector<CardInfo>& entries) {
  PileOperationSpec spec{Op::GenerateAttack, 1};
  for (const auto& card : entries) {
    if (card.pool != CardPool::Ironclad || card.kind != Attack ||
        !card.IsCharacterReward(true) || !card.CanPlayForm(false) ||
        card.id == CardId(CardPool::Ironclad, 302) || card.id == CardId(CardPool::Ironclad, 312)) continue;
    spec.allowed.push_back(card.id);
    if (card.multiplayerOnly) spec.multiplayer.push_back(card.id);
  }
  std::sort(spec.allowed.begin(), spec.allowed.end());
  std::sort(spec.multiplayer.begin(), spec.multiplayer.end());
  return spec;
}

PrimitiveEffectSpec Pile(Op operation, int amount = 0) {
  return {TargetBinding::Actor, PileOperationSpec{operation, amount}};
}

CardForm Build(const CardInfo& card, bool up, const PileOperationSpec& blade) {
  const auto cost = (up ? card.upgradedCost : card.baseCost).value();
  const PrimitiveEffectSpec selectOnly{TargetBinding::ChoiceTargets,
      battle::MoveChosenCardsSpec{battle::CardZone::Discard, true}};
  switch (card.id) {
    case kPlan:
      return Self(cost, {up ? ChooseHand(0, battle::CardPiles::kMaxHandSize) : ChooseHand(),
                         selectOnly, Pile(Op::Bottom)});
    case kViolence:
      return Exhaust(Self(cost, {Pile(Op::FetchAttacks, AttackCount(up))}));
    case kSeek:
      return Enemy(cost, {Hit(SeekDamage(up)), Pile(Op::SampleDraw, kSampleSize)});
    case kScabbard:
      return Enemy(cost, {Hit(ScabbardDamage(up)), Pile(Op::CopyTop, 1)});
    case kBlade:
      return Exhaust(Self(cost, {PrimitiveEffectSpec{TargetBinding::Actor, blade}}));
    case kAggression: {
      auto form = Self(cost, {PrimitiveEffectSpec{TargetBinding::Actor, battle::CardTriggerSpec{
          battle::CardTiming::TurnStart, battle::CardResponse::ReturnAttack, 1}}});
      form.innate = up;
      return form;
    }
    case kNightmare:
      return Exhaust(Self(cost, {ChooseHand(), selectOnly, Pile(Op::Nightmare, kCopies)}));
    default: return {};
  }
}
}  // namespace

void RegisterPileCards(std::vector<CardInfo>& entries) {
  const auto blade = BladePool(entries);
  for (auto& card : entries) {
    if (card.playable || !card.baseCost || !card.upgradedCost ||
        (card.id == kBlade && blade.allowed.empty())) continue;
    auto base = Build(card, false, blade);
    if (base.effects.empty()) continue;
    card.playable = battle::CardDefinition{card.id, std::string(card.name), std::move(base),
                                            Build(card, true, blade)};
  }
}

void FinalizePileCards(std::vector<CardInfo>& entries) {
  // 最后收集真实可用的稀有定义，含依赖类型白名单的牌和天选自身，按实例检索时不去重。
  PileOperationSpec spec{Op::FetchRare};
  for (const auto& card : entries) {
    if (card.rarity == Rare && (card.CanPlayForm(false) || card.id == kChosen))
      spec.allowed.push_back(card.id);
  }
  std::sort(spec.allowed.begin(), spec.allowed.end());
  for (auto& card : entries) {
    if (card.id != kChosen || card.playable) continue;
    const PrimitiveEffectSpec fetch{TargetBinding::Actor, std::move(spec)};
    card.playable = battle::CardDefinition{card.id, std::string(card.name),
        Exhaust(Self(card.baseCost.value(), {fetch})), Retain(Exhaust(Self(card.upgradedCost.value(), {fetch})))};
    break;
  }
}

std::string PileCardsChoice(CardDefinitionId id, bool upgraded, std::size_t index) {
  if (index != 0) return {};
  switch (id) {
    case kPlan: return upgraded ? "选任意张手牌，按选择顺序依次放到抽牌堆底" : "选1张手牌放到抽牌堆底";
    case kSeek: return "从抽牌堆随机展示的" + std::to_string(kSampleSize) + "张牌中选1张加入手牌";
    case kNightmare: return "选1张手牌，下回合开始时将其" + std::to_string(kCopies) + "张复制品加入手牌";
    default: return {};
  }
}

std::string DescribePileCards(CardDefinitionId id, bool upgraded) {
  const std::string overflow = "，手牌满时改放入弃牌堆。";
  switch (id) {
    case kPlan:
      return PileCardsChoice(id, upgraded, 0) + "。其中可打出的固定费用牌在下次打出前费用为0。";
    case kViolence:
      return "从抽牌堆随机取" + std::to_string(AttackCount(upgraded)) + "张攻击牌加入手牌" + overflow + "本牌消耗。";
    case kSeek:
      return "造成" + std::to_string(SeekDamage(upgraded)) + "点伤害。" + PileCardsChoice(id, upgraded, 0) + overflow;
    case kChosen:
      return std::string(upgraded ? "保留。" : "") + "将抽牌堆中的所有稀有牌加入手牌" + overflow + "本牌消耗。";
    case kScabbard:
      return "造成" + std::to_string(ScabbardDamage(upgraded)) + "点伤害。将抽牌堆顶牌的1张复制品加入手牌" +
             overflow + "原牌留在堆顶，复制品打出后消耗。";
    case kBlade:
      return "生成1张随机的战士奖励攻击牌加入手牌" + overflow + "该牌本回合免费。本牌消耗。";
    case kAggression:
      return std::string(upgraded ? "固有。" : "") +
             "每回合开始时，将弃牌堆中的1张随机攻击牌加入手牌并在本场战斗中升级，手牌满时留在弃牌堆。";
    case kNightmare:
      return PileCardsChoice(id, upgraded, 0) + overflow + "本牌消耗。";
    default: return {};
  }
}
}  // namespace cts::content::cards
