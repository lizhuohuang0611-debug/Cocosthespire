#include "Integration/AdventureBattleView.h"

#include <string>
#include <utility>
#include <variant>

#include "Common/CardText.h"
#include "Content/CardCatalog.h"

namespace cocosthespire {
namespace {

using battle::CardForm;
using battle::PrimitiveEffect;
using battle::PrimitiveEffectSpec;

CardType ToCardType(cts::content::CardKind kind)
{
    switch (kind)
    {
        case cts::content::CardKind::Attack:
            return CardType::kAttack;
        case cts::content::CardKind::Skill:
            return CardType::kSkill;
        case cts::content::CardKind::Power:
            return CardType::kPower;
        case cts::content::CardKind::Status:
            return CardType::kStatus;
        case cts::content::CardKind::Curse:
            return CardType::kCurse;
    }
    return CardType::kSkill;
}

CardRarity ToCardRarity(cts::content::Rarity rarity)
{
    switch (rarity)
    {
        case cts::content::Rarity::Basic:
            return CardRarity::kBasic;
        case cts::content::Rarity::Common:
            return CardRarity::kCommon;
        case cts::content::Rarity::Uncommon:
            return CardRarity::kUncommon;
        case cts::content::Rarity::Rare:
        case cts::content::Rarity::Ancient:
        case cts::content::Rarity::Special:
            return CardRarity::kRare;
    }
    return CardRarity::kCommon;
}

int DamageOf(const CardForm& form)
{
    for (const auto& spec : form.effects)
    {
        if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&spec))
        {
            if (const auto* damage = std::get_if<battle::DealDamageSpec>(&primitive->effect))
            {
                return damage->amount;
            }
        }
    }
    return 0;
}

TargetType TargetOf(const CardForm& form)
{
    if (form.playTargets.domain == battle::TargetDomain::LivingEnemies &&
        form.playTargets.maxCount > 0)
    {
        return TargetType::kSingleEnemy;
    }
    if (form.playTargets.domain == battle::TargetDomain::Self)
    {
        return TargetType::kSelf;
    }
    for (const auto& spec : form.effects)
    {
        if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&spec))
        {
            if (primitive->targets == battle::TargetBinding::AllLivingEnemies)
            {
                return TargetType::kAllEnemies;
            }
        }
    }
    return TargetType::kNone;
}

} // namespace

AdventureBattleView::AdventureBattleView(cts::content::AdventureBattleClient& client,
                                         const std::vector<std::string>& enemy_names)
    : client_(client)
{
    BuildEnemyNames(enemy_names);
}

void AdventureBattleView::BuildEnemyNames(const std::vector<std::string>& names)
{
    const auto snapshot = client_.latestSnapshot();
    if (!snapshot)
    {
        return;
    }
    for (std::size_t i = 0; i < snapshot->enemies.size(); ++i)
    {
        const std::uint64_t entity = static_cast<std::uint64_t>(snapshot->enemies[i].combatant.id);
        if (i < names.size() && !names[i].empty())
        {
            enemy_names_[entity] = names[i];
        }
        else
        {
            enemy_names_[entity] = "敌人 " + std::to_string(i + 1);
        }
    }
}

battle::CommandId AdventureBattleView::submit(battle::BattleViewStamp observed,
                                               battle::BattleCommand command)
{
    return client_.submit(observed, std::move(command));
}

std::optional<battle::BattleSnapshot> AdventureBattleView::latestSnapshot() const
{
    return client_.latestSnapshot();
}

std::vector<battle::BattleUpdate> AdventureBattleView::pollUpdates()
{
    return client_.pollUpdates();
}

const CardData* AdventureBattleView::BuildCard(battle::CardDefinitionId definition,
                                                bool upgraded) const
{
    const auto* info = cts::content::FindCardInfo(definition);
    if (info == nullptr)
    {
        return nullptr;
    }
    CardData data;
    data.definition_id = static_cast<std::uint32_t>(info->id);
    data.id = std::to_string(data.definition_id);
    data.name = std::string(info->name);
    data.type = ToCardType(info->kind);
    data.rarity = ToCardRarity(info->rarity);
    data.upgraded = upgraded;
    if (info->playable)
    {
        const CardForm& form = upgraded && info->playable->upgraded.has_value()
                                   ? *info->playable->upgraded
                                   : info->playable->base;
        data.cost = form.energyCost;
        data.damage = DamageOf(form);
        data.target = TargetOf(form);
        data.description = DescribeCard(*info, upgraded);
        data.exhaust = form.exhaustOnPlay;
    }
    else
    {
        data.cost = info->baseCost.value_or(0);
        data.target = TargetType::kNone;
        data.description = "（此形态暂未接入战斗）";
    }
    auto& cache = upgraded ? upgraded_card_cache_ : card_cache_;
    return &cache.emplace(data.definition_id, std::move(data)).first->second;
}

const CardData* AdventureBattleView::FindCard(battle::CardDefinitionId definition) const
{
    return FindCardForm(definition, false);
}

const CardData* AdventureBattleView::FindCardForm(battle::CardDefinitionId definition,
                                                   bool upgraded) const
{
    const std::uint32_t key = static_cast<std::uint32_t>(definition);
    auto& cache = upgraded ? upgraded_card_cache_ : card_cache_;
    const auto found = cache.find(key);
    if (found != cache.end())
    {
        return &found->second;
    }
    return BuildCard(definition, upgraded);
}

std::string AdventureBattleView::EnemyName(battle::EntityId entity) const
{
    const auto it = enemy_names_.find(static_cast<std::uint64_t>(entity));
    return it == enemy_names_.end() ? "敌人" : it->second;
}

std::vector<battle::CardView> AdventureBattleView::PileCards(battle::CardZone zone) const
{
    return client_.pileCards(zone);
}

} // namespace cocosthespire
