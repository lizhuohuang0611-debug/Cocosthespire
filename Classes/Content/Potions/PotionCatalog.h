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
  BloodPotion = 101, Ashwater = 102, SoldiersStew = 103,
  PoisonPotion = 201, CunningPotion = 202, GhostInAJar = 203,
  BottleOfWine = 301, FocusTincture = 302,
  DuplicationPotion = 401, DistilledChaos = 402, IronHeartPotion = 403, RevivalPotion = 404,
  DewTonic = 405, SpringTonic = 406, SunriseTonic = 407
};

struct PotionInfo {
  PotionId id;
  std::string_view name;
  std::optional<CardPool> character;  // 空表示通用。
  std::optional<Rarity> rarity;       // 空表示品质未定；Special 仅限指定来源生成。
  std::string_view effect;            // 设计摘要，不代表已能使用。
  int outsideBattleHeal = 0;          // 正值表示已实现的局外固定治疗。
  int outsideBattleHealPercent = 0;   // 正值表示按最大生命百分比治疗（鲜血药水）。
};

const PotionInfo* FindPotionInfo(PotionId id);
const std::vector<PotionInfo>& PotionCatalog();
// 已定常规品质的设计候选，包含尚未实现的角色药水。实机随机供给使用 RollPotion。
std::vector<PotionId> PotionCandidates(CardPool character, Rarity rarity);
// 已接入战斗内使用的药水定义；局外治疗或未接入的品种返回空。
const battle::PotionDefinition* FindPotionBattleDefinition(battle::PotionDefinitionId id);
// 药水内容规则（鲜血药水按最大生命百分比治疗）。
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
  void ExpandTo(std::size_t capacity) { if (capacity > capacity_) capacity_ = capacity; }
  const std::vector<PotionId>& held() const { return held_; }
  std::optional<PotionId> pending() const { return pending_; }

  // 战斗外逐瓶展示，满栏仍可展示。仅满栏时可指定替换下标；领取失败保留原选择。
  bool Offer(PotionId id);
  PotionResult Take(std::optional<std::size_t> replace = std::nullopt);
  bool Skip();

  // 只在存活且实际恢复生命时消耗指定槽位；禁得不禁用，不改变待领取品种。
  bool UseOutsideBattle(std::size_t slot, int& hp, int& maxHp);
  // 战斗内药水已由核心实际受理后移除指定槽位；失败不改变库存。
  bool Consume(std::size_t slot);

  // 炼制药水接收外部指定的非特殊品种；仅佳酿能生成一瓶酒。满栏均不留待领记录。
  PotionResult Generate(PotionId id);
  PotionResult GenerateWine();

 private:
  PotionResult Add(PotionId id, std::optional<std::size_t> replace = std::nullopt);

  CardPool character_;
  std::size_t capacity_;
  std::vector<PotionId> held_;
  std::optional<PotionId> pending_;
};

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_POTIONS_POTIONCATALOG_H_
