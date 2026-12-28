/***************************************************************************
  文件名称：MonsterRosterTests.cpp
  功    能：验证怪物名单相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 BattleContent、Monsters、BattleSystem 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <variant>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/Monsters.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
/***************************************************************************
  类型名称：Statuses
  功    能：为状态定义类型别名。
  说    明：对应 std::map<StatusTypeId, int>，用于测试中的状态。
 ***************************************************************************/
using Statuses = std::map<StatusTypeId, int>;
/***************************************************************************
  类型名称：Hits
  功    能：为命中定义类型别名。
  说    明：对应 std::vector<std::tuple<EntityId, EntityId, int>>，
            用于测试中的命中。
 ***************************************************************************/
using Hits =
    std::vector<std::tuple<EntityId, EntityId, int>>;  // 行动者、目标、单段伤害

/***************************************************************************
  类型名称：FirstMove
  功    能：保存首个移动相关的名称、命中、格挡。
  说    明：包含 name、hits、block、debuffs、strength 等字段。
 ***************************************************************************/
struct FirstMove {
  std::string_view name;
  std::vector<int> hits{};
  int block = 0;
  Statuses debuffs{};
  int strength = 0;
  std::vector<int> resolvedHits{};
  Statuses selfStatuses{};
};

/***************************************************************************
  类型名称：Initial
  功    能：保存初始相关的生命值、格挡、人工制品。
  说    明：通过 MaxHp 提供相关操作。
 ***************************************************************************/
struct Initial {
  int hp;
  int block = 0;
  int artifact = 0;
  bool barricade = false;
  bool asleep = false;
  int metallicize = 0;
  int regeneration = 0;
  int minHp = 0;
  int duoHp = 0;

  /***************************************************************************
    函数名称：MaxHp
    功    能：取得最大生命值。
    输入参数：seats：参战席位数。
    返 回 值：最大生命值。
    说    明：由 Initial 提供，使用当前实例的状态。
   ***************************************************************************/
  int MaxHp(std::size_t seats) const {
    return seats == 1 ? hp : (duoHp ? duoHp : (18 * hp + 9) / 10);
  }
};

/***************************************************************************
  类型名称：Member
  功    能：保存成员相关的名称、初始、openers。
  说    明：包含 name、initial、openers 字段。
 ***************************************************************************/
struct Member {
  std::string_view name;
  Initial initial;
  std::vector<FirstMove> openers;
};

/***************************************************************************
  类型名称：Group
  功    能：保存分组相关的标记、名称、阵容。
  说    明：包含 tag、name、lineup 字段。
 ***************************************************************************/
struct Group {
  std::string_view tag;
  std::string_view name;
  std::vector<Member> lineup;
};

// 按《普通怪物与精英设计》逐站位列出，重复定义也不合并。首招只列可执行的自身和对玩家效果。
const Group kGroups[] = {
    {"W01", "矿道猎犬", {{"矿道猎犬", {38}, {{"撕咬", {6}}}}}},
    {"W02",
     "废弃凿岩机",
     {{"废弃凿岩机", {15, 20, 1, true}, {{"蓄力", {}, 10, {}, 3}}}}},
    {"W03",
     "锹甲虫＋酸囊虫",
     {{"锹甲虫", {25}, {{"钳击", {6}}}},
      {"酸囊虫", {15}, {{"酸液", {}, 0, {{kFrailStatus, 1}}}}}}},
    {"W04",
     "洞穴蝙蝠×3",
     {{"洞穴蝙蝠", {15, 0, 0, false, false, 0, 0, 13}, {{"撕咬", {1, 1, 1}}}},
      {"洞穴蝙蝠", {15, 0, 0, false, false, 0, 0, 13}, {{"俯冲", {5}}}},
      {"洞穴蝙蝠",
       {15, 0, 0, false, false, 0, 0, 13},
       {{"飞离", {}, 6, {}, 1}}}}},
    {"S01",
     "重锤监工",
     {{"重锤监工", {56}, {{"试探一击", {7}, 0, {{kVulnerableStatus, 1}}}}}}},
    {"S02", "熔渣蜥蜴", {{"熔渣蜥蜴", {52, 5}, {{"火星", {10}}}}}},
    {"S03",
     "风镐工＋供气工",
     {{"风镐工", {32, 4}, {{"连续冲击", {3, 3, 3}}}},
      {"供气工", {22}, {{"增压", {}, 10}}}}},
    {"S04",
     "爆破工＋炸药桶×2",
     {{"爆破工", {40}, {{"投掷碎石", {7}}}},
      {"炸药桶", {12}, {{"?"}}},
      {"炸药桶", {12}, {{"?"}}}}},
    {"E01",
     "盲眼矿兽",
     {{"盲眼矿兽", {78}, {{"试探", {}, 0, {}, 0, {}, {{kHearingStatus, 1}}}}}}},
    {"E02",
     "矿工食尸鬼×3",
     {{"持镐食尸鬼", {13}, {{"挥镐", {9}}}},
      {"背筐食尸鬼", {15, 8}, {{"掩护", {}, 6}}},
      {"提灯食尸鬼",
       {9},
       {{"扬尘", {}, 0, {{kWeakStatus, 1}, {kVulnerableStatus, 1}}}}}}},
    {"E03", "晶背兽", {{"晶背兽", {80}, {{"蓄能", {10}}}}}},

    {"W05", "铁甲河蟹", {{"铁甲河蟹", {65, 12}, {{"横钳", {12}, 10}}}}},
    {"W06", "镜池水妖", {{"镜池水妖", {50}, {{"模仿", {10}}}}}},
    {"W07",
     "石像鬼＋守钟人",
     {{"石像鬼", {50, 8, 0, false, true, 8}, {{"沉睡", {}, 8}}},
      {"守钟人", {40}, {{"敲击", {9}}}}}},
    {"W08",
     "窃金鼠＋护巢鼠×2",
     {{"窃金鼠", {22}, {{"撕咬", {6}}}},
      {"护巢鼠", {16}, {{"啃咬", {5}}}},
      {"护巢鼠", {16}, {{"掩护"}}}}},
    {"S05", "闸门守卫", {{"闸门守卫", {78, 0, 1}, {{"举盾推进", {13}, 16}}}}},
    {"S06",
     "巨型水蛭",
     {{"巨型水蛭", {68}, {{"毒液", {11}, 0, {{kPoisonStatus, 3}}}}}}},
    {"S07",
     "镜廊剑士＋镜中倒影",
     {{"镜廊剑士",
       {90, 0, 0, false, false, 0, 0, 0, 162},
       {{"横斩", {12}}, {"二连斩", {5, 5}}, {"剑阵", {}, 8, {}, 1}}},
      {"镜中倒影", {66, 0, 0, false, false, 0, 0, 0, 120}, {{"显形", {}, 8}}}}},
    {"S08", "古城行刑官", {{"古城行刑官", {80, 0, 1}, {{"连斩", {6, 6}}}}}},
    {"E04",
     "钟楼守卫",
     {{"钟楼守卫", {147}, {{"敲钟", {20}, 0, {{kWeakStatus, 2}}}}}}},
    {"E05", "银镜骑士", {{"银镜骑士", {300, 10}, {{"剑盾齐击", {15}, 8}}}}},
    {"E06",
     "瘟疫医生＋试药鼠×2",
     {{"瘟疫医生", {150, 0, 3}, {{"飞针", {1, 1, 1}, 0, {}, 2}}},
      {"试药鼠",
       {23, 0, 0, false, false, 0, 0, 21},
       {{"啃咬", {5}, 0, {}, 0, {7}}}},
      {"试药鼠",
       {23, 0, 0, false, false, 0, 0, 21},
       {{"疯狂撕咬", {3, 3}, 0, {}, 0, {5, 5}}}}}},

    {"W09", "城墙弩炮", {{"城墙弩炮", {76, 8, 1}, {{"校射", {14}}}}}},
    {"W10", "断角斗士", {{"断角斗士", {82}, {{"肩撞", {12}, 6}}}}},
    {"W11",
     "网斗士＋重装角斗士",
     {{"网斗士", {28}, {{"撒网", {4}, 0, {{kFrailStatus, 1}}}}},
      {"重装角斗士", {48, 8}, {{"盾牌撞击", {10}, 8}}}}},
    {"W12",
     "金冠使者＋仪仗卫兵×2",
     {{"金冠使者",
       {34, 10, 0, false, false, 0, 10},
       {{"训令", {}, 0, {{kWeakStatus, 1}, {kRegenerationStatus, 3}}}}},
      {"仪仗卫兵", {22}, {{"列盾", {}, 0, {{kWeakStatus, 1}}}}},
      {"仪仗卫兵", {22}, {{"刺击", {7}}}}}},
    {"S09", "赤拳斗士", {{"赤拳斗士", {96}, {{"架势", {16}, 10}}}}},
    {"S10",
     "神殿裁判官",
     {{"神殿裁判官", {90, 12, 1}, {{"宣告", {15}, 0, {{kFrailStatus, 1}}}}}}},
    {"S11",
     "驯兽师＋战狮",
     {{"驯兽师", {36}, {{"鞭打", {7}, 0, {{kWeakStatus, 1}}}}},
      {"战狮", {58}, {{"扑击", {10}}}}}},
    {"S12",
     "殿前死士×3",
     {{"殿前死士", {35}, {{"突刺", {6}, 0, {{kVulnerableStatus, 1}}}}},
      {"殿前死士", {35}, {{"突刺", {6}, 0, {{kVulnerableStatus, 1}}}}},
      {"殿前死士", {35}, {{"突刺", {6}, 0, {{kVulnerableStatus, 1}}}}}}},
    {"E07", "竞技场冠军", {{"竞技场冠军", {120}, {{"盾拳", {18}, 10}}}}},
    {"E08",
     "神殿双狮",
     {{"神殿战狮", {54, 0, 1}, {{"猛扑", {14}}}},
      {"神殿战狮", {54, 0, 1}, {{"蹲守", {7}, 8}}}}},
    {"E09",
     "戒律祭司",
     {{"戒律祭司", {116, 12}, {{"禁武", {10}, 0, {{kVulnerableStatus, 3}}}}}}},
};
static_assert(std::size(kGroups) == 33);

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：Position
  功    能：获取位置信息。
  输入参数：group：当前处理的组号；i：数量参数。
  返 回 值：位置对应的文本。
  说    明：供怪物名单相关用例使用。
 ***************************************************************************/
std::string Position(const Group& group, std::size_t i) {
  return std::string(group.tag) + " 第" + std::to_string(i + 1) + "位 " +
         std::string(group.lineup[i].name) + "：";
}

/***************************************************************************
  函数名称：CheckRegistration
  功    能：验证注册的行为。
  输入参数：monster：怪物；expected：预期结果；where：字符串参数。
  返 回 值：无。
  说    明：处理过程中调用 Check、expected.MaxHp。
 ***************************************************************************/
void CheckRegistration(const MonsterInfo& monster, const Initial& expected,
                       const std::string& where) {
  Check(monster.solo.maxHp == expected.MaxHp(1) &&
            monster.duo.maxHp == expected.MaxHp(2),
        where + "单人或双人最大生命错误");
  const auto& actual = monster.opening;
  Check(actual.block == expected.block &&
            actual.artifact == expected.artifact &&
            actual.barricade == expected.barricade &&
            actual.asleep == expected.asleep &&
            actual.metallicize == expected.metallicize &&
            actual.regeneration == expected.regeneration,
        where + "初始格挡或状态登记错误");
}

/***************************************************************************
  函数名称：CheckIntent
  功    能：验证意图的行为。
  输入参数：member：成员；monster：怪物；enemy：当前敌人；seats：各席位的角色和初始资源；
            target：实体编号；expectedHits：预期命中；where：字符串参数。
  返 回 值：无。
  说    明：处理过程中调用 Check、monster.FindMove。
 ***************************************************************************/
void CheckIntent(const Member& member, const MonsterInfo& monster,
                 const EnemyView& enemy, const std::vector<EntityId>& seats,
                 EntityId target, Hits& expectedHits,
                 const std::string& where) {
  Check(enemy.intent.has_value(), where + "缺少首招预告");
  const auto& intent = *enemy.intent;
  const auto* move = monster.FindMove(intent.moveId);
  Check(move != nullptr, where + "预告的招式未登记");
  const auto first = std::find_if(
      member.openers.begin(), member.openers.end(),
      [&](const FirstMove& candidate) { return candidate.name == move->name; });
  Check(first != member.openers.end(),
        where + "首招错误，实际为" + std::string(move->name));

  std::vector<int> hits;
  int block = 0;
  Statuses statuses;
  for (const auto& preview : intent.previews) {
    switch (preview.kind) {
      case IntentKind::Attack:
        Check(preview.repetitions == 1, where + "连击必须逐段预告");
        hits.push_back(preview.amount);
        break;
      case IntentKind::Block:
        block += preview.amount;
        break;
      case IntentKind::Status:
        Check(preview.status.has_value(), where + "预告缺少状态类型");
        statuses[*preview.status] += preview.amount;
        break;
      case IntentKind::Special:
        break;  // 友方支援等特殊效果不视为自身格挡或玩家减益。
    }
  }
  Check(hits == first->hits, where + "首招基础伤害或段数错误");
  const bool targetsPlayer = !first->hits.empty() || !first->debuffs.empty();
  // 炸药桶首轮意图和护巢鼠的掩护没有对玩家或自身的基础效果，不约束特殊效果的接入形式。
  if (!targetsPlayer && !first->block && !first->strength &&
      first->selfStatuses.empty())
    return;
  Check(block == first->block, where + "首招自身格挡错误");
  auto expectedStatuses = first->debuffs;
  expectedStatuses.insert(first->selfStatuses.begin(),
                          first->selfStatuses.end());
  if (first->strength) expectedStatuses[kStrengthStatus] = first->strength;
  Check(statuses == expectedStatuses, where + "首招状态类型或层数错误");
  const auto targets = !first->hits.empty() ? seats
                       : targetsPlayer      ? std::vector{target}
                                            : std::vector<EntityId>{};
  Check(intent.targets == targets, where + "首招目标不符");
  const auto& resolved =
      first->resolvedHits.empty() ? first->hits : first->resolvedHits;
  for (int amount : resolved) {
    for (const auto seat : targets)
      expectedHits.emplace_back(enemy.combatant.id, seat, amount);
  }
}

/***************************************************************************
  函数名称：CheckBattle
  功    能：验证战斗的行为。
  输入参数：group：当前处理的组号；encounter：遭遇配置；seats：参战席位数。
  返 回 值：无。
  说    明：处理过程中调用 ResolveEncounter、Check、lineup->size。
 ***************************************************************************/
void CheckBattle(const Group& group, const MonsterEncounter& encounter,
                 std::size_t seats) {
  const auto label =
      std::string(group.tag) + (seats == 1 ? " 单人：" : " 双人：");
  const auto lineup = ResolveEncounter(encounter.key, seats);
  Check(lineup && lineup->size() == group.lineup.size(),
        label + "阵容解析数量错误");
  std::vector<PlayerSetup> players{
      {PlayerId{7}, kIroncladCharacter, 2000, 2000, {}, {}}};
  if (seats == 2)
    players.push_back({PlayerId{2}, kIroncladCharacter, 2000, 2000, {}, {}});
  BattleSystem core{BattleContent()};
  const auto start = core.start({BattleId{1}, 42, players, *lineup});
  Check(!start.error && !start.update.stopped && start.update.frame,
        label + "开战失败");
  const auto& opening = start.update.frame->snapshot;
  Check(opening.stamp.round == 1 && opening.players.size() == seats &&
            opening.enemies.size() == group.lineup.size(),
        label + "首帧人数或敌人数错误");
  std::set<EntityId> entities;
  std::vector<EntityId> seatIds;
  for (std::size_t i = 0; i < seats; ++i) {
    const auto& player = opening.players[i];
    Check(player.player == players[i].player &&
              entities.insert(player.combatant.id).second,
          label + "开战席位顺序或实体错误");
    seatIds.push_back(player.combatant.id);
  }
  Hits expectedHits;
  for (std::size_t i = 0; i < group.lineup.size(); ++i) {
    const auto where = Position(group, i) + (seats == 1 ? "单人" : "双人");
    const auto* monster = MonsterForDefinition((*lineup)[i]);
    Check(monster && monster->code == encounter.lineup[i] &&
              (*lineup)[i] == (seats == 1 ? monster->solo.id : monster->duo.id),
          where + "解析顺序或定义错误");
    const auto& enemy = opening.enemies[i];
    const auto& member = group.lineup[i];
    Check(entities.insert(enemy.combatant.id).second, where + "实体编号重复");
    bool validHealth = enemy.combatant.maxHp == member.initial.MaxHp(seats);
    if (member.initial.minHp) {
      for (int solo = member.initial.minHp; solo < member.initial.hp; ++solo)
        validHealth |= enemy.combatant.maxHp == Initial{solo}.MaxHp(seats);
    }
    Check(validHealth && enemy.combatant.hp == enemy.combatant.maxHp,
          where + "未按人数满血开战");
    Check(enemy.combatant.block == member.initial.block,
          where + "正式首帧初始格挡错误");
    Statuses expected, actual;
    if (member.initial.artifact)
      expected[kArtifactStatus] = member.initial.artifact;
    if (member.initial.barricade) expected[kBarricadeStatus] = 1;
    if (member.initial.asleep) expected[kDormantStatus] = 1;
    if (member.initial.metallicize)
      expected[kMetallicizeStatus] = member.initial.metallicize;
    if (member.initial.regeneration)
      expected[kRegenerationStatus] = member.initial.regeneration;
    if (group.tag == "E02") expected[kUndyingViewStatus] = 2;
    const auto memberMonster = monster->solo.monster;
    if ((group.tag == "S07" && i == 1) ||
        memberMonster == MonsterMechanic::InfectionMinion)
      expected[kMinionViewStatus] = 1;
    if (memberMonster != MonsterMechanic::None &&
        memberMonster != MonsterMechanic::InfectionMinion &&
        memberMonster != MonsterMechanic::BatSwarm)
      expected[StatusTypeId{kMonsterAbilityStatusBase +
                            static_cast<std::uint32_t>(memberMonster)}] = 1;
    for (const auto& status : enemy.combatant.statuses) {
      Check(!status.remainingTurns &&
                actual.emplace(status.type, status.stacks).second,
            where + "开场状态不应重复或有剩余回合字段");
    }
    Check(actual == expected, where + "正式首帧状态与设计不符");
    CheckIntent(member, *monster, enemy, seatIds, seatIds[i % seats],
                expectedHits, where);
  }

  if (group.tag == "S12") {
    std::set<EntityId> previouslyHit;
    for (auto& hit : expectedHits) {
      // 第一击施加易伤，随后命中同一席位的突刺受到修正。
      if (!previouslyHit.insert(std::get<1>(hit)).second) std::get<2>(hit) = 9;
    }
  }

  // 不出牌。逐段核对攻击来源、顺序和落点，排除下一轮开始时的中毒等非攻击失血。
  Hits actualHits;
  for (const auto& player : players) {
    const auto update =
        core.submit(player.player, {core.snapshot().stamp, player.player,
                                    CommandId{1}, 1, EndTurnCommand{}});
    Check(!update.stopped && update.frame && update.results.size() == 1 &&
              update.results.front().state == CommandState::Resolved,
          label + "结束回合失败");
    for (const auto& event : update.frame->events) {
      const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
      if (!hit || hit->kind != DamageKind::Attack) continue;
      Check(hit->source.has_value(), label + "攻击缺少来源实体");
      actualHits.emplace_back(*hit->source, hit->target, hit->hpLost);
    }
  }
  const auto next = core.snapshot();
  Check(next.stamp.round == 2 && next.phase == BattlePhase::PlayerAction &&
            !next.outcome,
        label + "首轮未正常执行完毕");
  Check(actualHits == expectedHits,
        label + "首轮实际攻击顺序、来源、目标或逐段伤害错误");
  if (group.tag == "E01") {
    const auto& statuses = next.enemies.front().combatant.statuses;
    const auto hearing = std::find_if(
        statuses.begin(), statuses.end(),
        [](const auto& status) { return status.type == kHearingStatus; });
    Check(hearing != statuses.end() && hearing->stacks == 1 &&
              !hearing->remainingTurns,
          label + "首轮试探后应获得永久循声");
  }
}

/***************************************************************************
  函数名称：CheckRoster
  功    能：验证名单的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MonsterEncounters、Check、FindMonsterEncounter。
 ***************************************************************************/
void CheckRoster() {
  const auto& encounters = MonsterEncounters();
  Check(encounters.size() == std::size(kGroups), "遭遇总数应为 33 组");
  std::map<std::string_view, std::uint32_t> codes;
  std::size_t index = 0;
  for (int stage = 1; stage <= 3; ++stage) {
    for (auto pool :
         {EncounterPool::Weak, EncounterPool::Strong, EncounterPool::Elite}) {
      const int count = pool == EncounterPool::Elite ? 3 : 4;
      for (int number = 1; number <= count; ++number, ++index) {
        const auto& group = kGroups[index];
        const auto label = std::string(group.tag) + "：";
        const auto* encounter = FindMonsterEncounter({pool, stage, number});
        Check(encounter == &encounters[index] &&
                  encounter->key.stage == stage &&
                  encounter->key.pool == pool &&
                  encounter->key.group == number && encounter->tag == group.tag,
              label + "阶段、遭遇池、组号、标签或目录顺序错误");
        Check(encounter->name == group.name &&
                  encounter->lineup.size() == group.lineup.size(),
              label + "组名或出场数量错误");
        for (std::size_t i = 0; i < group.lineup.size(); ++i) {
          const auto& member = group.lineup[i];
          const auto where = Position(group, i);
          const auto code = encounter->lineup[i];
          const auto* monster = FindMonster(code);
          Check(
              monster && monster->code == code && monster->name == member.name,
              where + "名称或顺序错误");
          Check(codes.emplace(member.name, code).first->second == code,
                where + "同名实体未共用定义");
          CheckRegistration(*monster, member.initial, where);
        }
        CheckBattle(group, *encounter, 1);
        CheckBattle(group, *encounter, 2);
      }
    }
  }
  Check(codes.size() == Monsters().size(), "存在未编入阵容或重复登记的怪物");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行怪物名单相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckRoster();
    std::cout << "[PASS] 33 组怪物的有序阵容、初始登记及单双人首轮实战\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
