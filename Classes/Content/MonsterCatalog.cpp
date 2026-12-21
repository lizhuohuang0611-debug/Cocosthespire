/***************************************************************************
  三阶段普通、精英遭遇的首轮试玩数据。怪物号固定，招式末位 1～3 为循环，9 为变招。
  设计表：普通怪物与精英设计.md。各段顺序展开，力量、虚弱、易伤由核心逐段计算。
 ***************************************************************************/
#include "Content/Monsters.h"

#include "Content/EnemyEffects.h"

namespace cts::content {
namespace {
using namespace enemy;
using battle::kPoisonStatus;
using battle::kVulnerableStatus;
using battle::kWeakStatus;
using Cond = MonsterCondition;
constexpr auto Self = MonsterAim::Self;
constexpr auto Single = MonsterAim::Single;
constexpr auto A = MonsterAim::Alternate;
constexpr auto B = MonsterAim::Opposite;
constexpr auto Low = MonsterAim::LowestHp;
constexpr auto Weak = EncounterPool::Weak;
constexpr auto Strong = EncounterPool::Strong;
constexpr auto Elite = EncounterPool::Elite;
}  // namespace

const std::vector<MonsterInfo>& Monsters() {
  static const std::vector<MonsterInfo> monsters = {
      // 一阶段：盐井。先认识多段与格挡，再处理同伴退场、破甲和毒伤。
      {101, "盐壳甲虫", 28, {
          {1011, "角撞", Single, {Strike(6)}},
          {1012, "缩壳", Self, {Guard(5), Strength(1)}}}},
      {102, "提灯窃贼", 30, {
          {1021, "晃灯", A, {Strike(4), Apply(kWeakStatus, 1)}},
          {1022, "挑刺", Single, {Strike(4), Strike(4)}}}},
      {103, "矿缝鼠", 13, {
          {1031, "啮咬", A, {Strike(3)}},
          {1032, "扑食", A, {Strike(4)}}},
          MonsterBranch{2, Cond::LastAlive, {1039, "困兽", Single, {Strike(6), ExposeSelf()}}}},
      {104, "晶背蜗", 17, {
          {1041, "硬壳", Self, {Guard(4)}},
          {1042, "滚击", B, {Strike(5)}}},
          MonsterBranch{2, Cond::HalfHp, {1049, "带壳冲撞", B, {Strike(7)}}}},
      {105, "渗毒蛾", 15, {
          {1051, "落粉", B, {Apply(kPoisonStatus, 2)}},
          {1052, "振翼", B, {Strike(4)}}}},

      {111, "锈锤工", 46, {
          {1111, "抡锤", Single, {Strike(9)}},
          {1112, "蓄势", Self, {Strength(2), ExposeSelf()}},
          {1113, "落锤", Single, {Strike(12)}}}},
      {112, "盲井守卫", 42, {
          {1121, "盾沿", Single, {Strike(6), Guard(6)}},
          {1122, "封路", Single, {Strike(5), Strike(5)}}},
          MonsterBranch{2, Cond::Vulnerable, {1129, "失衡", Self, {Guard(3)}}}},
      {113, "采晶钳兵", 27, {
          {1131, "钳碎", A, {Strike(5), Apply(kVulnerableStatus, 2)}},
          {1132, "横夹", A, {Strike(6)}}}},
      {114, "引蛾人", 29, {
          {1141, "吹哨", A, {Strike(7)}},
          {1142, "烟幕", Self, {Guard(5), Strength(1)}}},
          MonsterBranch{1, Cond::LastAlive, {1149, "灭灯", Single, {Strike(5), Strike(5)}}}},

      {121, "盐晶督工", 72, {
          {1211, "点名", A, {Strike(8), Apply(kVulnerableStatus, 2)}},
          {1212, "追责", A, {Strike(13)}},
          {1213, "整队", Self, {Guard(8), Strength(2)}}},
          MonsterBranch{2, Cond::Weakened, {1219, "挥空", Self, {ExposeSelf()}}}},
      {122, "百足钻机", 68, {
          {1221, "钻进", Single, {Strike(4), Strike(4), Strike(4)}},
          {1222, "换齿", Self, {Guard(9), Strength(1)}},
          {1223, "贯穿", Single, {Strike(16)}}},
          MonsterBranch{3, Cond::Vulnerable, {1229, "排渣", Single, {Strike(8), ExposeSelf()}}}},
      {123, "盐沼女巫", 64, {
          {1231, "苦卤", Single, {Strike(5), Apply(kPoisonStatus, 3)}},
          {1232, "割盐", Low, {Strike(12)}},
          {1233, "翻釜", Single, {Strike(8), Guard(6)}}},
          MonsterBranch{1, Cond::HalfHp, {1239, "沸潮", Single, {Strike(11), Apply(kPoisonStatus, 2)}}}},

      // 二阶段：钟楼。相反席位起手的敌人交替压制，精英各有不同反制窗口。
      {201, "铆钉偶", 43, {
          {2011, "甩臂", Single, {Strike(8), Guard(4)}},
          {2012, "冲拳", A, {Strike(12)}}}},
      {202, "走音钟匠", 46, {
          {2021, "刺耳鸣响", Single, {Apply(kWeakStatus, 1), Guard(5)}},
          {2022, "敲钟", Single, {Strike(6), Strike(6)}},
          {2023, "摆锤", Low, {Strike(10)}}}},
      {203, "铜喙鸦", 19, {
          {2031, "啄击", A, {Strike(3), Strike(3)}},
          {2032, "敛翅", Self, {Guard(4), Strength(1)}}}},
      {204, "齿轮蟹", 23, {
          {2041, "轮转", B, {Strike(4), Guard(4)}},
          {2042, "绞合", B, {Strike(6)}}},
          MonsterBranch{2, Cond::LastAlive, {2049, "加速绞合", B, {Strike(4), Strike(4)}}}},
      {205, "漏油蛛", 21, {
          {2051, "油雾", B, {Apply(kPoisonStatus, 2), Guard(3)}},
          {2052, "甩索", B, {Strike(7)}}}},

      {211, "发条枪骑", 65, {
          {2111, "列枪", Single, {Strike(9), Guard(8)}},
          {2112, "突围", Single, {Strike(15), ExposeSelf()}}},
          MonsterBranch{2, Cond::HalfHp, {2119, "三连刺", Single, {Strike(6), Strike(6), Strike(6)}}}},
      {212, "逆摆行刑人", 69, {
          {2121, "垂链", Single, {Strike(8), Apply(kVulnerableStatus, 2)}},
          {2122, "回摆", Low, {Strike(12)}},
          {2123, "上弦", Self, {Strength(3), Guard(5)}}}},
      {213, "铜面训鸦师", 38, {
          {2131, "鸣鞭", B, {Strike(7)}},
          {2132, "召回", B, {Strike(5), Apply(kWeakStatus, 1)}}},
          MonsterBranch{2, Cond::LastAlive, {2139, "断哨", Single, {Strike(11), Strength(2)}}}},
      {214, "油灯巡检", 40, {
          {2141, "灯油飞溅", A, {Strike(8), Apply(kPoisonStatus, 2)}},
          {2142, "锁门", A, {Strike(9), Guard(5)}}}},

      {221, "七响司钟", 112, {
          {2211, "试音", Single, {Strike(5), Strike(5), Guard(7)}},
          {2212, "长鸣", Single, {Strike(20)}},
          {2213, "余震", Single, {Strike(8), Strength(2), ExposeSelf()}}},
          MonsterBranch{2, Cond::Weakened, {2219, "哑钟", Single, {Strike(8), ExposeSelf()}}}},
      {222, "汞池监工", 106, {
          {2221, "水银雨", Single, {Strike(7), Apply(kPoisonStatus, 4)}},
          {2222, "镀甲", Self, {Guard(13), Strength(2)}},
          {2223, "银刃", Single, {Strike(8), Strike(8)}}},
          MonsterBranch{2, Cond::Poisoned, {2229, "腐蚀", Self, {Guard(4), ExposeSelf()}}}},
      {223, "无针表匠", 119, {
          {2231, "拨快", A, {Strike(15), Apply(kWeakStatus, 1)}},
          {2232, "拨慢", B, {Strike(11), Guard(10)}},
          {2233, "归零", Single, {Strike(17), ExposeSelf()}}},
          MonsterBranch{3, Cond::HalfHp, {2239, "午夜", Single, {Strike(7), Strike(7), Strike(7)}}}},

      // 三阶段：断翼庭。压力增加，但重击均提前公布，不使用不可见的随机换招。
      {301, "折翼哨兵", 61, {
          {3011, "羽刃", Single, {Strike(5), Strike(5)}},
          {3012, "低掠", A, {Strike(14), Guard(6)}}}},
      {302, "石冠犬", 57, {
          {3021, "威吓", Single, {Strike(8), Apply(kVulnerableStatus, 2)}},
          {3022, "撕咬", Single, {Strike(10)}}},
          MonsterBranch{2, Cond::Weakened, {3029, "迟疑", Self, {Guard(6)}}}},
      {303, "银翎雀", 27, {
          {3031, "飞羽", A, {Strike(4), Strike(4)}},
          {3032, "盘旋", A, {Strike(5), Guard(4)}}}},
      {304, "失光侍从", 32, {
          {3041, "掌灯", Self, {Guard(6), Strength(2)}},
          {3042, "烛刺", B, {Strike(8)}}},
          MonsterBranch{2, Cond::LastAlive, {3049, "残焰", Single, {Strike(11), ExposeSelf()}}}},
      {305, "灰袍告解者", 30, {
          {3051, "忏语", B, {Strike(5), Apply(kWeakStatus, 1)}},
          {3052, "鞭斥", B, {Strike(8)}}}},

      {311, "铜翼执戟者", 92, {
          {3111, "掷戟", Single, {Strike(16)}},
          {3112, "振翅", Self, {Guard(12), Strength(2)}},
          {3113, "横扫", Single, {Strike(8), Strike(8)}}},
          MonsterBranch{3, Cond::HalfHp, {3119, "俯冲", Single, {Strike(22)}}}},
      {312, "焚香判官", 86, {
          {3121, "熏香", Single, {Strike(8), Apply(kPoisonStatus, 4)}},
          {3122, "罚印", Low, {Strike(16), Apply(kWeakStatus, 1)}},
          {3123, "焚卷", Single, {Strike(13), Guard(7)}}}},
      {313, "断剑近卫", 53, {
          {3131, "挑剑", B, {Strike(8), Guard(5)}},
          {3132, "碎刃", B, {Strike(5), Strike(5)}}},
          MonsterBranch{2, Cond::LastAlive, {3139, "背水", Single, {Strike(15), Strength(1)}}}},
      {314, "庭院医师", 55, {
          {3141, "试药", A, {Strike(7), Apply(kPoisonStatus, 3)}},
          {3142, "缝合", Self, {Guard(8), Strength(2)}},
          {3143, "切开", A, {Strike(13)}}}},

      {321, "悬刃审判长", 152, {
          {3211, "宣判", Single, {Strike(10), Apply(kVulnerableStatus, 2)}},
          {3212, "斩落", Low, {Strike(18)}},
          {3213, "收剑", Self, {Guard(14), Strength(3), ExposeSelf()}}},
          MonsterBranch{2, Cond::Vulnerable, {3219, "反噬", Single, {Strike(8), ExposeSelf()}}}},
      {322, "焚翼祭司", 145, {
          {3221, "献羽", Single, {Strike(6), Strike(6), Apply(kPoisonStatus, 3)}},
          {3222, "祷火", Self, {Strength(2), Guard(12)}},
          {3223, "烈风", Single, {Strike(10), Strike(10)}}},
          MonsterBranch{3, Cond::HalfHp, {3229, "余烬风暴", Single,
              {Strike(6), Strike(6), Strike(6), Strike(6), ExposeSelf()}}}},
      {323, "披星石像", 162, {
          {3231, "星铠", Single, {Strike(10), Guard(16)}},
          {3232, "坠天", Single, {Strike(26)}},
          {3233, "踏地", Single, {Strike(8), Strike(8), Strength(2)}}},
          MonsterBranch{2, Cond::Weakened, {3239, "落星", Single, {Strike(13), ExposeSelf()}}}}
  };
  return monsters;
}

const std::vector<MonsterEncounter>& MonsterEncounters() {
  static const std::vector<MonsterEncounter> groups = {
      {{Weak, 1, 1}, "井口盐壳", {101}}, {{Weak, 1, 2}, "失窃的提灯", {102}},
      {{Weak, 1, 3}, "矿缝共生", {103, 104}}, {{Weak, 1, 4}, "落粉鼠群", {105, 103}},
      {{Strong, 1, 1}, "锈锤作坊", {111}}, {{Strong, 1, 2}, "封井", {112}},
      {{Strong, 1, 3}, "采晶队", {113, 104}}, {{Strong, 1, 4}, "引蛾小径", {105, 114}},
      {{Elite, 1, 1}, "盐晶督工", {121}}, {{Elite, 1, 2}, "百足钻机", {122}},
      {{Elite, 1, 3}, "盐沼女巫", {123}},

      {{Weak, 2, 1}, "停工的人偶", {201}}, {{Weak, 2, 2}, "歪钟", {202}},
      {{Weak, 2, 3}, "齿轮巢", {203, 204}}, {{Weak, 2, 4}, "漏油横梁", {205, 203}},
      {{Strong, 2, 1}, "枪骑巡逻", {211}}, {{Strong, 2, 2}, "逆摆刑场", {212}},
      {{Strong, 2, 3}, "训鸦台", {213, 203}}, {{Strong, 2, 4}, "巡灯栈桥", {205, 214}},
      {{Elite, 2, 1}, "七响司钟", {221}}, {{Elite, 2, 2}, "汞池监工", {222}},
      {{Elite, 2, 3}, "无针表匠", {223}},

      {{Weak, 3, 1}, "断翼哨塔", {301}}, {{Weak, 3, 2}, "石冠门", {302}},
      {{Weak, 3, 3}, "失光庭廊", {303, 304}}, {{Weak, 3, 4}, "告解台", {305, 303}},
      {{Strong, 3, 1}, "执戟巡天", {311}}, {{Strong, 3, 2}, "判官香炉", {312}},
      {{Strong, 3, 3}, "断剑护卫", {313, 303}}, {{Strong, 3, 4}, "庭院诊所", {305, 314}},
      {{Elite, 3, 1}, "悬刃审判长", {321}}, {{Elite, 3, 2}, "焚翼祭司", {322}},
      {{Elite, 3, 3}, "披星石像", {323}}
  };
  return groups;
}

}  // namespace cts::content
