#include "Mock/MockBattleFacade.h"

#include <algorithm>
#include <random>

namespace cocosthespire {
namespace {

constexpr int kPlayerId = 0;
constexpr int kHandLimit = 10;

}  // namespace

MockBattleFacade::MockBattleFacade(const std::vector<CardData>& deck, NodeType node_type,
                                   int player_hp, int player_max_hp)
{
    player_hp_ = std::max(1, player_hp);
    player_max_hp_ = std::max(1, player_max_hp);
    draw_pile_ = deck;
    std::mt19937 rng(20261206u);
    std::shuffle(draw_pile_.begin(), draw_pile_.end(), rng);

    int next_id = 100;
    for (const auto& spec : mock::BuildEncounter(node_type))
    {
        EnemyState enemy;
        enemy.spec = spec;
        enemy.id = next_id++;
        enemy.hp = spec.max_hp;
        enemies_.push_back(enemy);
    }

    PushLog("战斗开始。");
    StartPlayerTurn();
    RefreshIntents();
}

void MockBattleFacade::PushEvent(BattleEventType type, int source, int target, int value,
                                 const std::string& text)
{
    BattleEvent event;
    event.type = type;
    event.source_id = source;
    event.target_id = target;
    event.value = value;
    event.text = text;
    events_.push_back(event);
}

void MockBattleFacade::PushLog(const std::string& text)
{
    PushEvent(BattleEventType::kLog, -1, -1, 0, text);
}

void MockBattleFacade::AddStatus(std::vector<StatusStack>& statuses, StatusType type, int amount)
{
    for (auto& stack : statuses)
    {
        if (stack.type == type)
        {
            stack.amount += amount;
            return;
        }
    }
    statuses.push_back(StatusStack{type, amount});
}

int MockBattleFacade::StatusAmount(const std::vector<StatusStack>& statuses, StatusType type) const
{
    for (const auto& stack : statuses)
    {
        if (stack.type == type)
        {
            return stack.amount;
        }
    }
    return 0;
}

void MockBattleFacade::DecayStatuses(std::vector<StatusStack>& statuses)
{
    for (auto& stack : statuses)
    {
        if ((stack.type == StatusType::kVulnerable || stack.type == StatusType::kWeak) &&
            stack.amount > 0)
        {
            --stack.amount;
        }
    }
}

void MockBattleFacade::ShuffleDiscardIntoDraw()
{
    if (discard_pile_.empty())
    {
        return;
    }
    draw_pile_.insert(draw_pile_.end(), discard_pile_.begin(), discard_pile_.end());
    discard_pile_.clear();
    std::mt19937 rng(static_cast<unsigned>(turn_number_ * 7919 + draw_pile_.size()));
    std::shuffle(draw_pile_.begin(), draw_pile_.end(), rng);
    PushEvent(BattleEventType::kShuffle, kPlayerId, -1, static_cast<int>(draw_pile_.size()),
              "弃牌堆洗入抽牌堆。");
}

void MockBattleFacade::DrawCards(int count)
{
    for (int i = 0; i < count; ++i)
    {
        if (static_cast<int>(hand_.size()) >= kHandLimit)
        {
            break;
        }
        if (draw_pile_.empty())
        {
            ShuffleDiscardIntoDraw();
        }
        if (draw_pile_.empty())
        {
            break;
        }
        hand_.push_back(draw_pile_.back());
        draw_pile_.pop_back();
        PushEvent(BattleEventType::kDraw, kPlayerId, -1, 1, "");
    }
}

void MockBattleFacade::StartPlayerTurn()
{
    phase_ = TurnPhase::kPlayerTurn;
    player_block_ = 0;
    energy_ = max_energy_;
    TickPoison(player_statuses_, kPlayerId, true);
    DrawCards(5);
    PushEvent(BattleEventType::kTurnStart, kPlayerId, -1, turn_number_,
              "第 " + std::to_string(turn_number_) + " 回合开始。");
    if (player_hp_ <= 0)
    {
        CheckBattleOver();
    }
}

void MockBattleFacade::RefreshIntents()
{
    for (auto& enemy : enemies_)
    {
        if (!enemy.alive)
        {
            continue;
        }
        IntentView intent;
        const int pattern = enemy.pattern++;
        if (enemy.spec.boss && pattern % 3 == 2)
        {
            intent.kind = IntentKind::kBuff;
            intent.value = enemy.spec.buff;
            intent.text = "强化";
        }
        else if (enemy.spec.defend > 0 && pattern % 2 == 1)
        {
            intent.kind = IntentKind::kDefend;
            intent.value = enemy.spec.defend;
            intent.text = "防御";
        }
        else
        {
            intent.kind = IntentKind::kAttack;
            intent.value = enemy.spec.attack + StatusAmount(enemy.statuses, StatusType::kStrength);
            intent.text = "攻击";
        }
        enemy.intent = intent;
    }
}

void MockBattleFacade::DealDamageToEnemy(EnemyState& enemy, int amount)
{
    if (!enemy.alive)
    {
        return;
    }
    int damage = amount + StatusAmount(player_statuses_, StatusType::kStrength);
    if (StatusAmount(player_statuses_, StatusType::kWeak) > 0)
    {
        damage = static_cast<int>(damage * 0.75f);
    }
    if (StatusAmount(enemy.statuses, StatusType::kVulnerable) > 0)
    {
        damage = static_cast<int>(damage * 1.5f);
    }
    damage = std::max(0, damage);

    const int absorbed = std::min(enemy.block, damage);
    enemy.block -= absorbed;
    const int hp_loss = damage - absorbed;
    enemy.hp = std::max(0, enemy.hp - hp_loss);

    if (absorbed > 0)
    {
        PushEvent(BattleEventType::kBlockAbsorbed, kPlayerId, enemy.id, absorbed,
                  enemy.spec.name + " 的护盾抵挡了 " + std::to_string(absorbed) + " 点伤害。");
    }
    if (hp_loss > 0)
    {
        PushEvent(BattleEventType::kDamage, kPlayerId, enemy.id, hp_loss,
                  "对 " + enemy.spec.name + " 造成 " + std::to_string(hp_loss) + " 点伤害。");
    }
    if (enemy.hp <= 0 && enemy.alive)
    {
        enemy.alive = false;
        PushEvent(BattleEventType::kDeath, kPlayerId, enemy.id, 0, enemy.spec.name + " 被击败。");
    }
}

void MockBattleFacade::DealDamageToPlayer(int amount)
{
    int damage = amount;
    if (StatusAmount(player_statuses_, StatusType::kVulnerable) > 0)
    {
        damage = static_cast<int>(damage * 1.5f);
    }
    damage = std::max(0, damage);

    const int absorbed = std::min(player_block_, damage);
    player_block_ -= absorbed;
    const int hp_loss = damage - absorbed;
    player_hp_ = std::max(0, player_hp_ - hp_loss);

    if (absorbed > 0)
    {
        PushEvent(BattleEventType::kBlockAbsorbed, -1, kPlayerId, absorbed,
                  "护盾抵挡了 " + std::to_string(absorbed) + " 点伤害。");
    }
    if (hp_loss > 0)
    {
        PushEvent(BattleEventType::kDamage, -1, kPlayerId, hp_loss,
                  "你受到 " + std::to_string(hp_loss) + " 点伤害。");
    }
    if (player_hp_ <= 0)
    {
        PushEvent(BattleEventType::kDeath, -1, kPlayerId, 0, "你倒下了。");
    }
}

void MockBattleFacade::TickPoison(std::vector<StatusStack>& statuses, int owner_id,
                                  bool player_owner)
{
    for (auto& stack : statuses)
    {
        if (stack.type != StatusType::kPoison || stack.amount <= 0)
        {
            continue;
        }
        const int damage = stack.amount;
        --stack.amount;
        if (player_owner)
        {
            player_hp_ = std::max(0, player_hp_ - damage);
            PushEvent(BattleEventType::kPoisonTick, -1, kPlayerId, damage,
                      "你受到 " + std::to_string(damage) + " 点中毒伤害。");
        }
        else
        {
            for (auto& enemy : enemies_)
            {
                if (enemy.id != owner_id)
                {
                    continue;
                }
                enemy.hp = std::max(0, enemy.hp - damage);
                PushEvent(BattleEventType::kPoisonTick, -1, enemy.id, damage,
                          enemy.spec.name + " 受到 " + std::to_string(damage) + " 点中毒伤害。");
                if (enemy.hp <= 0 && enemy.alive)
                {
                    enemy.alive = false;
                    PushEvent(BattleEventType::kDeath, -1, enemy.id, 0,
                              enemy.spec.name + " 毒发身亡。");
                }
                break;
            }
        }
    }
}

PlayResult MockBattleFacade::PlayCard(int hand_index, int target_enemy_id)
{
    if (battle_over_)
    {
        return PlayResult::Fail(PlayCardError::kBattleOver, "战斗已经结束");
    }
    if (phase_ != TurnPhase::kPlayerTurn)
    {
        return PlayResult::Fail(PlayCardError::kNotPlayerTurn, "现在不是你的回合");
    }
    if (hand_index < 0 || hand_index >= static_cast<int>(hand_.size()))
    {
        return PlayResult::Fail(PlayCardError::kCardNotInHand, "这张牌不在手牌中");
    }

    const CardData card = hand_[static_cast<size_t>(hand_index)];
    if (energy_ < card.cost)
    {
        return PlayResult::Fail(PlayCardError::kNotEnoughEnergy, "能量不足");
    }

    EnemyState* target = nullptr;
    if (card.target == TargetType::kSingleEnemy)
    {
        for (auto& enemy : enemies_)
        {
            if (enemy.id == target_enemy_id)
            {
                target = &enemy;
                break;
            }
        }
        if (target == nullptr)
        {
            return PlayResult::Fail(PlayCardError::kInvalidTarget, "请选择一名敌人");
        }
        if (!target->alive)
        {
            return PlayResult::Fail(PlayCardError::kTargetDead, "目标已经倒下");
        }
    }

    energy_ -= card.cost;
    PushLog("打出【" + card.name + "】。");

    switch (card.type)
    {
        case CardType::kAttack: {
            if (card.target == TargetType::kAllEnemies)
            {
                for (auto& enemy : enemies_)
                {
                    if (enemy.alive)
                    {
                        DealDamageToEnemy(enemy, card.value);
                    }
                }
            }
            else if (target != nullptr)
            {
                DealDamageToEnemy(*target, card.value);
                if (card.value2 > 0 && target->alive)
                {
                    AddStatus(target->statuses, StatusType::kPoison, card.value2);
                    PushLog(target->spec.name + " 中毒 " + std::to_string(card.value2) + " 层。");
                }
            }
            break;
        }
        case CardType::kSkill: {
            player_block_ += card.value;
            PushEvent(BattleEventType::kBlockGained, kPlayerId, kPlayerId, card.value,
                      "获得 " + std::to_string(card.value) + " 点护盾。");
            if (card.value2 > 0)
            {
                DrawCards(card.value2);
            }
            break;
        }
        case CardType::kPower: {
            AddStatus(player_statuses_, StatusType::kStrength, card.value);
            PushLog("获得 " + std::to_string(card.value) + " 点力量。");
            break;
        }
        default:
            break;
    }

    hand_.erase(hand_.begin() + hand_index);
    if (card.exhaust)
    {
        exhaust_pile_.push_back(card);
        PushEvent(BattleEventType::kDiscard, kPlayerId, -1, 0, "【" + card.name + "】被消耗。");
    }
    else
    {
        discard_pile_.push_back(card);
    }

    CheckBattleOver();
    return PlayResult::Ok();
}

PlayResult MockBattleFacade::EndTurn()
{
    if (battle_over_)
    {
        return PlayResult::Fail(PlayCardError::kBattleOver, "战斗已经结束");
    }
    if (phase_ != TurnPhase::kPlayerTurn)
    {
        return PlayResult::Fail(PlayCardError::kNotPlayerTurn, "敌方正在行动");
    }
    for (const auto& card : hand_)
    {
        discard_pile_.push_back(card);
    }
    hand_.clear();
    PushEvent(BattleEventType::kDiscard, kPlayerId, -1, static_cast<int>(discard_pile_.size()),
              "手牌已弃置。");
    RunEnemyTurn();
    return PlayResult::Ok();
}

void MockBattleFacade::RunEnemyTurn()
{
    phase_ = TurnPhase::kEnemyTurn;
    PushEvent(BattleEventType::kTurnEnd, kPlayerId, -1, turn_number_, "你的回合结束。");

    for (auto& enemy : enemies_)
    {
        if (!enemy.alive)
        {
            continue;
        }
        enemy.block = 0;
        TickPoison(enemy.statuses, enemy.id, false);
        if (!enemy.alive)
        {
            continue;
        }
        if (enemy.intent.kind == IntentKind::kAttack)
        {
            DealDamageToPlayer(enemy.intent.value);
        }
        else if (enemy.intent.kind == IntentKind::kDefend)
        {
            enemy.block += enemy.intent.value;
            PushEvent(
                BattleEventType::kBlockGained, enemy.id, enemy.id, enemy.intent.value,
                enemy.spec.name + " 获得 " + std::to_string(enemy.intent.value) + " 点护盾。");
        }
        else if (enemy.intent.kind == IntentKind::kBuff)
        {
            AddStatus(enemy.statuses, StatusType::kStrength, enemy.spec.buff);
            PushLog(enemy.spec.name + " 获得 " + std::to_string(enemy.spec.buff) + " 点力量。");
        }
        DecayStatuses(enemy.statuses);
        if (player_hp_ <= 0)
        {
            break;
        }
    }

    if (player_hp_ <= 0)
    {
        battle_over_ = true;
        victory_ = false;
        PushLog("战斗失败。");
        return;
    }
    if (std::all_of(enemies_.begin(), enemies_.end(),
                    [](const EnemyState& enemy) { return !enemy.alive; }))
    {
        battle_over_ = true;
        victory_ = true;
        PushLog("战斗胜利。");
        return;
    }

    ++turn_number_;
    DecayStatuses(player_statuses_);
    StartPlayerTurn();
    RefreshIntents();
}

void MockBattleFacade::CheckBattleOver()
{
    if (battle_over_)
    {
        return;
    }
    if (player_hp_ <= 0)
    {
        battle_over_ = true;
        victory_ = false;
        PushLog("战斗失败。");
        return;
    }
    if (std::all_of(enemies_.begin(), enemies_.end(),
                    [](const EnemyState& enemy) { return !enemy.alive; }))
    {
        battle_over_ = true;
        victory_ = true;
        PushLog("战斗胜利。");
    }
}

const BattleViewState& MockBattleFacade::GetState() const
{
    view_ = BattleViewState();
    view_.player.id = kPlayerId;
    view_.player.name = "玩家";
    view_.player.hp = player_hp_;
    view_.player.max_hp = player_max_hp_;
    view_.player.block = player_block_;
    view_.player.energy = energy_;
    view_.player.max_energy = max_energy_;
    view_.player.statuses = player_statuses_;
    view_.player.alive = player_hp_ > 0;

    for (const auto& enemy : enemies_)
    {
        EnemyView enemy_view;
        enemy_view.id = enemy.id;
        enemy_view.name = enemy.spec.name;
        enemy_view.hp = enemy.hp;
        enemy_view.max_hp = enemy.spec.max_hp;
        enemy_view.block = enemy.block;
        enemy_view.statuses = enemy.statuses;
        enemy_view.intent = enemy.intent;
        enemy_view.alive = enemy.alive;
        enemy_view.is_boss = enemy.spec.boss;
        view_.enemies.push_back(enemy_view);
    }

    for (size_t i = 0; i < hand_.size(); ++i)
    {
        const CardData& card = hand_[i];
        CardViewData data;
        data.instance_id = static_cast<int>(i);
        data.name = card.name;
        data.description = card.description;
        data.cost = card.cost;
        data.type = card.type;
        data.rarity = card.rarity;
        data.target = card.target;
        data.faction = card.faction;
        data.upgraded = card.upgraded;
        data.playable = phase_ == TurnPhase::kPlayerTurn && energy_ >= card.cost && !battle_over_;
        view_.hand.push_back(data);
    }

    view_.draw_pile_size = static_cast<int>(draw_pile_.size());
    view_.discard_pile_size = static_cast<int>(discard_pile_.size());
    view_.exhaust_pile_size = static_cast<int>(exhaust_pile_.size());
    view_.phase = phase_;
    view_.turn_number = turn_number_;
    view_.battle_over = battle_over_;
    view_.victory = victory_;
    return view_;
}

std::vector<BattleEvent> MockBattleFacade::ConsumeEvents()
{
    std::vector<BattleEvent> events;
    events.swap(events_);
    return events;
}

}  // namespace cocosthespire
