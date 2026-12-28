/***************************************************************************
  文件名称：UiRandom.h
  功    能：声明用于为应用层提供独立的随机序列的接口和数据类型。
  调用关系：GameSession、CharacterSelectScene 引用本文件的声明，
            主要使用 BattleApi 中的声明。
  说    明：使用 BattleApi 定义的类型表达应用公共层数据。
 ***************************************************************************/
#pragma once

// 界面层随机源：只用于先古遗物、卡牌奖励品质等展示层随机，
// 不参与战斗规则判定。固定种子保证同一局可重复。

#include <cstdint>
#include <random>
#include <sstream>
#include <string>

#include "Common/BattleApi.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：UiRandom
  功    能：为应用层提供独立的随机序列。
  说    明：继承 battle::DecisionRandom，
            实现 uniformIndex、SaveState、LoadState。
 ***************************************************************************/
class UiRandom final : public battle::DecisionRandom {
 public:
  /***************************************************************************
    函数名称：UiRandom
    功    能：初始化 UiRandom 对象，接收种子。
    输入参数：seed：用于复现随机序列的种子。
    返 回 值：无。
    说    明：由 UiRandom 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit UiRandom(std::uint64_t seed) : engine_(seed) {}

  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：处理过程中调用 distribution。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    if (count == 0) {
      return 0;
    }
    std::uniform_int_distribution<std::uint32_t> distribution(0, count - 1);
    return distribution(engine_);
  }

  /// 存档用：保存/恢复随机引擎的完整状态，读档后奖励品质序列保持一致。
  /***************************************************************************
    函数名称：SaveState
    功    能：计算字符串中的存档状态。
    输入参数：无。
    返 回 值：存档状态对应的文本。
    说    明：以 stream.str() 为依据。
   ***************************************************************************/
  std::string SaveState() const {
    std::ostringstream stream;
    stream << engine_;
    return stream.str();
  }

  /***************************************************************************
    函数名称：LoadState
    功    能：读取状态。
    输入参数：state：字符串的当前状态。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 !stream.fail() 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool LoadState(const std::string& state) {
    std::istringstream stream(state);
    stream >> engine_;
    return !stream.fail();
  }

 private:
  std::mt19937_64 engine_;
};

}  // namespace cocosthespire
