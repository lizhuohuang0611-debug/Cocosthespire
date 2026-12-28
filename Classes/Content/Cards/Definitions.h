/***************************************************************************
  文件名称：Definitions.h
  功    能：声明用于组织卡牌定义、效果构造函数和注册入口的接口和数据类型。
  调用关系：BattleFacadeAdapter、CardCatalog、CardDescriptions 引用本文件的声明，
            主要使用 CardCatalog、StatusIds 中的声明。
  说    明：使用 CardCatalog、StatusIds 定义的类型表达游戏内容数据。
 ***************************************************************************/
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

/***************************************************************************
  类型名称：Pool
  功    能：保存候选池相关的候选池。
  说    明：通过 Add、Pending、Multiplayer 提供相关操作。
 ***************************************************************************/
struct Pool {
  CardPool pool;
  std::vector<CardInfo>& entries;

  /***************************************************************************
    函数名称：Add
    功    能：向当前卡池添加卡牌目录条目。
    输入参数：number：池内编号；name：卡牌的显示名称；kind：本次操作的类别；rarity：稀有度；
              base：修正前的基础值；upgraded：升级后的可选卡牌形态。
    返 回 值：无。
    说    明：查询 Pool 当前保存的数据。
   ***************************************************************************/
  void Add(std::uint16_t number, const char* name, CardKind kind, Rarity rarity,
           CardForm base, std::optional<CardForm> upgraded);
  /***************************************************************************
    函数名称：Pending
    功    能：登记暂未提供可执行形态的卡牌。
    输入参数：number：池内编号；name：卡牌的显示名称；kind：本次操作的类别；rarity：稀有度；
              base：修正前的基础值；upgraded：升级后的可选数值；
              multiplayerOnly：是否联机仅，默认为 false。
    返 回 值：无。
    说    明：查询 Pool 当前保存的数据。
   ***************************************************************************/
  void Pending(std::uint16_t number, const char* name, CardKind kind,
               Rarity rarity, std::optional<int> base,
               std::optional<int> upgraded, bool multiplayerOnly = false);
  /***************************************************************************
    函数名称：Multiplayer
    功    能：联机。
    输入参数：number：池内编号；name：卡牌的显示名称；kind：本次操作的类别；rarity：稀有度；
              base：修正前的基础值；upgraded：升级后的卡牌形态。
    返 回 值：无。
    说    明：处理过程中调用 Add。
   ***************************************************************************/
  void Multiplayer(std::uint16_t number, const char* name, CardKind kind,
                   Rarity rarity, CardForm base, CardForm upgraded) {
    Add(number, name, kind, rarity, std::move(base), std::move(upgraded));
    entries.back().multiplayerOnly = true;
  }
  // 仅注册基础版，保留尚未实现的升级版费用。
  /***************************************************************************
    函数名称：BaseOnly
    功    能：登记只有基础形态的卡牌。
    输入参数：number：池内编号；name：卡牌的显示名称；kind：本次操作的类别；rarity：稀有度；
              base：修正前的基础值；upgradedCost：升级费用。
    返 回 值：无。
    说    明：查询 Pool 当前保存的数据。
   ***************************************************************************/
  void BaseOnly(std::uint16_t number, const char* name, CardKind kind,
                Rarity rarity, CardForm base, int upgradedCost);
};

/***************************************************************************
  函数名称：Ironclad
  功    能：登记战士的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：用于游戏内容中的组织卡牌定义、效果构造函数和注册入口。
 ***************************************************************************/
void Ironclad(Pool cards);
/***************************************************************************
  函数名称：Silent
  功    能：登记猎手的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：用于游戏内容中的组织卡牌定义、效果构造函数和注册入口。
 ***************************************************************************/
void Silent(Pool cards);
/***************************************************************************
  函数名称：Ronin
  功    能：登记浪人的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：用于游戏内容中的组织卡牌定义、效果构造函数和注册入口。
 ***************************************************************************/
void Ronin(Pool cards);
/***************************************************************************
  函数名称：Colorless
  功    能：登记无色牌的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：用于游戏内容中的组织卡牌定义、效果构造函数和注册入口。
 ***************************************************************************/
void Colorless(Pool cards);
/***************************************************************************
  函数名称：SpecialCards
  功    能：登记特殊卡牌的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：用于游戏内容中的组织卡牌定义、效果构造函数和注册入口。
 ***************************************************************************/
void SpecialCards(Pool cards);
/***************************************************************************
  函数名称：MerchantCards
  功    能：登记商人卡牌的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：用于游戏内容中的组织卡牌定义、效果构造函数和注册入口。
 ***************************************************************************/
void MerchantCards(Pool cards);
// 所有池完成登记后再发布依赖类型白名单或随机候选的形态。
/***************************************************************************
  函数名称：FinalizePools
  功    能：完成候选池。
  输入参数：entries：待登记的条目。
  返 回 值：无。
  说    明：用于游戏内容中的组织卡牌定义、效果构造函数和注册入口。
 ***************************************************************************/
void FinalizePools(std::vector<CardInfo>& entries);
/***************************************************************************
  函数名称：HasStrikeTag
  功    能：检查是否存在打击标记。
  输入参数：id：卡牌定义编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于游戏内容中的组织卡牌定义、效果构造函数和注册入口。
 ***************************************************************************/
bool HasStrikeTag(battle::CardDefinitionId id);

// Self 无须选目标，Enemy 选择一个敌人。自身与全体敌人效果均独立于命令目标。
/***************************************************************************
  函数名称：Self
  功    能：构造无需指定目标的卡牌形态。
  输入参数：cost：本次所需的费用；effects：按声明顺序排列的效果。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline CardForm Self(int cost, std::vector<EffectSpec> effects) {
  return {cost, {}, false, false, std::move(effects)};
}
/***************************************************************************
  函数名称：Enemy
  功    能：构造指定一名存活敌人的卡牌形态。
  输入参数：cost：本次所需的费用；effects：按声明顺序排列的效果。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline CardForm Enemy(int cost, std::vector<EffectSpec> effects) {
  return {cost,
          {battle::TargetDomain::LivingEnemies, 1, 1},
          false,
          false,
          std::move(effects)};
}
/***************************************************************************
  函数名称：Ally
  功    能：构造指定一名其他存活玩家的卡牌形态。
  输入参数：cost：本次所需的费用；effects：按声明顺序排列的效果。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline CardForm Ally(int cost, std::vector<EffectSpec> effects) {
  return {cost,
          {battle::TargetDomain::OtherLivingPlayers, 1, 1},
          false,
          false,
          std::move(effects)};
}
/***************************************************************************
  函数名称：Exhaust
  功    能：将卡牌形态标记为打出后消耗。
  输入参数：form：卡牌当前形态。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline CardForm Exhaust(CardForm form) {
  form.exhaustOnPlay = true;
  return form;
}
/***************************************************************************
  函数名称：Retain
  功    能：将卡牌形态标记为保留。
  输入参数：form：卡牌当前形态。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline CardForm Retain(CardForm form) {
  form.retain = true;
  return form;
}
/***************************************************************************
  函数名称：Innate
  功    能：为卡牌形态设置固有标记。
  输入参数：form：卡牌当前形态。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline CardForm Innate(CardForm form) {
  form.innate = true;
  return form;
}
/***************************************************************************
  函数名称：CopyToDiscard
  功    能：构造复制转为弃牌的效果规格。
  输入参数：无。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec CopyToDiscard() {
  return {TargetBinding::Actor,
          battle::CopyCardsSpec{battle::CardCopySource::Resolving, 1,
                                battle::CardZone::Discard}};
}
/***************************************************************************
  函数名称：Shivs
  功    能：构造小刀的效果规格。
  输入参数：count：本次处理的数量；upgraded：是否使用升级形态，默认为 false；
            targets：按选择顺序提供的目标集合，默认为 TargetBinding::Actor。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec Shivs(std::uint32_t count, bool upgraded = false,
                                 TargetBinding targets = TargetBinding::Actor) {
  return {targets, battle::GenerateCardsSpec{
                       {{CardId(CardPool::Special, 2), upgraded}}, count}};
}
/***************************************************************************
  函数名称：AllHand
  功    能：构造全部手牌的效果规格。
  输入参数：destination：移动后的目标牌区；allowed：允许，默认为 std::nullopt。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec AllHand(
    std::optional<battle::CardZone> destination,
    std::optional<std::vector<battle::CardDefinitionId>> allowed =
        std::nullopt) {
  return {TargetBinding::Actor,
          battle::AutomaticCardSelectionSpec{battle::TargetDomain::OwnHand,
                                             battle::CardSelectionMode::All,
                                             destination, std::move(allowed)}};
}
/***************************************************************************
  函数名称：Hit
  功    能：构造对命令目标造成伤害的效果。
  输入参数：amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec Hit(int amount) {
  return {TargetBinding::CommandTargets, battle::DealDamageSpec{amount}};
}
/***************************************************************************
  函数名称：HitAll
  功    能：构造对所有存活敌人造成伤害的效果。
  输入参数：amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec HitAll(int amount) {
  return {TargetBinding::AllLivingEnemies, battle::DealDamageSpec{amount}};
}
/***************************************************************************
  函数名称：Block
  功    能：构造施放者获得格挡的效果。
  输入参数：amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec Block(int amount) {
  return {TargetBinding::Actor, battle::GainBlockSpec{amount}};
}
/***************************************************************************
  函数名称：Draw
  功    能：构造施放者抽牌的效果。
  输入参数：count：本次处理的数量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec Draw(std::uint32_t count) {
  return {TargetBinding::Actor, battle::DrawCardsSpec{count}};
}
/***************************************************************************
  函数名称：Energy
  功    能：构造施放者获得能量的效果。
  输入参数：amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec Energy(int amount) {
  return {TargetBinding::Actor, battle::GainEnergySpec{amount}};
}
/***************************************************************************
  函数名称：Heal
  功    能：构造施放者恢复生命的效果。
  输入参数：amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec Heal(int amount) {
  return {TargetBinding::Actor, battle::HealSpec{amount}};
}
/***************************************************************************
  函数名称：Remove
  功    能：构造移除状态的效果。
  输入参数：id：状态类型编号；count：本次处理的数量，默认为 {}。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec Remove(battle::StatusTypeId id,
                                  std::optional<std::uint32_t> count = {}) {
  return {TargetBinding::Actor, battle::RemoveStatusSpec{id, count}};
}
// 选择须紧邻移牌效果；候选取自执行到此处时的本人牌区。
/***************************************************************************
  函数名称：ChooseDiscard
  功    能：构造从弃牌堆选择卡牌的请求。
  输入参数：无。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec ChooseDiscard() {
  return {TargetBinding::Actor,
          battle::RequestChoiceSpec{{battle::TargetDomain::OwnDiscard, 1, 1}}};
}
/***************************************************************************
  函数名称：ChooseHand
  功    能：构造从手牌选择卡牌的请求。
  输入参数：minCount：最小数量，默认为 1；maxCount：最大数量，默认为 1。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec ChooseHand(std::uint8_t minCount = 1,
                                      std::uint8_t maxCount = 1) {
  return {TargetBinding::Actor,
          battle::RequestChoiceSpec{
              {battle::TargetDomain::OwnHand, minCount, maxCount}}};
}
/***************************************************************************
  函数名称：DiscardChosen
  功    能：构造将所选卡牌移入弃牌堆的效果。
  输入参数：无。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec DiscardChosen() {
  return {TargetBinding::ChoiceTargets,
          battle::MoveChosenCardsSpec{battle::CardZone::Discard}};
}
/***************************************************************************
  函数名称：ExhaustChosen
  功    能：构造消耗所选卡牌的效果。
  输入参数：无。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec ExhaustChosen() {
  return {TargetBinding::ChoiceTargets,
          battle::MoveChosenCardsSpec{battle::CardZone::Exhaust}};
}
/***************************************************************************
  函数名称：TopChosen
  功    能：构造将所选卡牌移至牌堆顶部的效果。
  输入参数：无。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec TopChosen() {
  return {TargetBinding::ChoiceTargets,
          battle::MoveChosenCardsSpec{battle::CardZone::Draw}};
}
/***************************************************************************
  函数名称：LoseHp
  功    能：构造施放者支付生命的效果。
  输入参数：amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec LoseHp(int amount) {
  return {TargetBinding::Actor, battle::PayHpSpec{amount}};
}
/***************************************************************************
  函数名称：Give
  功    能：构造对命令目标施加状态的效果。
  输入参数：id：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec Give(battle::StatusTypeId id, int stacks) {
  return {TargetBinding::CommandTargets, battle::ApplyStatusSpec{id, stacks}};
}
/***************************************************************************
  函数名称：GiveAll
  功    能：构造对所有存活敌人施加状态的效果。
  输入参数：id：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec GiveAll(battle::StatusTypeId id, int stacks) {
  return {TargetBinding::AllLivingEnemies, battle::ApplyStatusSpec{id, stacks}};
}
/***************************************************************************
  函数名称：Gain
  功    能：构造施放者获得状态的效果。
  输入参数：id：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline PrimitiveEffectSpec Gain(battle::StatusTypeId id, int stacks) {
  return {TargetBinding::Actor, battle::ApplyStatusSpec{id, stacks}};
}

/***************************************************************************
  类型名称：Rule
  功    能：区分规则的取值。
  说    明：取值包括 BlockDamage、DoubleVulnerable、VulnerableDamage、ExtraHitIfVulnerable、StrengthBlock 等。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：Dynamic
  功    能：构造动态的效果规格。
  输入参数：rule：限制候选和选择数量的规则；args：32 位有符号整数列表参数，默认为 {}。
  返 回 值：自定义效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
inline battle::CustomEffectSpec Dynamic(Rule rule,
                                        std::vector<std::int32_t> args = {}) {
  return {static_cast<battle::ContentRuleId>(rule), std::move(args)};
}

}  // namespace cts::content::cards

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_CARDS_DEFINITIONS_H_
