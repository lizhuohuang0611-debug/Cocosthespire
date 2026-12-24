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
// P6 扩展编号：保留 1～4；与 B 的私有目录编号合并前核对。
inline constexpr StatusTypeId kDexterityStatus{5};
inline constexpr StatusTypeId kFrailStatus{6};
inline constexpr StatusTypeId kArtifactStatus{7};
// G2：临时属性单独记账，到自身结束结算后清除，不冲抵永久属性。
inline constexpr StatusTypeId kTemporaryStrengthStatus{8};
inline constexpr StatusTypeId kFocusStatus{9};
inline constexpr StatusTypeId kRendStatus{10};
inline constexpr StatusTypeId kTemporaryDexterityStatus{11};
// 药水接入：无实体把所有生命损失压到每次 1 点；重放让名称含「打击」的牌多执行一次。
inline constexpr StatusTypeId kIntangibleStatus{12};
inline constexpr StatusTypeId kReplayStrikeStatus{13};

// 覆甲按层给盾后衰减；石化仅限制轮初常规补牌，不自然衰减。
inline constexpr StatusTypeId kPlatingStatus{17};
inline constexpr StatusTypeId kPetrifyStatus{18};
// 刀扇、目中无人：本场持续的正面能力，按层叠加。
inline constexpr StatusTypeId kFanStatus{19};
inline constexpr StatusTypeId kRandomAimStatus{20};
inline constexpr StatusTypeId kRegenerationStatus{21};
inline constexpr StatusTypeId kBarricadeStatus{22};
inline constexpr StatusTypeId kCrownStatus{23};
inline constexpr StatusTypeId kRageStatus{24};
inline constexpr StatusTypeId kStaggeredStatus{25};
inline constexpr StatusTypeId kSleepingStatus{26};
inline constexpr StatusTypeId kDormantStatus{27};
inline constexpr StatusTypeId kMetallicizeStatus{28};
inline constexpr StatusTypeId kShatterStatus{29};
// 仅快照展示，不能作为主动施加的状态。
inline constexpr StatusTypeId kFeigningViewStatus{30};
inline constexpr StatusTypeId kEscapedViewStatus{31};
inline constexpr StatusTypeId kRitualStatus{32};
inline constexpr StatusTypeId kCardIntangibleStatus{33};
inline constexpr StatusTypeId kMinionViewStatus{34};
inline constexpr StatusTypeId kHearingStatus{35};
inline constexpr StatusTypeId kUndyingViewStatus{36};
inline constexpr StatusTypeId kAttackDexterityViewStatus{37};
inline constexpr StatusTypeId kDragonGreedViewStatus{38};
// 仅用于公开快照中的固有能力标签，不是可施加的状态。
inline constexpr std::uint32_t kMonsterAbilityStatusBase = 1000;
inline constexpr std::uint32_t kBossAbilityStatusBase = 1100;

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_STATUSIDS_H_
