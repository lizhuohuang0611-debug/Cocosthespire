/***************************************************************************
  文件名称：DrawSystem.h
  功    能：管理洗牌随机流、抽牌和手牌溢出。
  调用关系：DrawCardsAction、ReshuffleAction、AutoPlaySystem 引用本文件的声明，
            主要使用 Ids 中的声明。
  说    明：只管理牌区及随机状态，不调度动作或发布事件。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_DRAWSYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_DRAWSYSTEM_H_

#include <cstdint>
#include <vector>

#include "Common/Ids.h"

namespace cts::battle {

struct BattleState;
struct PlayerState;

/***************************************************************************
  类型名称：DrawStep
  功    能：表示当前抽牌请求下一步应当做什么。
  说    明：由Inspect根据实时状态判断；Fault代表内部数据不变量破坏。
 ***************************************************************************/
enum class DrawStep { Stop, DrawOne, DiscardOverflow, Reshuffle, Fault };

/***************************************************************************
  类型名称：ShuffleResult
  功    能：区分实际洗牌、正常跳过与内部故障。
  说    明：满手、死亡、终局或两堆皆空时可正常跳过。
 ***************************************************************************/
enum class ShuffleResult { Shuffled, Skipped, Fault };

/***************************************************************************
  类型名称：DrawSystem
  功    能：把抽牌规则和具体行为对象分离。
  说    明：无成员数据，所有变更发生在原始BattleState中。
 ***************************************************************************/
class DrawSystem {
 public:
  /***************************************************************************
    函数名称：SeedShuffleRandom
    功    能：根据战斗种子和固定席位初始化独立随机引擎。
    输入参数：player：玩家状态；battle_seed：本场种子；seat：稳定席位，从0开始。
    返 回 值：无。
    说    明：仅开战初始化时调用一次，不可在每次抽牌或洗牌前重置。
   ***************************************************************************/
  static void SeedShuffleRandom(PlayerState& player, std::uint64_t battle_seed,
                                std::uint32_t seat);

  /***************************************************************************
    函数名称：ShuffleInitialDeck
    功    能：打乱已建立的初始抽牌堆。
    输入参数：player：尚未开放行动的玩家。
    返 回 值：无。
    说    明：仅由开场装配者在建堆、播种之后调用；不属于普通重洗。
   ***************************************************************************/
  static void ShuffleInitialDeck(PlayerState& player);

  /***************************************************************************
    函数名称：Inspect
    功    能：按规则检查是否停止、抽一张、溢出弃置或需要洗牌。
    输入参数：state：只读战斗；player：玩家ID；remaining：剩余请求数；
              allow_overflow：是否允许溢出，默认为 false。
    返 回 值：抽牌步骤。
    说    明：只允许玩家行动阶段的额外抽牌溢出；满手不洗牌。
   ***************************************************************************/
  static DrawStep Inspect(const BattleState& state, PlayerId player,
                          std::uint32_t remaining, bool allow_overflow = false);

  /***************************************************************************
    函数名称：DrawOne
    功    能：把一张堆顶牌移入手牌。
    输入参数：state：权威状态；player：玩家ID。
    返 回 值：实际成功移牌时为true。
    说    明：调用方先检查Inspect为DrawOne；移牌由CardPileSystem校验。
   ***************************************************************************/
  static bool DrawOne(BattleState& state, PlayerId player);

  // 满手时将已有堆顶牌直接移入弃牌堆，不算实抽或从手牌弃置。
  /***************************************************************************
    函数名称：DiscardOverflow
    功    能：弃牌溢出。
    输入参数：state：战斗状态，通过引用传入；player：玩家身份。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 DrawSystem 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static bool DiscardOverflow(BattleState& state, PlayerId player);

  /***************************************************************************
    函数名称：Reshuffle
    功    能：将本人的整个弃牌堆洗入空抽牌堆。
    输入参数：state：权威状态；player：玩家ID；moved：移动，默认为 nullptr。
    返 回 值：洗牌结果。
    说    明：只在仍有抽牌需求的行为链中调用；转移前验证全部来源ID，避免部分移牌。
   ***************************************************************************/
  static ShuffleResult Reshuffle(BattleState& state, PlayerId player,
                                 std::vector<CardInstanceId>* moved = nullptr);

  // 主动混洗或自动出牌：不要求空抽牌堆，也不受手牌上限限制。
  // 无弃牌时不洗、不推进随机流；调用方仅在 Shuffled 后登记洗牌触发。
  /***************************************************************************
    函数名称：ShuffleDiscard
    功    能：计算洗牌结果中的洗牌弃牌。
    输入参数：state：战斗状态，通过引用传入；player：玩家身份；moved：移动，默认为 nullptr。
    返 回 值：洗牌结果。
    说    明：由 DrawSystem 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static ShuffleResult ShuffleDiscard(
      BattleState& state, PlayerId player,
      std::vector<CardInstanceId>* moved = nullptr);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_DRAWSYSTEM_H_
