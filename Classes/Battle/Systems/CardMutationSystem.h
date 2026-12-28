/***************************************************************************
  文件名称：CardMutationSystem.h
  功    能：声明用于生成、复制和变换本场卡牌实例的接口和数据类型。
  调用关系：RuntimeEffectSystem创建行为并调用本模块；TurnManager与快照读取动态定义。
  说    明：不修改永久牌组，不接受客户端自行提交的定义ID。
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
  输入参数：state：战斗状态；initial：初始状态；id：权威状态、开战定义、定义编号。
  返 回 值：唯一可信定义地址，缺失或重复时nullptr。
  说    明：仅在当前调用读取，不跨行为保存指针。
 ***************************************************************************/
const CardDefinition* FindBattleCard(const BattleState& state,
                                     const std::vector<CardDefinition>& initial,
                                     CardDefinitionId id);

/***************************************************************************
  类型名称：CardMutationSystem
  功    能：统一生成、复制、原位变化的原子批处理。
  说    明：返回false表示内容或内部状态不合法，不提交半批结果。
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
  /***************************************************************************
    类型名称：GeneratedModifier
    功    能：区分生成修正的取值。
    说    明：取值包括 None、FreeThisTurn、ExhaustOnPlay。
   ***************************************************************************/
  enum class GeneratedModifier { None, FreeThisTurn, ExhaustOnPlay };
  /***************************************************************************
    函数名称：Generate
    功    能：对目标玩家一次生成完整批次。
    输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；
              owners：玩家身份列表参数；spec：待解释的效果规格；modifier：修正，
              默认为 GeneratedModifier::None。
    返 回 值：批次成功为true。
    说    明：查询 CardMutationSystem 当前保存的数据。
   ***************************************************************************/
  static bool Generate(BattleState& state, const ContentRegistry& registry,
                       const std::vector<PlayerId>& owners,
                       const GenerateCardsSpec& spec,
                       GeneratedModifier modifier = GeneratedModifier::None);
  /***************************************************************************
    函数名称：Copy
    功    能：读取当前源实例并创建独立副本。
    输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；owner：玩家身份；
              spec：待解释的效果规格。
    返 回 值：批次成功为true。
    说    明：查询 CardMutationSystem 当前保存的数据。
   ***************************************************************************/
  static bool Copy(BattleState& state, const ContentRegistry& registry,
                   PlayerId owner, const CopyCardsSpec& spec);
  /***************************************************************************
    函数名称：Transform
    功    能：原位替换选中实例的定义及升级标记。
    输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；owner：玩家身份；
              spec：待解释的效果规格。
    返 回 值：批次成功为true。
    说    明：查询 CardMutationSystem 当前保存的数据。
   ***************************************************************************/
  static bool Transform(BattleState& state, const ContentRegistry& registry,
                        PlayerId owner, const TransformSelectedCardsSpec& spec);
  // 敌方转化指定定义，范围仅手牌、抽牌及弃牌；移出不计消耗。
  /***************************************************************************
    函数名称：ReplaceInPiles
    功    能：替换中的牌堆。
    输入参数：state：战斗状态，通过引用传入；registry：供查找定义和规则的内容注册表；owner：玩家身份；
              from：起始位置；to：目标位置；removeFirst：移除首个，默认为 0。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 CardMutationSystem 当前保存的数据。
   ***************************************************************************/
  static bool ReplaceInPiles(BattleState& state,
                             const ContentRegistry& registry, PlayerId owner,
                             CardDefinitionId from, CardDefinitionId to,
                             std::uint32_t removeFirst = 0);
};

/***************************************************************************
  函数名称：ValidGeneration
  功    能：在出牌解析期验证规格和显式引用的可信定义形态。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：合法为true。
  说    明：用于战斗规则中的生成、复制和变换本场卡牌实例。
 ***************************************************************************/
bool ValidGeneration(const GenerateCardsSpec& spec,
                     const ContentRegistry& registry);
/***************************************************************************
  函数名称：ValidCopy
  功    能：验证复制来源、数量和目标牌区。
  输入参数：spec：待解释的效果规格。
  返 回 值：合法为true。
  说    明：用于战斗规则中的生成、复制和变换本场卡牌实例。
 ***************************************************************************/
bool ValidCopy(const CopyCardsSpec& spec);
/***************************************************************************
  函数名称：ValidTransform
  功    能：检查变化目标对应的可信定义。
  输入参数：spec：待解释的效果规格；registry：供查找定义和规则的内容注册表。
  返 回 值：合法为true。
  说    明：用于战斗规则中的生成、复制和变换本场卡牌实例。
 ***************************************************************************/
bool ValidTransform(const TransformSelectedCardsSpec& spec,
                    const ContentRegistry& registry);
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CARD_MUTATION_SYSTEM_H_
