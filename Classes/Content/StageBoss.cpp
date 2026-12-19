/***************************************************************************
  阶段 Boss：策略只用本轮只读视图和已公布的上一意图，不在策略对象中记回合。
  招式逐段登记，敌人计划的 IntentTargets 与玩家出牌的 CommandTargets 不混用。
 ***************************************************************************/
#include "Content/StageBoss.h"

#include <algorithm>

#include "Content/EnemyEffects.h"

namespace cts::content {
namespace {
using namespace cts::battle;
using namespace enemy;

StageBossInfo Boss(StageBoss boss, std::string_view name, std::string_view hint,
                   int soloHp, int duoHp) {
  const auto number = static_cast<std::uint32_t>(boss);
  const EnemyPolicyId policy{100 + number};
  return {boss, static_cast<std::uint8_t>((number + 1) / 2), name, hint,
          {EnemyDefinitionId{100 + number}, soloHp, policy},
          {EnemyDefinitionId{200 + number}, duoHp, policy}};
}

// 血线使用比例交叉相乘，避免把巨人的 146.25 或 263.25 四舍五入。
bool AtMostQuarters(const CombatantView& self, int quarters) {
  return 4LL * self.hp <= static_cast<std::int64_t>(quarters) * self.maxHp;
}

std::uint32_t NextMove(StageBoss boss, const EnemyDecisionView& view,
                       const CombatantView& self) {
  const auto round = view.round;
  const auto previous = view.previous ? view.previous->moveId : 0u;
  // 目标退场导致本轮再次调用时，只换目标，不能重查血线或推进招式。
  if (view.reason != DecisionReason::RoundPlanning && previous) return previous;

  switch (boss) {
    case StageBoss::Taotie:
      if (round % 3 == 1) return 101;
      if (round % 3 == 2) return 102;
      if (round <= 9 && AtMostQuarters(self, 4 - static_cast<int>(round / 3))) return 104;
      return 103;
    case StageBoss::Medusa:
      switch (previous) {
        case 201: return 202;
        case 202: return Stacks(self, kWeakStatus) || Stacks(self, kVulnerableStatus) ? 204 : 203;
        case 203: case 204: return 205;
        default: return 201;
      }
    case StageBoss::Giant:
      switch (previous) {
        case 301: case 302:
          if (round >= 4) return 304;
          return AtMostQuarters(self, 3) ? 303 : 302;
        case 303: case 304: case 307: return 305;
        case 305: return 306;
        case 306: return 307;
        default: return 301;
      }
    case StageBoss::Mirror:
      if (previous == 401) {
        const int strength = Stacks(self, kStrengthStatus);
        for (const auto& player : view.players) {
          if (player.hp > 0 && Stacks(player, kStrengthStatus) > strength) return 402;
        }
        return 403;
      }
      return previous == 402 || previous == 403 ? 404 : 401;
    case StageBoss::Minotaur:
      if (round % 3 == 1) return 501;
      if (round % 3 == 0) return 504;
      return AtMostQuarters(self, 2) ? 503 : 502;
    case StageBoss::Angel:
      if (round % 2 == 0) return 605;
      if (AtMostQuarters(self, 1)) return 604;
      if (AtMostQuarters(self, 2)) return 603;
      if (AtMostQuarters(self, 3)) return 602;
      return 601;
  }
  return 0;
}

class BossPolicy final : public IEnemyPolicy {
 public:
  explicit BossPolicy(StageBoss boss) : boss_(boss) {}

  EnemyPlan plan(const EnemyDecisionView& view, DecisionRandom&) const override {
    const auto self = std::find_if(view.enemies.begin(), view.enemies.end(),
        [&](const auto& enemy) { return enemy.id == view.actor; });
    if (!view.round || self == view.enemies.end() || self->hp <= 0) return {};
    const auto* move = FindBossMove(NextMove(boss_, view, *self));
    if (!move || move->id / 100 != static_cast<unsigned>(boss_)) return {};

    EnemyPlan result{move->id, EnemyTargetPolicy::Fixed, {}, move->effects};
    if (move->aim == BossAim::Self) return result;
    if (move->aim == BossAim::All) result.targetPolicy = EnemyTargetPolicy::Specified;
    // 单体招式仅 B05 使用。第 1、4、7…轮换席，按原席位而非活人数轮转。
    const bool second = move->aim == BossAim::Single && ((view.round - 1) / 3) % 2 == 1;
    for (std::size_t i = 0; i < view.players.size(); ++i) {
      const auto& player = view.players[(i + (second ? 1 : 0)) % view.players.size()];
      if (player.hp > 0) result.preferredTargets.push_back(player.id);
    }
    return result;
  }

 private:
  StageBoss boss_;
};
}  // namespace

const std::array<StageBossInfo, 6>& StageBosses() {
  static const std::array<StageBossInfo, 6> bosses = {
      Boss(StageBoss::Taotie, "暴食·饕餮", "张口后趁易伤出重手。赶在吞咽前打到刻度，就能让它噎住。", 120, 216),
      Boss(StageBoss::Medusa, "色欲·美杜莎", "蛇发挡住眼睛时，设法让她的虚弱或易伤留到下一轮。", 110, 198),
      Boss(StageBoss::Giant, "怠惰·沉睡巨人", "钟响前可以布阵，也可以提前惊醒它，趁它坐起时反击。", 195, 351),
      Boss(StageBoss::Mirror, "嫉妒·镜中人", "它只在取影后的轮初比较力量。比它强，就会被它偷学。", 180, 324),
      Boss(StageBoss::Minotaur, "暴怒·米诺陶洛斯", "看清它朝谁刨地。挡住下一次冲撞，趁它拔角时还手。", 260, 468),
      Boss(StageBoss::Angel, "傲慢·堕落天使", "每打掉四分之一生命，冠冕就碎一重。护甲越来越薄，剑越来越快。", 240, 432)};
  return bosses;
}

const BossMove* FindBossMove(std::uint32_t moveId) {
  static const BossMove moves[] = {
      {101, "张口", BossAim::All, {Strike(8), ExposeSelf()}},
      {102, "合颚", BossAim::All, {Strike(4), Strike(4)}},
      {103, "加餐", BossAim::Self, {Guard(6), Strength(2)}},
      {104, "噎住", BossAim::Self, {ExposeSelf()}},

      {201, "游蛇", BossAim::All, {Strike(3), Strike(3), Apply(kPoisonStatus, 2)}},
      {202, "蛇发覆面", BossAim::All, {Apply(kWeakStatus, 1), Guard(8)}},
      {203, "直视", BossAim::All, {Strike(15)}},
      {204, "偏咬", BossAim::All, {Strike(4), Strike(4)}},
      {205, "蜕皮", BossAim::All, {Strike(7), Strength(1)}},

      {301, "酣眠", BossAim::Self, {Guard(8)}},
      {302, "翻身", BossAim::All, {Strike(6), Guard(6)}},
      {303, "惊坐", BossAim::All, {Strike(16), ExposeSelf()}},
      {304, "钟响", BossAim::Self, {Guard(12), Strength(2)}},
      {305, "落锤", BossAim::All, {Strike(24)}},
      {306, "扫臂", BossAim::All, {Strike(7), Strike(7)}},
      {307, "哈欠", BossAim::Self, {Strength(2), ExposeSelf()}},

      {401, "取影", BossAim::All, {Strike(7), Strike(7), Guard(8)}},
      {402, "临摹剑锋", BossAim::All, {Strike(5), Strike(5), Strike(5), Strength(2)}},
      {403, "临摹甲胄", BossAim::All, {Strike(14), Guard(12)}},
      {404, "碎镜", BossAim::All, {Strike(20), ExposeSelf()}},

      {501, "刨地", BossAim::Single, {Strike(10), Apply(kVulnerableStatus, 2)}},
      {502, "长驱", BossAim::Single, {Strike(20), ExposeSelf()}},
      {503, "红眼连撞", BossAim::Single, {Strike(7), Strike(7), Strike(7), ExposeSelf()}},
      {504, "拔角", BossAim::All, {Strike(10), Strength(2)}},

      {601, "三重冠", BossAim::All, {Strike(16), Guard(15)}},
      {602, "双翼冠", BossAim::All, {Strike(9), Strike(9), Guard(10)}},
      {603, "孤星冠", BossAim::All, {Strike(7), Strike(7), Strike(7), Guard(5)}},
      {604, "无冕", BossAim::All, {Strike(6), Strike(6), Strike(6), Strike(6)}},
      {605, "降诏", BossAim::All, {Strike(14), Strength(1), ExposeSelf()}}};
  for (const auto& move : moves) {
    if (move.id == moveId) return &move;
  }
  return nullptr;
}

const battle::EnemyDefinition* BossDefinition(StageBoss boss, std::size_t playerCount) {
  for (const auto& info : StageBosses()) {
    if (info.boss != boss) continue;
    if (playerCount == 1) return &info.solo;
    if (playerCount == 2) return &info.duo;
  }
  return nullptr;
}

const battle::IEnemyPolicy* FindBossPolicy(battle::EnemyPolicyId id) {
  static const BossPolicy policies[] = {
      BossPolicy(StageBoss::Taotie), BossPolicy(StageBoss::Medusa), BossPolicy(StageBoss::Giant),
      BossPolicy(StageBoss::Mirror), BossPolicy(StageBoss::Minotaur), BossPolicy(StageBoss::Angel)};
  const auto& bosses = StageBosses();
  for (std::size_t i = 0; i < bosses.size(); ++i) {
    if (bosses[i].solo.policy == id) return &policies[i];
  }
  return nullptr;
}

}  // namespace cts::content
