/***************************************************************************
  文件名称：RealCoreIntegrationTests.cpp
  功    能：验证实际核心集成相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 BattleFacadeAdapter、StatusIds、EventTestRegistry 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "Common/BattleFacadeAdapter.h"
#include "Core/Contracts/StatusIds.h"
#include "EventTestRegistry.h"
#include "Network/BattleCoreAdapter.h"
#include "Network/ClientSession.h"
#include "Network/FramedConnection.h"
#include "Network/HostAdventure.h"
#include "Network/OnlineBattleClient.h"
#include "Network/ProtocolConversions.h"
#include "Network/TcpSocket.h"
#include "Protocol/Codec.h"
#include "TestSupport.h"

namespace cts::test {

namespace {

using namespace cts::network;
namespace battle = cts::battle;
namespace protocol = cts::protocol;
using namespace cts::test::event_fixture;

constexpr protocol::RoomId kRoom{42};
constexpr protocol::RunId kRun{7};
constexpr protocol::AdventureRoomId kFirstRoom{1};
constexpr std::uint64_t kSeed = 2026;
constexpr battle::PlayerId kHostSeat{1};
constexpr battle::PlayerId kGuestSeat{2};

/***************************************************************************
  函数名称：Deck
  功    能：获取牌组信息。
  输入参数：ids：待处理的标识集合。
  返 回 值：牌组条目列表。
  说    明：供实际核心集成相关用例使用。
 ***************************************************************************/
std::vector<protocol::DeckEntry> Deck(
    std::initializer_list<protocol::CardDefinitionId> ids) {
  std::vector<protocol::DeckEntry> result;
  for (const protocol::CardDefinitionId id : ids) {
    result.push_back(protocol::DeckEntry{id, false});
  }
  return result;
}

/***************************************************************************
  函数名称：DeckOf
  功    能：取得牌组的。
  输入参数：ids：待处理的标识集合。
  返 回 值：牌组条目列表。
  说    明：处理过程中调用 ToProtocol。
 ***************************************************************************/
std::vector<protocol::DeckEntry> DeckOf(
    std::initializer_list<battle::CardDefinitionId> ids) {
  std::vector<protocol::DeckEntry> result;
  for (const battle::CardDefinitionId id : ids) {
    result.push_back(protocol::DeckEntry{ToProtocol(id), false});
  }
  return result;
}

/***************************************************************************
  函数名称：BattleDeck
  功    能：取得战斗牌组。
  输入参数：ids：待处理的标识集合。
  返 回 值：牌组条目列表。
  说    明：供实际核心集成相关用例使用。
 ***************************************************************************/
std::vector<battle::DeckEntry> BattleDeck(
    std::initializer_list<battle::CardDefinitionId> ids) {
  std::vector<battle::DeckEntry> result;
  for (const battle::CardDefinitionId id : ids) {
    result.push_back(battle::DeckEntry{id, false});
  }
  return result;
}

/***************************************************************************
  函数名称：Encounter
  功    能：获取遭遇信息。
  输入参数：无。
  返 回 值：敌人定义编号列表。
  说    明：供实际核心集成相关用例使用。
 ***************************************************************************/
std::vector<protocol::EnemyDefinitionId> Encounter() {
  return {protocol::EnemyDefinitionId{1}};
}

/***************************************************************************
  函数名称：FindPlayer
  功    能：计算玩家视图中的查找玩家。
  输入参数：snapshot：已发布的战斗状态快照；id：玩家身份。
  返 回 值：玩家视图指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
const battle::PlayerView* FindPlayer(const battle::BattleSnapshot& snapshot,
                                     battle::PlayerId id) {
  for (const battle::PlayerView& view : snapshot.players) {
    if (view.player == id) {
      return &view;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：FindCard
  功    能：计算卡牌控件中的查找牌。
  输入参数：snapshot：已发布的战斗状态快照；owner：玩家身份；definition：卡牌定义编号。
  返 回 值：供界面读取的卡牌视图指针，未找到时返回 nullptr。
  说    明：处理过程中调用 FindPlayer。
 ***************************************************************************/
const battle::CardView* FindCard(const battle::BattleSnapshot& snapshot,
                                 battle::PlayerId owner,
                                 battle::CardDefinitionId definition) {
  const battle::PlayerView* player = FindPlayer(snapshot, owner);
  if (player == nullptr) {
    return nullptr;
  }
  for (const battle::CardView& card : player->hand) {
    if (card.definition == definition) {
      return &card;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：SameStatuses
  功    能：比较两个状态是否一致。
  输入参数：left：左侧输入；right：右侧输入。
  返 回 值：匹配时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool SameStatuses(const std::vector<battle::StatusView>& left,
                  const std::vector<battle::StatusView>& right) {
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.size(); ++i) {
    if (left[i].type != right[i].type || left[i].stacks != right[i].stacks ||
        left[i].remainingTurns != right[i].remainingTurns) {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：SameSnapshot
  功    能：比较两个快照是否一致。
  输入参数：left：左侧输入；right：右侧输入。
  返 回 值：匹配时为 true，否则为 false。
  说    明：处理过程中调用 entities、SameStatuses。
 ***************************************************************************/
bool SameSnapshot(const battle::BattleSnapshot& left,
                  const battle::BattleSnapshot& right) {
  if (left.stamp.battle != right.stamp.battle ||
      left.stamp.round != right.stamp.round ||
      left.stamp.version != right.stamp.version || left.phase != right.phase ||
      left.outcome != right.outcome || left.lastEvent != right.lastEvent) {
    return false;
  }
  if (left.pendingChoice.has_value() != right.pendingChoice.has_value()) {
    return false;
  }
  if (left.pendingChoice.has_value()) {
    const battle::ChoiceView& a = *left.pendingChoice;
    const battle::ChoiceView& b = *right.pendingChoice;
    const auto entities = [](const auto& choice) {
      std::vector<battle::EntityId> result;
      for (const auto& option : choice.options)
        if (const auto* entity = std::get_if<battle::EntityId>(&option))
          result.push_back(*entity);
      return result;
    };
    if (a.request != b.request || a.owner != b.owner ||
        a.rule.domain != b.rule.domain || a.rule.minCount != b.rule.minCount ||
        a.rule.maxCount != b.rule.maxCount || entities(a) != entities(b))
      return false;
  }
  if (left.players.size() != right.players.size() ||
      left.enemies.size() != right.enemies.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.players.size(); ++i) {
    const battle::PlayerView& a = left.players[i];
    const battle::PlayerView& b = right.players[i];
    if (a.player != b.player || a.energy != b.energy || a.ready != b.ready ||
        a.combatant.id != b.combatant.id || a.combatant.hp != b.combatant.hp ||
        a.combatant.maxHp != b.combatant.maxHp ||
        a.combatant.block != b.combatant.block ||
        a.piles.draw != b.piles.draw || a.piles.discard != b.piles.discard ||
        a.piles.exhaust != b.piles.exhaust ||
        !SameStatuses(a.combatant.statuses, b.combatant.statuses) ||
        a.hand.size() != b.hand.size()) {
      return false;
    }
    for (std::size_t j = 0; j < a.hand.size(); ++j) {
      if (a.hand[j].id != b.hand[j].id ||
          a.hand[j].definition != b.hand[j].definition ||
          a.hand[j].energyCost != b.hand[j].energyCost ||
          a.hand[j].upgraded != b.hand[j].upgraded) {
        return false;
      }
    }
  }
  for (std::size_t i = 0; i < left.enemies.size(); ++i) {
    const battle::EnemyView& a = left.enemies[i];
    const battle::EnemyView& b = right.enemies[i];
    if (a.combatant.id != b.combatant.id || a.combatant.hp != b.combatant.hp ||
        a.combatant.maxHp != b.combatant.maxHp ||
        a.combatant.block != b.combatant.block ||
        !SameStatuses(a.combatant.statuses, b.combatant.statuses) ||
        a.intent.has_value() != b.intent.has_value()) {
      return false;
    }
    if (a.intent.has_value()) {
      if (a.intent->moveId != b.intent->moveId ||
          a.intent->targets != b.intent->targets ||
          a.intent->previews.size() != b.intent->previews.size()) {
        return false;
      }
      for (std::size_t j = 0; j < a.intent->previews.size(); ++j) {
        const battle::IntentPreview& x = a.intent->previews[j];
        const battle::IntentPreview& y = b.intent->previews[j];
        if (x.kind != y.kind || x.amount != y.amount ||
            x.repetitions != y.repetitions ||
            x.status.has_value() != y.status.has_value()) {
          return false;
        }
      }
    }
  }
  return true;
}

/***************************************************************************
  函数名称：CountEvents
  功    能：取得数量事件。
  输入参数：updates：待处理的更新列表；fromIndex：来源索引，默认为 0。
  返 回 值：数量事件。
  说    明：供实际核心集成相关用例使用。
 ***************************************************************************/
template <typename T>
std::size_t CountEvents(const std::vector<battle::BattleUpdate>& updates,
                        std::size_t fromIndex = 0) {
  std::size_t count = 0;
  for (std::size_t i = fromIndex; i < updates.size(); ++i) {
    if (!updates[i].frame.has_value()) {
      continue;
    }
    for (const battle::BattleEvent& event : updates[i].frame->events) {
      if (std::holds_alternative<T>(event.data)) {
        ++count;
      }
    }
  }
  return count;
}

/***************************************************************************
  函数名称：FindResult
  功    能：计算命令回执中的查找结果。
  输入参数：updates：待处理的更新列表；id：待定位的命令编号；fromIndex：来源索引，默认为 0。
  返 回 值：命令的受理状态及错误信息指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
const battle::CommandResult* FindResult(
    const std::vector<battle::BattleUpdate>& updates, battle::CommandId id,
    std::size_t fromIndex = 0) {
  for (std::size_t i = fromIndex; i < updates.size(); ++i) {
    for (const battle::CommandResult& result : updates[i].results) {
      if (result.key.id == id) {
        return &result;
      }
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：HasResultError
  功    能：检查是否存在结果错误。
  输入参数：updates：待处理的更新列表；id：待定位的命令编号；error：错误信息的输出位置；
            fromIndex：来源索引，默认为 0。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 FindResult。
 ***************************************************************************/
bool HasResultError(const std::vector<battle::BattleUpdate>& updates,
                    battle::CommandId id, battle::CommandError error,
                    std::size_t fromIndex = 0) {
  const battle::CommandResult* result = FindResult(updates, id, fromIndex);
  return result != nullptr && result->error == error;
}

/***************************************************************************
  函数名称：CollectFrames
  功    能：计算战斗帧列表中的收集帧。
  输入参数：updates：待处理的更新列表。
  返 回 值：战斗帧列表。
  说    明：供实际核心集成相关用例使用。
 ***************************************************************************/
std::vector<battle::BattleFrame> CollectFrames(
    const std::vector<battle::BattleUpdate>& updates) {
  std::vector<battle::BattleFrame> frames;
  for (const battle::BattleUpdate& update : updates) {
    if (update.frame.has_value()) {
      frames.push_back(*update.frame);
    }
  }
  return frames;
}

/***************************************************************************
  函数名称：EncodeFrame
  功    能：编码状态帧。
  输入参数：frame：当前状态帧。
  返 回 值：字节列表。
  说    明：处理过程中调用 ToProtocol、protocol::EncodeMessage。
 ***************************************************************************/
std::vector<std::uint8_t> EncodeFrame(const battle::BattleFrame& frame) {
  protocol::BattleFrameMessage message;
  message.frame = ToProtocol(frame);
  return protocol::EncodeMessage(protocol::Message{message});
}

/***************************************************************************
  函数名称：AppendUpdates
  功    能：追加更新。
  输入参数：incoming：入站；target：效果作用的目标。
  返 回 值：无。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
void AppendUpdates(std::vector<battle::BattleUpdate> incoming,
                   std::vector<battle::BattleUpdate>& target) {
  for (battle::BattleUpdate& update : incoming) {
    target.push_back(std::move(update));
  }
}

/***************************************************************************
  函数名称：BytesOf
  功    能：取得字节的。
  输入参数：bytes：待处理的字节序列。
  返 回 值：字节的对应的文本。
  说    明：供实际核心集成相关用例使用。
 ***************************************************************************/
std::string BytesOf(const std::vector<std::uint8_t>& bytes) {
  return std::string(bytes.begin(), bytes.end());
}

/***************************************************************************
  类型名称：OnlinePair
  功    能：保存联机配对相关的注册表、房主、房主客户端。
  说    明：通过 InitAdventure、ConnectGuest、Step 提供相关操作。
 ***************************************************************************/
struct OnlinePair {
  Registry registry;
  std::unique_ptr<HostSession> host;
  std::unique_ptr<HostBattleClient> hostClient;
  std::unique_ptr<HostAdventure> adventure;
  std::unique_ptr<GuestBattleClient> guest;
  std::string guestCredential;
  std::vector<battle::BattleUpdate> hostUpdates;
  std::vector<battle::BattleUpdate> guestUpdates;

  /***************************************************************************
    函数名称：OnlinePair
    功    能：初始化 OnlinePair 对象。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 TcpSocket::Listen。
   ***************************************************************************/
  OnlinePair() {
    std::string error;
    TcpSocket listener = TcpSocket::Listen("127.0.0.1", 0, 8, &error);
    host = std::make_unique<HostSession>(
        std::move(listener), kRoom, "HostPlayer",
        std::make_unique<BattleCoreAdapter>(registry));
    hostClient = std::make_unique<HostBattleClient>(*host);
  }

  /***************************************************************************
    函数名称：InitAdventure
    功    能：初始化冒险。
    输入参数：hostDeck：房主牌组；guestDeck：访客牌组；hostHp：房主生命值，默认为 50；
              hostMaxHp：房主最大生命值，默认为 50；guestHp：访客生命值，默认为 50；
              guestMaxHp：访客最大生命值，默认为 50。
    返 回 值：无。
    说    明：用 std::move 转移传入数据，避免复制。
   ***************************************************************************/
  void InitAdventure(std::vector<battle::DeckEntry> hostDeck,
                     std::vector<battle::DeckEntry> guestDeck, int hostHp = 50,
                     int hostMaxHp = 50, int guestHp = 50,
                     int guestMaxHp = 50) {
    std::vector<battle::PlayerSetup> players;
    players.push_back(battle::PlayerSetup{
        kHostSeat, kCharacter, hostHp, hostMaxHp, std::move(hostDeck), {}});
    players.push_back(battle::PlayerSetup{
        kGuestSeat, kCharacter, guestHp, guestMaxHp, std::move(guestDeck), {}});
    adventure = std::make_unique<HostAdventure>(
        registry, kRun, std::move(players),
        std::vector<protocol::AdventureRoomId>{});
  }

  /***************************************************************************
    函数名称：ConnectGuest
    功    能：连接访客。
    输入参数：name：标识对象的名称，默认为 "Guest"。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 TcpSocket::Connect、host->Port、socket.IsValid。
   ***************************************************************************/
  bool ConnectGuest(const std::string& name = "Guest") {
    guest.reset();
    std::string error;
    TcpSocket socket =
        TcpSocket::Connect("127.0.0.1", host->Port(), 2000, &error);
    if (!socket.IsValid()) {
      return false;
    }
    guest = std::make_unique<GuestBattleClient>(std::make_unique<ClientSession>(
        FramedConnection(std::move(socket)), kRoom, name));
    if (!guestCredential.empty()) {
      guest->Session()->SetCredential(guestCredential);
    }
    guest->StartJoin();
    return true;
  }

  /***************************************************************************
    函数名称：Step
    功    能：推进当前测试步骤。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 hostClient->Poll、guest->Poll、AppendUpdates。
   ***************************************************************************/
  void Step() {
    hostClient->Poll();
    if (guest) {
      guest->Poll();
    }
    AppendUpdates(hostClient->pollUpdates(), hostUpdates);
    if (guest) {
      AppendUpdates(guest->pollUpdates(), guestUpdates);
    }
  }

  /***************************************************************************
    函数名称：Pump
    功    能：轮询。
    输入参数：done：是否已经完成；timeoutMs：等待上限，单位为毫秒，默认为 4000。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Step、done。
   ***************************************************************************/
  template <typename Done>
  bool Pump(Done done, int timeoutMs = 4000) {
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
      Step();
      if (done()) {
        return true;
      }
      if (std::chrono::steady_clock::now() >= deadline) {
        return false;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  }

  /***************************************************************************
    函数名称：BothSynced
    功    能：双方已同步。
    输入参数：id：本次战斗的场次编号。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 hostClient->latestSnapshot、guest->latestSnapshot、ToBattle。
   ***************************************************************************/
  bool BothSynced(protocol::BattleId id) {
    const std::optional<battle::BattleSnapshot> hostSnap =
        hostClient->latestSnapshot();
    const std::optional<battle::BattleSnapshot> guestSnap =
        guest ? guest->latestSnapshot() : std::nullopt;
    return hostSnap.has_value() && guestSnap.has_value() &&
           hostSnap->stamp.battle == ToBattle(id) &&
           guestSnap->stamp.battle == ToBattle(id) &&
           hostSnap->stamp.version == guestSnap->stamp.version &&
           SameSnapshot(*hostSnap, *guestSnap);
  }

  /***************************************************************************
    函数名称：JoinAndStart
    功    能：加入与开始。
    输入参数：battleId：战斗编号；room：房间标识，默认为 kFirstRoom；seed：用于复现随机序列的种子，
              默认为 kSeed。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 ConnectGuest、Pump、guest->Session。
   ***************************************************************************/
  bool JoinAndStart(protocol::BattleId battleId,
                    protocol::AdventureRoomId room = kFirstRoom,
                    std::uint64_t seed = kSeed) {
    if (!ConnectGuest()) {
      return false;
    }
    if (!Pump([this]() {
          return host->GuestJoined() && guest->JoinAccepted();
        })) {
      return false;
    }
    guestCredential = guest->Session()->IssuedCredential();
    guest->SendReady(true);
    hostClient->SetLocalReady(true);
    const bool ready = Pump([this]() {
      const protocol::RoomState roomState = host->CurrentRoom();
      if (roomState.players.size() != 2) {
        return false;
      }
      return roomState.players[0].ready && roomState.players[1].ready;
    });
    if (!ready) {
      return false;
    }
    if (!adventure->StartRoomBattle(*host, battleId, room, seed, Encounter())) {
      return false;
    }
    return Pump([this, battleId]() { return BothSynced(battleId); });
  }

  /***************************************************************************
    函数名称：HostSubmit
    功    能：取得房主提交。
    输入参数：stamp：观察到的战斗标记；command：待提交的战斗操作。
    返 回 值：标识本次请求的命令编号。
    说    明：处理过程中调用 hostClient->submit。
   ***************************************************************************/
  battle::CommandId HostSubmit(battle::BattleViewStamp stamp,
                               battle::BattleCommand command) {
    return hostClient->submit(stamp, std::move(command));
  }

  /***************************************************************************
    函数名称：GuestSubmit
    功    能：取得访客提交。
    输入参数：stamp：观察到的战斗标记；command：待提交的战斗操作。
    返 回 值：标识本次请求的命令编号。
    说    明：处理过程中调用 guest->submit。
   ***************************************************************************/
  battle::CommandId GuestSubmit(battle::BattleViewStamp stamp,
                                battle::BattleCommand command) {
    return guest->submit(stamp, std::move(command));
  }
};

/***************************************************************************
  函数名称：Test1StartIndependentHands
  功    能：验证1开始独立手牌的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool Test1StartIndependentHands() {
  bool ok = true;
  OnlinePair pair;
  pair.InitAdventure(BattleDeck({kStrike, kDraw}),
                     BattleDeck({kStrike, kDraw}));
  ok = ok && pair.JoinAndStart(protocol::BattleId{100});
  const battle::BattleSnapshot host = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot guest = *pair.guest->latestSnapshot();
  ok = ok && host.stamp.version == 1 && host.stamp.round == 1 &&
       host.phase == battle::BattlePhase::PlayerAction &&
       SameSnapshot(host, guest);
  const battle::PlayerView* hostView = FindPlayer(host, kHostSeat);
  const battle::PlayerView* guestView = FindPlayer(host, kGuestSeat);
  ok = ok && hostView != nullptr && guestView != nullptr &&
       hostView->energy == 3 && guestView->energy == 3 &&
       hostView->hand.size() == 2 && guestView->hand.size() == 2 &&
       !hostView->ready && !guestView->ready;
  bool distinctIds = true;
  for (const battle::CardView& a : hostView->hand) {
    for (const battle::CardView& b : guestView->hand) {
      distinctIds = distinctIds && a.id != b.id;
    }
  }
  ok = ok && distinctIds && FindCard(host, kHostSeat, kStrike) != nullptr &&
       FindCard(host, kHostSeat, kDraw) != nullptr &&
       FindCard(host, kGuestSeat, kStrike) != nullptr &&
       FindCard(host, kGuestSeat, kDraw) != nullptr;
  ok = ok && host.enemies.size() == 1 && host.enemies[0].intent.has_value() &&
       host.enemies[0].intent->previews.size() == 1 &&
       host.enemies[0].intent->previews[0].kind == battle::IntentKind::Attack &&
       host.enemies[0].intent->previews[0].amount == 6;
  ok = ok && CountEvents<battle::CardDrawnEvent>(pair.hostUpdates) == 4 &&
       CountEvents<battle::EnemyIntentChangedEvent>(pair.hostUpdates) == 1 &&
       CountEvents<battle::CardDrawnEvent>(pair.guestUpdates) == 4;
  return ok;
}

/***************************************************************************
  函数名称：TestPrivatePilesAndMixedSeatReceipts
  功    能：验证私有牌堆与混合席位回执的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool TestPrivatePilesAndMixedSeatReceipts() {
  OnlinePair pair;
  pair.InitAdventure(
      BattleDeck(
          {kStrike, kStrike, kStrike, kStrike, kStrike, kStrike, kStrike}),
      BattleDeck({kDraw, kDraw, kDraw, kDraw, kDraw, kDraw, kDraw}));
  if (!pair.JoinAndStart(protocol::BattleId{105})) return false;
  const auto hostCards = pair.hostClient->PileCards(battle::CardZone::Draw);
  const auto guestCards = pair.guest->PileCards(battle::CardZone::Draw);
  const auto faces = [](const auto& cards, battle::CardDefinitionId definition,
                        std::size_t count) {
    if (cards.size() != count) return false;
    for (const auto& card : cards)
      if (card.definition != definition || card.id != battle::CardInstanceId{})
        return false;
    return true;
  };
  if (!faces(hostCards, kStrike, 2) || !faces(guestCards, kDraw, 2))
    return false;
  const auto initial = pair.hostClient->latestSnapshot();
  const auto* card = FindCard(*initial, kHostSeat, kStrike);
  const auto play = pair.HostSubmit(
      initial->stamp, battle::PlayCardCommand{
                          card->id, {initial->enemies.front().combatant.id}});
  if (!pair.Pump([&]() {
        return FindResult(pair.hostUpdates, play) &&
               pair.BothSynced(protocol::BattleId{105});
      }) ||
      !faces(pair.hostClient->PileCards(battle::CardZone::Discard), kStrike,
             1) ||
      !pair.guest->PileCards(battle::CardZone::Discard).empty())
    return false;
  const auto hostMark = pair.hostUpdates.size();
  const auto guestMark = pair.guestUpdates.size();
  protocol::BattleUpdate mixed;
  protocol::CommandResult receipt;
  receipt.key = {protocol::BattleId{105}, protocol::kHostPlayer,
                 protocol::CommandId{500}};
  receipt.state = protocol::CommandState::Resolved;
  receipt.version = pair.hostClient->latestSnapshot()->stamp.version;
  mixed.results.push_back(receipt);
  receipt.key.player = protocol::kGuestPlayer;
  mixed.results.push_back(receipt);
  pair.host->InjectLocalUpdate(mixed);
  const auto id = battle::CommandId{500};
  if (!pair.Pump([&]() {
        return FindResult(pair.hostUpdates, id, hostMark) &&
               FindResult(pair.guestUpdates, id, guestMark);
      }))
    return false;
  return FindResult(pair.hostUpdates, id, hostMark)->key.player == kHostSeat &&
         FindResult(pair.guestUpdates, id, guestMark)->key.player ==
             kGuestSeat &&
         pair.hostUpdates.back().results.size() == 1 &&
         pair.guestUpdates.back().results.size() == 1;
}

/***************************************************************************
  类型名称：ScriptedBattleClient
  功    能：保存预设战斗客户端相关的快照、牌面、命令。
  说    明：继承 cocosthespire::IBattleViewClient，
            实现 submit、latestSnapshot、pollUpdates。
 ***************************************************************************/
class ScriptedBattleClient final : public cocosthespire::IBattleViewClient {
 public:
  /***************************************************************************
    函数名称：submit
    功    能：计算命令编号中的提交。
    输入参数：未命名参数：战斗标记；command：待提交的战斗操作。
    返 回 值：标识本次请求的命令编号。
    说    明：用 std::move 转移传入数据，避免复制。
   ***************************************************************************/
  battle::CommandId submit(battle::BattleViewStamp,
                           battle::BattleCommand command) override {
    commands.push_back(std::move(command));
    return battle::CommandId{commands.size()};
  }
  /***************************************************************************
    函数名称：latestSnapshot
    功    能：计算可选战斗快照中的最新快照。
    输入参数：无。
    返 回 值：战斗快照，通过 optional 表示结果是否存在。
    说    明：以 snapshot 为依据。
   ***************************************************************************/
  std::optional<battle::BattleSnapshot> latestSnapshot() const override {
    return snapshot;
  }
  /***************************************************************************
    函数名称：pollUpdates
    功    能：计算战斗更新列表中的轮询更新。
    输入参数：无。
    返 回 值：战斗更新列表。
    说    明：覆写基类的 pollUpdates 接口。
   ***************************************************************************/
  std::vector<battle::BattleUpdate> pollUpdates() override {
    return std::exchange(updates, {});
  }
  /***************************************************************************
    函数名称：FindCard
    功    能：计算cocosthespire牌数据中的查找牌。
    输入参数：未命名参数：卡牌定义编号。
    返 回 值：供界面显示的卡牌数据指针。
    说    明：以 &face 为依据。
   ***************************************************************************/
  const cocosthespire::CardData* FindCard(
      battle::CardDefinitionId) const override {
    return &face;
  }
  /***************************************************************************
    函数名称：EnemyName
    功    能：取得敌人名称。
    输入参数：未命名参数：实体编号。
    返 回 值：敌人名称对应的文本。
    说    明：覆写基类的 EnemyName 接口。
   ***************************************************************************/
  std::string EnemyName(battle::EntityId) const override { return "Enemy"; }

  /***************************************************************************
    函数名称：Receipt
    功    能：回执。
    输入参数：battleId：战斗编号；player：玩家身份；id：待定位的命令编号；state：命令状态的当前状态；
              version：当前版本号。
    返 回 值：无。
    说    明：用 std::move 转移传入数据，避免复制。
   ***************************************************************************/
  void Receipt(battle::BattleId battleId, battle::PlayerId player,
               battle::CommandId id, battle::CommandState state,
               battle::BattleVersion version) {
    battle::BattleUpdate update;
    battle::CommandResult result{};
    result.key = {battleId, player, id};
    result.state = state;
    result.version = version;
    update.results.push_back(result);
    updates.push_back(std::move(update));
  }
  /***************************************************************************
    函数名称：Frame
    功    能：状态帧。
    输入参数：version：当前版本号；choice：本次选择，默认为 0。
    返 回 值：无。
    说    明：用 std::move 转移传入数据，避免复制。
   ***************************************************************************/
  void Frame(battle::BattleVersion version, std::uint64_t choice = 0) {
    snapshot.stamp.version = version;
    if (choice != 0) {
      snapshot.pendingChoice =
          battle::ChoiceView{battle::ChoiceRequestId{choice},
                             kGuestSeat,
                             {battle::TargetDomain::OwnHand, 0, 1},
                             {},
                             {}};
    } else
      snapshot.pendingChoice.reset();
    battle::BattleUpdate update;
    update.frame = battle::BattleFrame{snapshot, {}};
    updates.push_back(std::move(update));
  }
  battle::BattleSnapshot snapshot{};
  cocosthespire::CardData face;
  std::vector<battle::BattleCommand> commands;
  std::vector<battle::BattleUpdate> updates;
};

/***************************************************************************
  函数名称：TestFacadeConfirmsOnlyMatchingTerminalReceiptAndVersion
  功    能：验证战斗接口确认仅匹配终局回执与版本的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 facade.PlayCard、facade.CombatActionPending、facade.GetState。
 ***************************************************************************/
bool TestFacadeConfirmsOnlyMatchingTerminalReceiptAndVersion() {
  auto client = std::make_unique<ScriptedBattleClient>();
  auto* script = client.get();
  const battle::BattleId battleId{106};
  script->snapshot.stamp = {battleId, 1, 1};
  script->snapshot.phase = battle::BattlePhase::PlayerAction;
  auto& local = script->snapshot.players.emplace_back();
  local.player = kGuestSeat;
  local.combatant.hp = 50;
  local.energy = 3;
  local.hand.push_back(
      {battle::CardInstanceId{1}, battle::CardDefinitionId{90001}, false, 1});
  local.hand.push_back(
      {battle::CardInstanceId{2}, battle::CardDefinitionId{90001}, false, 1});
  cocosthespire::BattleFacadeAdapter facade(std::move(client), kGuestSeat);
  if (!facade.PlayCard(0, -1).ok() || !facade.CombatActionPending() ||
      facade.GetState().player.energy != 3 || facade.EndTurn().ok() ||
      script->commands.size() != 1)
    return false;
  const auto initial = battle::CommandId{1};
  script->Receipt(battleId, kGuestSeat, initial,
                  battle::CommandState::WaitingForInput, 2);
  script->Frame(2, 1);
  facade.Poll();
  if (!facade.GetState().pending_choice.active ||
      !facade.CombatActionPending() || !facade.ChooseCards({}).ok())
    return false;
  script->Receipt(battleId, kGuestSeat, initial,
                  battle::CommandState::WaitingForInput, 3);
  script->Frame(3, 2);
  facade.Poll();
  if (facade.GetState().pending_choice.request_id != 2 ||
      !facade.CombatActionPending() || !facade.ChooseCards({}).ok())
    return false;
  script->Receipt(battleId, kHostSeat, initial, battle::CommandState::Resolved,
                  3);
  script->Receipt(battle::BattleId{999}, kGuestSeat, initial,
                  battle::CommandState::Resolved, 3);
  script->Receipt(battleId, kGuestSeat, battle::CommandId{3},
                  battle::CommandState::Resolved, 3);
  facade.Poll();
  if (!facade.CombatActionPending()) return false;
  script->Receipt(battleId, kGuestSeat, initial, battle::CommandState::Resolved,
                  4);
  facade.Poll();
  if (!facade.CombatActionPending() || facade.GetState().player.energy != 3)
    return false;
  local.energy = 2;
  local.hand.erase(local.hand.begin());
  script->Frame(4);
  facade.Poll();
  if (facade.CombatActionPending() || facade.GetState().player.energy != 2 ||
      !facade.PlayCard(0, -1).ok())
    return false;
  script->Frame(5);
  facade.Poll();
  if (!facade.CombatActionPending()) return false;
  script->Receipt(battleId, kGuestSeat, battle::CommandId{4},
                  battle::CommandState::Resolved, 5);
  facade.Poll();
  return !facade.CombatActionPending() && facade.EndTurn().ok() &&
         facade.CombatActionPending() && !facade.EndTurn().ok() &&
         script->commands.size() == 5 &&
         std::holds_alternative<battle::EndTurnCommand>(
             script->commands.back());
}

/***************************************************************************
  函数名称：TestEnemyIntentUsesLocalDamageWithoutTargetLabels
  功    能：验证敌人意图使用本地伤害缺少目标标签的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 textFor。
 ***************************************************************************/
bool TestEnemyIntentUsesLocalDamageWithoutTargetLabels() {
  using namespace battle;
  BattleSnapshot snapshot{};
  snapshot.stamp = {BattleId{108}, 1, 1};
  snapshot.phase = BattlePhase::PlayerAction;
  PlayerView host{}, guest{};
  host.player = kHostSeat;
  host.combatant = {EntityId{1}, 50, 50};
  guest.player = kGuestSeat;
  guest.combatant = {EntityId{2}, 50, 50};
  guest.combatant.statuses.push_back({kVulnerableStatus, 1});
  snapshot.players = {host, guest};
  auto& enemy = snapshot.enemies.emplace_back();
  enemy.combatant = {EntityId{3}, 50, 50};
  enemy.intent =
      EnemyIntent{1012,
                  {host.combatant.id, guest.combatant.id},
                  {{IntentKind::Attack, 8, 1}, {IntentKind::Attack, 8, 1}}};
  const auto textFor = [&](PlayerId player) {
    auto client = std::make_unique<ScriptedBattleClient>();
    client->snapshot = snapshot;
    cocosthespire::BattleFacadeAdapter facade(std::move(client), player);
    return facade.GetState().enemies.front().intent.text;
  };
  return textFor(kHostSeat) == "攻击 8×2" && textFor(kGuestSeat) == "攻击 12×2";
}

/***************************************************************************
  函数名称：TestGuardedDragonKeepsHudButCannotBeAimed
  功    能：验证受保护巨龙保留状态栏But无法Be瞄准的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 dragon.intent.emplace、facade.GetState、facade.PreviewAttackDamage。
 ***************************************************************************/
bool TestGuardedDragonKeepsHudButCannotBeAimed() {
  auto client = std::make_unique<ScriptedBattleClient>();
  auto* script = client.get();
  script->snapshot.stamp = {battle::BattleId{107}, 1, 1};
  script->snapshot.phase = battle::BattlePhase::PlayerAction;
  auto& local = script->snapshot.players.emplace_back();
  local.player = kGuestSeat;
  local.combatant.hp = 20;
  local.combatant.statuses.push_back(
      {battle::kPoisonDamagePreviewViewStatus, 5});
  local.energy = 3;
  local.hand.push_back(
      {battle::CardInstanceId{1}, battle::CardDefinitionId{90001}, false, 1});
  script->face.target = cocosthespire::TargetType::kSingleEnemy;
  script->face.damage = 8;
  auto& dragon = script->snapshot.enemies.emplace_back();
  dragon.combatant.id = battle::EntityId{90};
  dragon.combatant.hp = dragon.combatant.maxHp = 150;
  dragon.combatant.statuses = {{battle::kPoisonStatus, 9},
                               {battle::kPoisonDamagePreviewViewStatus, 4},
                               {battle::kDragonTransitionGuardViewStatus, 1}};
  dragon.intent.emplace();
  cocosthespire::BattleFacadeAdapter facade(std::move(client), kGuestSeat);
  const auto& view = facade.GetState();
  if (view.player.poison_preview != 5 || !view.player.statuses.empty() ||
      view.enemies[0].hp != 150 || !view.enemies[0].has_intent ||
      !view.enemies[0].transition_guard ||
      view.enemies[0].poison_preview != 4 ||
      view.enemies[0].statuses.size() != 1 ||
      facade.PreviewAttackDamage(1, 90) || facade.PlayCard(0, 90).ok() ||
      !script->commands.empty())
    return false;
  dragon.combatant.statuses.resize(1);
  script->Frame(2);
  facade.Poll();
  return !facade.GetState().enemies[0].transition_guard &&
         facade.GetState().enemies[0].poison_preview == 0 &&
         facade.PreviewAttackDamage(1, 90) == 8 && facade.PlayCard(0, 90).ok();
}

/***************************************************************************
  函数名称：Test2InterleavedPlays
  功    能：验证2交错出牌的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool Test2InterleavedPlays() {
  bool ok = true;
  OnlinePair pair;
  pair.InitAdventure(BattleDeck({kStrike, kStrike}),
                     BattleDeck({kStrike, kDraw}));
  ok = ok && pair.JoinAndStart(protocol::BattleId{110});
  battle::BattleSnapshot host = *pair.hostClient->latestSnapshot();
  const battle::CardView* hostStrike = FindCard(host, kHostSeat, kStrike);
  const battle::EntityId enemy = host.enemies[0].combatant.id;
  ok = ok && hostStrike != nullptr;

  const std::size_t hostResultMark = pair.hostUpdates.size();
  const std::size_t guestResultMark = pair.guestUpdates.size();
  const battle::CommandId hostId = pair.HostSubmit(
      host.stamp, battle::PlayCardCommand{hostStrike->id, {enemy}});
  ok = ok && pair.Pump([&pair]() {
    return pair.BothSynced(protocol::BattleId{110}) &&
           pair.hostClient->latestSnapshot()->enemies[0].combatant.hp == 30;
  });
  host = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot guest = *pair.guest->latestSnapshot();
  ok = ok && FindPlayer(host, kHostSeat)->energy == 2 &&
       FindPlayer(host, kHostSeat)->hand.size() == 1 &&
       FindPlayer(host, kGuestSeat)->energy == 3 &&
       host.enemies[0].combatant.hp == 30 && SameSnapshot(host, guest);
  const battle::CommandResult* hostReceipt =
      FindResult(pair.hostUpdates, hostId, hostResultMark);
  ok = ok && hostReceipt != nullptr &&
       hostReceipt->state == battle::CommandState::Resolved &&
       hostReceipt->key.player == kHostSeat &&
       CountEvents<battle::CardPlayedEvent>(pair.hostUpdates, hostResultMark) ==
           1;
  bool guestSawHostResult = false;
  for (std::size_t i = guestResultMark; i < pair.guestUpdates.size(); ++i) {
    for (const battle::CommandResult& result : pair.guestUpdates[i].results) {
      guestSawHostResult = guestSawHostResult || result.key.player == kHostSeat;
    }
  }
  ok = ok && !guestSawHostResult;

  const std::size_t hostMark2 = pair.hostUpdates.size();
  const battle::CardView* guestStrike = FindCard(host, kGuestSeat, kStrike);
  const battle::CommandId guestId = pair.GuestSubmit(
      host.stamp, battle::PlayCardCommand{guestStrike->id, {enemy}});
  ok = ok && pair.Pump([&pair]() {
    return pair.BothSynced(protocol::BattleId{110}) &&
           pair.hostClient->latestSnapshot()->enemies[0].combatant.hp == 20;
  });
  const battle::BattleSnapshot host2 = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot guest2 = *pair.guest->latestSnapshot();
  ok = ok && FindPlayer(host2, kGuestSeat)->energy == 2 &&
       FindPlayer(host2, kGuestSeat)->hand.size() == 1 &&
       FindPlayer(host2, kHostSeat)->energy == 2 &&
       host2.enemies[0].combatant.hp == 20 && SameSnapshot(host2, guest2);
  const battle::CommandResult* guestReceipt =
      FindResult(pair.guestUpdates, guestId);
  ok = ok && guestReceipt != nullptr &&
       guestReceipt->state == battle::CommandState::Resolved &&
       guestReceipt->key.player == kGuestSeat;
  bool hostSawGuestResult = false;
  for (std::size_t i = hostMark2; i < pair.hostUpdates.size(); ++i) {
    for (const battle::CommandResult& result : pair.hostUpdates[i].results) {
      hostSawGuestResult =
          hostSawGuestResult || result.key.player == kGuestSeat;
    }
  }
  ok =
      ok && !hostSawGuestResult &&
      CountEvents<battle::DamageAppliedEvent>(pair.hostUpdates, hostMark2) == 2;
  return ok;
}

/***************************************************************************
  函数名称：Test3DuplicateCommand
  功    能：验证3重复命令的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool Test3DuplicateCommand() {
  bool ok = true;
  OnlinePair pair;
  pair.InitAdventure(BattleDeck({kStrike, kDraw}),
                     BattleDeck({kStrike, kDraw}));
  ok = ok && pair.JoinAndStart(protocol::BattleId{120});
  battle::BattleSnapshot snap = *pair.hostClient->latestSnapshot();
  const battle::CardView* hostStrike = FindCard(snap, kHostSeat, kStrike);
  const battle::EntityId enemy = snap.enemies[0].combatant.id;
  const battle::CommandId hostId = pair.HostSubmit(
      snap.stamp, battle::PlayCardCommand{hostStrike->id, {enemy}});
  ok = ok && pair.Pump([&pair]() {
    return pair.BothSynced(protocol::BattleId{120}) &&
           pair.hostClient->latestSnapshot()->enemies[0].combatant.hp == 30;
  });
  const battle::BattleSnapshot beforeHost = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot beforeGuest = *pair.guest->latestSnapshot();
  const std::size_t hostMark = pair.hostUpdates.size();
  ok = ok && pair.hostClient->Resend(hostId);
  ok = ok && pair.Pump([&pair, hostMark, hostId]() {
    return FindResult(pair.hostUpdates, hostId, hostMark) != nullptr;
  });
  const battle::CommandResult* hostDuplicate =
      FindResult(pair.hostUpdates, hostId, hostMark);
  bool hostDuplicateHadFrame = false;
  for (std::size_t i = hostMark; i < pair.hostUpdates.size(); ++i) {
    for (const battle::CommandResult& result : pair.hostUpdates[i].results) {
      if (result.key.id == hostId) {
        hostDuplicateHadFrame =
            hostDuplicateHadFrame || pair.hostUpdates[i].frame.has_value();
      }
    }
  }
  const battle::BattleSnapshot afterHost = *pair.hostClient->latestSnapshot();
  ok = ok && hostDuplicate != nullptr &&
       hostDuplicate->state == battle::CommandState::Resolved &&
       hostDuplicate->error == battle::CommandError::None &&
       !hostDuplicateHadFrame && SameSnapshot(beforeHost, afterHost) &&
       FindPlayer(afterHost, kHostSeat)->energy == 2 &&
       FindPlayer(afterHost, kHostSeat)->hand.size() == 1 &&
       afterHost.enemies[0].combatant.hp == 30;

  const battle::CardView* guestStrike =
      FindCard(afterHost, kGuestSeat, kStrike);
  const std::size_t guestMark = pair.guestUpdates.size();
  const battle::CommandId guestId = pair.GuestSubmit(
      afterHost.stamp, battle::PlayCardCommand{guestStrike->id, {enemy}});
  ok = ok && pair.guest->Resend(ToProtocol(guestId));
  ok = ok && pair.Pump([&pair, guestMark, guestId]() {
    std::size_t receipts = 0;
    bool hasFrameInReceiptUpdate = false;
    for (std::size_t i = guestMark; i < pair.guestUpdates.size(); ++i) {
      for (const battle::CommandResult& result : pair.guestUpdates[i].results) {
        if (result.key.id == guestId) {
          ++receipts;
          hasFrameInReceiptUpdate =
              hasFrameInReceiptUpdate || pair.guestUpdates[i].frame.has_value();
        }
      }
    }
    return receipts >= 2 && !hasFrameInReceiptUpdate &&
           pair.BothSynced(protocol::BattleId{120}) &&
           pair.hostClient->latestSnapshot()->enemies[0].combatant.hp == 20;
  });
  std::size_t guestReceipts = 0;
  bool guestReceiptHadFrame = false;
  bool guestReceiptsResolved = true;
  for (std::size_t i = guestMark; i < pair.guestUpdates.size(); ++i) {
    for (const battle::CommandResult& result : pair.guestUpdates[i].results) {
      if (result.key.id == guestId) {
        ++guestReceipts;
        guestReceiptHadFrame =
            guestReceiptHadFrame || pair.guestUpdates[i].frame.has_value();
        guestReceiptsResolved =
            guestReceiptsResolved &&
            result.state == battle::CommandState::Resolved &&
            result.error == battle::CommandError::None;
      }
    }
  }
  const battle::BattleSnapshot afterGuestDup = *pair.guest->latestSnapshot();
  const battle::BattleSnapshot hostAfterGuestDup =
      *pair.hostClient->latestSnapshot();
  ok = ok && guestReceipts == 2 && !guestReceiptHadFrame &&
       guestReceiptsResolved &&
       SameSnapshot(afterGuestDup, hostAfterGuestDup) &&
       FindPlayer(afterGuestDup, kGuestSeat)->energy == 2 &&
       FindPlayer(afterGuestDup, kGuestSeat)->hand.size() == 1 &&
       afterGuestDup.enemies[0].combatant.hp == 20 &&
       CountEvents<battle::DamageAppliedEvent>(pair.hostUpdates, hostMark) ==
           2 &&
       CountEvents<battle::DamageAppliedEvent>(pair.guestUpdates, guestMark) ==
           2;
  return ok;
}

/***************************************************************************
  函数名称：Test4EndTurnAndCancel
  功    能：验证4结束回合与取消的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool Test4EndTurnAndCancel() {
  bool ok = true;
  OnlinePair pair;
  pair.InitAdventure(BattleDeck({kStrike, kDraw}),
                     BattleDeck({kStrike, kDraw}));
  ok = ok && pair.JoinAndStart(protocol::BattleId{130});
  battle::BattleSnapshot snap = *pair.hostClient->latestSnapshot();
  const battle::BattleVersion initialVersion = snap.stamp.version;
  const battle::CommandId endId =
      pair.HostSubmit(snap.stamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> h =
        pair.hostClient->latestSnapshot();
    return h.has_value() && FindPlayer(*h, kHostSeat)->ready &&
           pair.BothSynced(protocol::BattleId{130});
  });
  snap = *pair.hostClient->latestSnapshot();
  ok = ok && snap.stamp.round == 1 && FindPlayer(snap, kHostSeat)->ready &&
       !FindPlayer(snap, kGuestSeat)->ready &&
       FindResult(pair.hostUpdates, endId)->error == battle::CommandError::None;

  const battle::CommandId cancelId =
      pair.HostSubmit(snap.stamp, battle::CancelEndTurnCommand{});
  ok = ok && pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> h =
        pair.hostClient->latestSnapshot();
    return h.has_value() && !FindPlayer(*h, kHostSeat)->ready &&
           pair.BothSynced(protocol::BattleId{130});
  });
  snap = *pair.hostClient->latestSnapshot();
  ok = ok && snap.stamp.round == 1 && snap.stamp.version > initialVersion &&
       FindResult(pair.hostUpdates, cancelId)->error ==
           battle::CommandError::None &&
       CountEvents<battle::ReadyChangedEvent>(pair.hostUpdates) == 2;

  const battle::CommandId endAgain =
      pair.HostSubmit(snap.stamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> h =
        pair.hostClient->latestSnapshot();
    return h.has_value() && FindPlayer(*h, kHostSeat)->ready &&
           pair.BothSynced(protocol::BattleId{130});
  });
  snap = *pair.hostClient->latestSnapshot();
  const battle::CommandId guestEnd =
      pair.GuestSubmit(snap.stamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> h =
        pair.hostClient->latestSnapshot();
    return h.has_value() && h->stamp.round == 2 &&
           pair.BothSynced(protocol::BattleId{130});
  });
  const battle::BattleSnapshot host = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot guest = *pair.guest->latestSnapshot();
  const int hostHp = FindPlayer(host, kHostSeat)->combatant.hp;
  const int guestHp = FindPlayer(host, kGuestSeat)->combatant.hp;
  ok = ok && SameSnapshot(host, guest) && host.stamp.round == 2 &&
       !FindPlayer(host, kHostSeat)->ready &&
       !FindPlayer(host, kGuestSeat)->ready && hostHp == 44 && guestHp == 44 &&
       FindPlayer(host, kHostSeat)->energy == 3 &&
       FindPlayer(host, kGuestSeat)->energy == 3 &&
       FindResult(pair.hostUpdates, endAgain) != nullptr &&
       FindResult(pair.guestUpdates, guestEnd) != nullptr &&
       CountEvents<battle::DamageAppliedEvent>(pair.guestUpdates) == 2;
  return ok;
}

/***************************************************************************
  函数名称：Test5ChoiceInvalidAndRecovery
  功    能：验证5选择无效与恢复的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool Test5ChoiceInvalidAndRecovery() {
  bool ok = true;
  OnlinePair pair;
  pair.InitAdventure(BattleDeck({kStrike, kDraw}),
                     BattleDeck({kChoice, kDraw}));
  ok = ok && pair.JoinAndStart(protocol::BattleId{140});
  battle::BattleSnapshot snap = *pair.hostClient->latestSnapshot();
  const battle::CardView* choice = FindCard(snap, kGuestSeat, kChoice);
  const battle::PlayerId hostBefore = kHostSeat;
  ok = ok && choice != nullptr && FindPlayer(snap, hostBefore) != nullptr;

  const battle::CommandId playId =
      pair.GuestSubmit(snap.stamp, battle::PlayCardCommand{choice->id, {}});
  ok = ok && pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> h =
        pair.hostClient->latestSnapshot();
    return h.has_value() && h->pendingChoice.has_value() &&
           pair.BothSynced(protocol::BattleId{140});
  });
  snap = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot guestSnap = *pair.guest->latestSnapshot();
  ok = ok && SameSnapshot(snap, guestSnap) && snap.pendingChoice.has_value() &&
       snap.pendingChoice->owner == kGuestSeat &&
       snap.pendingChoice->rule.domain == battle::TargetDomain::OwnHand &&
       snap.pendingChoice->options.empty() &&
       snap.pendingChoice->cardOptions.empty() && guestSnap.pendingChoice &&
       guestSnap.pendingChoice->options.size() == 1 &&
       guestSnap.pendingChoice->cardOptions.size() == 1 &&
       std::holds_alternative<battle::CardInstanceId>(
           guestSnap.pendingChoice->options[0]);
  const battle::CommandResult* playResult =
      FindResult(pair.guestUpdates, playId);
  ok = ok && playResult != nullptr &&
       playResult->state == battle::CommandState::WaitingForInput &&
       playResult->pendingChoice == snap.pendingChoice->request &&
       CountEvents<battle::ChoiceRequestedEvent>(pair.hostUpdates) == 1;
  bool hostSawGuestReceipt = false;
  for (const battle::BattleUpdate& update : pair.hostUpdates) {
    for (const battle::CommandResult& result : update.results) {
      hostSawGuestReceipt =
          hostSawGuestReceipt || result.key.player == kGuestSeat;
    }
  }
  ok = ok && !hostSawGuestReceipt;

  const battle::ChoiceView pending = *guestSnap.pendingChoice;
  const battle::BattleVersion waitingVersion = snap.stamp.version;
  const battle::EventSequence waitingEvent = snap.lastEvent;
  const battle::ClientSequence seqBeforeInvalid =
      pair.guest->Session()->NextClientSequence();
  const std::size_t invalidMark = pair.guestUpdates.size();
  const battle::CommandId invalidId = pair.GuestSubmit(
      snap.stamp, battle::ChooseCardsCommand{pending.request, {}});
  ok = ok && pair.Pump([&pair, invalidMark, invalidId]() {
    return FindResult(pair.guestUpdates, invalidId, invalidMark) != nullptr;
  });
  const battle::CommandResult* invalid =
      FindResult(pair.guestUpdates, invalidId, invalidMark);
  ok =
      ok && invalid != nullptr &&
      invalid->state == battle::CommandState::Rejected &&
      invalid->error == battle::CommandError::InvalidChoice &&
      invalid->nextExpectedSequence == seqBeforeInvalid + 1 &&
      pair.guest->Session()->NextClientSequence() == seqBeforeInvalid + 1 &&
      pair.Pump([&pair]() { return pair.BothSynced(protocol::BattleId{140}); });
  snap = *pair.hostClient->latestSnapshot();
  ok = ok && snap.stamp.version == waitingVersion &&
       snap.lastEvent == waitingEvent && snap.pendingChoice.has_value() &&
       snap.pendingChoice->request == pending.request;

  const std::size_t wrongKindMark = pair.guestUpdates.size();
  const battle::CommandId wrongKindId =
      pair.GuestSubmit(snap.stamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair, wrongKindMark, wrongKindId]() {
    return FindResult(pair.guestUpdates, wrongKindId, wrongKindMark) != nullptr;
  });
  const battle::CommandResult* wrongKind =
      FindResult(pair.guestUpdates, wrongKindId, wrongKindMark);
  ok =
      ok && wrongKind != nullptr &&
      wrongKind->error == battle::CommandError::WaitingForChoice &&
      pair.Pump([&pair]() { return pair.BothSynced(protocol::BattleId{140}); });
  snap = *pair.hostClient->latestSnapshot();
  ok = ok && snap.pendingChoice.has_value() &&
       snap.stamp.version == waitingVersion;

  const battle::CardInstanceId selected =
      std::get<battle::CardInstanceId>(pending.options.front());
  const std::size_t replyMark = pair.guestUpdates.size();
  const battle::CommandId replyId = pair.GuestSubmit(
      snap.stamp, battle::ChooseCardsCommand{pending.request, {selected}});
  ok = ok && pair.Pump([&pair, replyMark, replyId]() {
    const std::optional<battle::BattleSnapshot> h =
        pair.hostClient->latestSnapshot();
    const battle::CommandResult* result =
        FindResult(pair.guestUpdates, replyId, replyMark);
    return h.has_value() && !h->pendingChoice.has_value() &&
           result != nullptr &&
           result->state == battle::CommandState::Resolved &&
           pair.BothSynced(protocol::BattleId{140});
  });
  snap = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot guestAfter = *pair.guest->latestSnapshot();
  ok = ok && SameSnapshot(snap, guestAfter) &&
       !snap.pendingChoice.has_value() && snap.stamp.version > waitingVersion &&
       CountEvents<battle::CardMovedEvent>(pair.guestUpdates, replyMark) == 2 &&
       CountEvents<battle::StatusChangedEvent>(pair.guestUpdates, replyMark) ==
           1;
  const battle::PlayerView* guestView = FindPlayer(snap, kGuestSeat);
  bool hasStrength = false;
  if (guestView != nullptr) {
    for (const battle::StatusView& status : guestView->combatant.statuses) {
      if (status.type == kStrengthStatus && status.stacks == 2) {
        hasStrength = true;
      }
    }
  }
  const auto* initiatingResult =
      FindResult(pair.guestUpdates, playId, replyMark);
  ok = ok && initiatingResult &&
       initiatingResult->state == battle::CommandState::Resolved &&
       initiatingResult->version == snap.stamp.version;
  ok = ok && hasStrength && snap.phase == battle::BattlePhase::PlayerAction &&
       snap.stamp.round == 1;
  return ok;
}

/***************************************************************************
  函数名称：Test6BothEndsConsistent
  功    能：验证6双方结束一致的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool Test6BothEndsConsistent() {
  bool ok = true;
  OnlinePair pair;
  pair.InitAdventure(BattleDeck({kStrike, kStrike, kDraw}),
                     BattleDeck({kStrike, kStrike, kDraw}));
  ok = ok && pair.JoinAndStart(protocol::BattleId{150});
  battle::BattleSnapshot snap = *pair.hostClient->latestSnapshot();
  const battle::CardView* hostStrike = nullptr;
  const battle::CardView* guestStrike = nullptr;
  const battle::EntityId enemy = snap.enemies[0].combatant.id;
  for (int round = 0; round < 2; ++round) {
    snap = *pair.hostClient->latestSnapshot();
    hostStrike = FindCard(snap, kHostSeat, kStrike);
    guestStrike = FindCard(snap, kGuestSeat, kStrike);
    if (hostStrike == nullptr || guestStrike == nullptr) {
      return false;
    }
    pair.HostSubmit(snap.stamp,
                    battle::PlayCardCommand{hostStrike->id, {enemy}});
    ok = ok && pair.Pump([&pair]() {
      return pair.BothSynced(protocol::BattleId{150});
    });
    snap = *pair.hostClient->latestSnapshot();
    guestStrike = FindCard(snap, kGuestSeat, kStrike);
    pair.GuestSubmit(snap.stamp,
                     battle::PlayCardCommand{guestStrike->id, {enemy}});
    ok = ok && pair.Pump([&pair]() {
      return pair.BothSynced(protocol::BattleId{150});
    });
    snap = *pair.hostClient->latestSnapshot();
    if (snap.outcome.has_value()) {
      break;
    }
    pair.HostSubmit(snap.stamp, battle::EndTurnCommand{});
    ok = ok && pair.Pump([&pair]() {
      return pair.BothSynced(protocol::BattleId{150});
    });
    snap = *pair.hostClient->latestSnapshot();
    pair.GuestSubmit(snap.stamp, battle::EndTurnCommand{});
    ok = ok && pair.Pump([&pair, round]() {
      const std::optional<battle::BattleSnapshot> h =
          pair.hostClient->latestSnapshot();
      return h.has_value() && pair.BothSynced(protocol::BattleId{150}) &&
             (h->stamp.round > static_cast<std::uint32_t>(round + 1) ||
              h->outcome.has_value());
    });
  }
  const std::vector<battle::BattleFrame> hostFrames =
      CollectFrames(pair.hostUpdates);
  const std::vector<battle::BattleFrame> guestFrames =
      CollectFrames(pair.guestUpdates);
  ok = ok && hostFrames.size() == guestFrames.size() &&
       hostFrames.size() >= 7 &&
       SameSnapshot(*pair.hostClient->latestSnapshot(),
                    *pair.guest->latestSnapshot()) &&
       pair.hostClient->latestSnapshot()->stamp.battle ==
           battle::BattleId{150} &&
       pair.hostClient->latestSnapshot()->stamp.version ==
           pair.guest->latestSnapshot()->stamp.version &&
       pair.hostClient->latestSnapshot()->lastEvent ==
           pair.guest->latestSnapshot()->lastEvent;
  for (std::size_t i = 0; i < hostFrames.size() && i < guestFrames.size();
       ++i) {
    ok = ok &&
         BytesOf(EncodeFrame(hostFrames[i])) ==
             BytesOf(EncodeFrame(guestFrames[i])) &&
         hostFrames[i].snapshot.stamp.version >
             (i == 0 ? battle::BattleVersion{0}
                     : hostFrames[i - 1].snapshot.stamp.version);
  }
  ok = ok &&
       pair.hostClient->FinalResolution().has_value() ==
           pair.hostClient->latestSnapshot()->outcome.has_value() &&
       pair.guest->FinalResolution().has_value() ==
           pair.guest->latestSnapshot()->outcome.has_value();
  return ok;
}

/***************************************************************************
  函数名称：Test7DeadTeammateRevival
  功    能：验证7死亡队友复活的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool Test7DeadTeammateRevival() {
  bool ok = true;
  OnlinePair pair;
  pair.InitAdventure(BattleDeck({kBurn, kStrike}), BattleDeck({kKill}), 2, 80,
                     50, 50);
  ok = ok && pair.JoinAndStart(protocol::BattleId{160}, kFirstRoom);
  battle::BattleSnapshot snap = *pair.hostClient->latestSnapshot();
  ok = ok && FindPlayer(snap, kHostSeat)->combatant.hp == 2 &&
       FindPlayer(snap, kHostSeat)->combatant.maxHp == 80;
  const battle::CardView* burn = FindCard(snap, kHostSeat, kBurn);
  const battle::CommandId burnId =
      pair.HostSubmit(snap.stamp, battle::PlayCardCommand{burn->id, {}});
  ok = ok && pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> h =
        pair.hostClient->latestSnapshot();
    return h.has_value() && FindPlayer(*h, kHostSeat)->combatant.hp == 0 &&
           pair.BothSynced(protocol::BattleId{160});
  });
  snap = *pair.hostClient->latestSnapshot();
  ok = ok && FindResult(pair.hostUpdates, burnId) != nullptr &&
       CountEvents<battle::PlayerDiedEvent>(pair.hostUpdates) == 1 &&
       !snap.outcome.has_value() && pair.host->BattleRunning() &&
       FindPlayer(*pair.guest->latestSnapshot(), kHostSeat)->combatant.hp == 0;

  const battle::CardView* kill = FindCard(snap, kGuestSeat, kKill);
  const battle::EntityId enemy = snap.enemies[0].combatant.id;
  const std::size_t winMark = pair.guestUpdates.size();
  const battle::CommandId killId =
      pair.GuestSubmit(snap.stamp, battle::PlayCardCommand{kill->id, {enemy}});
  ok = ok && pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> h =
        pair.hostClient->latestSnapshot();
    const std::optional<battle::BattleSnapshot> g =
        pair.guest->latestSnapshot();
    return h.has_value() && g.has_value() && h->outcome.has_value() &&
           pair.BothSynced(protocol::BattleId{160});
  });
  const battle::BattleSnapshot host = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot guest = *pair.guest->latestSnapshot();
  ok = ok && SameSnapshot(host, guest) &&
       host.outcome == battle::BattleOutcome::Victory &&
       host.phase == battle::BattlePhase::Victory &&
       FindPlayer(host, kHostSeat)->combatant.hp == 1 &&
       FindPlayer(host, kHostSeat)->combatant.maxHp == 80 &&
       FindPlayer(host, kGuestSeat)->combatant.hp == 50 &&
       FindResult(pair.guestUpdates, killId) != nullptr &&
       !pair.host->BattleRunning() &&
       pair.host->CurrentRoom().phase == protocol::RoomPhase::Lobby;
  const std::vector<battle::BattleFrame> frames =
      CollectFrames(pair.guestUpdates);
  ok = ok && !frames.empty();
  const battle::BattleFrame& terminal = frames.back();
  std::size_t enemyDiedIndex = terminal.events.size();
  std::size_t revivedIndex = terminal.events.size();
  std::size_t battleEndedIndex = terminal.events.size();
  for (std::size_t i = 0; i < terminal.events.size(); ++i) {
    if (std::holds_alternative<battle::EnemyDiedEvent>(
            terminal.events[i].data)) {
      enemyDiedIndex = i;
    }
    if (const auto* revived =
            std::get_if<battle::PlayerRevivedEvent>(&terminal.events[i].data)) {
      revivedIndex = i;
      ok = ok && revived->player == kHostSeat && revived->hp == 1 &&
           revived->maxHp == 80;
    }
    if (std::holds_alternative<battle::BattleEndedEvent>(
            terminal.events[i].data)) {
      battleEndedIndex = i;
    }
  }
  ok = ok && enemyDiedIndex < revivedIndex && revivedIndex < battleEndedIndex &&
       battleEndedIndex + 1 == terminal.events.size() &&
       CountEvents<battle::EnemyDiedEvent>(pair.guestUpdates, winMark) == 1 &&
       CountEvents<battle::PlayerRevivedEvent>(pair.guestUpdates, winMark) == 1;

  ok = ok && pair.adventure->ApplyTerminal(host) &&
       !pair.adventure->ApplyTerminal(host) &&
       pair.adventure->Defeated() == false &&
       pair.adventure->LastOutcome() == protocol::BattleOutcome::Victory &&
       pair.adventure->CompletedRooms().size() == 1 &&
       pair.adventure->CompletedRooms()[0] == kFirstRoom;
  const std::vector<protocol::PlayerSetup> saved = pair.adventure->Players();
  ok = ok && saved.size() == 2 && saved[0].hp == 1 && saved[0].maxHp == 80 &&
       saved[0].permanentDeck.size() == 2 && saved[1].hp == 50 &&
       saved[1].permanentDeck.size() == 1;
  const std::vector<protocol::DeckEntry> offers{{ToProtocol(kStrike), true},
                                                {ToProtocol(kDraw), false}};
  ok = ok &&
       !pair.adventure->ChooseReward(protocol::BattleId{160},
                                     protocol::kHostPlayer, offers, 9) &&
       pair.adventure->ChooseReward(protocol::BattleId{160},
                                    protocol::kHostPlayer, offers, 0) &&
       !pair.adventure->ChooseReward(protocol::BattleId{160},
                                     protocol::kHostPlayer, offers, 0) &&
       pair.adventure->ChooseReward(protocol::BattleId{160},
                                    protocol::kGuestPlayer, offers,
                                    std::nullopt) &&
       !pair.adventure->ChooseReward(protocol::BattleId{160},
                                     protocol::kGuestPlayer, offers,
                                     std::nullopt);
  const std::vector<protocol::PlayerSetup> rewarded = pair.adventure->Players();
  ok = ok && rewarded[0].permanentDeck.size() == 3 &&
       rewarded[0].permanentDeck.back().definition == ToProtocol(kStrike) &&
       rewarded[0].permanentDeck.back().upgraded &&
       rewarded[1].permanentDeck.size() == 1;
  return ok;
}

/***************************************************************************
  函数名称：Test8DisconnectRestoreAndOldBattle
  功    能：验证8断线恢复与原战斗的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool Test8DisconnectRestoreAndOldBattle() {
  bool ok = true;
  OnlinePair pair;
  pair.InitAdventure(BattleDeck({kStrike, kStrike}),
                     BattleDeck({kStrike, kDraw}));
  ok = ok && pair.JoinAndStart(protocol::BattleId{200});
  const std::vector<protocol::PlayerSetup> entryPlayers =
      pair.adventure->Players();
  const protocol::RoomCheckpoint entryCheckpoint =
      *pair.adventure->SavedCheckpoint();
  battle::BattleSnapshot snap = *pair.hostClient->latestSnapshot();
  const battle::CardView* hostStrike = FindCard(snap, kHostSeat, kStrike);
  const battle::EntityId enemy = snap.enemies[0].combatant.id;
  pair.HostSubmit(snap.stamp, battle::PlayCardCommand{hostStrike->id, {enemy}});
  ok = ok && pair.Pump([&pair]() {
    return pair.BothSynced(protocol::BattleId{200}) &&
           pair.hostClient->latestSnapshot()->enemies[0].combatant.hp == 30;
  });
  const battle::BattleViewStamp oldStamp =
      pair.hostClient->latestSnapshot()->stamp;
  const std::size_t stopMark = pair.hostUpdates.size();
  pair.guest.reset();
  ok = ok && pair.Pump([&pair]() {
    return !pair.host->BattleRunning() &&
           pair.host->PendingRestoredBattle() == protocol::BattleId{201};
  });
  ok = ok && pair.host->PendingRestoredBattle() == protocol::BattleId{201} &&
       pair.host->CurrentRoom().phase == protocol::RoomPhase::Lobby &&
       !pair.host->GuestJoined() &&
       pair.adventure->ActiveBattle() == protocol::BattleId{201} &&
       pair.adventure->SavedCheckpoint().has_value() &&
       pair.adventure->SavedCheckpoint()->entry.room == kFirstRoom &&
       pair.adventure->SavedCheckpoint()->entry.battleSeed == kSeed;
  bool sawStopped = false;
  for (std::size_t i = stopMark; i < pair.hostUpdates.size(); ++i) {
    sawStopped = sawStopped || (pair.hostUpdates[i].stopped.has_value() &&
                                *pair.hostUpdates[i].stopped ==
                                    battle::BattleStopReason::RoomAborted);
  }
  ok = ok && sawStopped;
  const std::vector<protocol::PlayerSetup> afterAbort =
      pair.adventure->Players();
  ok = ok && afterAbort.size() == 2 && afterAbort[0].hp == entryPlayers[0].hp &&
       afterAbort[0].permanentDeck.size() == 2 &&
       afterAbort[1].hp == entryPlayers[1].hp &&
       afterAbort[1].permanentDeck.size() == 2 &&
       entryCheckpoint.beforeRoom.players.size() == 2 &&
       entryCheckpoint.entry.encounter == Encounter();

  ok = ok && pair.ConnectGuest("GuestAgain");
  ok = ok && pair.Pump([&pair]() {
    return pair.host->GuestJoined() && pair.guest->JoinAccepted();
  });
  ok = ok && pair.host->PendingRestoredBattle() == protocol::BattleId{201};
  pair.guest->SendReady(true);
  pair.hostClient->SetLocalReady(true);
  ok = ok && pair.Pump([&pair]() {
    return pair.BothSynced(protocol::BattleId{201});
  });
  const battle::BattleSnapshot freshHost = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot freshGuest = *pair.guest->latestSnapshot();
  ok = ok && SameSnapshot(freshHost, freshGuest) &&
       freshHost.stamp.battle == battle::BattleId{201} &&
       freshHost.stamp.version == 1 && freshHost.stamp.round == 1 &&
       freshHost.enemies[0].combatant.hp == 40 &&
       !freshHost.outcome.has_value() &&
       FindPlayer(freshHost, kHostSeat)->combatant.hp == 50 &&
       FindPlayer(freshHost, kGuestSeat)->combatant.hp == 50 &&
       !pair.host->PendingRestoredBattle().has_value() &&
       pair.host->BattleRunning() &&
       pair.host->ActiveBattle() == protocol::BattleId{201} &&
       pair.adventure->ActiveBattle() == protocol::BattleId{201};

  const std::size_t hostOldMark = pair.hostUpdates.size();
  const battle::CommandId hostOld =
      pair.HostSubmit(oldStamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair, hostOldMark, hostOld]() {
    return HasResultError(pair.hostUpdates, hostOld,
                          battle::CommandError::WrongBattle, hostOldMark);
  });
  ok = ok && pair.Pump([&pair]() {
    return pair.BothSynced(protocol::BattleId{201});
  });
  ok = ok && pair.hostClient->latestSnapshot()->stamp.version == 1 &&
       pair.hostClient->latestSnapshot()->stamp.battle == battle::BattleId{201};
  const std::size_t hostValidMark = pair.hostUpdates.size();
  const battle::CommandId hostValid =
      pair.HostSubmit(freshHost.stamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair, hostValidMark, hostValid]() {
    return FindResult(pair.hostUpdates, hostValid, hostValidMark) != nullptr &&
           pair.BothSynced(protocol::BattleId{201});
  });
  const battle::CommandResult* hostValidResult =
      FindResult(pair.hostUpdates, hostValid, hostValidMark);
  ok = ok && hostValidResult != nullptr &&
       hostValidResult->error == battle::CommandError::None &&
       hostValidResult->order.has_value() && *hostValidResult->order == 1 &&
       hostValidResult->nextExpectedSequence == 2;

  const std::size_t guestOldMark = pair.guestUpdates.size();
  const battle::CommandId guestOld =
      pair.GuestSubmit(oldStamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair, guestOldMark, guestOld]() {
    return HasResultError(pair.guestUpdates, guestOld,
                          battle::CommandError::WrongBattle, guestOldMark);
  });
  ok = ok && pair.guest->Session()->NextClientSequence() == 1;
  ok = ok && pair.Pump([&pair]() {
    return pair.BothSynced(protocol::BattleId{201});
  });
  const battle::BattleSnapshot cur = *pair.guest->latestSnapshot();
  const battle::CardView* guestStrike = FindCard(cur, kGuestSeat, kStrike);
  const std::size_t guestValidMark = pair.guestUpdates.size();
  const battle::CommandId guestValid = pair.GuestSubmit(
      cur.stamp,
      battle::PlayCardCommand{guestStrike->id, {cur.enemies[0].combatant.id}});
  ok = ok && pair.Pump([&pair, guestValidMark, guestValid]() {
    const battle::CommandResult* result =
        FindResult(pair.guestUpdates, guestValid, guestValidMark);
    return result != nullptr && pair.BothSynced(protocol::BattleId{201}) &&
           pair.hostClient->latestSnapshot()->enemies[0].combatant.hp == 30;
  });
  const battle::CommandResult* guestValidResult =
      FindResult(pair.guestUpdates, guestValid, guestValidMark);
  ok = ok && guestValidResult != nullptr &&
       guestValidResult->error == battle::CommandError::None &&
       guestValidResult->order.has_value() && *guestValidResult->order == 2 &&
       guestValidResult->nextExpectedSequence == 2 &&
       pair.guest->Session()->NextClientSequence() == 2 &&
       pair.adventure->Players()[0].hp == entryPlayers[0].hp &&
       pair.adventure->Players()[0].permanentDeck.size() == 2 &&
       pair.hostClient->latestSnapshot()->stamp.battle == battle::BattleId{201};
  return ok;
}

/***************************************************************************
  函数名称：Test10UnackedCommandsAndSequences
  功    能：验证10未确认命令与序列的处理结果。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.JoinAndStart。
 ***************************************************************************/
bool Test10UnackedCommandsAndSequences() {
  bool ok = true;
  OnlinePair pair;
  pair.InitAdventure(BattleDeck({kStrike, kDraw}),
                     BattleDeck({kStrike, kDraw}));
  ok = ok && pair.JoinAndStart(protocol::BattleId{300});
  battle::BattleSnapshot snap = *pair.hostClient->latestSnapshot();
  const battle::CardView* guestStrike = FindCard(snap, kGuestSeat, kStrike);
  const battle::EntityId enemy = snap.enemies[0].combatant.id;
  ok = ok && guestStrike != nullptr;

  const std::size_t guestMark = pair.guestUpdates.size();
  const battle::CommandId first = pair.GuestSubmit(
      snap.stamp, battle::PlayCardCommand{guestStrike->id, {enemy}});
  const battle::CommandId second =
      pair.GuestSubmit(snap.stamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair, guestMark, first, second]() {
    return FindResult(pair.guestUpdates, first, guestMark) != nullptr &&
           FindResult(pair.guestUpdates, second, guestMark) != nullptr &&
           pair.BothSynced(protocol::BattleId{300}) &&
           pair.hostClient->latestSnapshot()->enemies[0].combatant.hp == 30;
  });
  const battle::CommandResult* firstResult =
      FindResult(pair.guestUpdates, first, guestMark);
  const battle::CommandResult* secondResult =
      FindResult(pair.guestUpdates, second, guestMark);
  ok = ok && firstResult != nullptr && secondResult != nullptr &&
       firstResult->state == battle::CommandState::Resolved &&
       firstResult->order.has_value() && *firstResult->order == 1 &&
       firstResult->nextExpectedSequence == 2 &&
       secondResult->state == battle::CommandState::Resolved &&
       secondResult->order.has_value() && *secondResult->order == 2 &&
       secondResult->nextExpectedSequence == 3 &&
       pair.guest->Session()->NextClientSequence() == 3;
  snap = *pair.hostClient->latestSnapshot();
  ok = ok && FindPlayer(snap, kGuestSeat)->energy == 2 &&
       FindPlayer(snap, kGuestSeat)->ready &&
       !FindPlayer(snap, kHostSeat)->ready;

  const std::size_t thirdMark = pair.guestUpdates.size();
  const battle::CommandId third =
      pair.GuestSubmit(snap.stamp, battle::CancelEndTurnCommand{});
  ok = ok && pair.Pump([&pair, thirdMark, third]() {
    const battle::CommandResult* result =
        FindResult(pair.guestUpdates, third, thirdMark);
    return result != nullptr &&
           !FindPlayer(*pair.hostClient->latestSnapshot(), kGuestSeat)->ready &&
           pair.BothSynced(protocol::BattleId{300});
  });
  const battle::CommandResult* thirdResult =
      FindResult(pair.guestUpdates, third, thirdMark);
  ok = ok && thirdResult != nullptr &&
       thirdResult->state == battle::CommandState::Resolved &&
       thirdResult->order.has_value() && *thirdResult->order == 3 &&
       thirdResult->nextExpectedSequence == 4 &&
       pair.guest->Session()->NextClientSequence() == 4;

  snap = *pair.hostClient->latestSnapshot();
  const std::size_t hostMark = pair.hostUpdates.size();
  const battle::CommandId hostEnd =
      pair.HostSubmit(snap.stamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair, hostMark, hostEnd]() {
    return FindResult(pair.hostUpdates, hostEnd, hostMark) != nullptr &&
           pair.BothSynced(protocol::BattleId{300});
  });
  const battle::CommandResult* hostEndResult =
      FindResult(pair.hostUpdates, hostEnd, hostMark);
  ok = ok && hostEndResult != nullptr &&
       hostEndResult->error == battle::CommandError::None &&
       hostEndResult->order.has_value() && *hostEndResult->order == 4 &&
       hostEndResult->nextExpectedSequence == 2;

  snap = *pair.hostClient->latestSnapshot();
  const std::size_t invalidMark = pair.guestUpdates.size();
  const battle::CommandId invalid = pair.GuestSubmit(
      snap.stamp,
      battle::PlayCardCommand{battle::CardInstanceId{999999}, {enemy}});
  ok = ok && pair.Pump([&pair, invalidMark, invalid]() {
    return FindResult(pair.guestUpdates, invalid, invalidMark) != nullptr;
  });
  const battle::CommandResult* invalidResult =
      FindResult(pair.guestUpdates, invalid, invalidMark);
  ok = ok && invalidResult != nullptr &&
       invalidResult->state == battle::CommandState::Rejected &&
       invalidResult->error == battle::CommandError::CardNotInHand &&
       invalidResult->order.has_value() && *invalidResult->order == 5 &&
       invalidResult->nextExpectedSequence == 5 &&
       pair.guest->Session()->NextClientSequence() == 5;
  ok = ok && pair.Pump([&pair]() {
    return pair.BothSynced(protocol::BattleId{300});
  });
  snap = *pair.hostClient->latestSnapshot();
  ok = ok && snap.stamp.round == 1 && !FindPlayer(snap, kGuestSeat)->ready;

  const std::size_t finalMark = pair.guestUpdates.size();
  const battle::CommandId finalId =
      pair.GuestSubmit(snap.stamp, battle::EndTurnCommand{});
  ok = ok && pair.Pump([&pair, finalMark, finalId]() {
    const std::optional<battle::BattleSnapshot> h =
        pair.hostClient->latestSnapshot();
    return FindResult(pair.guestUpdates, finalId, finalMark) != nullptr &&
           h.has_value() && h->stamp.round == 2 &&
           pair.BothSynced(protocol::BattleId{300});
  });
  const battle::CommandResult* finalResult =
      FindResult(pair.guestUpdates, finalId, finalMark);
  ok = ok && finalResult != nullptr &&
       finalResult->error == battle::CommandError::None &&
       finalResult->order.has_value() && *finalResult->order == 6 &&
       finalResult->nextExpectedSequence == 6 &&
       pair.guest->Session()->NextClientSequence() == 6;
  return ok;
}

}  // namespace

/***************************************************************************
  函数名称：RunRealCoreIntegrationTests
  功    能：执行实际核心集成测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 Check、Test1StartIndependentHands、TestPrivatePilesAndMixedSeatReceipts。
 ***************************************************************************/
bool RunRealCoreIntegrationTests() {
  Check(
      Test1StartIndependentHands(),
      "real integration 1: two-player start with independent hands, energy and intents");
  Check(
      TestPrivatePilesAndMixedSeatReceipts(),
      "real TCP: seat-private pile faces and per-receipt routing in mixed-seat update");
  Check(
      TestFacadeConfirmsOnlyMatchingTerminalReceiptAndVersion(),
      "battle facade: multiple choices wait for owning receipt and snapshot, with one action in flight");
  Check(
      TestGuardedDragonKeepsHudButCannotBeAimed(),
      "battle facade: guarded Dragon retains health and intent but cannot be aimed; poison is not duplicated");
  Check(
      TestEnemyIntentUsesLocalDamageWithoutTargetLabels(),
      "battle facade: both seats display local multi-hit damage without target-scope labels");
  Check(
      Test2InterleavedPlays(),
      "real integration 2: host and guest interleaved plays share one authoritative state");
  Check(Test3DuplicateCommand(),
        "real integration 3: duplicate command repeats no cost, hp or draw");
  Check(
      Test4EndTurnAndCancel(),
      "real integration 4: both end turn, cancel end turn, then round advances with enemy action");
  Check(
      Test5ChoiceInvalidAndRecovery(),
      "real integration 5: mid-battle choice, invalid response rejects, valid response recovers");
  Check(
      Test6BothEndsConsistent(),
      "real integration 6: both ends keep identical snapshots, versions, frames and events");
  Check(
      Test7DeadTeammateRevival(),
      "real integration 7: dead teammate revives on victory and host GameState records reward");
  Check(
      Test8DisconnectRestoreAndOldBattle(),
      "real integration 8+9: disconnect restores entry state with fresh battle; old battle commands invalid");
  Check(
      Test10UnackedCommandsAndSequences(),
      "real integration 10: multiple unacknowledged commands keep consecutive sequences and rule rejects consume sequence");
  return FinishSuite("cts_real_network_tests/integration");
}

}  // namespace cts::test
