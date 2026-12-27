#ifndef COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURERESOURCES_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURERESOURCES_H_

#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Content/Characters.h"
#include "Content/Events/EventRun.h"
#include "Content/Relics/RelicPool.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Shop.h"
#include "Content/Potions/PotionCatalog.h"

namespace cts::content {

// 只接收房主确认后的开局结果，不接收客户端传来的余额或奖励内容。
struct AdventureSeat {
  battle::PlayerId player;
  battle::CharacterDefinitionId character;
  std::optional<AncientResult> ancient;
  bool hasUncommonRelic = true;  // 房主可额外禁用；实际资格还要检查本人未见池。
};

struct PendingBenefit {
  EventId event;
  std::size_t option;
  EventRequest request;
  unsigned remaining = 1;
};

enum class PotionRewardSource : std::uint8_t {
  Starting = 1,
  Map,
  Event,
  Battle,
  Relic
};

struct SeatAssets {
  battle::CharacterDefinitionId character;
  std::set<battle::RelicDefinitionId> relics;
  int potionSlots = 3;
  std::optional<Rarity> startingPotion;
  std::vector<PendingBenefit> pending;
  PotionInventory potions{CardPool::Special};
  std::vector<Rarity> mapPotions;
  RelicPool pool;
  int placeholders = 0;
  int newCards = 0;  // 五轮书：上次触发后实际入组数，不含旧牌升级或变化。
  bool upgradeNextReward = false;
  bool spentInShop = false;
  std::set<std::pair<int, MapNodeId>> removalShops;
  std::map<std::pair<int, MapNodeId>, RelicOffer> relicOffers;
  std::vector<battle::RelicDefinitionId> acquisitionOrder;
  BossRewards bosses;
  std::map<std::pair<int, MapNodeId>, ShopStock> shops;
  std::vector<PotionId> drops;  // 掉落时已锁定品种，不在领取时重抽。
  // 仅当前冒险需要精确归因。旧单机存档沿用通用奖励流程，保留队列布局和待处理队首。
  std::vector<std::optional<PotionRewardSource>> dropSources;
  void QueuePotionDrop(PotionId id, PotionRewardSource source);
  bool showingDrop = false;
  bool lizardTailSpent = false;
  std::uint32_t potionRolls = 0;
  int nextBattleEnergy = 0,
      nextBattleDraw = 0;  // 上一战的斩杀收益，入场只读，终局替换。
  bool AddRelic(battle::RelicDefinitionId id);
  bool TradeIn(battle::RelicDefinitionId id);
};

enum class CampAction { Rest, Upgrade, Remove };

// 只在房间交界持有永久记录。事件用 EventPlayer 的只读视图进行资格和目标检查。
class AdventureResources {
 public:
  explicit AdventureResources(const std::vector<AdventureSeat>& seats,
                              std::uint64_t seed = 0);
  const std::vector<EventPlayer>& Players() const { return players_; }
  const SeatAssets* Assets(battle::PlayerId player) const;
  bool Ready() const;
  // 房主提供已经确定的药水编号；库存层核对品质、来源、角色和领取权，不用残缺池补发。
  std::optional<Rarity> NextPotion(battle::PlayerId player) const;
  bool OfferPotion(battle::PlayerId player, PotionId id);
  bool ResolvePotion(battle::PlayerId player, bool take,
                     std::optional<std::size_t> replacement = std::nullopt);

  // 先在副本结算整队，成功后才提交房间和个人记录。不能传入自造的 EventResult。
  bool SettleEvent(EventRun& rooms, const EventTargets& targets = {},
                   const EventRelicTargets& tradeIns = {});
  const std::vector<battle::DeckEntry>* EventOffer(EventId event,
                                                   battle::PlayerId player,
                                                   std::size_t group) const;
  bool ChooseEventCard(EventId event, battle::PlayerId player,
                       std::size_t group, std::optional<std::size_t> selected);

  // 必须实际抵达火堆，入场效果与每个人的三选一分别结算。
  bool ArriveCampfire(const EventRun& rooms);
  bool UseCampfire(const EventRun& rooms, battle::PlayerId player,
                   CampAction action,
                   std::optional<std::size_t> target = std::nullopt);

 private:
  friend class AdventureRun;
  friend struct SaveLoadAccess;
  AdventureResources() = default;
  using RoomKey = std::pair<int, MapNodeId>;
  using OfferKey = std::pair<battle::PlayerId, std::size_t>;
  EventPlayer* Find(battle::PlayerId player);
  bool Apply(const EventResult& result);
  static void OnCardAdded(EventPlayer& player, SeatAssets& assets,
                          battle::DeckEntry& card);
  static bool GainRegularRelic(EventPlayer& player, SeatAssets& assets,
                               battle::RelicDefinitionId id,
                               battle::DecisionRandom& random);
  const RelicOffer* OpenRelics(const EventRun& rooms, battle::PlayerId player,
                               RelicRoom source);
  bool ChooseRelic(battle::PlayerId player, RoomKey room,
                   std::optional<std::size_t> slot,
                   std::optional<std::size_t> copyTarget);
  void RefreshEventRelics(int stage, int floor);
  void EnterMap(int stage);
  std::optional<PotionRewardSource> NextPotionSource(
      battle::PlayerId player) const;
  std::uint64_t seed_;
  std::set<battle::PlayerId> disabledUncommon_;
  std::vector<EventPlayer> players_;
  std::map<battle::PlayerId, SeatAssets> assets_;
  std::set<EventId> settled_;
  std::optional<EventId> offering_;
  std::map<OfferKey, std::vector<battle::DeckEntry>> offers_;
  std::set<RoomKey> visitedCamps_;
  std::optional<RoomKey> camp_;
  std::set<battle::PlayerId> campChoices_;
};

}  // namespace cts::content
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURERESOURCES_H_
