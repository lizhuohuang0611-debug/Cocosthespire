#pragma once

// C 侧视图客户端接口：在 A 的 IBattleClient 之上补充卡面文本与敌人名称查询。
// 单机 LocalBattleView、原型 MockBattleClient 都实现它，界面只依赖本接口。

#include <string>
#include <vector>

#include "Common/BattleApi.h"
#include "Common/GameTypes.h"

namespace cocosthespire {

class IBattleViewClient : public battle::IBattleClient {
 public:
  virtual const CardData* FindCard(
      battle::CardDefinitionId definition) const = 0;
  virtual const CardData* FindCardForm(battle::CardDefinitionId definition,
                                       bool upgraded) const {
    (void)upgraded;
    return FindCard(definition);
  }
  virtual std::string EnemyName(battle::EntityId entity) const = 0;
  virtual bool EnemyIsBoss(battle::EntityId, int max_hp) const {
    return max_hp >= 100;
  }
  virtual std::vector<battle::CardView> PileCards(battle::CardZone zone) const {
    (void)zone;
    return {};
  }
};

}  // namespace cocosthespire
