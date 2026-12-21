#include "Common/GameSession.h"

#include <algorithm>
#include <exception>
#include <string>
#include <utility>
#include <variant>

#include "Content/BattleContent.h"
#include "Content/CardDescriptions.h"
#include "Content/Characters.h"
#include "Content/Dragon.h"
#include "Content/Maps/StageMap.h"
#include "Content/Monsters.h"
#include "Content/Relics/RelicCatalog.h"
#include "Content/Relics/RelicRegistry.h"

namespace cocosthespire {
namespace {

using battle::CardForm;
using battle::EffectSpec;
using battle::PrimitiveEffect;
using battle::PrimitiveEffectSpec;

NodeType ToNodeType(cts::content::RoomType type)
{
    switch (type)
    {
        case cts::content::RoomType::Monster:
            return NodeType::kBattle;
        case cts::content::RoomType::Event:
            return NodeType::kEvent;
        case cts::content::RoomType::Shop:
            return NodeType::kShop;
        case cts::content::RoomType::Campfire:
            return NodeType::kRest;
        case cts::content::RoomType::Elite:
            return NodeType::kElite;
        case cts::content::RoomType::Chest:
            return NodeType::kTreasure;
        case cts::content::RoomType::Boss:
            return NodeType::kBoss;
        case cts::content::RoomType::Dragon:
            return NodeType::kDragon;
    }
    return NodeType::kBattle;
}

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

const char* StatusName(battle::StatusTypeId id)
{
    switch (static_cast<std::uint32_t>(id))
    {
        case 1:
            return "中毒";
        case 2:
            return "力量";
        case 3:
            return "虚弱";
        case 4:
            return "易伤";
        case 5:
            return "敏捷";
        case 6:
            return "脆弱";
        case 7:
            return "人工制品";
        case 8:
            return "临时力量";
        case 9:
            return "专注";
        case 10:
            return "撕裂";
        case 11:
            return "临时敏捷";
        default:
            return "状态";
    }
}

std::string DescribeEffect(const PrimitiveEffect& effect)
{
    if (const auto* damage = std::get_if<battle::DealDamageSpec>(&effect))
    {
        return "造成 " + std::to_string(damage->amount) + " 点伤害";
    }
    if (const auto* direct = std::get_if<battle::DirectDamageSpec>(&effect))
    {
        return "造成 " + std::to_string(direct->amount) + " 点直接伤害";
    }
    if (const auto* block = std::get_if<battle::GainBlockSpec>(&effect))
    {
        return "获得 " + std::to_string(block->amount) + " 点格挡";
    }
    if (const auto* draw = std::get_if<battle::DrawCardsSpec>(&effect))
    {
        return "抽 " + std::to_string(draw->count) + " 张牌";
    }
    if (const auto* status = std::get_if<battle::ApplyStatusSpec>(&effect))
    {
        return std::string("施加 ") + std::to_string(status->stacks) + " 层" +
               StatusName(status->status);
    }
    if (const auto* remove = std::get_if<battle::RemoveStatusSpec>(&effect))
    {
        return std::string("移除") + StatusName(remove->status);
    }
    if (const auto* hp = std::get_if<battle::PayHpSpec>(&effect))
    {
        return "失去 " + std::to_string(hp->amount) + " 点生命";
    }
    if (const auto* heal = std::get_if<battle::HealSpec>(&effect))
    {
        return "恢复 " + std::to_string(heal->amount) + " 点生命";
    }
    if (const auto* energy = std::get_if<battle::GainEnergySpec>(&effect))
    {
        return "获得 " + std::to_string(energy->amount) + " 点能量";
    }
    if (std::holds_alternative<battle::RequestChoiceSpec>(effect))
    {
        return "选择一张牌";
    }
    if (std::holds_alternative<battle::MoveChosenCardsSpec>(effect))
    {
        return "";
    }
    if (const auto* adjust = std::get_if<battle::AdjustNormalDrawSpec>(&effect))
    {
        return "下回合抽牌 " + std::to_string(adjust->delta);
    }
    return "";
}

std::string DescribeCard(const battle::CardDefinition& definition, const CardForm& form)
{
    std::vector<std::string> parts;
    for (const auto& spec : form.effects)
    {
        if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&spec))
        {
            const std::string text = DescribeEffect(primitive->effect);
            if (!text.empty())
            {
                parts.push_back(text);
            }
        }
    }
    if (form.exhaustOnPlay)
    {
        parts.push_back("消耗");
    }
    if (form.retain)
    {
        parts.push_back("保留");
    }
    if (parts.empty())
    {
        return "（效果见正式卡牌数据）";
    }
    std::string text;
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        if (i != 0)
        {
            text += "；";
        }
        text += parts[i];
    }
    (void)definition;
    return text;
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

CardData ToCardData(const cts::content::CardInfo& info, bool upgraded)
{
    CardData data;
    data.definition_id = static_cast<std::uint32_t>(info.id);
    data.id = std::to_string(data.definition_id);
    data.name = std::string(info.name);
    data.type = ToCardType(info.kind);
    data.rarity = ToCardRarity(info.rarity);
    data.upgraded = upgraded;
    if (info.playable.has_value())
    {
        const CardForm& form = upgraded && info.playable->upgraded.has_value()
                                   ? *info.playable->upgraded
                                   : info.playable->base;
        data.cost = form.energyCost;
        data.damage = DamageOf(form);
        data.target = TargetOf(form);
        data.exhaust = form.exhaustOnPlay;
        data.description = cts::content::DescribeCard(info.id, upgraded);
    }
    else
    {
        data.cost = info.baseCost.value_or(0);
        data.target = TargetType::kNone;
        data.description = "（此形态暂未接入战斗）";
    }
    return data;
}

CharacterId ToCharacterId(cts::battle::CharacterDefinitionId id)
{
    switch (static_cast<std::uint32_t>(id))
    {
        case 2:
            return CharacterId::kSilent;
        case 3:
            return CharacterId::kRonin;
        default:
            return CharacterId::kIronclad;
    }
}

CharacterData ToCharacterData(const cts::content::CharacterInfo& hero)
{
    CharacterData data;
    data.definition_id = static_cast<std::uint32_t>(hero.id);
    data.id = ToCharacterId(hero.id);
    data.name = std::string(hero.name);
    data.max_hp = hero.definition ? hero.definition->baseMaxHp : 80;
    data.starting_relic = std::string(hero.relicName);
    switch (data.id)
    {
        case CharacterId::kSilent:
            data.title = "静默猎手";
            data.mechanic = "以毒和敏捷消耗敌人，蛇之戒指让开局多抽两张牌。";
            break;
        case CharacterId::kRonin:
            data.title = "浪人";
            data.mechanic = "在预备与专注之间切换，心眼会在未受伤的回合补充手牌。";
            break;
        default:
            data.title = "铁甲战士";
            data.mechanic = "力量与格挡并重，燃烧之血在战斗胜利后恢复生命。";
            break;
    }
    if (hero.definition.has_value())
    {
        for (const auto& entry : hero.definition->starterDeck)
        {
            const auto* info = cts::content::FindCardInfo(entry.definition);
            if (info != nullptr)
            {
                data.starting_deck.push_back(ToCardData(*info, entry.upgraded));
            }
        }
    }
    return data;
}

std::string EnemyDisplayName(cts::battle::EnemyDefinitionId id)
{
    if (const auto* monster = cts::content::MonsterForDefinition(id))
    {
        return std::string(monster->name);
    }
    for (const auto& boss : cts::content::StageBosses())
    {
        if (boss.solo.id == id || boss.duo.id == id)
        {
            return std::string(boss.name);
        }
    }
    for (const auto* dragon : {cts::content::DragonDefinition(1), cts::content::DragonDefinition(2)})
    {
        if (dragon != nullptr && dragon->id == id)
        {
            return "巨龙";
        }
    }
    return "敌人";
}

} // namespace

const MapNode* RunMap::Find(int id) const
{
    for (const auto& node : nodes_)
    {
        if (node.id == id)
        {
            return &node;
        }
    }
    return nullptr;
}

std::vector<int> RunMap::AvailableNodes(int current_id) const
{
    std::vector<int> result;
    if (current_id < 0)
    {
        for (const auto& node : nodes_)
        {
            if (node.floor == 1)
            {
                result.push_back(node.id);
            }
        }
        return result;
    }
    const MapNode* current = Find(current_id);
    if (current != nullptr)
    {
        result = current->next;
    }
    return result;
}

GameSession& GameSession::Get()
{
    static GameSession session;
    return session;
}

CharacterData GameSession::BuildCharacterData(std::uint32_t definition_id)
{
    const auto* hero = cts::content::FindCharacterInfo(
        static_cast<battle::CharacterDefinitionId>(definition_id));
    return hero == nullptr ? CharacterData() : ToCharacterData(*hero);
}

CardData GameSession::BuildCardData(battle::DeckEntry entry)
{
    const auto* info = cts::content::FindCardInfo(entry.definition);
    return info == nullptr ? CardData() : ToCardData(*info, entry.upgraded);
}

void GameSession::StartNewRun(const CharacterData& character, unsigned seed,
                              std::optional<cts::content::AncientResult> ancient)
{
    Reset();
    character_ = character;
    seed_ = seed;
    random_ = std::make_unique<UiRandom>(static_cast<std::uint64_t>(seed) * 0x9E3779B97F4A7C15ULL +
                                         0x5DEECE66DULL);
    auto stage = cts::content::GenerateStageMap(1, seed);
    if (!stage)
    {
        return;
    }
    try
    {
        cts::content::AdventureSeat seat;
        seat.player = battle::PlayerId{1};
        seat.character = static_cast<battle::CharacterDefinitionId>(character.definition_id);
        seat.ancient = std::move(ancient);
        run_ = std::make_unique<cts::content::AdventureRun>(
            std::vector<cts::content::AdventureSeat>{seat}, std::move(*stage), seed);
        battle_client_ = std::make_unique<cts::content::AdventureBattleClient>(*run_,
                                                                              battle::PlayerId{1});
    }
    catch (const std::exception&)
    {
        battle_client_.reset();
        run_.reset();
        return;
    }
    current_node_ = -1;
    next_battle_id_ = 1;
    active_battle_.reset();
    finished_battle_.reset();
    cards_played_ = 0;
    damage_dealt_ = 0;
    RefreshCaches();
}

void GameSession::Reset()
{
    battle_client_.reset();
    run_.reset();
    random_.reset();
    character_ = CharacterData();
    map_.SetNodes({});
    deck_.clear();
    relics_.clear();
    seed_ = 0;
    current_node_ = -1;
    next_battle_id_ = 1;
    active_battle_.reset();
    finished_battle_.reset();
    cards_played_ = 0;
    damage_dealt_ = 0;
}

void GameSession::RefreshCaches()
{
    if (!run_)
    {
        map_.SetNodes({});
        deck_.clear();
        relics_.clear();
        return;
    }

    const auto& stage_map = run_->Rooms().Rooms().Map();
    std::vector<MapNode> nodes;
    nodes.reserve(stage_map.nodes.size());
    for (std::size_t i = 0; i < stage_map.nodes.size(); ++i)
    {
        const auto& source = stage_map.nodes[i];
        MapNode node;
        node.id = static_cast<int>(i);
        node.floor = source.floor;
        node.column = source.column - 1;
        node.type = ToNodeType(source.type);
        node.next.reserve(source.next.size());
        for (const auto next : source.next)
        {
            node.next.push_back(static_cast<int>(next));
        }
        node.cleared = run_->Rooms().Rooms().Visited(i).has_value() &&
                       static_cast<int>(i) != current_node_;
        nodes.push_back(std::move(node));
    }
    map_.SetNodes(std::move(nodes));

    deck_.clear();
    relics_.clear();
    const auto& players = run_->Resources().Players();
    if (!players.empty())
    {
        for (const auto& entry : players.front().deck)
        {
            const auto* info = cts::content::FindCardInfo(entry.definition);
            if (info != nullptr)
            {
                deck_.push_back(ToCardData(*info, entry.upgraded));
            }
        }
    }
    if (const auto* assets = run_->Resources().Assets(battle::PlayerId{1}))
    {
        for (const auto id : assets->acquisitionOrder)
        {
            if (const auto* record = cts::content::LookupRelic(id))
            {
                relics_.push_back(std::string(record->name));
            }
        }
    }
}

int GameSession::hp() const
{
    if (!run_ || run_->Resources().Players().empty())
    {
        return 0;
    }
    return run_->Resources().Players().front().hp;
}

int GameSession::max_hp() const
{
    if (!run_ || run_->Resources().Players().empty())
    {
        return 0;
    }
    return run_->Resources().Players().front().maxHp;
}

int GameSession::gold() const
{
    if (!run_ || run_->Resources().Players().empty())
    {
        return 0;
    }
    return run_->Resources().Players().front().gold;
}

int GameSession::floor_number() const
{
    const MapNode* node = map_.Find(current_node_);
    return node == nullptr ? 0 : node->floor;
}

int GameSession::act() const
{
    if (!run_)
    {
        return 0;
    }
    return run_->Rooms().Rooms().Map().stage - 1;
}

int GameSession::normal_battles() const
{
    if (!run_)
    {
        return 0;
    }
    return run_->Rooms().Rooms().NormalBattles();
}

bool GameSession::IsFinalMap() const
{
    return run_ != nullptr && run_->Rooms().Rooms().Map().stage == 4;
}

bool GameSession::IsDead() const
{
    return hp() <= 0;
}

NodeType GameSession::current_node_type() const
{
    if (run_ && current_node_ >= 0)
    {
        const auto room = run_->Rooms().Rooms().Visited(static_cast<cts::content::MapNodeId>(current_node_));
        if (room)
        {
            return ToNodeType(room->type);
        }
    }
    const MapNode* node = map_.Find(current_node_);
    return node == nullptr ? NodeType::kBattle : node->type;
}

std::optional<cts::content::RoomResult> GameSession::EnterNode(int id)
{
    if (!run_ || id < 0)
    {
        return std::nullopt;
    }
    std::optional<cts::content::RoomResult> room;
    try
    {
        room = run_->Enter(static_cast<cts::content::MapNodeId>(id));
    }
    catch (const std::exception&)
    {
        return std::nullopt;
    }
    if (!room)
    {
        return std::nullopt;
    }
    current_node_ = id;
    RefreshCaches();
    return room;
}

bool GameSession::BeginBattle()
{
    if (!run_ || !battle_client_ || active_battle_ || !run_->Rooms().Rooms().Current())
    {
        return false;
    }
    const battle::BattleId id{next_battle_id_++};
    const std::uint64_t battle_seed =
        (static_cast<std::uint64_t>(seed_) << 32) ^
        (static_cast<std::uint64_t>(id) * 0x9E3779B97F4A7C15ULL) ^ 0xA5A5A5A5ULL;
    battle::BattleStartResult result;
    try
    {
        result = battle_client_->start(id, battle_seed);
    }
    catch (const std::exception&)
    {
        return false;
    }
    if (result.error || result.update.stopped || !result.update.frame)
    {
        return false;
    }
    active_battle_ = id;
    finished_battle_.reset();
    return true;
}

bool GameSession::FinishBattle()
{
    if (!run_ || !battle_client_ || !active_battle_)
    {
        return false;
    }
    std::optional<cts::content::BattleSettlement> settlement;
    try
    {
        settlement = battle_client_->finish(*active_battle_);
    }
    catch (const std::exception&)
    {
        return false;
    }
    if (!settlement)
    {
        return false;
    }
    finished_battle_ = active_battle_;
    active_battle_.reset();
    RefreshCaches();
    return true;
}

std::optional<cts::content::AdventureCardOffer> GameSession::OpenCardRewards()
{
    if (!run_ || !finished_battle_ || !random_)
    {
        return std::nullopt;
    }
    cts::content::RewardOptions options;
    const NodeType type = current_node_type();
    if (type != NodeType::kBoss && type != NodeType::kDragon && type != NodeType::kEvent &&
        random_->uniformIndex(3) == 0)
    {
        options.rarity = cts::content::Rarity::Uncommon;
    }
    return run_->OpenCards(*finished_battle_, battle::PlayerId{1}, *random_, options);
}

bool GameSession::ChooseCard(std::optional<std::size_t> selected)
{
    if (!run_ || !finished_battle_)
    {
        return false;
    }
    if (!run_->ChooseCard(*finished_battle_, battle::PlayerId{1}, selected))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

std::optional<cts::content::RelicOffer> GameSession::OpenRelics()
{
    if (!run_)
    {
        return std::nullopt;
    }
    return run_->OpenRelics(battle::PlayerId{1});
}

bool GameSession::ChooseRelic(std::optional<std::size_t> slot)
{
    if (!run_)
    {
        return false;
    }
    const auto current = run_->Rooms().Rooms().Current();
    if (!current)
    {
        return false;
    }
    const int stage = run_->Rooms().Rooms().Map().stage;
    if (!run_->ChooseRelic(battle::PlayerId{1}, stage, *current, slot))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

std::optional<cts::content::BossRelicOffer> GameSession::OpenBossRelics()
{
    if (!run_)
    {
        return std::nullopt;
    }
    return run_->OpenBossRelics(battle::PlayerId{1});
}

bool GameSession::ChooseBossRelic(battle::RelicDefinitionId id,
                                  const std::vector<std::size_t>& targets)
{
    if (!run_)
    {
        return false;
    }
    const auto offer = run_->OpenBossRelics(battle::PlayerId{1});
    if (!offer)
    {
        return false;
    }
    if (!run_->ChooseBossRelic(battle::PlayerId{1}, offer->boss, id, targets))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

std::optional<cts::content::ShopStock> GameSession::OpenShopStock() const
{
    if (!run_)
    {
        return std::nullopt;
    }
    return run_->Stock(battle::PlayerId{1});
}

bool GameSession::BuyShopCard(std::size_t slot)
{
    if (!run_)
    {
        return false;
    }
    const auto& rooms = run_->Rooms().Rooms();
    const auto node = rooms.Current();
    if (!node)
    {
        return false;
    }
    if (!run_->BuyCard(battle::PlayerId{1}, rooms.Map().stage, *node, slot))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

bool GameSession::BuyShopPotion(std::size_t slot, std::optional<std::size_t> replace)
{
    if (!run_)
    {
        return false;
    }
    const auto& rooms = run_->Rooms().Rooms();
    const auto node = rooms.Current();
    if (!node)
    {
        return false;
    }
    if (!run_->BuyPotion(battle::PlayerId{1}, rooms.Map().stage, *node, slot, replace))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

std::optional<int> GameSession::ShopRemovalPrice() const
{
    if (!run_)
    {
        return std::nullopt;
    }
    return run_->RemovalPrice(battle::PlayerId{1});
}

bool GameSession::RemoveShopCard(std::size_t deck_index)
{
    if (!run_)
    {
        return false;
    }
    const auto& rooms = run_->Rooms().Rooms();
    const auto node = rooms.Current();
    if (!node)
    {
        return false;
    }
    if (!run_->RemoveAtShop(battle::PlayerId{1}, rooms.Map().stage, *node, deck_index))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

bool GameSession::ShopMember() const
{
    if (!run_)
    {
        return false;
    }
    const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
    return assets != nullptr && assets->relics.count(cts::content::ShopRelic(9)) != 0;
}

std::vector<cts::content::PotionId> GameSession::held_potions() const
{
    if (!run_)
    {
        return {};
    }
    const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
    return assets == nullptr ? std::vector<cts::content::PotionId>{} : assets->potions.held();
}

int GameSession::potion_capacity() const
{
    if (!run_)
    {
        return 0;
    }
    const auto* assets = run_->Resources().Assets(battle::PlayerId{1});
    return assets == nullptr ? 0 : static_cast<int>(assets->potions.capacity());
}

bool GameSession::UsePotionOutsideBattle(std::size_t slot)
{
    if (!run_)
    {
        return false;
    }
    if (!run_->UsePotionOutsideBattle(battle::PlayerId{1}, slot))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

bool GameSession::AdvanceStage()
{
    if (!run_)
    {
        return false;
    }
    const int stage = run_->Rooms().Rooms().Map().stage;
    if (stage >= 4)
    {
        return false;
    }
    auto next = cts::content::GenerateStageMap(stage + 1, seed_);
    if (!next)
    {
        return false;
    }
    if (!run_->AdvanceStage(std::move(*next)))
    {
        return false;
    }
    current_node_ = -1;
    finished_battle_.reset();
    RefreshCaches();
    return true;
}

bool GameSession::Camp(cts::content::CampAction action, std::optional<std::size_t> target)
{
    if (!run_)
    {
        return false;
    }
    if (!run_->Camp(battle::PlayerId{1}, action, target))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

bool GameSession::Vote(std::size_t option)
{
    if (!run_)
    {
        return false;
    }
    return run_->Vote(battle::PlayerId{1}, option);
}

bool GameSession::SettleEvent()
{
    if (!run_)
    {
        return false;
    }
    if (!run_->SettleEvent())
    {
        return false;
    }
    RefreshCaches();
    return true;
}

bool GameSession::SettleEventWithTargets(const cts::content::EventTargets& targets,
                                         const cts::content::EventRelicTargets& trade_ins)
{
    if (!run_)
    {
        return false;
    }
    if (!run_->SettleEvent(targets, trade_ins))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

const cts::content::EventRoom* GameSession::current_event() const
{
    if (!run_)
    {
        return nullptr;
    }
    return run_->Rooms().Current();
}

std::vector<battle::DeckEntry> GameSession::EventCardOffer(std::size_t group) const
{
    if (!run_)
    {
        return {};
    }
    const auto* event = run_->Rooms().Current();
    if (event == nullptr)
    {
        return {};
    }
    const auto* offer = run_->Resources().EventOffer(event->id, battle::PlayerId{1}, group);
    return offer == nullptr ? std::vector<battle::DeckEntry>{} : *offer;
}

bool GameSession::ChooseEventCard(std::size_t group, std::optional<std::size_t> selected)
{
    if (!run_)
    {
        return false;
    }
    const auto* event = run_->Rooms().Current();
    if (event == nullptr)
    {
        return false;
    }
    if (!run_->ChooseEventCard(event->id, battle::PlayerId{1}, group, selected))
    {
        return false;
    }
    RefreshCaches();
    return true;
}

std::vector<std::string> GameSession::current_enemy_names() const
{
    std::vector<std::string> names;
    if (!run_)
    {
        return names;
    }
    const auto lineup = cts::content::CurrentEnemies(run_->Rooms().Rooms(), 1);
    if (!lineup)
    {
        return names;
    }
    for (const auto id : *lineup)
    {
        names.push_back(EnemyDisplayName(id));
    }
    return names;
}

} // namespace cocosthespire
