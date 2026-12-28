/***************************************************************************
  文件名称：StatusEffect.h
  功    能：维护状态层数及按来源记录的状态贡献。
  调用关系：PlayerState、EnemyState持有；StatusSystem读写。
  说    明：ID从公共StatusIds.h取得；模型不依赖Cocos。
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
  std::optional<EntityId> source;  // 最近一次施加记录，仅供展示，不用于归因。
};

/***************************************************************************
  类型名称：StatusContribution
  功    能：记录单个来源对状态层数的贡献。
  说    明：按来源保留带符号的变化，便于分别扣减和计算有效值。
 ***************************************************************************/
struct StatusContribution {
  std::optional<EntityId> source;
  std::int64_t stacks = 0;
};

// 可见记录只保留非零层数。不同来源可能相互抵消，归因信息单独保存，随状态一起复制、重置和交换。
/***************************************************************************
  类型名称：StatusEffects
  功    能：管理一个实体的状态记录。
  说    明：提供迭代和索引访问，具体状态规则由 StatusSystem 处理。
 ***************************************************************************/
class StatusEffects {
 public:
  /***************************************************************************
    函数名称：begin
    功    能：取得首条状态记录的只读迭代器。
    输入参数：无。
    返 回 值：首元素的迭代器。
    说    明：空容器中与尾后迭代器相同。
   ***************************************************************************/
  auto begin() const { return records_.begin(); }
  /***************************************************************************
    函数名称：end
    功    能：取得状态记录的尾后迭代器。
    输入参数：无。
    返 回 值：尾后位置的迭代器。
    说    明：用于限定遍历范围，不能解引用。
   ***************************************************************************/
  auto end() const { return records_.end(); }
  /***************************************************************************
    函数名称：size
    功    能：统计现有状态记录数。
    输入参数：无。
    返 回 值：自动。
    说    明：同一状态类型至多一条，不累加各条的层数。
   ***************************************************************************/
  auto size() const { return records_.size(); }
  /***************************************************************************
    函数名称：empty
    功    能：检查是否没有状态记录。
    输入参数：无。
    返 回 值：无记录时为 true。
    说    明：用于判断是否需要遍历状态。
   ***************************************************************************/
  bool empty() const { return records_.empty(); }
  /***************************************************************************
    函数名称：front
    功    能：读取首条状态记录。
    输入参数：无。
    返 回 值：状态效果的引用。
    说    明：调用前须确认容器非空。
   ***************************************************************************/
  const StatusEffect& front() const { return records_.front(); }
  /***************************************************************************
    函数名称：back
    功    能：读取末条状态记录。
    输入参数：无。
    返 回 值：状态效果的引用。
    说    明：调用前须确认容器非空。
   ***************************************************************************/
  const StatusEffect& back() const { return records_.back(); }
  /***************************************************************************
    函数名称：operator[]
    功    能：按位置读取状态记录。
    输入参数：i：数量参数。
    返 回 值：状态效果的引用。
    说    明：下标从零开始，调用者负责检查范围。
   ***************************************************************************/
  const StatusEffect& operator[](std::size_t i) const { return records_[i]; }

  /***************************************************************************
    函数名称：clear
    功    能：清除全部状态及其来源记录。
    输入参数：无。
    返 回 值：无。
    说    明：同时重置临时属性贡献和虚弱层，避免后续结算读取旧来源。
   ***************************************************************************/
  void clear() {
    records_.clear();
    strength_.clear();
    temporaryStrength_.clear();
    dexterity_.clear();
    temporaryDexterity_.clear();
    weakLayers_.clear();
  }

  /***************************************************************************
    函数名称：swap
    功    能：交换两个对象的状态记录。
    输入参数：other：参与操作的另一个对象。
    返 回 值：无。
    说    明：属性贡献和虚弱层随状态一同交换，保持汇总值与来源一致。
   ***************************************************************************/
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
  // 按来源保留正负贡献，沉睡时可单独读取仍生效的正向值。
  std::vector<StatusContribution> strength_;
  std::vector<StatusContribution> temporaryStrength_;
  std::vector<StatusContribution> dexterity_;
  std::vector<StatusContribution> temporaryDexterity_;
  std::vector<StatusContribution> weakLayers_;  // 优先处理最早的未过期项。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_STATUSEFFECT_H_
