/***************************************************************************
  文件名称：Ironclad.cpp
  功    能：实现构造战士卡牌的效果与升级形态。
  调用关系：由游戏内容模块编译，主要使用 Definitions、CardPiles 中的声明。
  说    明：本文件属于游戏内容模块，负责构造战士卡牌的效果与升级形态。
 ***************************************************************************/
#include "Content/Cards/Definitions.h"
#include "Model/CardPiles.h"

namespace cts::content::cards {
using battle::kStrengthStatus;
using battle::kVulnerableStatus;
using battle::kWeakStatus;

namespace {
// 每段读前一次实际抽入的结果（含洗牌）；当前抽牌期间不会移走手牌。
/***************************************************************************
  函数名称：Plunder
  功    能：构造掠夺的卡牌形态。
  输入参数：damage：本次伤害。
  返 回 值：对应形态的费用和效果配置。
  说    明：将参数写入内容定义，具体结算由战斗核心执行。
 ***************************************************************************/
CardForm Plunder(int damage) {
  auto form = Enemy(1, {Hit(damage), Draw(1)});
  for (std::size_t i = 1; i < battle::CardPiles::kMaxHandSize; ++i) {
    form.effects.push_back(Dynamic(Rule::ContinueOnAttack));
  }
  return form;
}
}  // namespace

// 按战士角色设计分段编号。Pending 的最后两项分别为基础、升级费用。
/***************************************************************************
  函数名称：Ironclad
  功    能：登记战士的卡牌条目。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：处理过程中调用 cards.Add、Enemy、Hit。
 ***************************************************************************/
void Ironclad(Pool cards) {
  cards.Add(1, "打击", Attack, Basic, Enemy(1, {Hit(6)}), Enemy(1, {Hit(9)}));
  cards.Add(2, "防御", Skill, Basic, Self(1, {Block(5)}), Self(1, {Block(8)}));
  cards.Add(3, "痛击", Attack, Basic,
            Enemy(2, {Hit(8), Give(kVulnerableStatus, 2)}),
            Enemy(2, {Hit(10), Give(kVulnerableStatus, 3)}));

  cards.Add(101, "愤怒", Attack, Common, Enemy(0, {Hit(6), CopyToDiscard()}),
            Enemy(0, {Hit(8), CopyToDiscard()}));
  cards.Add(102, "全身撞击", Attack, Common,
            Enemy(1, {Dynamic(Rule::BlockDamage)}),
            Enemy(0, {Dynamic(Rule::BlockDamage)}));
  cards.Add(103, "突破", Attack, Common, Self(1, {LoseHp(1), HitAll(9)}),
            Self(1, {LoseHp(1), HitAll(13)}));
  const PrimitiveEffectSpec randomExhaust{
      TargetBinding::Actor,
      battle::AutomaticCardSelectionSpec{battle::TargetDomain::OwnHand,
                                         battle::CardSelectionMode::RandomOne,
                                         battle::CardZone::Exhaust}};
  cards.Add(104, "余烬", Attack, Common, Enemy(2, {Hit(18), randomExhaust}),
            Enemy(2, {Hit(24), randomExhaust}));
  cards.Add(105, "头槌", Attack, Common,
            Enemy(1, {Hit(9), ChooseDiscard(), TopChosen()}),
            Enemy(1, {Hit(12), ChooseDiscard(), TopChosen()}));
  cards.Add(106, "铁斩波", Attack, Common, Enemy(1, {Block(5), Hit(5)}),
            Enemy(1, {Block(7), Hit(7)}));
  cards.Add(107, "熔融之拳", Attack, Common,
            Exhaust(Enemy(1, {Hit(10), Dynamic(Rule::DoubleVulnerable)})),
            Exhaust(Enemy(1, {Hit(14), Dynamic(Rule::DoubleVulnerable)})));
  cards.Add(108, "完美打击", Attack, Common,
            Enemy(2, {Dynamic(Rule::StrikeDamage, {6, 2})}),
            Enemy(2, {Dynamic(Rule::StrikeDamage, {6, 3})}));
  cards.Add(109, "剑柄打击", Attack, Common, Enemy(1, {Hit(9), Draw(1)}),
            Enemy(1, {Hit(10), Draw(2)}));
  cards.Add(110, "预备打击", Attack, Common,
            Enemy(1, {Hit(7), Gain(battle::kTemporaryStrengthStatus, 3)}),
            Enemy(1, {Hit(9), Gain(battle::kTemporaryStrengthStatus, 4)}));
  const PrimitiveEffectSpec randomHit{TargetBinding::RandomLivingEnemy,
                                      battle::DealDamageSpec{3}};
  cards.Add(111, "飞剑回旋镖", Attack, Common,
            Self(1, std::vector<EffectSpec>(3, randomHit)),
            Self(1, std::vector<EffectSpec>(4, randomHit)));
  cards.Add(112, "闪电霹雳", Attack, Common,
            Self(1, {HitAll(4), GiveAll(kVulnerableStatus, 1)}),
            Self(1, {HitAll(7), GiveAll(kVulnerableStatus, 1)}));
  cards.Add(113, "双重打击", Attack, Common, Enemy(1, {Hit(5), Hit(5)}),
            Enemy(1, {Hit(7), Hit(7)}));
  cards.Pending(114, "武装", Skill, Common, 1, 1);
  cards.Add(115, "血墙", Skill, Common, Self(2, {LoseHp(2), Block(16)}),
            Self(2, {LoseHp(2), Block(20)}));
  cards.Pending(116, "破灭", Skill, Common, 1, 0);
  cards.Add(117, "耸肩无视", Skill, Common, Self(1, {Block(8), Draw(1)}),
            Self(1, {Block(11), Draw(1)}));
  cards.Add(118, "挑衅", Skill, Common,
            Enemy(1, {Block(6), Give(kVulnerableStatus, 1)}),
            Enemy(1, {Block(7), Give(kVulnerableStatus, 2)}));
  cards.Add(119, "战栗", Skill, Common,
            Exhaust(Enemy(1, {Give(kVulnerableStatus, 3)})),
            Exhaust(Enemy(1, {Give(kVulnerableStatus, 4)})));
  cards.Add(120, "坚毅", Skill, Common, Self(1, {Block(7), randomExhaust}),
            Self(1, {Block(9), ChooseHand(), ExhaustChosen()}));

  cards.Add(201, "灰烬打击", Attack, Uncommon,
            Enemy(1, {Dynamic(Rule::ExhaustDamage, {6, 3})}),
            Enemy(1, {Dynamic(Rule::ExhaustDamage, {6, 4})}));
  cards.Add(202, "重锤", Attack, Uncommon, Enemy(3, {Hit(32)}),
            Enemy(3, {Hit(42)}));
  cards.Add(203, "欺凌", Attack, Uncommon,
            Enemy(0, {Dynamic(Rule::VulnerableDamage, {4, 2})}),
            Enemy(0, {Dynamic(Rule::VulnerableDamage, {4, 3})}));
  cards.Add(204, "拆卸", Attack, Uncommon,
            Enemy(1, {Hit(8), Dynamic(Rule::ExtraHitIfVulnerable, {8})}),
            Enemy(1, {Hit(10), Dynamic(Rule::ExtraHitIfVulnerable, {10})}));
  cards.Add(205, "与我一战！", Attack, Uncommon,
            Enemy(2, {Hit(5), Hit(5), Gain(kStrengthStatus, 3),
                      Give(kStrengthStatus, 1)}),
            Enemy(2, {Hit(6), Hit(6), Gain(kStrengthStatus, 4),
                      Give(kStrengthStatus, 1)}));
  cards.Add(206, "御血术", Attack, Uncommon, Enemy(1, {LoseHp(2), Hit(15)}),
            Enemy(1, {LoseHp(2), Hit(20)}));
  cards.Pending(207, "彼岸咆哮", Attack, Uncommon, 3, 3);
  cards.Add(208, "劫掠", Attack, Uncommon, Plunder(6), Plunder(9));
  cards.Pending(209, "暴走", Attack, Uncommon, 1, 1);
  cards.Add(210, "怨恨", Attack, Uncommon,
            Enemy(0, {Hit(5), Dynamic(Rule::ExtraHitsAfterHpLoss, {5, 1})}),
            Enemy(0, {Hit(5), Dynamic(Rule::ExtraHitsAfterHpLoss, {5, 2})}));
  cards.Pending(211, "踩踏", Attack, Uncommon, 3, 3);
  cards.Pending(212, "无情猛攻", Attack, Uncommon, 2, 2);
  cards.Add(
      213, "上勾拳", Attack, Uncommon,
      Enemy(2, {Hit(13), Give(kWeakStatus, 1), Give(kVulnerableStatus, 1)}),
      Enemy(2, {Hit(13), Give(kWeakStatus, 2), Give(kVulnerableStatus, 2)}));
  cards.Pending(214, "旋风斩", Attack, Uncommon, kXCost, kXCost);
  cards.Pending(215, "战斗专注", Skill, Uncommon, 0, 0);
  cards.Add(216, "放血", Skill, Uncommon, Self(0, {LoseHp(3), Energy(2)}),
            Self(0, {LoseHp(3), Energy(3)}));
  cards.Add(217, "燃烧契约", Skill, Uncommon,
            Self(1, {ChooseHand(), ExhaustChosen(), Draw(2)}),
            Self(1, {ChooseHand(), ExhaustChosen(), Draw(3)}));
  cards.Pending(218, "巨像", Skill, Uncommon, 1, 1);
  cards.Pending(219, "战鼓", Skill, Uncommon, 1, 1);
  cards.Add(220, "邪眼", Skill, Uncommon,
            Self(1, {Block(8), Dynamic(Rule::BlockAfterExhaust, {8})}),
            Self(1, {Block(11), Dynamic(Rule::BlockAfterExhaust, {11})}));
  cards.Add(221, "跃跃欲试", Skill, Uncommon,
            Self(3, {Dynamic(Rule::StrengthBlock, {15, 5})}),
            Self(3, {Dynamic(Rule::StrengthBlock, {16, 8})}));
  cards.Pending(222, "火焰屏障", Skill, Uncommon, 2, 2);
  cards.Add(223, "被遗忘的仪式", Skill, Uncommon, Exhaust(Self(1, {Energy(3)})),
            Exhaust(Self(1, {Energy(4)})));
  cards.Pending(224, "地狱之刃", Skill, Uncommon, 1, 0);
  cards.Pending(225, "狂怒", Skill, Uncommon, 0, 0);
  // I226 / I315 / I316 由 FinalizePools 统一装配，不以空白名单发布。
  cards.Pending(226, "重振精神", Skill, Uncommon, 1, 1);
  cards.Pending(227, "残酷", Power, Uncommon, 1, 1);
  cards.Pending(228, "无惧疼痛", Power, Uncommon, 1, 1);
  cards.Pending(229, "狱火", Power, Uncommon, 1, 1);
  cards.Pending(230, "燃烧", Power, Uncommon, 1, 1);
  cards.Pending(231, "杂耍", Power, Uncommon, 1, 1);
  cards.Pending(232, "撕裂", Power, Uncommon, 1, 1);
  cards.Pending(233, "惊逃", Power, Uncommon, 2, 1);
  cards.Pending(234, "岩石铠甲", Power, Uncommon, 1, 1);
  cards.Pending(235, "凶恶", Power, Uncommon, 1, 1);

  cards.Add(301, "焚烧", Attack, Rare,
            Self(1, std::vector<EffectSpec>(4, HitAll(2))),
            Self(1, std::vector<EffectSpec>(5, HitAll(2))));
  cards.Pending(302, "狂宴", Attack, Rare, 1, 1);
  const auto exhaustAll = AllHand(battle::CardZone::Exhaust);
  cards.Add(
      303, "恶魔之焰", Attack, Rare,
      Exhaust(Enemy(2, {exhaustAll, Dynamic(Rule::HitsPerExhaust, {7})})),
      Exhaust(Enemy(2, {exhaustAll, Dynamic(Rule::HitsPerExhaust, {10})})));
  cards.Add(304, "凌虐", Attack, Rare,
            Enemy(3, {Hit(20), Give(battle::kTemporaryStrengthStatus, -10)}),
            Enemy(3, {Hit(26), Give(battle::kTemporaryStrengthStatus, -15)}));
  cards.Add(305, "契约终结", Attack, Rare,
            Self(0, {Dynamic(Rule::ExhaustThreshold, {3, 18})}),
            Self(0, {Dynamic(Rule::ExhaustThreshold, {3, 24})}));
  cards.Pending(306, "扯碎", Attack, Rare, 2, 2);
  const auto thrash = [](int damage) {
    return Enemy(
        1, {PrimitiveEffectSpec{
               TargetBinding::CommandTargets,
               battle::RepeatedAttackSpec{
                   battle::RepeatSource::ConsumeAttack, damage, 2, {}, {}}}});
  };
  cards.Add(307, "痛殴", Attack, Rare, thrash(4), thrash(6));
  cards.Add(308, "烙印", Skill, Rare,
            Self(0, {LoseHp(1), ChooseHand(), ExhaustChosen(),
                     Gain(kStrengthStatus, 1)}),
            Self(0, {LoseHp(1), ChooseHand(), ExhaustChosen(),
                     Gain(kStrengthStatus, 2)}));
  cards.Pending(309, "倾泻", Skill, Rare, kXCost, kXCost);
  // 必须先施加易伤，再用执行时视图读取总层数（包括原有易伤）。
  cards.Add(310, "主宰", Skill, Rare,
            Exhaust(Enemy(1, {Give(kVulnerableStatus, 1),
                              Dynamic(Rule::VulnerableStrength)})),
            Exhaust(Enemy(1, {Give(kVulnerableStatus, 2),
                              Dynamic(Rule::VulnerableStrength)})));
  cards.Add(311, "岿然不动", Skill, Rare, Exhaust(Self(2, {Block(30)})),
            Exhaust(Self(2, {Block(40)})));
  cards.Add(312, "时候未到", Skill, Rare, Exhaust(Self(2, {Heal(10)})),
            Exhaust(Self(2, {Heal(13)})));
  cards.Add(313, "祭品", Skill, Rare,
            Exhaust(Self(0, {LoseHp(6), Energy(2), Draw(3)})),
            Exhaust(Self(0, {LoseHp(6), Energy(2), Draw(5)})));
  cards.Pending(314, "连环拳", Skill, Rare, 1, 1);
  cards.Pending(315, "原始力量", Skill, Rare, 0, 0);
  cards.Pending(316, "添柴", Skill, Rare, 1, 1);
  cards.Pending(317, "好勇斗狠", Power, Rare, 1, 1);
  cards.Pending(318, "壁垒", Power, Rare, 3, 2);
  cards.Pending(319, "绯红披风", Power, Rare, 1, 1);
  cards.Pending(320, "黑暗之拥", Power, Rare, 2, 1);
  cards.Pending(321, "恶魔形态", Power, Rare, 3, 3);
  cards.Pending(322, "地狱狂徒", Power, Rare, 2, 1);
  cards.Pending(323, "势不可当", Power, Rare, 2, 2);
  cards.Pending(324, "薪火之源", Power, Rare, 2, 2);
  cards.Pending(325, "坚定不移", Power, Rare, 2, 1);

  // CopyCardsSpec 只支持本人；各席独立生成相同形态，不共享实例或归属。
  const auto outrage = [](int damage, bool upgraded) {
    return Enemy(
        0, {Hit(damage), PrimitiveEffectSpec{
                             TargetBinding::AllLivingPlayers,
                             battle::GenerateCardsSpec{
                                 {{CardId(CardPool::Ironclad, 401), upgraded}},
                                 1,
                                 battle::CardZone::Discard}}});
  };
  cards.Multiplayer(401, "群情激愤", Attack, Uncommon, outrage(9, false),
                    outrage(13, true));
  const auto blaze = [](int strength) {
    return Ally(2, {PrimitiveEffectSpec{
                       TargetBinding::CommandPlayer,
                       battle::ApplyStatusSpec{kStrengthStatus, strength}}});
  };
  cards.Multiplayer(402, "炽焰", Skill, Uncommon, blaze(5), blaze(7));
  const auto shield = Ally(0, {LoseHp(1), Dynamic(Rule::AllyBlock)});
  cards.Multiplayer(403, "恶魔护盾", Skill, Uncommon, Exhaust(shield), shield);
  cards.Pending(404, "午夜", Attack, Rare, 12, 12, true);
  cards.Pending(405, "肉盾", Power, Rare, 1, 0, true);
  cards.Add(501, "破击", Attack, Ancient,
            Enemy(1, {Hit(20), Give(kVulnerableStatus, 5)}),
            Enemy(1, {Hit(30), Give(kVulnerableStatus, 7)}));
  cards.Pending(502, "腐化", Power, Ancient, 3, 2);
}

}  // namespace cts::content::cards
