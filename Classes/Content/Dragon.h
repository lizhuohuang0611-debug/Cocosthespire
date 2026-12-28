/***************************************************************************
  文件名称：Dragon.h
  功    能：定义最终巨龙的行动及决策策略。
  调用关系：EnemyPlanning、BattleFacadeAdapter、AdventureContent 引用本文件的声明，
            主要使用 ContentProvider 中的声明。
  说    明：具体实现位于 Dragon.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_DRAGON_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_DRAGON_H_

#include <cstddef>
#include <cstdint>

#include "Core/Contracts/ContentProvider.h"

namespace cts::content {

// 最终巨龙不占阶段 Boss 或普通遭遇的名额。两条生命共用同一实体和策略。
/***************************************************************************
  类型名称：DragonMove
  功    能：区分巨龙移动的取值。
  说    明：取值包括 G1、G2、G3、G4、W1 等。
 ***************************************************************************/
enum class DragonMove : std::uint32_t {
  G1 = 701,
  G2 = 702,
  G3 = 703,
  G4 = 704,
  W1 = 711,
  W2 = 712,
  W3 = 713,
  W4 = 714,
  W5 = 715
};

/***************************************************************************
  函数名称：DragonDefinition
  功    能：取得巨龙定义。
  输入参数：playerCount：参与人数。
  返 回 值：敌人属性和行动配置指针。
  说    明：用于游戏内容中的定义最终巨龙的行动及决策策略。
 ***************************************************************************/
const battle::EnemyDefinition* DragonDefinition(std::size_t playerCount);
/***************************************************************************
  函数名称：FindDragonPolicy
  功    能：查找巨龙策略。
  输入参数：id：待定位的敌人策略编号。
  返 回 值：I敌人策略指针。
  说    明：用于游戏内容中的定义最终巨龙的行动及决策策略。
 ***************************************************************************/
const battle::IEnemyPolicy* FindDragonPolicy(battle::EnemyPolicyId id);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_DRAGON_H_
