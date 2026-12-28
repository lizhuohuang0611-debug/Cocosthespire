/***************************************************************************
  文件名称：StatusIds.h
  功    能：约定状态编号与玩家能力标记之间的转换规则。
  调用关系：B的卡牌、遗物及敌人定义引用；A的StatusSystem解释。
  说    明：本阶段提出的共享编号，需与B的现有内容ID核对后合并。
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
// 保留已有状态编号，扩展状态使用独立编号。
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
// 贪婪格挡按十分之一计算，1 表示沿用旧版原值。
inline constexpr StatusTypeId kDragonGreedViewStatus{38};
// 仅公开快照：预计的下一次毒伤总失血、巨龙换阶段当轮受到的保护。
inline constexpr StatusTypeId kPoisonDamagePreviewViewStatus{39};
inline constexpr StatusTypeId kDragonTransitionGuardViewStatus{40};
// 有符号属性可能有相互抵消的来源；快照按需携带沉睡时仍生效的正向值。
/***************************************************************************
  函数名称：SleepStatPreviewStatus
  功    能：取得睡眠属性预览状态。
  输入参数：type：状态类型编号。
  返 回 值：状态类型编号。
  说    明：用于核心契约中的约定状态编号与玩家能力标记之间的转换规则。
 ***************************************************************************/
inline constexpr StatusTypeId SleepStatPreviewStatus(StatusTypeId type) {
  if (type == kStrengthStatus) return StatusTypeId{41};
  if (type == kTemporaryStrengthStatus) return StatusTypeId{42};
  if (type == kDexterityStatus) return StatusTypeId{43};
  if (type == kTemporaryDexterityStatus) return StatusTypeId{44};
  return StatusTypeId{};
}
/***************************************************************************
  函数名称：IsSleepStatPreviewStatus
  功    能：判断是否睡眠属性预览状态。
  输入参数：type：状态类型编号。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于核心契约中的约定状态编号与玩家能力标记之间的转换规则。
 ***************************************************************************/
inline constexpr bool IsSleepStatPreviewStatus(StatusTypeId type) {
  return type >= StatusTypeId{41} && type <= StatusTypeId{44};
}
// 仅用于公开快照中的固有能力标签，不是可施加的状态。
inline constexpr std::uint32_t kMonsterAbilityStatusBase = 1000;
inline constexpr std::uint32_t kBossAbilityStatusBase = 1100;

// 仅用于玩家公开快照，不参与 StatusSystem 数值结算。编号按序追加，不可重排。
/***************************************************************************
  类型名称：PlayerAbility
  功    能：区分玩家能力的取值。
  说    明：取值包括 KeepBlock、KeepBlockNext、KeepHand、KeepHandThisTurn、NoDraw 等。
 ***************************************************************************/
enum class PlayerAbility : std::uint32_t {
  KeepBlock,
  KeepBlockNext,
  KeepHand,
  KeepHandThisTurn,
  NoDraw,
  FocusGuard,
  NoCardBlock,
  DoubleBlock,
  AttackBoost,
  AttackBoostNext,
  Colossus,
  FreeAttack,
  FreeSkill,
  ReplayAttack,
  ReplaySkill,
  ReplayFirstAttack,
  SlySkills,
  Nostalgia,
  NostalgiaSpent,
  AutoStrikes,
  Corruption,
  Cruelty,
  FirstBlock,
  FirstBlockSpent,
  Bodyguard,
  ShivBonus,
  FirstShiv,
  FirstShivSpent,
  PoisonTicks,
  Tracking,
  Flank,
  RoninFeint,
  RoninFeintPlus,
  RoninFlow,
  RoninDelay,
  DeferredHits,
  OpeningBlock,
  StoredBlock,
  OpeningEnergy,
  OpeningDraw,
  DrawPenalty,
  OpeningStrength,
  OpeningDexterity,
  OpeningHpLoss,
  OpeningVulnerable,
  OpeningPoison,
  OpeningShiv,
  Nightmare,
  GrowingDamage,
  FocusDraw,
  DiscardReturn,
  ReturnAttack,
  ReturnCard,
  Magnetism,
  AfterDrawExtra,
  AfterDrawDiscard,
  AfterDrawAutoPlay,
  Entropy,
  EndClearFocus,
  EndBomb,
  EndRandomAttack,
  AttackBlock,
  PlayedBlock,
  DefendBlock,
  ThirdAttackCopy,
  AttackFocus,
  PlayedDamage,
  EveryFifthDamage,
  Calamity,
  Thorns,
  RendAttacker,
  DrawFocus,
  DrawPoison,
  EveryTenthDrawEnergy,
  DrawDamage,
  ExhaustBlock,
  ExhaustDraw,
  HpLossDamage,
  HpLossStrength,
  FocusBlock,
  HitPoison,
  ShuffleFetch,
  GainBlockDamage,
  DebuffDamage,
  VulnerableDraw,
  AllyAttackBlock,
  BoundHpLoss,
  WeakenOnAttack,
  PoisonAllyTarget,
  ShuffleOnceDraw,
  PaidCardOnceEnergy,
  Count
};
inline constexpr std::uint32_t kPlayerAbilityStatusBase = 1200;
static_assert(static_cast<std::uint32_t>(PlayerAbility::Count) < 100);

// 只有计数触发器使用高位步进，记录距离下次触发的实际事件数。
// stacks 仍是数值或次数，remainingTurns 仍是轮数；不增加协议字段。
/***************************************************************************
  函数名称：PlayerAbilityId
  功    能：玩家能力编号。
  输入参数：ability：能力；untilTrigger：直到触发器，默认为 0。
  返 回 值：状态类型编号。
  说    明：用于核心契约中的约定状态编号与玩家能力标记之间的转换规则。
 ***************************************************************************/
inline constexpr StatusTypeId PlayerAbilityId(PlayerAbility ability,
                                              std::uint32_t untilTrigger = 0) {
  return StatusTypeId{kPlayerAbilityStatusBase +
                      static_cast<std::uint32_t>(ability) + 100 * untilTrigger};
}
/***************************************************************************
  函数名称：IsPlayerAbilityStatus
  功    能：判断是否玩家能力状态。
  输入参数：id：状态类型编号。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
inline constexpr bool IsPlayerAbilityStatus(StatusTypeId id) {
  const auto value = static_cast<std::uint32_t>(id);
  if (value < kPlayerAbilityStatusBase) return false;
  const auto offset = value - kPlayerAbilityStatusBase;
  const auto ability = static_cast<PlayerAbility>(offset % 100);
  const auto progress = offset / 100;
  if (progress == 0) return ability < PlayerAbility::Count;
  return (ability == PlayerAbility::EveryFifthDamage && progress <= 5) ||
         (ability == PlayerAbility::EveryTenthDrawEnergy && progress <= 10);
}
/***************************************************************************
  函数名称：BasePlayerAbilityId
  功    能：取得基础值玩家能力编号。
  输入参数：id：状态类型编号。
  返 回 值：状态类型编号。
  说    明：用于核心契约中的约定状态编号与玩家能力标记之间的转换规则。
 ***************************************************************************/
inline constexpr StatusTypeId BasePlayerAbilityId(StatusTypeId id) {
  return StatusTypeId{
      kPlayerAbilityStatusBase +
      (static_cast<std::uint32_t>(id) - kPlayerAbilityStatusBase) % 100};
}
/***************************************************************************
  函数名称：PlayerAbilityUntilTrigger
  功    能：玩家能力直到触发器。
  输入参数：id：状态类型编号。
  返 回 值：玩家能力直到触发器。
  说    明：用于核心契约中的约定状态编号与玩家能力标记之间的转换规则。
 ***************************************************************************/
inline constexpr std::uint32_t PlayerAbilityUntilTrigger(StatusTypeId id) {
  return (static_cast<std::uint32_t>(id) - kPlayerAbilityStatusBase) / 100;
}

/***************************************************************************
  函数名称：IsSleepStatus
  功    能：判断是否睡眠状态。
  输入参数：type：状态类型编号。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 type == kSleepingStatus || type == kDormantStatus 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
inline constexpr bool IsSleepStatus(StatusTypeId type) {
  return type == kSleepingStatus || type == kDormantStatus;
}

// 沉睡只暂停减益效果，不修改状态记录或施加规则。
/***************************************************************************
  函数名称：SuppressedBySleep
  功    能：抑制按睡眠。
  输入参数：type：状态类型编号；stacks：本次涉及的状态层数。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于核心契约中的约定状态编号与玩家能力标记之间的转换规则。
 ***************************************************************************/
inline constexpr bool SuppressedBySleep(StatusTypeId type,
                                        std::int32_t stacks) {
  if (stacks < 0) {
    return type == kStrengthStatus || type == kTemporaryStrengthStatus ||
           type == kDexterityStatus || type == kTemporaryDexterityStatus;
  }
  return stacks > 0 && (type == kPoisonStatus || type == kWeakStatus ||
                        type == kVulnerableStatus || type == kFrailStatus ||
                        type == kRendStatus || type == kPetrifyStatus ||
                        type == kShatterStatus || type == kRandomAimStatus);
}

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_CORE_CONTRACTS_STATUSIDS_H_
