/***************************************************************************
  文件名称：BattleFacadeAdapter.cpp
  功    能：实现在界面操作、战斗命令和公开快照之间转换。
  调用关系：通过 IBattleViewClient 提交命令并读取战斗帧，
            向场景提供 BattleViewState 和表现事件。
  说    明：本地和联机共用转换逻辑，按场次和命令编号跟踪未确认操作。
 ***************************************************************************/
#include "Common/BattleFacadeAdapter.h"

#include <algorithm>
#include <limits>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Content/CardDescriptions.h"
#include "Content/Cards/Definitions.h"
#include "Content/Dragon.h"
#include "Content/Monsters.h"
#include "Content/StageBoss.h"
#include "Core/Contracts/StatusIds.h"
#include "Core/Contracts/ContentTypes.h"

namespace cocosthespire {
namespace {

using battle::CardForm;
using battle::EntityId;
using battle::PrimitiveEffectSpec;

/***************************************************************************
  函数名称：ToCardType
  功    能：转为牌类型。
  输入参数：kind：本次操作的类别。
  返 回 值：牌类型。
  说    明：用于应用公共层中的在界面操作、战斗命令和公开快照之间转换。
 ***************************************************************************/
CardType ToCardType(cts::content::CardKind kind) {
  switch (kind) {
    case cts::content::CardKind::Attack:
      return CardType::kAttack;
    case cts::content::CardKind::Skill:
      return CardType::kSkill;
    case cts::content::CardKind::Power:
      return CardType::kPower;
    case cts::content::CardKind::Status:
      return CardType::kStatus;
    case cts::content::CardKind::Curse:
      return CardType::kCurse;
  }
  return CardType::kSkill;
}

/***************************************************************************
  函数名称：ToCardRarity
  功    能：转为牌稀有度。
  输入参数：rarity：稀有度。
  返 回 值：牌稀有度。
  说    明：用于应用公共层中的在界面操作、战斗命令和公开快照之间转换。
 ***************************************************************************/
CardRarity ToCardRarity(cts::content::Rarity rarity) {
  switch (rarity) {
    case cts::content::Rarity::Basic:
      return CardRarity::kBasic;
    case cts::content::Rarity::Common:
      return CardRarity::kCommon;
    case cts::content::Rarity::Uncommon:
      return CardRarity::kUncommon;
    case cts::content::Rarity::Rare:
      return CardRarity::kRare;
    case cts::content::Rarity::Ancient:
      return CardRarity::kAncient;
    case cts::content::Rarity::Special:
      return CardRarity::kSpecial;
  }
  return CardRarity::kCommon;
}

/***************************************************************************
  函数名称：DamageOf
  功    能：取得伤害的。
  输入参数：form：卡牌当前形态。
  返 回 值：造成伤害规格。
  说    明：用于应用公共层中的在界面操作、战斗命令和公开快照之间转换。
 ***************************************************************************/
battle::DealDamageSpec DamageOf(const CardForm& form) {
  for (const auto& spec : form.effects) {
    if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&spec)) {
      if (const auto* damage =
              std::get_if<battle::DealDamageSpec>(&primitive->effect)) {
        return *damage;
      }
    }
  }
  return {};
}

/***************************************************************************
  函数名称：BlockOf
  功    能：取得格挡的。
  输入参数：form：卡牌当前形态。
  返 回 值：格挡的。
  说    明：用于应用公共层中的在界面操作、战斗命令和公开快照之间转换。
 ***************************************************************************/
int BlockOf(const CardForm& form) {
  for (const auto& spec : form.effects) {
    if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&spec)) {
      if (const auto* block =
              std::get_if<battle::GainBlockSpec>(&primitive->effect)) {
        return block->amount;
      }
    }
  }
  return 0;
}

/***************************************************************************
  函数名称：TargetOf
  功    能：取得目标的。
  输入参数：form：卡牌当前形态。
  返 回 值：目标类型。
  说    明：用于应用公共层中的在界面操作、战斗命令和公开快照之间转换。
 ***************************************************************************/
TargetType TargetOf(const CardForm& form) {
  if (form.playTargets.domain == battle::TargetDomain::LivingEnemies &&
      form.playTargets.maxCount > 0) {
    return TargetType::kSingleEnemy;
  }
  if (form.playTargets.domain == battle::TargetDomain::Self) {
    return TargetType::kSelf;
  }
  for (const auto& spec : form.effects) {
    if (const auto* primitive = std::get_if<PrimitiveEffectSpec>(&spec)) {
      if (primitive->targets == battle::TargetBinding::AllLivingEnemies) {
        return TargetType::kAllEnemies;
      }
    }
  }
  return TargetType::kNone;
}

/***************************************************************************
  函数名称：FromStatusId
  功    能：来源状态编号。
  输入参数：id：状态类型编号。
  返 回 值：状态类型。
  说    明：处理过程中调用 battle::IsPlayerAbilityStatus。
 ***************************************************************************/
StatusType FromStatusId(battle::StatusTypeId id) {
  // 与 A 的 StatusIds.h 对齐：Poison=1, Strength=2, Weak=3, Vulnerable=4。
  switch (static_cast<std::uint32_t>(id)) {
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
    case static_cast<unsigned>(battle::kFanStatus):
      return StatusType::kFan;
    case static_cast<unsigned>(battle::kRandomAimStatus):
      return StatusType::kRandomAim;
    case static_cast<unsigned>(battle::kPlatingStatus):
      return StatusType::kPlating;
    case static_cast<unsigned>(battle::kPetrifyStatus):
      return StatusType::kPetrify;
    case static_cast<unsigned>(battle::kIntangibleStatus):
      return StatusType::kIntangible;
    case static_cast<unsigned>(battle::kCardIntangibleStatus):
      return StatusType::kCardIntangible;
    case static_cast<unsigned>(battle::kReplayStrikeStatus):
      return StatusType::kReplay;
    case static_cast<unsigned>(battle::kRegenerationStatus):
      return StatusType::kRegeneration;
    case static_cast<unsigned>(battle::kRitualStatus):
      return StatusType::kRitual;
    case static_cast<unsigned>(battle::kBarricadeStatus):
      return StatusType::kBarricade;
    case static_cast<unsigned>(battle::kCrownStatus):
      return StatusType::kCrown;
    case static_cast<unsigned>(battle::kRageStatus):
      return StatusType::kRage;
    case static_cast<unsigned>(battle::kStaggeredStatus):
      return StatusType::kStaggered;
    case static_cast<unsigned>(battle::kSleepingStatus):
      return StatusType::kSleeping;
    case static_cast<unsigned>(battle::kDormantStatus):
      return StatusType::kDormant;
    case static_cast<unsigned>(battle::kMetallicizeStatus):
      return StatusType::kMetallicize;
    case static_cast<unsigned>(battle::kShatterStatus):
      return StatusType::kShatter;
    case static_cast<unsigned>(battle::kFeigningViewStatus):
      return StatusType::kFeigning;
    case static_cast<unsigned>(battle::kEscapedViewStatus):
      return StatusType::kEscaped;
    case static_cast<unsigned>(battle::kMinionViewStatus):
      return StatusType::kMinion;
    case static_cast<unsigned>(battle::kHearingStatus):
      return StatusType::kHearing;
    case static_cast<unsigned>(battle::kUndyingViewStatus):
      return StatusType::kUndying;
    case static_cast<unsigned>(battle::kAttackDexterityViewStatus):
      return StatusType::kAttackDexterity;
    case static_cast<unsigned>(battle::kDragonGreedViewStatus):
      return StatusType::kEnemyAbility;
    default: {
      if (battle::IsPlayerAbilityStatus(id)) return StatusType::kPlayerAbility;
      const auto value = static_cast<std::uint32_t>(id);
      if ((value > battle::kMonsterAbilityStatusBase &&
           value <= battle::kMonsterAbilityStatusBase +
                        static_cast<std::uint32_t>(
                            battle::MonsterMechanic::InfectionMinion)) ||
          (value > battle::kBossAbilityStatusBase &&
           value <=
               battle::kBossAbilityStatusBase +
                   static_cast<std::uint32_t>(battle::BossMechanic::Dragon)))
        return StatusType::kEnemyAbility;
      return StatusType::kUnknown;
    }
  }
}

/***************************************************************************
  函数名称：ProjectStatus
  功    能：取得预估状态。
  输入参数：status：状态效果；suppressed：是否抑制，默认为 false。
  返 回 值：状态层数。
  说    明：处理过程中调用 FromStatusId。
 ***************************************************************************/
StatusStack ProjectStatus(const battle::StatusView& status,
                          bool suppressed = false) {
  const auto type = FromStatusId(status.type);
  const auto ability =
      type == StatusType::kEnemyAbility || type == StatusType::kPlayerAbility;
  return {type, status.stacks,
          ability ? static_cast<std::uint32_t>(status.type) : 0u, suppressed,
          status.remainingTurns};
}

/***************************************************************************
  函数名称：FromIntentKind
  功    能：来源意图类别。
  输入参数：kind：本次操作的类别。
  返 回 值：意图类别。
  说    明：用于应用公共层中的在界面操作、战斗命令和公开快照之间转换。
 ***************************************************************************/
IntentKind FromIntentKind(battle::IntentKind kind) {
  switch (kind) {
    case battle::IntentKind::Attack:
      return IntentKind::kAttack;
    case battle::IntentKind::Block:
      return IntentKind::kDefend;
    case battle::IntentKind::Status:
      return IntentKind::kDebuff;
    case battle::IntentKind::Special:
      return IntentKind::kSpecial;
  }
  return IntentKind::kUnknown;
}

/***************************************************************************
  函数名称：CardLabel
  功    能：取得牌标签。
  输入参数：client：客户端；card：卡牌控件。
  返 回 值：牌标签对应的文本。
  说    明：处理过程中调用 client.FindCardForm。
 ***************************************************************************/
std::string CardLabel(const IBattleViewClient& client,
                      const battle::CardView& card) {
  const CardData* data = client.FindCardForm(card.definition, card.upgraded);
  if (data == nullptr) {
    return "卡牌";
  }
  return data->name + (card.upgraded ? "+" : "");
}

// 同一实例可在战斗中变牌或升级。按本帧的定义和形态重新投影，不能缓存实例的旧面值。
/***************************************************************************
  函数名称：ProjectCard
  功    能：取得预估牌。
  输入参数：client：客户端；card：卡牌控件；owner：操作所属的玩家，默认为 nullptr。
  返 回 值：卡面数据。
  说    明：处理过程中调用 client.FindCardForm、ToCardViewData、cts::content::CardId。
 ***************************************************************************/
CardViewData ProjectCard(const IBattleViewClient& client,
                         const battle::CardView& card,
                         const battle::PlayerView* owner = nullptr) {
  const auto* definition = client.FindCardForm(card.definition, card.upgraded);
  CardViewData data;
  if (definition) {
    data = ToCardViewData(*definition);
    const auto has = [owner](battle::StatusTypeId id) {
      return owner && std::any_of(owner->combatant.statuses.begin(),
                                  owner->combatant.statuses.end(),
                                  [id](const auto& status) {
                                    return status.type == id &&
                                           status.stacks > 0;
                                  });
    };
    if (data.target == TargetType::kSingleEnemy) {
      if (card.definition ==
              cts::content::CardId(cts::content::CardPool::Special, 2) &&
          has(battle::kFanStatus)) {
        data.target = TargetType::kAllEnemies;
        data.description = "刀扇：攻击所有敌人。" + data.description;
      } else if (has(battle::kRandomAimStatus)) {
        data.target = TargetType::kNone;
        data.description = "随机选敌。" + data.description;
      }
    }
    if (data.unplayable) {
      data.blocked_reason = "此牌不可打出";
    } else if (owner && definition->requires_empty_draw &&
               owner->piles.draw != 0) {
      data.playable = false;
      data.blocked_reason = "抽牌堆尚未清空";
    }
  } else {
    const auto* info = cts::content::FindCardInfo(card.definition);
    data.name = info ? std::string(info->name) : "未知卡牌";
    data.description =
        cts::content::DescribeCard(card.definition, card.upgraded);
    data.unplayable = true;
    data.playable = false;
    data.blocked_reason = data.description;
  }
  data.instance_id = static_cast<int>(card.id);
  data.definition_id = static_cast<std::uint32_t>(card.definition);
  data.upgraded = card.upgraded;
  // 包含减费、临时修饰及 X 费实付报价。X 只改变角标文字。
  data.cost = card.energyCost;
  data.infection = card.infection;
  data.inky = card.inky;
  data.added_ethereal = (card.addedKeywords & battle::kAddedEthereal) != 0;
  data.added_exhaust = (card.addedKeywords & battle::kAddedExhaust) != 0;
  data.added_retain = (card.addedKeywords & battle::kAddedRetain) != 0;
  data.added_sly = (card.addedKeywords & battle::kAddedSly) != 0;
  data.replay = card.replay;
  if (card.inky) data.description += "墨影：攻击命中后给予1层虚弱。";
  return data;
}

/***************************************************************************
  函数名称：StatusStacks
  功    能：取得状态层数。
  输入参数：statuses：状态列表；type：状态类型编号。
  返 回 值：状态层数。
  说    明：处理过程中调用 battle::SleepStatPreviewStatus、battle::SuppressedBySleep。
 ***************************************************************************/
int StatusStacks(const std::vector<battle::StatusView>& statuses,
                 battle::StatusTypeId type) {
  if (const auto projection = battle::SleepStatPreviewStatus(type);
      projection != battle::StatusTypeId{}) {
    const auto active = std::find_if(
        statuses.begin(), statuses.end(),
        [&](const auto& status) { return status.type == projection; });
    if (active != statuses.end()) return active->stacks;
  }
  for (const auto& status : statuses) {
    if (status.type == type) {
      const bool asleep =
          battle::SuppressedBySleep(type, status.stacks) &&
          std::any_of(statuses.begin(), statuses.end(), [](const auto& other) {
            return battle::IsSleepStatus(other.type) && other.stacks > 0;
          });
      return asleep ? 0 : status.stacks;
    }
  }
  return 0;
}

/***************************************************************************
  函数名称：IsTargetable
  功    能：判断是否可选为目标。
  输入参数：enemy：当前敌人。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 StatusStacks。
 ***************************************************************************/
bool IsTargetable(const battle::EnemyView& enemy) {
  return enemy.combatant.hp > 0 &&
         StatusStacks(enemy.combatant.statuses,
                      battle::kDragonTransitionGuardViewStatus) <= 0 &&
         StatusStacks(enemy.combatant.statuses, battle::kFeigningViewStatus) <=
             0 &&
         StatusStacks(enemy.combatant.statuses, battle::kEscapedViewStatus) <=
             0;
}

/***************************************************************************
  函数名称：AttackPreviewAmount
  功    能：取得攻击预览数值。
  输入参数：snapshot：已发布的战斗状态快照；enemy：当前敌人；base：修正前的基础值；
            target_player：目标玩家。
  返 回 值：攻击预览数值。
  说    明：处理过程中调用 StatusStacks。
 ***************************************************************************/
int AttackPreviewAmount(const battle::BattleSnapshot& snapshot,
                        const battle::EnemyView& enemy, int base,
                        const battle::PlayerView* target_player) {
  if (snapshot.players.empty()) {
    return base;
  }
  const auto& target = target_player != nullptr
                           ? target_player->combatant
                           : snapshot.players.front().combatant;
  const int strength =
      StatusStacks(enemy.combatant.statuses, battle::kStrengthStatus);
  const int temporary =
      StatusStacks(enemy.combatant.statuses, battle::kTemporaryStrengthStatus);
  const int weak = StatusStacks(enemy.combatant.statuses, battle::kWeakStatus);
  const int focus =
      StatusStacks(enemy.combatant.statuses, battle::kFocusStatus);
  const int vulnerable =
      StatusStacks(target.statuses, battle::kVulnerableStatus);
  const int rend = StatusStacks(target.statuses, battle::kRendStatus);
  std::int64_t numerator = std::max<std::int64_t>(
      0, static_cast<std::int64_t>(base) + strength + temporary +
             (rend > 0 ? 2 : 1) * static_cast<std::int64_t>(focus));
  std::int64_t denominator = 1;
  if (weak > 0) {
    numerator *= 3;
    denominator *= 4;
  }
  if (vulnerable > 0) {
    numerator *= 3;
    denominator *= 2;
  }
  return static_cast<int>(numerator / denominator);
}

/***************************************************************************
  函数名称：PlayerCardAttackPreview
  功    能：玩家牌攻击预览。
  输入参数：snapshot：已发布的战斗状态快照；player：玩家席位标识；base：修正前的基础值；
            target：效果作用的目标；focus_multiplier：专注的修正倍率；
            aimed_enemy：瞄准敌人，默认为 nullptr。
  返 回 值：玩家牌攻击预览。
  说    明：处理过程中调用 StatusStacks、IsTargetable。
 ***************************************************************************/
int PlayerCardAttackPreview(const battle::BattleSnapshot& snapshot,
                            const battle::PlayerView& player, int base,
                            TargetType target, int focus_multiplier,
                            const battle::EnemyView* aimed_enemy = nullptr) {
  if (base <= 0) {
    return base;
  }
  const int strength =
      StatusStacks(player.combatant.statuses, battle::kStrengthStatus);
  const int temporary =
      StatusStacks(player.combatant.statuses, battle::kTemporaryStrengthStatus);
  const int weak = StatusStacks(player.combatant.statuses, battle::kWeakStatus);
  const int focus =
      StatusStacks(player.combatant.statuses, battle::kFocusStatus);

  // 有瞄准目标时按该敌人预览；未瞄准则仅在单体牌且只有一名活敌，或群体牌且
  // 所有存活敌人的易伤/撕裂状态一致。多目标状态不一致时不猜测某个目标。
  const battle::EnemyView* target_enemy = aimed_enemy;
  std::vector<const battle::EnemyView*> living;
  for (const auto& enemy : snapshot.enemies) {
    if (IsTargetable(enemy)) {
      living.push_back(&enemy);
    }
  }
  if (!target_enemy && target == TargetType::kSingleEnemy &&
      living.size() == 1) {
    target_enemy = living.front();
  } else if (!target_enemy && target == TargetType::kAllEnemies &&
             !living.empty()) {
    const bool first_vulnerable =
        StatusStacks(living.front()->combatant.statuses,
                     battle::kVulnerableStatus) > 0;
    const bool first_rend = StatusStacks(living.front()->combatant.statuses,
                                         battle::kRendStatus) > 0;
    const int first_shatter = StatusStacks(living.front()->combatant.statuses,
                                           battle::kShatterStatus);
    bool same = true;
    for (const auto* enemy : living) {
      if ((StatusStacks(enemy->combatant.statuses, battle::kVulnerableStatus) >
           0) != first_vulnerable ||
          (StatusStacks(enemy->combatant.statuses, battle::kRendStatus) > 0) !=
              first_rend ||
          StatusStacks(enemy->combatant.statuses, battle::kShatterStatus) !=
              first_shatter) {
        same = false;
        break;
      }
    }
    if (same) {
      target_enemy = living.front();
    }
  }
  const int vulnerable = target_enemy != nullptr
                             ? StatusStacks(target_enemy->combatant.statuses,
                                            battle::kVulnerableStatus)
                             : 0;
  const int rend =
      target_enemy != nullptr
          ? StatusStacks(target_enemy->combatant.statuses, battle::kRendStatus)
          : 0;

  std::int64_t numerator = std::max<std::int64_t>(
      0, static_cast<std::int64_t>(base) + strength + temporary +
             (rend > 0 ? 2 : 1) * static_cast<std::int64_t>(focus) *
                 focus_multiplier);
  std::int64_t denominator = 1;
  if (weak > 0) {
    numerator *= 3;
    denominator *= 4;
  }
  if (vulnerable > 0) {
    numerator *= 3;
    denominator *= 2;
  }
  const int shatter = target_enemy
                          ? StatusStacks(target_enemy->combatant.statuses,
                                         battle::kShatterStatus)
                          : 0;
  if (shatter > 0) {
    const auto factor = static_cast<std::int64_t>(shatter) + 2;
    if (numerator > std::numeric_limits<std::int64_t>::max() / factor)
      return std::numeric_limits<int>::max();
    numerator *= factor;
    denominator *= 2;
  }
  return static_cast<int>(std::min<std::int64_t>(
      numerator / denominator, std::numeric_limits<int>::max()));
}

/***************************************************************************
  函数名称：PositionedBaseDamage
  功    能：取得已定位基础值伤害。
  输入参数：player：玩家席位标识；card：卡牌控件；data：卡牌的显示数据。
  返 回 值：已定位基础值伤害。
  说    明：用于应用公共层中的在界面操作、战斗命令和公开快照之间转换。
 ***************************************************************************/
int PositionedBaseDamage(const battle::PlayerView& player,
                         const battle::CardView& card,
                         const CardViewData& data) {
  return data.leftmost_damage && !player.hand.empty() &&
                 player.hand.front().id == card.id
             ? data.base_damage * 3
             : data.base_damage;
}

/***************************************************************************
  函数名称：PlayerCardBlockPreview
  功    能：玩家牌格挡预览。
  输入参数：player：玩家席位标识；base：修正前的基础值；type：要处理的类别。
  返 回 值：玩家牌格挡预览。
  说    明：处理过程中调用 StatusStacks。
 ***************************************************************************/
int PlayerCardBlockPreview(const battle::PlayerView& player, int base,
                           CardType type) {
  if (base <= 0) {
    return base;
  }
  const int dexterity =
      StatusStacks(player.combatant.statuses, battle::kDexterityStatus);
  const int breathing = type == CardType::kAttack
                            ? 0
                            : StatusStacks(player.combatant.statuses,
                                           battle::kAttackDexterityViewStatus);
  const int temporary = StatusStacks(player.combatant.statuses,
                                     battle::kTemporaryDexterityStatus);
  const int frail =
      StatusStacks(player.combatant.statuses, battle::kFrailStatus);
  std::int64_t block = std::max<std::int64_t>(
      0, static_cast<std::int64_t>(base) + dexterity + temporary + breathing);
  if (frail > 0) {
    block = block * 3 / 4;
  }
  return static_cast<int>(block);
}

/***************************************************************************
  函数名称：DisplayStatus
  功    能：取得显示状态。
  输入参数：id：状态类型编号。
  返 回 值：显示状态对应的文本。
  说    明：处理过程中调用 FromStatusId、cts::content::StatusName、ToDisplayName。
 ***************************************************************************/
std::string DisplayStatus(battle::StatusTypeId id) {
  const auto type = FromStatusId(id);
  return type == StatusType::kUnknown || type == StatusType::kEnemyAbility ||
                 type == StatusType::kPlayerAbility
             ? cts::content::StatusName(id)
             : ToDisplayName(type);
}

/***************************************************************************
  函数名称：SpecialPreview
  功    能：取得特殊预览。
  输入参数：intent：敌方行动意图；preview：预览数据。
  返 回 值：特殊预览对应的文本。
  说    明：处理过程中调用 DisplayStatus。
 ***************************************************************************/
std::string SpecialPreview(const battle::EnemyIntent& intent,
                           const battle::IntentPreview& preview) {
  if (intent.moveId >= 1000 && preview.status == battle::kStrengthStatus)
    return "支援力量 +" + std::to_string(preview.amount);
  if (preview.status == battle::kSleepingStatus) return "入睡：暂时压制减益";
  if (preview.status) return DisplayStatus(*preview.status);
  switch (intent.moveId) {
    case 101:
      return "召唤矿石";
    case 102:
      return "失去 " + std::to_string(preview.amount) + " 生命";
    case 611:
    case 622:
      return "自身格挡 " + std::to_string(preview.amount);
    case 201:
    case 202:
      return "加入诱惑×" + std::to_string(preview.amount);
    case 1121:
      return "加入手牌灼伤×" + std::to_string(preview.amount);
    case 1123:
      return "加入弃牌灼伤×" + std::to_string(preview.amount);
    case 2051:
    case 2052:
      return "偷取至多 " + std::to_string(preview.amount) + " 金币";
    case 2053:
      return "逃离";
    case 1143:
    case 1231:
    case 2063:
    case 2134:
    case 2144:
    case 3061:
    case 3062:
    case 3063:
      return "支援格挡 " + std::to_string(preview.amount);
    case static_cast<unsigned>(cts::content::DragonMove::G1):
    case static_cast<unsigned>(cts::content::DragonMove::G3):
      return "金币×" + std::to_string(preview.amount) + "放入弃牌堆";
    case static_cast<unsigned>(cts::content::DragonMove::W1):
      return "熔化金币";
    case static_cast<unsigned>(cts::content::DragonMove::W2):
    case static_cast<unsigned>(cts::content::DragonMove::W4):
      return "加入手牌灼伤×" + std::to_string(preview.amount);
    default:
      return "特殊行动";
  }
}

/***************************************************************************
  函数名称：ProjectIntent
  功    能：取得预估意图。
  输入参数：snapshot：已发布的战斗状态快照；enemy：当前敌人；local：本地记录。
  返 回 值：意图视图。
  说    明：处理过程中调用 cts::content::FindBossMove、cts::content::FindMonster、monster->FindMove。
 ***************************************************************************/
IntentView ProjectIntent(const battle::BattleSnapshot& snapshot,
                         const battle::EnemyView& enemy,
                         const battle::PlayerView& local) {
  const auto& intent = *enemy.intent;
  IntentView view;
  if (intent.moveId == static_cast<unsigned>(cts::content::DragonMove::W1)) {
    view.title = "僵直";
  } else if (const auto* move = cts::content::FindBossMove(intent.moveId)) {
    view.title = move->name;
  } else if (const auto* monster =
                 cts::content::FindMonster(intent.moveId / 10)) {
    if (const auto* move = monster->FindMove(intent.moveId))
      view.title = move->name;
  }
  const auto target =
      std::find_if(snapshot.players.begin(), snapshot.players.end(),
                   [&](const auto& player) {
                     return !intent.targets.empty() &&
                            player.combatant.id == intent.targets.front();
                   });
  const bool local_target =
      std::find(intent.targets.begin(), intent.targets.end(),
                local.combatant.id) != intent.targets.end();
  const auto* damage_target =
      local_target || target == snapshot.players.end() ? &local : &*target;
  int components = 0;
  const auto append = [&](const std::string& text) {
    if (components > 0) view.text += components % 2 == 0 ? "\n" : " · ";
    view.text += text;
    ++components;
  };
  for (std::size_t i = 0; i < intent.previews.size(); ++i) {
    const auto& preview = intent.previews[i];
    if (preview.kind == battle::IntentKind::Special && intent.moveId == 401 &&
        (preview.amount == 402 || preview.amount == 403 ||
         preview.amount == 405)) {
      if (const auto* next =
              cts::content::FindBossMove(static_cast<unsigned>(preview.amount)))
        view.follow_up = "下招：" + std::string(next->name);
      continue;
    }
    // 守护的 Special 标记把同额格挡指向本体，不应显示成两次独立效果。
    if (preview.kind == battle::IntentKind::Special &&
        (intent.moveId == 611 || intent.moveId == 622))
      continue;
    if (view.kind == IntentKind::kUnknown)
      view.kind = FromIntentKind(preview.kind);
    const auto repeat = [](unsigned hits) {
      return hits > 1 ? "×" + std::to_string(hits) : "";
    };
    switch (preview.kind) {
      case battle::IntentKind::Attack: {
        const int amount =
            AttackPreviewAmount(snapshot, enemy, preview.amount, damage_target);
        unsigned hits = std::max(1u, preview.repetitions);
        // 只合并同值的连续攻击。不同攻击段不折成一个总数，以免掩盖每段格挡与叠层。
        while (i + 1 < intent.previews.size()) {
          const auto& next = intent.previews[i + 1];
          if (next.kind != battle::IntentKind::Attack ||
              AttackPreviewAmount(snapshot, enemy, next.amount,
                                  damage_target) != amount)
            break;
          hits += std::max(1u, next.repetitions);
          ++i;
        }
        view.kind = IntentKind::kAttack;
        append(std::string(snapshot.players.size() > 1 ? "攻击 " : "攻 ") +
               std::to_string(amount) + repeat(hits));
        break;
      }
      case battle::IntentKind::Block:
        append(std::string(intent.moveId == 611 || intent.moveId == 622
                               ? "本体格挡 "
                               : "格挡 ") +
               std::to_string(preview.amount) + repeat(preview.repetitions));
        break;
      case battle::IntentKind::Status:
        append((preview.status ? DisplayStatus(*preview.status) : "状态") +
               (preview.amount < 0 ? " " : " +") +
               std::to_string(preview.amount) + repeat(preview.repetitions));
        break;
      case battle::IntentKind::Special:
        append(SpecialPreview(intent, preview));
        break;
    }
  }
  const int greed =
      StatusStacks(enemy.combatant.statuses, battle::kDragonGreedViewStatus);
  if (snapshot.phase == battle::BattlePhase::PlayerAction && greed > 0) {
    std::int64_t energy = 0;
    std::size_t hand = 0;
    for (const auto& seat : snapshot.players) {
      if (seat.combatant.hp <= 0) continue;
      energy += std::max(0, seat.energy);
      hand += seat.hand.size();
    }
    // 旧帧用 1 标记存在，新版战斗配置使用十分之一为单位。
    const auto block = (2 * hand * std::max(10, greed) + 9) / 10;
    view.follow_up = "回合结束：力量 +" + std::to_string(2 * energy) +
                     " · 格挡 +" + std::to_string(block);
  }
  if (view.text.empty() && view.title.empty()) view.text = "特殊行动";
  return view;
}

}  // namespace

/***************************************************************************
  函数名称：ToCardData
  功    能：转为牌数据。
  输入参数：info：目录条目；upgraded：是否使用升级形态。
  返 回 值：供界面显示的卡牌数据。
  说    明：处理过程中调用 ToCardType、ToCardRarity、cts::content::DescribeCard。
 ***************************************************************************/
CardData ToCardData(const cts::content::CardInfo& info, bool upgraded) {
  CardData data;
  data.definition_id = static_cast<std::uint32_t>(info.id);
  data.id = std::to_string(data.definition_id);
  data.name = std::string(info.name);
  data.type = ToCardType(info.kind);
  data.rarity = ToCardRarity(info.rarity);
  switch (info.pool) {
    case cts::content::CardPool::Ironclad:
      data.faction = CardFaction::kIronclad;
      break;
    case cts::content::CardPool::Silent:
      data.faction = CardFaction::kSilent;
      break;
    case cts::content::CardPool::Ronin:
      data.faction = CardFaction::kRonin;
      break;
    default:
      data.faction = CardFaction::kColorless;
      break;
  }
  data.upgraded = upgraded;
  data.description = cts::content::DescribeCard(info.id, upgraded);
  if (!info.CanPlayForm(upgraded)) {
    data.unplayable = true;
    return data;
  }
  const auto& form = upgraded ? *info.playable->upgraded : info.playable->base;
  data.cost = form.energyCost;
  data.x_cost = form.xCost;
  data.unplayable = form.unplayable;
  data.requires_empty_draw =
      form.playCondition == battle::PlayCondition::OwnDrawEmpty;
  const auto damage = DamageOf(form);
  data.damage = damage.amount;
  data.focus_multiplier = damage.focusMultiplier;
  for (const auto& effect : form.effects) {
    const auto* custom = std::get_if<battle::CustomEffectSpec>(&effect);
    if (custom &&
        custom->rule == static_cast<battle::ContentRuleId>(
                            cts::content::cards::Rule::LeftmostDamage) &&
        custom->arguments.size() == 1) {
      data.damage = custom->arguments.front();
      data.leftmost_damage = true;
      break;
    }
  }
  data.block = BlockOf(form);
  data.target = TargetOf(form);
  data.exhaust = form.exhaustOnPlay;
  return data;
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::BattleFacadeAdapter
  功    能：初始化 BattleFacadeAdapter 对象，接收客户端、本地玩家。
  输入参数：client：客户端，按值移交所有权；local_player：本地玩家席位。
  返 回 值：无。
  说    明：处理过程中调用 client_->pollUpdates、client_->latestSnapshot、TrackChoice。
 ***************************************************************************/
BattleFacadeAdapter::BattleFacadeAdapter(
    std::unique_ptr<IBattleViewClient> client, battle::PlayerId local_player)
    : client_(std::move(client)), local_player_(local_player) {
  // 开场帧（初始化阶段、首轮抽牌等）在这里消费掉，否则它们会留在客户端队列里，
  // 第一次出牌时才被 pollUpdates 取回并重播“敌方回合→你的回合”横幅。
  const auto updates = client_->pollUpdates();
  const auto snapshot = client_->latestSnapshot();
  for (const auto& update : updates) {
    if (!update.frame || (snapshot && update.frame->snapshot.stamp.battle !=
                                          snapshot->stamp.battle))
      continue;
    event_battle_ = update.frame->snapshot.stamp.battle;
    TrackChoice(*update.frame);
    for (const auto& event : update.frame->events) {
      if (std::holds_alternative<battle::CardChangedEvent>(event.data) ||
          std::holds_alternative<battle::PrivateCardChangeEvent>(event.data))
        AppendEvent(event, update.frame->snapshot);
    }
  }
  if (snapshot) {
    event_battle_ = snapshot->stamp.battle;
    ConvertSnapshot(*snapshot);
  }
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::GetState
  功    能：读取当前战斗的界面状态。
  输入参数：无。
  返 回 值：由实现对象持有的只读视图引用。
  说    明：从客户端读取最近快照，存在快照时刷新 view_，返回值借用适配器的缓存。
 ***************************************************************************/
const BattleViewState& BattleFacadeAdapter::GetState() const {
  if (const auto snapshot = client_->latestSnapshot()) {
    ConvertSnapshot(*snapshot);
  }
  return view_;
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::LocalPlayer
  功    能：取得本地玩家。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：玩家视图指针。
  说    明：按容器中的顺序逐项处理。
 ***************************************************************************/
const battle::PlayerView* BattleFacadeAdapter::LocalPlayer(
    const battle::BattleSnapshot& snapshot) const {
  for (const auto& player : snapshot.players) {
    if (player.player == local_player_) {
      return &player;
    }
  }
  return snapshot.players.empty() ? nullptr : &snapshot.players.front();
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::ToViewEntity
  功    能：转为视图实体。
  输入参数：id：实体编号。
  返 回 值：转为视图实体。
  说    明：处理过程中调用 IsAllyEntity。
 ***************************************************************************/
int BattleFacadeAdapter::ToViewEntity(EntityId id) const {
  if (id == local_entity_) {
    return 0;
  }
  if (IsAllyEntity(id)) {
    return -1;
  }
  return static_cast<int>(id);
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::IsLocalEntity
  功    能：判断是否本地实体。
  输入参数：id：实体编号。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 id == local_entity_ 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool BattleFacadeAdapter::IsLocalEntity(EntityId id) const {
  return id == local_entity_;
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::IsAllyEntity
  功    能：判断是否队友实体。
  输入参数：id：实体编号。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool BattleFacadeAdapter::IsAllyEntity(EntityId id) const {
  for (const EntityId ally : ally_entities_) {
    if (ally == id) {
      return true;
    }
  }
  return false;
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::TargetName
  功    能：取得目标名称。
  输入参数：id：实体编号。
  返 回 值：目标名称对应的文本。
  说    明：处理过程中调用 IsLocalEntity、IsAllyEntity、client_->EnemyName。
 ***************************************************************************/
std::string BattleFacadeAdapter::TargetName(EntityId id) const {
  if (IsLocalEntity(id)) {
    return "你";
  }
  if (IsAllyEntity(id)) {
    return "队友";
  }
  return client_->EnemyName(id);
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::Poll
  功    能：取出客户端的战斗更新并刷新界面缓存。
  输入参数：无。
  返 回 值：无。
  说    明：收到非空更新时调用 ApplyUpdates 并递增修订号。
 ***************************************************************************/
void BattleFacadeAdapter::Poll() {
  std::vector<battle::BattleUpdate> updates = client_->pollUpdates();
  if (!updates.empty()) {
    ApplyUpdates(std::move(updates));
    ++revision_;
  }
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::Revision
  功    能：查询界面更新的修订号。
  输入参数：无。
  返 回 值：当前修订号。
  说    明：由适配器维护，区别于核心发布的战斗版本。
 ***************************************************************************/
std::uint64_t BattleFacadeAdapter::Revision() const { return revision_; }

// 只有新出牌或新的等待请求才能推进提示；GetState、翻页、重发和拒绝不消耗步骤。
/***************************************************************************
  函数名称：BattleFacadeAdapter::TrackChoice
  功    能：跟踪卡牌选择来源和当前请求。
  输入参数：frame：当前状态帧。
  返 回 值：无。
  说    明：只因新出牌或新选择请求推进提示，翻页和重发不消耗步骤。
 ***************************************************************************/
void BattleFacadeAdapter::TrackChoice(const battle::BattleFrame& frame) {
  const auto& pending = frame.snapshot.pendingChoice;
  if (!pending || !battle::IsCardChoiceDomain(pending->rule.domain)) {
    choice_source_.reset();
    choice_request_.reset();
    return;
  }
  if (choice_request_ == pending->request) return;
  choice_request_ = pending->request;
  choice_prompt_.clear();
  for (const auto& event : frame.events) {
    if (const auto* played =
            std::get_if<battle::CardPlayedEvent>(&event.data)) {
      choice_source_ = *played;
      next_choice_index_ = 0;
    }
  }
  if (!choice_source_ || choice_source_->player != pending->owner) return;
  const auto& source = choice_source_->card;
  choice_prompt_ = cts::content::DescribeCardChoice(
      source.definition, source.upgraded, next_choice_index_, &pending->rule);
  // 由其他效果插入的跨堆请求不能占掉本牌的下一次选择。
  if (choice_prompt_.empty()) return;
  ++next_choice_index_;
  if (next_choice_index_ > 1 ||
      !cts::content::DescribeCardChoice(source.definition, source.upgraded,
                                        next_choice_index_)
           .empty()) {
    choice_prompt_ =
        "第" + std::to_string(next_choice_index_) + "次：" + choice_prompt_;
  }
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::ConvertSnapshot
  功    能：转换快照。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：无。
  说    明：处理过程中调用 BattleViewState、LocalPlayer、StatusStacks。
 ***************************************************************************/
void BattleFacadeAdapter::ConvertSnapshot(
    const battle::BattleSnapshot& snapshot) const {
  view_ = BattleViewState();
  const battle::PlayerView* local = LocalPlayer(snapshot);
  if (local == nullptr) {
    return;
  }

  const battle::PlayerView& player = *local;
  local_entity_ = player.combatant.id;
  ally_entities_.clear();
  for (const auto& other : snapshot.players) {
    if (other.player != player.player) {
      ally_entities_.push_back(other.combatant.id);
    }
  }
  view_.player.id = 0;
  view_.player.name = "玩家";
  view_.player.hp = player.combatant.hp;
  view_.player.max_hp = player.combatant.maxHp;
  view_.player.block = player.combatant.block;
  view_.player.poison_preview = StatusStacks(
      player.combatant.statuses, battle::kPoisonDamagePreviewViewStatus);
  view_.player.energy = player.energy;
  view_.player.max_energy = 3;
  view_.player.alive = player.combatant.hp > 0;
  if (player.player == local_player_) {
    view_.potion_capacity = static_cast<int>(player.potionCapacity);
    view_.potion_ids.reserve(player.potions.size());
    for (const auto potion : player.potions) {
      view_.potion_ids.push_back(static_cast<int>(potion));
    }
  }
  for (const auto& status : player.combatant.statuses) {
    if (status.type != battle::kPoisonDamagePreviewViewStatus)
      view_.player.statuses.push_back(ProjectStatus(status));
  }
  for (const auto& other : snapshot.players) {
    if (other.player == player.player) {
      continue;
    }
    view_.ally.present = true;
    view_.ally.name = "队友";
    view_.ally.hp = other.combatant.hp;
    view_.ally.max_hp = other.combatant.maxHp;
    view_.ally.block = other.combatant.block;
    view_.ally.poison_preview = StatusStacks(
        other.combatant.statuses, battle::kPoisonDamagePreviewViewStatus);
    view_.ally.ready = other.ready;
    view_.ally.alive = other.combatant.hp > 0;
    for (const auto& status : other.combatant.statuses) {
      if (status.type != battle::kPoisonDamagePreviewViewStatus)
        view_.ally.statuses.push_back(ProjectStatus(status));
    }
    break;
  }

  for (const auto& enemy : snapshot.enemies) {
    EnemyView view;
    view.id = ToViewEntity(enemy.combatant.id);
    view.name = client_->EnemyName(enemy.combatant.id);
    view.hp = enemy.combatant.hp;
    view.max_hp = enemy.combatant.maxHp;
    view.block = enemy.combatant.block;
    view.poison_preview = StatusStacks(enemy.combatant.statuses,
                                       battle::kPoisonDamagePreviewViewStatus);
    view.transition_guard =
        StatusStacks(enemy.combatant.statuses,
                     battle::kDragonTransitionGuardViewStatus) > 0;
    view.alive = enemy.combatant.hp > 0;
    for (const auto& status : enemy.combatant.statuses) {
      if (status.type == battle::kFeigningViewStatus) view.feigning = true;
      if (status.type == battle::kEscapedViewStatus) view.escaped = true;
    }
    view.is_boss = client_->EnemyIsBoss(enemy.combatant.id, view.max_hp);
    view.phase = enemy.phase;
    for (const auto& status : enemy.combatant.statuses) {
      if (status.type == battle::kPoisonDamagePreviewViewStatus ||
          status.type == battle::kDragonTransitionGuardViewStatus ||
          battle::IsSleepStatPreviewStatus(status.type))
        continue;
      view.statuses.push_back(ProjectStatus(
          status, battle::SuppressedBySleep(status.type, status.stacks) &&
                      (StatusStacks(enemy.combatant.statuses,
                                    battle::kSleepingStatus) > 0 ||
                       StatusStacks(enemy.combatant.statuses,
                                    battle::kDormantStatus) > 0)));
    }
    view.has_intent = view.alive && enemy.intent.has_value();
    if (view.has_intent) {
      view.intent = ProjectIntent(snapshot, enemy, player);
    }
    view_.enemies.push_back(view);
  }

  const bool player_turn =
      snapshot.phase == battle::BattlePhase::PlayerAction && !player.ready &&
      !snapshot.outcome;
  for (const auto& card : player.hand) {
    auto data = ProjectCard(*client_, card, &player);
    data.playable = data.playable && player_turn && !snapshot.pendingChoice &&
                    player.energy >= card.energyCost;
    data.damage = PlayerCardAttackPreview(
        snapshot, player, PositionedBaseDamage(player, card, data), data.target,
        data.focus_multiplier);
    data.damage_modified = data.damage != data.base_damage;
    data.block = PlayerCardBlockPreview(player, data.base_block, data.type);
    data.block_modified = data.block != data.base_block;
    view_.hand.push_back(std::move(data));
  }

  view_.pending_choice = PendingChoiceView{};
  if (snapshot.pendingChoice) {
    const battle::ChoiceView& choice = *snapshot.pendingChoice;
    const bool owned = choice.owner == player.player;
    PendingChoiceView pending;
    pending.active = true;
    pending.read_only = !owned;
    pending.request_id = static_cast<int>(choice.request);
    pending.min_count = choice.rule.minCount;
    pending.max_count = choice.rule.maxCount;
    pending.card_choice = battle::IsCardChoiceDomain(choice.rule.domain);
    // options 决定合法实例及顺序，cardOptions 提供它们此刻的形态与报价。
    // 仅为没有 cardOptions 的旧手牌请求保留兼容路径，不从隐藏牌堆补候选。
    std::unordered_map<battle::CardInstanceId, const battle::CardView*>
        candidates;
    const auto& cards =
        choice.cardOptions.empty() && owned &&
                choice.rule.domain == battle::TargetDomain::OwnHand
            ? player.hand
            : choice.cardOptions;
    for (const auto& card : cards) candidates.emplace(card.id, &card);
    for (const auto& option : choice.options) {
      if (const auto* card = std::get_if<battle::CardInstanceId>(&option)) {
        pending.option_ids.push_back(static_cast<int>(*card));
        const auto found = candidates.find(*card);
        pending.labels.push_back(
            found == candidates.end()
                ? "未知卡牌"
                : ProjectCard(*client_, *found->second).ListLabel());
      } else if (const auto* entity = std::get_if<battle::EntityId>(&option)) {
        if (std::any_of(snapshot.enemies.begin(), snapshot.enemies.end(),
                        [&](const auto& enemy) {
                          return enemy.combatant.id == *entity &&
                                 !IsTargetable(enemy);
                        }))
          continue;
        pending.option_ids.push_back(static_cast<int>(*entity));
        pending.labels.push_back(TargetName(*entity));
      }
    }
    if (pending.card_choice) {
      if (choice_request_ == choice.request && choice_source_ &&
          choice_source_->player == choice.owner) {
        pending.prompt = choice_prompt_;
      }
      // 触发效果或中途加入时不一定有出牌事件。只用公开的来源和范围。
      if (pending.prompt.empty())
        pending.prompt = cts::content::DescribeCardChoice(choice.rule);
    } else {
      pending.prompt = "选择目标";
    }
    if (!owned) pending.prompt = "等待队友做出选择：" + pending.prompt;
    view_.pending_choice = std::move(pending);
  }

  view_.draw_pile_size = static_cast<int>(player.piles.draw);
  view_.discard_pile_size = static_cast<int>(player.piles.discard);
  view_.exhaust_pile_size = static_cast<int>(player.piles.exhaust);
  view_.phase = player_turn ? TurnPhase::kPlayerTurn : TurnPhase::kEnemyTurn;
  view_.self_ready = player.ready;
  view_.battle_id = static_cast<std::uint64_t>(snapshot.stamp.battle);
  view_.battle_version = snapshot.stamp.version;
  view_.turn_number = static_cast<int>(snapshot.stamp.round);
  view_.battle_over = snapshot.outcome.has_value();
  view_.victory =
      snapshot.outcome && *snapshot.outcome == battle::BattleOutcome::Victory;

  if (view_.battle_over) {
    view_.phase = TurnPhase::kBattleOver;
  }
  over_ = view_.battle_over;
  victory_ = view_.victory;
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::AppendBlockDiff
  功    能：追加格挡差异。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：无。
  说    明：处理过程中调用 LocalPlayer、ToViewEntity。
 ***************************************************************************/
void BattleFacadeAdapter::AppendBlockDiff(
    const battle::BattleSnapshot& snapshot) {
  const battle::PlayerView* local = LocalPlayer(snapshot);
  if (local == nullptr) {
    return;
  }
  const int player_block = local->combatant.block;
  if (prev_player_block_ >= 0 && player_block > prev_player_block_) {
    events_.push_back(BattleEvent{BattleEventType::kBlockGained, 0, 0,
                                  player_block - prev_player_block_,
                                  "获得护盾。"});
  }
  prev_player_block_ = player_block;

  for (const auto& enemy : snapshot.enemies) {
    const int id = ToViewEntity(enemy.combatant.id);
    const int block = enemy.combatant.block;
    const auto it = prev_enemy_block_.find(id);
    if (it != prev_enemy_block_.end() && block > it->second) {
      events_.push_back(BattleEvent{BattleEventType::kBlockGained, id, id,
                                    block - it->second, "获得护盾。"});
    }
    prev_enemy_block_[id] = block;
  }
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::AppendEvent
  功    能：追加事件。
  输入参数：event：当前事件；snapshot：已发布的战斗状态快照。
  返 回 值：无。
  说    明：处理过程中调用 ToViewEntity、TargetName、client_->EnemyName。
 ***************************************************************************/
void BattleFacadeAdapter::AppendEvent(const battle::BattleEvent& event,
                                      const battle::BattleSnapshot& snapshot) {
  if (const auto* damage =
          std::get_if<battle::DamageAppliedEvent>(&event.data)) {
    if (damage->blockAbsorbed > 0) {
      events_.push_back(BattleEvent{BattleEventType::kBlockAbsorbed, -1,
                                    ToViewEntity(damage->target),
                                    damage->blockAbsorbed, "护盾抵挡。"});
    }
    if (damage->hpLost > 0) {
      const int target = ToViewEntity(damage->target);
      const std::string name = TargetName(damage->target);
      const bool poison = damage->kind == battle::DamageKind::Poison;
      events_.push_back(BattleEvent{
          poison ? BattleEventType::kPoisonTick : BattleEventType::kDamage,
          damage->source ? ToViewEntity(*damage->source) : -1, target,
          damage->hpLost,
          name + " 受到 " + std::to_string(damage->hpLost) + " 点伤害。"});
    }
    return;
  }
  if (std::holds_alternative<battle::EnemyDiedEvent>(event.data)) {
    const auto& died = std::get<battle::EnemyDiedEvent>(event.data);
    events_.push_back(
        BattleEvent{BattleEventType::kDeath, -1, ToViewEntity(died.enemy), 0,
                    client_->EnemyName(died.enemy) + " 被击败。"});
    return;
  }
  if (const auto* died = std::get_if<battle::PlayerDiedEvent>(&event.data)) {
    const bool local = died->player == local_player_;
    events_.push_back(BattleEvent{BattleEventType::kDeath, -1, local ? 0 : -1,
                                  0, local ? "你倒下了。" : "队友倒下了。"});
    return;
  }
  if (std::holds_alternative<battle::PileReshuffledEvent>(event.data)) {
    events_.push_back(
        BattleEvent{BattleEventType::kShuffle, 0, -1, 0, "弃牌堆洗入抽牌堆。"});
    return;
  }
  if (const auto* phase = std::get_if<battle::PhaseChangedEvent>(&event.data)) {
    // 胜利结算阶段不是敌方回合；只有真正的玩家/敌人行动阶段才切换横幅。
    if (phase->phase == battle::BattlePhase::PlayerAction) {
      events_.push_back(BattleEvent{BattleEventType::kTurnStart, 0, -1,
                                    static_cast<int>(phase->round),
                                    "你的回合开始。"});
    } else if (phase->phase == battle::BattlePhase::EnemyAction) {
      events_.push_back(BattleEvent{BattleEventType::kTurnEnd, 0, -1,
                                    static_cast<int>(phase->round),
                                    "敌方回合开始。"});
    }
    return;
  }
  if (const auto* played = std::get_if<battle::CardPlayedEvent>(&event.data)) {
    const bool local = played->player == local_player_;
    events_.push_back(
        BattleEvent{BattleEventType::kLog, 0, -1, 0,
                    std::string(local ? "你" : "队友") + "打出【" +
                        CardLabel(*client_, played->card) + "】。"});
    return;
  }
  if (const auto* changed_card =
          std::get_if<battle::CardChangedEvent>(&event.data)) {
    if (changed_card->player != local_player_) return;
    BattleEvent notice{BattleEventType::kCardChanged};
    notice.card = ProjectCard(*client_, changed_card->card);
    const bool transformed =
        changed_card->kind == battle::CardChangeKind::Transformed;
    notice.card_transformation = transformed;
    if (transformed && changed_card->previous) {
      const auto& previous = *changed_card->previous;
      if (const auto* info = cts::content::FindCardInfo(previous.definition))
        notice.previous_card =
            ToCardViewData(ToCardData(*info, previous.upgraded));
    }
    const auto label = CardLabel(*client_, changed_card->card);
    notice.text =
        notice.previous_card
            ? "【" + notice.previous_card->name +
                  (notice.previous_card->upgraded ? "+】变为【" : "】变为【") +
                  label + "】。"
            : std::string(transformed ? "变化为【" : "获得【") + label + "】。";
    events_.push_back(std::move(notice));
    return;
  }
  if (const auto* changes =
          std::get_if<battle::PrivateCardChangeEvent>(&event.data)) {
    for (const auto& change : changes->outcomes) {
      if (change.player != local_player_) continue;
      const auto& face = change.result;
      const auto* data = client_->FindCardForm(face.definition, face.upgraded);
      BattleEvent notice{BattleEventType::kCardChanged};
      if (data) notice.card = ToCardViewData(*data);
      notice.card_transformation =
          change.kind == battle::CardChangeKind::Transformed;
      const std::string label =
          data ? data->name + (face.upgraded ? "+" : "") : "卡牌";
      notice.text =
          std::string(notice.card_transformation ? "变化为【" : "获得【") +
          label + "】。";
      events_.push_back(std::move(notice));
    }
    return;
  }
  if (const auto* drawn = std::get_if<battle::CardDrawnEvent>(&event.data)) {
    events_.push_back(
        BattleEvent{BattleEventType::kDraw, 0, -1, 1,
                    "抽到【" + CardLabel(*client_, drawn->card) + "】。"});
    return;
  }
  if (const auto* moved = std::get_if<battle::CardMovedEvent>(&event.data)) {
    // 正常抽牌单独发布 CardDrawnEvent；这里的抽牌堆入手是检索，不计作抽牌。
    std::string verb = "移动";
    if (moved->to == battle::CardZone::Discard) {
      verb = "弃置";
    } else if (moved->to == battle::CardZone::Exhaust) {
      verb = "消耗";
    } else if (moved->to == battle::CardZone::Draw) {
      verb = "置于抽牌堆顶";
    } else if (moved->to == battle::CardZone::Hand) {
      verb = "加入手牌";
    }
    events_.push_back(BattleEvent{
        BattleEventType::kLog, 0, -1, 0,
        "将【" + CardLabel(*client_, moved->card) + "】" + verb + "。"});
    return;
  }
  if (const auto* changed =
          std::get_if<battle::StatusChangedEvent>(&event.data)) {
    const int target = ToViewEntity(changed->target);
    const std::string who = target == 0 ? std::string("你")
                            : target == -1
                                ? std::string("队友")
                                : client_->EnemyName(changed->target);
    const std::string name = DisplayStatus(changed->status);
    if (changed->stacks == 0) {
      events_.push_back(BattleEvent{BattleEventType::kLog, 0, target, 0,
                                    who + "的" + name + "消失。"});
    } else {
      events_.push_back(
          BattleEvent{BattleEventType::kLog, 0, target, changed->stacks,
                      who + "的" + name + "变为 " +
                          std::to_string(changed->stacks) + " 层。"});
    }
    return;
  }
  if (std::holds_alternative<battle::BattleEndedEvent>(event.data)) {
    const bool victory =
        std::get<battle::BattleEndedEvent>(event.data).outcome ==
        battle::BattleOutcome::Victory;
    events_.push_back(BattleEvent{BattleEventType::kLog, 0, -1, 0,
                                  victory ? "战斗胜利。" : "战斗失败。"});
    return;
  }
  if (const auto* healed = std::get_if<battle::HpHealedEvent>(&event.data)) {
    events_.push_back(BattleEvent{BattleEventType::kHeal, 0, 0, healed->amount,
                                  "恢复生命。"});
    return;
  }
  if (const auto* energy =
          std::get_if<battle::EnergyGainedEvent>(&event.data)) {
    events_.push_back(
        BattleEvent{BattleEventType::kLog, 0, -1, energy->amount,
                    "获得 " + std::to_string(energy->amount) + " 点能量。"});
    return;
  }
  if (const auto* phase =
          std::get_if<battle::EnemyPhaseChangedEvent>(&event.data)) {
    events_.push_back(
        BattleEvent{BattleEventType::kLog, 0, ToViewEntity(phase->enemy), 0,
                    client_->EnemyName(phase->enemy) + "进入第 " +
                        std::to_string(phase->phase) + " 阶段。"});
    return;
  }
  if (const auto* ready = std::get_if<battle::ReadyChangedEvent>(&event.data)) {
    const bool local = ready->player == local_player_;
    std::string text;
    if (local) {
      text = ready->ready ? "你已结束回合，等待队友。" : "你已取消结束回合。";
    } else {
      text = ready->ready ? "队友已结束回合。" : "队友已取消结束回合。";
    }
    events_.push_back(BattleEvent{BattleEventType::kLog, 0, -1, 0, text});
    return;
  }
  (void)snapshot;
}

namespace {
/***************************************************************************
  函数名称：PotionFailure
  功    能：取得药水失败。
  输入参数：error：错误信息的输出位置。
  返 回 值：供界面处理的出牌反馈。
  说    明：处理过程中调用 PlayResult::Fail。
 ***************************************************************************/
PlayResult PotionFailure(battle::CommandError error) {
  switch (error) {
    case battle::CommandError::InvalidTarget:
      return PlayResult::Fail(PlayCardError::kInvalidTarget,
                              "药水目标无效或已倒下");
    case battle::CommandError::PlayerDead:
      return PlayResult::Fail(PlayCardError::kConditionNotMet,
                              "倒下时无法使用药水");
    case battle::CommandError::WrongPhase:
    case battle::CommandError::AlreadyReady:
      return PlayResult::Fail(PlayCardError::kNotPlayerTurn,
                              "当前不是可使用药水的行动阶段");
    case battle::CommandError::WaitingForChoice:
      return PlayResult::Fail(PlayCardError::kConditionNotMet,
                              "请先完成当前选择");
    case battle::CommandError::BattleClosed:
      return PlayResult::Fail(PlayCardError::kBattleOver, "战斗已经结束");
    case battle::CommandError::WrongRound:
    case battle::CommandError::FutureVersion:
    case battle::CommandError::StaleSequence:
      return PlayResult::Fail(PlayCardError::kConditionNotMet,
                              "战斗状态已更新，请确认后重试");
    default:
      return PlayResult::Fail(PlayCardError::kConditionNotMet,
                              "这瓶药水现在无法使用");
  }
}
/***************************************************************************
  函数名称：CommandFailure
  功    能：取得命令失败。
  输入参数：error：错误信息的输出位置；playing：是否正在播放。
  返 回 值：供界面处理的出牌反馈。
  说    明：处理过程中调用 PlayResult::Fail。
 ***************************************************************************/
PlayResult CommandFailure(battle::CommandError error, bool playing) {
  switch (error) {
    case battle::CommandError::InsufficientEnergy:
      return PlayResult::Fail(PlayCardError::kNotEnoughEnergy, "能量不足");
    case battle::CommandError::InvalidTarget:
      return PlayResult::Fail(PlayCardError::kInvalidTarget,
                              "目标已不可选，请重新瞄准");
    case battle::CommandError::CardNotInHand:
      return PlayResult::Fail(PlayCardError::kCardNotInHand,
                              "这张牌不在手牌中");
    case battle::CommandError::InvalidChoice:
      return PlayResult::Fail(
          PlayCardError::kConditionNotMet,
          playing ? "出牌条件不满足" : "选择无效，请重新选择");
    case battle::CommandError::WaitingForChoice:
      return PlayResult::Fail(PlayCardError::kWaitingForChoice,
                              "请先完成当前选择");
    case battle::CommandError::WrongPhase:
    case battle::CommandError::AlreadyReady:
    case battle::CommandError::PlayerDead:
      return PlayResult::Fail(PlayCardError::kNotPlayerTurn, "现在无法行动");
    case battle::CommandError::WrongRound:
    case battle::CommandError::FutureVersion:
    case battle::CommandError::SequenceGap:
    case battle::CommandError::StaleSequence:
      return PlayResult::Fail(PlayCardError::kConditionNotMet,
                              "战斗状态已更新，请确认后重试");
    default:
      return PlayResult::Fail(PlayCardError::kBattleOver, "无法确认此行动");
  }
}
}  // namespace

/***************************************************************************
  函数名称：BattleFacadeAdapter::CombatActionPending
  功    能：检查是否仍在等待出牌或结束行动的确认。
  输入参数：无。
  返 回 值：有待确认操作时为 true，否则为 false。
  说    明：用于限制新的输入，避免重复提交。
 ***************************************************************************/
bool BattleFacadeAdapter::CombatActionPending() const {
  return action_flight_.has_value();
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::ConsumeCombatActionFailure
  功    能：取出未处理的战斗操作失败信息。
  输入参数：无。
  返 回 值：失败反馈，没有记录时为空。
  说    明：消费后清除缓存，避免同一错误反复提示。
 ***************************************************************************/
std::optional<PlayResult> BattleFacadeAdapter::ConsumeCombatActionFailure() {
  return std::exchange(action_failure_, std::nullopt);
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::ApplyUpdates
  功    能：将战斗回执、快照和事件合入界面状态。
  输入参数：updates：待处理的更新列表；immediate：即时。
  返 回 值：无。
  说    明：战斗场次变化时清理旧事件和待确认操作。
 ***************************************************************************/
void BattleFacadeAdapter::ApplyUpdates(
    std::vector<battle::BattleUpdate> updates,
    std::optional<battle::CommandId> immediate) {
  for (auto& update : updates) {
    if (update.frame) {
      const auto battle_id = update.frame->snapshot.stamp.battle;
      if (event_battle_ && *event_battle_ != battle_id) {
        // 重置时丢弃旧战斗的待播事件，不丢弃新战斗的开场卡牌变化。
        events_.clear();
        if (action_flight_ && action_flight_->battle != battle_id)
          action_flight_.reset();
        action_failure_.reset();
        pending_potion_use_.reset();
        pending_potion_version_.reset();
        choice_source_.reset();
        choice_request_.reset();
        choice_prompt_.clear();
        next_choice_index_ = 0;
        prev_player_block_ = -1;
        prev_enemy_block_.clear();
      }
      event_battle_ = battle_id;
    }
    for (const auto& result : update.results) {
      if (result.key.player == local_player_ && action_flight_ &&
          result.key.battle == action_flight_->battle &&
          result.key.id == action_flight_->id &&
          result.state != battle::CommandState::WaitingForInput) {
        if (!action_flight_->terminal ||
            result.version >= action_flight_->terminal->version)
          action_flight_->terminal = result;
      }
      if (result.key.player != local_player_ ||
          pending_potion_use_ != result.key.id ||
          event_battle_ != result.key.battle) {
        continue;
      }
      if (result.state == battle::CommandState::Rejected) {
        if (immediate != result.key.id) {
          events_.push_back({BattleEventType::kPotionRejected, -1, -1, 0,
                             PotionFailure(result.error).message});
        }
        pending_potion_use_.reset();
        pending_potion_version_.reset();
      } else {
        // 访客的回执与库存帧分包到达；不要在旧库存上复用同一个下标。
        pending_potion_version_ = result.version;
      }
    }
    if (update.stopped) {
      if (action_flight_ && immediate != action_flight_->id)
        action_failure_ = CommandFailure(battle::CommandError::BattleClosed,
                                         action_flight_->playing);
      action_flight_.reset();
    }
    if (update.stopped && pending_potion_use_) {
      events_.push_back({BattleEventType::kPotionRejected, -1, -1, 0,
                         "战斗已中止，未能确认用药"});
      pending_potion_use_.reset();
      pending_potion_version_.reset();
    }
    if (!update.frame) {
      continue;
    }
    TrackChoice(*update.frame);
    for (const auto& event : update.frame->events) {
      AppendEvent(event, update.frame->snapshot);
    }
    AppendBlockDiff(update.frame->snapshot);
    ConvertSnapshot(update.frame->snapshot);
  }
  if (action_flight_ && action_flight_->terminal) {
    const auto latest = client_->latestSnapshot();
    const auto& result = *action_flight_->terminal;
    if (latest && latest->stamp.battle == result.key.battle &&
        latest->stamp.version >= result.version) {
      if (result.state != battle::CommandState::Resolved &&
          immediate != result.key.id) {
        action_failure_ = CommandFailure(result.error, action_flight_->playing);
        if (result.error == battle::CommandError::WaitingForChoice)
          action_failure_->wait_for_choice_after = result.version;
      }
      action_flight_.reset();
    }
  }
  if (pending_potion_version_) {
    const auto latest = client_->latestSnapshot();
    if (latest && latest->stamp.version >= *pending_potion_version_) {
      pending_potion_use_.reset();
      pending_potion_version_.reset();
    }
  }
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::Submit
  功    能：将界面操作提交给当前战斗客户端。
  输入参数：command：待提交的战斗操作。
  返 回 值：本地操作反馈。
  说    明：先取得最新快照，出牌和结束行动需要跟踪命令回执。
 ***************************************************************************/
PlayResult BattleFacadeAdapter::Submit(battle::BattleCommand command) {
  const auto snapshot = client_->latestSnapshot();
  if (!snapshot) {
    return PlayResult::Fail(PlayCardError::kBattleOver, "战斗尚未开始");
  }
  const bool playing = std::holds_alternative<battle::PlayCardCommand>(command);
  const bool track_action =
      playing || std::holds_alternative<battle::EndTurnCommand>(command);
  if (track_action && action_flight_)
    return PlayResult::Fail(PlayCardError::kConditionNotMet,
                            "上一项行动尚未确认");
  battle::CommandId id{};
  std::vector<battle::BattleUpdate> updates;
  const bool potion_command =
      std::holds_alternative<battle::UsePotionCommand>(command);
  try {
    id = client_->submit(snapshot->stamp, std::move(command));
    if (potion_command && id != battle::CommandId{}) {
      pending_potion_use_ = id;
    }
    if (track_action && id != battle::CommandId{})
      action_flight_ =
          ActionFlight{snapshot->stamp.battle, id, playing, std::nullopt};
    updates = client_->pollUpdates();
  } catch (const std::exception&) {
    if (potion_command) {
      pending_potion_use_.reset();
      pending_potion_version_.reset();
      return PlayResult::Fail(PlayCardError::kConditionNotMet,
                              "未能确认用药，请检查战斗状态");
    }
    if (track_action) action_flight_.reset();
    return PlayResult::Fail(PlayCardError::kBattleOver, "战斗已经结束");
  }

  PlayResult result = id == battle::CommandId{}
                          ? PlayResult::Fail(PlayCardError::kConditionNotMet,
                                             "行动请求未发送，请检查联机状态")
                          : PlayResult::Ok();
  for (const auto& update : updates) {
    for (const auto& command_result : update.results) {
      if (command_result.key.player != local_player_ ||
          command_result.key.id != id ||
          command_result.key.battle != snapshot->stamp.battle ||
          (command_result.state != battle::CommandState::Rejected &&
           command_result.state != battle::CommandState::Interrupted)) {
        continue;
      }
      const auto latest = client_->latestSnapshot();
      if (track_action &&
          (!latest || latest->stamp.battle != command_result.key.battle ||
           latest->stamp.version < command_result.version))
        continue;
      result = potion_command ? PotionFailure(command_result.error)
                              : CommandFailure(command_result.error, playing);
      if (command_result.error == battle::CommandError::WaitingForChoice)
        result.wait_for_choice_after = command_result.version;
    }
  }
  ApplyUpdates(std::move(updates), result.ok() && track_action
                                       ? std::nullopt
                                       : std::optional<battle::CommandId>{id});
  return result;
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::PlayCard
  功    能：根据手牌下标和界面目标构造出牌命令。
  输入参数：hand_index：手牌列表中的下标；target_enemy_id：界面中选中的敌人编号。
  返 回 值：提交结果或本地校验错误。
  说    明：从最新快照定位玩家和卡牌实例，再将界面目标转换为战斗实体。
 ***************************************************************************/
PlayResult BattleFacadeAdapter::PlayCard(int hand_index, int target_enemy_id) {
  const auto snapshot = client_->latestSnapshot();
  if (!snapshot) {
    return PlayResult::Fail(PlayCardError::kBattleOver, "战斗尚未开始");
  }
  const battle::PlayerView* local = LocalPlayer(*snapshot);
  if (local == nullptr) {
    return PlayResult::Fail(PlayCardError::kBattleOver, "战斗尚未开始");
  }
  const auto& hand = local->hand;
  if (hand_index < 0 || hand_index >= static_cast<int>(hand.size())) {
    return PlayResult::Fail(PlayCardError::kCardNotInHand, "这张牌不在手牌中");
  }

  const auto& card = hand[static_cast<std::size_t>(hand_index)];
  const auto data = ProjectCard(*client_, card, local);
  if (!data.blocked_reason.empty()) {
    return PlayResult::Fail(PlayCardError::kConditionNotMet,
                            data.blocked_reason);
  }
  if (local->energy < card.energyCost) {
    return PlayResult::Fail(PlayCardError::kNotEnoughEnergy, "能量不足");
  }
  battle::PlayCardCommand command;
  command.card = card.id;
  const auto* info = cts::content::FindCardInfo(card.definition);
  if (info && info->CanPlayForm(card.upgraded)) {
    const auto& form =
        card.upgraded ? *info->playable->upgraded : info->playable->base;
    if (form.playTargets.domain == battle::TargetDomain::OtherLivingPlayers) {
      // 当前上限两人。只能指定唯一存活队友，不能将视图中的 -1 当作实体 ID。
      for (const auto& player : snapshot->players) {
        if (player.player != local->player && player.combatant.hp > 0)
          command.targets.push_back(player.combatant.id);
      }
      if (command.targets.size() != 1)
        return PlayResult::Fail(PlayCardError::kInvalidTarget,
                                "没有可选的存活队友");
      return Submit(std::move(command));
    }
  }
  if (target_enemy_id >= 0 && data.target == TargetType::kSingleEnemy) {
    const auto enemy = std::find_if(
        snapshot->enemies.begin(), snapshot->enemies.end(),
        [target_enemy_id](const auto& item) {
          return static_cast<int>(item.combatant.id) == target_enemy_id &&
                 IsTargetable(item);
        });
    if (enemy == snapshot->enemies.end())
      return CommandFailure(battle::CommandError::InvalidTarget, true);
    command.targets.push_back(enemy->combatant.id);
  }
  return Submit(std::move(command));
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::EndTurn
  功    能：向客户端提交结束行动请求。
  输入参数：无。
  返 回 值：提交反馈。
  说    明：通过 Submit 跟踪该操作的回执。
 ***************************************************************************/
PlayResult BattleFacadeAdapter::EndTurn() {
  return Submit(battle::EndTurnCommand{});
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::PreviewAttackDamage
  功    能：查询指定卡牌对敌人的攻击预览。
  输入参数：card_instance_id：手牌实例编号；enemy_id：界面敌人编号。
  返 回 值：预览伤害值，无法预览时为空。
  说    明：只读取卡面和当前状态，不提交命令或扣除目标格挡。
 ***************************************************************************/
std::optional<int> BattleFacadeAdapter::PreviewAttackDamage(
    int card_instance_id, int enemy_id) const {
  if (card_instance_id <= 0 || enemy_id <= 0) return std::nullopt;
  const auto snapshot = client_->latestSnapshot();
  if (!snapshot) return std::nullopt;
  const auto* player = LocalPlayer(*snapshot);
  if (!player || player->player != local_player_) return std::nullopt;
  const auto card = std::find_if(
      player->hand.begin(), player->hand.end(),
      [card_instance_id](const auto& c) {
        return c.id == battle::CardInstanceId{
                           static_cast<std::uint64_t>(card_instance_id)};
      });
  const auto enemy = std::find_if(
      snapshot->enemies.begin(), snapshot->enemies.end(),
      [enemy_id](const auto& e) {
        return e.combatant.id ==
                   battle::EntityId{static_cast<std::uint64_t>(enemy_id)} &&
               IsTargetable(e);
      });
  if (card == player->hand.end() || enemy == snapshot->enemies.end())
    return std::nullopt;
  const auto data = ProjectCard(*client_, *card, player);
  if (data.type != CardType::kAttack ||
      data.target != TargetType::kSingleEnemy || data.base_damage <= 0)
    return std::nullopt;
  return PlayerCardAttackPreview(*snapshot, *player,
                                 PositionedBaseDamage(*player, *card, data),
                                 data.target, data.focus_multiplier, &*enemy);
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::UsePotion
  功    能：校验药水栏位和目标并提交用药请求。
  输入参数：slot：目标槽位的索引；potion_id：药水定义编号；target_id：界面实体编号，零为自身，负一为队友，
            正数为敌人。
  返 回 值：提交反馈或校验错误。
  说    明：上一条用药请求尚未确认时拒绝重复提交。
 ***************************************************************************/
PlayResult BattleFacadeAdapter::UsePotion(std::size_t slot, int potion_id,
                                          std::optional<int> target_id) {
  if (pending_potion_use_) {
    return PlayResult::Fail(PlayCardError::kConditionNotMet,
                            "上一条用药请求尚未确认");
  }
  const auto snapshot = client_->latestSnapshot();
  if (!snapshot) {
    return PlayResult::Fail(PlayCardError::kBattleOver, "战斗尚未开始");
  }
  const auto* player = LocalPlayer(*snapshot);
  const auto potion = static_cast<battle::PotionDefinitionId>(potion_id);
  if (player == nullptr || player->player != local_player_ ||
      slot >= player->potions.size() ||
      slot > std::numeric_limits<std::uint32_t>::max() ||
      player->potions[slot] != potion) {
    return PlayResult::Fail(PlayCardError::kConditionNotMet,
                            "药水栏已变更，请重新选择");
  }
  battle::UsePotionCommand command{
      potion, {}, static_cast<std::uint32_t>(slot)};
  if (target_id == 0) {
    command.targets.push_back(player->combatant.id);
  } else if (target_id == -1) {
    const auto ally = std::find_if(
        snapshot->players.begin(), snapshot->players.end(),
        [player](const auto& other) {
          return other.player != player->player && other.combatant.hp > 0;
        });
    if (ally == snapshot->players.end()) {
      return PotionFailure(battle::CommandError::InvalidTarget);
    }
    command.targets.push_back(ally->combatant.id);
  } else if (target_id) {
    const auto enemy = std::find_if(
        snapshot->enemies.begin(), snapshot->enemies.end(),
        [target_id](const auto& candidate) {
          return static_cast<int>(candidate.combatant.id) == *target_id &&
                 IsTargetable(candidate);
        });
    if (enemy == snapshot->enemies.end()) {
      return PotionFailure(battle::CommandError::InvalidTarget);
    }
    command.targets.push_back(enemy->combatant.id);
  }
  return Submit(std::move(command));
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::ChooseCards
  功    能：回应当前等待中的卡牌选择。
  输入参数：card_instance_ids：选中的卡牌实例编号列表。
  返 回 值：本次操作反馈。
  说    明：使用实例编号区分同一定义的多张牌。
 ***************************************************************************/
PlayResult BattleFacadeAdapter::ChooseCards(
    const std::vector<int>& card_instance_ids) {
  const auto snapshot = client_->latestSnapshot();
  if (!snapshot || !snapshot->pendingChoice) {
    return PlayResult::Fail(PlayCardError::kInvalidTarget,
                            "当前没有等待中的选择");
  }
  if (snapshot->pendingChoice->owner != local_player_) {
    return PlayResult::Fail(PlayCardError::kNotPlayerTurn, "等待队友做出选择");
  }
  battle::ChooseCardsCommand command;
  command.request = snapshot->pendingChoice->request;
  for (int id : card_instance_ids) {
    command.cards.push_back(
        battle::CardInstanceId{static_cast<std::uint64_t>(id)});
  }
  return Submit(std::move(command));
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::ChooseTargets
  功    能：回应当前等待中的实体选择。
  输入参数：entity_ids：选中的界面实体编号列表。
  返 回 值：本次操作反馈。
  说    明：按界面目标身份提交选择请求。
 ***************************************************************************/
PlayResult BattleFacadeAdapter::ChooseTargets(
    const std::vector<int>& entity_ids) {
  const auto snapshot = client_->latestSnapshot();
  if (!snapshot || !snapshot->pendingChoice) {
    return PlayResult::Fail(PlayCardError::kInvalidTarget,
                            "当前没有等待中的选择");
  }
  if (snapshot->pendingChoice->owner != local_player_) {
    return PlayResult::Fail(PlayCardError::kNotPlayerTurn, "等待队友做出选择");
  }
  battle::ChooseTargetCommand command;
  command.request = snapshot->pendingChoice->request;
  for (int id : entity_ids) {
    const auto target = battle::EntityId{static_cast<std::uint64_t>(id)};
    if (std::any_of(snapshot->enemies.begin(), snapshot->enemies.end(),
                    [&](const auto& enemy) {
                      return enemy.combatant.id == target &&
                             !IsTargetable(enemy);
                    }))
      return CommandFailure(battle::CommandError::InvalidTarget, false);
    command.targets.push_back(target);
  }
  return Submit(std::move(command));
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::ConsumeEvents
  功    能：取出待播放的战斗表现事件。
  输入参数：无。
  返 回 值：事件列表。
  说    明：消费后由场景按顺序播放，避免重复播放已取出的事件。
 ***************************************************************************/
std::vector<BattleEvent> BattleFacadeAdapter::ConsumeEvents() {
  std::vector<BattleEvent> events;
  events.swap(events_);
  return events;
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::GetPileCards
  功    能：读取指定牌区的可展示卡面。
  输入参数：pile：目标牌区。
  返 回 值：卡牌视图列表，没有可展示内容时为空。
  说    明：隐藏牌堆按定义排序，避免暴露真实顺序。
 ***************************************************************************/
std::vector<CardViewData> BattleFacadeAdapter::GetPileCards(
    PileKind pile) const {
  battle::CardZone zone = battle::CardZone::Draw;
  switch (pile) {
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
  for (const auto& card : client_->PileCards(zone)) {
    result.push_back(ProjectCard(*client_, card));
    result.back().instance_id = 0;
  }
  return result;
}

/***************************************************************************
  函数名称：BattleFacadeAdapter::IsOver
  功    能：判断战斗是否已结束。
  输入参数：无。
  返 回 值：战斗结束时为 true，否则为 false。
  说    明：场景据此停止接收新的战斗输入。
 ***************************************************************************/
bool BattleFacadeAdapter::IsOver() const { return over_; }

}  // namespace cocosthespire
