/***************************************************************************
  文件名称：ReactionCards.cpp
  功    能：实现配置按战斗事件触发的卡牌效果。
  调用关系：由游戏内容模块编译，主要使用 AdvancedCards、Definitions 中的声明。
  说    明：本文件属于游戏内容模块，负责配置按战斗事件触发的卡牌效果。
 ***************************************************************************/
#include "Content/Cards/AdvancedCards.h"

#include <map>
#include <utility>

#include "Content/Cards/Definitions.h"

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
  类型名称：ReactionForm
  功    能：保存反应卡牌形态相关的卡牌形态、文本。
  说    明：包含 form、text 字段。
 ***************************************************************************/
struct ReactionForm {
  CardForm form;
  std::string text;
};
/***************************************************************************
  类型名称：Forms
  功    能：为形态定义类型别名。
  说    明：对应 std::map<CardDefinitionId, ReactionForm>，用于游戏内容中的形态。
 ***************************************************************************/
using Forms = std::map<CardDefinitionId, ReactionForm>;

/***************************************************************************
  函数名称：On
  功    能：构造处理的效果规格。
  输入参数：timing：触发时机；response：触发后的响应方式；amount：本次数值变化量，默认为 1。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec On(Timing timing, Response response, int amount = 1) {
  return {TargetBinding::Actor, CardTriggerSpec{timing, response, amount}};
}

// 登记时绑定这次命令的实体，后续响应不再从最新出牌命令猜目标。
/***************************************************************************
  函数名称：Bind
  功    能：构造绑定的效果规格。
  输入参数：timing：触发时机；response：触发后的响应方式；amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec Bind(Timing timing, Response response, int amount) {
  CardTriggerSpec spec{timing, response, amount};
  spec.thisTurn = true;
  return {TargetBinding::CommandTargets, spec};
}

/***************************************************************************
  函数名称：Build
  功    能：计算形态中的构造。
  输入参数：up：是否使用升级形态。
  返 回 值：形态。
  说    明：处理过程中调用 add、Self、On。
 ***************************************************************************/
Forms Build(bool up) {
  Forms forms;
  const auto add = [&](CardPool pool, std::uint16_t number, CardForm form,
                       std::string text) {
    if (form.innate) text = "固有。" + text;
    forms.emplace(CardId(pool, number),
                  ReactionForm{std::move(form), std::move(text)});
  };
  const int fire = up ? 9 : 6;
  add(CardPool::Ironclad, 229,
      Self(1, {On(Timing::TurnStart, Response::LoseHp),
               On(Timing::LostHp, Response::DamageAll, fire)}),
      "每回合开始时失去1点生命。你的回合内每次失去生命，对所有敌人造成" +
          to_string(fire) + "点伤害。");
  CardTriggerSpec third{Timing::Played, Response::CopyThirdAttack, 1,
                        battle::CardClass::Attack};
  auto juggle = Self(1, {PrimitiveEffectSpec{TargetBinding::Actor, third}});
  juggle.innate = up;
  add(CardPool::Ironclad, 231, std::move(juggle),
      "每回合打出第3张攻击牌时，复制1张加入手牌。");
  const int strength = up ? 2 : 1;
  add(CardPool::Ironclad, 232,
      Self(1, {On(Timing::LostHp, Response::Strength, strength)}),
      "你的回合内每次失去生命，获得" + to_string(strength) + "点力量。");

  const int damage = up ? 10 : 8, loss = up ? 3 : 2;
  add(CardPool::Silent, 211,
      Enemy(1,
            {Hit(damage), Bind(Timing::Played, Response::BoundHpLoss, loss)}),
      "造成" + to_string(damage) + "点伤害。本回合每再打出1张牌，该敌人失去" +
          to_string(loss) + "点生命。");
  const int ticks = up ? 2 : 1;
  add(CardPool::Silent, 229,
      Self(1, {On(Timing::Immediate, Response::ExtraPoisonTicks, ticks)}),
      "敌人的中毒每次触发，额外结算" + to_string(ticks) +
          "次，每次按当前层数结算并减少1层。");
  const unsigned knives = up ? 5 : 4;
  add(CardPool::Silent, 320,
      Self(2, {Gain(battle::kFanStatus, 1), Shivs(knives)}),
      "获得刀扇：本场战斗中，你的小刀攻击所有敌人。生成" + to_string(knives) +
          "张【小刀】加入手牌。");
  add(CardPool::Silent, 323,
      Self(up ? 0 : 1, {On(Timing::AfterDraw, Response::Draw),
                        On(Timing::AfterDraw, Response::DiscardOne)}),
      "每回合常规抽牌后，额外抽1张，再选1张手牌弃置。");
  const int poison = up ? 4 : 3;
  add(CardPool::Silent, 402,
      Ally(0, {Bind(Timing::AllyHit, Response::PoisonAllyTarget, poison)}),
      "指定1名队友。本回合其每段攻击若使敌人失去生命，给予该敌人" +
          to_string(poison) + "层中毒。");

  const int weaken = up ? 5 : 4;
  add(CardPool::Ronin, 213,
      Enemy(1,
            {Gain(battle::kVulnerableStatus, 1), Give(battle::kWeakStatus, 1),
             Bind(Timing::EnemyAttacked, Response::WeakenOnAttack, weaken)}),
      "你获得1层易伤，给予目标1层虚弱。本回合目标每受一段攻击，失去" +
          to_string(weaken) + "点临时力量，直到其行动结束。");
  auto randomAim = Self(1, {Gain(battle::kRandomAimStatus, 1),
                            On(Timing::TurnStart, Response::Energy)});
  randomAim.innate = up;
  add(CardPool::Ronin, 309, std::move(randomAim),
      "获得目中无人：每回合开始时额外获得1点能量；需指定一名敌人的牌改为随机选敌。");
  return forms;
}

/***************************************************************************
  函数名称：Reactions
  功    能：获取反应信息。
  输入参数：up：是否使用升级形态。
  返 回 值：形态的引用。
  说    明：处理过程中调用 Build。
 ***************************************************************************/
const Forms& Reactions(bool up) {
  static const auto base = Build(false);
  static const auto upgraded = Build(true);
  return up ? upgraded : base;
}
}  // namespace

/***************************************************************************
  函数名称：RegisterReactionCards
  功    能：登记反应卡牌的卡牌定义。
  输入参数：entries：待登记的条目。
  返 回 值：无。
  说    明：处理过程中调用 Reactions。
 ***************************************************************************/
void RegisterReactionCards(std::vector<CardInfo>& entries) {
  const auto& base = Reactions(false);
  for (auto& entry : entries) {
    const auto it = base.find(entry.id);
    if (entry.playable || it == base.end()) continue;
    entry.playable = battle::CardDefinition{entry.id, std::string(entry.name),
                                            it->second.form,
                                            Reactions(true).at(entry.id).form};
  }
}

/***************************************************************************
  函数名称：DescribeReactionCards
  功    能：生成反应卡牌的说明文本。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 Reactions。
 ***************************************************************************/
std::string DescribeReactionCards(CardDefinitionId id, bool upgraded) {
  const auto& forms = Reactions(upgraded);
  const auto it = forms.find(id);
  return it == forms.end() ? std::string{} : it->second.text;
}
}  // namespace cts::content::cards
