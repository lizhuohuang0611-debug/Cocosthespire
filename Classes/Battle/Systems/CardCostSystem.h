/***************************************************************************
  文件名称：CardCostSystem.h
  功    能：声明用于计算牌面费用和实际支付额，管理费用修正及回合清理的接口和数据类型。
  调用关系：PlayCardAction、AdvancedAttack、AutoPlaySystem 引用本文件的声明，
            主要使用 ContentProvider 中的声明。
  说    明：只写战斗实例；定义及永久牌组不随之改变。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARD_COST_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARD_COST_SYSTEM_H_

#include <cstddef>
#include <random>

#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct BattleState;
struct CardInstance;
struct PlayerState;

/***************************************************************************
  类型名称：CardCostSystem
  功    能：计算牌面费用和实际支付额，管理费用修正及回合清理。
  说    明：通过 Quote、Project、Paid 提供相关操作。
 ***************************************************************************/
class CardCostSystem {
 public:
  // form 为实例当前形态。查询不消耗免费资格；仅实际支付后才调用 Paid。
  // 全队消耗计数需要战斗上下文；省略时只计本人的本场消耗。
  /***************************************************************************
    函数名称：Quote
    功    能：计算玩家打出指定牌时应付的能量。
    输入参数：player：玩家状态；card：卡牌实例；form：卡牌当前形态；state：战斗状态，
              默认为 nullptr。
    返 回 值：应用费用修正后的能量值。
    说    明：区分固定费用、X 费用和不可打出的形态，结合实例修正计算。
   ***************************************************************************/
  static int Quote(const PlayerState& player, const CardInstance& card,
                   const CardForm& form, const BattleState* state = nullptr);
  /***************************************************************************
    函数名称：Project
    功    能：将卡牌实例和费用转换为显示视图。
    输入参数：card：卡牌实例；form：卡牌当前形态；cost：本次所需的费用。
    返 回 值：包含实例编号、升级状态、费用及临时关键词的卡面。
    说    明：将实例新增的虚无、消耗、保留和狡猾标记与基础形态分开。
   ***************************************************************************/
  static CardView Project(const CardInstance& card, const CardForm& form,
                          int cost);
  /***************************************************************************
    函数名称：Paid
    功    能：清除仅对下一次出牌有效的费用修正。
    输入参数：card：卡牌实例。
    返 回 值：无。
    说    明：支付费用后移除 NextPlay 类型的修正。
   ***************************************************************************/
  static void Paid(CardInstance& card);
  /***************************************************************************
    函数名称：Retained
    功    能：保留。
    输入参数：card：卡牌实例；form：卡牌当前形态。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 CardCostSystem 当前保存的数据。
   ***************************************************************************/
  static bool Retained(const CardInstance& card, const CardForm& form);
  /***************************************************************************
    函数名称：Ethereal
    功    能：虚无。
    输入参数：card：卡牌实例；form：卡牌当前形态。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 CardCostSystem 当前保存的数据。
   ***************************************************************************/
  static bool Ethereal(const CardInstance& card, const CardForm& form);

  // 结束触发和清手完成后再清理本人所有牌区中的本轮修饰。
  /***************************************************************************
    函数名称：EndRound
    功    能：结束轮次。
    输入参数：state：战斗状态，通过引用传入；owner：玩家身份。
    返 回 值：无。
    说    明：由 CardCostSystem 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  static void EndRound(BattleState& state, PlayerId owner);
  /***************************************************************************
    函数名称：Valid
    功    能：检查牌费用系统是否合法。
    输入参数：spec：待解释的效果规格。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：由 CardCostSystem 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static bool Valid(const ModifyCardsSpec& spec);
  // 空候选是成功的空操作；规格或实例归属错误不写入、不消耗随机数。
  /***************************************************************************
    函数名称：Modify
    功    能：修改。
    输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号；spec：待解释的效果规格；
              registry：供查找定义和规则的内容注册表。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 CardCostSystem 当前保存的数据。
   ***************************************************************************/
  static bool Modify(BattleState& state, EntityId actor,
                     const ModifyCardsSpec& spec,
                     const ContentRegistry& registry);
};

// 与造牌/变牌共用效果随机流和历史卡面冻结逻辑。
namespace card_detail {
/***************************************************************************
  函数名称：RandomIndex
  功    能：取得随机索引。
  输入参数：random：用于候选抽取的随机源；count：本次处理的数量。
  返 回 值：随机索引。
  说    明：用于战斗规则中的计算牌面费用和实际支付额，管理费用修正及回合清理。
 ***************************************************************************/
std::size_t RandomIndex(std::mt19937_64& random, std::size_t count);
/***************************************************************************
  函数名称：FreezeHistory
  功    能：冻结历史。
  输入参数：state：战斗状态；player：玩家状态，通过引用传入；registry：供查找定义和规则的内容注册表。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于战斗规则中的计算牌面费用和实际支付额，管理费用修正及回合清理。
 ***************************************************************************/
bool FreezeHistory(const BattleState& state, PlayerState& player,
                   const ContentRegistry& registry);
}  // namespace card_detail
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARD_COST_SYSTEM_H_
