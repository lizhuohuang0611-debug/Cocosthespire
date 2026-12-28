/***************************************************************************
  文件名称：Silent.cpp
  功    能：实现构造猎手卡牌和对应的触发规格。
  调用关系：由游戏内容模块编译，主要使用 Definitions 中的声明。
  说    明：本文件属于游戏内容模块，负责构造猎手卡牌和对应的触发规格。
 ***************************************************************************/
#include "Content/Cards/Definitions.h"

namespace cts::content::cards {
using battle::kPoisonStatus;
using battle::kWeakStatus;

namespace {
using battle::CardResponse;
using battle::CardTiming;

/***************************************************************************
  函数名称：Trigger
  功    能：构造触发器的效果规格。
  输入参数：timing：触发时机；response：触发后的响应方式；amount：本次数值变化量。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec Trigger(CardTiming timing, CardResponse response,
                            int amount) {
  return {TargetBinding::Actor,
          battle::CardTriggerSpec{timing, response, amount}};
}

/***************************************************************************
  函数名称：UpMySleeve
  功    能：构造升级My袖口的卡牌形态。
  输入参数：shivs：小刀。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
CardForm UpMySleeve(std::uint32_t shivs) {
  return Self(2, {Shivs(shivs),
                  PrimitiveEffectSpec{TargetBinding::Actor,
                                      battle::ModifyCardsSpec{
                                          battle::CardSet::Resolving,
                                          battle::CardChange::CostReduce,
                                          battle::ChangeDuration::Battle, 1}}});
}

/***************************************************************************
  函数名称：BladeOfInk
  功    能：构造刀刃的墨水的卡牌形态。
  输入参数：count：本次处理的数量。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
CardForm BladeOfInk(std::uint32_t count) {
  auto shivs = Shivs(count);
  std::get<battle::GenerateCardsSpec>(shivs.effect).inky = true;
  return Self(1, {std::move(shivs)});
}

/***************************************************************************
  函数名称：Sneaky
  功    能：构造潜行的卡牌形态。
  输入参数：block：格挡值。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
CardForm Sneaky(int block) {
  auto form = Self(
      2, {Trigger(CardTiming::AllyAttackSegment, CardResponse::Block, block)});
  form.sly = true;
  return form;
}

/***************************************************************************
  函数名称：WraithForm
  功    能：构造幽灵卡牌形态的卡牌形态。
  输入参数：stacks：本次涉及的状态层数。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
CardForm WraithForm(int stacks) {
  return Self(
      3, {Trigger(CardTiming::Immediate, CardResponse::CardIntangible, stacks),
          Trigger(CardTiming::TurnStart, CardResponse::Dexterity, -1)});
}
}  // namespace

/***************************************************************************
  函数名称：Silent
  功    能：登记猎手的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：处理过程中调用 cards.Add、Enemy、Hit。
 ***************************************************************************/
void Silent(Pool cards) {
  cards.Add(1, "打击", Attack, Basic, Enemy(1, {Hit(6)}), Enemy(1, {Hit(9)}));
  cards.Add(2, "防御", Skill, Basic, Self(1, {Block(5)}), Self(1, {Block(8)}));
  cards.Add(3, "中和", Attack, Basic, Enemy(0, {Hit(3), Give(kWeakStatus, 1)}),
            Enemy(0, {Hit(4), Give(kWeakStatus, 2)}));
  cards.Add(4, "生存者", Skill, Basic,
            Self(1, {Block(8), ChooseHand(), DiscardChosen()}),
            Self(1, {Block(11), ChooseHand(), DiscardChosen()}));

  cards.Add(101, "匕首雨", Attack, Common, Self(1, {HitAll(4), HitAll(4)}),
            Self(1, {HitAll(6), HitAll(6)}));
  cards.Add(102, "投掷匕首", Attack, Common,
            Enemy(1, {Hit(9), Draw(1), ChooseHand(), DiscardChosen()}),
            Enemy(1, {Hit(12), Draw(1), ChooseHand(), DiscardChosen()}));
  cards.Pending(103, "翻越撑击", Attack, Common, 1, 1);
  cards.Add(104, "先制打击", Attack, Common, Enemy(1, {Hit(3), Shivs(2)}),
            Enemy(1, {Hit(6), Shivs(2)}));
  cards.Add(105, "带毒刺击", Attack, Common,
            Enemy(1, {Hit(6), Give(kPoisonStatus, 3)}),
            Enemy(1, {Hit(8), Give(kPoisonStatus, 4)}));
  cards.Pending(106, "猎杀者", Attack, Common, 2, 2);
  cards.Pending(107, "连续反弹", Attack, Common, 2, 2);
  cards.Add(108, "切割", Attack, Common, Enemy(0, {Hit(6)}),
            Enemy(0, {Hit(9)}));
  cards.Add(109, "突然一拳", Attack, Common,
            Enemy(1, {Hit(8), Give(kWeakStatus, 1)}),
            Enemy(1, {Hit(10), Give(kWeakStatus, 2)}));
  cards.Add(110, "预判", Skill, Common,
            Self(0, {Gain(battle::kTemporaryDexterityStatus, 2)}),
            Self(0, {Gain(battle::kTemporaryDexterityStatus, 4)}));
  cards.Add(111, "后空翻", Skill, Common, Self(1, {Block(5), Draw(2)}),
            Self(1, {Block(8), Draw(2)}));
  cards.Add(112, "刀刃之舞", Skill, Common, Exhaust(Self(1, {Shivs(3)})),
            Exhaust(Self(1, {Shivs(4)})));
  cards.Add(113, "斗篷与匕首", Skill, Common, Self(1, {Block(6), Shivs(1)}),
            Self(1, {Block(6), Shivs(2)}));
  cards.Add(114, "致命毒药", Skill, Common, Enemy(1, {Give(kPoisonStatus, 5)}),
            Enemy(1, {Give(kPoisonStatus, 7)}));
  cards.Add(115, "偏折", Skill, Common, Self(0, {Block(4)}),
            Self(0, {Block(7)}));
  cards.Pending(116, "闪躲翻滚", Skill, Common, 1, 1);
  cards.Add(117, "尖啸", Skill, Common,
            Exhaust(Self(1, {GiveAll(battle::kTemporaryStrengthStatus, -6)})),
            Exhaust(Self(1, {GiveAll(battle::kTemporaryStrengthStatus, -8)})));
  // 升级版分两次各选一张，否则不足两张时核心会跳过整个选择。
  cards.Add(118, "早有准备", Skill, Common,
            Self(0, {Draw(1), ChooseHand(), DiscardChosen()}),
            Self(0, {Draw(2), ChooseHand(), DiscardChosen(), ChooseHand(),
                     DiscardChosen()}));
  cards.Add(119, "蛇咬", Skill, Common,
            Retain(Enemy(2, {Give(kPoisonStatus, 7)})),
            Retain(Enemy(2, {Give(kPoisonStatus, 10)})));
  cards.Pending(120, "触不可及", Skill, Common, 2, 2);

  cards.Add(201, "背刺", Attack, Uncommon, Innate(Exhaust(Enemy(0, {Hit(11)}))),
            Innate(Exhaust(Enemy(0, {Hit(15)}))));
  cards.Add(202, "冲刺", Attack, Uncommon, Enemy(2, {Block(10), Hit(10)}),
            Enemy(2, {Block(13), Hit(13)}));
  cards.Pending(203, "回响斩击", Attack, Uncommon, 1, 1);
  cards.Pending(204, "终结技", Attack, Uncommon, 1, 1);
  cards.Add(205, "飞镖", Attack, Uncommon,
            Enemy(1, {Dynamic(Rule::HitsPerSkill, {5})}),
            Enemy(1, {Dynamic(Rule::HitsPerSkill, {7})}));
  cards.Add(206, "铭记死亡", Attack, Uncommon,
            Enemy(1, {Dynamic(Rule::RoundDiscardDamage, {9, 4})}),
            Enemy(1, {Dynamic(Rule::RoundDiscardDamage, {11, 5})}));
  cards.Pending(207, "精密瞄准", Attack, Uncommon, 3, 3);
  cards.Pending(208, "猛扑", Attack, Uncommon, 2, 2);
  cards.Add(209, "精确切击", Attack, Uncommon,
            Enemy(0, {Dynamic(Rule::HandPenalty, {13, 2})}),
            Enemy(0, {Dynamic(Rule::HandPenalty, {16, 2})}));
  cards.Pending(210, "串刺", Attack, Uncommon, kXCost, kXCost);
  cards.Pending(211, "紧勒", Attack, Uncommon, 1, 1);
  cards.Add(212, "杂技", Skill, Uncommon,
            Self(1, {Draw(3), ChooseHand(), DiscardChosen()}),
            Self(1, {Draw(4), ChooseHand(), DiscardChosen()}));
  cards.Pending(213, "残影", Skill, Uncommon, 1, 1);
  const PrimitiveEffectSpec randomPoison{
      TargetBinding::RandomLivingEnemy,
      battle::ApplyStatusSpec{kPoisonStatus, 3}};
  cards.Add(214, "弹跳药瓶", Skill, Uncommon,
            Self(2, std::vector<EffectSpec>(3, randomPoison)),
            Self(2, std::vector<EffectSpec>(4, randomPoison)));
  cards.Add(215, "咕嘟冒泡", Skill, Uncommon,
            Enemy(1, {Dynamic(Rule::PoisonIfPoisoned, {9})}),
            Enemy(1, {Dynamic(Rule::PoisonIfPoisoned, {12})}));
  const auto discardAll = AllHand(battle::CardZone::Discard);
  const auto gamble =
      Exhaust(Self(0, {discardAll, Dynamic(Rule::DrawPerDiscard)}));
  cards.Add(216, "计算下注", Skill, Uncommon, gamble, Retain(gamble));
  cards.Add(217, "逃脱计划", Skill, Uncommon,
            Self(0, {Draw(1), Dynamic(Rule::BlockOnDrawnSkill, {3})}),
            Self(0, {Draw(1), Dynamic(Rule::BlockOnDrawnSkill, {5})}));
  cards.Pending(218, "独门技术", Skill, Uncommon, 1, 1);
  cards.Pending(219, "暴露", Skill, Uncommon, 0, 0);
  cards.Pending(220, "手上技法", Skill, Uncommon, 1, 1);
  cards.Add(221, "迷雾", Skill, Uncommon,
            Self(2, {GiveAll(kPoisonStatus, 4), GiveAll(kWeakStatus, 1)}),
            Self(2, {GiveAll(kPoisonStatus, 6), GiveAll(kWeakStatus, 2)}));
  const auto daggers = [](bool upgraded) {
    // 手中不足两张时仍弃掉现有牌；两次选择结束后才生成小刀。
    return Self(0, {ChooseHand(), DiscardChosen(), ChooseHand(),
                    DiscardChosen(), Shivs(2, upgraded)});
  };
  cards.Add(222, "隐秘匕首", Skill, Uncommon, daggers(false), daggers(true));
  cards.Add(223, "扫腿", Skill, Uncommon,
            Enemy(2, {Give(kWeakStatus, 2), Block(11)}),
            Enemy(2, {Give(kWeakStatus, 3), Block(14)}));
  const auto mirage = Self(1, {Dynamic(Rule::EnemyPoisonBlock)});
  cards.Add(224, "蜃景", Skill, Uncommon, Exhaust(mirage), mirage);
  cards.Pending(225, "本能反应", Skill, Uncommon, 3, 3);
  cards.Pending(226, "侧步", Skill, Uncommon, 0, 0);
  cards.Pending(227, "战术大师", Skill, Uncommon, 3, 3);
  cards.Add(228, "袖里乾坤", Skill, Uncommon, UpMySleeve(3), UpMySleeve(4));
  cards.Pending(229, "触媒", Power, Uncommon, 1, 1);
  cards.Pending(230, "精准", Power, Uncommon, 1, 1);
  cards.Pending(231, "灵动步法", Power, Uncommon, 1, 1);
  cards.Pending(232, "无尽刀刃", Power, Uncommon, 1, 1);
  cards.Pending(233, "毒雾", Power, Uncommon, 1, 1);
  cards.Pending(234, "幻影之刃", Power, Uncommon, 1, 1);
  const auto speedster =
      Self(2, {Trigger(CardTiming::PlayerDrew, CardResponse::DamageAll, 2)});
  cards.Add(235, "速行者", Power, Uncommon, speedster, Innate(speedster));

  cards.Add(
      301, "刺杀", Attack, Rare,
      Innate(Exhaust(Enemy(0, {Hit(10), Give(battle::kVulnerableStatus, 1)}))),
      Innate(Exhaust(Enemy(0, {Hit(13), Give(battle::kVulnerableStatus, 2)}))));
  const auto finale = [](int damage) {
    auto form = Self(0, {HitAll(damage)});
    form.playCondition = battle::PlayCondition::OwnDrawEmpty;
    return form;
  };
  cards.Add(302, "华丽收场", Attack, Rare, finale(60), finale(75));
  cards.Add(303, "谋杀", Attack, Rare,
            Enemy(3, {Dynamic(Rule::BattleDrawDamage)}),
            Enemy(2, {Dynamic(Rule::BattleDrawDamage)}));
  const PrimitiveEffectSpec huntReward{
      TargetBinding::Actor,
      battle::CardTriggerSpec{battle::CardTiming::Killed,
                              battle::CardResponse::ExtraCardReward, 1}};
  cards.Add(304, "狩猎", Attack, Rare, Exhaust(Enemy(1, {huntReward, Hit(10)})),
            Exhaust(Enemy(1, {huntReward, Hit(15)})));
  cards.Add(305, "肾上腺素", Skill, Rare,
            Exhaust(Self(0, {Energy(1), Draw(2)})),
            Exhaust(Self(0, {Energy(2), Draw(2)})));
  cards.Add(306, "墨之刃", Skill, Rare, BladeOfInk(2), BladeOfInk(3));
  cards.Pending(307, "子弹时间", Skill, Rare, 3, 2);
  cards.Pending(308, "爆发", Skill, Rare, 1, 1);
  cards.Pending(309, "腐蚀波", Skill, Rare, 1, 1);
  cards.Pending(310, "刀刃陷阱", Skill, Rare, 2, 2);
  cards.Pending(311, "萎靡", Skill, Rare, kXCost, kXCost);
  cards.Pending(312, "夜魇", Skill, Rare, 3, 2);
  cards.Pending(313, "毒性爆发", Skill, Rare, 3, 3);
  cards.Pending(314, "融入暗影", Skill, Rare, 1, 0);
  cards.Pending(315, "暗影步", Skill, Rare, 1, 0);
  cards.Add(316, "钢铁风暴", Skill, Rare,
            Self(1, {discardAll, Dynamic(Rule::ShivsPerDiscard, {0})}),
            Self(1, {discardAll, Dynamic(Rule::ShivsPerDiscard, {1})}));
  cards.Pending(317, "磨蚀", Power, Rare, 3, 3);
  cards.Pending(318, "余像", Power, Rare, 1, 1);
  cards.Pending(319, "涂毒", Power, Rare, 2, 2);
  cards.Pending(320, "刀扇", Power, Rare, 2, 2);
  cards.Pending(321, "谋划专家", Power, Rare, 2, 1);
  cards.Pending(322, "群蛇形态", Power, Rare, 3, 3);
  cards.Pending(323, "必备工具", Power, Rare, 1, 0);
  const auto tracking =
      Trigger(CardTiming::Immediate, CardResponse::WeakTargetAttackBonus, 50);
  cards.Add(324, "跟踪", Power, Rare, Self(2, {tracking}), Self(1, {tracking}));
  cards.Pending(325, "计划妥当", Power, Rare, 2, 1);

  const auto symphony = Shivs(2, false, TargetBinding::AllLivingPlayers);
  cards.Multiplayer(401, "刀刃交响曲", Skill, Uncommon, Self(2, {symphony}),
                    Self(1, {symphony}));
  cards.Pending(402, "调制", Skill, Uncommon, 0, 0, true);
  const auto fade = [](int dexterity) {
    return Retain(
        Ally(0, {PrimitiveEffectSpec{
                    TargetBinding::CommandPlayer,
                    battle::ApplyStatusSpec{battle::kTemporaryDexterityStatus,
                                            dexterity}}}));
  };
  cards.Multiplayer(403, "消影", Skill, Uncommon, fade(6), fade(9));
  cards.Pending(404, "夹击", Skill, Rare, 2, 1, true);
  cards.Multiplayer(405, "鬼祟", Power, Rare, Sneaky(1), Sneaky(2));
  cards.Add(501, "压制", Attack, Ancient,
            Innate(Enemy(0, {Hit(11), Give(kWeakStatus, 3)})),
            Innate(Enemy(0, {Hit(17), Give(kWeakStatus, 5)})));
  cards.Add(502, "幽魂形态", Power, Ancient, WraithForm(2), WraithForm(3));
}

}  // namespace cts::content::cards
