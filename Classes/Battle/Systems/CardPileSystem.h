/***************************************************************************
  文件名称：CardPileSystem.h
  功    能：声明用于检查并执行实例在牌区之间的移动的接口和数据类型。
  调用关系：后续PlayCardAction、DrawSystem和移牌行为调用Move。
  说    明：只负责位置与归属，不负责能量、抽牌顺序、触发或出牌合法性。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARDPILESYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARDPILESYSTEM_H_

#include "Common/Ids.h"
#include "Core/Contracts/BattleTypes.h"

namespace cts::battle {

struct BattleState;
struct CardInstance;

/***************************************************************************
  类型名称：CardMoveResult
  功    能：描述移牌成功或失败的具体原因。
  说    明：这是内部牌区操作结果，不是公共CommandResult。
 ***************************************************************************/
enum class CardMoveResult {
  Moved,
  UnknownPlayer,
  UnknownCard,
  WrongOwner,
  InvalidZone,
  NotInSource,
  DuplicateMembership,
  HandFull,
  CannotExhaust
};

/***************************************************************************
  类型名称：CardPileSystem
  功    能：集中维护移牌时的身份和牌区不变量。
  说    明：无成员状态，通过引用修改BattleState中的实际牌区。
 ***************************************************************************/
class CardPileSystem {
 public:
  /***************************************************************************
    函数名称：IsDeckBound
    功    能：判断是否牌组绑定。
    输入参数：state：战斗状态；card：卡牌实例。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 CardPileSystem 当前保存的数据。
   ***************************************************************************/
  static bool IsDeckBound(const BattleState& state, const CardInstance& card);
  /***************************************************************************
    函数名称：Move
    功    能：把指定玩家的一张牌由源区移至目标区。
    输入参数：state：原始战斗；owner：玩家身份；card：卡牌实例编号；from：起始位置；to：目标位置；
              draw_event：是否记录抽牌事件，默认为 true。
    返 回 值：CardMoveResult；检查失败时不改变任何牌区。
    说    明：同区移动视为错误，手牌上限为10；不允许跨玩家移动。
   ***************************************************************************/
  static CardMoveResult Move(BattleState& state, PlayerId owner,
                             CardInstanceId card, CardZone from, CardZone to,
                             bool draw_event = true);
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARDPILESYSTEM_H_
