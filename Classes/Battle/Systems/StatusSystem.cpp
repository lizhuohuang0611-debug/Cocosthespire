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
  return type == kWeakStatus || type == kVulnerableStatus;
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
bool Valid(const std::vector<StatusEffect>& records) {
  for (auto it = records.begin(); it != records.end(); ++it) {
    if (!StatusSystem::IsSupported(it->type) || it->stacks <= 0 ||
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
         type == kWeakStatus || type == kVulnerableStatus;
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
                                 std::int32_t stacks) {
  auto found = Find(state, target);
  if (!found.records || !IsSupported(type) || stacks < 0) {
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
  for (auto& entry : records) {
    if (entry.type == type) {
      if (stacks > std::numeric_limits<std::int32_t>::max() - entry.stacks) {
        return StatusResult::Fault;
      }
      entry.stacks += stacks;
      entry.remainingTurns = Duration(type, entry.stacks);
      entry.source = source;
      state.events.Record(StatusChangedEvent{target, type, entry.stacks});
      return StatusResult::Changed;
    }
  }
  records.push_back({type, stacks, Duration(type, stacks), source});
  state.events.Record(StatusChangedEvent{target, type, stacks});
  return StatusResult::Changed;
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
  auto found = Find(state, target);
  if (!found.records || !IsSupported(type)) {
    return StatusResult::Fault;
  }
  if (!found.alive) {
    return StatusResult::Skipped;
  }
  auto& records = *found.records;
  if (!Valid(records)) {
    return StatusResult::Fault;
  }
  for (auto it = records.begin(); it != records.end(); ++it) {
    if (it->type == type) {
      const auto remaining = --it->stacks;
      if (remaining == 0) {
        records.erase(it);
      } else {
        it->remainingTurns = Duration(type, remaining);
      }
      state.events.Record(StatusChangedEvent{target, type, remaining});
      return StatusResult::Changed;
    }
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
    std::int32_t base) {
  const auto strength = Stacks(state, actor, kStrengthStatus);
  const auto weak = Stacks(state, actor, kWeakStatus);
  const auto vulnerable = Stacks(state, target, kVulnerableStatus);
  if (base < 0 || !strength || !weak || !vulnerable) {
    return std::nullopt;
  }
  std::int64_t numerator = static_cast<std::int64_t>(base) + *strength;
  std::int64_t denominator = 1;
  if (*weak > 0) {
    numerator *= 3;
    denominator *= 4;
  }
  if (*vulnerable > 0) {
    numerator *= 3;
    denominator *= 2;
  }
  const auto damage = numerator / denominator;
  if (damage > std::numeric_limits<std::int32_t>::max()) {
    return std::nullopt;
  }
  return static_cast<std::int32_t>(damage);
}

}  // namespace cts::battle
