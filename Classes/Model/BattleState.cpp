/***************************************************************************
  文件名称：BattleState.cpp
  功    能：按玩家身份或敌人实体编号查找本场对象。
  调用关系：ActionContext、ActionExecutor、ChoiceActions 引用本文件的实现。
  说    明：逐项匹配编号，避免将身份编号直接用作容器下标。
 ***************************************************************************/
#include "Model/BattleState.h"

namespace cts::battle {

/***************************************************************************
  函数名称：BattleState::findPlayer
  功    能：按玩家 ID 查找战斗席位。
  输入参数：id：玩家身份编号。
  返 回 值：指向玩家的可写指针，未找到时返回 nullptr。
  说    明：顺序遍历 players，匹配后返回元素地址。容器重新分配后须重新查找。
 ***************************************************************************/
PlayerState *BattleState::findPlayer(PlayerId id) {
  for (auto &player : players) {
    if (player.player == id) {
      return &player;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：BattleState::findPlayer
  功    能：按玩家 ID 查找战斗席位。
  输入参数：id：玩家身份编号。
  返 回 值：指向玩家的只读指针，未找到时返回 nullptr。
  说    明：顺序遍历 players，匹配后返回元素地址。容器重新分配后须重新查找。
 ***************************************************************************/
const PlayerState *BattleState::findPlayer(PlayerId id) const {
  for (const auto &player : players) {
    if (player.player == id) {
      return &player;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：BattleState::findEnemy
  功    能：按实体 ID 查找敌人。
  输入参数：id：敌人实体编号。
  返 回 值：指向敌人的可写指针，未找到时返回 nullptr。
  说    明：顺序遍历 enemies，匹配后返回元素地址。容器重新分配后须重新查找。
 ***************************************************************************/
EnemyState *BattleState::findEnemy(EntityId id) {
  for (auto &enemy : enemies) {
    if (enemy.entity == id) {
      return &enemy;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：BattleState::findEnemy
  功    能：按实体 ID 查找敌人。
  输入参数：id：敌人实体编号。
  返 回 值：指向敌人的只读指针，未找到时返回 nullptr。
  说    明：顺序遍历 enemies，匹配后返回元素地址。容器重新分配后须重新查找。
 ***************************************************************************/
const EnemyState *BattleState::findEnemy(EntityId id) const {
  for (const auto &enemy : enemies) {
    if (enemy.entity == id) {
      return &enemy;
    }
  }
  return nullptr;
}

}  // namespace cts::battle
