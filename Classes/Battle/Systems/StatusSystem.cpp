/***************************************************************************
  文件名称：StatusSystem.cpp
  功    能：实现状态记录不变量、叠加衰减及攻击修正。
  调用关系：StatusSystem 的行为调用者读取或修改真实实体状态。
  说    明：不自行创建伤害行为；整数运算使用 int64_t 中间值。
 ***************************************************************************/

#include "Battle/Systems/StatusSystem.h"

#include <algorithm>
#include <limits>
#include <type_traits>
#include <vector>

#include "Model/BattleState.h"

namespace cts::battle {
namespace {

/***************************************************************************
  类型名称：EntityStatuses
  功    能：当前调用内的实体状态记录及存活标志。
  说    明：指针只在当前调用使用；不保存到行为成员。
 ***************************************************************************/
template <typename Records>
struct EntityStatuses {
  Records* records = nullptr;
  bool alive = false;
};

/***************************************************************************
  函数名称：Find
  功    能：统一从玩家或敌人中查找唯一实体。
  输入参数：state：可读或可写状态；target：实体 ID。
  返 回 值：记录地址和存活标志，未知或重复 ID 时为空。
  说    明：模板从 state 的 const 属性自动推导记录类型。
 ***************************************************************************/
template <typename State>
auto Find(State& state, EntityId target) {
  using Records =
      std::remove_reference_t<decltype((state.players.front().statuses))>;
  EntityStatuses<Records> result;
  bool duplicate = false;
  for (auto& player : state.players) {
    if (player.entity == target) {
      duplicate = duplicate || result.records != nullptr;
      result = {&player.statuses, player.isAlive()};
    }
  }
  for (auto& enemy : state.enemies) {
    if (enemy.entity == target) {
      duplicate = duplicate || result.records != nullptr;
      result = {&enemy.statuses, enemy.isAlive()};
    }
  }
  return duplicate ? EntityStatuses<Records>{} : result;
}

/***************************************************************************
  函数名称：Timed
  功    能：判断是否以层数表示剩余回合。
  输入参数：type：状态 ID。
  返 回 值：虚弱、易伤为 true。
  说    明：中毒层数表示伤害而非普通持续回合；力量持续至战斗结束。
 ***************************************************************************/
bool Timed(StatusTypeId type) {
  return type == kWeakStatus || type == kVulnerableStatus || type == kFrailStatus;
}

/***************************************************************************
  函数名称：Duration
  功    能：生成与状态层数一致的可选持续时间。
  输入参数：type：状态；stacks：正层数。
  返 回 值：可选回合数。
  说    明：只给两种持续型状态填写 remainingTurns。
 ***************************************************************************/
std::optional<std::uint32_t> Duration(StatusTypeId type,
                                     std::int32_t stacks) {
  if (!Timed(type)) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(stacks);
}

/***************************************************************************
  函数名称：Valid
  功    能：检查记录非零、唯一且持续时间一致。
  输入参数：records：一个实体的状态列表。
  返 回 值：全部符合规则时 true。
  说    明：不允许未知状态进入本阶段规则层。
 ***************************************************************************/
/***************************************************************************
  函数名称：SignedStat / IsDebuff
  功    能：区分有符号属性与会消耗人工制品的一次减益施加。
  输入参数：type、stacks。
  返 回 值：是否属于对应类别。
  说    明：清除和自然衰减不调用减益抵消逻辑。
 ***************************************************************************/
bool SignedStat(StatusTypeId type) {
  return type == kStrengthStatus || type == kDexterityStatus ||
         type == kTemporaryStrengthStatus || type == kTemporaryDexterityStatus;
}

bool IsDebuff(StatusTypeId type, std::int32_t stacks) {
  return (SignedStat(type) && stacks < 0) ||
         (stacks > 0 && (type == kPoisonStatus || type == kRendStatus ||
                         type == kPetrifyStatus || Timed(type)));
}

bool NegatedByGiantSleep(StatusTypeId type, std::int32_t stacks) {
  return IsDebuff(type, stacks) || (stacks > 0 && (type == kShatterStatus || type == kRandomAimStatus));
}

bool Valid(const std::vector<StatusEffect>& records) {
  for (auto it = records.begin(); it != records.end(); ++it) {
    if (!StatusSystem::CanApply(it->type, it->stacks) || it->stacks == 0 ||
        it->remainingTurns != Duration(it->type, it->stacks)) {
      return false;
    }
    if (std::any_of(records.begin(), it,
                    [&](const auto& entry) { return entry.type == it->type; })) {
      return false;
    }
  }
  return true;
}

}  // namespace

/***************************************************************************
  函数名称：StatusSystem::IsSupported
  功    能：判断基础状态 ID 是否已注册。
  输入参数：type：状态。
  返 回 值：支持则 true。
  说    明：未来可以扩展状态规则注册表。
 ***************************************************************************/
bool StatusSystem::IsSupported(StatusTypeId type) {
  return type == kPoisonStatus || type == kStrengthStatus ||
         type == kWeakStatus || type == kVulnerableStatus ||
         type == kDexterityStatus || type == kFrailStatus ||
         type == kArtifactStatus || type == kTemporaryStrengthStatus ||
         type == kTemporaryDexterityStatus || type == kFocusStatus || type == kRendStatus ||
         type == kPlatingStatus || type == kPetrifyStatus ||
         type == kFanStatus || type == kRandomAimStatus ||
         kHearingStatus == type || kIntangibleStatus == type || kCardIntangibleStatus == type || kReplayStrikeStatus == type ||
         type == kRegenerationStatus || type == kBarricadeStatus || type == kCrownStatus ||
         type == kRageStatus || type == kStaggeredStatus || type == kSleepingStatus ||
         type == kDormantStatus || type == kMetallicizeStatus || type == kShatterStatus || type == kRitualStatus;
}

/***************************************************************************
  函数名称：StatusSystem::CanApply
  功    能：供装配、敌人计划及实际状态写入共同检查。
  输入参数：type、stacks。
  返 回 值：合法为 true。
  说    明：有符号属性以外的状态拒绝负层。
 ***************************************************************************/
bool StatusSystem::CanApply(StatusTypeId type, std::int32_t stacks) {
  return IsSupported(type) && (stacks >= 0 || SignedStat(type));
}

/***************************************************************************
  函数名称：StatusSystem::IsAlive
  功    能：查找唯一实体的实时存活标志。
  输入参数：state：战斗；target：实体。
  返 回 值：存活标志或 nullopt。
  说    明：正常死亡与未知、重复实体 ID 分开处理。
 ***************************************************************************/
std::optional<bool> StatusSystem::IsAlive(const BattleState& state,
                                          EntityId target) {
  const auto found = Find(state, target);
  if (!found.records) {
    return std::nullopt;
  }
  return found.alive;
}

/***************************************************************************
  函数名称：StatusSystem::Stacks
  功    能：查询实时层数。
  输入参数：state：战斗；target：目标；type：类型。
  返 回 值：层数或 nullopt。
  说    明：死亡者不参加后续状态结算。
 ***************************************************************************/
std::optional<std::int32_t> StatusSystem::Stacks(
    const BattleState& state, EntityId target, StatusTypeId type) {
  const auto found = Find(state, target);
  if (!found.records || !IsSupported(type)) {
    return std::nullopt;
  }
  if (!found.alive) {
    return 0;
  }
  if (!Valid(*found.records)) {
    return std::nullopt;
  }
  for (const auto& entry : *found.records) {
    if (entry.type == type) {
      return entry.stacks;
    }
  }
  return 0;
}

/***************************************************************************
  函数名称：StatusSystem::Apply
  功    能：叠加一项状态。
  输入参数：state：战斗；source：来源；target：目标；type：类型；stacks：新增层数。
  返 回 值：变更、跳过或故障。
  说    明：零层不创建记录；溢出前停止；保存最近的施加来源。
 ***************************************************************************/
StatusResult StatusSystem::Apply(BattleState& state,
                                 std::optional<EntityId> source,
                                 EntityId target, StatusTypeId type,
                                 std::int32_t stacks, bool* debuffApplied) {
  if (debuffApplied) *debuffApplied = false;
  auto found = Find(state, target);
  if (!found.records || !CanApply(type, stacks)) {
    return StatusResult::Fault;
  }
  if (!found.alive) {
    return StatusResult::Skipped;
  }
  auto& records = *found.records;
  if (!Valid(records)) {
    return StatusResult::Fault;
  }
  if (stacks == 0) {
    return StatusResult::Skipped;
  }
  const auto* enemy = state.findEnemy(target);
  if (enemy && enemy->mechanic == BossMechanic::Giant && NegatedByGiantSleep(type, stacks) &&
      std::any_of(records.begin(), records.end(), [](const auto& entry) {
        return entry.type == kSleepingStatus;
      })) return StatusResult::Skipped;

  // 一次减益施加只消耗一层人工制品；不施加部分层数。
  const bool debuff = IsDebuff(type, stacks);
  if (debuff) {
    const auto artifact = std::find_if(records.begin(), records.end(),
        [](const auto& entry) { return entry.type == kArtifactStatus; });
    if (artifact != records.end()) {
      const auto remaining = --artifact->stacks;
      if (remaining == 0) records.erase(artifact);
      state.events.Record(StatusChangedEvent{target, kArtifactStatus, remaining});
      return StatusResult::Changed;
    }
  }
  for (auto it = records.begin(); it != records.end(); ++it) {
    if (it->type != type) continue;
    const auto next = static_cast<std::int64_t>(it->stacks) + stacks;
    if (next > std::numeric_limits<std::int32_t>::max() ||
        next < std::numeric_limits<std::int32_t>::min()) {
      return StatusResult::Fault;
    }
    const auto value = static_cast<std::int32_t>(next);
    if (value == 0) {
      records.erase(it);
    } else {
      it->stacks = value;
      it->remainingTurns = Duration(type, value);
      it->source = source;
    }
    state.events.Record(StatusChangedEvent{target, type, value});
    if (debuffApplied) *debuffApplied = debuff;
    return StatusResult::Changed;
  }
  records.push_back({type, stacks, Duration(type, stacks), source});
  state.events.Record(StatusChangedEvent{target, type, stacks});
  if (debuffApplied) *debuffApplied = debuff;
  return StatusResult::Changed;
}

bool StatusSystem::ClearDebuffsForGiantSleep(BattleState& state, EntityId target) {
  auto found = Find(state, target);
  if (!found.records || !found.alive || !Valid(*found.records)) return false;
  auto& records = *found.records;
  for (auto it = records.begin(); it != records.end();) {
    if (NegatedByGiantSleep(it->type, it->stacks)) {
      state.events.Record(StatusChangedEvent{target, it->type, 0});
      it = records.erase(it);
    } else {
      ++it;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：StatusSystem::Decay
  功    能：减少一层并删除零层状态。
  输入参数：state：战斗；target：实体；type：状态。
  返 回 值：StatusResult。
  说    明：先查询和验证，再找到对应记录修改。
 ***************************************************************************/
StatusResult StatusSystem::Decay(BattleState& state, EntityId target,
                                 StatusTypeId type) {
  return Remove(state, target, type, 1);
}

/***************************************************************************
  函数名称：StatusSystem::Remove
  功    能：按绝对值减少状态或清除整个记录。
  输入参数：state、target、type、count（空值全部）。
  返 回 值：变更、跳过或故障。
  说    明：对 INT32_MIN 使用 64 位中间值；不经过减益抵消。
 ***************************************************************************/
StatusResult StatusSystem::Remove(BattleState& state, EntityId target,
                                  StatusTypeId type,
                                  std::optional<std::uint32_t> count) {
  auto found = Find(state, target);
  if (!found.records || !IsSupported(type)) return StatusResult::Fault;
  if (!found.alive) return StatusResult::Skipped;
  auto& records = *found.records;
  if (!Valid(records)) return StatusResult::Fault;
  for (auto it = records.begin(); it != records.end(); ++it) {
    if (it->type != type) continue;
    const std::int64_t value = it->stacks;
    const std::int64_t magnitude = value < 0 ? -value : value;
    const std::int64_t removed = count
        ? std::min<std::int64_t>(magnitude, *count) : magnitude;
    if (removed == 0) return StatusResult::Skipped;
    const auto remaining = static_cast<std::int32_t>(
        value < 0 ? value + removed : value - removed);
    if (remaining == 0) {
      records.erase(it);
    } else {
      it->stacks = remaining;
      it->remainingTurns = Duration(type, remaining);
    }
    state.events.Record(StatusChangedEvent{target, type, remaining});
    return StatusResult::Changed;
  }
  return StatusResult::Skipped;
}

/***************************************************************************
  函数名称：StatusSystem::AttackAmount
  功    能：按攻击者和受击者实时状态计算普通攻击。
  输入参数：state：战斗；actor：来源；target：目标；base：原伤害。
  返 回 值：非负 int32_t 或 nullopt。
  说    明：仅普通 Attack 使用；中毒与 HP 消耗直接走旧伤害链。
 ***************************************************************************/
std::optional<std::int32_t> StatusSystem::AttackAmount(
    const BattleState& state, EntityId actor, EntityId target,
    std::int32_t base, int focus_multiplier) {
  const auto strength = Stacks(state, actor, kStrengthStatus);
  const auto weak = Stacks(state, actor, kWeakStatus);
  const auto vulnerable = Stacks(state, target, kVulnerableStatus);
  const auto temporary = Stacks(state, actor, kTemporaryStrengthStatus);
  const auto focus = Stacks(state, actor, kFocusStatus);
  const auto rend = Stacks(state, target, kRendStatus);
  if (base < 0 || focus_multiplier < 1 || focus_multiplier > 4 || !strength || !weak || !vulnerable || !temporary || !focus || !rend) {
    return std::nullopt;
  }
  std::int64_t numerator = std::max<std::int64_t>(0,
      static_cast<std::int64_t>(base) + *strength + *temporary +
      static_cast<std::int64_t>(*focus) * focus_multiplier * (*rend > 0 ? 2 : 1));
  std::int64_t denominator = 1;
  const auto round = state.stamp.round;
  const PlayerState* attacker = nullptr;
  const PlayerState* defender = nullptr;
  for (const auto& player : state.players) {
    if (player.entity == actor) attacker = &player;
    if (player.entity == target) defender = &player;
  }
  if (attacker && round && attacker->attackBoostRound == round) numerator *= 2;
  if (*weak > 0) {
    numerator *= 3;
    denominator *= 4;
  }

  // 夹击、残酷只作用于玩家攻击敌人；巨像、肉盾只修正相反方向的攻击。
  std::int64_t vulnerablePercent = 150;
  if (attacker && !defender) {
    if (attacker->crueltyPercent < 0) return std::nullopt;
    vulnerablePercent += attacker->crueltyPercent;
    if (attacker->weakTargetAttackBonus > 0) {
      const auto target_weak = Stacks(state, target, kWeakStatus);
      if (!target_weak) return std::nullopt;
      if (*target_weak > 0) {
        const auto multiplier = 100LL + attacker->weakTargetAttackBonus;
        if (numerator > std::numeric_limits<std::int64_t>::max() / multiplier) return std::nullopt;
        numerator *= multiplier;
        denominator *= 100;
      }
    }
    for (const auto& ally : state.players) {
      if (!ally.isAlive() || ally.entity == actor) continue;
      const auto& marked = ally.flankedEnemies;
      if (std::find(marked.begin(), marked.end(), target) != marked.end()) {
        numerator *= 2;
        break;
      }
    }
  } else if (defender && !attacker) {
    if (round && defender->colossusRound == round) {
      const auto exposed = Stacks(state, actor, kVulnerableStatus);
      if (!exposed) return std::nullopt;
      if (*exposed > 0) denominator *= 2;
    }
    if (defender->bodyguard && defender->isAlive()) {
      numerator *= 3;
      denominator *= 2;
    }
    if (std::any_of(state.players.begin(), state.players.end(), [&](const auto& ally) {
          return ally.entity != target && ally.isAlive() && ally.bodyguard;
        })) denominator *= 2;
  }
  // 巨人的惊醒只是空过；只有米诺陶洛斯冲撞后的僵直会放大攻击。
  if (!defender) {
    const auto* enemy = state.findEnemy(target);
    if (enemy && enemy->mechanic == BossMechanic::Minotaur) {
      const auto staggered = Stacks(state, target, kStaggeredStatus);
      if (!staggered) return std::nullopt;
      if (*staggered > 0) {
        numerator *= 3;
        denominator *= 2;
      }
    }
  }
  // 固定倍率及属性加值在双人上限内均适合 int64_t。残酷可叠加，乘前单独检查；
  // 所有乘区合并后才做唯一一次除法，不能在虚弱、易伤或减伤之间取整。
  if (*vulnerable > 0) {
    if (numerator > std::numeric_limits<std::int64_t>::max() / vulnerablePercent)
      return std::nullopt;
    numerator *= vulnerablePercent;
    denominator *= 100;
  }
  const auto shatter = Stacks(state, target, kShatterStatus);
  if (!shatter) return std::nullopt;
  if (*shatter > 0) {
    const auto factor = static_cast<std::int64_t>(*shatter) + 2;
    if (numerator > std::numeric_limits<std::int64_t>::max() / factor) return std::nullopt;
    numerator *= factor;
    denominator *= 2;
  }
  const auto damage = numerator / denominator;
  if (damage > std::numeric_limits<std::int32_t>::max()) {
    return std::nullopt;
  }
  return static_cast<std::int32_t>(damage);
}

}  // namespace cts::battle
