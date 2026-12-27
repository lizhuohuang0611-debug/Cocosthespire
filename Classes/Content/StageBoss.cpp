/***************************************************************************
  阶段 Boss：用核心提供的已执行招式和本轮事实决策，不在策略对象中记状态。
  每段伤害独立登记；全部玩家效果按当前存活席位结算，自身效果只执行一次。
 ***************************************************************************/
#include "Content/StageBoss.h"

#include <algorithm>

#include "Content/CardCatalog.h"
#include "Content/EnemyEffects.h"

namespace cts::content {
namespace {
using namespace cts::battle;
using namespace enemy;

constexpr auto kTemptation = CardId(CardPool::Special, 6);
const EnemyDefinition kHematite{EnemyDefinitionId{107}, 12, EnemyPolicyId{107},
                                std::nullopt, BossMechanic::Hematite};
const EnemyDefinition kObsidian{EnemyDefinitionId{108}, 12, EnemyPolicyId{108},
                                std::nullopt, BossMechanic::Obsidian};
const EnemyDefinition kCherubASolo{EnemyDefinitionId{109}, 48,
                                   EnemyPolicyId{109}, std::nullopt,
                                   BossMechanic::CherubA};
const EnemyDefinition kCherubBSolo{EnemyDefinitionId{110}, 48,
                                   EnemyPolicyId{110}, std::nullopt,
                                   BossMechanic::CherubB};
const EnemyDefinition kCherubADuo{EnemyDefinitionId{209},
                                  87,
                                  kCherubASolo.policy,
                                  std::nullopt,
                                  BossMechanic::CherubA,
                                  0,
                                  0,
                                  {},
                                  MonsterMechanic::None,
                                  kCherubASolo.maxHp};
const EnemyDefinition kCherubBDuo{EnemyDefinitionId{210},
                                  87,
                                  kCherubBSolo.policy,
                                  std::nullopt,
                                  BossMechanic::CherubB,
                                  0,
                                  0,
                                  {},
                                  MonsterMechanic::None,
                                  kCherubBSolo.maxHp};
constexpr const EnemyDefinition* kAdds[] = {&kHematite,    &kObsidian,
                                            &kCherubASolo, &kCherubBSolo,
                                            &kCherubADuo,  &kCherubBDuo};

StageBossInfo Boss(StageBoss boss, BossMechanic mechanic, std::string_view name,
                   std::string_view hint, int soloHp, int block, int artifact) {
  const auto number = static_cast<std::uint32_t>(boss);
  const EnemyPolicyId policy{100 + number};
  return {boss,
          static_cast<std::uint8_t>((number + 1) / 2),
          name,
          hint,
          {EnemyDefinitionId{100 + number}, soloHp, policy, std::nullopt,
           mechanic, block, artifact},
          {EnemyDefinitionId{200 + number},
           (soloHp * 9 + 4) / 5,
           policy,
           std::nullopt,
           mechanic,
           block,
           artifact,
           {},
           MonsterMechanic::None,
           soloHp}};
}

std::uint32_t NextMove(BossMechanic mechanic, const EnemyDecisionView& view) {
  if (mechanic == BossMechanic::Hematite || mechanic == BossMechanic::Obsidian)
    return 0;
  // 同一轮重选目标不推进，也不按模仿当轮最新出牌重新选择分支。
  // 唯一替换正在预告的招式是沉睡巨人受到实际生命损失，取消尚未执行的打盹。
  if (view.reason != DecisionReason::RoundPlanning && view.previous) {
    if (mechanic == BossMechanic::Giant && view.previous->moveId == 302 &&
        !view.napping)
      return 303;
    return view.previous->moveId;
  }

  const auto last = view.lastExecutedMove;
  switch (mechanic) {
    case BossMechanic::Taotie:
      return last >= 101 && last < 104 ? last + 1 : 101;
    case BossMechanic::Medusa:
      return last >= 201 && last < 204 ? last + 1 : 201;
    case BossMechanic::Giant:
      switch (last) {
        case 301:
        case 302:
          return view.napping && view.completedNaps < 3 ? 302 : 303;
        case 303:
          return 304;
        case 304:
          return 305;
        default:
          return 301;
      }
    case BossMechanic::Mirror:
      switch (last) {
        case 401:
          if (view.lastPlayedClass == CardClass::Skill) return 403;
          if (view.lastPlayedClass == CardClass::Power) return 405;
          return 402;
        case 402:
        case 403:
        case 405:
          return 404;
        default:
          return 401;
      }
    case BossMechanic::Minotaur:
      switch (last) {
        case 501:
          return 502;
        case 502:
          return view.rage >= 3 ? 504 : 503;
        case 503:
          return 504;
        case 504:
          return 505;
        default:
          return 501;
      }
    case BossMechanic::Angel:
      return last >= 601 && last < 604 ? last + 1 : 601;
    case BossMechanic::CherubA:
      return view.round % 2 ? 611 : 612;
    case BossMechanic::CherubB:
      return view.round % 2 ? 621 : 622;
    default:
      return 0;  // 矿石没有主动招式。
  }
}

class BossPolicy final : public IEnemyPolicy {
 public:
  explicit BossPolicy(BossMechanic mechanic) : mechanic_(mechanic) {}

  EnemyPlan plan(const EnemyDecisionView& view,
                 DecisionRandom&) const override {
    if (!view.round || std::none_of(view.enemies.begin(), view.enemies.end(),
                                    [&](const auto& e) {
                                      return e.id == view.actor && e.hp > 0;
                                    }))
      return {};
    const auto* move = FindBossMove(NextMove(mechanic_, view));
    if (!move) return {};

    EnemyPlan result{move->id, EnemyTargetPolicy::Fixed, {}, move->effects};
    // 审判保持同一招式 ID。同轮再读冠冕，才能立即更新预告及实际段数。
    if (move->id == 603)
      result.effects.resize(2 + std::clamp(view.crowns, 0, 3));
    if (move->aim == BossAim::Self) return result;
    if (move->aim == BossAim::All)
      result.targetPolicy = EnemyTargetPolicy::Specified;
    for (const auto& player : view.players) {
      if (player.hp > 0) result.preferredTargets.push_back(player.id);
    }
    return result;
  }

 private:
  BossMechanic mechanic_;
};
}  // namespace

const std::array<StageBossInfo, 6>& StageBosses() {
  static const std::array<StageBossInfo, 6> bosses = {
      Boss(StageBoss::Taotie, BossMechanic::Taotie, "暴食·饕餮",
           "留下赤铁矿会让它加力，留下黑曜石会让它再生。两块都击碎能让它失血。",
           140, 0, 1),
      Boss(StageBoss::Medusa, BossMechanic::Medusa, "色欲·美杜莎",
           "【诱惑】保留；打出可立即抽牌，但会获得石化。", 135, 10, 0),
      Boss(StageBoss::Giant, BossMechanic::Giant, "怠惰·沉睡巨人",
           "打盹时可施加减益，但醒来前减益不生效；实际失血才会唤醒。", 210, 0,
           0),
      Boss(StageBoss::Mirror, BossMechanic::Mirror, "嫉妒·镜中人",
           "观察回合最后打出的牌型决定下一招。", 195, 12, 2),
      Boss(StageBoss::Minotaur, BossMechanic::Minotaur, "暴怒·米诺陶洛斯",
           "完全挡住整招会加快冲撞，冲撞后有一轮增伤窗口。", 285, 0, 2),
      Boss(
          StageBoss::Angel, BossMechanic::Angel, "傲慢·堕落天使",
          "两只小天使轮流保护本体。每轮让本体失去 20 生命可破一冠，最终审判就少一段。",
          270, 0, 3)};
  return bosses;
}

const BossMove* FindBossMove(std::uint32_t moveId) {
  using Op = EnemyOperation;
  static const BossMove moves[] = {
      {101, "掘地", BossAim::All, {Strike(10), Operation(Op::SummonOres)}},
      {102, "吞食", BossAim::All, {Strike(8), Operation(Op::SwallowOres)}},
      {103, "咀嚼", BossAim::All, {Strike(5), Strike(5), Strike(5)}},
      {104, "猛撞", BossAim::All, {Strike(18), Apply(kFrailStatus, 1)}},

      {201,
       "蛇吻",
       BossAim::All,
       {Strike(5), Strike(5), InsertDrawCards(kTemptation, 2)}},
      {202, "凝视", BossAim::All, {Strike(8), InsertDrawCards(kTemptation, 1)}},
      {203, "尾击", BossAim::All, {Strike(20)}},
      {204,
       "蜕皮",
       BossAim::Self,
       {Guard(14), Strength(2), Operation(Op::ClearWeakVulnerable)}},

      {301,
       "横扫",
       BossAim::All,
       {Strike(16), Guard(60), Operation(Op::StartNap)}},
      {302,
       "打盹",
       BossAim::Self,
       {Guard(10), Strength(3), Operation(Op::Nap)}},
      {303, "惊醒", BossAim::Self, {Operation(Op::Wake)}},
      {304, "砸地", BossAim::All, {Strike(28)}},
      {305, "连续捶击", BossAim::All, {Strike(8), Strike(8), Strike(8)}},

      {401, "观察", BossAim::All, {Strike(16)}},
      {402, "模仿·攻击", BossAim::All, {Strike(8), Strike(8), Strike(8)}},
      {403,
       "模仿·技能",
       BossAim::All,
       {Guard(18), Apply(kVulnerableStatus, 1)}},
      {404, "镜碎", BossAim::All, {Strike(22), Strength(2)}},
      {405, "模仿·能力", BossAim::Self, {Strength(3)}},

      {501, "横斩", BossAim::All, {Strike(18), Operation(Op::AccumulateRage)}},
      {502,
       "连续挥斧",
       BossAim::All,
       {Strike(7), Strike(7), Strike(7), Operation(Op::AccumulateRage)}},
      {503,
       "践踏",
       BossAim::All,
       {Strike(28), Apply(kFrailStatus, 1), Operation(Op::AccumulateRage)}},
      {504,
       "失控冲撞",
       BossAim::All,
       {Strike(36), Operation(Op::Crash), Strength(2)}},
      {505, "僵直", BossAim::Self, {Operation(Op::Recover)}},

      {601, "俯视", BossAim::All, {Strike(16), Guard(12)}},
      {602, "光翼", BossAim::All, {Strike(9), Strike(9)}},
      {603,
       "最终审判",
       BossAim::All,
       {Strike(10), Strike(10), Strike(10), Strike(10), Strike(10)}},
      {604,
       "加冕",
       BossAim::Self,
       {Operation(Op::Coronate, 3), Strength(2),
        ApplySelf(kArtifactStatus, 2)}},
      {611, "守护", BossAim::Self, {Operation(Op::GuardParent, 16)}},
      {612, "干扰", BossAim::All, {Strike(8), Apply(kWeakStatus, 1)}},
      {621, "压制", BossAim::All, {Strike(8), Apply(kFrailStatus, 1)}},
      {622, "守护", BossAim::Self, {Operation(Op::GuardParent, 16)}}};
  for (const auto& move : moves) {
    if (move.id == moveId) return &move;
  }
  return nullptr;
}

const battle::EnemyDefinition* BossDefinition(StageBoss boss,
                                              std::size_t playerCount) {
  for (const auto& info : StageBosses()) {
    if (info.boss != boss) continue;
    if (playerCount == 1) return &info.solo;
    if (playerCount == 2) return &info.duo;
  }
  return nullptr;
}

std::vector<battle::EnemyDefinitionId> BossLineup(StageBoss boss,
                                                  std::size_t playerCount) {
  const auto* parent = BossDefinition(boss, playerCount);
  if (!parent) return {};
  if (boss == StageBoss::Taotie)
    return {parent->id, kHematite.id, kObsidian.id};
  if (boss == StageBoss::Angel) {
    return playerCount == 1
               ? std::vector{parent->id, kCherubASolo.id, kCherubBSolo.id}
               : std::vector{parent->id, kCherubADuo.id, kCherubBDuo.id};
  }
  return {parent->id};
}

const battle::EnemyDefinition* FindBossEnemy(battle::EnemyDefinitionId id) {
  for (const auto& boss : StageBosses()) {
    if (boss.solo.id == id) return &boss.solo;
    if (boss.duo.id == id) return &boss.duo;
  }
  for (const auto* add : kAdds) {
    if (add->id == id) return add;
  }
  return nullptr;
}

std::string_view BossEnemyName(battle::EnemyDefinitionId id) {
  for (const auto& boss : StageBosses()) {
    if (boss.solo.id == id || boss.duo.id == id) return boss.name;
  }
  if (id == kHematite.id) return "赤铁矿";
  if (id == kObsidian.id) return "黑曜石";
  if (id == kCherubASolo.id || id == kCherubADuo.id) return "小天使甲";
  if (id == kCherubBSolo.id || id == kCherubBDuo.id) return "小天使乙";
  return {};
}

const battle::IEnemyPolicy* FindBossPolicy(battle::EnemyPolicyId id) {
  struct Entry {
    EnemyPolicyId id;
    BossPolicy policy;
  };
  static const Entry policies[] = {
      {EnemyPolicyId{101}, BossPolicy(BossMechanic::Taotie)},
      {EnemyPolicyId{102}, BossPolicy(BossMechanic::Medusa)},
      {EnemyPolicyId{103}, BossPolicy(BossMechanic::Giant)},
      {EnemyPolicyId{104}, BossPolicy(BossMechanic::Mirror)},
      {EnemyPolicyId{105}, BossPolicy(BossMechanic::Minotaur)},
      {EnemyPolicyId{106}, BossPolicy(BossMechanic::Angel)},
      {kHematite.policy, BossPolicy(BossMechanic::Hematite)},
      {kObsidian.policy, BossPolicy(BossMechanic::Obsidian)},
      {kCherubASolo.policy, BossPolicy(BossMechanic::CherubA)},
      {kCherubBSolo.policy, BossPolicy(BossMechanic::CherubB)}};
  for (const auto& entry : policies) {
    if (entry.id == id) return &entry.policy;
  }
  return nullptr;
}

}  // namespace cts::content
