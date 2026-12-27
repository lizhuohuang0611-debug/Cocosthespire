/***************************************************************************
  文件名称：ContentAssembly.h
  功    能：从 B 提供的可信内容注册表组装已有战斗的回合配置。
  调用关系：未来 BattleSystem 建堆之后调用 Build，再创建 TurnManager。
  说    明：不修改战斗状态，不自动建堆；注册表及策略必须在本场内有效。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CONTENTASSEMBLY_H_
#define COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CONTENTASSEMBLY_H_

#include <cstdint>
#include <optional>
#include <vector>

#include "Battle/Systems/TurnManager.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {
struct BattleState;

/***************************************************************************
  类型名称：SeatContentBinding
  功    能：将已创建的玩家席位绑定角色定义与遗物列表。
  说    明：遗物按来源登记顺序传入；重复 ID 代表重复来源。
 ***************************************************************************/
struct SeatContentBinding {
  PlayerId player{};
  CharacterDefinitionId character{};
  std::vector<RelicDefinitionId> relics;
};

/***************************************************************************
  类型名称：EnemyContentBinding
  功    能：将已创建的敌人实体绑定静态敌人定义。
  说    明：实际站位来自 BattleState::enemies，不依赖本列表顺序。
 ***************************************************************************/
struct EnemyContentBinding {
  EntityId enemy{};
  EnemyDefinitionId definition{};
};

/***************************************************************************
  类型名称：ContentAssembly
  功    能：连接内容定义和回合执行所需的可信配置。
  说    明：仅负责本阶段支持的基础内容，失败不留下部分配置。
 ***************************************************************************/
class ContentAssembly {
 public:
  /***************************************************************************
    函数名称：ValidateCardDefinition
    功    能：校验静态定义的全部已发布形态，可供动态生成复用。
    输入参数：definition、registry。
    返 回 值：所有形态可解析为 true。
    说    明：不执行效果、不修改战斗；不递归验证造牌目标的整条效果链。
   ***************************************************************************/
  static bool ValidateCardDefinition(const CardDefinition& definition,
                                     const ContentRegistry& registry);
  /***************************************************************************
    函数名称：Build
    功    能：读取角色、遗物、敌人、策略及本场实例引用的卡牌定义。
    输入参数：state：已建堆战斗；registry：可信注册表；seats/enemies：绑定；seed：种子。
    返 回 值：完整 TurnConfig；不支持或内容不一致时 nullopt。
    说    明：卡牌与钩子按值复制；策略指针由 registry 保证整场有效。
   ***************************************************************************/
  static std::optional<TurnConfig> Build(
      const BattleState& state, const ContentRegistry& registry,
      const std::vector<SeatContentBinding>& seats,
      const std::vector<EnemyContentBinding>& enemies, std::uint64_t seed);
};
}  // namespace cts::battle
#endif  // COCOSTHESPIRE_CLASSES_BATTLE_SYSTEMS_CONTENTASSEMBLY_H_
