// 基础类型与只读数据（不依赖 cocos2d，A/B 可直接包含）
#ifndef COCOSTHESPIRE_FRAMEWORK_GAME_TYPES_H_
#define COCOSTHESPIRE_FRAMEWORK_GAME_TYPES_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cts::content { struct CardInfo; }

namespace cocosthespire {

enum class CharacterId
{
    kIronclad,
    kSilent,
    kRonin
};
enum class CardType
{
    kAttack,
    kSkill,
    kPower,
    kStatus,
    kCurse
};
enum class CardRarity
{
    kBasic,
    kCommon,
    kUncommon,
    kRare,
    kAncient,
    kSpecial
};
enum class TargetType
{
    kNone,
    kSingleEnemy,
    kSingleAlly,
    kSelf,
    kAllEnemies
};
enum class StatusType
{
    kStrength,
    kDexterity,
    kVulnerable,
    kWeak,
    kPoison,
    kThorns,
    kFrail,
    kArtifact,
    kTemporaryStrength,
    kFocus,
    kRend,
    kTemporaryDexterity,
    kPlating,
    kPetrify,
    kFan,
    kRandomAim,
    kIntangible,
    kCardIntangible,
    kReplay,
    kRegeneration,
    kBarricade,
    kCrown,
    kRage,
    kStaggered,
    kSleeping,
    kDormant,
    kMetallicize,
    kShatter,
    kFeigning,
    kEscaped,
    kUnknown,
    kRitual,
    kMinion,
    kHearing,
    kUndying,
    kAttackDexterity,
    kEnemyAbility,
    kPlayerAbility
};
enum class TurnPhase
{
    kPlayerTurn,
    kEnemyTurn,
    kBattleOver
};
enum class NodeType
{
    kBattle,
    kElite,
    kRest,
    kTreasure,
    kBoss,
    kShop,
    kEvent,
    kDragon
};
enum class IntentKind
{
    kAttack,
    kDefend,
    kBuff,
    kDebuff,
    kSpecial,
    kUnknown
};
enum class PileKind
{
    kDraw,
    kDiscard,
    kExhaust
};
enum class CardFaction
{
    kIronclad,
    kSilent,
    kRonin,
    kColorless
};

/// 卡牌静态数据（B 的 CardLibrary 产出，界面只读）。
struct CardData
{
    std::string id;
    std::string name;
    std::string description;
    std::uint32_t definition_id = 0; // B 的 CardDefinitionId
    int cost = 0;
    CardType type = CardType::kAttack;
    CardRarity rarity = CardRarity::kBasic;
    TargetType target = TargetType::kNone;
    CardFaction faction = CardFaction::kColorless;
    int value = 0;
    int value2 = 0;
    int damage = 0; // 攻击牌基础伤害
    int focus_multiplier = 1;
    bool leftmost_damage = false;
    int block = 0;  // 技能牌基础格挡
    bool upgraded = false;
    bool exhaust = false;
    bool x_cost = false;
    bool unplayable = false;
    bool requires_empty_draw = false;
};

// 局外、单机和联机使用相同的静态形态；实际费用由战斗快照覆盖。
CardData ToCardData(const cts::content::CardInfo& info, bool upgraded);

/// 卡牌渲染投影（A 的 BattleSystem 提供）。
struct CardViewData
{
    int instance_id = 0;
    std::string name;
    std::string description;
    int cost = 0;
    bool cost_missing = false;
    CardType type = CardType::kAttack;
    CardRarity rarity = CardRarity::kBasic;
    TargetType target = TargetType::kNone;
    CardFaction faction = CardFaction::kColorless;
    bool upgraded = false;
    bool playable = true;
    int base_damage = 0; // 卡面原始伤害
    int damage = 0;      // 当前显示伤害（已计入力量、虚弱等）
    bool damage_modified = false; // 当前伤害与卡面原始伤害不同
    int base_block = 0;  // 卡面原始格挡
    int block = 0;       // 当前显示格挡（已计入敏捷、脆弱等）
    bool block_modified = false; // 当前格挡与卡面原始格挡不同
    bool x_cost = false;
    bool unplayable = false;
    std::string blocked_reason;
    std::int32_t infection = 0;
    bool inky = false;
    int focus_multiplier = 1;
    bool leftmost_damage = false;
    bool added_ethereal = false;
    bool added_exhaust = false;
    bool added_retain = false;
    bool added_sly = false;
    int replay = 0;
    std::uint32_t definition_id = 0;

    std::vector<std::string> InstanceTags(bool include_infection = true) const
    {
        std::vector<std::string> tags;
        if (replay > 0) tags.push_back("重放×" + std::to_string(replay));
        if (added_ethereal) tags.emplace_back("虚无");
        if (added_exhaust) tags.emplace_back("消耗");
        if (added_retain) tags.emplace_back("保留");
        if (added_sly) tags.emplace_back("奇巧");
        if (include_infection && infection > 0) tags.push_back("感染×" + std::to_string(infection));
        if (inky) tags.emplace_back("墨影");
        return tags;
    }

    std::string CostLabel() const
    {
        if (unplayable) return "禁打";
        if (cost_missing) return "—";
        return x_cost ? "X" : std::to_string(cost);
    }

    std::string ListLabel() const
    {
        std::string label = name + (upgraded ? "+" : "") + "  ·  " + CostLabel() + (unplayable ? "" : "费");
        for (const auto& tag : InstanceTags()) label += "  ·  " + tag;
        return label;
    }
};

inline CardViewData ToCardViewData(const CardData& card)
{
    CardViewData data;
    data.name = card.name;
    data.definition_id = card.definition_id;
    data.description = card.description;
    data.cost = card.cost;
    data.type = card.type;
    data.rarity = card.rarity;
    data.target = card.target;
    data.faction = card.faction;
    data.upgraded = card.upgraded;
    data.base_damage = card.damage;
    data.focus_multiplier = card.focus_multiplier;
    data.leftmost_damage = card.leftmost_damage;
    data.damage = card.damage;
    data.base_block = card.block;
    data.block = card.block;
    data.x_cost = card.x_cost;
    data.unplayable = card.unplayable;
    data.playable = !card.unplayable;
    return data;
}

struct StatusStack
{
    StatusType type = StatusType::kStrength;
    int amount = 0;
    std::uint32_t ability_id = 0;
    bool suppressed = false;
    std::optional<std::uint32_t> remaining_turns = std::nullopt;
};

struct CharacterData
{
    CharacterId id = CharacterId::kIronclad;
    std::uint32_t definition_id = 1; // B 的 CharacterDefinitionId
    std::string name;
    std::string title;
    std::string mechanic;
    int max_hp = 80;
    std::string starting_relic;
    std::vector<CardData> starting_deck;
};

inline const char* ToDisplayName(StatusType type)
{
    switch (type)
    {
        case StatusType::kStrength:
            return "力量";
        case StatusType::kDexterity:
            return "敏捷";
        case StatusType::kVulnerable:
            return "易伤";
        case StatusType::kWeak:
            return "虚弱";
        case StatusType::kPoison:
            return "中毒";
        case StatusType::kThorns:
            return "荆棘";
        case StatusType::kFrail:
            return "脆弱";
        case StatusType::kArtifact:
            return "人工制品";
        case StatusType::kTemporaryStrength:
            return "临时力量";
        case StatusType::kFocus:
            return "专注";
        case StatusType::kRend:
            return "撕裂";
        case StatusType::kTemporaryDexterity:
            return "临时敏捷";
        case StatusType::kPlating:
            return "覆甲";
        case StatusType::kPetrify:
            return "石化";
        case StatusType::kFan:
            return "刀扇";
        case StatusType::kRandomAim:
            return "目中无人";
        case StatusType::kIntangible:
            return "无实体";
        case StatusType::kCardIntangible:
            return "幽魂";
        case StatusType::kReplay:
            return "重放";
        case StatusType::kRegeneration:
            return "再生";
        case StatusType::kBarricade:
            return "壁垒";
        case StatusType::kCrown:
            return "冠冕";
        case StatusType::kRage:
            return "怒气";
        case StatusType::kStaggered:
            return "僵直";
        case StatusType::kSleeping:
            return "打盹";
        case StatusType::kDormant:
            return "沉睡";
        case StatusType::kMetallicize:
            return "金属化";
        case StatusType::kShatter:
            return "破碎";
        case StatusType::kFeigning:
            return "假死";
        case StatusType::kEscaped:
            return "逃离";
        case StatusType::kRitual:
            return "仪式";
        case StatusType::kMinion:
            return "爪牙";
        case StatusType::kHearing:
            return "循声";
        case StatusType::kUndying:
            return "不死";
        case StatusType::kAttackDexterity:
            return "调节气息";
        case StatusType::kEnemyAbility:
            return "固有能力";
        case StatusType::kPlayerAbility:
            return "战斗能力";
        case StatusType::kUnknown:
            break;
    }
    return "状态";
}

inline const char* ToDisplayName(NodeType type)
{
    switch (type)
    {
        case NodeType::kBattle:
            return "战斗";
        case NodeType::kElite:
            return "精英";
        case NodeType::kRest:
            return "休息";
        case NodeType::kTreasure:
            return "宝箱";
        case NodeType::kBoss:
            return "首领";
        case NodeType::kShop:
            return "商店";
        case NodeType::kEvent:
            return "事件";
        case NodeType::kDragon:
            return "巨龙";
    }
    return "未知";
}

inline const char* ToDisplayName(CardType type)
{
    switch (type)
    {
        case CardType::kAttack:
            return "攻击";
        case CardType::kSkill:
            return "技能";
        case CardType::kPower:
            return "能力";
        case CardType::kStatus:
            return "状态";
        case CardType::kCurse:
            return "诅咒";
    }
    return "卡牌";
}

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_FRAMEWORK_GAME_TYPES_H_
