/***************************************************************************
  文件名称：ScalingCards.cpp
  功    能：实现配置依据战斗数据改变收益的卡牌。
  调用关系：由游戏内容模块编译，主要使用 AdvancedCards、Definitions 中的声明。
  说    明：本文件属于游戏内容模块，负责配置依据战斗数据改变收益的卡牌。
 ***************************************************************************/
#include "Content/Cards/AdvancedCards.h"
#include "Content/Cards/Definitions.h"

#include <map>
#include <string>
#include <utility>

namespace cts::content::cards {
namespace {
using battle::CardDefinitionId;
using battle::CardResponse;
using battle::RepeatSource;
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
  函数名称：S
  功    能：将局部编号转换为猎手卡池中的定义编号。
  输入参数：number：池内编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId S(std::uint16_t number) {
  return CardId(CardPool::Silent, number);
}

/***************************************************************************
  函数名称：Ability
  功    能：构造能力的卡牌形态。
  输入参数：response：触发后的响应方式；amount：本次数值变化量。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
CardForm Ability(CardResponse response, int amount) {
  return Self(0, {PrimitiveEffectSpec{
                     TargetBinding::Actor,
                     battle::CardTriggerSpec{battle::CardTiming::Immediate,
                                             response, amount}}});
}

/***************************************************************************
  类型名称：ScalingForm
  功    能：保存缩放卡牌形态相关的卡牌形态、文本。
  说    明：包含 form、text 字段。
 ***************************************************************************/
struct ScalingForm {
  CardForm form;
  std::string text;
};
/***************************************************************************
  类型名称：Forms
  功    能：为形态定义类型别名。
  说    明：对应 std::map<CardDefinitionId, ScalingForm>，用于游戏内容中的形态。
 ***************************************************************************/
using Forms = std::map<CardDefinitionId, ScalingForm>;

// 数值与文案共用同一形态的参数。费用由原目录给出，不反查正在初始化的目录。
/***************************************************************************
  函数名称：BuildForms
  功    能：计算形态中的构造形态。
  输入参数：up：是否使用升级形态。
  返 回 值：形态。
  说    明：处理过程中调用 add、I、Enemy。
 ***************************************************************************/
Forms BuildForms(bool up) {
  Forms forms;
  const auto add = [&](CardDefinitionId id, CardForm form, std::string text) {
    forms.emplace(id, ScalingForm{std::move(form), std::move(text)});
  };
  const int base = 10, growth = up ? 10 : 5;
  add(I(209),
      Enemy(0, {PrimitiveEffectSpec{
                   TargetBinding::CommandTargets,
                   battle::RepeatedAttackSpec{
                       RepeatSource::Growing, base, growth, {}, {}}}}),
      "造成" + to_string(base) +
          "点伤害。本场战斗中，每次打出后，此牌伤害增加" + to_string(growth) +
          "点。");

  const int midnight = up ? 72 : 60;
  auto form = Enemy(0, {Hit(midnight)});
  form.reduction = battle::CostReduction::TeamExhausted;
  add(I(404), std::move(form),
      "造成" + to_string(midnight) +
          "点伤害。本场战斗中，全队每消耗1张牌，此牌减1费。");
  add(I(502), Ability(CardResponse::Corruption, 1),
      "你的非X费技能牌变为0费。每打出1张技能牌，将其消耗。");

  const int slash = up ? 13 : 10;
  add(S(203),
      Self(0, {PrimitiveEffectSpec{
                  TargetBinding::AllLivingEnemies,
                  battle::RepeatedAttackSpec{
                      RepeatSource::EchoKills, slash, 0, {}, {}}}}),
      "对所有敌人造成" + to_string(slash) +
          "点伤害。此牌每直接击杀1名敌人或使1名食尸鬼假死，就重复1次群攻。");
  const int bonus = up ? 6 : 4, first = up ? 12 : 9;
  add(S(230), Ability(CardResponse::ShivBonus, bonus),
      "你的【小刀】额外造成" + to_string(bonus) + "点伤害。");
  add(S(234), Ability(CardResponse::FirstShivBonus, first),
      "你的【小刀】获得保留，每回合你打出的第一张【小刀】额外造成" +
          to_string(first) + "点伤害。");
  return forms;
}

/***************************************************************************
  函数名称：Templates
  功    能：获取模板信息。
  输入参数：up：是否使用升级形态。
  返 回 值：形态的引用。
  说    明：处理过程中调用 BuildForms。
 ***************************************************************************/
const Forms& Templates(bool up) {
  static const Forms base = BuildForms(false);
  static const Forms plus = BuildForms(true);
  return up ? plus : base;
}
}  // namespace

/***************************************************************************
  函数名称：RegisterScalingCards
  功    能：登记缩放卡牌的卡牌定义。
  输入参数：entries：待登记的条目。
  返 回 值：无。
  说    明：处理过程中调用 Templates。
 ***************************************************************************/
void RegisterScalingCards(std::vector<CardInfo>& entries) {
  const auto& forms = Templates(false);
  for (auto& card : entries) {
    if (card.playable) continue;
    const auto it = forms.find(card.id);
    if (it == forms.end()) continue;
    auto base = it->second.form;
    auto plus = Templates(true).at(card.id).form;
    base.energyCost = card.baseCost.value();
    plus.energyCost = card.upgradedCost.value();
    card.playable = battle::CardDefinition{card.id, std::string(card.name),
                                           std::move(base), std::move(plus)};
  }
}

/***************************************************************************
  函数名称：DescribeScalingCards
  功    能：生成缩放卡牌的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 Templates。
 ***************************************************************************/
std::string DescribeScalingCards(battle::CardDefinitionId id, bool upgraded) {
  const auto& forms = Templates(upgraded);
  const auto it = forms.find(id);
  return it == forms.end() ? std::string{} : it->second.text;
}
}  // namespace cts::content::cards
