/***************************************************************************
  文件名称：Colorless.cpp
  功    能：实现登记无色牌及其特殊操作。
  调用关系：由游戏内容模块编译，主要使用 Definitions、CardPiles 中的声明。
  说    明：本文件属于游戏内容模块，负责登记无色牌及其特殊操作。
 ***************************************************************************/
#include "Content/Cards/Definitions.h"
#include "Model/CardPiles.h"

namespace cts::content::cards {
namespace {
/***************************************************************************
  类型名称：Op
  功    能：为操作定义类型别名。
  说    明：对应 battle::ColorlessOperation，用于游戏内容中的操作。
 ***************************************************************************/
using Op = battle::ColorlessOperation;

/***************************************************************************
  函数名称：ColorlessEffect
  功    能：构造无色牌效果的效果规格。
  输入参数：operation：操作；amount：本次数值变化量，默认为 0；upgraded：是否使用升级形态，
            默认为 false。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec ColorlessEffect(Op operation, int amount = 0,
                                    bool upgraded = false) {
  return {TargetBinding::Actor,
          battle::ColorlessOperationSpec{operation, amount, upgraded}};
}

/***************************************************************************
  函数名称：ColorlessTrigger
  功    能：构造无色牌触发器的效果规格。
  输入参数：timing：触发时机；response：触发后的响应方式；filter：筛选，
            默认为 battle::CardClass::Other。
  返 回 值：可由核心解释的基础效果规格。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
PrimitiveEffectSpec ColorlessTrigger(
    battle::CardTiming timing, battle::CardResponse response,
    battle::CardClass filter = battle::CardClass::Other) {
  return {TargetBinding::Actor,
          battle::CardTriggerSpec{timing, response, 1, filter}};
}
}  // namespace

/***************************************************************************
  函数名称：Colorless
  功    能：登记无色牌的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：处理过程中调用 cards.Add、Exhaust、Enemy。
 ***************************************************************************/
void Colorless(Pool cards) {
  // 沿用文档 Cxxx 编号；移除和暂停的 24 项不进目录。
  cards.Add(1, "黑暗镣铐", Skill, Uncommon,
            Exhaust(Enemy(0, {Give(battle::kTemporaryStrengthStatus, -9)})),
            Exhaust(Enemy(0, {Give(battle::kTemporaryStrengthStatus, -15)})));
  const auto discovery = Self(1, {ColorlessEffect(Op::Discover)});
  cards.Add(2, "发现", Skill, Uncommon, Exhaust(discovery), discovery);
  cards.Add(3, "闪亮登场", Attack, Uncommon,
            Innate(Exhaust(Self(0, {HitAll(11)}))),
            Innate(Exhaust(Self(0, {HitAll(15)}))));
  cards.Add(4, "妙计", Skill, Uncommon, Self(0, {Block(4), Draw(1)}),
            Self(0, {Block(7), Draw(1)}));
  cards.Add(5, "亮剑", Attack, Uncommon, Enemy(0, {Hit(5), Draw(1)}),
            Enemy(0, {Hit(8), Draw(1)}));
  cards.Add(6, "急躁", Skill, Uncommon,
            Self(0, {Dynamic(Rule::DrawWithoutAttack, {2})}),
            Self(0, {Dynamic(Rule::DrawWithoutAttack, {3})}));
  cards.Add(7, "花样百出", Skill, Uncommon,
            Exhaust(Self(0, {ColorlessEffect(Op::RandomColorless, 1)})),
            Exhaust(Self(0, {ColorlessEffect(Op::RandomColorless, 2)})));
  cards.Add(8, "心灵震慑", Attack, Uncommon,
            Innate(Enemy(1, {Dynamic(Rule::DrawPileDamage)})),
            Innate(Enemy(0, {Dynamic(Rule::DrawPileDamage)})));
  cards.Pending(9, "应急按钮", Skill, Uncommon, 0, 0);
  auto purifyPlus =
      Retain(Exhaust(Self(0, {ChooseHand(0, 5), ExhaustChosen()})));
  purifyPlus.battleStartGeneration = true;
  cards.Add(10, "净化", Skill, Uncommon,
            Retain(Exhaust(Self(0, {ChooseHand(0, 3), ExhaustChosen()}))),
            std::move(purifyPlus));
  cards.Pending(16, "神气制胜", Power, Uncommon, 0, 0);
  cards.Pending(17, "炸弹", Skill, Uncommon, 2, 2);
  const auto foresight = Self(0, {Draw(2), ChooseHand(), TopChosen()});
  cards.Add(18, "深谋远虑", Skill, Uncommon, Exhaust(foresight), foresight);
  cards.Add(20, "致盲", Skill, Uncommon,
            Enemy(0, {Give(battle::kWeakStatus, 2)}),
            Self(0, {GiveAll(battle::kWeakStatus, 2)}));
  cards.Pending(21, "深呼吸", Skill, Uncommon, 0, 0);
  cards.Pending(22, "开悟", Skill, Uncommon, 0, 0);
  cards.Pending(23, "预谋", Skill, Uncommon, 0, 0);
  cards.Add(24, "优秀直觉", Skill, Uncommon, Self(0, {Block(6)}),
            Self(0, {Block(9)}));
  cards.Pending(25, "疯狂", Skill, Uncommon, 1, 0);
  cards.Add(27, "迅捷打击", Attack, Uncommon, Enemy(0, {Hit(7)}),
            Enemy(0, {Hit(10)}));
  cards.Add(28, "绊倒", Skill, Uncommon,
            Enemy(0, {Give(battle::kVulnerableStatus, 2)}),
            Self(0, {GiveAll(battle::kVulnerableStatus, 2)}));
  cards.Pending(36, "自动化", Power, Uncommon, 1, 0);
  cards.Pending(38, "均衡", Skill, Uncommon, 2, 2);
  cards.Pending(39, "勒紧", Power, Uncommon, 1, 1);
  cards.Add(40, "拳斗", Attack, Uncommon,
            Enemy(1, {Hit(7), ColorlessEffect(Op::DamageBlock)}),
            Enemy(1, {Hit(9), ColorlessEffect(Op::DamageBlock)}));
  const auto slash = [](int damage) {
    return Enemy(
        0, {Hit(damage), PrimitiveEffectSpec{TargetBinding::OtherLivingEnemies,
                                             battle::DealDamageSpec{damage}}});
  };
  cards.Add(41, "万向斩", Attack, Uncommon, slash(8), slash(11));
  cards.Add(43, "生产制造", Skill, Uncommon, Exhaust(Self(0, {Energy(2)})),
            Exhaust(Self(0, {Energy(3)})));
  cards.Pending(44, "延伸", Skill, Uncommon, 0, 0);
  cards.Pending(45, "非凡技艺", Power, Uncommon, 1, 1);
  cards.Add(46, "心神不宁", Skill, Uncommon,
            Retain(Self(0, {Dynamic(Rule::EmptyHandBonus, {2})})),
            Retain(Self(0, {Dynamic(Rule::EmptyHandBonus, {3})})));
  cards.Pending(47, "箭雨", Attack, Uncommon, 1, 1);
  cards.Pending(48, "探寻打击", Attack, Uncommon, 1, 1);
  cards.Add(49, "震荡波", Skill, Uncommon,
            Exhaust(Self(2, {GiveAll(battle::kWeakStatus, 3),
                             GiveAll(battle::kVulnerableStatus, 3)})),
            Exhaust(Self(2, {GiveAll(battle::kWeakStatus, 5),
                             GiveAll(battle::kVulnerableStatus, 5)})));
  cards.Pending(50, "计策", Power, Uncommon, 1, 0);
  cards.Pending(51, "无休手斧", Attack, Uncommon, 1, 1);
  cards.Add(52, "究极防御", Skill, Uncommon, Self(1, {Block(11)}),
            Self(1, {Block(15)}));
  cards.Add(53, "究极打击", Attack, Uncommon, Enemy(1, {Hit(14)}),
            Enemy(1, {Hit(20)}));
  cards.Pending(54, "连射", Attack, Uncommon, kXCost, kXCost);

  auto master = Exhaust(Self(0, {Draw(3)}));
  master.battleStartGeneration = true;
  cards.Add(12, "战略大师", Skill, Rare, std::move(master),
            Exhaust(Self(0, {Draw(4)})));
  cards.Pending(13, "乱战", Power, Rare, 2, 1);
  // 两种检索均由 FinalizePools 在完整目录上装配；没有白名单时不发布。
  cards.Pending(14, "秘密技法", Skill, Rare, 0, 0);
  cards.Pending(15, "秘密武器", Skill, Rare, 0, 0);
  const auto magnetism = ColorlessTrigger(battle::CardTiming::TurnStart,
                                          battle::CardResponse::Magnetism);
  cards.Add(31, "磁力", Power, Rare, Self(2, {magnetism}),
            Self(1, {magnetism}));
  cards.Pending(33, "残虐天性", Power, Rare, 0, 0);
  cards.Pending(35, "暴力", Skill, Rare, 0, 0);
  const PrimitiveEffectSpec brew{TargetBinding::Actor,
                                 battle::GeneratePotionSpec{false}};
  cards.Add(55, "炼制药水", Skill, Rare, Exhaust(Self(1, {brew})),
            Exhaust(Self(0, {brew})));
  cards.Pending(56, "天选", Skill, Rare, 1, 1);
  cards.Pending(58, "流星锤", Attack, Rare, 0, 0);
  const auto calamity = ColorlessTrigger(battle::CardTiming::Played,
                                         battle::CardResponse::Calamity,
                                         battle::CardClass::Attack);
  cards.Add(59, "劫难", Power, Rare, Self(3, {calamity}), Self(2, {calamity}));
  const auto entropy =
      Self(1, {ColorlessTrigger(battle::CardTiming::AfterDraw,
                                battle::CardResponse::Entropy)});
  cards.Add(60, "熵", Power, Rare, entropy, Innate(entropy));
  cards.Pending(61, "永恒铠甲", Power, Rare, 3, 3);
  const auto axe = Enemy(1, {Dynamic(Rule::PriorPlays)});
  cards.Add(62, "金斧", Attack, Rare, axe, Retain(axe));
  cards.Pending(63, "未掘宝石", Skill, Rare, 1, 1);
  cards.Add(64, "大奖", Attack, Rare,
            Enemy(3, {Hit(25), ColorlessEffect(Op::Jackpot)}),
            Enemy(3, {Hit(30), ColorlessEffect(Op::Jackpot, 0, true)}));
  cards.Pending(65, "怀旧", Power, Rare, 1, 0);
  cards.Add(66, "撕碎", Attack, Rare,
            Enemy(1, {Dynamic(Rule::DebuffDamage, {10, 5})}),
            Enemy(1, {Dynamic(Rule::DebuffDamage, {12, 8})}));
  cards.Pending(67, "滚石", Power, Rare, 3, 3);
  // 目标是抽满手牌，不是请求固定的 10 张；达到上限后不处理溢出。
  const auto fill = Exhaust(Self(
      1, {PrimitiveEffectSpec{
             TargetBinding::Actor,
             battle::DrawCardsSpec{battle::CardPiles::kMaxHandSize, true}}}));
  cards.Add(68, "潦草急就", Skill, Rare, fill, Retain(fill));
}

}  // namespace cts::content::cards
