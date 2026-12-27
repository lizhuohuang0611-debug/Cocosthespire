// 战斗的只读快照与事件
#ifndef COCOSTHESPIRE_FRAMEWORK_BATTLE_VIEW_STATE_H_
#define COCOSTHESPIRE_FRAMEWORK_BATTLE_VIEW_STATE_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Common/GameTypes.h"

namespace cocosthespire {

struct IntentView
{
    IntentKind kind = IntentKind::kUnknown;
    int value = 0;
    int hits = 1;
    std::string text;
    std::string title;
    std::string follow_up;
};

struct PlayerView
{
    int id = 0;
    std::string name = "玩家";
    int hp = 80;
    int max_hp = 80;
    int block = 0;
    int energy = 3;
    int max_energy = 3;
    std::vector<StatusStack> statuses;
    bool alive = true;
    int poison_preview = 0;
};

struct AllyView
{
    bool present = false;
    int seat = 0; // protocol player id (host=1, guests=2..4)
    std::string name = "队友";
    int hp = 0;
    int max_hp = 0;
    int block = 0;
    bool ready = false;
    bool alive = true;
    std::vector<StatusStack> statuses;
    int poison_preview = 0;
};

struct EnemyView
{
    int id = 100;
    std::string name;
    int hp = 10;
    int max_hp = 10;
    int block = 0;
    std::vector<StatusStack> statuses;
    IntentView intent;
    bool alive = true;
    bool is_boss = false;
    bool has_intent = false;
    unsigned phase = 1;
    bool feigning = false;
    bool escaped = false;
    bool transition_guard = false;
    int poison_preview = 0;
};

struct PendingChoiceView
{
    bool active = false;
    bool card_choice = false; // true：选牌（手牌/牌堆）；false：选目标实体
    bool read_only = false;   // 联机中由队友做出选择时本地只读展示
    int request_id = 0;
    int min_count = 0;
    int max_count = 0;
    std::vector<int> option_ids;
    std::vector<std::string> labels;
    std::string prompt;
};

struct BattleViewState
{
    PlayerView player;
    AllyView ally; // first ally for backward compatibility
    std::vector<AllyView> allies; // all non-local players, snapshot order
    std::vector<EnemyView> enemies;
    std::vector<CardViewData> hand;
    int draw_pile_size = 0;
    int discard_pile_size = 0;
    int exhaust_pile_size = 0;
    TurnPhase phase = TurnPhase::kPlayerTurn;
    int turn_number = 1;
    bool battle_over = false;
    bool victory = false;
    PendingChoiceView pending_choice;
    // 来自权威快照的本席药水栏；未获房主回执前不在客户端扣除。
    std::vector<int> potion_ids;
    int potion_capacity = 0;
    bool self_ready = false;
    std::uint64_t battle_id = 0;
    std::uint64_t battle_version = 0;
};

enum class BattleEventType
{
    kDamage,
    kBlockGained,
    kBlockAbsorbed,
    kPoisonTick,
    kHeal,
    kDraw,
    kDiscard,
    kShuffle,
    kDeath,
    kTurnStart,
    kTurnEnd,
    kLog,
    kPotionRejected,
    kCardChanged
};

struct BattleEvent
{
    BattleEventType type = BattleEventType::kLog;
    int source_id = -1;
    int target_id = -1;
    int value = 0;
    std::string text;
    std::optional<CardViewData> card{};
    std::optional<CardViewData> previous_card{};
    bool card_transformation = false;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_FRAMEWORK_BATTLE_VIEW_STATE_H_
