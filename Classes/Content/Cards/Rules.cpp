/***************************************************************************
  文件名称：Rules.cpp
  功    能：实现依赖战斗上下文的特殊卡牌效果求值。
  调用关系：由游戏内容模块编译，主要使用 Definitions 中的声明。
  说    明：本文件属于游戏内容模块，负责实现依赖战斗上下文的特殊卡牌效果求值。
 ***************************************************************************/
/***************************************************************************
  规则只读执行时视图，返回基础规格。伤害修正、死亡、抽牌和归堆仍由 core 结算。
 ***************************************************************************/
#include "Content/Cards/Definitions.h"

#include <algorithm>
#include <limits>

namespace cts::content::cards {
namespace {
using namespace cts::battle;

/***************************************************************************
  函数名称：Find
  功    能：获取参战实体视图。
  输入参数：view：待补充的公开视图；id：实体编号。
  返 回 值：参战实体的公开属性指针。
  说    明：用于游戏内容中的实现依赖战斗上下文的特殊卡牌效果求值。
 ***************************************************************************/
const CombatantView* Find(const EffectReadView& view, EntityId id) {
  const auto it =
      std::find_if(view.combatants.begin(), view.combatants.end(),
                   [id](const auto& item) { return item.id == id; });
  return it == view.combatants.end() ? nullptr : &*it;
}

/***************************************************************************
  函数名称：Stacks
  功    能：查询指定状态的层数。
  输入参数：target：效果作用的目标；type：状态类型编号；includeSuppressed：是否include抑制，
            默认为 false。
  返 回 值：该状态的层数。
  说    明：处理过程中调用 SuppressedBySleep。
 ***************************************************************************/
int Stacks(const CombatantView* target, StatusTypeId type,
           bool includeSuppressed = false) {
  if (target && target->hp > 0) {
    for (const auto& status : target->statuses) {
      if (status.type != type) continue;
      if (!includeSuppressed && SuppressedBySleep(type, status.stacks) &&
          std::any_of(target->statuses.begin(), target->statuses.end(),
                      [](const auto& entry) {
                        return IsSleepStatus(entry.type) && entry.stacks > 0;
                      }))
        return 0;
      return status.stacks;
    }
  }
  return 0;
}

// 出牌已经离手，按定义而非牌名或费用识别其余手牌（包含升级与重复实例）。
/***************************************************************************
  函数名称：CountInHand
  功    能：取得数量中的手牌。
  输入参数：view：待补充的公开视图；kind：本次操作的类别。
  返 回 值：数量中的手牌。
  说    明：用于游戏内容中的实现依赖战斗上下文的特殊卡牌效果求值。
 ***************************************************************************/
int CountInHand(const EffectReadView& view, CardKind kind) {
  return static_cast<int>(std::count_if(
      view.ownHand.begin(), view.ownHand.end(), [kind](const auto& card) {
        const auto* info = FindCardInfo(card.definition);
        return info && info->kind == kind;
      }));
}

// 以项目卡池的稳定编号标记打击，不从本地化显示名推断。重复副本逐张计数。
/***************************************************************************
  函数名称：IsStrike
  功    能：判断是否打击。
  输入参数：card：卡牌控件。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 CardId。
 ***************************************************************************/
bool IsStrike(const CardView& card) {
  switch (card.definition) {
    case CardId(CardPool::Ironclad, 1):
    case CardId(CardPool::Ironclad, 108):
    case CardId(CardPool::Ironclad, 109):
    case CardId(CardPool::Ironclad, 110):
    case CardId(CardPool::Ironclad, 113):
    case CardId(CardPool::Ironclad, 201):
    case CardId(CardPool::Silent, 1):
    case CardId(CardPool::Silent, 104):
    case CardId(CardPool::Ronin, 1):
    case CardId(CardPool::Ronin, 108):
    case CardId(CardPool::Ronin, 110):
    case CardId(CardPool::Ronin, 203):
    case CardId(CardPool::Ronin, 205):
    case CardId(CardPool::Colorless, 27):
    case CardId(CardPool::Colorless, 48):
    case CardId(CardPool::Colorless, 53):
      return true;
    default:
      return false;
  }
}

// 只认本组实际从手牌移向指定牌区的实例；仅选择、零移动不触发奖励。
/***************************************************************************
  函数名称：MovedFromHand
  功    能：移动来源手牌。
  输入参数：view：待补充的公开视图；destination：移动后的目标牌区。
  返 回 值：移动来源手牌。
  说    明：用于游戏内容中的实现依赖战斗上下文的特殊卡牌效果求值。
 ***************************************************************************/
std::uint32_t MovedFromHand(const EffectReadView& view, CardZone destination) {
  const auto& selection = view.lastSelection;
  if (!selection || selection->source != CardZone::Hand ||
      selection->destination != destination)
    return 0;
  return static_cast<std::uint32_t>(selection->cards.size());
}

// 统一检查数值范围，超出 int32 时交由核心的负值校验拒绝。
/***************************************************************************
  函数名称：Amount
  功    能：计算用于结算的数值。
  输入参数：value：待处理的值。
  返 回 值：数值。
  说    明：用于游戏内容中的实现依赖战斗上下文的特殊卡牌效果求值。
 ***************************************************************************/
int Amount(std::uint64_t value) {
  return value <= std::numeric_limits<std::int32_t>::max()
             ? static_cast<int>(value)
             : -1;
}

// 参数为 [基础值, 每单位增量]。
/***************************************************************************
  函数名称：Scaled
  功    能：计算数值中的缩放后。
  输入参数：args：32 位有符号整数列表参数；units：单位。
  返 回 值：缩放后。
  说    明：用于游戏内容中的实现依赖战斗上下文的特殊卡牌效果求值。
 ***************************************************************************/
int Scaled(const std::vector<std::int32_t>& args, std::int64_t units) {
  const auto value = args[0] + args[1] * units;
  if (value > std::numeric_limits<std::int32_t>::max()) return -1;
  return static_cast<int>(std::max<std::int64_t>(value, 0));
}

/***************************************************************************
  类型名称：CardRule
  功    能：保存牌规则相关的规则、arity。
  说    明：继承 IContentRule，实现 id、evaluate。
 ***************************************************************************/
class CardRule final : public IContentRule {
 public:
  /***************************************************************************
    函数名称：CardRule
    功    能：初始化 CardRule 对象，接收规则、arity。
    输入参数：rule：限制候选和选择数量的规则；arity：数量参数。
    返 回 值：无。
    说    明：由 CardRule 提供，使用当前实例的状态。
   ***************************************************************************/
  CardRule(Rule rule, std::size_t arity) : rule_(rule), arity_(arity) {}
  /***************************************************************************
    函数名称：id
    功    能：读取当前规则或对象的编号。
    输入参数：无。
    返 回 值：内容规则编号。
    说    明：以 static_cast<ContentRuleId>(rule_) 为依据。
   ***************************************************************************/
  ContentRuleId id() const { return static_cast<ContentRuleId>(rule_); }

  /***************************************************************************
    函数名称：evaluate
    功    能：根据效果上下文计算基础效果序列。
    输入参数：view：待补充的公开视图；args：32 位有符号整数列表参数。
    返 回 值：按执行顺序组织的效果规格列表。
    说    明：由调用方解释生成的规格并执行实际结算。
   ***************************************************************************/
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& args) const override {
    // 添柴的首项为升级标记，后续是构建目录时确定的非空候选表。
    const bool wrongSize = rule_ == Rule::GeneratePerExhaust
                               ? args.size() < arity_
                               : args.size() != arity_;
    if (wrongSize ||
        std::any_of(args.begin(), args.end(), [](int n) { return n < 0; })) {
      return {};
    }
    const auto* actor = Find(view, view.actor);
    const auto* enemy =
        view.targets.size() == 1 ? Find(view, view.targets.front()) : nullptr;
    const int vulnerable = Stacks(enemy, kVulnerableStatus);
    const int focus = Stacks(actor, kFocusStatus);
    switch (rule_) {
      case Rule::BlockDamage:
        if (actor) return {Hit(actor->block)};
        break;
      case Rule::DoubleVulnerable: {
        const int recorded = Stacks(enemy, kVulnerableStatus, true);
        if (recorded) return {Give(kVulnerableStatus, recorded)};
        break;
      }
      case Rule::VulnerableDamage:
        return {Hit(Scaled(args, vulnerable))};
      case Rule::ExtraHitIfVulnerable:
        if (vulnerable) return {Hit(args[0])};
        break;
      case Rule::StrengthBlock: {
        const auto strength =
            static_cast<std::int64_t>(Stacks(actor, kStrengthStatus)) +
            Stacks(actor, kTemporaryStrengthStatus);
        return {Block(Scaled(args, strength))};
      }
      case Rule::VulnerableStrength:
        if (vulnerable) return {Gain(kStrengthStatus, vulnerable)};
        break;
      case Rule::ContinueOnAttack:
      case Rule::BlockOnDrawnSkill:
        if (!view.lastDrawnCards.empty()) {
          const auto* last =
              FindCardInfo(view.lastDrawnCards.back().definition);
          if (rule_ == Rule::ContinueOnAttack && last && last->kind == Attack)
            return {Draw(1)};
          if (rule_ == Rule::BlockOnDrawnSkill && last && last->kind == Skill)
            return {Block(args[0])};
        }
        break;
      case Rule::ExhaustDamage:
        return {Hit(Amount(args[0] + static_cast<std::uint64_t>(args[1]) *
                                         view.ownExhaustCount))};
      case Rule::ExhaustThreshold:
        if (view.ownExhaustCount >= static_cast<std::size_t>(args[0]))
          return {HitAll(args[1])};
        break;
      case Rule::AllyBlock:
        if (actor)
          return {{TargetBinding::CommandPlayer, GainBlockSpec{actor->block}}};
        break;
      case Rule::ExtraHitsAfterHpLoss:
        if (view.roundHistory.hpLost) {
          return std::vector<PrimitiveEffectSpec>(args[1], Hit(args[0]));
        }
        break;
      case Rule::BlockAfterExhaust:
        if (view.roundHistory.cardsExhausted) return {Block(args[0])};
        break;
      case Rule::BlockPerExhaust:
      case Rule::BlockPerDiscard: {
        const auto zone = rule_ == Rule::BlockPerExhaust ? CardZone::Exhaust
                                                         : CardZone::Discard;
        return std::vector<PrimitiveEffectSpec>(MovedFromHand(view, zone),
                                                Block(args[0]));
      }
      case Rule::HitsPerExhaust:
        return std::vector<PrimitiveEffectSpec>(
            MovedFromHand(view, CardZone::Exhaust), Hit(args[0]));
      case Rule::GeneratePerExhaust: {
        const auto count = MovedFromHand(view, CardZone::Exhaust);
        if (!count) break;
        GenerateCardsSpec generate;
        generate.count = count;
        for (std::size_t i = 1; i < args.size(); ++i) {
          const auto* info =
              FindCardInfo(static_cast<CardDefinitionId>(args[i]));
          if (info && info->IsCharacterReward(view.players.size() > 1)) {
            generate.pool.push_back({info->id, args[0] != 0});
          }
        }
        return {{TargetBinding::Actor, std::move(generate)}};
      }
      case Rule::StrikeDamage: {
        // 结算中的完美打击已离手，本身单独计一次。
        std::int64_t count = 1;
        for (const auto* pile : {&view.ownHand, &view.ownDraw, &view.ownDiscard,
                                 &view.ownExhaust}) {
          count += std::count_if(pile->begin(), pile->end(), IsStrike);
        }
        return {Hit(Scaled(args, count))};
      }
      case Rule::DrawPerDiscard:
      case Rule::ShivsPerDiscard: {
        const auto count = MovedFromHand(view, CardZone::Discard);
        if (!count) break;
        if (rule_ == Rule::DrawPerDiscard) return {Draw(count)};
        return {Shivs(count, args[0] != 0)};
      }
      case Rule::RoundDiscardDamage: {
        const int discarded = Amount(view.roundHistory.cardsDiscarded);
        return {Hit(discarded < 0 ? -1 : Scaled(args, discarded))};
      }
      case Rule::BattleDrawDamage: {
        // 按本人本场实抽计数，包含开场额外抽牌；不把检索、置顶或抽牌请求计入。
        const auto& history = view.battleHistory;
        constexpr auto limit = std::numeric_limits<std::int32_t>::max();
        if (history.normalDrawn >= limit ||
            history.extraDrawn >= limit - history.normalDrawn) {
          return {Hit(-1)};  // 交由核心拒绝，避免无符号加法回绕。
        }
        return {Hit(Amount(1 + history.normalDrawn + history.extraDrawn))};
      }
      case Rule::PoisonIfPoisoned:
        if (Stacks(enemy, kPoisonStatus, true) > 0)
          return {Give(kPoisonStatus, args[0])};
        break;
      case Rule::HitsPerSkill:
        // 零段返回空列表；不能用一段 0 基础伤害代替，否则力量仍会加伤。
        return std::vector<PrimitiveEffectSpec>(CountInHand(view, Skill),
                                                Hit(args[0]));
      case Rule::HandPenalty:
        return {Hit(Scaled(args, -static_cast<int>(view.ownHand.size())))};
      case Rule::EnemyPoisonBlock: {
        std::uint64_t poison = 0;
        for (const auto& target : view.enemies)
          poison += Stacks(&target, kPoisonStatus);
        return {Block(Amount(poison))};
      }
      case Rule::FocusBlock:
        return {Block(focus)};
      case Rule::HitWithoutFocus:
        if (!focus) return {Hit(args[0])};
        break;
      case Rule::FocusPenalty:
        return {Block(std::max(0, args[0] - focus))};
      case Rule::FocusOnKill:
        if (enemy && view.lastDamage && view.lastDamage->target == enemy->id &&
            view.lastDamage->killed)
          return {Gain(kFocusStatus, args[0])};
        break;
      case Rule::DrawOnRend: {
        // 命中前锁定条件，抽牌仍排在两段之后。目标中途死亡或转阶段不重判。
        std::vector<PrimitiveEffectSpec> effects{Hit(args[0]), Hit(args[0])};
        if (Stacks(enemy, kRendStatus) > 0) effects.push_back(Draw(args[1]));
        return effects;
      }
      case Rule::TopCardBonus:
        if (MovedFromHand(view, CardZone::Draw) == 1) {
          const auto* top =
              FindCardInfo(view.lastSelection->cards.front().definition);
          if (top && top->kind == Attack)
            return {GiveAll(kTemporaryStrengthStatus, -args[0])};
          if (top) return {Energy(1)};
        }
        break;
      case Rule::LeftmostDamage:
        return {Hit(Amount(static_cast<std::uint64_t>(args[0]) *
                           (view.resolvingHandIndex == 0 ? 3 : 1)))};
      case Rule::GainWithoutFocus:
        if (!focus) return {Gain(kFocusStatus, args[0])};
        break;
      case Rule::SpendFocus: {
        const auto spent = std::min(focus, args[0]);
        if (spent)
          return {Remove(kFocusStatus, spent),
                  Block(Amount(static_cast<std::uint64_t>(spent) * args[1]))};
        break;
      }
      case Rule::ConvertFocus:
        if (focus) return {Remove(kFocusStatus), Gain(kStrengthStatus, focus)};
        break;
      case Rule::DrawnEnergy: {
        std::uint64_t energy = 0;
        for (const auto& card : view.lastDrawnCards)
          energy += std::max(card.energyCost, 0);
        return {Energy(Amount(energy))};
      }
      case Rule::DrawPileDamage:
        return {Hit(Amount(view.ownDrawCount))};
      case Rule::EmptyHandBonus:
        if (view.ownHand.empty())
          return {Draw(static_cast<std::uint32_t>(args[0])), Energy(args[0])};
        break;
      case Rule::PriorPlays: {
        // P6 已登记本次成功付费的出牌。按本人的整场次数计，不计本次。
        const auto played = view.battleHistory.cardsPlayed;
        return {Hit(Amount(played ? played - 1 : 0))};
      }
      case Rule::DrawWithoutAttack:
        if (!CountInHand(view, Attack))
          return {Draw(static_cast<std::uint32_t>(args[0]))};
        break;
      case Rule::DebuffDamage: {
        // 与 P6 的人工制品分类一致，负属性按独立状态 ID 计种，不数层数。
        const int types = (vulnerable > 0) + (Stacks(enemy, kWeakStatus) > 0) +
                          (Stacks(enemy, kPoisonStatus) > 0) +
                          (Stacks(enemy, kFrailStatus) > 0) +
                          (Stacks(enemy, kRendStatus) > 0) +
                          (Stacks(enemy, kStrengthStatus) < 0) +
                          (Stacks(enemy, kDexterityStatus) < 0) +
                          (Stacks(enemy, kPetrifyStatus) > 0) +
                          (Stacks(enemy, kTemporaryStrengthStatus) < 0) +
                          (Stacks(enemy, kTemporaryDexterityStatus) < 0);
        return {Hit(Scaled(args, types))};
      }
    }
    return {};
  }

 private:
  Rule rule_;
  std::size_t arity_;
};

const CardRule kRules[] = {
    {Rule::BlockDamage, 0},        {Rule::DoubleVulnerable, 0},
    {Rule::VulnerableDamage, 2},   {Rule::ExtraHitIfVulnerable, 1},
    {Rule::StrengthBlock, 2},      {Rule::VulnerableStrength, 0},
    {Rule::ContinueOnAttack, 0},   {Rule::PoisonIfPoisoned, 1},
    {Rule::HitsPerSkill, 1},       {Rule::HandPenalty, 2},
    {Rule::ExhaustDamage, 2},      {Rule::ExhaustThreshold, 2},
    {Rule::AllyBlock, 0},          {Rule::ExtraHitsAfterHpLoss, 2},
    {Rule::BlockAfterExhaust, 1},  {Rule::StrikeDamage, 2},
    {Rule::BlockPerExhaust, 1},    {Rule::HitsPerExhaust, 1},
    {Rule::GeneratePerExhaust, 2}, {Rule::BlockOnDrawnSkill, 1},
    {Rule::EnemyPoisonBlock, 0},   {Rule::BattleDrawDamage, 0},
    {Rule::RoundDiscardDamage, 2}, {Rule::DrawPerDiscard, 0},
    {Rule::ShivsPerDiscard, 1},    {Rule::FocusBlock, 0},
    {Rule::HitWithoutFocus, 1},    {Rule::FocusPenalty, 1},
    {Rule::FocusOnKill, 1},        {Rule::DrawOnRend, 2},
    {Rule::GainWithoutFocus, 1},   {Rule::SpendFocus, 2},
    {Rule::ConvertFocus, 0},       {Rule::DrawnEnergy, 0},
    {Rule::TopCardBonus, 1},       {Rule::BlockPerDiscard, 1},
    {Rule::LeftmostDamage, 1},     {Rule::DrawWithoutAttack, 1},
    {Rule::DebuffDamage, 2},       {Rule::EmptyHandBonus, 1},
    {Rule::PriorPlays, 0},         {Rule::DrawPileDamage, 0}};

}  // namespace

/***************************************************************************
  函数名称：HasStrikeTag
  功    能：检查是否存在打击标记。
  输入参数：id：卡牌定义编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 IsStrike。
 ***************************************************************************/
bool HasStrikeTag(CardDefinitionId id) {
  return IsStrike(CardView{CardInstanceId{}, id, false, 0});
}

/***************************************************************************
  函数名称：FinalizePools
  功    能：完成候选池。
  输入参数：entries：待登记的条目。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Self、publish。
 ***************************************************************************/
void FinalizePools(std::vector<CardInfo>& entries) {
  // 目录还在初始化：只读传入的完整元数据，不能回调 FindCardInfo / CardCatalog。
  std::vector<CardDefinitionId> attacks, skills, nonAttacks;
  for (const auto& entry : entries) {
    (entry.kind == Attack ? attacks : nonAttacks).push_back(entry.id);
    if (entry.kind == Skill) skills.push_back(entry.id);
  }
  const auto publish = [](CardInfo& entry, CardForm base, CardForm upgraded) {
    entry.playable = CardDefinition{entry.id, std::string(entry.name),
                                    std::move(base), std::move(upgraded)};
  };
  for (auto& entry : entries) {
    if (entry.id == CardId(CardPool::Colorless, 14) ||
        entry.id == CardId(CardPool::Colorless, 15)) {
      const auto& allowed =
          entry.id == CardId(CardPool::Colorless, 14) ? skills : attacks;
      if (allowed.empty()) continue;
      const auto search = Self(
          0, {PrimitiveEffectSpec{
                  TargetBinding::Actor,
                  RequestChoiceSpec{{TargetDomain::OwnDraw, 1, 1}, allowed}},
              PrimitiveEffectSpec{TargetBinding::ChoiceTargets,
                                  MoveChosenCardsSpec{CardZone::Hand}}});
      publish(entry, Exhaust(search), search);
    } else if (entry.id == CardId(CardPool::Ironclad, 226) &&
               !nonAttacks.empty()) {
      const auto exhaust = AllHand(CardZone::Exhaust, nonAttacks);
      publish(entry, Self(1, {exhaust, Dynamic(Rule::BlockPerExhaust, {5})}),
              Self(1, {exhaust, Dynamic(Rule::BlockPerExhaust, {7})}));
    } else if (entry.id == CardId(CardPool::Ironclad, 315) &&
               !attacks.empty()) {
      const auto select = AllHand(std::nullopt, attacks);
      const auto rock = [&](bool upgraded) {
        return Self(
            0, {select, PrimitiveEffectSpec{
                            TargetBinding::Actor,
                            TransformSelectedCardsSpec{
                                {CardId(CardPool::Special, 1), upgraded}}}});
      };
      publish(entry, rock(false), rock(true));
    }
  }

  // 最后再取战士各形态的常规牌，含刚发布的定义及添柴自身。以稳定 ID 排序，
  // 不让目录登记顺序改变同种子结果；多人限定由执行时的实际席位数筛选。
  for (auto& entry : entries) {
    if (entry.id != CardId(CardPool::Ironclad, 316)) continue;
    const auto stoke = [&](bool upgraded) {
      std::vector<std::int32_t> args{upgraded ? 1 : 0};
      for (const auto& card : entries) {
        // 常规索引中狂宴、时候未到明确禁止战斗内随机生成，不影响战后奖励。
        if (card.id == CardId(CardPool::Ironclad, 302) ||
            card.id == CardId(CardPool::Ironclad, 312))
          continue;
        if (card.pool == CardPool::Ironclad && card.IsCharacterReward(true) &&
            (card.id == entry.id || card.CanPlayForm(upgraded))) {
          args.push_back(static_cast<std::int32_t>(card.id));
        }
      }
      std::sort(args.begin() + 1, args.end());
      return Self(1, {AllHand(CardZone::Exhaust),
                      Dynamic(Rule::GeneratePerExhaust, std::move(args))});
    };
    publish(entry, stoke(false), stoke(true));
  }
}

}  // namespace cts::content::cards

namespace cts::content {

/***************************************************************************
  函数名称：CardRegistry::findRule
  功    能：按定义编号查找规则。
  输入参数：id：待定位的内容规则编号。
  返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
  说    明：处理过程中调用 rule.id。
 ***************************************************************************/
const battle::IContentRule* CardRegistry::findRule(
    battle::ContentRuleId id) const {
  for (const auto& rule : cards::kRules) {
    if (rule.id() == id) return &rule;
  }
  return nullptr;
}

}  // namespace cts::content
