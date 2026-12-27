/***************************************************************************
  文件名称：CardMutationSystem.h
  功    能：提供战斗内造牌、复制与原位变牌的可信入口。
  调用关系：RuntimeEffectSystem 创建行为并调用本模块；TurnManager 与快照读取动态定义。
  说    明：不修改永久牌组，不接受客户端自行提交的定义 ID。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARD_MUTATION_SYSTEM_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARD_MUTATION_SYSTEM_H_

#include <cstddef>
#include <vector>

#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct BattleState;

/***************************************************************************
  函数名称：FindBattleCard
  功    能：从开战定义或本场动态登记的定义中查找。
  输入参数：state、initial、id：权威状态、开战定义、定义编号。
  返 回 值：唯一可信定义地址，缺失或重复时 nullptr。
  说    明：仅在当前调用读取，不跨行为保存指针。
 ***************************************************************************/
const CardDefinition* FindBattleCard(const BattleState& state,
                                     const std::vector<CardDefinition>& initial,
                                     CardDefinitionId id);

/***************************************************************************
  类型名称：CardMutationSystem
  功    能：统一生成、复制、原位变化的原子批处理。
  说    明：返回 false 表示内容或内部状态不合法，不提交半批结果。
 ***************************************************************************/
class CardMutationSystem {
 public:
  // 造牌与整组复制共用战斗容量；超限拒绝整批，不截断。
  static constexpr std::size_t kMaxInstances = 16384;

  /***************************************************************************
    函数名称：Generate / Copy / Transform
    功    能：按可信规格修改指定存活玩家的本场实例。
    输入参数：state、registry、owners/owner、spec。
    返 回 值：成功（包括空结果）为 true。
    说    明：造牌使用独立效果随机流；复制新 ID；变化保留原 ID 与位置。
   ***************************************************************************/
  // 部分获取规则会在创建实例时附加修正。
  enum class GeneratedModifier { None, FreeThisTurn, ExhaustOnPlay };
  static bool Generate(BattleState& state, const ContentRegistry& registry,
                       const std::vector<PlayerId>& owners,
                       const GenerateCardsSpec& spec,
                       GeneratedModifier modifier = GeneratedModifier::None);
  static bool Copy(BattleState& state, const ContentRegistry& registry,
                   PlayerId owner, const CopyCardsSpec& spec);
  static bool Transform(BattleState& state, const ContentRegistry& registry,
                        PlayerId owner, const TransformSelectedCardsSpec& spec);
  // 敌方转化指定定义，范围仅手牌、抽牌及弃牌；移出不计消耗。
  static bool ReplaceInPiles(BattleState& state,
                             const ContentRegistry& registry, PlayerId owner,
                             CardDefinitionId from, CardDefinitionId to,
                             std::uint32_t removeFirst = 0);
};

/***************************************************************************
  函数名称：ValidGeneration / ValidCopy / ValidTransform
  功    能：在出牌解析期验证规格和显式引用的可信定义形态。
  输入参数：spec、registry（需要时）。
  返 回 值：合法为 true。
  说    明：不递归展开造牌目标的效果；实际生成前再校验目标完整形态。
 ***************************************************************************/
bool ValidGeneration(const GenerateCardsSpec& spec,
                     const ContentRegistry& registry);
bool ValidCopy(const CopyCardsSpec& spec);
bool ValidTransform(const TransformSelectedCardsSpec& spec,
                    const ContentRegistry& registry);
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARD_MUTATION_SYSTEM_H_
