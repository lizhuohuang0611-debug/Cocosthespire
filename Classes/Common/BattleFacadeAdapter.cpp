#include "Common/BattleFacadeAdapter.h"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>

#include "Content/CardDescriptions.h"
#include "Core/Contracts/StatusIds.h"
#include "Core/Contracts/ContentTypes.h"

namespace cocosthespire {
namespace {

using battle::EntityId;

StatusType FromStatusId(battle::StatusTypeId id)
{
    // 与 A 的 StatusIds.h 对齐：Poison=1, Strength=2, Weak=3, Vulnerable=4。
    switch (static_cast<std::uint32_t>(id))
    {
        case 1:
            return StatusType::kPoison;
        case 2:
            return StatusType::kStrength;
        case 3:
            return StatusType::kWeak;
        case 4:
            return StatusType::kVulnerable;
        case 5:
            return StatusType::kDexterity;
        case 6:
            return StatusType::kFrail;
        case 7:
            return StatusType::kArtifact;
        case 8:
            return StatusType::kTemporaryStrength;
        case 9:
            return StatusType::kFocus;
        case 10:
            return StatusType::kRend;
        case 11:
            return StatusType::kTemporaryDexterity;
        case 12:
            return StatusType::kIntangible;
        case 13:
            return StatusType::kReplay;
        default:
            return StatusType::kThorns;
    }
}

IntentKind FromIntentKind(battle::IntentKind kind)
{
    switch (kind)
    {
        case battle::IntentKind::Attack:
            return IntentKind::kAttack;
        case battle::IntentKind::Block:
            return IntentKind::kDefend;
        case battle::IntentKind::Status:
            return IntentKind::kDebuff;
        case battle::IntentKind::Special:
            return IntentKind::kBuff;
    }
    return IntentKind::kUnknown;
}

std::string CardLabel(const IBattleViewClient& client, const battle::CardView& card)
{
    const CardData* data = client.FindCardForm(card.definition, card.upgraded);
    if (data == nullptr)
    {
        return "卡牌";
    }
    return data->name + (card.upgraded ? "+" : "");
}

int StatusStacks(const std::vector<battle::StatusView>& statuses, battle::StatusTypeId type)
{
    for (const auto& status : statuses)
    {
        if (status.type == type)
        {
            return status.stacks;
        }
    }
    return 0;
}

int AttackPreviewAmount(const battle::BattleSnapshot& snapshot,
                        const battle::EnemyView& enemy, int base,
                        const battle::PlayerView* target_player)
{
    if (snapshot.players.empty())
    {
        return base;
    }
    const auto& target = target_player != nullptr ? target_player->combatant
                                                   : snapshot.players.front().combatant;
    const int strength = StatusStacks(enemy.combatant.statuses, battle::kStrengthStatus);
    const int temporary =
        StatusStacks(enemy.combatant.statuses, battle::kTemporaryStrengthStatus);
    const int weak = StatusStacks(enemy.combatant.statuses, battle::kWeakStatus);
    const int focus = StatusStacks(enemy.combatant.statuses, battle::kFocusStatus);
    const int vulnerable = StatusStacks(target.statuses, battle::kVulnerableStatus);
    const int rend = StatusStacks(target.statuses, battle::kRendStatus);
    std::int64_t numerator = std::max<std::int64_t>(
        0, static_cast<std::int64_t>(base) + strength + temporary +
               (rend > 0 ? 2 * static_cast<std::int64_t>(focus) : 0));
    std::int64_t denominator = 1;
    if (weak > 0)
    {
        numerator *= 3;
        denominator *= 4;
    }
    if (vulnerable > 0)
    {
        numerator *= 3;
        denominator *= 2;
    }
    return static_cast<int>(numerator / denominator);
}

}  // namespace

BattleFacadeAdapter::BattleFacadeAdapter(std::unique_ptr<IBattleViewClient> client,
                                         battle::PlayerId local_player)
    : client_(std::move(client)), local_player_(local_player)
{
    // 开场帧（初始化阶段、首轮抽牌等）在这里消费掉，否则它们会留在客户端队列里，
    // 第一次出牌时才被 pollUpdates 取回并重播“敌方回合→你的回合”横幅。
    client_->pollUpdates();
    if (const auto snapshot = client_->latestSnapshot())
    {
        ConvertSnapshot(*snapshot);
    }
}

const BattleViewState& BattleFacadeAdapter::GetState() const
{
    if (const auto snapshot = client_->latestSnapshot())
    {
        ConvertSnapshot(*snapshot);
    }
    return view_;
}

const battle::PlayerView* BattleFacadeAdapter::LocalPlayer(
    const battle::BattleSnapshot& snapshot) const
{
    for (const auto& player : snapshot.players)
    {
        if (player.player == local_player_)
        {
            return &player;
        }
    }
    return snapshot.players.empty() ? nullptr : &snapshot.players.front();
}

int BattleFacadeAdapter::ToViewEntity(EntityId id) const
{
    if (id == local_entity_)
    {
        return 0;
    }
    if (IsAllyEntity(id))
    {
        return -1;
    }
    return static_cast<int>(id);
}

bool BattleFacadeAdapter::IsLocalEntity(EntityId id) const
{
    return id == local_entity_;
}

bool BattleFacadeAdapter::IsAllyEntity(EntityId id) const
{
    for (const EntityId ally : ally_entities_)
    {
        if (ally == id)
        {
            return true;
        }
    }
    return false;
}

std::string BattleFacadeAdapter::TargetName(EntityId id) const
{
    if (IsLocalEntity(id))
    {
        return "你";
    }
    if (IsAllyEntity(id))
    {
        return "队友";
    }
    return client_->EnemyName(id);
}

void BattleFacadeAdapter::Poll()
{
    std::vector<battle::BattleUpdate> updates = client_->pollUpdates();
    if (!updates.empty())
    {
        ApplyUpdates(std::move(updates));
        ++revision_;
    }
}

std::uint64_t BattleFacadeAdapter::Revision() const
{
    return revision_;
}

void BattleFacadeAdapter::ConvertSnapshot(const battle::BattleSnapshot& snapshot) const
{
    view_ = BattleViewState();
    const battle::PlayerView* local = LocalPlayer(snapshot);
    if (local == nullptr)
    {
        return;
    }

    const battle::PlayerView& player = *local;
    local_entity_ = player.combatant.id;
    ally_entities_.clear();
    for (const auto& other : snapshot.players)
    {
        if (other.player != player.player)
        {
            ally_entities_.push_back(other.combatant.id);
        }
    }
    view_.player.id = 0;
    view_.player.name = "玩家";
    view_.player.hp = player.combatant.hp;
    view_.player.max_hp = player.combatant.maxHp;
    view_.player.block = player.combatant.block;
    view_.player.energy = player.energy;
    view_.player.max_energy = 3;
    view_.player.alive = player.combatant.hp > 0;
    for (const auto& status : player.combatant.statuses)
    {
        view_.player.statuses.push_back(StatusStack{FromStatusId(status.type), status.stacks});
    }
    for (const auto& other : snapshot.players)
    {
        if (other.player == player.player)
        {
            continue;
        }
        view_.ally.present = true;
        view_.ally.name = "队友";
        view_.ally.hp = other.combatant.hp;
        view_.ally.max_hp = other.combatant.maxHp;
        view_.ally.block = other.combatant.block;
        view_.ally.ready = other.ready;
        view_.ally.alive = other.combatant.hp > 0;
        for (const auto& status : other.combatant.statuses)
        {
            view_.ally.statuses.push_back(StatusStack{FromStatusId(status.type), status.stacks});
        }
        break;
    }

    for (const auto& enemy : snapshot.enemies)
    {
        EnemyView view;
        view.id = ToViewEntity(enemy.combatant.id);
        view.name = client_->EnemyName(enemy.combatant.id);
        view.hp = enemy.combatant.hp;
        view.max_hp = enemy.combatant.maxHp;
        view.block = enemy.combatant.block;
        view.alive = enemy.combatant.hp > 0;
        view.is_boss = view.max_hp >= 100;
        for (const auto& status : enemy.combatant.statuses)
        {
            view.statuses.push_back(StatusStack{FromStatusId(status.type), status.stacks});
        }
        if (enemy.intent && !enemy.intent->previews.empty())
        {
            int attack_hits = 0;
            int first_attack = 0;
            int total_attack = 0;
            bool same_attack = true;
            bool has_attack = false;
            for (const auto& preview : enemy.intent->previews)
            {
                if (preview.kind != battle::IntentKind::Attack)
                {
                    continue;
                }
                const int modified =
                    AttackPreviewAmount(snapshot, enemy, preview.amount, local);
                const int repetitions = std::max(1, static_cast<int>(preview.repetitions));
                if (!has_attack)
                {
                    first_attack = modified;
                    has_attack = true;
                }
                else if (modified != first_attack)
                {
                    same_attack = false;
                }
                total_attack += modified * repetitions;
                attack_hits += repetitions;
            }
            if (has_attack)
            {
                view.intent.kind = IntentKind::kAttack;
                if (same_attack)
                {
                    view.intent.value = first_attack;
                    view.intent.hits = attack_hits;
                }
                else
                {
                    view.intent.value = total_attack;
                    view.intent.hits = 1;
                }
            }
            else
            {
                const battle::IntentPreview& preview = enemy.intent->previews.front();
                view.intent.kind = FromIntentKind(preview.kind);
                view.intent.value = preview.amount;
                view.intent.hits = static_cast<int>(preview.repetitions);
                if (preview.kind == battle::IntentKind::Status && preview.status.has_value())
                {
                    view.intent.text = cts::content::StatusName(*preview.status);
                }
            }
        }
        view_.enemies.push_back(view);
    }

    const bool player_turn = snapshot.phase == battle::BattlePhase::PlayerAction &&
                             !player.ready && !snapshot.outcome && !snapshot.pendingChoice;
    int strength = 0;
    for (const auto& status : player.combatant.statuses)
    {
        if (static_cast<std::uint32_t>(status.type) ==
            static_cast<std::uint32_t>(battle::kStrengthStatus))
        {
            strength = status.stacks;
        }
    }
    for (const auto& card : player.hand)
    {
        CardViewData data;
        data.instance_id = static_cast<int>(card.id);
        data.cost = card.energyCost;
        data.upgraded = card.upgraded;
        data.target = TargetType::kNone;
        data.playable = player_turn && player.energy >= card.energyCost;
        if (const CardData* definition = client_->FindCardForm(card.definition, card.upgraded))
        {
            data.name = definition->name;
            data.description = definition->description;
            data.type = definition->type;
            data.rarity = definition->rarity;
            data.target = definition->target;
            data.damage = definition->damage;
            // 与原版一致：力量加成后的伤害用绿字显示。
            if (definition->damage > 0 && strength > 0)
            {
                data.damage += strength;
                data.damage_modified = true;
            }
        }
        view_.hand.push_back(data);
    }

    view_.pending_choice = PendingChoiceView{};
    if (snapshot.pendingChoice)
    {
        const battle::ChoiceView& choice = *snapshot.pendingChoice;
        const bool owned = choice.owner == player.player;
        PendingChoiceView pending;
        pending.active = true;
        pending.read_only = !owned;
        pending.request_id = static_cast<int>(choice.request);
        pending.min_count = choice.rule.minCount;
        pending.max_count = choice.rule.maxCount;
        pending.card_choice = battle::IsCardChoiceDomain(choice.rule.domain);
        for (const auto& option : choice.options)
        {
            if (const auto* card = std::get_if<battle::CardInstanceId>(&option))
            {
                pending.option_ids.push_back(static_cast<int>(*card));
                std::string label = "卡牌";
                for (const auto& hand_card : player.hand)
                {
                    if (hand_card.id == *card)
                    {
                        if (const CardData* def = client_->FindCardForm(hand_card.definition,
                                                                        hand_card.upgraded))
                        {
                            label = def->name;
                        }
                        break;
                    }
                }
                if (label == "卡牌")
                {
                    for (const auto& card_option : choice.cardOptions)
                    {
                        if (card_option.id == *card)
                        {
                            if (const CardData* def = client_->FindCardForm(
                                    card_option.definition, card_option.upgraded))
                            {
                                label = def->name;
                            }
                            break;
                        }
                    }
                }
                pending.labels.push_back(label);
            }
            else if (const auto* entity = std::get_if<battle::EntityId>(&option))
            {
                pending.option_ids.push_back(static_cast<int>(*entity));
                pending.labels.push_back(TargetName(*entity));
            }
        }
        if (!owned)
        {
            pending.prompt = "等待队友做出选择...";
        }
        else if (pending.card_choice)
        {
            pending.prompt = "选择 " + std::to_string(pending.min_count) + " 张手牌";
        }
        else
        {
            pending.prompt = "选择目标";
        }
        view_.pending_choice = pending;
    }

    view_.draw_pile_size = static_cast<int>(player.piles.draw);
    view_.discard_pile_size = static_cast<int>(player.piles.discard);
    view_.exhaust_pile_size = static_cast<int>(player.piles.exhaust);
    view_.phase = player_turn ? TurnPhase::kPlayerTurn : TurnPhase::kEnemyTurn;
    view_.turn_number = static_cast<int>(snapshot.stamp.round);
    view_.battle_over = snapshot.outcome.has_value();
    view_.victory = snapshot.outcome && *snapshot.outcome == battle::BattleOutcome::Victory;

    if (view_.battle_over)
    {
        view_.phase = TurnPhase::kBattleOver;
    }
    over_ = view_.battle_over;
    victory_ = view_.victory;
}

void BattleFacadeAdapter::AppendBlockDiff(const battle::BattleSnapshot& snapshot)
{
    const battle::PlayerView* local = LocalPlayer(snapshot);
    if (local == nullptr)
    {
        return;
    }
    const int player_block = local->combatant.block;
    if (prev_player_block_ >= 0 && player_block > prev_player_block_)
    {
        events_.push_back(BattleEvent{BattleEventType::kBlockGained, 0, 0,
                                      player_block - prev_player_block_, "获得护盾。"});
    }
    prev_player_block_ = player_block;

    for (const auto& enemy : snapshot.enemies)
    {
        const int id = ToViewEntity(enemy.combatant.id);
        const int block = enemy.combatant.block;
        const auto it = prev_enemy_block_.find(id);
        if (it != prev_enemy_block_.end() && block > it->second)
        {
            events_.push_back(BattleEvent{BattleEventType::kBlockGained, id, id, block - it->second,
                                          "获得护盾。"});
        }
        prev_enemy_block_[id] = block;
    }
}

void BattleFacadeAdapter::AppendEvent(const battle::BattleEvent& event,
                                      const battle::BattleSnapshot& snapshot)
{
    if (const auto* damage = std::get_if<battle::DamageAppliedEvent>(&event.data))
    {
        if (damage->blockAbsorbed > 0)
        {
            events_.push_back(BattleEvent{BattleEventType::kBlockAbsorbed, -1,
                                          ToViewEntity(damage->target), damage->blockAbsorbed,
                                          "护盾抵挡。"});
        }
        if (damage->hpLost > 0)
        {
            const int target = ToViewEntity(damage->target);
            const std::string name = TargetName(damage->target);
            const bool poison = damage->kind == battle::DamageKind::Poison;
            events_.push_back(BattleEvent{
                poison ? BattleEventType::kPoisonTick : BattleEventType::kDamage,
                damage->source ? ToViewEntity(*damage->source) : -1, target, damage->hpLost,
                name + " 受到 " + std::to_string(damage->hpLost) + " 点伤害。"});
        }
        return;
    }
    if (std::holds_alternative<battle::EnemyDiedEvent>(event.data))
    {
        const auto& died = std::get<battle::EnemyDiedEvent>(event.data);
        events_.push_back(BattleEvent{BattleEventType::kDeath, -1, ToViewEntity(died.enemy), 0,
                                      client_->EnemyName(died.enemy) + " 被击败。"});
        return;
    }
    if (const auto* died = std::get_if<battle::PlayerDiedEvent>(&event.data))
    {
        const bool local = died->player == local_player_;
        events_.push_back(BattleEvent{BattleEventType::kDeath, -1, local ? 0 : -1, 0,
                                      local ? "你倒下了。" : "队友倒下了。"});
        return;
    }
    if (std::holds_alternative<battle::PileReshuffledEvent>(event.data))
    {
        events_.push_back(BattleEvent{BattleEventType::kShuffle, 0, -1, 0, "弃牌堆洗入抽牌堆。"});
        return;
    }
    if (const auto* phase = std::get_if<battle::PhaseChangedEvent>(&event.data))
    {
        // 胜利结算阶段不是敌方回合；只有真正的玩家/敌人行动阶段才切换横幅。
        if (phase->phase == battle::BattlePhase::PlayerAction)
        {
            events_.push_back(BattleEvent{BattleEventType::kTurnStart, 0, -1,
                                          static_cast<int>(phase->round), "你的回合开始。"});
        }
        else if (phase->phase == battle::BattlePhase::EnemyAction)
        {
            events_.push_back(BattleEvent{BattleEventType::kTurnEnd, 0, -1,
                                          static_cast<int>(phase->round), "敌方回合开始。"});
        }
        return;
    }
    if (const auto* played = std::get_if<battle::CardPlayedEvent>(&event.data))
    {
        const bool local = played->player == local_player_;
        events_.push_back(BattleEvent{BattleEventType::kLog, 0, -1, 0,
                                      std::string(local ? "你" : "队友") + "打出【" +
                                          CardLabel(*client_, played->card) + "】。"});
        return;
    }
    if (const auto* drawn = std::get_if<battle::CardDrawnEvent>(&event.data))
    {
        events_.push_back(BattleEvent{BattleEventType::kDraw, 0, -1, 1,
                                      "抽到【" + CardLabel(*client_, drawn->card) + "】。"});
        return;
    }
    if (const auto* moved = std::get_if<battle::CardMovedEvent>(&event.data))
    {
        if (moved->from == battle::CardZone::Draw && moved->to == battle::CardZone::Hand)
        {
            // 抽牌已由 CardDrawnEvent 记录。
            return;
        }
        std::string verb = "移动";
        if (moved->to == battle::CardZone::Discard)
        {
            verb = "弃置";
        }
        else if (moved->to == battle::CardZone::Exhaust)
        {
            verb = "消耗";
        }
        else if (moved->to == battle::CardZone::Draw)
        {
            verb = "置于抽牌堆顶";
        }
        else if (moved->to == battle::CardZone::Hand)
        {
            verb = "加入手牌";
        }
        events_.push_back(BattleEvent{BattleEventType::kLog, 0, -1, 0,
                                      "将【" + CardLabel(*client_, moved->card) + "】" + verb +
                                          "。"});
        return;
    }
    if (const auto* changed = std::get_if<battle::StatusChangedEvent>(&event.data))
    {
        const int target = ToViewEntity(changed->target);
        const std::string who = target == 0 ? std::string("你")
                                            : target == -1 ? std::string("队友")
                                                           : client_->EnemyName(changed->target);
        const std::string name = cts::content::StatusName(changed->status);
        if (changed->stacks == 0)
        {
            events_.push_back(
                BattleEvent{BattleEventType::kLog, 0, target, 0, who + "的" + name + "消失。"});
        }
        else
        {
            events_.push_back(BattleEvent{BattleEventType::kLog, 0, target, changed->stacks,
                                          who + "的" + name + "变为 " +
                                              std::to_string(changed->stacks) + " 层。"});
        }
        return;
    }
    if (std::holds_alternative<battle::BattleEndedEvent>(event.data))
    {
        const bool victory = std::get<battle::BattleEndedEvent>(event.data).outcome ==
                             battle::BattleOutcome::Victory;
        events_.push_back(
            BattleEvent{BattleEventType::kLog, 0, -1, 0, victory ? "战斗胜利。" : "战斗失败。"});
        return;
    }
    if (const auto* healed = std::get_if<battle::HpHealedEvent>(&event.data))
    {
        events_.push_back(
            BattleEvent{BattleEventType::kHeal, 0, 0, healed->amount, "恢复生命。"});
        return;
    }
    if (const auto* energy = std::get_if<battle::EnergyGainedEvent>(&event.data))
    {
        events_.push_back(BattleEvent{BattleEventType::kLog, 0, -1, energy->amount,
                                      "获得 " + std::to_string(energy->amount) + " 点能量。"});
        return;
    }
    if (const auto* phase = std::get_if<battle::EnemyPhaseChangedEvent>(&event.data))
    {
        events_.push_back(BattleEvent{BattleEventType::kLog, 0, ToViewEntity(phase->enemy), 0,
                                      "敌人进入第 " + std::to_string(phase->phase) + " 阶段。"});
        return;
    }
    if (const auto* ready = std::get_if<battle::ReadyChangedEvent>(&event.data))
    {
        const bool local = ready->player == local_player_;
        std::string text;
        if (local)
        {
            text = ready->ready ? "你已结束回合，等待队友。" : "你已取消结束回合。";
        }
        else
        {
            text = ready->ready ? "队友已结束回合。" : "队友已取消结束回合。";
        }
        events_.push_back(BattleEvent{BattleEventType::kLog, 0, -1, 0, text});
        return;
    }
    (void)snapshot;
}

void BattleFacadeAdapter::ApplyUpdates(std::vector<battle::BattleUpdate> updates)
{
    for (auto& update : updates)
    {
        if (!update.frame)
        {
            continue;
        }
        for (const auto& event : update.frame->events)
        {
            AppendEvent(event, update.frame->snapshot);
        }
        AppendBlockDiff(update.frame->snapshot);
        ConvertSnapshot(update.frame->snapshot);
    }
}

PlayResult BattleFacadeAdapter::Submit(battle::BattleCommand command)
{
    const auto snapshot = client_->latestSnapshot();
    if (!snapshot)
    {
        return PlayResult::Fail(PlayCardError::kBattleOver, "战斗尚未开始");
    }
    battle::CommandId id{};
    std::vector<battle::BattleUpdate> updates;
    const bool potion_command = std::holds_alternative<battle::UsePotionCommand>(command);
    try
    {
        id = client_->submit(snapshot->stamp, std::move(command));
        updates = client_->pollUpdates();
    }
    catch (const std::exception&)
    {
        return PlayResult::Fail(PlayCardError::kBattleOver, "战斗已经结束");
    }

    PlayResult result = PlayResult::Ok();
    for (const auto& update : updates)
    {
        for (const auto& command_result : update.results)
        {
            if (command_result.key.id != id ||
                command_result.state != battle::CommandState::Rejected)
            {
                continue;
            }
            switch (command_result.error)
            {
                case battle::CommandError::InsufficientEnergy:
                    result = PlayResult::Fail(PlayCardError::kNotEnoughEnergy, "能量不足");
                    break;
                case battle::CommandError::InvalidTarget:
                    result = PlayResult::Fail(PlayCardError::kInvalidTarget, "请选择一名敌人");
                    break;
                case battle::CommandError::CardNotInHand:
                    result = PlayResult::Fail(PlayCardError::kCardNotInHand, "这张牌不在手牌中");
                    break;
                case battle::CommandError::InvalidChoice:
                    // 此分支仅处理出牌回执，不用于选择回应。
                    result = PlayResult::Fail(PlayCardError::kConditionNotMet,
                                              potion_command ? "这瓶药水现在无法使用"
                                                             : "出牌条件不满足");
                    break;
                case battle::CommandError::WrongPhase:
                    result = PlayResult::Fail(PlayCardError::kNotPlayerTurn, "现在不是你的回合");
                    break;
                default:
                    result = PlayResult::Fail(PlayCardError::kBattleOver, "战斗已经结束");
                    break;
            }
        }
    }

    ApplyUpdates(std::move(updates));
    return result;
}

PlayResult BattleFacadeAdapter::PlayCard(int hand_index, int target_enemy_id)
{
    const auto snapshot = client_->latestSnapshot();
    if (!snapshot)
    {
        return PlayResult::Fail(PlayCardError::kBattleOver, "战斗尚未开始");
    }
    const battle::PlayerView* local = LocalPlayer(*snapshot);
    if (local == nullptr)
    {
        return PlayResult::Fail(PlayCardError::kBattleOver, "战斗尚未开始");
    }
    const auto& hand = local->hand;
    if (hand_index < 0 || hand_index >= static_cast<int>(hand.size()))
    {
        return PlayResult::Fail(PlayCardError::kCardNotInHand, "这张牌不在手牌中");
    }

    battle::PlayCardCommand command;
    command.card = hand[static_cast<std::size_t>(hand_index)].id;
    if (target_enemy_id >= 0)
    {
        command.targets.push_back(EntityId{static_cast<std::uint64_t>(target_enemy_id)});
    }
    return Submit(std::move(command));
}

PlayResult BattleFacadeAdapter::EndTurn()
{
    return Submit(battle::EndTurnCommand{});
}

PlayResult BattleFacadeAdapter::UsePotion(int potion_id, int target_enemy_id)
{
    battle::UsePotionCommand command;
    command.potion = battle::PotionDefinitionId{static_cast<std::uint32_t>(potion_id)};
    if (target_enemy_id >= 0)
    {
        command.targets.push_back(EntityId{static_cast<std::uint64_t>(target_enemy_id)});
    }
    return Submit(std::move(command));
}

PlayResult BattleFacadeAdapter::ChooseCards(const std::vector<int>& card_instance_ids)
{
    const auto snapshot = client_->latestSnapshot();
    if (!snapshot || !snapshot->pendingChoice)
    {
        return PlayResult::Fail(PlayCardError::kInvalidTarget, "当前没有等待中的选择");
    }
    if (snapshot->pendingChoice->owner != local_player_)
    {
        return PlayResult::Fail(PlayCardError::kNotPlayerTurn, "等待队友做出选择");
    }
    battle::ChooseCardsCommand command;
    command.request = snapshot->pendingChoice->request;
    for (int id : card_instance_ids)
    {
        command.cards.push_back(battle::CardInstanceId{static_cast<std::uint64_t>(id)});
    }
    return Submit(std::move(command));
}

PlayResult BattleFacadeAdapter::ChooseTargets(const std::vector<int>& entity_ids)
{
    const auto snapshot = client_->latestSnapshot();
    if (!snapshot || !snapshot->pendingChoice)
    {
        return PlayResult::Fail(PlayCardError::kInvalidTarget, "当前没有等待中的选择");
    }
    if (snapshot->pendingChoice->owner != local_player_)
    {
        return PlayResult::Fail(PlayCardError::kNotPlayerTurn, "等待队友做出选择");
    }
    battle::ChooseTargetCommand command;
    command.request = snapshot->pendingChoice->request;
    for (int id : entity_ids)
    {
        command.targets.push_back(battle::EntityId{static_cast<std::uint64_t>(id)});
    }
    return Submit(std::move(command));
}

std::vector<BattleEvent> BattleFacadeAdapter::ConsumeEvents()
{
    std::vector<BattleEvent> events;
    events.swap(events_);
    return events;
}

std::vector<CardViewData> BattleFacadeAdapter::GetPileCards(PileKind pile) const
{
    battle::CardZone zone = battle::CardZone::Draw;
    switch (pile)
    {
        case PileKind::kDraw:
            zone = battle::CardZone::Draw;
            break;
        case PileKind::kDiscard:
            zone = battle::CardZone::Discard;
            break;
        case PileKind::kExhaust:
            zone = battle::CardZone::Exhaust;
            break;
    }
    std::vector<CardViewData> result;
    for (const auto& card : client_->PileCards(zone))
    {
        CardViewData data;
        data.instance_id = static_cast<int>(card.id);
        data.cost = card.energyCost;
        data.upgraded = card.upgraded;
        data.playable = true;
        data.target = TargetType::kNone;
        if (const CardData* definition =
                client_->FindCardForm(card.definition, card.upgraded))
        {
            data.name = definition->name;
            data.description = definition->description;
            data.type = definition->type;
            data.rarity = definition->rarity;
            data.target = definition->target;
            data.damage = definition->damage;
        }
        result.push_back(data);
    }
    return result;
}

bool BattleFacadeAdapter::IsOver() const
{
    return over_;
}

}  // namespace cocosthespire
