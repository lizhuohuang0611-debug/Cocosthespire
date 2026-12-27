#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BOSSREWARDS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BOSSREWARDS_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "Content/CardCatalog.h"
#include "Content/StageBoss.h"

namespace cts::content {

constexpr battle::RelicDefinitionId BossRelicId(StageBoss boss,
                                                std::uint8_t slot) {
  return battle::RelicDefinitionId{
      2000u + static_cast<std::uint32_t>(boss) * 10u + slot};
}

constexpr battle::RelicDefinitionId GeneralBossRelicId(std::uint8_t number) {
  return battle::RelicDefinitionId{3000u + number};
}

// 按展示顺序分栏。设计目录不向战斗核心发布 RelicDefinition。
enum class BossRelicPool { Costly, Free, Exclusive };
struct BossRelicInfo {
  battle::RelicDefinitionId id;
  std::string_view name;
  BossRelicPool pool;
  std::optional<StageBoss> boss;
};
const std::array<BossRelicInfo, 36>& BossRelicCatalog();
const BossRelicInfo* FindBossRelicInfo(battle::RelicDefinitionId id);

struct BossRewardPreview {
  int gold = 50;
  int rareCardChoices = 3;
  bool canSkipCard = true;
  bool healToFull = true;
};

struct BossCardOffer {
  StageBoss boss;
  std::vector<battle::DeckEntry> choices;
  bool resolved = false;
  std::optional<std::size_t> selected;  // 已结算但未选择即为跳过。
};

struct BossStampTarget {
  std::size_t index;
  battle::DeckEntry original;
};

struct BossRelicOffer {
  StageBoss boss;
  std::array<battle::RelicDefinitionId, 3> relics;  // 有代价、无代价、本场专属
  std::vector<battle::CardDefinitionId> stampTargets;  // 存档中的已发定义白名单
  std::optional<battle::RelicDefinitionId> selected;
  // 当前会话的原始下标及形态。读档后从首领奖励锁定的永久牌组重建。
  std::optional<std::vector<BossStampTarget>> stampSlots;

  std::vector<std::size_t> ValidStampSlots(
      const std::vector<battle::DeckEntry>& deck) const;
};

// 原牌和新增副本共享的最终形态；非法或无法升级的牌返回空。
std::optional<battle::DeckEntry> BossStampForm(battle::DeckEntry entry);

struct BossRelicChoice {
  battle::RelicDefinitionId relic;
  std::optional<battle::DeckEntry>
      upgradedCopy;  // 印章将此形态写回原牌，并另加一张
};

// 每局每位玩家各持一份记录并传入自己的奖励随机流。不改写牌组、生命或金币。
class BossRewards {
 public:
  friend struct SaveLoadAccess;
  // 先预览阶段基础奖励，选取或跳过稀有牌后再用最新永久牌组打开遗物栏。
  std::optional<BossRewardPreview> Preview(StageBoss boss) const;
  // 完整设计池预览，不代表每张牌均已发布。P5B 实机选牌由 AdventureContent
  // 缓存并写回，成功后直接用最新永久牌组调用 Open，不再重复生成本组预览。
  const BossCardOffer* OpenCards(StageBoss boss, CardPool character,
                                 bool multiplayer,
                                 battle::DecisionRandom& random);
  // 仅确认预览记录；Pending 拒绝且不锁定，nullopt 跳过。此接口不负责永久写回。
  bool ResolveCards(StageBoss boss, std::optional<std::size_t> index);
  // 若稀有选牌由外部完成，可直接 Open；本模块已生成候选时必须先 ResolveCards。
  // unavailable 供上层排除其他已确定无法生效的条目。缺栏则不抽、不留记录。
  const BossRelicOffer* Open(
      StageBoss boss, const std::vector<battle::DeckEntry>& deck,
      battle::DecisionRandom& random,
      const std::vector<battle::RelicDefinitionId>& unavailable = {});
  bool HasSeen(battle::RelicDefinitionId id) const;
  const BossRelicOffer* Issued(StageBoss boss) const;
  // 仅首次合法确认返回结果。印章必须指定已发布的永久牌组下标及当前牌组。
  std::optional<BossRelicChoice> Choose(
      StageBoss boss, battle::RelicDefinitionId relic,
      const std::vector<battle::DeckEntry>& deck = {},
      std::optional<std::size_t> stampTarget = std::nullopt);

 private:
  std::optional<std::size_t> StageIndex(StageBoss boss) const;
  std::array<std::optional<BossCardOffer>, 3> cards_{};
  std::array<std::optional<BossRelicOffer>, 3> history_{};
};

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_BOSSREWARDS_H_
