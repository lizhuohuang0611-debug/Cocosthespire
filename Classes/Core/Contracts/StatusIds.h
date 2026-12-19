/***************************************************************************
  文件名称：StatusIds.h
  功    能：统一 P4 四种基础状态的稳定 ID。
  调用关系：B 的卡牌、遗物及敌人定义引用；A 的 StatusSystem 解释。
  说    明：本阶段提出的共享编号，需与 B 的现有内容 ID 核对后合并。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_STATUSIDS_H_
#define COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_STATUSIDS_H_

#include "Common/Ids.h"

namespace cts::battle {

// 基础状态 ID：如 B 已有分配，合并前与 B 核对并统一本处。
inline constexpr StatusTypeId kPoisonStatus{1};
inline constexpr StatusTypeId kStrengthStatus{2};
inline constexpr StatusTypeId kWeakStatus{3};
inline constexpr StatusTypeId kVulnerableStatus{4};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_STATUSIDS_H_
