/***************************************************************************
  文件名称：PileCards.cpp
  功    能：实现配置以牌区移动和牌堆内容为条件的卡牌。
  调用关系：由游戏内容模块编译，主要使用 AdvancedCards、Definitions、Characters 中的声明。
  说    明：本文件属于游戏内容模块，负责配置以牌区移动和牌堆内容为条件的卡牌。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：Op
  功    能：为操作定义类型别名。
  说    明：对应 battle::PileOperation，用于游戏内容中的操作。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：AttackCount
  功    能：取得攻击数量。
  输入参数：up：是否使用升级形态。
  返 回 值：攻击数量。
  说    明：用于游戏内容中的配置以牌区移动和牌堆内容为条件的卡牌。
 ***************************************************************************/
constexpr int AttackCount(bool up) { return up ? 4 : 3; }
/***************************************************************************
  函数名称：SeekDamage
  功    能：取得寻找伤害。
  输入参数：up：是否使用升级形态。
  返 回 值：寻找伤害。
  说    明：用于游戏内容中的配置以牌区移动和牌堆内容为条件的卡牌。
 ***************************************************************************/
constexpr int SeekDamage(bool up) { return up ? 12 : 9; }
/***************************************************************************
  函数名称：ScabbardDamage
  功    能：取得刀鞘伤害。
  输入参数：up：是否使用升级形态。
  返 回 值：刀鞘伤害。
  说    明：用于游戏内容中的配置以牌区移动和牌堆内容为条件的卡牌。
 ***************************************************************************/
constexpr int ScabbardDamage(bool up) { return up ? 16 : 13; }

// 只读已经登记的元数据，不在目录初始化阶段回调 CardCatalog。
/***************************************************************************
  函数名称：BladePool
  功    能：取得刀刃候选池。
  输入参数：entries：待登记的条目。
  返 回 值：牌堆操作规格。
  说    明：处理过程中调用 card.IsCharacterReward、card.CanPlayForm、CardId。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：Pile
  功    能：构造牌堆的效果规格。
  输入参数：operation：操作；amount：本次数值变化量，默认为 0。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec Pile(Op operation, int amount = 0) {
  return {TargetBinding::Actor, PileOperationSpec{operation, amount}};
}

/***************************************************************************
  函数名称：Build
  功    能：构造构建的卡牌形态。
  输入参数：card：卡牌目录条目；up：是否使用升级形态；blade：刀刃。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：ColorlessCandidates
  功    能：取得无色牌候选。
  输入参数：source：操作来源；character：角色定义编号；multiplayer：是否为联机模式；
            original：变换前的原始条目。
  返 回 值：牌生成条目列表。
  说    明：处理过程中调用 FindCharacterInfo、FindCardInfo、CardCatalog。
 ***************************************************************************/
std::vector<battle::CardGenerationEntry> ColorlessCandidates(
    battle::ColorlessPool source, battle::CharacterDefinitionId character,
    bool multiplayer, CardDefinitionId original) {
  /***************************************************************************
    类型名称：Kind
    功    能：为类别定义类型别名。
    说    明：对应 battle::ColorlessPool，用于游戏内容中的类别。
   ***************************************************************************/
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

/***************************************************************************
  函数名称：RegisterPileCards
  功    能：登记牌堆卡牌的卡牌定义。
  输入参数：entries：待登记的条目。
  返 回 值：无。
  说    明：处理过程中调用 BladePool、Build。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：FinalizePileCards
  功    能：完成牌堆卡牌。
  输入参数：entries：待登记的条目。
  返 回 值：无。
  说    明：处理过程中调用 card.CanPlayForm、Exhaust、Self。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：PileCardsChoice
  功    能：取得牌堆卡牌选择。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态；index：目标索引。
  返 回 值：牌堆卡牌选择对应的文本。
  说    明：处理过程中调用 CardId。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：DescribePileCards
  功    能：生成牌堆卡牌的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 CardId、PileCardsChoice、AttackCount。
 ***************************************************************************/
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
