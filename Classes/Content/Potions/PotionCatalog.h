#ifndef COCOSTHESPIRE_CLASSES_CONTENT_POTIONS_POTIONCATALOG_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_POTIONS_POTIONCATALOG_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "Content/CardCatalog.h"

namespace cts::content {

// 按战士、猎手、浪人、通用分段；编号不依赖品质或目录顺序。
enum class PotionId : std::uint32_t {
  BloodPotion = 101,
  Ashwater = 102,
  SoldiersStew = 103,
  PoisonPotion = 201,
  CunningPotion = 202,
  GhostInAJar = 203,
  BottleOfWine = 301,
  FocusTincture = 302,
  DuplicationPotion = 401,
  DistilledChaos = 402,
  IronHeartPotion = 403,
  RevivalPotion = 404,
  DewTonic = 405,
  SpringTonic = 406,
  SunriseTonic = 407,  // 仅兼容早期存档。
  FirePotion = 408,
  ExplosivePotion = 409,
  BlockPotion = 410,
  EnergyPotion = 411,
  SwiftPotion = 412,
  WeakPotion = 413,
  FearPotion = 414,
  BlessingOfTheForge = 415,
  StrengthPotion = 416,
  DexterityPotion = 417,
  SteroidPotion = 418,
  SpeedPotion = 419,
  RegenerationPotion = 420,
  ClarityExtract = 421,
  MutagenicOil = 422,
  SoulbindPotion = 423,
  MadnessPotion = 424,
  SolidificationPotion = 425,
  RecoveryPotion = 426,
  StabilitySerum = 427,
  FruitJuice = 428,
  ChaosPotion = 429,
  RitualPotion = 430
};

struct PotionInfo {
  PotionId id;
  std::string_view name;
  std::optional<CardPool> character;  // 空表示通用。
  std::optional<Rarity> rarity;       // Special 仅限指定来源生成。
  std::string_view effect;
  int outsideBattleHeal = 0;
  int outsideBattleHealPercent = 0;
  int outsideBattleMaxHp = 0;
  bool outsideBattleRefill = false;
  bool legacy = false;

  bool CanUseOutsideBattle() const {
    return outsideBattleHeal > 0 || outsideBattleHealPercent > 0 ||
           outsideBattleMaxHp > 0 || outsideBattleRefill;
  }
  bool CanUseInBattle() const;
};

// 查找含旧存档品种；正式目录和抽取品质池不包含它们。
const PotionInfo* FindPotionInfo(PotionId id);
const std::vector<PotionInfo>& PotionCatalog();
std::vector<PotionId> PotionCandidates(CardPool character, Rarity rarity);
std::optional<PotionId> RollPotion(CardPool character,
                                   std::optional<Rarity> rarity,
                                   battle::DecisionRandom& random);
// 局外专用的旧品种无战斗定义。
const battle::PotionDefinition* FindPotionBattleDefinition(
    battle::PotionDefinitionId id);
const battle::IContentRule* FindPotionRule(battle::ContentRuleId id);

enum class PotionResult { Added, Replaced, Full, Blocked, Invalid };

// 每人一份，由上层传入实际容量和禁得状态，并校验是否处于允许用药的战斗外时机。
class PotionInventory {
 public:
  friend struct SaveLoadAccess;
  explicit PotionInventory(CardPool character, std::size_t capacity = 3)
      : character_(character), capacity_(capacity) {}

  bool canGainPotion = true;
  bool full() const { return held_.size() >= capacity_; }
  std::size_t capacity() const { return capacity_; }
  void ExpandTo(std::size_t capacity) {
    if (capacity > capacity_) capacity_ = capacity;
  }
  const std::vector<PotionId>& held() const { return held_; }
  std::optional<PotionId> pending() const { return pending_; }

  // 战斗外逐瓶展示，满栏仍可展示。仅满栏时可指定替换下标；领取失败保留原选择。
  bool Offer(PotionId id);
  // 兼容旧存档中已锁定的饮品掉落、商店商品；新奖励不可调用。
  bool OfferSaved(PotionId id);
  PotionResult Take(std::optional<std::size_t> replace = std::nullopt);
  bool Skip();

  // 只有局外白名单可用；补满药水须用房主随机流，其他药水不读取它。
  bool UseOutsideBattle(std::size_t slot, int& hp, int& maxHp,
                        battle::DecisionRandom* random = nullptr,
                        bool bark = false);
  int ReviveOutsideBattle(int maxHp, bool bark);
  bool ReplaceBattleContents(
      const std::vector<battle::PotionDefinitionId>& contents);
  // 战斗内药水已由核心实际受理后移除指定槽位；失败不改变库存。
  bool Consume(std::size_t slot);

  // 炼制药水接收外部指定的非特殊品种；仅佳酿能生成一瓶酒。满栏均不留待领记录。
  PotionResult Generate(PotionId id);
  PotionResult GenerateWine();

 private:
  PotionResult Add(PotionId id,
                   std::optional<std::size_t> replace = std::nullopt);

  CardPool character_;
  std::size_t capacity_;
  std::vector<PotionId> held_;
  std::optional<PotionId> pending_;
};

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_POTIONS_POTIONCATALOG_H_
