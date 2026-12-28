/***************************************************************************
  文件名称：MockBattleClient.cpp
  功    能：实现将模拟战斗封装为战斗客户端接口。
  调用关系：BattleScene 引用本文件的实现，主要使用 StatusIds 中的声明。
  说    明：对应 MockBattleClient.h 的接口，文件内辅助逻辑服务于将模拟战斗封装为战斗客户端接口。
 ***************************************************************************/
#include "Mock/MockBattleClient.h"

#include <algorithm>

#include "Core/Contracts/StatusIds.h"

namespace cocosthespire {
namespace {

using battle::EntityId;
using battle::PlayerId;

// 原型期约定：玩家实体固定为 1，敌人实体沿用 MockBattleFacade 的 100+ 编号。
constexpr std::uint64_t kPlayerEntity = 1;

/***************************************************************************
  函数名称：ToEntityId
  功    能：转为实体编号。
  输入参数：mock_id：模拟编号。
  返 回 值：对应的战斗实体编号。
  说    明：用于模拟实现中的将模拟战斗封装为战斗客户端接口。
 ***************************************************************************/
EntityId ToEntityId(int mock_id) {
  return mock_id == 0 ? EntityId{kPlayerEntity}
                      : EntityId{static_cast<std::uint64_t>(mock_id)};
}

/***************************************************************************
  函数名称：FromEntityId
  功    能：来源实体编号。
  输入参数：id：实体编号。
  返 回 值：来源实体编号。
  说    明：用于模拟实现中的将模拟战斗封装为战斗客户端接口。
 ***************************************************************************/
int FromEntityId(EntityId id) {
  return id == EntityId{kPlayerEntity} ? 0 : static_cast<int>(id);
}

/***************************************************************************
  函数名称：ToStatusId
  功    能：转为状态编号。
  输入参数：type：要处理的类别。
  返 回 值：状态类型编号。
  说    明：用于模拟实现中的将模拟战斗封装为战斗客户端接口。
 ***************************************************************************/
battle::StatusTypeId ToStatusId(StatusType type) {
  switch (type) {
    case StatusType::kPoison:
      return battle::kPoisonStatus;
    case StatusType::kStrength:
      return battle::kStrengthStatus;
    case StatusType::kWeak:
      return battle::kWeakStatus;
    case StatusType::kVulnerable:
      return battle::kVulnerableStatus;
    // 以下两种状态 A 的 StatusIds.h 尚未分配，暂用扩展编号。
    case StatusType::kDexterity:
      return battle::StatusTypeId{5};
    case StatusType::kThorns:
      return battle::StatusTypeId{6};
  }
  return battle::StatusTypeId{0};
}

/***************************************************************************
  函数名称：ToIntentKind
  功    能：转为意图类别。
  输入参数：kind：本次操作的类别。
  返 回 值：意图类别。
  说    明：用于模拟实现中的将模拟战斗封装为战斗客户端接口。
 ***************************************************************************/
battle::IntentKind ToIntentKind(IntentKind kind) {
  switch (kind) {
    case IntentKind::kAttack:
      return battle::IntentKind::Attack;
    case IntentKind::kDefend:
      return battle::IntentKind::Block;
    case IntentKind::kDebuff:
      return battle::IntentKind::Status;
    case IntentKind::kBuff:
    case IntentKind::kUnknown:
      return battle::IntentKind::Special;
  }
  return battle::IntentKind::Special;
}

}  // namespace

/***************************************************************************
  函数名称：MockBattleClient::MockBattleClient
  功    能：初始化 MockBattleClient 对象，接收节点类型、牌组、玩家生命值。
  输入参数：node_type：地图节点类型；deck：玩家永久牌组；player_hp：玩家当前生命值；
            player_max_hp：玩家生命上限。
  返 回 值：无。
  说    明：处理过程中调用 RefreshSnapshot。
 ***************************************************************************/
MockBattleClient::MockBattleClient(NodeType node_type,
                                   const std::vector<CardData>& deck,
                                   int player_hp, int player_max_hp) {
  core_ = std::make_unique<MockBattleFacade>(deck, node_type, player_hp,
                                             player_max_hp);
  RefreshSnapshot();
}

/***************************************************************************
  函数名称：MockBattleClient::FindCard
  功    能：从模拟卡牌表中按定义编号查询卡面。
  输入参数：definition：卡牌定义编号。
  返 回 值：卡面数据指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
const CardData* MockBattleClient::FindCard(
    battle::CardDefinitionId definition) const {
  const auto index = static_cast<std::size_t>(definition);
  if (index >= 1 && index <= hand_cards_.size()) {
    return &hand_cards_[index - 1];
  }
  return nullptr;
}

/***************************************************************************
  函数名称：MockBattleClient::EnemyName
  功    能：取得敌人名称。
  输入参数：entity：参与本次结算的实体。
  返 回 值：敌人名称对应的文本。
  说    明：由 MockBattleClient 提供，使用当前实例的状态。
 ***************************************************************************/
std::string MockBattleClient::EnemyName(EntityId entity) const {
  const auto it = enemy_names_.find(static_cast<std::uint64_t>(entity));
  return it == enemy_names_.end() ? std::string("敌人") : it->second;
}

/***************************************************************************
  函数名称：MockBattleClient::RefreshSnapshot
  功    能：刷新快照。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 core_->GetState、ToStatusId、ToEntityId。
 ***************************************************************************/
void MockBattleClient::RefreshSnapshot() {
  const BattleViewState& state = core_->GetState();
  hand_cards_.clear();
  hand_cards_.reserve(state.hand.size());
  enemy_names_.clear();

  battle::BattleSnapshot snapshot;
  snapshot.stamp = battle::BattleViewStamp{
      battle_id_, static_cast<std::uint32_t>(state.turn_number), version_};
  snapshot.phase = state.battle_over
                       ? (state.victory ? battle::BattlePhase::Victory
                                        : battle::BattlePhase::Defeat)
                       : (state.phase == TurnPhase::kPlayerTurn
                              ? battle::BattlePhase::PlayerAction
                              : battle::BattlePhase::EnemyAction);
  snapshot.lastEvent = sequence_;
  if (state.battle_over) {
    snapshot.outcome = state.victory ? battle::BattleOutcome::Victory
                                     : battle::BattleOutcome::Defeat;
  }

  battle::PlayerView player;
  player.player = PlayerId{1};
  player.combatant.id = EntityId{kPlayerEntity};
  player.combatant.hp = state.player.hp;
  player.combatant.maxHp = state.player.max_hp;
  player.combatant.block = state.player.block;
  for (const auto& status : state.player.statuses) {
    player.combatant.statuses.push_back(battle::StatusView{
        ToStatusId(status.type), status.amount, std::nullopt});
  }
  player.energy = state.player.energy;
  player.ready = false;
  for (std::size_t i = 0; i < state.hand.size(); ++i) {
    const CardViewData& card = state.hand[i];
    const auto index = static_cast<std::uint64_t>(i + 1);
    player.hand.push_back(battle::CardView{
        battle::CardInstanceId{index},
        battle::CardDefinitionId{static_cast<std::uint32_t>(index)},
        card.upgraded, card.cost});
    CardData data;
    data.name = card.name;
    data.description = card.description;
    data.cost = card.cost;
    data.type = card.type;
    data.rarity = card.rarity;
    data.target = card.target;
    data.faction = card.faction;
    data.upgraded = card.upgraded;
    hand_cards_.push_back(data);
  }
  player.piles.draw = static_cast<std::uint32_t>(state.draw_pile_size);
  player.piles.discard = static_cast<std::uint32_t>(state.discard_pile_size);
  player.piles.exhaust = static_cast<std::uint32_t>(state.exhaust_pile_size);
  snapshot.players.push_back(player);

  for (const auto& enemy : state.enemies) {
    battle::EnemyView view;
    view.combatant.id = ToEntityId(enemy.id);
    view.combatant.hp = enemy.hp;
    view.combatant.maxHp = enemy.max_hp;
    view.combatant.block = enemy.block;
    for (const auto& status : enemy.statuses) {
      view.combatant.statuses.push_back(battle::StatusView{
          ToStatusId(status.type), status.amount, std::nullopt});
    }
    if (enemy.alive) {
      battle::EnemyIntent intent;
      intent.moveId = 0;
      intent.previews.push_back(
          battle::IntentPreview{ToIntentKind(enemy.intent.kind),
                                enemy.intent.value, 1, std::nullopt});
      view.intent = intent;
    }
    enemy_names_[static_cast<std::uint64_t>(view.combatant.id)] = enemy.name;
    snapshot.enemies.push_back(view);
  }

  snapshot_ = snapshot;
}

/***************************************************************************
  函数名称：MockBattleClient::MakeResult
  功    能：计算命令回执中的构造结果。
  输入参数：state：命令状态的当前状态；error：错误信息的输出位置。
  返 回 值：命令的受理状态及错误信息。
  说    明：由 MockBattleClient 提供，使用当前实例的状态。
 ***************************************************************************/
battle::CommandResult MockBattleClient::MakeResult(battle::CommandState state,
                                                   battle::CommandError error) {
  battle::CommandResult result;
  result.key = battle::CommandKey{battle_id_, PlayerId{1}, next_command_};
  result.state = state;
  result.error = error;
  result.nextExpectedSequence = client_sequence_;
  result.version = version_;
  return result;
}

/***************************************************************************
  函数名称：MockBattleClient::submit
  功    能：按界面所见的战斗版本提交操作。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次提交的命令编号。
  说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
 ***************************************************************************/
battle::CommandId MockBattleClient::submit(battle::BattleViewStamp observed,
                                           battle::BattleCommand command) {
  (void)observed;
  const battle::CommandId command_id = next_command_;
  next_command_ =
      battle::CommandId{static_cast<std::uint64_t>(next_command_) + 1};
  ++client_sequence_;

  battle::CommandResult result =
      MakeResult(battle::CommandState::Resolved, battle::CommandError::None);

  if (const auto* play = std::get_if<battle::PlayCardCommand>(&command)) {
    const auto& snapshot = snapshot_.value();
    const auto& hand = snapshot.players.front().hand;
    int index = -1;
    for (std::size_t i = 0; i < hand.size(); ++i) {
      if (hand[i].id == play->card) {
        index = static_cast<int>(i);
        break;
      }
    }
    if (index < 0) {
      result.state = battle::CommandState::Rejected;
      result.error = battle::CommandError::CardNotInHand;
    } else {
      const int target =
          play->targets.empty() ? -1 : FromEntityId(play->targets.front());
      const PlayResult played = core_->PlayCard(index, target);
      if (!played.ok()) {
        result.state = battle::CommandState::Rejected;
        switch (played.error) {
          case PlayCardError::kNotEnoughEnergy:
            result.error = battle::CommandError::InsufficientEnergy;
            break;
          case PlayCardError::kInvalidTarget:
          case PlayCardError::kTargetDead:
            result.error = battle::CommandError::InvalidTarget;
            break;
          case PlayCardError::kCardNotInHand:
            result.error = battle::CommandError::CardNotInHand;
            break;
          case PlayCardError::kNotPlayerTurn:
            result.error = battle::CommandError::WrongPhase;
            break;
          default:
            result.error = battle::CommandError::BattleClosed;
            break;
        }
      }
    }
  } else if (std::holds_alternative<battle::EndTurnCommand>(command)) {
    const PlayResult ended = core_->EndTurn();
    if (!ended.ok()) {
      result.state = battle::CommandState::Rejected;
      result.error = battle::CommandError::WrongPhase;
    }
  } else {
    // 撤销与中途选择尚未在原型中实现。
    result.state = battle::CommandState::Rejected;
    result.error = battle::CommandError::WrongPhase;
  }

  if (result.state == battle::CommandState::Resolved) {
    ++version_;
  }
  result.version = version_;
  result.key.id = command_id;
  result.nextExpectedSequence = client_sequence_;

  battle::BattleUpdate update;
  update.results.push_back(result);

  const auto raw_events = core_->ConsumeEvents();
  if (!raw_events.empty()) {
    battle::BattleFrame frame;
    frame.events.reserve(raw_events.size());
    for (const auto& raw : raw_events) {
      battle::BattleEvent event;
      event.battle = battle_id_;
      event.version = version_;
      event.sequence = ++sequence_;
      switch (raw.type) {
        case BattleEventType::kDamage:
          event.data = battle::DamageAppliedEvent{
              raw.source_id >= 0
                  ? std::optional<EntityId>(ToEntityId(raw.source_id))
                  : std::nullopt,
              ToEntityId(raw.target_id), battle::DamageKind::Attack, 0,
              raw.value};
          break;
        case BattleEventType::kPoisonTick:
          event.data = battle::DamageAppliedEvent{
              std::nullopt, ToEntityId(raw.target_id),
              battle::DamageKind::Poison, 0, raw.value};
          break;
        case BattleEventType::kDeath:
          if (raw.target_id == 0) {
            event.data = battle::PlayerDiedEvent{PlayerId{1}};
          } else {
            event.data = battle::EnemyDiedEvent{ToEntityId(raw.target_id)};
          }
          break;
        case BattleEventType::kShuffle:
          event.data = battle::PileReshuffledEvent{
              PlayerId{1}, static_cast<std::uint32_t>(raw.value)};
          break;
        case BattleEventType::kTurnStart:
          event.data =
              battle::PhaseChangedEvent{battle::BattlePhase::PlayerAction,
                                        static_cast<std::uint32_t>(raw.value)};
          break;
        case BattleEventType::kTurnEnd:
          event.data =
              battle::PhaseChangedEvent{battle::BattlePhase::EnemyAction,
                                        static_cast<std::uint32_t>(raw.value)};
          break;
        case BattleEventType::kDraw:
          event.data = battle::CardDrawnEvent{PlayerId{1}, battle::CardView{}};
          break;
        default:
          event.data = battle::ReadyChangedEvent{PlayerId{1}, false};
          break;
      }
      frame.events.push_back(event);
    }
    RefreshSnapshot();
    frame.snapshot = snapshot_.value();
    update.frame = frame;
  } else {
    RefreshSnapshot();
  }

  pending_.push_back(update);
  return command_id;
}

/***************************************************************************
  函数名称：MockBattleClient::latestSnapshot
  功    能：计算可选战斗快照中的读取快照。
  输入参数：无。
  返 回 值：战斗快照，通过 optional 表示结果是否存在。
  说    明：直接访问成员 snapshot_。
 ***************************************************************************/
std::optional<battle::BattleSnapshot> MockBattleClient::latestSnapshot() const {
  return snapshot_;
}

/***************************************************************************
  函数名称：MockBattleClient::pollUpdates
  功    能：计算战斗更新列表中的轮询更新。
  输入参数：无。
  返 回 值：战斗更新列表。
  说    明：以 updates 为依据。
 ***************************************************************************/
std::vector<battle::BattleUpdate> MockBattleClient::pollUpdates() {
  std::vector<battle::BattleUpdate> updates;
  updates.swap(pending_);
  return updates;
}

}  // namespace cocosthespire
