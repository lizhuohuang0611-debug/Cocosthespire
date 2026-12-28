/***************************************************************************
  文件名称：GameTypes.h
  功    能：定义界面使用的角色、卡牌、敌人及状态类型。
  调用关系：BattleViewState、GameSession、IBattleViewClient 引用本文件的声明。
  说    明：定义应用公共层使用的游戏类型数据。
 ***************************************************************************/
// 基础类型与只读数据（不依赖 cocos2d，A/B 可直接包含）
#ifndef COCOSTHESPIRE_FRAMEWORK_GAME_TYPES_H_
#define COCOSTHESPIRE_FRAMEWORK_GAME_TYPES_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cts::content {
struct CardInfo;
}

namespace cocosthespire {

/***************************************************************************
  类型名称：CharacterId
  功    能：区分角色编号的取值。
  说    明：取值包括 kIronclad、kSilent、kRonin。
 ***************************************************************************/
enum class CharacterId { kIronclad, kSilent, kRonin };
/***************************************************************************
  类型名称：CardType
  功    能：区分牌类型的取值。
  说    明：取值包括 kAttack、kSkill、kPower、kStatus、kCurse。
 ***************************************************************************/
enum class CardType { kAttack, kSkill, kPower, kStatus, kCurse };
/***************************************************************************
  类型名称：CardRarity
  功    能：区分牌稀有度的取值。
  说    明：取值包括 kBasic、kCommon、kUncommon、kRare、kAncient 等。
 ***************************************************************************/
enum class CardRarity { kBasic, kCommon, kUncommon, kRare, kAncient, kSpecial };
/***************************************************************************
  类型名称：TargetType
  功    能：区分目标类型的取值。
  说    明：取值包括 kNone、kSingleEnemy、kSelf、kAllEnemies。
 ***************************************************************************/
enum class TargetType { kNone, kSingleEnemy, kSelf, kAllEnemies };
/***************************************************************************
  类型名称：StatusType
  功    能：区分状态类型的取值。
  说    明：取值包括 kStrength、kDexterity、kVulnerable、kWeak、kPoison 等。
 ***************************************************************************/
enum class StatusType {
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
/***************************************************************************
  类型名称：TurnPhase
  功    能：区分回合阶段的取值。
  说    明：取值包括 kPlayerTurn、kEnemyTurn、kBattleOver。
 ***************************************************************************/
enum class TurnPhase { kPlayerTurn, kEnemyTurn, kBattleOver };
/***************************************************************************
  类型名称：NodeType
  功    能：区分房间类型的取值。
  说    明：取值包括 kBattle、kElite、kRest、kTreasure、kBoss 等。
 ***************************************************************************/
enum class NodeType {
  kBattle,
  kElite,
  kRest,
  kTreasure,
  kBoss,
  kShop,
  kEvent,
  kDragon
};
/***************************************************************************
  类型名称：IntentKind
  功    能：区分攻击、格挡、状态和特殊意图。
  说    明：供界面选择相应的展示方式。
 ***************************************************************************/
enum class IntentKind { kAttack, kDefend, kBuff, kDebuff, kSpecial, kUnknown };
/***************************************************************************
  类型名称：PileKind
  功    能：区分牌堆类别的取值。
  说    明：取值包括 kDraw、kDiscard、kExhaust。
 ***************************************************************************/
enum class PileKind { kDraw, kDiscard, kExhaust };
/***************************************************************************
  类型名称：CardFaction
  功    能：区分牌阵营的取值。
  说    明：取值包括 kIronclad、kSilent、kRonin、kColorless。
 ***************************************************************************/
enum class CardFaction { kIronclad, kSilent, kRonin, kColorless };

/// 卡牌静态数据（B 的 CardLibrary 产出，界面只读）。
/***************************************************************************
  类型名称：CardData
  功    能：保存卡牌数据相关的编号、名称、描述。
  说    明：包含 id、name、description、definition_id、cost 等字段。
 ***************************************************************************/
struct CardData {
  std::string id;
  std::string name;
  std::string description;
  std::uint32_t definition_id = 0;  // B 的 CardDefinitionId
  int cost = 0;
  CardType type = CardType::kAttack;
  CardRarity rarity = CardRarity::kBasic;
  TargetType target = TargetType::kNone;
  CardFaction faction = CardFaction::kColorless;
  int value = 0;
  int value2 = 0;
  int damage = 0;  // 攻击牌基础伤害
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
/***************************************************************************
  函数名称：ToCardData
  功    能：转为牌数据。
  输入参数：info：目录条目；upgraded：是否使用升级形态。
  返 回 值：供界面显示的卡牌数据。
  说    明：用于应用公共层中的定义界面使用的角色、卡牌、敌人及状态类型。
 ***************************************************************************/
CardData ToCardData(const cts::content::CardInfo& info, bool upgraded);

/// 卡牌渲染投影（A 的 BattleSystem 提供）。
/***************************************************************************
  类型名称：CardViewData
  功    能：保存卡面数据相关的实例编号、名称、描述。
  说    明：通过 InstanceTags、CostLabel、ListLabel 提供相关操作。
 ***************************************************************************/
struct CardViewData {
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
  int base_damage = 0;           // 卡面原始伤害
  int damage = 0;                // 当前显示伤害（已计入力量、虚弱等）
  bool damage_modified = false;  // 当前伤害与卡面原始伤害不同
  int base_block = 0;            // 卡面原始格挡
  int block = 0;                 // 当前显示格挡（已计入敏捷、脆弱等）
  bool block_modified = false;   // 当前格挡与卡面原始格挡不同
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

  /***************************************************************************
    函数名称：InstanceTags
    功    能：取得实例标记。
    输入参数：include_infection：是否include感染，默认为 true。
    返 回 值：文本列表。
    说    明：由 CardViewData 提供，使用当前实例的状态。
   ***************************************************************************/
  std::vector<std::string> InstanceTags(bool include_infection = true) const {
    std::vector<std::string> tags;
    if (replay > 0) tags.push_back("重放×" + std::to_string(replay));
    if (added_ethereal) tags.emplace_back("虚无");
    if (added_exhaust) tags.emplace_back("消耗");
    if (added_retain) tags.emplace_back("保留");
    if (added_sly) tags.emplace_back("奇巧");
    if (include_infection && infection > 0)
      tags.push_back("感染×" + std::to_string(infection));
    if (inky) tags.emplace_back("墨影");
    return tags;
  }

  /***************************************************************************
    函数名称：CostLabel
    功    能：取得费用标签。
    输入参数：无。
    返 回 值：费用标签对应的文本。
    说    明：由 CardViewData 提供，使用当前实例的状态。
   ***************************************************************************/
  std::string CostLabel() const {
    if (unplayable) return "禁打";
    if (cost_missing) return "—";
    return x_cost ? "X" : std::to_string(cost);
  }

  /***************************************************************************
    函数名称：ListLabel
    功    能：取得列表标签。
    输入参数：无。
    返 回 值：列表标签对应的文本。
    说    明：处理过程中调用 CostLabel、InstanceTags。
   ***************************************************************************/
  std::string ListLabel() const {
    std::string label = name + (upgraded ? "+" : "") + "  ·  " + CostLabel() +
                        (unplayable ? "" : "费");
    for (const auto& tag : InstanceTags()) label += "  ·  " + tag;
    return label;
  }
};

/***************************************************************************
  函数名称：ToCardViewData
  功    能：转为牌视图数据。
  输入参数：card：卡牌数据。
  返 回 值：卡面数据。
  说    明：用于应用公共层中的定义界面使用的角色、卡牌、敌人及状态类型。
 ***************************************************************************/
inline CardViewData ToCardViewData(const CardData& card) {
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

/***************************************************************************
  类型名称：StatusStack
  功    能：保存状态层数相关的类型、数值、能力编号。
  说    明：包含 type、amount、ability_id、suppressed、remaining_turns 字段。
 ***************************************************************************/
struct StatusStack {
  StatusType type = StatusType::kStrength;
  int amount = 0;
  std::uint32_t ability_id = 0;
  bool suppressed = false;
  std::optional<std::uint32_t> remaining_turns = std::nullopt;
};

/***************************************************************************
  类型名称：CharacterData
  功    能：保存角色信息相关的编号、定义编号、名称。
  说    明：包含 id、definition_id、name、title、mechanic 等字段。
 ***************************************************************************/
struct CharacterData {
  CharacterId id = CharacterId::kIronclad;
  std::uint32_t definition_id = 1;  // B 的 CharacterDefinitionId
  std::string name;
  std::string title;
  std::string mechanic;
  int max_hp = 80;
  std::string starting_relic;
  std::vector<CardData> starting_deck;
};

/***************************************************************************
  函数名称：ToDisplayName
  功    能：转为显示名称。
  输入参数：type：要处理的类别。
  返 回 值：转为显示名称对应的文本指针。
  说    明：用于应用公共层中的定义界面使用的角色、卡牌、敌人及状态类型。
 ***************************************************************************/
inline const char* ToDisplayName(StatusType type) {
  switch (type) {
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

/***************************************************************************
  函数名称：ToDisplayName
  功    能：转为显示名称。
  输入参数：type：房间类型。
  返 回 值：转为显示名称对应的文本指针。
  说    明：用于应用公共层中的定义界面使用的角色、卡牌、敌人及状态类型。
 ***************************************************************************/
inline const char* ToDisplayName(NodeType type) {
  switch (type) {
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

/***************************************************************************
  函数名称：ToDisplayName
  功    能：转为显示名称。
  输入参数：type：要处理的类别。
  返 回 值：转为显示名称对应的文本指针。
  说    明：用于应用公共层中的定义界面使用的角色、卡牌、敌人及状态类型。
 ***************************************************************************/
inline const char* ToDisplayName(CardType type) {
  switch (type) {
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
