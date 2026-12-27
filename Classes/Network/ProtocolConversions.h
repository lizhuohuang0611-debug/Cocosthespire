/***************************************************************************
  文件名称：ProtocolConversions.h
  功    能：在 cts::protocol 网络值类型与 A 的 cts::battle 公共契约类型之间做显式转换。
  调用关系：BattleCoreAdapter、OnlineBattleClient、HostAdventure 与测试使用。
  说    明：两套类型字段相近但不是同一类型；枚举逐一映射，禁止直接 static_cast。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_PROTOCOL_CONVERSIONS_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_PROTOCOL_CONVERSIONS_H_

#include <optional>

#include "Core/Contracts/BattleProtocol.h"
#include "Protocol/WireTypes.h"

namespace cts::network {

// ---------- 强类型 ID ----------
protocol::BattleId ToProtocol(cts::battle::BattleId value);
cts::battle::BattleId ToBattle(protocol::BattleId value);
protocol::PlayerId ToProtocol(cts::battle::PlayerId value);
cts::battle::PlayerId ToBattle(protocol::PlayerId value);
protocol::EntityId ToProtocol(cts::battle::EntityId value);
cts::battle::EntityId ToBattle(protocol::EntityId value);
protocol::CardInstanceId ToProtocol(cts::battle::CardInstanceId value);
cts::battle::CardInstanceId ToBattle(protocol::CardInstanceId value);
protocol::CommandId ToProtocol(cts::battle::CommandId value);
cts::battle::CommandId ToBattle(protocol::CommandId value);
protocol::ChoiceRequestId ToProtocol(cts::battle::ChoiceRequestId value);
cts::battle::ChoiceRequestId ToBattle(protocol::ChoiceRequestId value);
protocol::CardDefinitionId ToProtocol(cts::battle::CardDefinitionId value);
cts::battle::CardDefinitionId ToBattle(protocol::CardDefinitionId value);
protocol::PotionDefinitionId ToProtocol(cts::battle::PotionDefinitionId value);
cts::battle::PotionDefinitionId ToBattle(protocol::PotionDefinitionId value);
protocol::CharacterDefinitionId ToProtocol(
    cts::battle::CharacterDefinitionId value);
cts::battle::CharacterDefinitionId ToBattle(
    protocol::CharacterDefinitionId value);
protocol::EnemyDefinitionId ToProtocol(cts::battle::EnemyDefinitionId value);
cts::battle::EnemyDefinitionId ToBattle(protocol::EnemyDefinitionId value);
protocol::RelicDefinitionId ToProtocol(cts::battle::RelicDefinitionId value);
cts::battle::RelicDefinitionId ToBattle(protocol::RelicDefinitionId value);
protocol::StatusTypeId ToProtocol(cts::battle::StatusTypeId value);
cts::battle::StatusTypeId ToBattle(protocol::StatusTypeId value);

// ---------- 枚举（逐项核对） ----------
protocol::BattlePhase ToProtocol(cts::battle::BattlePhase value);
cts::battle::BattlePhase ToBattle(protocol::BattlePhase value);
protocol::BattleOutcome ToProtocol(cts::battle::BattleOutcome value);
cts::battle::BattleOutcome ToBattle(protocol::BattleOutcome value);
protocol::CardZone ToProtocol(cts::battle::CardZone value);
cts::battle::CardZone ToBattle(protocol::CardZone value);
protocol::DamageKind ToProtocol(cts::battle::DamageKind value);
cts::battle::DamageKind ToBattle(protocol::DamageKind value);
protocol::TargetDomain ToProtocol(cts::battle::TargetDomain value);
cts::battle::TargetDomain ToBattle(protocol::TargetDomain value);
protocol::IntentKind ToProtocol(cts::battle::IntentKind value);
cts::battle::IntentKind ToBattle(protocol::IntentKind value);
protocol::CommandState ToProtocol(cts::battle::CommandState value);
protocol::CommandError ToProtocol(cts::battle::CommandError value);
protocol::BattleStopReason ToProtocol(cts::battle::BattleStopReason value);
cts::battle::BattleStopReason ToBattle(protocol::BattleStopReason value);
protocol::SetupError ToProtocol(cts::battle::SetupError value);

// ---------- 视图与快照 ----------
protocol::BattleViewStamp ToProtocol(const cts::battle::BattleViewStamp& value);
cts::battle::BattleViewStamp ToBattle(const protocol::BattleViewStamp& value);
protocol::StatusView ToProtocol(const cts::battle::StatusView& value);
cts::battle::StatusView ToBattle(const protocol::StatusView& value);
protocol::CombatantView ToProtocol(const cts::battle::CombatantView& value);
cts::battle::CombatantView ToBattle(const protocol::CombatantView& value);
protocol::CardView ToProtocol(const cts::battle::CardView& value);
cts::battle::CardView ToBattle(const protocol::CardView& value);
protocol::TargetRule ToProtocol(const cts::battle::TargetRule& value);
cts::battle::TargetRule ToBattle(const protocol::TargetRule& value);
protocol::IntentPreview ToProtocol(const cts::battle::IntentPreview& value);
cts::battle::IntentPreview ToBattle(const protocol::IntentPreview& value);
protocol::EnemyIntent ToProtocol(const cts::battle::EnemyIntent& value);
cts::battle::EnemyIntent ToBattle(const protocol::EnemyIntent& value);
protocol::PileCounts ToProtocol(const cts::battle::PileCounts& value);
cts::battle::PileCounts ToBattle(const protocol::PileCounts& value);
protocol::ChoiceView ToProtocol(const cts::battle::ChoiceView& value);
cts::battle::ChoiceView ToBattle(const protocol::ChoiceView& value);
protocol::PlayerView ToProtocol(const cts::battle::PlayerView& value);
cts::battle::PlayerView ToBattle(const protocol::PlayerView& value);
protocol::EnemyView ToProtocol(const cts::battle::EnemyView& value);
cts::battle::EnemyView ToBattle(const protocol::EnemyView& value);
protocol::BattleSnapshot ToProtocol(const cts::battle::BattleSnapshot& value);
cts::battle::BattleSnapshot ToBattle(const protocol::BattleSnapshot& value);

// ---------- 命令与回执 ----------
protocol::PlayCardCommand ToProtocol(const cts::battle::PlayCardCommand& value);
cts::battle::PlayCardCommand ToBattle(const protocol::PlayCardCommand& value);
protocol::ChooseTargetCommand ToProtocol(
    const cts::battle::ChooseTargetCommand& value);
cts::battle::ChooseTargetCommand ToBattle(
    const protocol::ChooseTargetCommand& value);
protocol::ChooseCardsCommand ToProtocol(
    const cts::battle::ChooseCardsCommand& value);
cts::battle::ChooseCardsCommand ToBattle(
    const protocol::ChooseCardsCommand& value);
protocol::UsePotionCommand ToProtocol(
    const cts::battle::UsePotionCommand& value);
cts::battle::UsePotionCommand ToBattle(const protocol::UsePotionCommand& value);
protocol::BattleCommand ToProtocol(const cts::battle::BattleCommand& value);
cts::battle::BattleCommand ToBattle(const protocol::BattleCommand& value);
protocol::CommandEnvelope ToProtocol(const cts::battle::CommandEnvelope& value);
cts::battle::CommandEnvelope ToBattle(const protocol::CommandEnvelope& value);
protocol::CommandKey ToProtocol(const cts::battle::CommandKey& value);
cts::battle::CommandKey ToBattle(const protocol::CommandKey& value);
protocol::CommandResult ToProtocol(const cts::battle::CommandResult& value);
cts::battle::CommandResult ToBattle(const protocol::CommandResult& value);
protocol::BattleUpdate ToProtocol(const cts::battle::BattleUpdate& value);
cts::battle::BattleUpdate ToBattle(const protocol::BattleUpdate& value);

// ---------- 事件 ----------
protocol::CardPlayedEvent ToProtocol(const cts::battle::CardPlayedEvent& value);
cts::battle::CardPlayedEvent ToBattle(const protocol::CardPlayedEvent& value);
protocol::CardDrawnEvent ToProtocol(const cts::battle::CardDrawnEvent& value);
cts::battle::CardDrawnEvent ToBattle(const protocol::CardDrawnEvent& value);
protocol::CardMovedEvent ToProtocol(const cts::battle::CardMovedEvent& value);
cts::battle::CardMovedEvent ToBattle(const protocol::CardMovedEvent& value);
protocol::PileReshuffledEvent ToProtocol(
    const cts::battle::PileReshuffledEvent& value);
cts::battle::PileReshuffledEvent ToBattle(
    const protocol::PileReshuffledEvent& value);
protocol::DamageAppliedEvent ToProtocol(
    const cts::battle::DamageAppliedEvent& value);
cts::battle::DamageAppliedEvent ToBattle(
    const protocol::DamageAppliedEvent& value);
protocol::StatusChangedEvent ToProtocol(
    const cts::battle::StatusChangedEvent& value);
cts::battle::StatusChangedEvent ToBattle(
    const protocol::StatusChangedEvent& value);
protocol::EnemyIntentChangedEvent ToProtocol(
    const cts::battle::EnemyIntentChangedEvent& value);
cts::battle::EnemyIntentChangedEvent ToBattle(
    const protocol::EnemyIntentChangedEvent& value);
protocol::EnemyDiedEvent ToProtocol(const cts::battle::EnemyDiedEvent& value);
cts::battle::EnemyDiedEvent ToBattle(const protocol::EnemyDiedEvent& value);
protocol::ReadyChangedEvent ToProtocol(
    const cts::battle::ReadyChangedEvent& value);
cts::battle::ReadyChangedEvent ToBattle(
    const protocol::ReadyChangedEvent& value);
protocol::PhaseChangedEvent ToProtocol(
    const cts::battle::PhaseChangedEvent& value);
cts::battle::PhaseChangedEvent ToBattle(
    const protocol::PhaseChangedEvent& value);
protocol::ChoiceRequestedEvent ToProtocol(
    const cts::battle::ChoiceRequestedEvent& value);
cts::battle::ChoiceRequestedEvent ToBattle(
    const protocol::ChoiceRequestedEvent& value);
protocol::PlayerDiedEvent ToProtocol(const cts::battle::PlayerDiedEvent& value);
cts::battle::PlayerDiedEvent ToBattle(const protocol::PlayerDiedEvent& value);
protocol::PlayerRevivedEvent ToProtocol(
    const cts::battle::PlayerRevivedEvent& value);
cts::battle::PlayerRevivedEvent ToBattle(
    const protocol::PlayerRevivedEvent& value);
protocol::BattleEndedEvent ToProtocol(
    const cts::battle::BattleEndedEvent& value);
cts::battle::BattleEndedEvent ToBattle(const protocol::BattleEndedEvent& value);
protocol::EnergyGainedEvent ToProtocol(
    const cts::battle::EnergyGainedEvent& value);
cts::battle::EnergyGainedEvent ToBattle(
    const protocol::EnergyGainedEvent& value);
protocol::HpHealedEvent ToProtocol(const cts::battle::HpHealedEvent& value);
cts::battle::HpHealedEvent ToBattle(const protocol::HpHealedEvent& value);
protocol::EnemyPhaseChangedEvent ToProtocol(
    const cts::battle::EnemyPhaseChangedEvent& value);
cts::battle::EnemyPhaseChangedEvent ToBattle(
    const protocol::EnemyPhaseChangedEvent& value);
protocol::CardChangedEvent ToProtocol(
    const cts::battle::CardChangedEvent& value);
cts::battle::CardChangedEvent ToBattle(const protocol::CardChangedEvent& value);
protocol::BattleEventData ToProtocol(const cts::battle::BattleEventData& value);
cts::battle::BattleEventData ToBattle(const protocol::BattleEventData& value);
protocol::BattleEvent ToProtocol(const cts::battle::BattleEvent& value);
cts::battle::BattleEvent ToBattle(const protocol::BattleEvent& value);
protocol::BattleFrame ToProtocol(const cts::battle::BattleFrame& value);
cts::battle::BattleFrame ToBattle(const protocol::BattleFrame& value);

// ---------- 入场配置 ----------
protocol::DeckEntry ToProtocol(const cts::battle::DeckEntry& value);
cts::battle::DeckEntry ToBattle(const protocol::DeckEntry& value);
protocol::PlayerSetup ToProtocol(const cts::battle::PlayerSetup& value);
cts::battle::PlayerSetup ToBattle(const protocol::PlayerSetup& value);
protocol::BattleSetup ToProtocol(const cts::battle::BattleSetup& value);
cts::battle::BattleSetup ToBattle(const protocol::BattleSetup& value);

// 终局快照对应的结算摘要；非终局返回空。
std::optional<protocol::BattleResolution> BuildResolution(
    const protocol::BattleSnapshot& snapshot);

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_PROTOCOL_CONVERSIONS_H_
