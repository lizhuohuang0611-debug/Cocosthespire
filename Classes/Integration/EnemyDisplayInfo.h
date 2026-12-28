/***************************************************************************
  文件名称：EnemyDisplayInfo.h
  功    能：提供敌人展示信息。
  调用关系：AdventureBattleView、OnlineBattleView、Replay 引用本文件的声明，
            主要使用 Dragon、Monsters、StageBoss 中的声明。
  说    明：使用 Dragon、Monsters 定义的类型表达接口适配数据。
 ***************************************************************************/
#pragma once

#include <algorithm>
#include <string_view>

#include "Content/Dragon.h"
#include "Content/Monsters.h"
#include "Content/StageBoss.h"

namespace cocosthespire {

/***************************************************************************
  类型名称：EnemyDisplayInfo
  功    能：提供敌人的显示资料。
  说    明：由敌人名称和首领标记决定相应的界面标识。
 ***************************************************************************/
struct EnemyDisplayInfo {
  std::string_view name;
  bool is_boss = false;
};

/***************************************************************************
  函数名称：ResolveEnemyDisplayInfo
  功    能：结算敌人显示信息。
  输入参数：definition：内容库中的定义。
  返 回 值：敌人显示信息。
  说    明：处理过程中调用 BossEnemyName、StageBosses、DragonDefinition。
 ***************************************************************************/
inline EnemyDisplayInfo ResolveEnemyDisplayInfo(
    cts::battle::EnemyDefinitionId definition) {
  using namespace cts::content;
  if (const auto name = BossEnemyName(definition); !name.empty()) {
    const auto& bosses = StageBosses();
    const bool main_boss = std::any_of(
        bosses.begin(), bosses.end(), [definition](const auto& boss) {
          return boss.solo.id == definition || boss.duo.id == definition;
        });
    return {name, main_boss};
  }
  if (definition == DragonDefinition(1)->id ||
      definition == DragonDefinition(2)->id) {
    return {"巨龙", true};
  }
  if (const auto* monster = MonsterForDefinition(definition)) {
    return {monster->name, false};
  }
  return {};
}

}  // namespace cocosthespire
