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
  功    能：保存状态贡献相关的来源、层数。
  说    明：包含 source、stacks 字段。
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
    功    能：定位首个元素。
    输入参数：无。
    返 回 值：首元素的迭代器。
    说    明：以 records_.begin() 为依据。
   ***************************************************************************/
  auto begin() const { return records_.begin(); }
  /***************************************************************************
    函数名称：end
    功    能：定位尾后位置。
    输入参数：无。
    返 回 值：尾后位置的迭代器。
    说    明：以 records_.end() 为依据。
   ***************************************************************************/
  auto end() const { return records_.end(); }
  /***************************************************************************
    函数名称：size
    功    能：统计元素数量。
    输入参数：无。
    返 回 值：自动。
    说    明：以 records_.size() 为依据。
   ***************************************************************************/
  auto size() const { return records_.size(); }
  /***************************************************************************
    函数名称：empty
    功    能：判断容器是否为空。
    输入参数：无。
    返 回 值：容器为空时为 true，否则为 false。
    说    明：以 records_.empty() 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool empty() const { return records_.empty(); }
  /***************************************************************************
    函数名称：front
    功    能：访问首个元素。
    输入参数：无。
    返 回 值：状态效果的引用。
    说    明：以 records_.front() 为依据。
   ***************************************************************************/
  const StatusEffect& front() const { return records_.front(); }
  /***************************************************************************
    函数名称：back
    功    能：访问末尾元素。
    输入参数：无。
    返 回 值：状态效果的引用。
    说    明：以 records_.back() 为依据。
   ***************************************************************************/
  const StatusEffect& back() const { return records_.back(); }
  /***************************************************************************
    函数名称：operator[]
    功    能：实现 operator[] 运算。
    输入参数：i：数量参数。
    返 回 值：状态效果的引用。
    说    明：由 StatusEffects 提供，使用当前实例的状态。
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
  std::vector<StatusContribution> strength_;
  std::vector<StatusContribution> temporaryStrength_;
  std::vector<StatusContribution> dexterity_;
  std::vector<StatusContribution> temporaryDexterity_;
  std::vector<StatusContribution> weakLayers_;  // 优先处理最早的未过期项。
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_STATUSEFFECT_H_
