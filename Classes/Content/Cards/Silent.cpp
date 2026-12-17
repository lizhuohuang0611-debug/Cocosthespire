#include "Content/Cards/Definitions.h"

namespace cts::content::cards {
using battle::kPoisonStatus;
using battle::kWeakStatus;

void Silent(Pool cards) {
  cards.Add(1, "打击", Attack, Basic, Enemy(1, {Hit(6)}), Enemy(1, {Hit(9)}));
  cards.Add(2, "防御", Skill, Basic, Self(1, {Block(5)}), Self(1, {Block(8)}));
  cards.Add(3, "中和", Attack, Basic,
            Enemy(0, {Hit(3), Give(kWeakStatus, 1)}),
            Enemy(0, {Hit(4), Give(kWeakStatus, 2)}));
  cards.Pending(4, "生存者", Skill, Basic, 1, 1);

  cards.Pending(101, "匕首雨", Attack, Common, 1, 1);
  cards.Pending(102, "投掷匕首", Attack, Common, 1, 1);
  cards.Pending(103, "翻越撑击", Attack, Common, 1, 1);
  cards.Pending(104, "先制打击", Attack, Common, 1, 1);
  cards.Add(105, "带毒刺击", Attack, Common,
            Enemy(1, {Hit(6), Give(kPoisonStatus, 3)}),
            Enemy(1, {Hit(8), Give(kPoisonStatus, 4)}));
  cards.Pending(106, "猎杀者", Attack, Common, 2, 2);
  cards.Pending(107, "连续反弹", Attack, Common, 2, 2);
  cards.Add(108, "切割", Attack, Common, Enemy(0, {Hit(6)}), Enemy(0, {Hit(9)}));
  cards.Add(109, "突然一拳", Attack, Common,
            Enemy(1, {Hit(8), Give(kWeakStatus, 1)}),
            Enemy(1, {Hit(10), Give(kWeakStatus, 2)}));
  cards.Pending(110, "预判", Skill, Common, 0, 0);
  cards.Add(111, "后空翻", Skill, Common,
            Self(1, {Block(5), Draw(2)}), Self(1, {Block(8), Draw(2)}));
  cards.Pending(112, "刀刃之舞", Skill, Common, 1, 1);
  cards.Pending(113, "斗篷与匕首", Skill, Common, 1, 1);
  cards.Add(114, "致命毒药", Skill, Common,
            Enemy(1, {Give(kPoisonStatus, 5)}), Enemy(1, {Give(kPoisonStatus, 7)}));
  cards.Add(115, "偏折", Skill, Common, Self(0, {Block(4)}), Self(0, {Block(7)}));
  cards.Pending(116, "闪躲翻滚", Skill, Common, 1, 1);
  cards.Pending(117, "尖啸", Skill, Common, 1, 1);
  cards.Pending(118, "早有准备", Skill, Common, 0, 0);
  cards.Add(119, "蛇咬", Skill, Common,
            Retain(Enemy(2, {Give(kPoisonStatus, 7)})),
            Retain(Enemy(2, {Give(kPoisonStatus, 10)})));
  cards.Pending(120, "触不可及", Skill, Common, 2, 2);

  cards.Pending(201, "背刺", Attack, Uncommon, 0, 0);
  cards.Add(202, "冲刺", Attack, Uncommon,
            Enemy(2, {Block(10), Hit(10)}), Enemy(2, {Block(13), Hit(13)}));
  cards.Pending(203, "回响斩击", Attack, Uncommon, 1, 1);
  cards.Pending(204, "终结技", Attack, Uncommon, 1, 1);
  cards.Add(205, "飞镖", Attack, Uncommon,
            Enemy(1, {Dynamic(Rule::HitsPerSkill, {5})}),
            Enemy(1, {Dynamic(Rule::HitsPerSkill, {7})}));
  cards.Pending(206, "铭记死亡", Attack, Uncommon, 1, 1);
  cards.Pending(207, "精密瞄准", Attack, Uncommon, 3, 3);
  cards.Pending(208, "猛扑", Attack, Uncommon, 2, 2);
  cards.Add(209, "精确切击", Attack, Uncommon,
            Enemy(0, {Dynamic(Rule::HandPenalty, {13, 2})}),
            Enemy(0, {Dynamic(Rule::HandPenalty, {16, 2})}));
  cards.Pending(210, "串刺", Attack, Uncommon, kXCost, kXCost);
  cards.Pending(211, "紧勒", Attack, Uncommon, 1, 1);
  cards.Pending(212, "杂技", Skill, Uncommon, 1, 1);
  cards.Pending(213, "残影", Skill, Uncommon, 1, 1);
  cards.Pending(214, "弹跳药瓶", Skill, Uncommon, 2, 2);
  cards.Add(215, "咕嘟冒泡", Skill, Uncommon,
            Enemy(1, {Dynamic(Rule::PoisonIfPoisoned, {9})}),
            Enemy(1, {Dynamic(Rule::PoisonIfPoisoned, {12})}));
  cards.Pending(216, "计算下注", Skill, Uncommon, 0, 0);
  cards.Pending(217, "逃脱计划", Skill, Uncommon, 0, 0);
  cards.Pending(218, "独门技术", Skill, Uncommon, 1, 1);
  cards.Pending(219, "暴露", Skill, Uncommon, 0, 0);
  cards.Pending(220, "手上技法", Skill, Uncommon, 1, 1);
  cards.Pending(221, "迷雾", Skill, Uncommon, 2, 2);
  cards.Pending(222, "隐秘匕首", Skill, Uncommon, 0, 0);
  cards.Add(223, "扫腿", Skill, Uncommon,
            Enemy(2, {Give(kWeakStatus, 2), Block(11)}),
            Enemy(2, {Give(kWeakStatus, 3), Block(14)}));
  cards.Pending(224, "蜃景", Skill, Uncommon, 1, 1);
  cards.Pending(225, "本能反应", Skill, Uncommon, 3, 3);
  cards.Pending(226, "侧步", Skill, Uncommon, 0, 0);
  cards.Pending(227, "战术大师", Skill, Uncommon, 3, 3);
  cards.Pending(228, "袖里乾坤", Skill, Uncommon, 2, 2);
  cards.Pending(229, "触媒", Power, Uncommon, 1, 1);
  cards.Pending(230, "精准", Power, Uncommon, 1, 1);
  cards.Pending(231, "灵动步法", Power, Uncommon, 1, 1);
  cards.Pending(232, "无尽刀刃", Power, Uncommon, 1, 1);
  cards.Pending(233, "毒雾", Power, Uncommon, 1, 1);
  cards.Pending(234, "幻影之刃", Power, Uncommon, 1, 1);
  cards.Pending(235, "速行者", Power, Uncommon, 2, 2);

  cards.Pending(301, "刺杀", Attack, Rare, 0, 0);
  cards.Pending(302, "华丽收场", Attack, Rare, 0, 0);
  cards.Pending(303, "谋杀", Attack, Rare, 3, 2);
  cards.Pending(304, "狩猎", Attack, Rare, 1, 1);
  cards.Pending(305, "肾上腺素", Skill, Rare, 0, 0);
  cards.Pending(306, "墨之刃", Skill, Rare, 1, 1);
  cards.Pending(307, "子弹时间", Skill, Rare, 3, 2);
  cards.Pending(308, "爆发", Skill, Rare, 1, 1);
  cards.Pending(309, "腐蚀波", Skill, Rare, 1, 1);
  cards.Pending(310, "刀刃陷阱", Skill, Rare, 2, 2);
  cards.Pending(311, "萎靡", Skill, Rare, kXCost, kXCost);
  cards.Pending(312, "夜魇", Skill, Rare, 3, 2);
  cards.Pending(313, "毒性爆发", Skill, Rare, 3, 3);
  cards.Pending(314, "融入暗影", Skill, Rare, 1, 0);
  cards.Pending(315, "暗影步", Skill, Rare, 1, 0);
  cards.Pending(316, "钢铁风暴", Skill, Rare, 1, 1);
  cards.Pending(317, "磨蚀", Power, Rare, 3, 3);
  cards.Pending(318, "余像", Power, Rare, 1, 1);
  cards.Pending(319, "涂毒", Power, Rare, 2, 2);
  cards.Pending(320, "刀扇", Power, Rare, 2, 2);
  cards.Pending(321, "谋划专家", Power, Rare, 2, 1);
  cards.Pending(322, "群蛇形态", Power, Rare, 3, 3);
  cards.Pending(323, "必备工具", Power, Rare, 1, 0);
  cards.Pending(324, "跟踪", Power, Rare, 2, 1);
  cards.Pending(325, "计划妥当", Power, Rare, 2, 1);

  cards.Pending(401, "刀刃交响曲", Skill, Uncommon, 2, 1, true);
  cards.Pending(402, "调制", Skill, Uncommon, 0, 0, true);
  cards.Pending(403, "消影", Skill, Uncommon, 0, 0, true);
  cards.Pending(404, "夹击", Skill, Rare, 2, 1, true);
  cards.Pending(405, "鬼祟", Power, Rare, 2, 2, true);
  cards.Pending(501, "压制", Attack, Ancient, 0, 0);
  cards.Pending(502, "幽魂形态", Power, Ancient, 3, 3);
}

}  // namespace cts::content::cards
