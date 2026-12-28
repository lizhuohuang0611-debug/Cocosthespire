/***************************************************************************
  文件名称：ModelTests.cpp
  功    能：检查战斗数据模型及实体查询。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 Ids、BattleTypes、EnemyState 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include "Model/BattleState.h"

#include "Common/Ids.h"
#include "Core/Contracts/BattleTypes.h"
#include "Model/EnemyState.h"
#include "Model/PlayerState.h"
#include "TestSupport.h"

namespace cts::test {

// 无需启动 Cocos2d-x 或执行行为，即可验证基础数据模型。
/***************************************************************************
  函数名称：runModelTests
  功    能：执行模型测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 check、state.findPlayer、state.findEnemy。
 ***************************************************************************/
bool runModelTests() {
  using battle::BattleId;
  using battle::BattlePhase;
  using battle::BattleState;
  using battle::EnemyState;
  using battle::EntityId;
  using battle::PlayerId;
  using battle::PlayerState;

  bool passed = true;

  // 直接构造数据固定的测试战斗。正常游戏流程中，
  // 后续将由 BattleSystem::start() 取代手动初始化。
  BattleState state;
  state.stamp.battle = BattleId{1};
  state.stamp.round = 1;
  state.phase = BattlePhase::PlayerAction;

  PlayerState player1;
  player1.player = PlayerId{1};
  player1.entity = EntityId{101};
  player1.hp = 50;
  player1.maxHp = 50;
  player1.energy = 3;

  PlayerState player2;
  player2.player = PlayerId{2};
  player2.entity = EntityId{102};
  player2.hp = 40;
  player2.maxHp = 40;
  player2.energy = 3;

  EnemyState enemy;
  enemy.entity = EntityId{201};
  enemy.hp = 40;
  enemy.maxHp = 40;

  // vector 按值持有初始对象的副本。应先完成所有插入操作，
  // 再获取指针；之后的内存重新分配可能导致指针失效。
  state.players.push_back(player1);
  state.players.push_back(player2);
  state.enemies.push_back(enemy);

  // 先执行当前检查，再与此前的累计结果进行逻辑与运算，
  // 避免此前的失败使后续检查因短路求值而无法执行。
  passed = check(state.players.size() == 2, "Two players created") && passed;
  passed = check(state.enemies.size() == 1, "One enemy created") && passed;

  auto* p = state.findPlayer(PlayerId{1});
  passed = check(p != nullptr && p->hp == 50, "Player lookup") && passed;

  auto* e = state.findEnemy(EntityId{201});
  passed = check(e != nullptr && e->hp == 40, "Enemy lookup") && passed;

  passed = check(state.findPlayer(PlayerId{99}) == nullptr,
                 "Missing player lookup") &&
           passed;
  passed = check(state.findEnemy(EntityId{999}) == nullptr,
                 "Missing enemy lookup") &&
           passed;

  // 修改一名玩家的能量，不应影响另一名玩家的能量。
  if (p != nullptr) {
    p->energy = 2;
  }
  passed = check(state.players[0].energy == 2 && state.players[1].energy == 3,
                 "Independent player energy") &&
           passed;

  // 直接修改 HP 仅用于构造测试条件，并非正式的伤害结算逻辑。
  if (e != nullptr) {
    e->hp = 0;
  }
  passed = check(e != nullptr && !e->isAlive(), "Zero HP means dead") && passed;

  // 通过 const 引用调用查询函数时，将选择只读重载版本。
  const BattleState& read_only_state = state;
  passed = check(read_only_state.findPlayer(PlayerId{2}) != nullptr,
                 "Const player lookup") &&
           passed;

  return passed;
}

}  // namespace cts::test
