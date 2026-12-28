/***************************************************************************
  文件名称：AdvancedCards.cpp
  功    能：实现汇集特殊卡牌的注册入口和说明接口。
  调用关系：CardCatalog、CardDescriptions、AutoCards 引用本文件的实现，
            主要使用 Definitions 中的声明。
  说    明：对应 AdvancedCards.h 的接口，文件内辅助逻辑服务于汇集特殊卡牌的注册入口和说明接口。
 ***************************************************************************/
#include "Content/Cards/AdvancedCards.h"

#include <map>
#include <string>
#include <utility>

#include "Content/Cards/Definitions.h"

namespace cts::content::cards {
/***************************************************************************
  函数名称：RegisterAdvancedHeroes
  功    能：登记高级角色的卡牌定义。
  输入参数：entries：待登记的条目。
  返 回 值：无。
  说    明：用于游戏内容中的汇集特殊卡牌的注册入口和说明接口。
 ***************************************************************************/
void RegisterAdvancedHeroes(std::vector<CardInfo>& entries);
/***************************************************************************
  函数名称：DescribeAdvancedHero
  功    能：生成高级角色的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：用于界面展示的中文说明。
  说    明：用于游戏内容中的汇集特殊卡牌的注册入口和说明接口。
 ***************************************************************************/
std::string DescribeAdvancedHero(battle::CardDefinitionId id, bool upgraded);
/***************************************************************************
  函数名称：AdvancedHeroChoice
  功    能：高级角色选择。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态；index：目标索引。
  返 回 值：高级角色选择对应的文本。
  说    明：用于游戏内容中的汇集特殊卡牌的注册入口和说明接口。
 ***************************************************************************/
std::string AdvancedHeroChoice(battle::CardDefinitionId id, bool upgraded,
                               std::size_t index);

namespace {
using battle::CardChange;
using battle::CardDefinitionId;
using battle::CardSet;
using battle::CardTriggerSpec;
using battle::ChangeDuration;
using battle::RepeatedAttackSpec;
using battle::RepeatSource;
/***************************************************************************
  类型名称：Timing
  功    能：为触发时机定义类型别名。
  说    明：对应 battle::CardTiming，用于游戏内容中的触发时机。
 ***************************************************************************/
using Timing = battle::CardTiming;
/***************************************************************************
  类型名称：Response
  功    能：为响应定义类型别名。
  说    明：对应 battle::CardResponse，用于游戏内容中的响应。
 ***************************************************************************/
using Response = battle::CardResponse;
using std::to_string;

/***************************************************************************
  函数名称：R
  功    能：将局部编号转换为浪人卡池中的定义编号。
  输入参数：n：卡池内的局部编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId R(std::uint16_t n) {
  return CardId(CardPool::Ronin, n);
}
/***************************************************************************
  函数名称：C
  功    能：将局部编号转换为无色牌卡池中的定义编号。
  输入参数：n：卡池内的局部编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId C(std::uint16_t n) {
  return CardId(CardPool::Colorless, n);
}

/***************************************************************************
  函数名称：Actor
  功    能：构造施放者的效果规格。
  输入参数：effect：当前效果。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec Actor(battle::PrimitiveEffect effect) {
  return {TargetBinding::Actor, std::move(effect)};
}

/***************************************************************************
  函数名称：On
  功    能：构造处理的效果规格。
  输入参数：timing：触发时机；response：触发后的响应方式；amount：本次数值变化量，默认为 1；
            filter：筛选，默认为 battle::CardClass::Other。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec On(Timing timing, Response response, int amount = 1,
                       battle::CardClass filter = battle::CardClass::Other) {
  return Actor(CardTriggerSpec{timing, response, amount, filter});
}

/***************************************************************************
  函数名称：ThisTurn
  功    能：构造当前回合的效果规格。
  输入参数：timing：触发时机；response：触发后的响应方式；amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec ThisTurn(Timing timing, Response response, int amount) {
  CardTriggerSpec trigger{timing, response, amount};
  trigger.thisTurn = true;
  return Actor(trigger);
}

/***************************************************************************
  函数名称：Once
  功    能：构造一次的效果规格。
  输入参数：timing：触发时机；response：触发后的响应方式；amount：本次数值变化量；
            delay：启动前的延迟时间，单位为秒，默认为 0。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec Once(Timing timing, Response response, int amount,
                         std::uint32_t delay = 0) {
  CardTriggerSpec trigger{timing, response, amount};
  trigger.once = true;
  trigger.delay = delay;
  return Actor(trigger);
}

/***************************************************************************
  函数名称：DamageText
  功    能：取得伤害文本。
  输入参数：damage：本次伤害。
  返 回 值：伤害文本对应的文本。
  说    明：用于游戏内容中的汇集特殊卡牌的注册入口和说明接口。
 ***************************************************************************/
std::string DamageText(int damage) {
  return "造成" + to_string(damage) + "点伤害。";
}
/***************************************************************************
  函数名称：BlockText
  功    能：取得格挡文本。
  输入参数：block：格挡值。
  返 回 值：格挡文本对应的文本。
  说    明：用于游戏内容中的汇集特殊卡牌的注册入口和说明接口。
 ***************************************************************************/
std::string BlockText(int block) {
  return "获得" + to_string(block) + "点格挡。";
}
/***************************************************************************
  函数名称：DrawText
  功    能：计算字符串中的抽牌文本。
  输入参数：count：本次处理的数量。
  返 回 值：抽牌文本对应的文本。
  说    明：用于游戏内容中的汇集特殊卡牌的注册入口和说明接口。
 ***************************************************************************/
std::string DrawText(unsigned count) {
  return "抽" + to_string(count) + "张牌。";
}

/***************************************************************************
  类型名称：AdvancedForm
  功    能：保存高级卡牌形态相关的卡牌形态、文本。
  说    明：包含 form、text 字段。
 ***************************************************************************/
struct AdvancedForm {
  CardForm form;
  std::string text;
};
/***************************************************************************
  类型名称：Forms
  功    能：为形态定义类型别名。
  说    明：对应 std::map<CardDefinitionId, AdvancedForm>，用于游戏内容中的形态。
 ***************************************************************************/
using Forms = std::map<CardDefinitionId, AdvancedForm>;

// 形态与说明共享参数。费用在发布时从 Pending 读取；这里不查询正在构建的目录。
/***************************************************************************
  函数名称：BuildForms
  功    能：计算形态中的构造形态。
  输入参数：up：是否使用升级形态。
  返 回 值：形态。
  说    明：处理过程中调用 add、R、Self。
 ***************************************************************************/
Forms BuildForms(bool up) {
  Forms forms;
  const auto add = [&](CardDefinitionId id, CardForm form, std::string text) {
    if (form.innate) text = "固有。" + text;
    if (form.retain) text = "保留。" + text;
    if (form.ethereal) text = "虚无。" + text;
    if (form.unplayable) text = "不可打出。" + text;
    if (form.exhaustOnPlay) text += "本牌消耗。";
    forms.emplace(id, AdvancedForm{std::move(form), std::move(text)});
  };

  // 浪人。佯攻由核心生成对应形态的独立实例，不计入抽牌。
  const auto feints = [up](std::uint32_t count) {
    return Actor(battle::GenerateCardsSpec{{{R(601), up}}, count});
  };
  const auto feintText = [up](std::uint32_t count) {
    return "将" + to_string(count) + (up ? "张【佯攻+】" : "张【佯攻】") +
           "加入手牌。";
  };
  {
    const int block = up ? 7 : 5, rend = up ? 3 : 2;
    add(R(117),
        Self(0, {Block(block),
                 ThisTurn(Timing::Attacked, Response::RendSource, rend)}),
        BlockText(block) + "本回合，每次敌方行动中首次攻击你时，给予攻击者" +
            to_string(rend) + "层撕裂。全挡也触发。");
  }
  {
    const int energy = 1;
    auto form = Self(0, {Energy(energy)});
    form.ethereal = true;
    form.exhaustOnPlay = !up;
    add(R(118), std::move(form), "获得" + to_string(energy) + "点能量。");
  }
  {
    const int damage = up ? 13 : 10;
    const auto count = 1u;
    add(R(204), Enemy(0, {Hit(damage), feints(count)}),
        DamageText(damage) + feintText(count));
  }
  {
    const int damage = up ? 12 : 9, weak = up ? 3 : 2;
    // 由逐段攻击在命中时筛选目标，虚弱只跟随命中的撕裂目标。
    const RepeatedAttackSpec salt{
        RepeatSource::Fixed, damage, 1,
        battle::ApplyStatusSpec{battle::kWeakStatus, weak},
        battle::kRendStatus};
    add(R(208),
        Self(0, {PrimitiveEffectSpec{TargetBinding::AllLivingEnemies, salt}}),
        "对所有有撕裂的敌人造成" + to_string(damage) + "点伤害，并给予其" +
            to_string(weak) + "层虚弱。");
  }
  {
    const auto count = 2u;
    add(R(209), Self(0, {Actor(battle::AutoPlaySpec{count, false, true})}),
        "依次自动打出抽牌堆顶的" + to_string(count) +
            "张牌，随机选目标，打出后消耗这些牌。");
  }
  {
    const int multiplier = up ? 3 : 2;
    add(R(210),
        Exhaust(
            Self(0, {On(Timing::Immediate, Response::MultiplyFocus, multiplier),
                     Once(Timing::TurnEnd, Response::ClearFocus, 0)})),
        "将你的专注变为原来的" + to_string(multiplier) +
            "倍。本回合结束时，失去所有专注。");
  }
  {
    auto form = Self(0, {On(Timing::Immediate, Response::PreventFocusLoss)});
    form.retain = up;
    add(R(211), std::move(form), "本回合你不会因敌人的攻击失去专注。");
  }
  {
    const auto count = 2u;
    add(R(214),
        Self(0, {feints(count),
                 On(Timing::Immediate, Response::HandSizeBlock, 1)}),
        feintText(count) + "然后获得等同于当前手牌张数的格挡。");
  }
  {
    const int focus = 1;
    add(R(219), Self(0, {ThisTurn(Timing::Drew, Response::Focus, focus)}),
        "本回合你每再抽到1张牌，获得" + to_string(focus) + "点专注。");
  }
  {
    const auto count = up ? 3u : 2u;
    const int penalty = 2;
    add(R(220),
        Self(0, {Draw(count),
                 Once(Timing::TurnStart, Response::AdjustDraw, -penalty, 1)}),
        DrawText(count) + "下回合开始时少抽" + to_string(penalty) + "张牌。");
  }
  {
    auto form = Self(0, {});
    form.unplayable = true;
    form.energyOnDraw = up ? 2 : 1;
    const auto text =
        "抽到本牌时，获得" + to_string(form.energyOnDraw) + "点能量。";
    add(R(222), std::move(form), text);
  }
  {
    const auto count = up ? 3u : 2u;
    add(R(223),
        Self(0, {Draw(count), Actor(battle::ModifyCardsSpec{
                                  CardSet::Hand, CardChange::Ethereal,
                                  ChangeDuration::Battle})}),
        DrawText(count) + "然后使当前所有手牌获得虚无，持续至本场战斗结束。");
  }
  {
    const int threshold = up ? 7 : 10;
    add(R(224),
        Self(0, {On(Timing::TurnStart, Response::DrawIfFocused, threshold)}),
        "每回合开始时，若你至少有" + to_string(threshold) +
            "点专注，额外抽1张牌。");
  }
  add(R(225), Self(0, {On(Timing::TurnStart, Response::RandomDiscardReturn)}),
      "每回合开始时，随机将弃牌堆中的1张牌加入手牌。");
  {
    const int block = up ? 4 : 3;
    add(R(226), Self(0, {On(Timing::GainedFocus, Response::Block, block)}),
        "每当你获得专注，" + BlockText(block));
  }
  {
    const int damage = up ? 25 : 20, draw = up ? 2 : 1;
    // 必须先登记斩杀收益，否则最后一击锁定胜利后无法补发。
    add(R(301),
        Exhaust(Enemy(0, {Once(Timing::Killed, Response::NextBattle, draw),
                          Hit(damage)})),
        DamageText(damage) + "若本牌击杀目标，下场战斗开始时获得1点能量并额外" +
            DrawText(draw));
  }
  {
    const int damage = up ? 8 : 5;
    const RepeatedAttackSpec flash{RepeatSource::Focus, damage, 0, {}, {}};
    add(R(302),
        Enemy(0, {PrimitiveEffectSpec{TargetBinding::CommandTargets, flash},
                  Remove(battle::kFocusStatus)}),
        "每有1点专注，就对目标" + DamageText(damage) + "然后消耗所有专注。");
  }
  {
    const int damage = 6, rend = 1, extra = up ? 1 : 0;
    const RepeatedAttackSpec storm{
        RepeatSource::X,
        damage,
        extra,
        battle::ApplyStatusSpec{battle::kRendStatus, rend},
        {}};
    const std::string hits = extra ? "X+" + to_string(extra) : "X";
    add(R(303),
        Enemy(0, {PrimitiveEffectSpec{TargetBinding::CommandTargets, storm}}),
        "攻击目标" + hits + "次，每次造成" + to_string(damage) +
            "点伤害后给予其" + to_string(rend) + "层撕裂。");
  }
  {
    const int focus = 1;
    add(R(311),
        Self(0, {On(Timing::Played, Response::Focus, focus,
                    battle::CardClass::Attack)}),
        "此后你每打出1张攻击牌，获得" + to_string(focus) + "点专注。");
  }
  {
    const int energy = up ? 6 : 5, vulnerable = 2;
    const auto count = up ? 4u : 3u;
    add(R(312),
        Self(0, {Energy(energy), Draw(count),
                 On(Timing::TurnStart, Response::Vulnerable, vulnerable)}),
        "获得" + to_string(energy) + "点能量。" + DrawText(count) +
            "每回合开始时，你获得" + to_string(vulnerable) + "层易伤。");
  }
  {
    const int block = up ? 10 : 8;
    const auto count = up ? 2u : 1u;
    auto form = Exhaust(Self(0, {Block(block), Draw(count)}));
    form.ethereal = true;
    add(R(601), std::move(form), BlockText(block) + DrawText(count));
  }

  // 无色牌。
  {
    const int block = up ? 40 : 30, turns = 2;
    add(C(9),
        Exhaust(Self(0, {Block(block),
                         On(Timing::Immediate, Response::NoCardBlock, turns)})),
        BlockText(block) + "随后" + to_string(turns) +
            "回合内不能从卡牌获得格挡。");
  }
  add(C(13), Self(0, {On(Timing::AfterDraw, Response::AutoPlay, 1)}),
      "每回合完成起始抽牌后，自动打出抽牌堆顶的1张牌，随机选目标。");
  {
    CardTriggerSpec trigger{Timing::Played, Response::DamageAll, up ? 14 : 10};
    trigger.interval = 5;
    add(C(16), Self(0, {Actor(trigger)}),
        "同一回合内每打出" + to_string(trigger.interval) + "张牌，对所有敌人" +
            DamageText(trigger.amount));
  }
  {
    const int damage = up ? 50 : 40;
    const auto ends = 3u;
    add(C(17),
        Self(0, {Once(Timing::TurnEnd, Response::DamageAll, damage, ends - 1)}),
        "从本回合算起，在你的第" + to_string(ends) +
            "次回合结束时，对所有敌人" + DamageText(damage));
  }
  {
    const auto count = up ? 2u : 1u;
    add(C(21), Self(0, {Actor(battle::ShuffleDiscardSpec{}), Draw(count)}),
        "将弃牌堆洗入抽牌堆，再" + DrawText(count));
  }
  {
    const int cap = 1;
    const auto duration = up ? ChangeDuration::Battle : ChangeDuration::Turn;
    add(C(22),
        Self(0, {Actor(battle::ModifyCardsSpec{
                    CardSet::Hand, CardChange::CostCap, duration, cap})}),
        "将当前手牌中高于" + to_string(cap) + "费的固定费用牌降至" +
            to_string(cap) +
            (up ? "费，持续至本场战斗结束。" : "费，持续至本回合结束。"));
  }
  add(C(25),
      Exhaust(Self(0, {Actor(battle::ModifyCardsSpec{
                          CardSet::RandomPositiveHand, CardChange::CostFree,
                          ChangeDuration::Battle})})),
      "从可打出且当前费用大于0的固定费用手牌中随机选1张，本场战斗中该牌变为0费。");
  {
    CardTriggerSpec trigger{Timing::Drew, Response::Energy, 1};
    trigger.interval = 10;
    add(C(36), Self(0, {Actor(trigger)}),
        "你每抽到" + to_string(trigger.interval) + "张牌，获得" +
            to_string(trigger.amount) + "点能量。");
  }
  const auto keep = Once(Timing::TurnEnd, Response::KeepHand, 1);
  const auto keepText = "本回合结束时保留所有手牌。";
  {
    const int block = up ? 16 : 13;
    add(C(38), Self(0, {Block(block), keep}), BlockText(block) + keepText);
  }
  {
    const int block = up ? 6 : 4;
    add(C(39), Self(0, {On(Timing::Played, Response::BlockOnDefend, block)}),
        "打出防御类牌（基础防御或究极防御）时，额外" + BlockText(block));
  }
  {
    auto form = Self(0, {On(Timing::Immediate, Response::RememberBlock, 0)});
    form.exhaustOnPlay = !up;
    add(C(44), std::move(form),
        "记录你当前的格挡。下回合开始时，获得等量格挡。");
  }
  {
    const int amount = up ? 2 : 1;
    add(C(45),
        Self(0, {Gain(battle::kStrengthStatus, amount),
                 Gain(battle::kDexterityStatus, amount)}),
        "获得" + to_string(amount) + "点力量和" + to_string(amount) +
            "点敏捷。");
  }
  {
    const int damage = up ? 16 : 12;
    add(C(47), Enemy(0, {Hit(damage), keep}), DamageText(damage) + keepText);
  }
  add(C(50), Self(0, {On(Timing::Shuffled, Response::DrawOnShuffle, 1)}),
      "每次你的牌堆洗牌后，从抽牌堆选1张牌加入手牌。");
  const auto returningAttack = [&](CardDefinitionId id, int damage) {
    add(id,
        Enemy(0, {Hit(damage),
                  Once(Timing::TurnStart, Response::ReturnCard, 1, 1)}),
        DamageText(damage) + "下回合开始时，若本牌未被消耗，则返回手牌。");
  };
  returningAttack(C(51), up ? 14 : 11);
  {
    const int damage = up ? 14 : 10;
    const RepeatedAttackSpec volley{RepeatSource::X, damage, 0, {}, {}};
    add(C(54),
        Self(0,
             {PrimitiveEffectSpec{TargetBinding::RandomLivingEnemy, volley}}),
        "攻击X次，每次对随机敌人" + DamageText(damage));
  }
  returningAttack(C(58), up ? 4 : 3);
  {
    const int replay = up ? 3 : 2;
    add(C(63),
        Self(0, {Actor(battle::ModifyCardsSpec{
                    CardSet::RandomDrawNoReplay, CardChange::Replay,
                    ChangeDuration::Battle, replay})}),
        "随机选抽牌堆中1张可打出且尚无重放的牌，使其在本场战斗中获得" +
            to_string(replay) + "层重放。");
  }
  {
    CardTriggerSpec rock{Timing::TurnStart, Response::DamageAll, up ? 10 : 5};
    rock.growth = 5;
    add(C(67), Self(0, {Actor(rock)}),
        "每回合开始时，对所有敌人" + DamageText(rock.amount) +
            "此伤害每次比上次多" + to_string(rock.growth) + "点。");
  }

  // 巨龙的状态牌没有升级形态，伤害由回合结束的手牌检查逐张结算。
  if (!up) {
    const auto status = [&](std::uint16_t number, int damage,
                            int vulnerable = 0, bool ethereal = false) {
      auto form = Self(0, {});
      form.unplayable = true;
      form.ethereal = ethereal;
      form.endTurnDamage = damage;
      form.endTurnVulnerable = vulnerable;
      auto description = "回合结束时，若本牌仍在手牌中，你受到" +
                         to_string(damage) + "点可被格挡的伤害";
      if (vulnerable)
        description += "，并获得" + to_string(vulnerable) + "层易伤";
      add(CardId(CardPool::Special, number), std::move(form),
          description + "。");
    };
    status(4, 2, 1, true);
    status(5, 2);
  }
  return forms;
}

/***************************************************************************
  函数名称：Templates
  功    能：获取模板信息。
  输入参数：upgraded：是否使用升级形态。
  返 回 值：形态的引用。
  说    明：处理过程中调用 BuildForms。
 ***************************************************************************/
const Forms& Templates(bool upgraded) {
  static const Forms base = BuildForms(false);
  static const Forms plus = BuildForms(true);
  return upgraded ? plus : base;
}

/***************************************************************************
  函数名称：Priced
  功    能：构造已定价的卡牌形态。
  输入参数：form：卡牌当前形态；cost：本次所需的费用。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
CardForm Priced(CardForm form, int cost) {
  form.xCost = cost == kXCost;
  form.energyCost = form.xCost || form.unplayable ? 0 : cost;
  return form;
}
}  // namespace

/***************************************************************************
  函数名称：RegisterAdvanced
  功    能：登记高级的卡牌定义。
  输入参数：entries：待登记的条目。
  返 回 值：无。
  说    明：处理过程中调用 RegisterAdvancedHeroes、Templates、Priced。
 ***************************************************************************/
void RegisterAdvanced(std::vector<CardInfo>& entries) {
  RegisterAdvancedHeroes(entries);
  const auto& base = Templates(false);
  const auto& plus = Templates(true);
  for (auto& card : entries) {
    if (card.playable) continue;
    const auto it = base.find(card.id);
    if (it == base.end()) continue;
    std::optional<CardForm> upgraded;
    if (card.upgradedCost)
      upgraded = Priced(plus.at(card.id).form, *card.upgradedCost);
    card.playable = battle::CardDefinition{
        card.id, std::string(card.name),
        Priced(it->second.form, card.baseCost.value()), std::move(upgraded)};
  }
}

/***************************************************************************
  函数名称：DescribeAdvanced
  功    能：生成高级的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 Templates、describe。
 ***************************************************************************/
std::string DescribeAdvanced(battle::CardDefinitionId id, bool upgraded) {
  const auto& forms = Templates(upgraded);
  const auto it = forms.find(id);
  if (it != forms.end()) return it->second.text;
  for (auto describe :
       {DescribeAdvancedHero, DescribeAutoCards, DescribeDefenseCards,
        DescribeScalingCards, DescribePileCards, DescribeReactionCards}) {
    auto text = describe(id, upgraded);
    if (!text.empty()) return text;
  }
  return {};
}

/***************************************************************************
  函数名称：AdvancedChoice
  功    能：计算字符串中的高级选择。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态；index：目标索引。
  返 回 值：高级选择对应的文本。
  说    明：处理过程中调用 choice。
 ***************************************************************************/
std::string AdvancedChoice(battle::CardDefinitionId id, bool upgraded,
                           std::size_t index) {
  // 计策由洗牌事件触发，不是打出这张能力牌时的选牌步骤。
  for (auto choice : {AdvancedHeroChoice, AutoCardsChoice, PileCardsChoice}) {
    auto text = choice(id, upgraded, index);
    if (!text.empty()) return text;
  }
  return {};
}
}  // namespace cts::content::cards
