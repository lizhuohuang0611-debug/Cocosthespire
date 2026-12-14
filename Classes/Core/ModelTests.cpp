#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test
{

    bool runModelTests()
    {

        using namespace cts::battle;

        bool passed = true;

        // 1. 创建战斗
        BattleState state;

        state.stamp.battle = BattleId{1};
        state.stamp.round = 1;
        state.phase = BattlePhase::PlayerAction;

        // 2. 创建玩家1
        PlayerState player1;

        player1.player = PlayerId{1};
        player1.entity = EntityId{101};
        player1.hp = 50;
        player1.maxHp = 50;
        player1.energy = 3;

        // 3. 创建玩家2
        PlayerState player2;

        player2.player = PlayerId{2};
        player2.entity = EntityId{102};
        player2.hp = 40;
        player2.maxHp = 40;
        player2.energy = 3;

        // 4. 创建敌人
        EnemyState enemy;

        enemy.entity = EntityId{201};
        enemy.hp = 40;
        enemy.maxHp = 40;

        // 5. 将对象加入战斗
        state.players.push_back(player1);
        state.players.push_back(player2);
        state.enemies.push_back(enemy);

        // 6. 检查人数
        passed = check(
                     state.players.size() == 2,
                     "Two players created") &&
                 passed;

        passed = check(
                     state.enemies.size() == 1,
                     "One enemy created") &&
                 passed;

        // 7. 查找玩家
        auto *p = state.findPlayer(PlayerId{1});

        passed = check(
                     p != nullptr && p->hp == 50,
                     "Player lookup") &&
                 passed;

        // 8. 查找敌人
        auto *e = state.findEnemy(EntityId{201});

        passed = check(
                     e != nullptr && e->hp == 40,
                     "Enemy lookup") &&
                 passed;

        // 9. 查找不存在的对象
        passed = check(
                     state.findPlayer(PlayerId{99}) == nullptr,
                     "Missing player lookup") &&
                 passed;

        passed = check(
                     state.findEnemy(EntityId{999}) == nullptr,
                     "Missing enemy lookup") &&
                 passed;

        // 10. 检查玩家之间的数据独立性
        if (p != nullptr)
        {
            p->energy = 2;
        }

        passed = check(
                     state.players[0].energy == 2 &&
                         state.players[1].energy == 3,
                     "Independent player energy") &&
                 passed;

        // 11. 检查存活状态
        if (e != nullptr)
        {
            e->hp = 0;
        }

        passed = check(
                     e != nullptr && !e->isAlive(),
                     "Zero HP means dead") &&
                 passed;

        // 12. 检查只读查找
        const BattleState &readOnlyState = state;

        passed = check(
                     readOnlyState.findPlayer(PlayerId{2}) != nullptr,
                     "Const player lookup") &&
                 passed;

        return passed;
    }

}