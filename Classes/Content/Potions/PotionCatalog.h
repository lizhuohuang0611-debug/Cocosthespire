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
  DuplicationPotion = 401, DistilledChaos = 402, IronHeartPotion = 403, RevivalPotion = 404
};

struct PotionInfo {
  PotionId id;
  std::string_view name;
  std::optional<CardPool> character;  // 空表示通用。
  std::optional<Rarity> rarity;       // 空表示品质未定；Special 仅限指定来源生成。
  std::string_view effect;            // 设计摘要，不代表已能使用。
};

const PotionInfo* FindPotionInfo(PotionId id);
const std::vector<PotionInfo>& PotionCatalog();
// 仅核对已定品质的设计条目。通用池尚不完整，不可据此进行正式随机抽取。
std::vector<PotionId> PotionCandidates(CardPool character, Rarity rarity);

enum class PotionResult { Added, Replaced, Full, Blocked, Invalid };

// 每人一份，由上层传入实际容量和禁得状态。只接收已指定的品种，不抽取、不结算使用效果。
class PotionInventory {
 public:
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
