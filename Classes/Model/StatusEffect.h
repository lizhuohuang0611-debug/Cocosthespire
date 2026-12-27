/***************************************************************************
  文件名称：StatusEffect.h
  功    能：保存战斗实体的状态记录。
  调用关系：PlayerState、EnemyState 持有；StatusSystem 读写。
  说    明：ID 从公共 StatusIds.h 取得；模型不依赖 Cocos。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_MODEL_STATUSEFFECT_H_
#define COCOSTHESPIRE_CLASSES_MODEL_STATUSEFFECT_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "Core/Contracts/StatusIds.h"

namespace cts::battle {

/***************************************************************************
  类型名称：StatusEffect
  功    能：描述某个战斗实体当前的一项状态。
  说    明：同一类型至多一条；弱化和易伤的层数即持续回合数；来源记录最近一次施加者。
 ***************************************************************************/
struct StatusEffect {
  StatusTypeId type{};
  std::int32_t stacks = 0;
  std::optional<std::uint32_t> remainingTurns;
  std::optional<EntityId> source;  // Last application, not used for attribution.
};

struct StatusContribution {
  std::optional<EntityId> source;
  std::int64_t stacks = 0;
};

// The visible records only contain nonzero stacks. Signed modifiers from different
// sources can offset to zero without removing the contributions. Keep attribution
// beside the records so it follows copies, resets and staged swaps.
class StatusEffects {
 public:
  auto begin() const { return records_.begin(); }
  auto end() const { return records_.end(); }
  auto size() const { return records_.size(); }
  bool empty() const { return records_.empty(); }
  const StatusEffect& front() const { return records_.front(); }
  const StatusEffect& back() const { return records_.back(); }
  const StatusEffect& operator[](std::size_t i) const { return records_[i]; }

  void clear() {
    records_.clear();
    strength_.clear();
    temporaryStrength_.clear();
    dexterity_.clear();
    temporaryDexterity_.clear();
    weakLayers_.clear();
  }

  void swap(StatusEffects& other) {
    records_.swap(other.records_);
    strength_.swap(other.strength_);
    temporaryStrength_.swap(other.temporaryStrength_);
    dexterity_.swap(other.dexterity_);
    temporaryDexterity_.swap(other.temporaryDexterity_);
    weakLayers_.swap(other.weakLayers_);
  }

 private:
  friend class StatusSystem;
  std::vector<StatusEffect> records_;
  std::vector<StatusContribution> strength_;
  std::vector<StatusContribution> temporaryStrength_;
  std::vector<StatusContribution> dexterity_;
  std::vector<StatusContribution> temporaryDexterity_;
  std::vector<StatusContribution> weakLayers_;  // Oldest unexpired duration first.
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_STATUSEFFECT_H_
