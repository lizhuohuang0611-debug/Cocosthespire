/***************************************************************************
  文件名称：StatusSystem.cpp
  功    能：实现维护状态层数、持续时间及攻击修正。
  调用关系：StatusSystem的行为调用者读取或修改真实实体状态。
  说    明：不自行创建伤害行为；整数运算使用int64_t中间值。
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
  输入参数：state：可读或可写状态；target：实体ID。
  返 回 值：记录地址和存活标志，未知或重复ID时为空。
  说    明：模板从state的const属性自动推导记录类型。
 ***************************************************************************/
template <typename State>
auto Find(State& state, EntityId target) {
  /***************************************************************************
    类型名称：Records
    功    能：为记录定义类型别名。
    说    明：对应 std::remove_reference_t<decltype((state.players.front().statuses))>，
              用于战斗规则中的记录。
   ***************************************************************************/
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
  输入参数：type：状态ID。
  返 回 值：虚弱、易伤为true。
  说    明：中毒层数表示伤害而非普通持续回合；力量持续至战斗结束。
 ***************************************************************************/
bool Timed(StatusTypeId type) {
  return type == kWeakStatus || type == kVulnerableStatus ||
         type == kFrailStatus;
}

/***************************************************************************
  函数名称：Duration
  功    能：生成与状态层数一致的可选持续时间。
  输入参数：type：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：可选回合数。
  说    明：只给两种持续型状态填写remainingTurns。
 ***************************************************************************/
std::optional<std::uint32_t> Duration(StatusTypeId type, std::int32_t stacks) {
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
  函数名称：SignedStat
  功    能：有符号属性。
  输入参数：type：状态类型编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的维护状态层数、持续时间及攻击修正。
 ***************************************************************************/
bool SignedStat(StatusTypeId type) {
  return type == kStrengthStatus || type == kDexterityStatus ||
         type == kTemporaryStrengthStatus || type == kTemporaryDexterityStatus;
}

/***************************************************************************
  函数名称：IsDebuff
  功    能：判断是否负面状态。
  输入参数：type：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 SignedStat、Timed。
 ***************************************************************************/
bool IsDebuff(StatusTypeId type, std::int32_t stacks) {
  return (SignedStat(type) && stacks < 0) ||
         (stacks > 0 && (type == kPoisonStatus || type == kRendStatus ||
                         type == kPetrifyStatus || Timed(type)));
}

// 巨龙净化与人工制品分开处理。怪物固有机制施加的特殊负面状态可以不消耗人工制品。
/***************************************************************************
  函数名称：DragonDebuff
  功    能：巨龙负面状态。
  输入参数：type：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsDebuff。
 ***************************************************************************/
bool DragonDebuff(StatusTypeId type, std::int32_t stacks) {
  return IsDebuff(type, stacks) ||
         (stacks > 0 && (type == kRandomAimStatus || type == kShatterStatus ||
                         type == kStaggeredStatus));
}

/***************************************************************************
  函数名称：Valid
  功    能：检查是否合法。
  输入参数：records：记录。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 StatusSystem::CanApply、Duration。
 ***************************************************************************/
bool Valid(const StatusEffects& records) {
  for (auto it = records.begin(); it != records.end(); ++it) {
    if (!StatusSystem::CanApply(it->type, it->stacks) || it->stacks == 0 ||
        it->remainingTurns != Duration(it->type, it->stacks)) {
      return false;
    }
    if (std::any_of(records.begin(), it, [&](const auto& entry) {
          return entry.type == it->type;
        })) {
      return false;
    }
  }
  return true;
}

// 每类力量按来源分别累计。即使总层数为零，不同来源的记录也各自保留。
// 新记录追加到末尾。部分移除时按创建顺序消耗同号记录，完全清除时移除该类型的全部记录。
/***************************************************************************
  函数名称：AddStrength
  功    能：添加力量。
  输入参数：ledger：台账；source：操作来源；stacks：本次涉及的状态层数；splitSigns：是否标志参数。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool AddStrength(std::vector<StatusContribution>& ledger,
                 std::optional<EntityId> source, std::int32_t stacks,
                 bool splitSigns) {
  const auto it =
      std::find_if(ledger.begin(), ledger.end(), [&](const auto& e) {
        return e.source == source &&
               (!splitSigns || (e.stacks < 0) == (stacks < 0));
      });
  if (it == ledger.end()) {
    ledger.push_back({source, stacks});
    return true;
  }
  if ((stacks > 0 &&
       it->stacks > std::numeric_limits<std::int64_t>::max() - stacks) ||
      (stacks < 0 &&
       it->stacks < std::numeric_limits<std::int64_t>::min() - stacks)) {
    return false;
  }
  it->stacks += stacks;
  if (it->stacks == 0) ledger.erase(it);
  return true;
}

/***************************************************************************
  函数名称：RemoveContributions
  功    能：移除贡献。
  输入参数：ledger：台账；removed：64 位有符号整数参数；from_negative：是否来源negative。
  返 回 值：无。
  说    明：用于战斗规则中的维护状态层数、持续时间及攻击修正。
 ***************************************************************************/
void RemoveContributions(std::vector<StatusContribution>& ledger,
                         std::int64_t removed, bool from_negative) {
  for (auto it = ledger.begin(); it != ledger.end() && removed > 0;) {
    if ((it->stacks < 0) != from_negative) {
      ++it;
      continue;
    }
    if (from_negative) {
      const auto take = std::min(removed, -std::max(it->stacks, -removed));
      it->stacks += take;
      removed -= take;
    } else {
      const auto take = std::min(removed, it->stacks);
      it->stacks -= take;
      removed -= take;
    }
    if (it->stacks == 0)
      it = ledger.erase(it);
    else
      ++it;
  }
}

}  // namespace

/***************************************************************************
  函数名称：StatusSystem::IsSupported
  功    能：判断基础状态ID是否已注册。
  输入参数：type：状态类型编号。
  返 回 值：支持则true。
  说    明：由 StatusSystem 提供，使用当前实例的状态。
 ***************************************************************************/
bool StatusSystem::IsSupported(StatusTypeId type) {
  return type == kPoisonStatus || type == kStrengthStatus ||
         type == kWeakStatus || type == kVulnerableStatus ||
         type == kDexterityStatus || type == kFrailStatus ||
         type == kArtifactStatus || type == kTemporaryStrengthStatus ||
         type == kTemporaryDexterityStatus || type == kFocusStatus ||
         type == kRendStatus || type == kPlatingStatus ||
         type == kPetrifyStatus || type == kFanStatus ||
         type == kRandomAimStatus || kHearingStatus == type ||
         kIntangibleStatus == type || kCardIntangibleStatus == type ||
         kReplayStrikeStatus == type || type == kRegenerationStatus ||
         type == kBarricadeStatus || type == kCrownStatus ||
         type == kRageStatus || type == kStaggeredStatus ||
         type == kSleepingStatus || type == kDormantStatus ||
         type == kMetallicizeStatus || type == kShatterStatus ||
         type == kRitualStatus;
}

/***************************************************************************
  函数名称：StatusSystem::CanApply
  功    能：供装配、敌人计划及实际状态写入共同检查。
  输入参数：type：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：合法为true。
  说    明：有符号属性以外的状态拒绝负层。
 ***************************************************************************/
bool StatusSystem::CanApply(StatusTypeId type, std::int32_t stacks) {
  return IsSupported(type) && (stacks >= 0 || SignedStat(type));
}

/***************************************************************************
  函数名称：StatusSystem::IsAlive
  功    能：查找唯一实体的实时存活标志。
  输入参数：state：战斗状态；target：实体编号。
  返 回 值：存活标志或nullopt。
  说    明：正常死亡与未知、重复实体ID分开处理。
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
  功    能：查询指定状态的层数。
  输入参数：state：战斗状态；target：实体编号；type：状态类型编号。
  返 回 值：该状态的层数。
  说    明：死亡者不参加后续状态结算。
 ***************************************************************************/
std::optional<std::int32_t> StatusSystem::Stacks(const BattleState& state,
                                                 EntityId target,
                                                 StatusTypeId type) {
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
  函数名称：StatusSystem::EffectiveStacks
  功    能：取得生效层数。
  输入参数：state：战斗状态；target：实体编号；type：状态类型编号。
  返 回 值：32 位有符号整数，未取得结果时为空。
  说    明：处理过程中调用 Stacks、SignedStat、SuppressedBySleep。
 ***************************************************************************/
std::optional<std::int32_t> StatusSystem::EffectiveStacks(
    const BattleState& state, EntityId target, StatusTypeId type) {
  const auto stacks = Stacks(state, target, type);
  if (!stacks || (!SignedStat(type) && !SuppressedBySleep(type, *stacks)))
    return stacks;
  const auto found = Find(state, target);
  if (!found.alive || !std::any_of(found.records->begin(), found.records->end(),
                                   [](const auto& entry) {
                                     return IsSleepStatus(entry.type) &&
                                            entry.stacks > 0;
                                   }))
    return stacks;
  if (!SignedStat(type)) return 0;

  // 正向增益留效；例如 +4 力量与 -2 力量同时存在时，沉睡期间有效值为 +4。
  const auto& statuses = *found.records;
  const auto& ledger =
      type == kStrengthStatus            ? statuses.strength_
      : type == kTemporaryStrengthStatus ? statuses.temporaryStrength_
      : type == kDexterityStatus         ? statuses.dexterity_
                                         : statuses.temporaryDexterity_;
  std::int32_t positive = 0;
  for (const auto& part : ledger) {
    if (part.stacks <= 0) continue;
    if (part.stacks > std::numeric_limits<std::int32_t>::max() - positive)
      return std::nullopt;
    positive += static_cast<std::int32_t>(part.stacks);
  }
  return positive;
}

/***************************************************************************
  函数名称：StatusSystem::Apply
  功    能：叠加一项状态。
  输入参数：state：战斗状态，通过引用传入；source：操作来源；target：实体编号；type：状态类型编号；
            stacks：新增层数；debuffApplied：是否负面状态已应用。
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
  auto& statuses = *found.records;
  if (!Valid(statuses)) {
    return StatusResult::Fault;
  }
  auto& records = statuses.records_;
  if (stacks == 0) {
    return StatusResult::Skipped;
  }
  // 一次减益施加只消耗一层人工制品；不施加部分层数。
  const bool debuff = IsDebuff(type, stacks);
  if (const auto* enemy = state.findEnemy(target);
      enemy && enemy->dragonTransitionGuard && source != target &&
      DragonDebuff(type, stacks)) {
    return StatusResult::Skipped;
  }
  if (debuff) {
    const auto artifact = std::find_if(
        records.begin(), records.end(),
        [](const auto& entry) { return entry.type == kArtifactStatus; });
    if (artifact != records.end()) {
      const auto remaining = --artifact->stacks;
      if (remaining == 0) records.erase(artifact);
      state.events.Record(
          StatusChangedEvent{target, kArtifactStatus, remaining});
      return StatusResult::Changed;
    }
  }
  const auto it =
      std::find_if(records.begin(), records.end(),
                   [type](const auto& e) { return e.type == type; });
  const auto next =
      static_cast<std::int64_t>(it == records.end() ? 0 : it->stacks) + stacks;
  if (next > std::numeric_limits<std::int32_t>::max() ||
      next < std::numeric_limits<std::int32_t>::min()) {
    return StatusResult::Fault;
  }
  if (SignedStat(type) || type == kWeakStatus) {
    // 来源编号无法识别时，后续出现同号实体也不能追溯归因。
    const auto known =
        source && Find(state, *source).records ? source : std::nullopt;
    if (type == kWeakStatus) {
      auto& layers = statuses.weakLayers_;
      if (!layers.empty() && layers.back().source == known)
        layers.back().stacks += stacks;
      else
        layers.push_back({known, stacks});
    } else {
      auto& ledger = type == kStrengthStatus ? statuses.strength_
                     : type == kTemporaryStrengthStatus
                         ? statuses.temporaryStrength_
                     : type == kDexterityStatus ? statuses.dexterity_
                                                : statuses.temporaryDexterity_;
      const auto* enemy = state.findEnemy(target);
      if (!AddStrength(ledger, known, stacks,
                       enemy && enemy->mechanic == BossMechanic::Dragon))
        return StatusResult::Fault;
    }
  }
  const auto value = static_cast<std::int32_t>(next);
  if (it == records.end()) {
    records.push_back({type, value, Duration(type, value), source});
  } else if (value == 0) {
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

/***************************************************************************
  函数名称：StatusSystem::Decay
  功    能：减少一层并删除零层状态。
  输入参数：state：战斗状态，通过引用传入；target：实体编号；type：状态类型编号。
  返 回 值：状态结果。
  说    明：先查询和验证，再找到对应记录修改。
 ***************************************************************************/
StatusResult StatusSystem::Decay(BattleState& state, EntityId target,
                                 StatusTypeId type) {
  return Remove(state, target, type, 1);
}

/***************************************************************************
  函数名称：StatusSystem::Remove
  功    能：按绝对值减少状态或清除整个记录。
  输入参数：state：战斗状态，通过引用传入；target：实体编号；type：状态类型编号；count：本次处理的数量。
  返 回 值：变更、跳过或故障。
  说    明：对INT32_MIN使用64位中间值；不经过减益抵消。
 ***************************************************************************/
StatusResult StatusSystem::Remove(BattleState& state, EntityId target,
                                  StatusTypeId type,
                                  std::optional<std::uint32_t> count) {
  auto found = Find(state, target);
  if (!found.records || !IsSupported(type)) return StatusResult::Fault;
  if (!found.alive) return StatusResult::Skipped;
  auto& statuses = *found.records;
  if (!Valid(statuses)) return StatusResult::Fault;
  auto& records = statuses.records_;
  auto* contributions =
      type == kStrengthStatus             ? &statuses.strength_
      : type == kTemporaryStrengthStatus  ? &statuses.temporaryStrength_
      : type == kDexterityStatus          ? &statuses.dexterity_
      : type == kTemporaryDexterityStatus ? &statuses.temporaryDexterity_
      : type == kWeakStatus               ? &statuses.weakLayers_
                                          : nullptr;
  for (auto it = records.begin(); it != records.end(); ++it) {
    if (it->type != type) continue;
    const std::int64_t value = it->stacks;
    const std::int64_t magnitude = value < 0 ? -value : value;
    const std::int64_t removed =
        count ? std::min<std::int64_t>(magnitude, *count) : magnitude;
    if (removed == 0) return StatusResult::Skipped;
    const auto remaining = static_cast<std::int32_t>(
        value < 0 ? value + removed : value - removed);
    if (remaining == 0) {
      if (contributions) contributions->clear();
      records.erase(it);
    } else {
      if (contributions)
        RemoveContributions(*contributions, removed, value < 0);
      it->stacks = remaining;
      it->remainingTurns = Duration(type, remaining);
    }
    state.events.Record(StatusChangedEvent{target, type, remaining});
    return StatusResult::Changed;
  }
  // 到期或主动清除时，也要删除相互抵消的修正。
  if (!count && contributions) contributions->clear();
  return StatusResult::Skipped;
}

/***************************************************************************
  函数名称：StatusSystem::CleanseDragon
  功    能：取得净化巨龙。
  输入参数：state：战斗状态，通过引用传入；target：实体编号。
  返 回 值：状态结果。
  说    明：处理过程中调用 Find、Valid、DragonDebuff。
 ***************************************************************************/
StatusResult StatusSystem::CleanseDragon(BattleState& state, EntityId target) {
  auto found = Find(state, target);
  if (!found.records || !found.alive || !Valid(*found.records))
    return StatusResult::Fault;
  auto& statuses = *found.records;
  auto& records = statuses.records_;
  std::vector<StatusTypeId> debuffs;
  for (const auto& record : records) {
    if (DragonDebuff(record.type, record.stacks) && !SignedStat(record.type))
      debuffs.push_back(record.type);
  }
  bool changed = false;
  for (const auto type : debuffs) {
    if (Remove(state, target, type, std::nullopt) == StatusResult::Fault)
      return StatusResult::Fault;
    changed = true;
  }
  // 正值或零值可能掩盖负面来源。净化只移除负面贡献，保留增益。
  const auto cleanseStat = [&](StatusTypeId type,
                               std::vector<StatusContribution>& ledger) {
    const auto negative =
        std::remove_if(ledger.begin(), ledger.end(),
                       [](const auto& part) { return part.stacks < 0; });
    if (negative == ledger.end()) return true;
    ledger.erase(negative, ledger.end());
    std::int32_t remaining = 0;
    for (const auto& part : ledger) {
      if (part.stacks > std::numeric_limits<std::int32_t>::max() - remaining)
        return false;
      remaining += static_cast<std::int32_t>(part.stacks);
    }
    const auto record =
        std::find_if(records.begin(), records.end(),
                     [type](const auto& entry) { return entry.type == type; });
    if (record != records.end()) records.erase(record);
    if (remaining > 0)
      records.push_back({type, remaining, std::nullopt, ledger.back().source});
    state.events.Record(StatusChangedEvent{target, type, remaining});
    changed = true;
    return true;
  };
  if (!cleanseStat(kStrengthStatus, statuses.strength_) ||
      !cleanseStat(kTemporaryStrengthStatus, statuses.temporaryStrength_) ||
      !cleanseStat(kDexterityStatus, statuses.dexterity_) ||
      !cleanseStat(kTemporaryDexterityStatus, statuses.temporaryDexterity_))
    return StatusResult::Fault;
  return changed ? StatusResult::Changed : StatusResult::Skipped;
}

namespace {

/***************************************************************************
  类型名称：AttackExclusions
  功    能：保存攻击排除项相关的力量、临时、虚弱。
  说    明：包含 strength、temporary、weak 字段。
 ***************************************************************************/
struct AttackExclusions {
  std::int64_t strength = 0;
  std::int64_t temporary = 0;
  bool weak = false;
};

/***************************************************************************
  函数名称：ComputeAttackAmount
  功    能：计算攻击数值。
  输入参数：state：战斗状态；actor：发起效果的实体编号；target：实体编号；base：修正前的基础值；
            focus_multiplier：专注的修正倍率；exclude：攻击排除项参数，默认为 {}。
  返 回 值：32 位有符号整数，未取得结果时为空。
  说    明：处理过程中调用 StatusSystem::EffectiveStacks、StatusSystem::Stacks、multiply。
 ***************************************************************************/
std::optional<std::int32_t> ComputeAttackAmount(const BattleState& state,
                                                EntityId actor, EntityId target,
                                                std::int32_t base,
                                                int focus_multiplier,
                                                AttackExclusions exclude = {}) {
  const auto strength =
      StatusSystem::EffectiveStacks(state, actor, kStrengthStatus);
  const auto weak = StatusSystem::EffectiveStacks(state, actor, kWeakStatus);
  const auto vulnerable =
      StatusSystem::EffectiveStacks(state, target, kVulnerableStatus);
  const auto temporary =
      StatusSystem::EffectiveStacks(state, actor, kTemporaryStrengthStatus);
  const auto focus = StatusSystem::Stacks(state, actor, kFocusStatus);
  const auto rend = StatusSystem::EffectiveStacks(state, target, kRendStatus);
  if (base < 0 || focus_multiplier < 1 || focus_multiplier > 4 || !strength ||
      !weak || !vulnerable || !temporary || !focus || !rend) {
    return std::nullopt;
  }
  std::int64_t numerator = static_cast<std::int64_t>(base) + *strength +
                           *temporary +
                           static_cast<std::int64_t>(*focus) *
                               focus_multiplier * (*rend > 0 ? 2 : 1);
  // 排除的非零项同号。移除正修正导致下溢时取零，移除负修正导致上溢时判为无效。
  for (const auto removed : {exclude.strength, exclude.temporary}) {
    if (removed < 0 &&
        numerator > std::numeric_limits<std::int64_t>::max() + removed)
      return std::nullopt;
    if (removed > 0 &&
        numerator < std::numeric_limits<std::int64_t>::min() + removed) {
      numerator = 0;
      break;
    }
    numerator -= removed;
  }
  numerator = std::max<std::int64_t>(0, numerator);
  const auto multiply = [&numerator](std::int64_t factor) {
    if (numerator > std::numeric_limits<std::int64_t>::max() / factor)
      return false;
    numerator *= factor;
    return true;
  };
  std::int64_t denominator = 1;
  const auto round = state.stamp.round;
  const PlayerState* attacker = nullptr;
  const PlayerState* defender = nullptr;
  for (const auto& player : state.players) {
    if (player.entity == actor) attacker = &player;
    if (player.entity == target) defender = &player;
  }
  if (attacker && round && attacker->attackBoostRound == round && !multiply(2))
    return std::nullopt;
  if (!exclude.weak && *weak > 0) {
    if (!multiply(3)) return std::nullopt;
    denominator *= 4;
  }

  // 夹击、残酷只作用于玩家攻击敌人；巨像、肉盾只修正相反方向的攻击。
  std::int64_t vulnerablePercent = 150;
  if (attacker && !defender) {
    if (attacker->crueltyPercent < 0) return std::nullopt;
    vulnerablePercent += attacker->crueltyPercent;
    if (attacker->weakTargetAttackBonus > 0) {
      const auto target_weak =
          StatusSystem::EffectiveStacks(state, target, kWeakStatus);
      if (!target_weak) return std::nullopt;
      if (*target_weak > 0) {
        const auto multiplier = 100LL + attacker->weakTargetAttackBonus;
        if (!multiply(multiplier)) return std::nullopt;
        denominator *= 100;
      }
    }
    for (const auto& ally : state.players) {
      if (!ally.isAlive() || ally.entity == actor) continue;
      const auto& marked = ally.flankedEnemies;
      if (std::find(marked.begin(), marked.end(), target) != marked.end()) {
        if (!multiply(2)) return std::nullopt;
        break;
      }
    }
  } else if (defender && !attacker) {
    if (round && defender->colossusRound == round) {
      const auto exposed =
          StatusSystem::EffectiveStacks(state, actor, kVulnerableStatus);
      if (!exposed) return std::nullopt;
      if (*exposed > 0) denominator *= 2;
    }
    if (defender->bodyguard && defender->isAlive()) {
      if (!multiply(3)) return std::nullopt;
      denominator *= 2;
    }
    if (std::any_of(
            state.players.begin(), state.players.end(), [&](const auto& ally) {
              return ally.entity != target && ally.isAlive() && ally.bodyguard;
            }))
      denominator *= 2;
  }
  // 巨人的惊醒只是空过；只有米诺陶洛斯冲撞后的僵直会放大攻击。
  if (!defender) {
    const auto* enemy = state.findEnemy(target);
    if (enemy && enemy->mechanic == BossMechanic::Minotaur) {
      const auto staggered =
          StatusSystem::EffectiveStacks(state, target, kStaggeredStatus);
      if (!staggered) return std::nullopt;
      if (*staggered > 0) {
        if (!multiply(3)) return std::nullopt;
        denominator *= 2;
      }
    }
  }
  // 所有乘区合并后才做唯一一次除法，不能在虚弱、易伤或减伤之间取整。
  if (*vulnerable > 0) {
    if (!multiply(vulnerablePercent)) return std::nullopt;
    denominator *= 100;
  }
  const auto shatter =
      StatusSystem::EffectiveStacks(state, target, kShatterStatus);
  if (!shatter) return std::nullopt;
  if (*shatter > 0) {
    const auto factor = static_cast<std::int64_t>(*shatter) + 2;
    if (!multiply(factor)) return std::nullopt;
    denominator *= 2;
  }
  const auto damage = numerator / denominator;
  if (damage > std::numeric_limits<std::int32_t>::max()) {
    return std::nullopt;
  }
  return static_cast<std::int32_t>(damage);
}

}  // namespace

/***************************************************************************
  函数名称：StatusSystem::AttackAmount
  功    能：取得攻击数值。
  输入参数：state：战斗状态；actor：发起效果的实体编号；target：实体编号；base：修正前的基础值；
            focus_multiplier：专注的修正倍率。
  返 回 值：32 位有符号整数，通过 optional 表示结果是否存在。
  说    明：处理过程中调用 ComputeAttackAmount。
 ***************************************************************************/
std::optional<std::int32_t> StatusSystem::AttackAmount(const BattleState& state,
                                                       EntityId actor,
                                                       EntityId target,
                                                       std::int32_t base,
                                                       int focus_multiplier) {
  return ComputeAttackAmount(state, actor, target, base, focus_multiplier);
}

/***************************************************************************
  函数名称：StatusSystem::TeammateAttackAid
  功    能：取得队友攻击支援。
  输入参数：state：战斗状态；actor：发起效果的实体编号；target：实体编号；base：修正前的基础值；
            focus_multiplier：专注的修正倍率。
  返 回 值：攻击支援，未取得结果时为空。
  说    明：处理过程中调用 Find、on_team、strength_from_teammate。
 ***************************************************************************/
std::optional<AttackAid> StatusSystem::TeammateAttackAid(
    const BattleState& state, EntityId actor, EntityId target,
    std::int32_t base, int focus_multiplier) {
  if (state.players.size() != 2) return std::nullopt;
  const auto& first = state.players[0];
  const auto& second = state.players[1];
  if (first.entity == second.entity || first.player == second.player)
    return std::nullopt;
  const auto actor_status = Find(state, actor);
  const auto target_status = Find(state, target);
  if (!actor_status.alive || !target_status.alive) return std::nullopt;

  const auto on_team = [&](EntityId id) {
    return id == first.entity || id == second.entity;
  };
  const bool outgoing = on_team(actor);
  if (outgoing == on_team(target)) return std::nullopt;
  const auto& teammate =
      (outgoing ? actor : target) == first.entity ? second : first;
  if (!Find(state, teammate.entity).records) return std::nullopt;

  const auto& statuses = *actor_status.records;
  const auto strength_from_teammate = [&](StatusTypeId type,
                                          const auto& ledger) -> std::int64_t {
    const auto it = std::find_if(
        ledger.begin(), ledger.end(),
        [&](const auto& entry) { return entry.source == teammate.entity; });
    if (it == ledger.end() || (outgoing ? it->stacks <= 0 : it->stacks >= 0))
      return 0;
    // 睡眠抑制按实际攻击的分类合计值判定，巨人忽略的负值不计入贡献。
    if (EffectiveStacks(state, actor, type) != Stacks(state, actor, type))
      return 0;
    return it->stacks;
  };
  const AttackExclusions exclude{
      strength_from_teammate(kStrengthStatus, statuses.strength_),
      strength_from_teammate(kTemporaryStrengthStatus,
                             statuses.temporaryStrength_),
      !outgoing && !statuses.weakLayers_.empty() &&
          statuses.weakLayers_.front().source == teammate.entity &&
          EffectiveStacks(state, actor, kWeakStatus).value_or(0) > 0};
  if (exclude.strength == 0 && exclude.temporary == 0 && !exclude.weak)
    return std::nullopt;

  const auto actual =
      AttackAmount(state, actor, target, base, focus_multiplier);
  const auto without = ComputeAttackAmount(state, actor, target, base,
                                           focus_multiplier, exclude);
  if (!actual || !without) return std::nullopt;
  if (outgoing && *actual > *without)
    return AttackAid{teammate.player, 0, *actual - *without};
  if (!outgoing && *without > *actual)
    return AttackAid{teammate.player, *without - *actual, 0};
  return std::nullopt;
}

}  // namespace cts::battle
