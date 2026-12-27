/***************************************************************************
  文件名称：CardCostSystem.h
  功    能：统一战斗实例报价、临时形态和关键词的生效与失效。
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

class CardCostSystem {
 public:
  // form 为实例当前形态。查询不消耗免费资格；仅实际支付后才调用 Paid。
  // 全队消耗计数需要战斗上下文；省略时只计本人的本场消耗。
  static int Quote(const PlayerState& player, const CardInstance& card,
                   const CardForm& form, const BattleState* state = nullptr);
  static CardView Project(const CardInstance& card, const CardForm& form,
                          int cost);
  static void Paid(CardInstance& card);
  static bool Retained(const CardInstance& card, const CardForm& form);
  static bool Ethereal(const CardInstance& card, const CardForm& form);

  // 结束触发和清手完成后再清理本人所有牌区中的本轮修饰。
  static void EndRound(BattleState& state, PlayerId owner);
  static bool Valid(const ModifyCardsSpec& spec);
  // 空候选是成功的空操作；规格或实例归属错误不写入、不消耗随机数。
  static bool Modify(BattleState& state, EntityId actor,
                     const ModifyCardsSpec& spec,
                     const ContentRegistry& registry);
};

// 与造牌/变牌共用效果随机流和历史卡面冻结逻辑。
namespace card_detail {
std::size_t RandomIndex(std::mt19937_64& random, std::size_t count);
bool FreezeHistory(const BattleState& state, PlayerState& player,
                   const ContentRegistry& registry);
}  // namespace card_detail
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARD_COST_SYSTEM_H_
