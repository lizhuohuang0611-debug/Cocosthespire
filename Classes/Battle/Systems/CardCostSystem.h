/***************************************************************************
  文件名称：CardCostSystem.h
  功    能：计算牌面费用和实际支付额，管理费用修正及回合清理。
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
  功    能：管理卡牌费用及实例修正。
  说    明：报价只读取有效修正，实际支付后才清除一次性费用变化。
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
    说    明：将实例新增的虚无、消耗、保留和奇巧标记与基础形态分开。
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
    功    能：判断卡牌是否应在轮末保留。
    输入参数：card：卡牌实例；form：卡牌当前形态。
    返 回 值：任一标记生效时为 true。
    说    明：检查本轮实例标记和当前形态的保留属性。
   ***************************************************************************/
  static bool Retained(const CardInstance& card, const CardForm& form);
  /***************************************************************************
    函数名称：Ethereal
    功    能：判断卡牌是否受虚无规则影响。
    输入参数：card：卡牌实例；form：卡牌当前形态。
    返 回 值：未绑定且实例或形态带虚无标记时为 true。
    说    明：牌组绑定形态排除在外。
   ***************************************************************************/
  static bool Ethereal(const CardInstance& card, const CardForm& form);

  /***************************************************************************
    函数名称：EndRound
    功    能：清理指定席位的轮内卡牌修正。
    输入参数：state：战斗状态，通过引用传入；owner：玩家身份。
    返 回 值：无。
    说    明：在轮末触发和清手完成后撤销本轮标记，保留整场有效的变化。
   ***************************************************************************/
  static void EndRound(BattleState& state, PlayerId owner);
  /***************************************************************************
    函数名称：Valid
    功    能：校验卡牌修改规格。
    输入参数：spec：待解释的效果规格。
    返 回 值：支持该组合时为 true。
    说    明：核对目标范围、持续期限和修改数值。
   ***************************************************************************/
  static bool Valid(const ModifyCardsSpec& spec);
  /***************************************************************************
    函数名称：Modify
    功    能：批量修改行动者的卡牌实例。
    输入参数：state：战斗状态，通过引用传入；actor：发起效果的实体编号；spec：待解释的效果规格；
              registry：供查找定义和规则的内容注册表。
    返 回 值：执行成功或无候选时为 true，非法规格或状态异常时为 false。
    说    明：仅在全部修改成功时提交实例和随机流，校验失败时保留原状态。
   ***************************************************************************/
  static bool Modify(BattleState& state, EntityId actor,
                     const ModifyCardsSpec& spec,
                     const ContentRegistry& registry);
};

// 与造牌/变牌共用效果随机流和历史卡面冻结逻辑。
namespace card_detail {
/***************************************************************************
  函数名称：RandomIndex
  功    能：在指定范围内均匀抽取下标。
  输入参数：random：用于候选抽取的随机源；count：本次处理的数量。
  返 回 值：随机索引。
  说    明：调用方须提供非空候选集合，抽取会推进给定随机源。
 ***************************************************************************/
std::size_t RandomIndex(std::mt19937_64& random, std::size_t count);
/***************************************************************************
  函数名称：FreezeHistory
  功    能：保存变牌前的选择和抽牌牌面。
  输入参数：state：战斗状态；player：玩家状态，通过引用传入；registry：供查找定义和规则的内容注册表。
  返 回 值：需要的牌面均已保存或无需保存时为 true。
  说    明：仅对尚未冻结的历史记录生成快照。
 ***************************************************************************/
bool FreezeHistory(const BattleState& state, PlayerState& player,
                   const ContentRegistry& registry);
}  // namespace card_detail
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARD_COST_SYSTEM_H_
