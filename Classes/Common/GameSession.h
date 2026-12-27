// 一局冒险的共享上下文：由 B 的正式 AdventureRun 持有唯一永久状态。
#ifndef COCOSTHESPIRE_FRAMEWORK_GAME_SESSION_H_
#define COCOSTHESPIRE_FRAMEWORK_GAME_SESSION_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Common/BossTestConfig.h"
#include "Common/GameTypes.h"
#include "Common/UiRandom.h"
#include "Content/AdventureBattleClient.h"
#include "Content/AdventureRun.h"
#include "Content/Potions/PotionCatalog.h"

namespace cocosthespire {

struct MapNode
{
    int id = 0;
    int floor = 0;   // 常规地图 1..11，最终地图 1..2
    int column = 2;  // 0..4，5 列网格
    NodeType type = NodeType::kBattle;
    std::vector<int> next;
    bool cleared = false;
};

/// 地图显示投影：节点与连线来自 B 的 StageMap，实际进度以 AdventureRun 为准。
class RunMap
{
public:
    const std::vector<MapNode>& nodes() const
    {
        return nodes_;
    }
    const MapNode* Find(int id) const;
    std::vector<int> AvailableNodes(int current_id) const;

    void SetNodes(std::vector<MapNode> nodes)
    {
        nodes_ = std::move(nodes);
    }

private:
    std::vector<MapNode> nodes_;
};

class GameSession
{
public:
    static GameSession& Get();
    // 不接触正式单机单例；返回拥有一场已启动战斗的临时会话。
    static std::unique_ptr<GameSession> CreateBossTest(const BossTestConfig& config);
    // 隔离的铁甲战士教学会话；固定路线和事件，沿用正式战斗和结算，不读写存档。
    static std::unique_ptr<GameSession> CreateTutorial(unsigned seed);
    bool IsTutorial() const { return tutorial_; }
    static CharacterData BuildCharacterData(std::uint32_t definition_id);
    static CardData BuildCardData(battle::DeckEntry entry);

    void StartNewRun(const CharacterData& character, unsigned seed,
                     std::optional<cts::content::AncientResult> ancient = std::nullopt);
    void Reset();

    bool HasRun() const
    {
        return run_ != nullptr;
    }

    const CharacterData& character() const
    {
        return character_;
    }

    const std::vector<CardData>& deck() const
    {
        return deck_;
    }
    const std::vector<std::string>& relics() const
    {
        return relics_;
    }
    int hp() const;
    int max_hp() const;
    int gold() const;
    int floor_number() const;
    int act() const;
    int normal_battles() const;
    bool IsFinalMap() const;
    bool IsDead() const;

    const RunMap& map() const
    {
        return map_;
    }

    int current_node() const
    {
        return current_node_;
    }
    NodeType current_node_type() const;

    /// 进入 B 地图节点；成功后永久状态与地图投影同步刷新。
    std::optional<cts::content::RoomResult> EnterNode(int id);

    /// 用当前房间开始一场正式战斗。失败时返回 false，不构造假战斗。
    bool BeginBattle();
    /// 将真实终局交回 AdventureRun；成功后再进入奖励/失败流程。
    bool FinishBattle();
    bool AbandonGame();
    const std::optional<std::pair<int, int>>& abandoned_hp() const { return abandoned_hp_; }
    // 本地调试快捷入口。
    bool DebugWinBattle();
    bool DebugAddGold(int amount);
    bool HasActiveBattle() const
    {
        return active_battle_.has_value();
    }
    std::optional<cts::battle::BattleId> active_battle() const
    {
        return active_battle_;
    }
    std::optional<cts::battle::BattleId> finished_battle() const
    {
        return finished_battle_;
    }
    void ClearFinishedBattle()
    {
        finished_battle_.reset();
    }

    std::optional<std::size_t> PendingCardRewardGroup() const;
    std::optional<cts::content::AdventureCardOffer> OpenCardRewards(std::size_t group = 0);
    bool ChooseCard(std::optional<std::size_t> selected, std::size_t group = 0);
    std::optional<cts::content::RelicOffer> OpenRelics();
    bool ChooseRelic(std::optional<std::size_t> slot,
                     std::optional<std::size_t> copy_target = std::nullopt);
    std::optional<cts::content::BossRelicOffer> OpenBossRelics();
    bool ChooseBossRelic(cts::battle::RelicDefinitionId id,
                         const std::vector<std::size_t>& targets = {});

    /// 商店：货架、购买卡牌/药水、删牌服务。全部由 AdventureRun 校验与扣款。
    std::optional<cts::content::ShopStock> OpenShopStock() const;
    bool BuyShopCard(std::size_t slot);
    bool BuyShopPotion(std::size_t slot, std::optional<std::size_t> replace = std::nullopt);
    std::optional<int> ShopRemovalPrice() const;
    bool RemoveShopCard(std::size_t deck_index);
    /// 是否持有商店会员卡（用于展示折后价）。
    bool ShopMember() const;
    /// 当前持有药水与栏位（商店替换、界面展示用）。
    std::vector<cts::content::PotionId> held_potions() const;
    int potion_capacity() const;
    /// 在非战斗界面使用一瓶局外可用药水（回血）；成功只移除该槽位。
    bool UsePotionOutsideBattle(std::size_t slot);
    bool DiscardPotion(std::size_t slot);
    bool AdvanceStage();
    bool Camp(cts::content::CampAction action,
              std::optional<std::size_t> target = std::nullopt);
    bool Vote(std::size_t option);
    bool SettleEvent();
    /// 教学事件必须确认正式回执和物品已到账；关闭临时房间事务，不写盘。
    bool CompleteTutorialEvent();
    /// 只按玩家明确选择的目标结算事件，不代选、不自动尝试。
    bool SettleEventWithTargets(const cts::content::EventTargets& targets,
                                const cts::content::EventRelicTargets& trade_ins = {});
    const cts::content::EventRoom* current_event() const;
    std::vector<cts::battle::DeckEntry> EventCardOffer(std::size_t group) const;
    bool ChooseEventCard(std::size_t group, std::optional<std::size_t> selected);

    cts::content::AdventureRun* run()
    {
        return run_.get();
    }
    const cts::content::AdventureRun* run() const
    {
        return run_.get();
    }
    cts::content::AdventureBattleClient* battle_client()
    {
        return battle_client_.get();
    }
    UiRandom& random()
    {
        return *random_;
    }

    /// 实际开战阵容，顺序包含尚未登场但已有实体的保留槽。
    const std::vector<battle::EnemyDefinitionId>& current_enemy_lineup() const;

    int cards_played() const
    {
        return cards_played_;
    }
    void AddCardPlayed()
    {
        ++cards_played_;
    }
    int damage_dealt() const
    {
        return damage_dealt_;
    }
    void AddDamageDealt(int amount)
    {
        damage_dealt_ += amount;
    }

    unsigned seed() const
    {
        return seed_;
    }

    /// 地图安全存档；未退出的商店/事件不能通过此入口存档。
    bool SaveGame(const std::string& path) const;
    bool LoadGame(const std::string& path);

    /// 固定的房间入口检查点；已写入的商店/事件不会再覆盖它。
    bool SaveRoomEntry(const std::string& path);
    bool HasOpenRoomTransaction() const { return room_transaction_open_; }
    /// 仅在结算完整、玩家确认承担未保存风险时允许离开。
    bool CanLeaveCompletedRoom() const;
    bool LeaveCompletedRoomWithoutSaving();
    /// 返回地图时写入完成状态，失败保留房间及原存档。
    bool SaveCompletedRoom(const std::string& path);
    /// 赢得事件战以后、进一步事件奖励以前，替换旧的房间入口快照。
    bool HasUnsavedEventVictory() const { return event_victory_unsaved_; }
    bool ContinueWonEventWithoutSaving();
    bool SaveWonEvent(const std::string& path);
    std::optional<std::size_t> NextEventCardGroup() const;
    bool HasEventPotionReward() const;
    bool HasRoomEntryCheckpoint() const
    {
        return room_entry_.has_value();
    }
    void ClearRoomEntry()
    {
        room_entry_.reset();
        rollback_save_path_.clear();
    }
    /// 读档后是否需要自动重新进入保存时的房间。
    bool ShouldResumeRoom() const
    {
        return resume_room_;
    }
    void ClearResumeRoom()
    {
        resume_room_ = false;
    }
    /// 战斗房间尚未完成时，即使存档标志丢失也应重新进入。
    bool CurrentRoomNeedsResume() const
    {
        return run_ != nullptr && run_->CurrentRoomNeedsResume();
    }

private:
    explicit GameSession(bool tutorial = false) : tutorial_(tutorial) {}
    bool BeginBattleWithSeed(std::uint64_t battle_seed);
    void RefreshCaches();
    void ArchiveTerminalStatistics() const noexcept;
    bool CanContinueWonEvent() const;
    bool CanSaveCompletedRoom() const;
    bool WriteLiveCheckpoint(const std::string& path, bool resume_room) const;
    bool SaveSnapshot(const std::string& path,
                      const cts::content::AdventureCheckpoint& checkpoint, bool resume_room,
                      std::uint64_t next_battle_id, int cards_played, int damage_dealt,
                      const std::string& random_state) const;

    struct RoomEntrySnapshot
    {
        cts::content::AdventureCheckpoint checkpoint;
        int node = -1;
        std::uint64_t next_battle_id = 1;
        int cards_played = 0;
        int damage_dealt = 0;
        std::string random_state;
    };

    const bool tutorial_;
    CharacterData character_;
    std::unique_ptr<cts::content::AdventureRun> run_;
    std::unique_ptr<cts::content::AdventureBattleClient> battle_client_;
    std::unique_ptr<UiRandom> random_;
    RunMap map_;
    std::vector<CardData> deck_;
    std::vector<std::string> relics_;
    unsigned seed_ = 0;
    int current_node_ = -1;
    std::uint64_t next_battle_id_ = 1;
    std::optional<cts::battle::BattleId> active_battle_;
    std::optional<cts::battle::BattleId> finished_battle_;
    std::optional<std::pair<int, int>> abandoned_hp_;
    std::optional<std::pair<std::size_t, cts::content::Rarity>> card_reward_rarity_;
    int cards_played_ = 0;
    int damage_dealt_ = 0;
    std::optional<RoomEntrySnapshot> room_entry_;
    std::string rollback_save_path_;
    bool room_transaction_open_ = false;
    bool event_victory_unsaved_ = false;
    bool resume_room_ = false;
};

} // namespace cocosthespire

#endif // COCOSTHESPIRE_FRAMEWORK_GAME_SESSION_H_
