/***************************************************************************
  文件名称：OnlineBattleView.h
  功    能：把房主/访客网络战斗客户端适配为界面使用的 IBattleViewClient。
  调用关系：联机战斗场景持有 OnlineBattleView，并注入 BattleFacadeAdapter。
  说    明：卡面与敌人名称直接来自正式内容目录与最新权威快照。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_FRAMEWORK_ONLINE_BATTLE_VIEW_H_
#define COCOSTHESPIRE_FRAMEWORK_ONLINE_BATTLE_VIEW_H_

#include <cstdint>
#include <string>
#include <unordered_map>

#include "Common/IBattleViewClient.h"

namespace cocosthespire {

class OnlineBattleView final : public IBattleViewClient
{
public:
    explicit OnlineBattleView(battle::IBattleClient& client);

    battle::CommandId submit(battle::BattleViewStamp observed,
                             battle::BattleCommand command) override;
    std::optional<battle::BattleSnapshot> latestSnapshot() const override;
    std::vector<battle::BattleUpdate> pollUpdates() override;

    const CardData* FindCard(battle::CardDefinitionId definition) const override;
    const CardData* FindCardForm(battle::CardDefinitionId definition, bool upgraded) const override;
    std::string EnemyName(battle::EntityId entity) const override;

private:
    const CardData* BuildCard(battle::CardDefinitionId definition, bool upgraded) const;

    battle::IBattleClient& client_;
    mutable std::unordered_map<std::uint32_t, CardData> card_cache_;
    mutable std::unordered_map<std::uint32_t, CardData> upgraded_card_cache_;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_FRAMEWORK_ONLINE_BATTLE_VIEW_H_
