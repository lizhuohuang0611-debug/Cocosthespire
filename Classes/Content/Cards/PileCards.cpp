#include "Content/Cards/AdvancedCards.h"
#include "Content/Cards/Definitions.h"

#include <algorithm>
#include <string>

#include "Content/Characters.h"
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
        card.id == CardId(CardPool::Ironclad, 302) ||
        card.id == CardId(CardPool::Ironclad, 312))
      continue;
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
  const PrimitiveEffectSpec selectOnly{
      TargetBinding::ChoiceTargets,
      battle::MoveChosenCardsSpec{battle::CardZone::Discard, true}};
  switch (card.id) {
    case kPlan:
      return Self(cost, {up ? ChooseHand(0, battle::CardPiles::kMaxHandSize)
                            : ChooseHand(),
                         selectOnly, Pile(Op::Bottom)});
    case kViolence:
      return Exhaust(Self(cost, {Pile(Op::FetchAttacks, AttackCount(up))}));
    case kSeek:
      return Enemy(cost,
                   {Hit(SeekDamage(up)), Pile(Op::SampleDraw, kSampleSize)});
    case kScabbard:
      return Enemy(cost, {Hit(ScabbardDamage(up)), Pile(Op::CopyTop, 1)});
    case kBlade:
      return Exhaust(
          Self(cost, {PrimitiveEffectSpec{TargetBinding::Actor, blade}}));
    case kAggression: {
      auto form = Self(
          cost,
          {PrimitiveEffectSpec{
              TargetBinding::Actor,
              battle::CardTriggerSpec{battle::CardTiming::TurnStart,
                                      battle::CardResponse::ReturnAttack, 1}}});
      form.innate = up;
      return form;
    }
    case kNightmare:
      return Exhaust(
          Self(cost, {ChooseHand(), selectOnly, Pile(Op::Nightmare, kCopies)}));
    default:
      return {};
  }
}
}  // namespace

std::vector<battle::CardGenerationEntry> ColorlessCandidates(
    battle::ColorlessPool source, battle::CharacterDefinitionId character,
    bool multiplayer, CardDefinitionId original) {
  using Kind = battle::ColorlessPool;
  std::vector<battle::CardGenerationEntry> pool;
  const auto* hero = FindCharacterInfo(character);
  const auto* from =
      source == Kind::Transform ? FindCardInfo(original) : nullptr;
  if (source == Kind::Transform &&
      (!from || !from->playable || from->playable->base.deckBound ||
       from->playable->base.battleOnly))
    return pool;
  for (const auto& card : CardCatalog()) {
    // 完整无色池不能用已实装子集代替；运行时会严格校验全部定义。
    if (source == Kind::AllColorless) {
      if (card.pool == CardPool::Colorless) pool.push_back({card.id, false});
      continue;
    }
    if (!card.playable || card.playable->base.battleOnly) continue;
    const auto& form = card.playable->base;
    const bool characterReward =
        hero && card.pool == hero->pool && card.IsCharacterReward(multiplayer);
    bool eligible = false;
    switch (source) {
      case Kind::Discovery:
        eligible = characterReward;
        break;
      case Kind::Attacks:
        eligible = characterReward && card.kind == Attack;
        break;
      case Kind::Jackpot:
        eligible = characterReward && !form.xCost && !form.unplayable &&
                   form.energyCost == 0;
        break;
      case Kind::Transform:
        if (card.id == original || form.deckBound) break;
        if (from->kind == CardKind::Status || from->kind == CardKind::Curse) {
          eligible = card.kind == from->kind;
        } else if (from->pool == CardPool::Colorless) {
          eligible = card.pool == CardPool::Colorless;
        } else if (from->pool == CardPool::Ironclad ||
                   from->pool == CardPool::Silent ||
                   from->pool == CardPool::Ronin) {
          // 固定在原牌所属角色内；外来角色牌也不转换成当前玩家所属角色的牌。
          eligible =
              card.pool == from->pool && card.IsCharacterReward(multiplayer);
        }
        break;
      case Kind::AllColorless:
        break;
    }
    if (eligible) pool.push_back({card.id, false});
  }
  return pool;
}

void RegisterPileCards(std::vector<CardInfo>& entries) {
  const auto blade = BladePool(entries);
  for (auto& card : entries) {
    if (card.playable || !card.baseCost || !card.upgradedCost ||
        (card.id == kBlade && blade.allowed.empty()))
      continue;
    auto base = Build(card, false, blade);
    if (base.effects.empty()) continue;
    card.playable =
        battle::CardDefinition{card.id, std::string(card.name), std::move(base),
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
    card.playable = battle::CardDefinition{
        card.id, std::string(card.name),
        Exhaust(Self(card.baseCost.value(), {fetch})),
        Retain(Exhaust(Self(card.upgradedCost.value(), {fetch})))};
    break;
  }
}

std::string PileCardsChoice(CardDefinitionId id, bool upgraded,
                            std::size_t index) {
  if (index != 0) return {};
  switch (id) {
    case CardId(CardPool::Colorless, 2):
      return "从随机展示的3种本角色奖励牌中选1张加入手牌";
    case kPlan:
      return upgraded ? "选任意张手牌，按选择顺序依次放到抽牌堆底"
                      : "选1张手牌放到抽牌堆底";
    case kSeek:
      return "从抽牌堆随机展示的" + std::to_string(kSampleSize) +
             "张牌中选1张加入手牌";
    case kNightmare:
      return "选1张手牌，下回合开始时将其" + std::to_string(kCopies) +
             "张复制品加入手牌";
    default:
      return {};
  }
}

std::string DescribePileCards(CardDefinitionId id, bool upgraded) {
  switch (id) {
    case CardId(CardPool::Colorless, 2):
      return PileCardsChoice(id, upgraded, 0) + "，该牌本回合免费。" +
             (upgraded ? "" : "本牌消耗。");
    case CardId(CardPool::Colorless, 7):
      return std::string(upgraded ? "将2张" : "将1张") +
             "随机无色牌加入手牌。本牌消耗。";
    case CardId(CardPool::Colorless, 31):
      return "每回合开始时，将1张随机无色牌加入手牌。";
    case CardId(CardPool::Colorless, 40):
      return std::string(upgraded ? "造成9点伤害。" : "造成7点伤害。") +
             "获得等同于本次攻击扣除的目标格挡与生命之和的格挡。";
    case CardId(CardPool::Colorless, 59):
      return "每当你打出攻击牌，将1张随机的本角色奖励攻击牌加入手牌。";
    case CardId(CardPool::Colorless, 60):
      return std::string(upgraded ? "固有。" : "") +
             "每回合完成起始抽牌后，选1张可变化的手牌，本场战斗中随机变为同类的另一张未升级牌。";
    case CardId(CardPool::Colorless, 64):
      return std::string(upgraded ? "造成30点伤害。" : "造成25点伤害。") +
             "随机将3张未升级时为0费的本角色奖励牌" +
             (upgraded ? "的升级版" : "") + "加入手牌。";
    case kPlan:
      return PileCardsChoice(id, upgraded, 0) +
             "。其中可打出的非X费牌下次打出免费。";
    case kViolence:
      return "从抽牌堆随机取" + std::to_string(AttackCount(upgraded)) +
             "张攻击牌加入手牌。本牌消耗。";
    case kSeek:
      return "造成" + std::to_string(SeekDamage(upgraded)) + "点伤害。" +
             PileCardsChoice(id, upgraded, 0) + "。";
    case kChosen:
      return std::string(upgraded ? "保留。" : "") +
             "将抽牌堆中的所有稀有牌加入手牌。本牌消耗。";
    case kScabbard:
      return "造成" + std::to_string(ScabbardDamage(upgraded)) +
             "点伤害。将抽牌堆顶牌的1张复制品加入手牌，复制品打出后消耗。";
    case kBlade:
      return "将1张随机的战士奖励攻击牌加入手牌。该牌本回合免费。本牌消耗。";
    case kAggression:
      return std::string(upgraded ? "固有。" : "") +
             "每回合开始时，将弃牌堆中的1张随机攻击牌加入手牌并在本场战斗中升级。";
    case kNightmare:
      return PileCardsChoice(id, upgraded, 0) + "。本牌消耗。";
    default:
      return {};
  }
}
}  // namespace cts::content::cards
