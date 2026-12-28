/***************************************************************************
  文件名称：OnlineAdventure.h
  功    能：声明用于处理联机冒险操作、房间进度和玩家资源同步的接口和数据类型。
  调用关系：OnlineLobby持有OnlineAdventureFlow并在收到动作/广播状态时调用。
  说    明：所有永久资源、地图、投票和奖励都由房主持有的AdventureRun决定，
            访客只提交动作并显示房主广播的只读视图。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_ADVENTURE_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_ADVENTURE_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "Content/AdventureRun.h"
#include "Content/RunStatistics.h"
#include "Protocol/WireTypes.h"

namespace cts::network {

/***************************************************************************
  类型名称：OnlineAdventurePhase
  功    能：区分联机冒险阶段的取值。
  说    明：取值包括 Map、Battle、RewardCards、RewardRelic、RewardBossRelic 等。
 ***************************************************************************/
enum class OnlineAdventurePhase : std::uint8_t {
  Map = 0,
  Battle,
  RewardCards,
  RewardRelic,
  RewardBossRelic,
  Campfire,
  Event,
  EventCards,
  Chest,
  Shop,
  Finished,
  Defeat,
  CharacterSelect,
  AncientSelect,
  RouteDraw,
  RewardPotion
};

/***************************************************************************
  类型名称：OnlineAdventureActionType
  功    能：区分联机冒险行为类型的取值。
  说    明：取值包括 MapVote、ChooseCard、ChooseRelic、ChooseBossRelic、Camp 等。
 ***************************************************************************/
enum class OnlineAdventureActionType : std::uint8_t {
  MapVote = 0,
  ChooseCard,
  ChooseRelic,
  ChooseBossRelic,
  Camp,
  EventVote,
  EventCard,
  ShopBuyRelic,
  ShopBuyCard,
  ShopBuyPotion,
  ShopRemoveCard,
  LeaveRoom,
  ChooseCharacter,
  ConfirmCharacter,
  ChooseAncient,
  ConfirmAncient,
  SelectAncientStarter,
  SelectAncientCard,
  ConfirmEventTargets,
  ConfirmBossRelicTargets,
  ChoosePotionReward,
  UseAdventurePotion,
  DiscardAdventurePotion
};

/***************************************************************************
  类型名称：OnlineAdventureAction
  功    能：封装联机冒险的执行步骤。
  说    明：包含 type、arg、arg2、requestId、targets 等字段。
 ***************************************************************************/
struct OnlineAdventureAction {
  OnlineAdventureActionType type = OnlineAdventureActionType::MapVote;
  int arg = -1;
  // 首领遗物 B04-3 使用拥有者的牌组下标，其余填 -1。
  // T23 第二轮投票回传 eventGroup（1），首轮填 -1。
  // T27 事件投票中，操作 0 指定遗物定义编号，操作 1 以 -1 表示离开。
  // 购买遗物时 arg 表示商品位置，仅 SH04 用 arg2 指定自己的牌组下标。
  int arg2 = -1;
  std::uint64_t requestId = 0;
  std::vector<std::size_t> targets{};
  // 库存标记绑定席位与房间。使用或丢弃时 arg 为位置，arg2 为预期编号。
  // 奖励中 arg 为 -2 表示跳过，-1 表示领取，其他值为替换位置。arg2 填 -1。
  std::uint64_t potionToken = 0;
};

/***************************************************************************
  类型名称：OnlineCardRef
  功    能：保存联机牌引用相关的定义、升级。
  说    明：包含 definition、upgraded 字段。
 ***************************************************************************/
struct OnlineCardRef {
  std::uint32_t definition = 0;
  bool upgraded = false;
};

/***************************************************************************
  类型名称：OnlineRelicChoiceView
  功    能：提供联机遗物选择的读取视图。
  说    明：包含 id、price、taken 字段。
 ***************************************************************************/
struct OnlineRelicChoiceView {
  std::uint64_t id = 0;
  int price = 0;
  bool taken = false;
};

/***************************************************************************
  类型名称：OnlineShopCardView
  功    能：提供联机商店牌的读取视图。
  说    明：包含 card、price、sold 字段。
 ***************************************************************************/
struct OnlineShopCardView {
  OnlineCardRef card;
  int price = 0;
  bool sold = false;
};

/***************************************************************************
  类型名称：OnlineShopPotionView
  功    能：提供联机商店药水的读取视图。
  说    明：包含 potion、price、sold 字段。
 ***************************************************************************/
struct OnlineShopPotionView {
  std::uint32_t potion = 0;
  int price = 0;
  bool sold = false;
};

/***************************************************************************
  类型名称：OnlineAncientChoiceView
  功    能：提供联机先古遗物选择的读取视图。
  说    明：包含 id、name、effect、hpCost、maxHpCost 等字段。
 ***************************************************************************/
struct OnlineAncientChoiceView {
  std::uint64_t id = 0;
  std::string name;
  std::string effect;
  int hpCost = 0;
  int maxHpCost = 0;
  int starterCount = 0;
};

/***************************************************************************
  类型名称：OnlineCardNoticeSource
  功    能：区分联机牌提示来源的取值。
  说    明：取值包括 Event、Ancient、BossRelic、ShopRelic。
 ***************************************************************************/
enum class OnlineCardNoticeSource : std::uint8_t {
  Event,
  Ancient,
  BossRelic,
  ShopRelic
};

/***************************************************************************
  类型名称：OnlineEventCardNotice
  功    能：保存联机事件牌提示相关的牌、上一、来源。
  说    明：包含 card、previous、source 字段。
 ***************************************************************************/
struct OnlineEventCardNotice {
  OnlineCardRef card;
  std::optional<OnlineCardRef> previous;
  OnlineCardNoticeSource source = OnlineCardNoticeSource::Event;
};

/***************************************************************************
  类型名称：OnlineCardNoticeHistory
  功    能：为联机牌提示历史定义类型别名。
  说    明：对应 std::array<std::vector<OnlineEventCardNotice>, 2>，
            用于联机中的联机牌提示历史。
 ***************************************************************************/
using OnlineCardNoticeHistory =
    std::array<std::vector<OnlineEventCardNotice>, 2>;

/***************************************************************************
  类型名称：OnlinePlayerAdventureView
  功    能：提供联机玩家冒险的读取视图。
  说    明：包含 player、hp、maxHp、gold、deckSize 等字段。
 ***************************************************************************/
struct OnlinePlayerAdventureView {
  std::uint64_t player = 0;
  int hp = 0;
  int maxHp = 0;
  int gold = 0;
  int deckSize = 0;
  int vote = -1;
  bool done = false;
  std::uint32_t character = 0;
  bool characterConfirmed = false;
  std::uint64_t ancientId = 0;
  bool ancientConfirmed = false;
  int ancientSelection = -1;
  std::vector<OnlineAncientChoiceView> ancientChoices;
  std::vector<std::size_t> ancientStarterTargets;
  std::vector<std::size_t> ancientSelectedStarters;
  std::vector<std::vector<OnlineCardRef>> ancientCardGroups;
  std::vector<int> ancientCardPicks;  // -2 未选，-1 跳过。
  bool ancientCanSkipCardGroups = false;
  bool ancientReady = false;
  std::vector<OnlineCardRef> ancientGifts;
  std::uint64_t ancientShownRelic = 0;
  std::vector<std::uint64_t> relics;
  std::vector<std::uint32_t> potions;
  int potionCapacity = 0;
  bool canGainPotion = false;
  std::uint64_t potionToken = 0;
  std::uint32_t potionReward = 0;  // 0 = no offer for this seat.
  std::optional<cts::content::PotionRewardSource> potionRewardSource;
  std::vector<OnlineCardRef> cards;
  std::vector<OnlineCardRef> deckCards;
  std::vector<OnlineRelicChoiceView> relicChoices;
  std::vector<OnlineShopCardView> shopCards;
  std::vector<OnlineShopPotionView> shopPotions;
  int removalPrice = 0;
  // 未售出的 SH04 对应玩家永久牌组中的具体位置。
  std::vector<int> shopRelicCopyTargets;
  std::vector<cts::battle::RelicDefinitionId> eventTradeCandidates;
  int rewardCardGroup = 0;
  // 本局回执只追加，跳过快照或重建场景也能保留记录。
  std::vector<OnlineEventCardNotice> cardNotices;
  std::vector<std::size_t> bossStampTargets;
  // 权威端发送玩家永久牌组中的准确位置。
  int eventTargetOption = -1;  // -1 means no deck-target prompt for this seat.
  std::size_t eventTargetMin = 0;
  std::size_t eventTargetMax = 0;
  std::vector<std::size_t> eventTargetSlots;
  std::vector<std::size_t> bossEditableTargets;
};

/***************************************************************************
  类型名称：OnlineMapNodeView
  功    能：提供联机地图节点的读取视图。
  说    明：包含 id、floor、column、type、next 等字段。
 ***************************************************************************/
struct OnlineMapNodeView {
  int id = 0;
  int floor = 0;
  int column = 0;
  cts::content::RoomType type = cts::content::RoomType::Monster;
  std::vector<int> next;
  bool visited = false;
};

/***************************************************************************
  类型名称：OnlineAdventureView
  功    能：提供联机冒险的读取视图。
  说    明：包含 revision、phase、stage、floor、current 等字段。
 ***************************************************************************/
struct OnlineAdventureView {
  std::uint64_t revision = 0;
  OnlineAdventurePhase phase = OnlineAdventurePhase::Map;
  int stage = 1;
  int floor = 0;
  int current = -1;
  bool finalMap = false;
  bool won = false;
  bool defeated = false;
  std::string message;
  std::vector<OnlineMapNodeView> nodes;
  std::vector<int> available;
  std::vector<OnlinePlayerAdventureView> players;
  std::string eventName;
  std::vector<std::string> eventOptions;
  int eventDecision = 0;
  int eventChoice = -1;
  int eventGroup = 0;  // 表示事件选牌奖励组，或在 T23 再战投票时取 1。
  int drawChosen = -1;
  bool eventTrade = false;
  std::optional<cts::content::RunStatistics> statistics;
};

/***************************************************************************
  函数名称：EncodeOnlineAdventureAction
  功    能：编码联机冒险行为。
  输入参数：action：待执行的行为。
  返 回 值：字节列表。
  说    明：用于联机中的处理联机冒险操作、房间进度和玩家资源同步。
 ***************************************************************************/
std::vector<std::uint8_t> EncodeOnlineAdventureAction(
    const OnlineAdventureAction& action);
/***************************************************************************
  函数名称：DecodeOnlineAdventureAction
  功    能：解码联机冒险行为。
  输入参数：bytes：待处理的字节序列；action：待执行的行为。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的处理联机冒险操作、房间进度和玩家资源同步。
 ***************************************************************************/
bool DecodeOnlineAdventureAction(const std::vector<std::uint8_t>& bytes,
                                 OnlineAdventureAction& action);
/***************************************************************************
  函数名称：EncodeOnlineAdventureView
  功    能：编码联机冒险视图。
  输入参数：view：待补充的公开视图。
  返 回 值：字节列表。
  说    明：用于联机中的处理联机冒险操作、房间进度和玩家资源同步。
 ***************************************************************************/
std::vector<std::uint8_t> EncodeOnlineAdventureView(
    const OnlineAdventureView& view);
/***************************************************************************
  函数名称：DecodeOnlineAdventureView
  功    能：解码联机冒险视图。
  输入参数：bytes：待处理的字节序列；view：待补充的公开视图。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的处理联机冒险操作、房间进度和玩家资源同步。
 ***************************************************************************/
bool DecodeOnlineAdventureView(const std::vector<std::uint8_t>& bytes,
                               OnlineAdventureView& view);

// 房主多人存档所需的冒险进度快照；checkpoint 为 Content/AdventureSave 的字节输出。
/***************************************************************************
  类型名称：OnlineAdventureSavePoint
  功    能：保存联机冒险存档位置相关的位于房间条目、完成、存档阶段。
  说    明：包含 atRoomEntry、completed、savePhase、roomType、battleSeed 等字段。
 ***************************************************************************/
struct OnlineAdventureSavePoint {
  bool atRoomEntry = false;
  bool completed = false;
  std::uint8_t savePhase = 0;
  std::uint8_t roomType = 0;
  std::uint64_t battleSeed = 0;
  std::uint64_t nextBattleId = 1;
  std::uint32_t randomDraws = 0;
  std::vector<int> visited;
  int current = -1;
  int stage = 1;
  std::vector<std::uint8_t> checkpoint;
};

/***************************************************************************
  类型名称：OnlineAdventureFlow
  功    能：保存联机冒险流程相关的种子、修订号、战斗状态帧。
  说    明：通过 Initialize、Apply、CompleteRouteDraw 提供相关操作。
 ***************************************************************************/
class OnlineAdventureFlow {
 public:
  /***************************************************************************
    函数名称：OnlineAdventureFlow
    功    能：初始化 OnlineAdventureFlow 对象，接收执行、种子。
    输入参数：run：所属的冒险会话；seed：用于复现随机序列的种子。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  OnlineAdventureFlow(cts::content::AdventureRun& run, std::uint64_t seed);

  /***************************************************************************
    函数名称：Initialize
    功    能：初始化本次联机冒险的展示进度。
    输入参数：startingNotices：开始通知，默认为 {}。
    返 回 值：无。
    说    明：接收已有卡牌通知，清空访问记录并进入地图阶段。
   ***************************************************************************/
  void Initialize(OnlineCardNoticeHistory startingNotices = {});
  /***************************************************************************
    函数名称：Apply
    功    能：应用。
    输入参数：player：玩家身份；action：待执行的行为。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  bool Apply(cts::battle::PlayerId player, const OnlineAdventureAction& action);
  /***************************************************************************
    函数名称：CompleteRouteDraw
    功    能：完成路线抽牌。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool CompleteRouteDraw();
  /***************************************************************************
    函数名称：RestartBattle
    功    能：计算战斗场次中的重开战斗。
    输入参数：无。
    返 回 值：对应的战斗场次编号。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  protocol::BattleId RestartBattle();
  /***************************************************************************
    函数名称：OnBattleFinished
    功    能：处理战斗完成时的回调。
    输入参数：settlement：本次战斗的结算信息。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool OnBattleFinished(
      std::optional<cts::content::BattleSettlement> settlement);
  /***************************************************************************
    函数名称：OnBattleStartFailed
    功    能：处理战斗开始失败时的回调。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool OnBattleStartFailed();

  // 保存并退出时抓取进度；选牌等不可安全中断的阶段返回 false。
  /***************************************************************************
    函数名称：CaptureSavePoint
    功    能：捕获存档位置。
    输入参数：out：接收联机冒险存档位置的输出位置，通过引用传入。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  bool CaptureSavePoint(OnlineAdventureSavePoint& out) const;
  // 当前房间入口快照，用于访客离席后回滚到房间入口。
  /***************************************************************************
    函数名称：TakeRoomEntrySnapshot
    功    能：取出房间条目快照。
    输入参数：out：接收联机冒险存档位置的输出位置，通过引用传入。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  bool TakeRoomEntrySnapshot(OnlineAdventureSavePoint& out) const;
  // 在读档重建的 flow 上恢复；atRoomEntry 的战斗会请求新的 BattleId。
  /***************************************************************************
    函数名称：RestoreSavePoint
    功    能：恢复存档位置。
    输入参数：point：当前处理位置。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RestoreSavePoint(const OnlineAdventureSavePoint& point);

  /***************************************************************************
    函数名称：ObserveBattleFrame
    功    能：观察战斗状态帧。
    输入参数：stamp：观察到的战斗标记。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void ObserveBattleFrame(std::optional<cts::battle::BattleViewStamp> stamp);
  /***************************************************************************
    函数名称：View
    功    能：构建当前联机冒险的公开视图。
    输入参数：无。
    返 回 值：包含修订号、阶段、地图和玩家信息的视图。
    说    明：从当前冒险进度生成供界面和网络使用的副本。
   ***************************************************************************/
  OnlineAdventureView View() const;
  /***************************************************************************
    函数名称：ParseAction
    功    能：计算联机冒险行为中的解析行为。
    输入参数：bytes：待处理的字节序列；requestId：关联的请求编号。
    返 回 值：联机冒险行为。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  OnlineAdventureAction ParseAction(const std::vector<std::uint8_t>& bytes,
                                    std::uint64_t requestId);
  /***************************************************************************
    函数名称：TakePendingBattle
    功    能：取出待处理战斗。
    输入参数：无。
    返 回 值：战斗场次，未取得结果时为空。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  std::optional<protocol::BattleId> TakePendingBattle();
  /***************************************************************************
    函数名称：BattleSeed
    功    能：取得战斗种子。
    输入参数：battle：战斗场次。
    返 回 值：战斗种子。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  std::uint64_t BattleSeed(protocol::BattleId battle) const;
  /***************************************************************************
    函数名称：Revision
    功    能：读取修订号。
    输入参数：无。
    返 回 值：修订号。
    说    明：直接访问成员 revision_。
   ***************************************************************************/
  std::uint64_t Revision() const { return revision_; }
  /***************************************************************************
    函数名称：Phase
    功    能：计算联机冒险阶段中的读取阶段。
    输入参数：无。
    返 回 值：联机冒险阶段。
    说    明：直接访问成员 phase_。
   ***************************************************************************/
  OnlineAdventurePhase Phase() const { return phase_; }

 private:
  /***************************************************************************
    类型名称：FlowRandom
    功    能：保存流程随机相关的引擎。
    说    明：继承 cts::battle::DecisionRandom，实现 uniformIndex。
   ***************************************************************************/
  struct FlowRandom final : cts::battle::DecisionRandom {
    /***************************************************************************
      函数名称：FlowRandom
      功    能：初始化 FlowRandom 对象，接收种子。
      输入参数：seed：用于复现随机序列的种子。
      返 回 值：无。
      说    明：由 FlowRandom 提供，使用当前实例的状态。
     ***************************************************************************/
    explicit FlowRandom(std::uint64_t seed) : engine_(seed) {}
    /***************************************************************************
      函数名称：uniformIndex
      功    能：在指定范围内均匀抽取索引。
      输入参数：count：本次处理的数量。
      返 回 值：大于等于零且小于 count 的索引。
      说    明：覆写基类的 uniformIndex 接口。
     ***************************************************************************/
    std::uint32_t uniformIndex(std::uint32_t count) override;

   private:
    std::mt19937_64 engine_;
  };

  /***************************************************************************
    函数名称：SeatIndex
    功    能：取得席位索引。
    输入参数：player：玩家身份。
    返 回 值：席位索引。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  int SeatIndex(cts::battle::PlayerId player) const;
  /***************************************************************************
    函数名称：SeatPlayer
    功    能：取得席位玩家。
    输入参数：index：目标索引。
    返 回 值：对应的玩家席位编号。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  cts::battle::PlayerId SeatPlayer(int index) const;
  /***************************************************************************
    函数名称：AvailableNodes
    功    能：取得可用节点。
    输入参数：无。
    返 回 值：数值列表。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  std::vector<int> AvailableNodes() const;
  /***************************************************************************
    函数名称：SetMessage
    功    能：设置协议消息。
    输入参数：message：错误提示或待处理的消息。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetMessage(const std::string& message);
  /***************************************************************************
    函数名称：Touch
    功    能：标记联机冒险状态已更新。
    输入参数：无。
    返 回 值：无。
    说    明：递增修订号，供后续同步识别新状态。
   ***************************************************************************/
  void Touch();
  /***************************************************************************
    函数名称：ResetRoomState
    功    能：重置房间状态。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void ResetRoomState();
  /***************************************************************************
    函数名称：EnterRoom
    功    能：进入房间。
    输入参数：type：要处理的类别。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void EnterRoom(cts::content::RoomType type);
  /***************************************************************************
    函数名称：RefreshRelicChoices
    功    能：刷新遗物选择。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RefreshRelicChoices();
  /***************************************************************************
    函数名称：RefreshShopView
    功    能：刷新商店视图。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RefreshShopView();
  /***************************************************************************
    函数名称：RefreshCardOffers
    功    能：刷新牌候选奖励。
    输入参数：battle：战斗场次标识。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RefreshCardOffers(std::optional<cts::battle::BattleId> battle);
  /***************************************************************************
    函数名称：TrySettleEvent
    功    能：尝试结算事件。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool TrySettleEvent();
  /***************************************************************************
    函数名称：AfterEventSettled
    功    能：之后事件已结算。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void AfterEventSettled();
  /***************************************************************************
    函数名称：LoadEventGroup
    功    能：读取事件分组。
    输入参数：fromGroup：来源组号。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void LoadEventGroup(std::size_t fromGroup);
  /***************************************************************************
    函数名称：AfterCardsComplete
    功    能：之后卡牌完成。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void AfterCardsComplete();
  /***************************************************************************
    函数名称：ContinueAfterBattleRewards
    功    能：继续之后战斗奖励。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void ContinueAfterBattleRewards();
  /***************************************************************************
    函数名称：BeginPotionRewards
    功    能：开始药水奖励。
    输入参数：source：操作来源。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void BeginPotionRewards(cts::content::PotionRewardSource source);
  /***************************************************************************
    函数名称：FinishPotionRewards
    功    能：结束药水奖励。
    输入参数：source：操作来源。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void FinishPotionRewards(cts::content::PotionRewardSource source);
  /***************************************************************************
    函数名称：ApplyPotionReward
    功    能：应用药水奖励。
    输入参数：seat：当前席位；selection：已确认的选择结果。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyPotionReward(int seat, int selection);
  /***************************************************************************
    函数名称：ApplyInventoryPotion
    功    能：应用库存药水。
    输入参数：seat：当前席位；action：待执行的行为。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  bool ApplyInventoryPotion(int seat, const OnlineAdventureAction& action);
  /***************************************************************************
    函数名称：CanManagePotions
    功    能：判断能否管理药水。
    输入参数：seat：当前席位。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  bool CanManagePotions(int seat) const;
  /***************************************************************************
    函数名称：RotatePotionToken
    功    能：轮换药水令牌。
    输入参数：seat：当前席位。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RotatePotionToken(int seat);
  /***************************************************************************
    函数名称：AdvanceToNextStage
    功    能：推进转为下一项章节。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void AdvanceToNextStage();
  /***************************************************************************
    函数名称：BeginRewardCards
    功    能：开始奖励卡牌。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void BeginRewardCards();
  /***************************************************************************
    函数名称：BeginBossRelics
    功    能：开始首领遗物。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void BeginBossRelics();
  /***************************************************************************
    函数名称：OpenNextBattleCardGroup
    功    能：打开下一项战斗牌分组。
    输入参数：seat：当前席位。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void OpenNextBattleCardGroup(int seat);
  /***************************************************************************
    函数名称：ApplyMapVote
    功    能：应用地图投票。
    输入参数：seat：当前席位；node：当前章节的房间编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyMapVote(int seat, int node);
  /***************************************************************************
    函数名称：EnterChosenRoute
    功    能：进入已选路线。
    输入参数：chosen：已选条目。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool EnterChosenRoute(int chosen);
  /***************************************************************************
    函数名称：ApplyChooseCard
    功    能：应用选择牌。
    输入参数：seat：当前席位；group：当前处理的组号；selected：已选中的条目。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyChooseCard(int seat, int group,
                       std::optional<std::size_t> selected);
  /***************************************************************************
    函数名称：ApplyChooseRelic
    功    能：应用选择遗物。
    输入参数：seat：当前席位；slot：目标槽位的索引。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyChooseRelic(int seat, std::optional<std::size_t> slot);
  /***************************************************************************
    函数名称：ApplyChooseBossRelic
    功    能：应用选择首领遗物。
    输入参数：seat：当前席位；index：目标索引；targets：按选择顺序提供的目标集合；
              explicitTargets：是否指定的目标集合。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  bool ApplyChooseBossRelic(int seat, int index,
                            const std::vector<std::size_t>& targets,
                            bool explicitTargets);
  /***************************************************************************
    函数名称：ApplyCamp
    功    能：应用火堆。
    输入参数：seat：当前席位；action：选择的火堆操作；target：目标条目的下标。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyCamp(int seat, cts::content::CampAction action,
                 std::optional<std::size_t> target);
  /***************************************************************************
    函数名称：ApplyEventVote
    功    能：应用事件投票。
    输入参数：seat：当前席位；option：选项下标；target：效果作用的目标。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyEventVote(int seat, int option, int target);
  /***************************************************************************
    函数名称：ApplyConfirmEventTargets
    功    能：应用确认事件目标集合。
    输入参数：seat：当前席位；option：选项下标；targets：按选择顺序提供的目标集合。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  bool ApplyConfirmEventTargets(int seat, int option,
                                const std::vector<std::size_t>& targets);
  /***************************************************************************
    函数名称：ApplyEventTrade
    功    能：应用事件交易。
    输入参数：seat：当前席位；option：选项下标；target：效果作用的目标。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyEventTrade(int seat, int option, int target);
  /***************************************************************************
    函数名称：EventTradeCandidates
    功    能：取得事件交易候选。
    输入参数：seat：当前席位。
    返 回 值：遗物定义编号列表。
    说    明：查询 OnlineAdventureFlow 当前保存的数据。
   ***************************************************************************/
  std::vector<cts::battle::RelicDefinitionId> EventTradeCandidates(
      int seat) const;
  /***************************************************************************
    函数名称：ApplyEventCard
    功    能：应用事件牌。
    输入参数：seat：当前席位；selected：已选中的条目。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyEventCard(int seat, std::optional<std::size_t> selected);
  /***************************************************************************
    函数名称：ApplyShopBuyRelic
    功    能：应用商店购买遗物。
    输入参数：seat：当前席位；slot：目标槽位的索引；copyTarget：复制操作选择的目标牌下标。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyShopBuyRelic(int seat, int slot, int copyTarget);
  /***************************************************************************
    函数名称：ApplyShopBuyCard
    功    能：应用商店购买牌。
    输入参数：seat：当前席位；slot：目标槽位的索引。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyShopBuyCard(int seat, int slot);
  /***************************************************************************
    函数名称：ApplyShopBuyPotion
    功    能：应用商店购买药水。
    输入参数：seat：当前席位；slot：目标槽位的索引。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyShopBuyPotion(int seat, int slot);
  /***************************************************************************
    函数名称：ApplyShopRemoveCard
    功    能：应用商店移除牌。
    输入参数：seat：当前席位；deckIndex：永久牌组中的下标。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyShopRemoveCard(int seat, int deckIndex);
  /***************************************************************************
    函数名称：ApplyLeaveRoom
    功    能：应用离开房间。
    输入参数：seat：当前席位。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ApplyLeaveRoom(int seat);
  /***************************************************************************
    函数名称：RequestBattle
    功    能：请求战斗。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RequestBattle();
  /***************************************************************************
    函数名称：NextRandomBit
    功    能：取得下一项随机位。
    输入参数：无。
    返 回 值：下一项随机位。
    说    明：由 OnlineAdventureFlow 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  int NextRandomBit();
  /***************************************************************************
    函数名称：RememberRoomEntry
    功    能：保存房间条目。
    输入参数：type：要处理的类别。
    返 回 值：无。
    说    明：由 OnlineAdventureFlow 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RememberRoomEntry(cts::content::RoomType type);

  cts::content::AdventureRun& run_;
  std::uint64_t seed_ = 0;
  std::uint64_t revision_ = 0;
  std::optional<cts::battle::BattleViewStamp> battleFrame_;
  std::uint64_t nextBattleId_ = 1;
  OnlineAdventurePhase phase_ = OnlineAdventurePhase::Map;
  std::string message_;
  std::mt19937_64 routeRandom_;
  std::uint32_t randomDraws_ = 0;
  std::optional<OnlineAdventureSavePoint> roomEntry_;
  std::set<int> visited_;
  int current_ = -1;
  int stage_ = 1;
  std::optional<protocol::BattleId> pendingBattle_;
  std::map<std::uint64_t, std::uint64_t> battleSeeds_;
  std::optional<cts::battle::BattleId> activeBattle_;
  cts::content::RoomType roomType_ = cts::content::RoomType::Monster;
  int mapVotes_[2] = {-1, -1};
  int drawChosen_ = -1;
  std::vector<OnlineCardRef> cardOffers_[2];
  int rewardCardGroup_[2] = {0, 0};
  bool rewardPending_[2] = {false, false};
  bool rewardDone_[2] = {false, false};
  std::uint64_t nextPotionToken_ = 1;
  std::uint64_t potionTokens_[2] = {0, 0};
  std::optional<cts::content::PotionId> potionRewards_[2];
  cts::content::PotionRewardSource potionRewardSource_ =
      cts::content::PotionRewardSource::Battle;
  std::vector<OnlineRelicChoiceView> relicChoices_[2];
  bool relicDone_[2] = {false, false};
  std::vector<OnlineRelicChoiceView> bossChoices_[2];
  bool bossDone_[2] = {false, false};
  cts::content::StageBoss bossChoiceStage_ = cts::content::StageBoss::Taotie;
  bool campDone_[2] = {false, false};
  bool shopLeft_[2] = {false, false};
  bool shopDirty_ = false;
  std::vector<OnlineShopCardView> shopCards_[2];
  std::vector<OnlineShopPotionView> shopPotions_[2];
  int removalPrice_[2] = {0, 0};
  std::optional<cts::content::EventId> eventId_;
  // 未设置表示尚未确认，-1 表示离开，正数为遗物定义编号。
  std::optional<int> eventTradeSelections_[2];
  // 已确认的空选择表示主动跳过。
  std::optional<std::vector<std::size_t>> eventTargetSelections_[2];
  OnlineCardNoticeHistory cardNotices_;
  std::size_t eventGroup_ = 0;
  std::vector<OnlineCardRef> eventCards_[2];
  bool eventHasOffer_[2] = {false, false};
  bool eventCardDone_[2] = {false, false};
};

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_ADVENTURE_H_
