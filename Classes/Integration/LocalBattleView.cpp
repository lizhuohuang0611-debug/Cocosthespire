#include "Integration/LocalBattleView.h"

#include <utility>
#include <variant>

#include "Integration/TestContent.h"

namespace cocosthespire {

LocalBattleView::LocalBattleView(const battle::ContentRegistry& content,
                                 const battle::BattleSetup& setup)
    : content_(content), client_(content, setup.players.empty() ? battle::PlayerId{}
                                                                : setup.players.front().player)
{
    if (setup.players.empty())
    {
        start_error_ = "BattleSetup has no players";
        return;
    }
    const battle::BattleStartResult result = client_.start(setup);
    if (result.error)
    {
        start_error_ = "BattleSystem start failed: " +
                       std::to_string(static_cast<int>(*result.error));
        return;
    }
    started_ = true;
}

battle::CommandId LocalBattleView::submit(battle::BattleViewStamp observed,
                                          battle::BattleCommand command)
{
    return client_.submit(observed, std::move(command));
}

std::optional<battle::BattleSnapshot> LocalBattleView::latestSnapshot() const
{
    return client_.latestSnapshot();
}

std::vector<battle::BattleUpdate> LocalBattleView::pollUpdates()
{
    return client_.pollUpdates();
}

void LocalBattleView::BuildCardCache() const
{
    if (cache_ready_)
    {
        return;
    }
    cache_ready_ = true;

    // 名称/说明/类型来自测试装配表，费用以内容注册表的定义为准。
    for (const auto& spec : integration::TestCardSpecs())
    {
        const battle::CardDefinitionId definition{spec.id};
        const battle::CardDefinition* def = content_.findCard(definition);
        if (def == nullptr)
        {
            continue;
        }

        CardData data;
        data.name = spec.name;
        data.description = spec.description;
        data.type = spec.type;
        data.target = spec.target;
        data.cost = def->base.energyCost;
        data.damage = integration::TestCardDamage(spec.id);
        card_cache_[spec.id] = data;
    }
}

const CardData* LocalBattleView::FindCard(battle::CardDefinitionId definition) const
{
    BuildCardCache();
    const auto it = card_cache_.find(static_cast<std::uint32_t>(definition));
    return it == card_cache_.end() ? nullptr : &it->second;
}

std::string LocalBattleView::EnemyName(battle::EntityId entity) const
{
    return "敌人 " + std::to_string(static_cast<std::uint64_t>(entity));
}

} // namespace cocosthespire
