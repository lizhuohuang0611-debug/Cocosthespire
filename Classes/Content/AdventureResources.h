/***************************************************************************
  文件名称：AdventureResources.h
  功    能：管理席位资源、药水、遗物及事件收益。
  调用关系：AdventureRun、RelicPoolTests、ResourceTests 引用本文件的声明，
            主要使用 Characters、EventRun、RelicPool 中的声明。
  说    明：具体实现位于 AdventureResources.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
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
/***************************************************************************
  类型名称：AdventureSeat
  功    能：保存冒险席位相关的玩家、角色、先古遗物。
  说    明：包含 player、character、ancient、hasUncommonRelic 字段。
 ***************************************************************************/
struct AdventureSeat {
  battle::PlayerId player;
  battle::CharacterDefinitionId character;
  std::optional<AncientResult> ancient;
  bool hasUncommonRelic = true;  // 房主可额外禁用；实际资格还要检查本人未见池。
};

/***************************************************************************
  类型名称：PendingBenefit
  功    能：保存待处理收益相关的事件、选项、请求。
  说    明：包含 event、option、request、remaining 字段。
 ***************************************************************************/
struct PendingBenefit {
  EventId event;
  std::size_t option;
  EventRequest request;
  unsigned remaining = 1;
};

/***************************************************************************
  类型名称：PotionRewardSource
  功    能：区分药水奖励来源的取值。
  说    明：取值包括 Starting、Map、Event、Battle、Relic。
 ***************************************************************************/
enum class PotionRewardSource : std::uint8_t {
  Starting = 1,
  Map,
  Event,
  Battle,
  Relic
};

/***************************************************************************
  类型名称：SeatAssets
  功    能：保存席位资源相关的角色、遗物、药水槽位。
  说    明：通过 QueuePotionDrop、AddRelic、TradeIn 提供相关操作。
 ***************************************************************************/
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
  /***************************************************************************
    函数名称：QueuePotionDrop
    功    能：队列药水掉落。
    输入参数：id：药水编号；source：操作来源。
    返 回 值：无。
    说    明：由 SeatAssets 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void QueuePotionDrop(PotionId id, PotionRewardSource source);
  bool showingDrop = false;
  bool lizardTailSpent = false;
  std::uint32_t potionRolls = 0;
  int nextBattleEnergy = 0,
      nextBattleDraw = 0;  // 上一战的斩杀收益，入场只读，终局替换。
  /***************************************************************************
    函数名称：AddRelic
    功    能：添加遗物。
    输入参数：id：遗物定义编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 SeatAssets 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool AddRelic(battle::RelicDefinitionId id);
  /***************************************************************************
    函数名称：TradeIn
    功    能：交易中的。
    输入参数：id：遗物定义编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 SeatAssets 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool TradeIn(battle::RelicDefinitionId id);
};

/***************************************************************************
  类型名称：CampAction
  功    能：区分火堆行为的取值。
  说    明：取值包括 Rest、Upgrade、Remove。
 ***************************************************************************/
enum class CampAction { Rest, Upgrade, Remove };

// 只在房间交界持有永久记录。事件用 EventPlayer 的只读视图进行资格和目标检查。
/***************************************************************************
  类型名称：AdventureResources
  功    能：管理席位资源、药水、遗物及事件收益。
  说    明：通过 Players、Assets、Ready 提供相关操作。
 ***************************************************************************/
class AdventureResources {
 public:
  /***************************************************************************
    函数名称：AdventureResources
    功    能：初始化 AdventureResources 对象，接收席位、种子。
    输入参数：seats：各席位的角色和初始资源；seed：用于复现随机序列的种子，默认为 0。
    返 回 值：无。
    说    明：由 AdventureResources 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  explicit AdventureResources(const std::vector<AdventureSeat>& seats,
                              std::uint64_t seed = 0);
  /***************************************************************************
    函数名称：Players
    功    能：计算玩家冒险数据列表中的读取玩家。
    输入参数：无。
    返 回 值：玩家冒险数据列表的引用。
    说    明：直接访问成员 players_。
   ***************************************************************************/
  const std::vector<EventPlayer>& Players() const { return players_; }
  /***************************************************************************
    函数名称：Assets
    功    能：查询指定席位的局外资源。
    输入参数：player：玩家身份。
    返 回 值：指向席位资源的只读指针，未找到时返回 nullptr。
    说    明：资源存放在按玩家编号索引的容器中。
   ***************************************************************************/
  const SeatAssets* Assets(battle::PlayerId player) const;
  /***************************************************************************
    函数名称：Ready
    功    能：计算标志中的准备状态。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 AdventureResources 当前保存的数据。
   ***************************************************************************/
  bool Ready() const;
  // 房主提供已经确定的药水编号；库存层核对品质、来源、角色和领取权，不用残缺池补发。
  /***************************************************************************
    函数名称：NextPotion
    功    能：取得下一项药水。
    输入参数：player：玩家身份。
    返 回 值：稀有度，未取得结果时为空。
    说    明：查询 AdventureResources 当前保存的数据。
   ***************************************************************************/
  std::optional<Rarity> NextPotion(battle::PlayerId player) const;
  /***************************************************************************
    函数名称：OfferPotion
    功    能：候选奖励药水。
    输入参数：player：玩家身份；id：药水编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureResources 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool OfferPotion(battle::PlayerId player, PotionId id);
  /***************************************************************************
    函数名称：ResolvePotion
    功    能：结算药水。
    输入参数：player：玩家身份；take：是否领取奖励；replacement：用于替换的条目，
              默认为 std::nullopt。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureResources 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ResolvePotion(battle::PlayerId player, bool take,
                     std::optional<std::size_t> replacement = std::nullopt);

  // 先在副本结算整队，成功后才提交房间和个人记录。不能传入自造的 EventResult。
  /***************************************************************************
    函数名称：SettleEvent
    功    能：结算事件。
    输入参数：rooms：房间进度；targets：按选择顺序提供的目标集合，默认为 {}；
              tradeIns：本次交易交出的遗物，默认为 {}。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 AdventureResources 当前保存的数据。
   ***************************************************************************/
  bool SettleEvent(EventRun& rooms, const EventTargets& targets = {},
                   const EventRelicTargets& tradeIns = {});
  /***************************************************************************
    函数名称：EventOffer
    功    能：取得事件候选奖励。
    输入参数：event：当前事件；player：玩家身份；group：当前处理的组号。
    返 回 值：牌组条目列表指针。
    说    明：查询 AdventureResources 当前保存的数据。
   ***************************************************************************/
  const std::vector<battle::DeckEntry>* EventOffer(EventId event,
                                                   battle::PlayerId player,
                                                   std::size_t group) const;
  /***************************************************************************
    函数名称：ChooseEventCard
    功    能：选择事件牌。
    输入参数：event：当前事件；player：玩家身份；group：当前处理的组号；selected：已选中的条目。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureResources 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ChooseEventCard(EventId event, battle::PlayerId player,
                       std::size_t group, std::optional<std::size_t> selected);

  // 必须实际抵达火堆，入场效果与每个人的三选一分别结算。
  /***************************************************************************
    函数名称：ArriveCampfire
    功    能：到达火堆。
    输入参数：rooms：房间进度。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureResources 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ArriveCampfire(const EventRun& rooms);
  /***************************************************************************
    函数名称：UseCampfire
    功    能：使用火堆。
    输入参数：rooms：房间进度；player：玩家身份；action：选择的火堆操作；target：目标条目的下标，
              默认为 std::nullopt。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureResources 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool UseCampfire(const EventRun& rooms, battle::PlayerId player,
                   CampAction action,
                   std::optional<std::size_t> target = std::nullopt);

 private:
  friend class AdventureRun;
  friend struct SaveLoadAccess;
  /***************************************************************************
    函数名称：AdventureResources
    功    能：初始化 AdventureResources 对象。
    输入参数：无。
    返 回 值：无。
    说    明：由编译器生成默认实现。
   ***************************************************************************/
  AdventureResources() = default;
  /***************************************************************************
    类型名称：RoomKey
    功    能：为房间键定义类型别名。
    说    明：对应 std::pair<int, MapNodeId>，用于游戏内容中的房间键。
   ***************************************************************************/
  using RoomKey = std::pair<int, MapNodeId>;
  /***************************************************************************
    类型名称：OfferKey
    功    能：为候选奖励键定义类型别名。
    说    明：对应 std::pair<battle::PlayerId, std::size_t>，
              用于游戏内容中的候选奖励键。
   ***************************************************************************/
  using OfferKey = std::pair<battle::PlayerId, std::size_t>;
  /***************************************************************************
    函数名称：Find
    功    能：获取玩家冒险数据。
    输入参数：player：玩家身份。
    返 回 值：玩家冒险数据指针。
    说    明：查询 AdventureResources 当前保存的数据。
   ***************************************************************************/
  EventPlayer* Find(battle::PlayerId player);
  /***************************************************************************
    函数名称：Apply
    功    能：应用。
    输入参数：result：上一步的处理结果。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureResources 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool Apply(const EventResult& result);
  /***************************************************************************
    函数名称：OnCardAdded
    功    能：处理牌新增时的回调。
    输入参数：player：玩家冒险数据，通过引用传入；assets：席位持有的资源；card：牌组条目。
    返 回 值：无。
    说    明：由 AdventureResources 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  static void OnCardAdded(EventPlayer& player, SeatAssets& assets,
                          battle::DeckEntry& card);
  /***************************************************************************
    函数名称：GainRegularRelic
    功    能：获得常规遗物。
    输入参数：player：玩家冒险数据，通过引用传入；assets：席位持有的资源；id：遗物定义编号；
              random：用于候选抽取的随机源。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureResources 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static bool GainRegularRelic(EventPlayer& player, SeatAssets& assets,
                               battle::RelicDefinitionId id,
                               battle::DecisionRandom& random);
  /***************************************************************************
    函数名称：OpenRelics
    功    能：计算遗物奖励候选中的打开遗物。
    输入参数：rooms：房间进度；player：玩家身份；source：操作来源。
    返 回 值：遗物候选及价格指针。
    说    明：由 AdventureResources 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  const RelicOffer* OpenRelics(const EventRun& rooms, battle::PlayerId player,
                               RelicRoom source);
  /***************************************************************************
    函数名称：ChooseRelic
    功    能：选择遗物。
    输入参数：player：玩家身份；room：房间标识；slot：目标槽位的索引；
              copyTarget：复制操作选择的目标牌下标。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureResources 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ChooseRelic(battle::PlayerId player, RoomKey room,
                   std::optional<std::size_t> slot,
                   std::optional<std::size_t> copyTarget);
  /***************************************************************************
    函数名称：RefreshEventRelics
    功    能：刷新事件遗物。
    输入参数：stage：当前章节；floor：地图楼层。
    返 回 值：无。
    说    明：由 AdventureResources 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RefreshEventRelics(int stage, int floor);
  /***************************************************************************
    函数名称：EnterMap
    功    能：进入地图。
    输入参数：stage：当前章节。
    返 回 值：无。
    说    明：由 AdventureResources 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void EnterMap(int stage);
  /***************************************************************************
    函数名称：NextPotionSource
    功    能：取得下一项药水来源。
    输入参数：player：玩家身份。
    返 回 值：药水奖励来源，未取得结果时为空。
    说    明：查询 AdventureResources 当前保存的数据。
   ***************************************************************************/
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
