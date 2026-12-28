/***************************************************************************
  文件名称：Ronin.cpp
  功    能：实现构造浪人卡牌的专注、攻击和回合效果。
  调用关系：由游戏内容模块编译，主要使用 Definitions 中的声明。
  说    明：本文件属于游戏内容模块，负责构造浪人卡牌的专注、攻击和回合效果。
 ***************************************************************************/
#include "Content/Cards/Definitions.h"

namespace cts::content::cards {
using battle::kFocusStatus;
using battle::kFrailStatus;
using battle::kRendStatus;
using battle::kTemporaryStrengthStatus;
using battle::kVulnerableStatus;
using battle::kWeakStatus;

namespace {
using battle::CardResponse;
using battle::CardTiming;
using battle::CardTriggerSpec;

/***************************************************************************
  函数名称：FocusHit
  功    能：构造专注命中的效果规格。
  输入参数：amount：本次数值变化量；multiplier：以十分之一为单位的倍率分子。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec FocusHit(int amount, int multiplier) {
  return {TargetBinding::CommandTargets,
          battle::DealDamageSpec{amount, multiplier}};
}

/***************************************************************************
  函数名称：NextRoundEnergy
  功    能：构造下一项轮次能量的效果规格。
  输入参数：amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec NextRoundEnergy(int amount) {
  return {TargetBinding::Actor,
          CardTriggerSpec{CardTiming::TurnStart, CardResponse::Energy, amount,
                          battle::CardClass::Other, 1, 1, true}};
}

/***************************************************************************
  函数名称：RoninPower
  功    能：构造浪人能力的效果规格。
  输入参数：response：触发后的响应方式；amount：本次数值变化量；upgraded：是否使用升级形态，
            默认为 false。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec RoninPower(CardResponse response, int amount,
                               bool upgraded = false) {
  CardTriggerSpec spec{CardTiming::Immediate, response, amount};
  if (response == CardResponse::RoninFeint)
    spec.generated = {CardId(CardPool::Ronin, 601), upgraded};
  return {TargetBinding::Actor, spec};
}
}  // namespace

/***************************************************************************
  函数名称：Ronin
  功    能：登记浪人的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：处理过程中调用 cards.Add、Enemy、Hit。
 ***************************************************************************/
void Ronin(Pool cards) {
  cards.Add(1, "打击", Attack, Basic, Enemy(1, {Hit(6)}), Enemy(1, {Hit(9)}));
  cards.Add(2, "防御", Skill, Basic, Self(1, {Block(5)}), Self(1, {Block(8)}));
  cards.Add(3, "凝神", Skill, Basic, Self(1, {Gain(kFocusStatus, 2)}),
            Self(0, {Gain(kFocusStatus, 2)}));
  cards.Add(4, "预备", Skill, Basic,
            Self(1, {Block(7), ChooseHand(), TopChosen()}),
            Self(1, {Block(10), ChooseHand(), TopChosen()}));

  cards.Add(101, "袈裟斩", Attack, Common, Enemy(2, {FocusHit(9, 3)}),
            Enemy(2, {FocusHit(10, 4)}));
  cards.Add(102, "斗笠切击", Attack, Common,
            Self(1, {HitAll(4), GiveAll(kWeakStatus, 1)}),
            Self(1, {HitAll(6), GiveAll(kWeakStatus, 2)}));
  cards.Add(103, "二刀流", Attack, Common,
            Enemy(1, {Hit(6), Dynamic(Rule::FocusBlock)}),
            Enemy(1, {Hit(9), Dynamic(Rule::FocusBlock)}));
  // 先攻击再撕裂；专注加伤和撕裂的持续规则只由 P6 StatusSystem 处理。
  cards.Add(104, "突刺", Attack, Common,
            Enemy(1, {Hit(8), Give(kRendStatus, 1)}),
            Enemy(1, {Hit(9), Give(kRendStatus, 2)}));
  cards.Add(105, "燕返", Attack, Common,
            Enemy(1, {Hit(3), Hit(3), ChooseHand(), TopChosen()}),
            Enemy(1, {Hit(5), Hit(5), ChooseHand(), TopChosen()}));
  cards.Add(106, "突然一击", Attack, Common, Enemy(2, {Hit(16), Draw(2)}),
            Enemy(2, {Hit(20), Draw(3)}));
  cards.Add(107, "醉剑术", Attack, Common,
            Enemy(1, {Dynamic(Rule::HitWithoutFocus, {11})}),
            Enemy(1, {Dynamic(Rule::HitWithoutFocus, {15})}));
  cards.Add(108, "凝神打击", Attack, Common,
            Enemy(1, {Hit(8), Gain(kFocusStatus, 1)}),
            Enemy(1, {Hit(10), Gain(kFocusStatus, 2)}));
  cards.Add(109, "连环斩击", Attack, Common, Enemy(1, {Hit(4), HitAll(3)}),
            Enemy(1, {Hit(6), HitAll(4)}));
  cards.Add(110, "手腕打击", Attack, Common,
            Enemy(1, {Hit(6), Give(kTemporaryStrengthStatus, -2)}),
            Enemy(1, {Hit(8), Give(kTemporaryStrengthStatus, -3)}));
  cards.Add(111, "招架", Skill, Common,
            Self(1, {Block(6), Gain(kFocusStatus, 1)}),
            Self(1, {Block(7), Gain(kFocusStatus, 2)}));
  cards.Pending(112, "调节气息", Skill, Common, 1, 1);
  cards.Add(
      113, "见切", Skill, Common,
      Self(1, {ChooseHand(), TopChosen(), Dynamic(Rule::TopCardBonus, {3})}),
      Retain(Self(
          1, {ChooseHand(), TopChosen(), Dynamic(Rule::TopCardBonus, {4})})));
  cards.Add(114, "讥讽", Skill, Common,
            Enemy(1, {Give(kWeakStatus, 2), Draw(1)}),
            Enemy(1, {Give(kWeakStatus, 3), Draw(1)}));
  cards.Add(115, "调节步伐", Skill, Common,
            Self(0, {ChooseHand(), TopChosen(), NextRoundEnergy(1)}),
            Self(0, {ChooseHand(), TopChosen(), NextRoundEnergy(2)}));
  cards.Add(116, "钝感", Skill, Common,
            Self(2, {Dynamic(Rule::FocusPenalty, {16})}),
            Self(2, {Dynamic(Rule::FocusPenalty, {19})}));
  cards.Pending(117, "斗笠格挡", Skill, Common, 1, 1);
  cards.Pending(118, "回气", Skill, Common, 0, 0);
  cards.Add(119, "纳刀", Skill, Common,
            Self(1, {ChooseHand(0, 2), DiscardChosen(),
                     Dynamic(Rule::BlockPerDiscard, {5})}),
            Self(1, {ChooseHand(0, 2), DiscardChosen(),
                     Dynamic(Rule::BlockPerDiscard, {7})}));
  cards.Add(120, "疾速", Skill, Common, Self(0, {Block(4), CopyToDiscard()}),
            Self(0, {Block(6), CopyToDiscard()}));

  cards.Add(201, "舍身", Attack, Uncommon,
            Enemy(2, {Gain(kVulnerableStatus, 2), Hit(25)}),
            Enemy(2, {Gain(kVulnerableStatus, 1), Hit(28)}));
  cards.Add(202, "钻心", Attack, Uncommon,
            Enemy(1, {Hit(3), Hit(3), Give(kRendStatus, 2)}),
            Enemy(1, {Hit(3), Hit(3), Hit(3), Give(kRendStatus, 2)}));
  cards.Add(203, "顺势打击", Attack, Uncommon,
            Enemy(1, {Dynamic(Rule::LeftmostDamage, {6})}),
            Enemy(1, {Dynamic(Rule::LeftmostDamage, {8})}));
  cards.Pending(204, "威胁", Attack, Uncommon, 1, 1);
  cards.Pending(205, "剑鞘打击", Attack, Uncommon, 2, 2);
  cards.Add(206, "击破", Attack, Uncommon,
            Enemy(3, {Hit(30), Dynamic(Rule::FocusOnKill, {5})}),
            Enemy(3, {Hit(35), Dynamic(Rule::FocusOnKill, {6})}));
  cards.Add(207, "落井下石", Attack, Uncommon,
            Enemy(1, {Dynamic(Rule::DrawOnRend, {3, 1})}),
            Enemy(1, {Dynamic(Rule::DrawOnRend, {4, 2})}));
  cards.Pending(208, "撒盐", Attack, Uncommon, 1, 1);
  cards.Pending(209, "醉生梦死", Skill, Uncommon, 2, 1);
  cards.Pending(210, "居合", Skill, Uncommon, 1, 1);
  cards.Pending(211, "不动心", Skill, Uncommon, 1, 1);
  cards.Add(212, "恢复", Skill, Uncommon,
            Retain(Self(1, {Dynamic(Rule::GainWithoutFocus, {3})})),
            Retain(Self(1, {Dynamic(Rule::GainWithoutFocus, {4})})));
  cards.Pending(213, "相持", Skill, Uncommon, 1, 1);
  cards.Pending(214, "红鲱鱼", Skill, Uncommon, 1, 1);
  cards.Add(215, "饮鸩止渴", Skill, Uncommon,
            Exhaust(Self(1, {Heal(7), Gain(battle::kPoisonStatus, 5)})),
            Exhaust(Self(1, {Heal(9), Gain(battle::kPoisonStatus, 5)})));
  cards.Add(216, "稳心", Skill, Uncommon,
            Self(1, {Remove(kFrailStatus, 1), Remove(kVulnerableStatus, 1),
                     Block(8)}),
            Self(1, {Remove(kFrailStatus, 2), Remove(kVulnerableStatus, 2),
                     Block(10)}));
  cards.Add(217, "识破", Skill, Uncommon,
            Self(2, {Dynamic(Rule::SpendFocus, {3, 7})}),
            Self(2, {Dynamic(Rule::SpendFocus, {3, 9})}));
  cards.Add(218, "预演", Skill, Uncommon,
            Innate(Exhaust(Enemy(0, {Give(kWeakStatus, 2)}))),
            Innate(Exhaust(Enemy(0, {Give(kWeakStatus, 3)}))));
  cards.Pending(219, "头脑风暴", Skill, Uncommon, 1, 0);
  cards.Pending(220, "随机应变", Skill, Uncommon, 0, 0);
  cards.Add(221, "畅饮", Skill, Uncommon,
            Self(1, {Gain(kVulnerableStatus, 1), Draw(3)}),
            Self(1, {Gain(kVulnerableStatus, 1), Draw(4)}));
  cards.Pending(222, "节律", Skill, Uncommon, kUnplayable, kUnplayable);
  cards.Pending(223, "遗忘", Skill, Uncommon, 0, 0);
  cards.Pending(224, "聚神", Power, Uncommon, 1, 1);
  cards.Pending(225, "似曾相识", Power, Uncommon, 2, 1);
  cards.Pending(226, "化神为盾", Power, Uncommon, 1, 1);
  cards.Add(227, "真假难辨", Power, Uncommon,
            Self(1, {RoninPower(CardResponse::RoninFeint, 1)}),
            Self(1, {RoninPower(CardResponse::RoninFeint, 1, true)}));

  cards.Pending(301, "势如破竹", Attack, Rare, 2, 2);
  cards.Pending(302, "一闪", Attack, Rare, 2, 2);
  cards.Pending(303, "劈砍风暴", Attack, Rare, kXCost, kXCost);
  cards.Add(304, "聚神为力", Skill, Rare,
            Self(2, {Dynamic(Rule::ConvertFocus)}),
            Self(1, {Dynamic(Rule::ConvertFocus)}));
  cards.Add(305, "黎明", Skill, Rare,
            Exhaust(Self(2, {Gain(kFocusStatus, 5), Block(20)})),
            Exhaust(Self(2, {Gain(kFocusStatus, 7), Block(25)})));
  cards.Add(306, "灵光一现", Skill, Rare,
            Self(2, {Draw(2), Dynamic(Rule::DrawnEnergy)}),
            Self(2, {Draw(3), Dynamic(Rule::DrawnEnergy)}));
  const PrimitiveEffectSpec wine{TargetBinding::Actor,
                                 battle::GeneratePotionSpec{true}};
  cards.Add(307, "佳酿", Skill, Rare, Exhaust(Self(2, {wine})),
            Exhaust(Self(1, {wine})));
  cards.Add(308, "心流", Power, Rare,
            Self(2, {RoninPower(CardResponse::RoninFlow, 4)}),
            Self(2, {RoninPower(CardResponse::RoninFlow, 3)}));
  cards.Pending(309, "目中无人", Power, Rare, 1, 1);
  cards.Add(310, "无我形态", Power, Rare,
            Self(3, {RoninPower(CardResponse::RoninDelay, 1)}),
            Self(2, {RoninPower(CardResponse::RoninDelay, 1)}));
  cards.Pending(311, "渐入佳境", Power, Rare, 2, 1);
  cards.Pending(312, "一醉方休", Power, Rare, 2, 2);
  cards.Pending(601, "佯攻", Skill, Special, 1, 1);
}

}  // namespace cts::content::cards
