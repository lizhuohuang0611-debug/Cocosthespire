/***************************************************************************
  三阶段普通、精英敌人。组号、定义编号、招式编号各自独立；同名实例不复制定义。
  招式使用局部编号，构造时加上怪物前缀。多段攻击逐段交给核心修正和结算。
 ***************************************************************************/
#include "Content/Monsters.h"

#include "Content/EnemyEffects.h"
#include "Content/CardCatalog.h"

namespace cts::content {
namespace {
using namespace enemy;
using namespace battle;
using Ability = MonsterAbility;
constexpr auto First = MonsterSupport::First;
constexpr auto Second = MonsterSupport::Second;
constexpr auto Others = MonsterSupport::AllOthers;
constexpr auto Weak = EncounterPool::Weak;
constexpr auto Strong = EncounterPool::Strong;
constexpr auto Elite = EncounterPool::Elite;

PrimitiveEffectSpec Burn(CardZone zone) {
  return {TargetBinding::IntentTargets,
          EnemyOperationSpec{EnemyOperation::GiveCards, 2, CardId(CardPool::Special, 5), {}, zone}};
}
PrimitiveEffectSpec StealGold() {
  return {TargetBinding::IntentTargets, EnemyOperationSpec{EnemyOperation::StealGold, 15}};
}
PrimitiveEffectSpec Artifact(int amount) {
  return {TargetBinding::Actor, ApplyStatusSpec{kArtifactStatus, amount}};
}
}  // namespace

const std::vector<MonsterInfo>& Monsters() {
  static const std::vector<MonsterInfo> monsters = {
      // 矿洞 W01～W04。
      {101, "矿道猎犬", 38, {}, Ability::None, {
          {1, "撕咬", {Strike(6)}}, {2, "猛扑", {Strike(10)}},
          {3, "戒备", {Strike(5), Guard(6)}}}, {{1, 2, 3}}},
      {102, "废弃凿岩机", 15, {20, 1, true}, Ability::Overload, {
          {1, "蓄力", {Guard(10), Strength(3)}},
          {2, "冲撞", {Strike(8), Apply(kFrailStatus, 2)}},
          {3, "过载冲撞", {Strike(14)}}, {4, "排气", {Strike(3), Strike(3)}}}, {{1, 2, 4}}},
      {103, "锹甲虫", 25, {}, Ability::None, {
          {1, "钳击", {Strike(6)}}, {2, "重击", {Strike(9)}}, {3, "缩壳", {Guard(8)}}}, {{1, 2, 3}}},
      {104, "酸囊虫", 15, {}, Ability::None, {
          {1, "酸液", {Apply(kFrailStatus, 1)}},
          {2, "喷射", {Strike(3)}}, {3, "啃咬", {Strike(5)}}}, {{1, 2, 3}}},
      {105, "洞穴蝙蝠", 15, {}, Ability::BatSwarm, {
          {1, "撕咬", {Strike(1), Strike(1), Strike(1)}}, {2, "俯冲", {Strike(5)}},
          {3, "飞离", {Guard(6), Strength(1)}}}, {{1, 2, 3}, {2, 3, 1}, {3, 1, 2}}},

      // S01～S04。供气工的 4～7 是一次加压和独立循环，非普通轮换的一部分。
      {111, "重锤监工", 56, {}, Ability::Probe, {
          {1, "试探一击", {Strike(7), Apply(kVulnerableStatus, 1)}},
          {2, "连续重击", {Strike(12), Apply(kVulnerableStatus, 1)}},
          {3, "调整姿态", {Strike(5), Guard(6)}}}, {{1, 2}}},
      {112, "熔渣蜥蜴", 52, {5}, Ability::Burn, {
          {1, "火星", {Strike(10), Burn(CardZone::Hand)}},
          {2, "撕咬", {Strike(6), Strike(6)}},
          {3, "熔岩喷吐", {Strike(14), Burn(CardZone::Discard)}},
          {4, "硬化", {Guard(12), Strength(2)}}}, {{1, 2, 3, 4}}},
      {113, "风镐工", 32, {4}, Ability::None, {
          {1, "连续冲击", {Strike(3), Strike(3), Strike(3)}},
          {2, "连续冲击", {Strike(3), Strike(3), Strike(3)}}, {3, "强力钻击", {Strike(11)}}}, {{1, 2, 3}}},
      {114, "供气工", 22, {}, Ability::Supply, {
          {1, "增压", {Guard(10)}, {First, 0, 2}}, {2, "投掷扳手", {Strike(4)}},
          {3, "架设护板", {}, {First, 15}}, {4, "加压", {Strength(3)}},
          {5, "防卫", {Strike(4), Guard(5)}}, {6, "高压喷射", {Strike(3), Strike(3), Strike(3)}},
          {7, "扳手重击", {Strike(10), Apply(kWeakStatus, 1)}}}, {{1, 2, 3}}},
      {115, "爆破工", 40, {}, Ability::Demolition, {
          {1, "投掷碎石", {Strike(7)}}, {2, "防护", {Guard(15)}}, {3, "铁镐", {Strike(13)}}}, {{1, 2, 3}}},
      {116, "炸药桶", 12, {}, Ability::Barrel, {
          {1, "?", {}, {}, "尚未预告引爆"},
          {2, "嘶……", {}, {}, "本轮引爆：除自身外全场先各受 8 点攻击，再各受 2 易伤；死亡连锁"},
          {3, "即将爆炸", {}, {}, "下轮引爆"}}, {{1}}},

      // E01～E03。三只食尸鬼分别行动，各自拥有两次假死机会。
      {121, "盲眼矿兽", 78, {}, Ability::Hearing, {
          {1, "试探", {ApplySelf(kHearingStatus, 1)}}, {2, "蓄势", {Guard(5), Strength(5)}},
          {3, "猛撞", {Strike(20)}}}, {{1, 2, 3}}},
      {122, "持镐食尸鬼", 13, {}, Ability::FeignDeath, {
          {1, "挥镐", {Strike(9)}}, {2, "连续凿击", {Strike(4), Strike(4)}},
          {3, "磨镐", {Strength(3)}}}, {{1, 2, 3}}},
      {123, "背筐食尸鬼", 15, {8}, Ability::FeignDeath, {
          {1, "掩护", {Guard(6)}, {Others, 6}}, {2, "撞击", {Strike(6)}},
          {3, "投掷矿石", {Strike(10)}}}, {{1, 2, 3}}},
      {124, "提灯食尸鬼", 9, {}, Ability::FeignDeath, {
          {1, "扬尘", {Apply(kWeakStatus, 1), Apply(kVulnerableStatus, 1)}},
          {2, "挥灯", {Strike(5), Apply(kWeakStatus, 1)}},
          {3, "泼洒灯油", {Strike(5), Apply(kVulnerableStatus, 1)}}}, {{1, 2, 3}}},
      {125, "晶背兽", 80, {}, Ability::Reflection, {
          {1, "蓄能", {Strike(10)}, {}, "记录最高单段攻击失血，至多 15"},
          {2, "晶体反冲", {Strike(8)}, {}, "加上本次蓄能锁定的记录"},
          {3, "碎晶", {Strike(6), Strike(6), Strike(6), Strength(2)}}}, {{1, 2, 3}}},

      // 地下古城 W05～W08。沉睡、僵直、逃跑均有独立身份，不是零伤害攻击。
      {201, "铁甲河蟹", 65, {12}, Ability::None, {
          {1, "横钳", {Strike(12), Guard(10)}}, {2, "夹击", {Strike(16)}},
          {3, "连续钳击", {Strike(5), Strike(5), Strike(5), Strength(2)}}}, {{1, 2, 3}}},
      {202, "镜池水妖", 50, {}, Ability::Imitate, {
          {1, "模仿", {Strike(10)}}, {2, "水流冲击", {Strike(16)}},
          {3, "模仿·攻击", {Strike(5), Strike(5)}}, {4, "模仿·技能", {Guard(12)}},
          {5, "模仿·能力", {Strength(3)}}}, {{1, 2}}},
      {203, "石像鬼", 50, {8, 0, false, true, 8}, Ability::Sleep, {
          {0, "沉睡", {}, {}, "按金属化层数获得格挡"},
          {1, "苏醒僵直", {PrimitiveEffectSpec{TargetBinding::Actor, RemoveStatusSpec{kDormantStatus}},
                           PrimitiveEffectSpec{TargetBinding::Actor, RemoveStatusSpec{kMetallicizeStatus}}},
           {}, "本次行动不攻击"},
          {2, "爪击", {Strike(8)}}, {3, "撕裂", {Strike(4), Strike(4)}},
          {4, "石化皮肤", {Guard(8), Strength(2)}}}, {{2, 3, 4}}},
      {204, "守钟人", 40, {}, Ability::Bell, {
          {1, "敲击", {Strike(9)}}, {2, "鸣钟", {}, {First, 0, 2}, "唤醒石像鬼"},
          {3, "铜锤", {Strike(12)}}, {4, "自卫", {Strike(7), Guard(8)}}}, {{2, 3, 4}}},
      {205, "窃金鼠", 22, {}, Ability::Steal, {
          {1, "撕咬", {StealGold(), Strike(6)}},
          {2, "撕咬", {StealGold(), Strike(6)}},
          {3, "逃跑", {Operation(EnemyOperation::Escape)}}}, {{1, 2, 3}}},
      {206, "护巢鼠", 16, {}, Ability::ProtectThief, {
          {1, "啃咬", {Strike(5)}}, {2, "扑击", {Strike(7)}}, {3, "掩护", {}, {First, 6}},
          {4, "狂躁", {Strength(2)}}}, {{1, 3, 2}, {3, 2, 1}}},

      // S05～S08。
      {211, "闸门守卫", 78, {0, 1}, Ability::ShieldBash, {
          {1, "举盾推进", {Strike(13), Guard(16)}}, {2, "盾牌猛击", {Strike(8)}, {}, "加上清盾前的剩余格挡"},
          {3, "连续突刺", {Strike(7), Strike(7), Strike(7)}}}, {{1, 2, 3}}},
      {212, "巨型水蛭", 68, {}, Ability::Drain, {
          {1, "毒液", {Strike(11), Apply(kPoisonStatus, 3)}},
          {2, "吸血撕咬", {Strike(6), Strike(6), Strike(6)}, {}, "每段实际伤害回复 4 生命"},
          {3, "甩尾", {Strike(17), Apply(kWeakStatus, 1)}}}, {{1, 2, 3}}},
      {213, "镜廊剑士", 90, {}, Ability::Swordsman, {
          {1, "横斩", {Strike(12)}}, {2, "二连斩", {Strike(5), Strike(5)}}, {3, "重斩", {Strike(16)}},
          {4, "剑阵", {Guard(8), Strength(1)}, {Others, 8, 1}}}, {{1, 2, 3, 4}}},
      // 双人按旧版双人生命 80 × 1.5，而非将新版单人生命 66 再取整。
      {214, "镜中倒影", 66, {}, Ability::Mirror, {
          {0, "显形", {Guard(8)}}, {1, "横斩", {Strike(7)}}, {2, "二连斩", {Strike(3), Strike(3)}},
          {3, "重斩", {Strike(10)}}, {4, "剑阵", {Guard(4), Strength(1)}, {Others, 4, 1}}}, {{1}}, 120},
      {215, "古城行刑官", 80, {0, 1}, Ability::None, {
          {1, "连斩", {Strike(6), Strike(6)}}, {2, "锁链抽击", {Strike(9), Apply(kVulnerableStatus, 1)}},
          {3, "行刑", {Strike(18)}}, {4, "磨斧", {Guard(10), Strength(3)}}}, {{1, 2, 3, 4}}},

      // E04～E06。感染不是中毒，医生和试药鼠均不施加毒层。
      {221, "钟楼守卫", 147, {0, 1}, Ability::Pendulum, {
          {1, "敲钟", {Strike(20), Apply(kWeakStatus, 2)}},
          {2, "短鸣", {Strike(12), Guard(10), Strength(2)}},
          {3, "长鸣", {Strike(5), Strike(5), Strike(5), Strength(2)}}}, {{1, 2, 2, 3}}},
      {222, "银镜骑士", 300, {10}, Ability::Shatter, {
          {1, "剑盾齐击", {Strike(15), Guard(8)}}, {2, "银光连斩", {Strike(6), Strike(6), Strike(6)}},
          {3, "纵劈", {Strike(24)}}, {4, "修复镜甲", {Strike(10), Guard(16), Operation(EnemyOperation::ClearWeakVulnerable)}}},
          {{1, 2, 3, 4}}},
      {223, "瘟疫医生", 150, {0, 3}, Ability::Infection, {
          {1, "飞针", {Strike(1), Strike(1), Strike(1), Strength(2)}, {Others, 0, 2}},
          {2, "防护", {Guard(20)}}, {3, "手术刀", {Strike(12), Guard(10)}}}, {{1, 2, 3}}},
      {224, "试药鼠", 23, {}, Ability::InfectionMinion, {
          {1, "啃咬", {Strike(5)}}, {2, "疯狂撕咬", {Strike(3), Strike(3)}},
          {3, "抓伤", {Strike(4), Apply(kWeakStatus, 2)}}}, {{1, 2, 3}, {2, 3, 1}}},

      // 王城与神殿 W09～W12。
      {301, "城墙弩炮", 76, {8, 1}, Ability::None, {
          {1, "校射", {Strike(14)}}, {2, "散射", {Strike(6), Strike(6), Strike(6)}},
          {3, "攻城弩箭", {Strike(24)}}, {4, "重新装填", {Guard(16)}}}, {{1, 2, 3, 4}}},
      {302, "断角斗士", 82, {}, Ability::Enrage, {
          {1, "肩撞", {Strike(12), Guard(6)}}, {2, "连续挥斧", {Strike(5), Strike(5), Strike(5)}},
          {3, "劈砍", {Strike(20)}},
          {4, "连续挥斧", {Strike(5), Strike(5), Strike(5), Strength(1)}}}, {{1, 2, 3}}},
      {303, "网斗士", 28, {}, Ability::None, {
          {1, "撒网", {Strike(4), Apply(kFrailStatus, 1)}}, {2, "拖拽", {Strike(6), Apply(kWeakStatus, 1)}},
          {3, "三叉戟", {Strike(9)}}}, {{1, 2, 3}}},
      {304, "重装角斗士", 48, {8}, Ability::None, {
          {1, "盾牌撞击", {Strike(10), Guard(8)}}, {2, "重劈", {Strike(16)}},
          {3, "连斩", {Strike(6), Strike(6)}}}, {{1, 2, 3}}},
      {305, "金冠使者", 34, {10, 0, false, false, 0, 10}, Ability::Pride, {
          {1, "训令", {Apply(kWeakStatus, 1), ApplySelf(kRegenerationStatus, 3)}},
          {2, "圣光冲击", {Strike(6), Strike(6)}}, {3, "惩戒", {Strike(14)}}}, {{1, 2, 3}}},
      {306, "仪仗卫兵", 22, {}, Ability::Escort, {
          {1, "刺击", {Strike(7)}, {First, 4}}, {2, "列盾", {Apply(kWeakStatus, 1)}, {First, 8}},
          {3, "挥砍", {Strike(5)}, {First, 4}}}, {{2, 3, 1}, {1, 2, 3}}},

      // S09～S12。
      {311, "赤拳斗士", 96, {}, Ability::Fury, {
          {1, "架势", {Strike(16), Guard(10)}}, {2, "反击", {Strike(9), Strike(9)}},
          {3, "重拳", {Strike(24), Apply(kWeakStatus, 1)}}}, {{1, 2, 3}}},
      {312, "神殿裁判官", 90, {12, 1}, Ability::Judgment, {
          {1, "宣告", {Strike(15), Apply(kFrailStatus, 1)}}, {2, "审判", {Strike(18)}},
          {3, "戒鞭", {Strike(7), Strike(7), Strike(7), Artifact(1)}},
          {4, "审判", {Strike(28)}, {}, "消耗 1 人工制品"}}, {{1, 2, 3}}},
      {313, "驯兽师", 36, {}, Ability::Train, {
          {1, "鞭打", {Strike(7), Apply(kWeakStatus, 1)}}, {2, "指挥", {Strike(4), Apply(kVulnerableStatus, 1)}},
          {3, "激怒", {Guard(10)}, {Second, 0, 3}}, {4, "激怒", {Strength(3), Guard(10)}}}, {{1, 2, 3}}},
      {314, "战狮", 58, {}, Ability::None, {
          {1, "扑击", {Strike(10)}}, {2, "撕咬", {Strike(6), Strike(6)}}, {3, "猛扑", {Strike(14)}}}, {{1, 2, 3}}},
      {315, "殿前死士", 35, {}, Ability::LifeLink, {
          {1, "突刺", {Strike(6), Apply(kVulnerableStatus, 1)}},
          {2, "斩击", {Strike(8), Apply(kFrailStatus, 1)}},
          {3, "连刺", {Strike(4), Strike(4)}},
          {4, "死誓", {Apply(kDexterityStatus, -1), Strength(1)}, {Others, 0, 1}}}, {{1, 2, 3, 4}}},

      // E07～E09。
      {321, "竞技场冠军", 120, {}, Ability::Champion, {
          {1, "盾拳", {Strike(18), Guard(10)}}, {2, "二连斩", {Strike(10), Strike(10)}},
          {3, "重劈", {Strike(32)}}, {4, "狂怒连击", {Strike(6), Strike(6), Strike(6)}}}, {{1, 2, 3}}},
      {322, "神殿战狮", 54, {0, 1}, Ability::Imbalance, {
          {1, "猛扑", {Strike(14)}}, {2, "蹲守", {Strike(7), Guard(8)}}}, {{1, 2}, {2, 1}}},
      {323, "戒律祭司", 116, {12}, Ability::Discipline, {
          {1, "禁武", {Strike(10), Apply(kVulnerableStatus, 3)}},
          {2, "禁术", {Strike(8), Strike(8), Apply(kFrailStatus, 1)}},
          {3, "裁决", {Strike(7), Strike(7), Strike(7)}},
          {4, "立戒", {Strength(4), Guard(15)}}}, {{1, 2, 3, 4}}}
  };
  return monsters;
}

const std::vector<MonsterEncounter>& MonsterEncounters() {
  static const std::vector<MonsterEncounter> groups = {
      {{Weak, 1, 1}, "矿道猎犬", {101}, "W01"},
      {{Weak, 1, 2}, "废弃凿岩机", {102}, "W02"},
      {{Weak, 1, 3}, "锹甲虫＋酸囊虫", {103, 104}, "W03"},
      {{Weak, 1, 4}, "洞穴蝙蝠×3", {105, 105, 105}, "W04"},
      {{Strong, 1, 1}, "重锤监工", {111}, "S01"},
      {{Strong, 1, 2}, "熔渣蜥蜴", {112}, "S02"},
      {{Strong, 1, 3}, "风镐工＋供气工", {113, 114}, "S03"},
      {{Strong, 1, 4}, "爆破工＋炸药桶×2", {115, 116, 116}, "S04"},
      {{Elite, 1, 1}, "盲眼矿兽", {121}, "E01"},
      {{Elite, 1, 2}, "矿工食尸鬼×3", {122, 123, 124}, "E02"},
      {{Elite, 1, 3}, "晶背兽", {125}, "E03"},
      {{Weak, 2, 1}, "铁甲河蟹", {201}, "W05"},
      {{Weak, 2, 2}, "镜池水妖", {202}, "W06"},
      {{Weak, 2, 3}, "石像鬼＋守钟人", {203, 204}, "W07"},
      {{Weak, 2, 4}, "窃金鼠＋护巢鼠×2", {205, 206, 206}, "W08"},
      {{Strong, 2, 1}, "闸门守卫", {211}, "S05"},
      {{Strong, 2, 2}, "巨型水蛭", {212}, "S06"},
      {{Strong, 2, 3}, "镜廊剑士＋镜中倒影", {213, 214}, "S07"},
      {{Strong, 2, 4}, "古城行刑官", {215}, "S08"},
      {{Elite, 2, 1}, "钟楼守卫", {221}, "E04"},
      {{Elite, 2, 2}, "银镜骑士", {222}, "E05"},
      {{Elite, 2, 3}, "瘟疫医生＋试药鼠×2", {223, 224, 224}, "E06"},
      {{Weak, 3, 1}, "城墙弩炮", {301}, "W09"},
      {{Weak, 3, 2}, "断角斗士", {302}, "W10"},
      {{Weak, 3, 3}, "网斗士＋重装角斗士", {303, 304}, "W11"},
      {{Weak, 3, 4}, "金冠使者＋仪仗卫兵×2", {305, 306, 306}, "W12"},
      {{Strong, 3, 1}, "赤拳斗士", {311}, "S09"},
      {{Strong, 3, 2}, "神殿裁判官", {312}, "S10"},
      {{Strong, 3, 3}, "驯兽师＋战狮", {313, 314}, "S11"},
      {{Strong, 3, 4}, "殿前死士×3", {315, 315, 315}, "S12"},
      {{Elite, 3, 1}, "竞技场冠军", {321}, "E07"},
      {{Elite, 3, 2}, "神殿双狮", {322, 322}, "E08"},
      {{Elite, 3, 3}, "戒律祭司", {323}, "E09"}
  };
  return groups;
}

}  // namespace cts::content
