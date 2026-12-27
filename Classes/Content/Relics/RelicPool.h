#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICPOOL_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICPOOL_H_

#include <set>
#include <vector>

#include "Content/Relics/AncientRelics.h"
#include "Content/Relics/RelicCatalog.h"

namespace cts::content {

using RelicSet = std::set<battle::RelicDefinitionId>;
enum class RelicRoom { Elite, Chest, Shop, UncommonEvent, CommonEvent };

// 只允许交出移除后不需要回滚一次性收益、栏位或独立计数的常规遗物。
bool CanTradeInRelic(battle::RelicDefinitionId id);

// 目录用于预览/平衡核对，正式冒险只从已实现效果的子集中抽取。
enum class RelicScope { Playable, Design };
struct RelicContext {
  CardPool character;
  const std::vector<battle::DeckEntry>& deck;
  const RelicSet& owned;
  int stage = 1;
  bool futureElite = true;
  bool futureCamp = true;
  bool futureShop = true;
  bool canGainGold = true;
  bool canGainPotion = true;
  bool spentInShop = false;
};

struct RelicSlot {
  battle::RelicDefinitionId id;
  int price = 0;  // 未打折的锁定价；非商店为 0。
  bool taken = false;
  int Price(bool membership) const;
};
struct RelicOffer {
  RelicRoom room;
  std::vector<RelicSlot> slots;
  bool closed = false;
};

bool HasRelicEffect(battle::RelicDefinitionId id);
bool CanCopyRelicDeckCard(const battle::DeckEntry& entry);
int ShopPrice(int price, bool membership, bool halfPriceCard = false);

// 每人每局独立保存。展示即移出，持有及生效由 AdventureResources 在确认后处理。
class RelicPool {
 public:
  friend struct SaveLoadAccess;
  bool Seen(battle::RelicDefinitionId id) const { return seen_.count(id) != 0; }
  void MarkShown(battle::RelicDefinitionId id);
  std::vector<RegularRelicCandidate> Candidates(
      const RelicContext& context, RelicSource source,
      RelicScope scope = RelicScope::Playable) const;
  bool HasUncommon(const RelicContext& context) const;
  std::optional<RelicOffer> Draw(RelicRoom room, const RelicContext& context,
                                 battle::DecisionRandom& random,
                                 RelicScope scope = RelicScope::Playable);

 private:
  RelicSet seen_;
};

// 对同一批候选逐件无放回抽取。某品质为空时只按剩余品质的原权重归一。
std::optional<battle::RelicDefinitionId> DrawRegularRelic(
    RelicRoom room, const std::vector<RegularRelicCandidate>& candidates,
    battle::DecisionRandom& random);

}  // namespace cts::content
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_RELICS_RELICPOOL_H_
