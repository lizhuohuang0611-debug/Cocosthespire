#pragma once

// 过渡适配器：把契约的 IBattleClient 包装成界面层现有的 IBattleFacade。
// 目的：契约落地前界面不改动；A 的 LocalBattleClient 到位后替换构造参数即可。
// 后续应把 BattleScene 直接改为消费 BattleSnapshot，删除本适配器。

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "Common/IBattleFacade.h"
#include "Common/IBattleViewClient.h"

namespace cocosthespire {

class BattleFacadeAdapter : public IBattleFacade {
 public:
  explicit BattleFacadeAdapter(std::unique_ptr<IBattleViewClient> client,
                               battle::PlayerId local_player = battle::PlayerId{
                                   1});

  const BattleViewState& GetState() const override;
  PlayResult PlayCard(int hand_index, int target_enemy_id) override;
  std::optional<int> PreviewAttackDamage(int card_instance_id,
                                         int enemy_id) const override;
  PlayResult EndTurn() override;
  PlayResult ChooseCards(const std::vector<int>& card_instance_ids) override;
  PlayResult ChooseTargets(const std::vector<int>& entity_ids) override;
  PlayResult UsePotion(std::size_t slot, int potion_id,
                       std::optional<int> target_id) override;
  std::vector<BattleEvent> ConsumeEvents() override;
  std::vector<CardViewData> GetPileCards(PileKind pile) const override;
  bool IsOver() const override;
  void Poll() override;
  bool CombatActionPending() const override;
  std::optional<PlayResult> ConsumeCombatActionFailure() override;
  std::uint64_t Revision() const override;

 private:
  const battle::PlayerView* LocalPlayer(
      const battle::BattleSnapshot& snapshot) const;
  int ToViewEntity(battle::EntityId id) const;
  bool IsLocalEntity(battle::EntityId id) const;
  bool IsAllyEntity(battle::EntityId id) const;
  std::string TargetName(battle::EntityId id) const;
  PlayResult Submit(battle::BattleCommand command);
  void ApplyUpdates(std::vector<battle::BattleUpdate> updates,
                    std::optional<battle::CommandId> immediate = std::nullopt);
  void TrackChoice(const battle::BattleFrame& frame);
  void ConvertSnapshot(const battle::BattleSnapshot& snapshot) const;
  void AppendBlockDiff(const battle::BattleSnapshot& snapshot);
  void AppendEvent(const battle::BattleEvent& event,
                   const battle::BattleSnapshot& snapshot);

  std::unique_ptr<IBattleViewClient> client_;
  battle::PlayerId local_player_;
  mutable BattleViewState view_;
  std::optional<battle::BattleId> event_battle_;
  std::vector<BattleEvent> events_;
  struct ActionFlight {
    battle::BattleId battle;
    battle::CommandId id;
    bool playing;
    std::optional<battle::CommandResult> terminal;
  };
  std::optional<ActionFlight> action_flight_;
  std::optional<PlayResult> action_failure_;
  std::optional<battle::CommandId> pending_potion_use_;
  std::optional<battle::BattleVersion> pending_potion_version_;
  std::optional<battle::CardPlayedEvent> choice_source_;
  std::optional<battle::ChoiceRequestId> choice_request_;
  std::size_t next_choice_index_ = 0;
  std::string choice_prompt_;
  mutable bool over_ = false;
  mutable bool victory_ = false;
  mutable battle::EntityId local_entity_{1};
  mutable std::vector<battle::EntityId> ally_entities_;
  mutable std::uint64_t revision_ = 1;
  int prev_player_block_ = -1;
  std::unordered_map<int, int> prev_enemy_block_;
};

}  // namespace cocosthespire
