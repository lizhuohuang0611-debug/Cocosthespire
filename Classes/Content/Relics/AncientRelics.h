#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_ANCIENTRELICS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_ANCIENTRELICS_H_

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

#include "Content/CardCatalog.h"

namespace cts::content {

// 局外设计身份，不向战斗注册表发布空钩子。
namespace ancient {
inline constexpr battle::RelicDefinitionId A01{1101}, A02{1102}, A03{1103},
    A04{1104}, A05{1105}, A06{1106}, A07{1107}, A08{1108}, B01{1201}, B02{1202},
    B03{1203}, B04{1204}, B05{1205}, B06{1206}, B07{1207}, B08{1208}, C01{1301},
    C02{1302}, C03{1303}, C04{1304}, C05{1305}, C06{1306}, C07{1307}, C08{1308};
}  // namespace ancient

struct AncientInfo {
  battle::RelicDefinitionId id;
  std::string_view name;
  std::string_view effect;
  int hpCost = 0;
  int maxHpCost = 0;
  std::size_t starterCount = 0;  // 需要手动指定的初始牌实例数。
  bool HasCost() const { return hpCost != 0 || maxHpCost != 0; }
};

using AncientPool = std::array<AncientInfo, 8>;
const std::array<AncientPool, 3>& AncientPools();  // A、B、C，按编号排序。

// 由调用方提供当前玩家尚未见过的通用及本角色常规遗物，不含专属来源和占位物。
struct RegularRelicCandidate {
  battle::RelicDefinitionId id;
  Rarity rarity;
};

struct AncientPreview {
  std::array<AncientInfo, 3> candidates;
  // 以下只属于 A 项。Draw 保留设计目录；DrawPlayable 保证展示的形态可执行。
  std::vector<battle::DeckEntry> gifts;
  std::vector<std::array<battle::DeckEntry, 3>> groups;
  std::optional<battle::RelicDefinitionId>
      shownRelic;  // A02 首次展示即由外部移出，与确认无关。
  bool CanSkipGroups() const {
    return candidates[0].id == ancient::A01 || candidates[0].id == ancient::A05;
  }
};

struct AncientChoice {
  battle::RelicDefinitionId id;
  std::vector<std::size_t> starters{};  // StarterDeck 原始下标；B05 先删后变。
  std::vector<std::optional<std::size_t>>
      picks{};  // 每组一个下标；仅 A01、A05 可用 nullopt 跳过。
};

struct AncientResult {
  battle::RelicDefinitionId id;
  std::vector<battle::DeckEntry> deck;
  int hp;
  int maxHp;
  int goldBonus = 0;
  int extraPotionSlots = 0;
  std::optional<Rarity>
      potionRequest{};  // 仅请求品质；种类、满栏处理由外部负责。
  std::optional<battle::RelicDefinitionId> gainedRelic{};
  // 即使最终选择了 B 或 C，A02 已展示的常规遗物也要从本人的后续池移出。
  std::optional<battle::RelicDefinitionId> shownRelic{};
  bool HasPlayableDeck() const;  // 只检查卡牌形态，不代表整场战斗已可装配。
};

// 每位玩家独立保存一份。仅计算结果值，不改永久记录、战斗或随机源以外的外部状态。
class AncientOffer {
 public:
  AncientOffer(AncientOffer&&) = default;
  AncientOffer& operator=(AncientOffer&&) = default;
  // 正式开局要求初始牌组可执行，先按原序排除无法兑现的选项再抽取。
  // A02 按本人角色从已接入的常规池预览；成功确认的牌组保证 HasPlayableDeck()。
  static std::optional<AncientOffer> DrawPlayable(
      CardPool character, bool multiplayer, battle::DecisionRandom& random);
  // 显式注入候选供设计预览或已有池使用；A02 空池不重抽、不补占位。
  static std::optional<AncientOffer> Draw(
      CardPool character, bool multiplayer, battle::DecisionRandom& random,
      const std::vector<RegularRelicCandidate>& regular = {});
  const AncientPreview& preview() const { return preview_; }
  const std::vector<battle::DeckEntry>& starters() const { return starters_; }
  // 确认预检不掷骰；非候选、参数错误、代价致死或已确认均拒绝。
  bool CanConfirm(const AncientChoice& choice, int hp, int maxHp) const;
  // 成功一次后仍可查看原预览。
  std::optional<AncientResult> Confirm(const AncientChoice& choice, int hp,
                                       int maxHp,
                                       battle::DecisionRandom& random);

 private:
  AncientOffer(CardPool character, bool multiplayer, bool playable);
  bool Prepare(battle::DecisionRandom& random,
               const std::vector<RegularRelicCandidate>& regular);
  CardPool character_;
  bool multiplayer_;
  bool playable_;
  std::vector<battle::DeckEntry> starters_;
  AncientPreview preview_{};
};

// 由外部在对应节点结算一次；事件内的普通战斗同样传 NormalVictory。
enum class AncientEvent {
  NormalVictory,
  EliteVictory,
  StageBossVictory,
  FinalBossVictory,
  RegularChest,
  Rest,
  Other
};
struct AncientBonus {
  int gold = 0;
  int maxHp = 0;
};
AncientBonus AncientEventBonus(battle::RelicDefinitionId id,
                               AncientEvent event);
std::optional<int> AncientRemovalPrice(battle::RelicDefinitionId id,
                                       int priorPurchases);
std::optional<Rarity> AncientMapPotion(battle::RelicDefinitionId id,
                                       int mapNumber, bool firstEntry);

// 仅 C03 开启常规宝箱时调用。两件展示后均移出、至多领一件由调用方处理。
// 缺品质时按剩余权重抽取，常规池全部耗尽时用可重复的占位遗物。
std::optional<std::array<battle::RelicDefinitionId, 2>> DrawC03Chest(
    const std::vector<RegularRelicCandidate>& regular,
    battle::DecisionRandom& random);

struct AncientCardReward {
  std::vector<battle::DeckEntry> cards;
  bool pendingOnSkip;
  bool pendingOnTake;
};
// 接收已按正常品质生成的候选。调用方按领取/跳过结果保留对应的个人标记。
AncientCardReward PrepareAncientReward(battle::RelicDefinitionId id,
                                       AncientEvent event, bool pending,
                                       std::vector<battle::DeckEntry> cards);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_ANCIENTRELICS_H_
