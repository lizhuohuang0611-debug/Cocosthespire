#include "Network/ProtocolConversions.h"

#include <type_traits>
#include <utility>
#include <variant>

namespace cts::network {

namespace {

template <typename Source, typename Target, typename Convert>
std::vector<Target> ConvertList(const std::vector<Source>& source,
                                Convert convert) {
  std::vector<Target> result;
  result.reserve(source.size());
  for (const Source& item : source) {
    result.push_back(convert(item));
  }
  return result;
}

cts::battle::CommandState ToBattleCommandState(protocol::CommandState value) {
  switch (value) {
    case protocol::CommandState::Rejected:
      return cts::battle::CommandState::Rejected;
    case protocol::CommandState::WaitingForInput:
      return cts::battle::CommandState::WaitingForInput;
    case protocol::CommandState::Resolved:
      return cts::battle::CommandState::Resolved;
    case protocol::CommandState::Interrupted:
      return cts::battle::CommandState::Interrupted;
  }
  return cts::battle::CommandState::Rejected;
}

cts::battle::CommandError ToBattleCommandError(protocol::CommandError value) {
  switch (value) {
    case protocol::CommandError::None:
      return cts::battle::CommandError::None;
    case protocol::CommandError::WrongBattle:
      return cts::battle::CommandError::WrongBattle;
    case protocol::CommandError::WrongPlayer:
      return cts::battle::CommandError::WrongPlayer;
    case protocol::CommandError::WrongRound:
      return cts::battle::CommandError::WrongRound;
    case protocol::CommandError::FutureVersion:
      return cts::battle::CommandError::FutureVersion;
    case protocol::CommandError::SequenceGap:
      return cts::battle::CommandError::SequenceGap;
    case protocol::CommandError::StaleSequence:
      return cts::battle::CommandError::StaleSequence;
    case protocol::CommandError::CommandIdConflict:
      return cts::battle::CommandError::CommandIdConflict;
    case protocol::CommandError::WrongPhase:
      return cts::battle::CommandError::WrongPhase;
    case protocol::CommandError::PlayerDead:
      return cts::battle::CommandError::PlayerDead;
    case protocol::CommandError::AlreadyReady:
      return cts::battle::CommandError::AlreadyReady;
    case protocol::CommandError::NotReady:
      return cts::battle::CommandError::NotReady;
    case protocol::CommandError::CardNotInHand:
      return cts::battle::CommandError::CardNotInHand;
    case protocol::CommandError::InsufficientEnergy:
      return cts::battle::CommandError::InsufficientEnergy;
    case protocol::CommandError::InvalidTarget:
      return cts::battle::CommandError::InvalidTarget;
    case protocol::CommandError::WaitingForChoice:
      return cts::battle::CommandError::WaitingForChoice;
    case protocol::CommandError::InvalidChoice:
      return cts::battle::CommandError::InvalidChoice;
    case protocol::CommandError::BattleClosed:
      return cts::battle::CommandError::BattleClosed;
  }
  return cts::battle::CommandError::None;
}

protocol::ChoiceOption ToProtocol(
    const std::variant<cts::battle::EntityId, cts::battle::CardInstanceId>&
        option) {
  if (const auto* entity = std::get_if<cts::battle::EntityId>(&option)) {
    return protocol::ChoiceOption{cts::network::ToProtocol(*entity)};
  }
  return protocol::ChoiceOption{
      cts::network::ToProtocol(std::get<cts::battle::CardInstanceId>(option))};
}

std::variant<cts::battle::EntityId, cts::battle::CardInstanceId> ToBattle(
    const protocol::ChoiceOption& option) {
  if (const auto* entity = std::get_if<protocol::EntityId>(&option)) {
    return std::variant<cts::battle::EntityId, cts::battle::CardInstanceId>{
        cts::network::ToBattle(*entity)};
  }
  return std::variant<cts::battle::EntityId, cts::battle::CardInstanceId>{
      cts::network::ToBattle(std::get<protocol::CardInstanceId>(option))};
}

}  // namespace

// ---------- 强类型 ID ----------
protocol::BattleId ToProtocol(cts::battle::BattleId value) {
  return protocol::BattleId{static_cast<std::uint64_t>(value)};
}
cts::battle::BattleId ToBattle(protocol::BattleId value) {
  return cts::battle::BattleId{static_cast<std::uint64_t>(value)};
}
protocol::PlayerId ToProtocol(cts::battle::PlayerId value) {
  return protocol::PlayerId{static_cast<std::uint64_t>(value)};
}
cts::battle::PlayerId ToBattle(protocol::PlayerId value) {
  return cts::battle::PlayerId{static_cast<std::uint64_t>(value)};
}
protocol::EntityId ToProtocol(cts::battle::EntityId value) {
  return protocol::EntityId{static_cast<std::uint64_t>(value)};
}
cts::battle::EntityId ToBattle(protocol::EntityId value) {
  return cts::battle::EntityId{static_cast<std::uint64_t>(value)};
}
protocol::CardInstanceId ToProtocol(cts::battle::CardInstanceId value) {
  return protocol::CardInstanceId{static_cast<std::uint64_t>(value)};
}
cts::battle::CardInstanceId ToBattle(protocol::CardInstanceId value) {
  return cts::battle::CardInstanceId{static_cast<std::uint64_t>(value)};
}
protocol::CommandId ToProtocol(cts::battle::CommandId value) {
  return protocol::CommandId{static_cast<std::uint64_t>(value)};
}
cts::battle::CommandId ToBattle(protocol::CommandId value) {
  return cts::battle::CommandId{static_cast<std::uint64_t>(value)};
}
protocol::ChoiceRequestId ToProtocol(cts::battle::ChoiceRequestId value) {
  return protocol::ChoiceRequestId{static_cast<std::uint64_t>(value)};
}
cts::battle::ChoiceRequestId ToBattle(protocol::ChoiceRequestId value) {
  return cts::battle::ChoiceRequestId{static_cast<std::uint64_t>(value)};
}
protocol::CardDefinitionId ToProtocol(cts::battle::CardDefinitionId value) {
  return protocol::CardDefinitionId{static_cast<std::uint32_t>(value)};
}
cts::battle::CardDefinitionId ToBattle(protocol::CardDefinitionId value) {
  return cts::battle::CardDefinitionId{static_cast<std::uint32_t>(value)};
}
protocol::PotionDefinitionId ToProtocol(cts::battle::PotionDefinitionId value) {
  return protocol::PotionDefinitionId{static_cast<std::uint32_t>(value)};
}
cts::battle::PotionDefinitionId ToBattle(protocol::PotionDefinitionId value) {
  return cts::battle::PotionDefinitionId{static_cast<std::uint32_t>(value)};
}
protocol::CharacterDefinitionId ToProtocol(
    cts::battle::CharacterDefinitionId value) {
  return protocol::CharacterDefinitionId{static_cast<std::uint32_t>(value)};
}
cts::battle::CharacterDefinitionId ToBattle(
    protocol::CharacterDefinitionId value) {
  return cts::battle::CharacterDefinitionId{static_cast<std::uint32_t>(value)};
}
protocol::EnemyDefinitionId ToProtocol(cts::battle::EnemyDefinitionId value) {
  return protocol::EnemyDefinitionId{static_cast<std::uint32_t>(value)};
}
cts::battle::EnemyDefinitionId ToBattle(protocol::EnemyDefinitionId value) {
  return cts::battle::EnemyDefinitionId{static_cast<std::uint32_t>(value)};
}
protocol::RelicDefinitionId ToProtocol(cts::battle::RelicDefinitionId value) {
  return protocol::RelicDefinitionId{static_cast<std::uint32_t>(value)};
}
cts::battle::RelicDefinitionId ToBattle(protocol::RelicDefinitionId value) {
  return cts::battle::RelicDefinitionId{static_cast<std::uint32_t>(value)};
}
protocol::StatusTypeId ToProtocol(cts::battle::StatusTypeId value) {
  return protocol::StatusTypeId{static_cast<std::uint32_t>(value)};
}
cts::battle::StatusTypeId ToBattle(protocol::StatusTypeId value) {
  return cts::battle::StatusTypeId{static_cast<std::uint32_t>(value)};
}

// ---------- 枚举 ----------
protocol::BattlePhase ToProtocol(cts::battle::BattlePhase value) {
  switch (value) {
    case cts::battle::BattlePhase::Initialization:
      return protocol::BattlePhase::Initialization;
    case cts::battle::BattlePhase::PlayerAction:
      return protocol::BattlePhase::PlayerAction;
    case cts::battle::BattlePhase::EndTurnSettlement:
      return protocol::BattlePhase::EndTurnSettlement;
    case cts::battle::BattlePhase::EnemyAction:
      return protocol::BattlePhase::EnemyAction;
    case cts::battle::BattlePhase::NextRound:
      return protocol::BattlePhase::NextRound;
    case cts::battle::BattlePhase::VictorySettlement:
      return protocol::BattlePhase::VictorySettlement;
    case cts::battle::BattlePhase::Victory:
      return protocol::BattlePhase::Victory;
    case cts::battle::BattlePhase::Defeat:
      return protocol::BattlePhase::Defeat;
  }
  return protocol::BattlePhase::Initialization;
}

cts::battle::BattlePhase ToBattle(protocol::BattlePhase value) {
  switch (value) {
    case protocol::BattlePhase::Initialization:
      return cts::battle::BattlePhase::Initialization;
    case protocol::BattlePhase::PlayerAction:
      return cts::battle::BattlePhase::PlayerAction;
    case protocol::BattlePhase::EndTurnSettlement:
      return cts::battle::BattlePhase::EndTurnSettlement;
    case protocol::BattlePhase::EnemyAction:
      return cts::battle::BattlePhase::EnemyAction;
    case protocol::BattlePhase::NextRound:
      return cts::battle::BattlePhase::NextRound;
    case protocol::BattlePhase::VictorySettlement:
      return cts::battle::BattlePhase::VictorySettlement;
    case protocol::BattlePhase::Victory:
      return cts::battle::BattlePhase::Victory;
    case protocol::BattlePhase::Defeat:
      return cts::battle::BattlePhase::Defeat;
  }
  return cts::battle::BattlePhase::Initialization;
}

protocol::BattleOutcome ToProtocol(cts::battle::BattleOutcome value) {
  switch (value) {
    case cts::battle::BattleOutcome::Victory:
      return protocol::BattleOutcome::Victory;
    case cts::battle::BattleOutcome::Defeat:
      return protocol::BattleOutcome::Defeat;
  }
  return protocol::BattleOutcome::Victory;
}

cts::battle::BattleOutcome ToBattle(protocol::BattleOutcome value) {
  switch (value) {
    case protocol::BattleOutcome::Victory:
      return cts::battle::BattleOutcome::Victory;
    case protocol::BattleOutcome::Defeat:
      return cts::battle::BattleOutcome::Defeat;
  }
  return cts::battle::BattleOutcome::Victory;
}

protocol::CardZone ToProtocol(cts::battle::CardZone value) {
  switch (value) {
    case cts::battle::CardZone::Draw:
      return protocol::CardZone::Draw;
    case cts::battle::CardZone::Hand:
      return protocol::CardZone::Hand;
    case cts::battle::CardZone::Resolving:
      return protocol::CardZone::Resolving;
    case cts::battle::CardZone::Discard:
      return protocol::CardZone::Discard;
    case cts::battle::CardZone::Exhaust:
      return protocol::CardZone::Exhaust;
  }
  return protocol::CardZone::Draw;
}

cts::battle::CardZone ToBattle(protocol::CardZone value) {
  switch (value) {
    case protocol::CardZone::Draw:
      return cts::battle::CardZone::Draw;
    case protocol::CardZone::Hand:
      return cts::battle::CardZone::Hand;
    case protocol::CardZone::Resolving:
      return cts::battle::CardZone::Resolving;
    case protocol::CardZone::Discard:
      return cts::battle::CardZone::Discard;
    case protocol::CardZone::Exhaust:
      return cts::battle::CardZone::Exhaust;
  }
  return cts::battle::CardZone::Draw;
}

protocol::DamageKind ToProtocol(cts::battle::DamageKind value) {
  switch (value) {
    case cts::battle::DamageKind::Attack:
      return protocol::DamageKind::Attack;
    case cts::battle::DamageKind::Poison:
      return protocol::DamageKind::Poison;
    case cts::battle::DamageKind::HpCost:
      return protocol::DamageKind::HpCost;
    case cts::battle::DamageKind::NonAttack:
      return protocol::DamageKind::NonAttack;
    case cts::battle::DamageKind::HpLoss:
      return protocol::DamageKind::HpLoss;
    case cts::battle::DamageKind::Retaliation:
      return protocol::DamageKind::Retaliation;
  }
  return protocol::DamageKind::Attack;
}

cts::battle::DamageKind ToBattle(protocol::DamageKind value) {
  switch (value) {
    case protocol::DamageKind::Attack:
      return cts::battle::DamageKind::Attack;
    case protocol::DamageKind::Poison:
      return cts::battle::DamageKind::Poison;
    case protocol::DamageKind::HpCost:
      return cts::battle::DamageKind::HpCost;
    case protocol::DamageKind::NonAttack:
      return cts::battle::DamageKind::NonAttack;
    case protocol::DamageKind::HpLoss:
      return cts::battle::DamageKind::HpLoss;
    case protocol::DamageKind::Retaliation:
      return cts::battle::DamageKind::Retaliation;
  }
  return cts::battle::DamageKind::Attack;
}

protocol::TargetDomain ToProtocol(cts::battle::TargetDomain value) {
  switch (value) {
    case cts::battle::TargetDomain::None:
      return protocol::TargetDomain::None;
    case cts::battle::TargetDomain::Self:
      return protocol::TargetDomain::Self;
    case cts::battle::TargetDomain::LivingPlayers:
      return protocol::TargetDomain::LivingPlayers;
    case cts::battle::TargetDomain::LivingEnemies:
      return protocol::TargetDomain::LivingEnemies;
    case cts::battle::TargetDomain::OwnHand:
      return protocol::TargetDomain::OwnHand;
    case cts::battle::TargetDomain::OwnDiscard:
      return protocol::TargetDomain::OwnDiscard;
    case cts::battle::TargetDomain::OwnExhaust:
      return protocol::TargetDomain::OwnExhaust;
    case cts::battle::TargetDomain::OwnDraw:
      return protocol::TargetDomain::OwnDraw;
    case cts::battle::TargetDomain::GeneratedCards:
      return protocol::TargetDomain::GeneratedCards;
    case cts::battle::TargetDomain::OtherLivingPlayers:
      return protocol::TargetDomain::OtherLivingPlayers;
  }
  return protocol::TargetDomain::None;
}

cts::battle::TargetDomain ToBattle(protocol::TargetDomain value) {
  switch (value) {
    case protocol::TargetDomain::None:
      return cts::battle::TargetDomain::None;
    case protocol::TargetDomain::Self:
      return cts::battle::TargetDomain::Self;
    case protocol::TargetDomain::LivingPlayers:
      return cts::battle::TargetDomain::LivingPlayers;
    case protocol::TargetDomain::LivingEnemies:
      return cts::battle::TargetDomain::LivingEnemies;
    case protocol::TargetDomain::OwnHand:
      return cts::battle::TargetDomain::OwnHand;
    case protocol::TargetDomain::OwnDiscard:
      return cts::battle::TargetDomain::OwnDiscard;
    case protocol::TargetDomain::OwnExhaust:
      return cts::battle::TargetDomain::OwnExhaust;
    case protocol::TargetDomain::OwnDraw:
      return cts::battle::TargetDomain::OwnDraw;
    case protocol::TargetDomain::GeneratedCards:
      return cts::battle::TargetDomain::GeneratedCards;
    case protocol::TargetDomain::OtherLivingPlayers:
      return cts::battle::TargetDomain::OtherLivingPlayers;
  }
  return cts::battle::TargetDomain::None;
}

protocol::IntentKind ToProtocol(cts::battle::IntentKind value) {
  switch (value) {
    case cts::battle::IntentKind::Attack:
      return protocol::IntentKind::Attack;
    case cts::battle::IntentKind::Block:
      return protocol::IntentKind::Block;
    case cts::battle::IntentKind::Status:
      return protocol::IntentKind::Status;
    case cts::battle::IntentKind::Special:
      return protocol::IntentKind::Special;
  }
  return protocol::IntentKind::Attack;
}

cts::battle::IntentKind ToBattle(protocol::IntentKind value) {
  switch (value) {
    case protocol::IntentKind::Attack:
      return cts::battle::IntentKind::Attack;
    case protocol::IntentKind::Block:
      return cts::battle::IntentKind::Block;
    case protocol::IntentKind::Status:
      return cts::battle::IntentKind::Status;
    case protocol::IntentKind::Special:
      return cts::battle::IntentKind::Special;
  }
  return cts::battle::IntentKind::Attack;
}

protocol::CommandState ToProtocol(cts::battle::CommandState value) {
  switch (value) {
    case cts::battle::CommandState::Rejected:
      return protocol::CommandState::Rejected;
    case cts::battle::CommandState::WaitingForInput:
      return protocol::CommandState::WaitingForInput;
    case cts::battle::CommandState::Resolved:
      return protocol::CommandState::Resolved;
    case cts::battle::CommandState::Interrupted:
      return protocol::CommandState::Interrupted;
  }
  return protocol::CommandState::Rejected;
}

protocol::CommandError ToProtocol(cts::battle::CommandError value) {
  switch (value) {
    case cts::battle::CommandError::None:
      return protocol::CommandError::None;
    case cts::battle::CommandError::WrongBattle:
      return protocol::CommandError::WrongBattle;
    case cts::battle::CommandError::WrongPlayer:
      return protocol::CommandError::WrongPlayer;
    case cts::battle::CommandError::WrongRound:
      return protocol::CommandError::WrongRound;
    case cts::battle::CommandError::FutureVersion:
      return protocol::CommandError::FutureVersion;
    case cts::battle::CommandError::SequenceGap:
      return protocol::CommandError::SequenceGap;
    case cts::battle::CommandError::StaleSequence:
      return protocol::CommandError::StaleSequence;
    case cts::battle::CommandError::CommandIdConflict:
      return protocol::CommandError::CommandIdConflict;
    case cts::battle::CommandError::WrongPhase:
      return protocol::CommandError::WrongPhase;
    case cts::battle::CommandError::PlayerDead:
      return protocol::CommandError::PlayerDead;
    case cts::battle::CommandError::AlreadyReady:
      return protocol::CommandError::AlreadyReady;
    case cts::battle::CommandError::NotReady:
      return protocol::CommandError::NotReady;
    case cts::battle::CommandError::CardNotInHand:
      return protocol::CommandError::CardNotInHand;
    case cts::battle::CommandError::InsufficientEnergy:
      return protocol::CommandError::InsufficientEnergy;
    case cts::battle::CommandError::InvalidTarget:
      return protocol::CommandError::InvalidTarget;
    case cts::battle::CommandError::WaitingForChoice:
      return protocol::CommandError::WaitingForChoice;
    case cts::battle::CommandError::InvalidChoice:
      return protocol::CommandError::InvalidChoice;
    case cts::battle::CommandError::BattleClosed:
      return protocol::CommandError::BattleClosed;
  }
  return protocol::CommandError::None;
}

protocol::BattleStopReason ToProtocol(cts::battle::BattleStopReason value) {
  switch (value) {
    case cts::battle::BattleStopReason::RoomAborted:
      return protocol::BattleStopReason::RoomAborted;
    case cts::battle::BattleStopReason::InternalFault:
      return protocol::BattleStopReason::InternalFault;
  }
  return protocol::BattleStopReason::InternalFault;
}

cts::battle::BattleStopReason ToBattle(protocol::BattleStopReason value) {
  switch (value) {
    case protocol::BattleStopReason::RoomAborted:
      return cts::battle::BattleStopReason::RoomAborted;
    case protocol::BattleStopReason::InternalFault:
      return cts::battle::BattleStopReason::InternalFault;
  }
  return cts::battle::BattleStopReason::InternalFault;
}

protocol::SetupError ToProtocol(cts::battle::SetupError value) {
  switch (value) {
    case cts::battle::SetupError::InvalidParticipants:
      return protocol::SetupError::InvalidParticipants;
    case cts::battle::SetupError::InvalidEncounter:
      return protocol::SetupError::InvalidEncounter;
    case cts::battle::SetupError::InvalidStats:
      return protocol::SetupError::InvalidStats;
    case cts::battle::SetupError::InvalidContent:
      return protocol::SetupError::InvalidContent;
  }
  return protocol::SetupError::InvalidContent;
}

// ---------- 视图与快照 ----------
protocol::BattleViewStamp ToProtocol(
    const cts::battle::BattleViewStamp& value) {
  protocol::BattleViewStamp result;
  result.battle = ToProtocol(value.battle);
  result.round = value.round;
  result.version = value.version;
  return result;
}

cts::battle::BattleViewStamp ToBattle(const protocol::BattleViewStamp& value) {
  cts::battle::BattleViewStamp result;
  result.battle = ToBattle(value.battle);
  result.round = value.round;
  result.version = value.version;
  return result;
}

protocol::StatusView ToProtocol(const cts::battle::StatusView& value) {
  protocol::StatusView result;
  result.type = ToProtocol(value.type);
  result.stacks = value.stacks;
  result.remainingTurns = value.remainingTurns;
  return result;
}

cts::battle::StatusView ToBattle(const protocol::StatusView& value) {
  cts::battle::StatusView result;
  result.type = ToBattle(value.type);
  result.stacks = value.stacks;
  result.remainingTurns = value.remainingTurns;
  return result;
}

protocol::CombatantView ToProtocol(const cts::battle::CombatantView& value) {
  protocol::CombatantView result;
  result.id = ToProtocol(value.id);
  result.hp = value.hp;
  result.maxHp = value.maxHp;
  result.block = value.block;
  result.statuses.reserve(value.statuses.size());
  for (const cts::battle::StatusView& status : value.statuses) {
    result.statuses.push_back(ToProtocol(status));
  }
  return result;
}

cts::battle::CombatantView ToBattle(const protocol::CombatantView& value) {
  cts::battle::CombatantView result;
  result.id = ToBattle(value.id);
  result.hp = value.hp;
  result.maxHp = value.maxHp;
  result.block = value.block;
  result.statuses.reserve(value.statuses.size());
  for (const protocol::StatusView& status : value.statuses) {
    result.statuses.push_back(ToBattle(status));
  }
  return result;
}

protocol::CardView ToProtocol(const cts::battle::CardView& value) {
  protocol::CardView result;
  result.id = ToProtocol(value.id);
  result.definition = ToProtocol(value.definition);
  result.upgraded = value.upgraded;
  result.energyCost = value.energyCost;
  result.infection = value.infection;
  result.inky = value.inky;
  result.addedKeywords = value.addedKeywords;
  result.replay = value.replay;
  return result;
}

cts::battle::CardView ToBattle(const protocol::CardView& value) {
  cts::battle::CardView result;
  result.id = ToBattle(value.id);
  result.definition = ToBattle(value.definition);
  result.upgraded = value.upgraded;
  result.energyCost = value.energyCost;
  result.infection = value.infection;
  result.inky = value.inky;
  result.addedKeywords = value.addedKeywords;
  result.replay = value.replay;
  return result;
}

protocol::TargetRule ToProtocol(const cts::battle::TargetRule& value) {
  protocol::TargetRule result;
  result.domain = ToProtocol(value.domain);
  result.minCount = value.minCount;
  result.maxCount = value.maxCount;
  return result;
}

cts::battle::TargetRule ToBattle(const protocol::TargetRule& value) {
  cts::battle::TargetRule result;
  result.domain = ToBattle(value.domain);
  result.minCount = value.minCount;
  result.maxCount = value.maxCount;
  return result;
}

protocol::IntentPreview ToProtocol(const cts::battle::IntentPreview& value) {
  protocol::IntentPreview result;
  result.kind = ToProtocol(value.kind);
  result.amount = value.amount;
  result.repetitions = value.repetitions;
  if (value.status.has_value()) {
    result.status = ToProtocol(*value.status);
  }
  return result;
}

cts::battle::IntentPreview ToBattle(const protocol::IntentPreview& value) {
  cts::battle::IntentPreview result;
  result.kind = ToBattle(value.kind);
  result.amount = value.amount;
  result.repetitions = value.repetitions;
  if (value.status.has_value()) {
    result.status = ToBattle(*value.status);
  }
  return result;
}

protocol::EnemyIntent ToProtocol(const cts::battle::EnemyIntent& value) {
  protocol::EnemyIntent result;
  result.moveId = value.moveId;
  result.targets = ConvertList<cts::battle::EntityId, protocol::EntityId>(
      value.targets, [](cts::battle::EntityId id) { return ToProtocol(id); });
  result.previews.reserve(value.previews.size());
  for (const cts::battle::IntentPreview& preview : value.previews) {
    result.previews.push_back(ToProtocol(preview));
  }
  return result;
}

cts::battle::EnemyIntent ToBattle(const protocol::EnemyIntent& value) {
  cts::battle::EnemyIntent result;
  result.moveId = value.moveId;
  result.targets = ConvertList<protocol::EntityId, cts::battle::EntityId>(
      value.targets, [](protocol::EntityId id) { return ToBattle(id); });
  result.previews.reserve(value.previews.size());
  for (const protocol::IntentPreview& preview : value.previews) {
    result.previews.push_back(ToBattle(preview));
  }
  return result;
}

protocol::PileCounts ToProtocol(const cts::battle::PileCounts& value) {
  protocol::PileCounts result;
  result.draw = value.draw;
  result.discard = value.discard;
  result.exhaust = value.exhaust;
  return result;
}

cts::battle::PileCounts ToBattle(const protocol::PileCounts& value) {
  cts::battle::PileCounts result;
  result.draw = value.draw;
  result.discard = value.discard;
  result.exhaust = value.exhaust;
  return result;
}

protocol::ChoiceView ToProtocol(const cts::battle::ChoiceView& value) {
  protocol::ChoiceView result;
  result.request = ToProtocol(value.request);
  result.owner = ToProtocol(value.owner);
  result.rule = ToProtocol(value.rule);
  result.options.reserve(value.options.size());
  for (const auto& option : value.options) {
    result.options.push_back(ToProtocol(option));
  }
  for (const auto& card : value.cardOptions)
    result.cardOptions.push_back(ToProtocol(card));
  return result;
}

cts::battle::ChoiceView ToBattle(const protocol::ChoiceView& value) {
  cts::battle::ChoiceView result;
  result.request = ToBattle(value.request);
  result.owner = ToBattle(value.owner);
  result.rule = ToBattle(value.rule);
  result.options.reserve(value.options.size());
  for (const protocol::ChoiceOption& option : value.options) {
    result.options.push_back(ToBattle(option));
  }
  for (const auto& card : value.cardOptions)
    result.cardOptions.push_back(ToBattle(card));
  return result;
}

protocol::PlayerView ToProtocol(const cts::battle::PlayerView& value) {
  protocol::PlayerView result;
  result.player = ToProtocol(value.player);
  result.combatant = ToProtocol(value.combatant);
  result.energy = value.energy;
  result.ready = value.ready;
  result.hand.reserve(value.hand.size());
  for (const cts::battle::CardView& card : value.hand) {
    result.hand.push_back(ToProtocol(card));
  }
  result.piles = ToProtocol(value.piles);
  result.potions = ConvertList<cts::battle::PotionDefinitionId,
                               protocol::PotionDefinitionId>(
      value.potions,
      [](cts::battle::PotionDefinitionId id) { return ToProtocol(id); });
  result.potionCapacity = value.potionCapacity;
  return result;
}

cts::battle::PlayerView ToBattle(const protocol::PlayerView& value) {
  cts::battle::PlayerView result;
  result.player = ToBattle(value.player);
  result.combatant = ToBattle(value.combatant);
  result.energy = value.energy;
  result.ready = value.ready;
  result.hand.reserve(value.hand.size());
  for (const protocol::CardView& card : value.hand) {
    result.hand.push_back(ToBattle(card));
  }
  result.piles = ToBattle(value.piles);
  result.potions = ConvertList<protocol::PotionDefinitionId,
                               cts::battle::PotionDefinitionId>(
      value.potions,
      [](protocol::PotionDefinitionId id) { return ToBattle(id); });
  result.potionCapacity = value.potionCapacity;
  return result;
}

protocol::EnemyView ToProtocol(const cts::battle::EnemyView& value) {
  protocol::EnemyView result;
  result.phase = value.phase;
  result.combatant = ToProtocol(value.combatant);
  if (value.intent.has_value()) {
    result.intent = ToProtocol(*value.intent);
  }
  return result;
}

cts::battle::EnemyView ToBattle(const protocol::EnemyView& value) {
  cts::battle::EnemyView result;
  result.phase = value.phase;
  result.combatant = ToBattle(value.combatant);
  if (value.intent.has_value()) {
    result.intent = ToBattle(*value.intent);
  }
  return result;
}

protocol::BattleSnapshot ToProtocol(const cts::battle::BattleSnapshot& value) {
  protocol::BattleSnapshot result;
  result.stamp = ToProtocol(value.stamp);
  result.phase = ToProtocol(value.phase);
  result.players.reserve(value.players.size());
  for (const cts::battle::PlayerView& player : value.players) {
    result.players.push_back(ToProtocol(player));
  }
  result.enemies.reserve(value.enemies.size());
  for (const cts::battle::EnemyView& enemy : value.enemies) {
    result.enemies.push_back(ToProtocol(enemy));
  }
  if (value.pendingChoice.has_value()) {
    result.pendingChoice = ToProtocol(*value.pendingChoice);
  }
  if (value.outcome.has_value()) {
    result.outcome = ToProtocol(*value.outcome);
  }
  result.lastEvent = value.lastEvent;
  return result;
}

cts::battle::BattleSnapshot ToBattle(const protocol::BattleSnapshot& value) {
  cts::battle::BattleSnapshot result;
  result.stamp = ToBattle(value.stamp);
  result.phase = ToBattle(value.phase);
  result.players.reserve(value.players.size());
  for (const protocol::PlayerView& player : value.players) {
    result.players.push_back(ToBattle(player));
  }
  result.enemies.reserve(value.enemies.size());
  for (const protocol::EnemyView& enemy : value.enemies) {
    result.enemies.push_back(ToBattle(enemy));
  }
  if (value.pendingChoice.has_value()) {
    result.pendingChoice = ToBattle(*value.pendingChoice);
  }
  if (value.outcome.has_value()) {
    result.outcome = ToBattle(*value.outcome);
  }
  result.lastEvent = value.lastEvent;
  return result;
}

// ---------- 命令与回执 ----------
protocol::PlayCardCommand ToProtocol(
    const cts::battle::PlayCardCommand& value) {
  protocol::PlayCardCommand result;
  result.card = ToProtocol(value.card);
  result.targets = ConvertList<cts::battle::EntityId, protocol::EntityId>(
      value.targets, [](cts::battle::EntityId id) { return ToProtocol(id); });
  return result;
}

cts::battle::PlayCardCommand ToBattle(const protocol::PlayCardCommand& value) {
  cts::battle::PlayCardCommand result;
  result.card = ToBattle(value.card);
  result.targets = ConvertList<protocol::EntityId, cts::battle::EntityId>(
      value.targets, [](protocol::EntityId id) { return ToBattle(id); });
  return result;
}

protocol::ChooseTargetCommand ToProtocol(
    const cts::battle::ChooseTargetCommand& value) {
  protocol::ChooseTargetCommand result;
  result.request = ToProtocol(value.request);
  result.targets = ConvertList<cts::battle::EntityId, protocol::EntityId>(
      value.targets, [](cts::battle::EntityId id) { return ToProtocol(id); });
  return result;
}

cts::battle::ChooseTargetCommand ToBattle(
    const protocol::ChooseTargetCommand& value) {
  cts::battle::ChooseTargetCommand result;
  result.request = ToBattle(value.request);
  result.targets = ConvertList<protocol::EntityId, cts::battle::EntityId>(
      value.targets, [](protocol::EntityId id) { return ToBattle(id); });
  return result;
}

protocol::ChooseCardsCommand ToProtocol(
    const cts::battle::ChooseCardsCommand& value) {
  protocol::ChooseCardsCommand result;
  result.request = ToProtocol(value.request);
  result.cards =
      ConvertList<cts::battle::CardInstanceId, protocol::CardInstanceId>(
          value.cards,
          [](cts::battle::CardInstanceId id) { return ToProtocol(id); });
  return result;
}

cts::battle::ChooseCardsCommand ToBattle(
    const protocol::ChooseCardsCommand& value) {
  cts::battle::ChooseCardsCommand result;
  result.request = ToBattle(value.request);
  result.cards =
      ConvertList<protocol::CardInstanceId, cts::battle::CardInstanceId>(
          value.cards,
          [](protocol::CardInstanceId id) { return ToBattle(id); });
  return result;
}

protocol::UsePotionCommand ToProtocol(
    const cts::battle::UsePotionCommand& value) {
  protocol::UsePotionCommand result;
  result.potion = ToProtocol(value.potion);
  result.targets = ConvertList<cts::battle::EntityId, protocol::EntityId>(
      value.targets, [](cts::battle::EntityId id) { return ToProtocol(id); });
  result.slot = value.slot;
  return result;
}

cts::battle::UsePotionCommand ToBattle(
    const protocol::UsePotionCommand& value) {
  cts::battle::UsePotionCommand result;
  result.potion = ToBattle(value.potion);
  result.targets = ConvertList<protocol::EntityId, cts::battle::EntityId>(
      value.targets, [](protocol::EntityId id) { return ToBattle(id); });
  result.slot = value.slot;
  return result;
}

protocol::BattleCommand ToProtocol(const cts::battle::BattleCommand& value) {
  return std::visit(
      [](const auto& command) -> protocol::BattleCommand {
        using T = std::decay_t<decltype(command)>;
        if constexpr (std::is_same_v<T, cts::battle::PlayCardCommand>) {
          return ToProtocol(command);
        } else if constexpr (std::is_same_v<T, cts::battle::EndTurnCommand>) {
          return protocol::EndTurnCommand{};
        } else if constexpr (std::is_same_v<
                                 T, cts::battle::CancelEndTurnCommand>) {
          return protocol::CancelEndTurnCommand{};
        } else if constexpr (std::is_same_v<T,
                                            cts::battle::ChooseTargetCommand>) {
          return ToProtocol(command);
        } else if constexpr (std::is_same_v<T, cts::battle::UsePotionCommand>) {
          return ToProtocol(command);
        } else {
          static_assert(std::is_same_v<T, cts::battle::ChooseCardsCommand>,
                        "unhandled command");
          return ToProtocol(command);
        }
      },
      value);
}

cts::battle::BattleCommand ToBattle(const protocol::BattleCommand& value) {
  return std::visit(
      [](const auto& command) -> cts::battle::BattleCommand {
        using T = std::decay_t<decltype(command)>;
        if constexpr (std::is_same_v<T, protocol::PlayCardCommand>) {
          return ToBattle(command);
        } else if constexpr (std::is_same_v<T, protocol::EndTurnCommand>) {
          return cts::battle::EndTurnCommand{};
        } else if constexpr (std::is_same_v<T,
                                            protocol::CancelEndTurnCommand>) {
          return cts::battle::CancelEndTurnCommand{};
        } else if constexpr (std::is_same_v<T, protocol::ChooseTargetCommand>) {
          return ToBattle(command);
        } else if constexpr (std::is_same_v<T, protocol::UsePotionCommand>) {
          return ToBattle(command);
        } else {
          static_assert(std::is_same_v<T, protocol::ChooseCardsCommand>,
                        "unhandled command");
          return ToBattle(command);
        }
      },
      value);
}

protocol::CommandEnvelope ToProtocol(
    const cts::battle::CommandEnvelope& value) {
  protocol::CommandEnvelope result;
  result.observed = ToProtocol(value.observed);
  result.claimedPlayer = ToProtocol(value.claimedPlayer);
  result.id = ToProtocol(value.id);
  result.clientSequence = value.clientSequence;
  result.command = ToProtocol(value.command);
  return result;
}

cts::battle::CommandEnvelope ToBattle(const protocol::CommandEnvelope& value) {
  cts::battle::CommandEnvelope result;
  result.observed = ToBattle(value.observed);
  result.claimedPlayer = ToBattle(value.claimedPlayer);
  result.id = ToBattle(value.id);
  result.clientSequence = value.clientSequence;
  result.command = ToBattle(value.command);
  return result;
}

protocol::CommandKey ToProtocol(const cts::battle::CommandKey& value) {
  protocol::CommandKey result;
  result.battle = ToProtocol(value.battle);
  result.player = ToProtocol(value.player);
  result.id = ToProtocol(value.id);
  return result;
}

cts::battle::CommandKey ToBattle(const protocol::CommandKey& value) {
  cts::battle::CommandKey result;
  result.battle = ToBattle(value.battle);
  result.player = ToBattle(value.player);
  result.id = ToBattle(value.id);
  return result;
}

protocol::CommandResult ToProtocol(const cts::battle::CommandResult& value) {
  protocol::CommandResult result;
  result.key = ToProtocol(value.key);
  result.state = ToProtocol(value.state);
  result.error = ToProtocol(value.error);
  if (value.order.has_value()) {
    result.order = *value.order;
  }
  result.nextExpectedSequence = value.nextExpectedSequence;
  result.version = value.version;
  if (value.pendingChoice.has_value()) {
    result.pendingChoice = ToProtocol(*value.pendingChoice);
  }
  return result;
}

cts::battle::CommandResult ToBattle(const protocol::CommandResult& value) {
  cts::battle::CommandResult result;
  result.key = ToBattle(value.key);
  result.state = ToBattleCommandState(value.state);
  result.error = ToBattleCommandError(value.error);
  result.order = value.order;
  result.nextExpectedSequence = value.nextExpectedSequence;
  result.version = value.version;
  if (value.pendingChoice.has_value()) {
    result.pendingChoice = ToBattle(*value.pendingChoice);
  }
  return result;
}

std::optional<protocol::BattleResolution> BuildResolution(
    const protocol::BattleSnapshot& snapshot) {
  if (!snapshot.outcome.has_value()) {
    return std::nullopt;
  }
  protocol::BattleResolution resolution;
  resolution.battle = snapshot.stamp.battle;
  resolution.outcome = *snapshot.outcome;
  resolution.players.reserve(snapshot.players.size());
  for (const protocol::PlayerView& player : snapshot.players) {
    protocol::PlayerBattleResolution part;
    part.player = player.player;
    part.hp = player.combatant.hp;
    part.maxHp = player.combatant.maxHp;
    resolution.players.push_back(part);
  }
  return resolution;
}

protocol::BattleUpdate ToProtocol(const cts::battle::BattleUpdate& value) {
  protocol::BattleUpdate result;
  result.results.reserve(value.results.size());
  for (const cts::battle::CommandResult& receipt : value.results) {
    result.results.push_back(ToProtocol(receipt));
  }
  if (value.frame.has_value()) {
    result.frame = ToProtocol(*value.frame);
    result.resolution = BuildResolution(result.frame->snapshot);
  }
  if (value.stopped.has_value()) {
    result.stopped = ToProtocol(*value.stopped);
  }
  return result;
}

cts::battle::BattleUpdate ToBattle(const protocol::BattleUpdate& value) {
  cts::battle::BattleUpdate result;
  result.results.reserve(value.results.size());
  for (const protocol::CommandResult& receipt : value.results) {
    result.results.push_back(ToBattle(receipt));
  }
  if (value.frame.has_value()) {
    result.frame = ToBattle(*value.frame);
  }
  if (value.stopped.has_value()) {
    result.stopped = ToBattle(*value.stopped);
  }
  return result;
}

// ---------- 事件 ----------
protocol::CardPlayedEvent ToProtocol(
    const cts::battle::CardPlayedEvent& value) {
  return protocol::CardPlayedEvent{ToProtocol(value.player),
                                   ToProtocol(value.card)};
}

cts::battle::CardPlayedEvent ToBattle(const protocol::CardPlayedEvent& value) {
  return cts::battle::CardPlayedEvent{ToBattle(value.player),
                                      ToBattle(value.card)};
}

protocol::CardDrawnEvent ToProtocol(const cts::battle::CardDrawnEvent& value) {
  return protocol::CardDrawnEvent{ToProtocol(value.player),
                                  ToProtocol(value.card)};
}

cts::battle::CardDrawnEvent ToBattle(const protocol::CardDrawnEvent& value) {
  return cts::battle::CardDrawnEvent{ToBattle(value.player),
                                     ToBattle(value.card)};
}

protocol::CardMovedEvent ToProtocol(const cts::battle::CardMovedEvent& value) {
  return protocol::CardMovedEvent{ToProtocol(value.player),
                                  ToProtocol(value.card),
                                  ToProtocol(value.from), ToProtocol(value.to)};
}

cts::battle::CardMovedEvent ToBattle(const protocol::CardMovedEvent& value) {
  return cts::battle::CardMovedEvent{ToBattle(value.player),
                                     ToBattle(value.card), ToBattle(value.from),
                                     ToBattle(value.to)};
}

protocol::PileReshuffledEvent ToProtocol(
    const cts::battle::PileReshuffledEvent& value) {
  return protocol::PileReshuffledEvent{ToProtocol(value.player), value.count};
}

cts::battle::PileReshuffledEvent ToBattle(
    const protocol::PileReshuffledEvent& value) {
  return cts::battle::PileReshuffledEvent{ToBattle(value.player), value.count};
}

protocol::DamageAppliedEvent ToProtocol(
    const cts::battle::DamageAppliedEvent& value) {
  protocol::DamageAppliedEvent result;
  if (value.source.has_value()) {
    result.source = ToProtocol(*value.source);
  }
  result.target = ToProtocol(value.target);
  result.kind = ToProtocol(value.kind);
  result.blockAbsorbed = value.blockAbsorbed;
  result.hpLost = value.hpLost;
  return result;
}

cts::battle::DamageAppliedEvent ToBattle(
    const protocol::DamageAppliedEvent& value) {
  cts::battle::DamageAppliedEvent result;
  if (value.source.has_value()) {
    result.source = ToBattle(*value.source);
  }
  result.target = ToBattle(value.target);
  result.kind = ToBattle(value.kind);
  result.blockAbsorbed = value.blockAbsorbed;
  result.hpLost = value.hpLost;
  return result;
}

protocol::StatusChangedEvent ToProtocol(
    const cts::battle::StatusChangedEvent& value) {
  return protocol::StatusChangedEvent{ToProtocol(value.target),
                                      ToProtocol(value.status), value.stacks};
}

cts::battle::StatusChangedEvent ToBattle(
    const protocol::StatusChangedEvent& value) {
  return cts::battle::StatusChangedEvent{ToBattle(value.target),
                                         ToBattle(value.status), value.stacks};
}

protocol::EnemyIntentChangedEvent ToProtocol(
    const cts::battle::EnemyIntentChangedEvent& value) {
  protocol::EnemyIntentChangedEvent result;
  result.enemy = ToProtocol(value.enemy);
  if (value.intent.has_value()) {
    result.intent = ToProtocol(*value.intent);
  }
  return result;
}

cts::battle::EnemyIntentChangedEvent ToBattle(
    const protocol::EnemyIntentChangedEvent& value) {
  cts::battle::EnemyIntentChangedEvent result;
  result.enemy = ToBattle(value.enemy);
  if (value.intent.has_value()) {
    result.intent = ToBattle(*value.intent);
  }
  return result;
}

protocol::EnemyDiedEvent ToProtocol(const cts::battle::EnemyDiedEvent& value) {
  return protocol::EnemyDiedEvent{ToProtocol(value.enemy)};
}

cts::battle::EnemyDiedEvent ToBattle(const protocol::EnemyDiedEvent& value) {
  return cts::battle::EnemyDiedEvent{ToBattle(value.enemy)};
}

protocol::ReadyChangedEvent ToProtocol(
    const cts::battle::ReadyChangedEvent& value) {
  return protocol::ReadyChangedEvent{ToProtocol(value.player), value.ready};
}

cts::battle::ReadyChangedEvent ToBattle(
    const protocol::ReadyChangedEvent& value) {
  return cts::battle::ReadyChangedEvent{ToBattle(value.player), value.ready};
}

protocol::PhaseChangedEvent ToProtocol(
    const cts::battle::PhaseChangedEvent& value) {
  return protocol::PhaseChangedEvent{ToProtocol(value.phase), value.round};
}

cts::battle::PhaseChangedEvent ToBattle(
    const protocol::PhaseChangedEvent& value) {
  return cts::battle::PhaseChangedEvent{ToBattle(value.phase), value.round};
}

protocol::ChoiceRequestedEvent ToProtocol(
    const cts::battle::ChoiceRequestedEvent& value) {
  return protocol::ChoiceRequestedEvent{ToProtocol(value.choice)};
}

cts::battle::ChoiceRequestedEvent ToBattle(
    const protocol::ChoiceRequestedEvent& value) {
  return cts::battle::ChoiceRequestedEvent{ToBattle(value.choice)};
}

protocol::PlayerDiedEvent ToProtocol(
    const cts::battle::PlayerDiedEvent& value) {
  return protocol::PlayerDiedEvent{ToProtocol(value.player)};
}

cts::battle::PlayerDiedEvent ToBattle(const protocol::PlayerDiedEvent& value) {
  return cts::battle::PlayerDiedEvent{ToBattle(value.player)};
}

protocol::PlayerRevivedEvent ToProtocol(
    const cts::battle::PlayerRevivedEvent& value) {
  return protocol::PlayerRevivedEvent{ToProtocol(value.player), value.hp,
                                      value.maxHp};
}

cts::battle::PlayerRevivedEvent ToBattle(
    const protocol::PlayerRevivedEvent& value) {
  return cts::battle::PlayerRevivedEvent{ToBattle(value.player), value.hp,
                                         value.maxHp};
}

protocol::BattleEndedEvent ToProtocol(
    const cts::battle::BattleEndedEvent& value) {
  return protocol::BattleEndedEvent{ToProtocol(value.outcome)};
}

cts::battle::BattleEndedEvent ToBattle(
    const protocol::BattleEndedEvent& value) {
  return cts::battle::BattleEndedEvent{ToBattle(value.outcome)};
}

// P6：只做值转换，不重新结算资源。
protocol::EnergyGainedEvent ToProtocol(
    const cts::battle::EnergyGainedEvent& value) {
  return {ToProtocol(value.player), value.amount};
}
cts::battle::EnergyGainedEvent ToBattle(
    const protocol::EnergyGainedEvent& value) {
  return {ToBattle(value.player), value.amount};
}

// P6：只做值转换，不重新结算资源。
protocol::HpHealedEvent ToProtocol(const cts::battle::HpHealedEvent& value) {
  return {ToProtocol(value.player), value.amount};
}
cts::battle::HpHealedEvent ToBattle(const protocol::HpHealedEvent& value) {
  return {ToBattle(value.player), value.amount};
}

// G4：同场转阶段只转换事实，不重新触发胜利。
protocol::EnemyPhaseChangedEvent ToProtocol(
    const cts::battle::EnemyPhaseChangedEvent& value) {
  return {ToProtocol(value.enemy), value.phase, value.hp, value.maxHp};
}
cts::battle::EnemyPhaseChangedEvent ToBattle(
    const protocol::EnemyPhaseChangedEvent& value) {
  return {ToBattle(value.enemy), value.phase, value.hp, value.maxHp};
}
protocol::CardChangedEvent ToProtocol(
    const cts::battle::CardChangedEvent& value) {
  return {ToProtocol(value.player),
          static_cast<protocol::CardChangeKind>(value.kind),
          ToProtocol(value.card), ToProtocol(value.zone),
          value.previous ? std::optional{ToProtocol(*value.previous)}
                         : std::nullopt};
}

cts::battle::CardChangedEvent ToBattle(
    const protocol::CardChangedEvent& value) {
  return {
      ToBattle(value.player),
      static_cast<cts::battle::CardChangeKind>(value.kind),
      ToBattle(value.card), ToBattle(value.zone),
      value.previous ? std::optional{ToBattle(*value.previous)} : std::nullopt};
}

static protocol::PrivateCardChangeEvent ToProtocol(
    const cts::battle::PrivateCardChangeEvent& value) {
  protocol::PrivateCardChangeEvent result;
  for (const auto& change : value.outcomes)
    result.outcomes.push_back(
        {ToProtocol(change.player),
         static_cast<protocol::CardChangeKind>(change.kind),
         ToProtocol(change.result)});
  return result;
}

static cts::battle::PrivateCardChangeEvent ToBattle(
    const protocol::PrivateCardChangeEvent& value) {
  cts::battle::PrivateCardChangeEvent result;
  for (const auto& change : value.outcomes)
    result.outcomes.push_back(
        {ToBattle(change.player),
         static_cast<cts::battle::CardChangeKind>(change.kind),
         ToBattle(change.result)});
  return result;
}

protocol::AllyAttackAssistEvent ToProtocol(
    const cts::battle::AllyAttackAssistEvent& value) {
  return {ToProtocol(value.player), value.prevented, value.bonus};
}

cts::battle::AllyAttackAssistEvent ToBattle(
    const protocol::AllyAttackAssistEvent& value) {
  return {ToBattle(value.player), value.prevented, value.bonus};
}

protocol::BattleEventData ToProtocol(
    const cts::battle::BattleEventData& value) {
  return std::visit(
      [](const auto& event) -> protocol::BattleEventData {
        using T = std::decay_t<decltype(event)>;
        if constexpr (std::is_same_v<T, cts::battle::CardPlayedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T, cts::battle::CardDrawnEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T, cts::battle::CardMovedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T,
                                            cts::battle::PileReshuffledEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T,
                                            cts::battle::DamageAppliedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T,
                                            cts::battle::StatusChangedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<
                                 T, cts::battle::EnemyIntentChangedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T, cts::battle::EnemyDiedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T,
                                            cts::battle::ReadyChangedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T,
                                            cts::battle::PhaseChangedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<
                                 T, cts::battle::ChoiceRequestedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T, cts::battle::PlayerDiedEvent>) {
          return ToProtocol(event);
        } else if constexpr (std::is_same_v<T,
                                            cts::battle::PlayerRevivedEvent>) {
          return ToProtocol(event);
        } else {
          static_assert(
              std::is_same_v<T, cts::battle::BattleEndedEvent> ||
                  std::is_same_v<T, cts::battle::EnergyGainedEvent> ||
                  std::is_same_v<T, cts::battle::HpHealedEvent> ||
                  std::is_same_v<T, cts::battle::EnemyPhaseChangedEvent> ||
                  std::is_same_v<T, cts::battle::CardChangedEvent> ||
                  std::is_same_v<T, cts::battle::PrivateCardChangeEvent> ||
                  std::is_same_v<T, cts::battle::AllyAttackAssistEvent>,
              "unhandled event");
          return ToProtocol(event);
        }
      },
      value);
}

cts::battle::BattleEventData ToBattle(const protocol::BattleEventData& value) {
  return std::visit(
      [](const auto& event) -> cts::battle::BattleEventData {
        using T = std::decay_t<decltype(event)>;
        if constexpr (std::is_same_v<T, protocol::CardPlayedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::CardDrawnEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::CardMovedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::PileReshuffledEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::DamageAppliedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::StatusChangedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<
                                 T, protocol::EnemyIntentChangedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::EnemyDiedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::ReadyChangedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::PhaseChangedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T,
                                            protocol::ChoiceRequestedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::PlayerDiedEvent>) {
          return ToBattle(event);
        } else if constexpr (std::is_same_v<T, protocol::PlayerRevivedEvent>) {
          return ToBattle(event);
        } else {
          static_assert(
              std::is_same_v<T, protocol::BattleEndedEvent> ||
                  std::is_same_v<T, protocol::EnergyGainedEvent> ||
                  std::is_same_v<T, protocol::HpHealedEvent> ||
                  std::is_same_v<T, protocol::EnemyPhaseChangedEvent> ||
                  std::is_same_v<T, protocol::CardChangedEvent> ||
                  std::is_same_v<T, protocol::PrivateCardChangeEvent> ||
                  std::is_same_v<T, protocol::AllyAttackAssistEvent>,
              "unhandled event");
          return ToBattle(event);
        }
      },
      value);
}

protocol::BattleEvent ToProtocol(const cts::battle::BattleEvent& value) {
  protocol::BattleEvent result;
  result.battle = ToProtocol(value.battle);
  result.version = value.version;
  result.sequence = value.sequence;
  result.data = ToProtocol(value.data);
  return result;
}

cts::battle::BattleEvent ToBattle(const protocol::BattleEvent& value) {
  cts::battle::BattleEvent result;
  result.battle = ToBattle(value.battle);
  result.version = value.version;
  result.sequence = value.sequence;
  result.data = ToBattle(value.data);
  return result;
}

protocol::BattleFrame ToProtocol(const cts::battle::BattleFrame& value) {
  protocol::BattleFrame result;
  result.snapshot = ToProtocol(value.snapshot);
  result.events.reserve(value.events.size());
  for (const cts::battle::BattleEvent& event : value.events) {
    result.events.push_back(ToProtocol(event));
  }
  return result;
}

cts::battle::BattleFrame ToBattle(const protocol::BattleFrame& value) {
  cts::battle::BattleFrame result;
  result.snapshot = ToBattle(value.snapshot);
  result.events.reserve(value.events.size());
  for (const protocol::BattleEvent& event : value.events) {
    result.events.push_back(ToBattle(event));
  }
  return result;
}

// ---------- 入场配置 ----------
protocol::DeckEntry ToProtocol(const cts::battle::DeckEntry& value) {
  protocol::DeckEntry result;
  result.definition = ToProtocol(value.definition);
  result.upgraded = value.upgraded;
  return result;
}

cts::battle::DeckEntry ToBattle(const protocol::DeckEntry& value) {
  cts::battle::DeckEntry result;
  result.definition = ToBattle(value.definition);
  result.upgraded = value.upgraded;
  return result;
}

protocol::PlayerSetup ToProtocol(const cts::battle::PlayerSetup& value) {
  protocol::PlayerSetup result;
  result.player = ToProtocol(value.player);
  result.character = ToProtocol(value.character);
  result.hp = value.hp;
  result.maxHp = value.maxHp;
  result.permanentDeck.reserve(value.permanentDeck.size());
  for (const cts::battle::DeckEntry& entry : value.permanentDeck) {
    result.permanentDeck.push_back(ToProtocol(entry));
  }
  result.relics.reserve(value.relics.size());
  for (const cts::battle::RelicDefinitionId relic : value.relics) {
    result.relics.push_back(ToProtocol(relic));
  }
  return result;
}

cts::battle::PlayerSetup ToBattle(const protocol::PlayerSetup& value) {
  cts::battle::PlayerSetup result;
  result.player = ToBattle(value.player);
  result.character = ToBattle(value.character);
  result.hp = value.hp;
  result.maxHp = value.maxHp;
  result.permanentDeck.reserve(value.permanentDeck.size());
  for (const protocol::DeckEntry& entry : value.permanentDeck) {
    result.permanentDeck.push_back(ToBattle(entry));
  }
  result.relics.reserve(value.relics.size());
  for (const protocol::RelicDefinitionId relic : value.relics) {
    result.relics.push_back(ToBattle(relic));
  }
  return result;
}

protocol::BattleSetup ToProtocol(const cts::battle::BattleSetup& value) {
  protocol::BattleSetup result;
  result.battle = ToProtocol(value.battle);
  result.seed = value.seed;
  result.players.reserve(value.players.size());
  for (const cts::battle::PlayerSetup& player : value.players) {
    result.players.push_back(ToProtocol(player));
  }
  result.encounter =
      ConvertList<cts::battle::EnemyDefinitionId, protocol::EnemyDefinitionId>(
          value.encounter,
          [](cts::battle::EnemyDefinitionId id) { return ToProtocol(id); });
  return result;
}

cts::battle::BattleSetup ToBattle(const protocol::BattleSetup& value) {
  cts::battle::BattleSetup result;
  result.battle = ToBattle(value.battle);
  result.seed = value.seed;
  result.players.reserve(value.players.size());
  for (const protocol::PlayerSetup& player : value.players) {
    result.players.push_back(ToBattle(player));
  }
  result.encounter =
      ConvertList<protocol::EnemyDefinitionId, cts::battle::EnemyDefinitionId>(
          value.encounter,
          [](protocol::EnemyDefinitionId id) { return ToBattle(id); });
  return result;
}

}  // namespace cts::network
