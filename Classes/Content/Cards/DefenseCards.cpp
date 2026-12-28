/***************************************************************************
  文件名称：DefenseCards.cpp
  功    能：实现登记防御类卡牌的费用、效果及描述。
  调用关系：由游戏内容模块编译，主要使用 AdvancedCards、Definitions 中的声明。
  说    明：本文件属于游戏内容模块，负责登记防御类卡牌的费用、效果及描述。
 ***************************************************************************/
#include "Content/Cards/AdvancedCards.h"
#include "Content/Cards/Definitions.h"

#include <map>
#include <string>
#include <utility>

namespace cts::content::cards {
namespace {
using battle::CardDefinitionId;
using battle::CardTriggerSpec;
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
  函数名称：I
  功    能：将局部编号转换为战士卡池中的定义编号。
  输入参数：number：池内编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId I(std::uint16_t number) {
  return CardId(CardPool::Ironclad, number);
}

/***************************************************************************
  函数名称：Immediate
  功    能：构造即时的效果规格。
  输入参数：response：触发后的响应方式；amount：本次数值变化量，默认为 1。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec Immediate(Response response, int amount = 1) {
  return {TargetBinding::Actor,
          CardTriggerSpec{Timing::Immediate, response, amount}};
}

/***************************************************************************
  类型名称：DefenseForm
  功    能：保存防御卡牌形态相关的卡牌形态、文本。
  说    明：包含 form、text 字段。
 ***************************************************************************/
struct DefenseForm {
  CardForm form;
  std::string text;
};
/***************************************************************************
  类型名称：Forms
  功    能：为形态定义类型别名。
  说    明：对应 std::map<CardDefinitionId, DefenseForm>，用于游戏内容中的形态。
 ***************************************************************************/
using Forms = std::map<CardDefinitionId, DefenseForm>;

// 效果和说明共用每阶数值，费用沿用原目录（含只降费的升级形态）。
/***************************************************************************
  函数名称：BuildForms
  功    能：计算形态中的构造形态。
  输入参数：up：是否使用升级形态。
  返 回 值：形态。
  说    明：处理过程中调用 add、I、Self。
 ***************************************************************************/
Forms BuildForms(bool up) {
  Forms forms;
  const auto add = [&](CardDefinitionId id, CardForm form, std::string text) {
    forms.emplace(id, DefenseForm{std::move(form), std::move(text)});
  };
  const int block = up ? 7 : 4;
  add(I(218), Self(0, {Block(block), Immediate(Response::Colossus)}),
      "获得" + to_string(block) +
          "点格挡。本回合，易伤敌人对你的攻击伤害降低50%。");
  const int percent = up ? 50 : 25;
  add(I(227), Self(0, {Immediate(Response::Cruelty, percent)}),
      "攻击易伤敌人时，额外增伤" + to_string(percent) +
          "%，与易伤的50%加成相加。");
  const auto plating = [&](CardDefinitionId id, int stacks) {
    add(id, Self(0, {Gain(battle::kPlatingStatus, stacks)}),
        "获得" + to_string(stacks) + "层覆甲。");
  };
  plating(I(234), up ? 6 : 4);
  plating(CardId(CardPool::Colorless, 61), up ? 12 : 9);
  const int draw = up ? 2 : 1;
  add(I(235),
      Self(0, {PrimitiveEffectSpec{TargetBinding::Actor,
                                   CardTriggerSpec{Timing::AppliedVulnerable,
                                                   Response::Draw, draw}}}),
      "每成功给予敌人一次易伤，抽" + to_string(draw) + "张牌。");
  add(I(325), Self(0, {Immediate(Response::FirstCardBlock)}),
      "每回合你首次从卡牌获得的格挡翻倍。");
  add(I(405), Self(0, {Immediate(Response::Bodyguard)}),
      "敌人对你的攻击伤害增加50%，对队友的降低50%。");
  const int dexterity = up ? 3 : 2;
  add(CardId(CardPool::Ronin, 112),
      Self(0, {Immediate(Response::AttackDexterity, dexterity), Draw(2)}),
      "获得" + to_string(dexterity) +
          "点敏捷（打出下一张攻击牌前失去）。抽2张牌。");
  add(CardId(CardPool::Silent, 404),
      Enemy(0, {PrimitiveEffectSpec{
                   TargetBinding::CommandTargets,
                   CardTriggerSpec{Timing::Immediate, Response::Flank, 1}}}),
      "本回合，其他玩家对目标的攻击伤害翻倍。");
  const int damage = up ? 7 : 5;
  add(CardId(CardPool::Colorless, 33),
      Self(0, {PrimitiveEffectSpec{
                  TargetBinding::Actor,
                  CardTriggerSpec{Timing::AppliedDebuff, Response::DamageSource,
                                  damage}}}),
      "每成功给予敌人一次减益，对该敌人造成" + to_string(damage) + "点伤害。");
  return forms;
}

/***************************************************************************
  函数名称：DefenseForms
  功    能：取得防御形态。
  输入参数：upgraded：是否使用升级形态。
  返 回 值：形态的引用。
  说    明：处理过程中调用 BuildForms。
 ***************************************************************************/
const Forms& DefenseForms(bool upgraded) {
  static const auto base = BuildForms(false);
  static const auto plus = BuildForms(true);
  return upgraded ? plus : base;
}
}  // namespace

/***************************************************************************
  函数名称：RegisterDefenseCards
  功    能：登记防御卡牌的卡牌定义。
  输入参数：entries：待登记的条目。
  返 回 值：无。
  说    明：处理过程中调用 DefenseForms。
 ***************************************************************************/
void RegisterDefenseCards(std::vector<CardInfo>& entries) {
  const auto& base = DefenseForms(false);
  for (auto& card : entries) {
    if (card.playable) continue;
    const auto it = base.find(card.id);
    if (it == base.end()) continue;
    auto normal = it->second.form;
    auto upgraded = DefenseForms(true).at(card.id).form;
    normal.energyCost = card.baseCost.value();
    upgraded.energyCost = card.upgradedCost.value();
    card.playable =
        battle::CardDefinition{card.id, std::string(card.name),
                               std::move(normal), std::move(upgraded)};
  }
}

/***************************************************************************
  函数名称：DescribeDefenseCards
  功    能：生成防御卡牌的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 DefenseForms。
 ***************************************************************************/
std::string DescribeDefenseCards(battle::CardDefinitionId id, bool upgraded) {
  const auto& forms = DefenseForms(upgraded);
  const auto it = forms.find(id);
  return it == forms.end() ? std::string{} : it->second.text;
}
}  // namespace cts::content::cards
