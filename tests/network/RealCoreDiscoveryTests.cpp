/***************************************************************************
  文件名称：RealCoreDiscoveryTests.cpp
  功    能：验证实际核心发现相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 EventTestRegistry、BattleCoreAdapter、HostAdventure 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "EventTestRegistry.h"
#include "Network/BattleCoreAdapter.h"
#include "Network/HostAdventure.h"
#include "Network/HostSession.h"
#include "Network/OnlineBattleClient.h"
#include "Network/ProtocolConversions.h"
#include "Network/RoomDiscovery.h"
#include "Network/TcpSocket.h"
#include "Protocol/DiscoveryTypes.h"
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
  函数名称：BattleDeck
  功    能：取得战斗牌组。
  输入参数：ids：待处理的标识集合。
  返 回 值：牌组条目列表。
  说    明：供实际核心发现相关用例使用。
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
  说    明：供实际核心发现相关用例使用。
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
  说    明：处理过程中调用 SameStatuses。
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
    if (a.request != b.request || a.owner != b.owner ||
        a.rule.domain != b.rule.domain || a.rule.minCount != b.rule.minCount ||
        a.rule.maxCount != b.rule.maxCount ||
        a.options.size() != b.options.size()) {
      return false;
    }
    for (std::size_t i = 0; i < a.options.size(); ++i) {
      if (a.options[i].index() != b.options[i].index()) {
        return false;
      }
      if (std::holds_alternative<battle::EntityId>(a.options[i])) {
        if (std::get<battle::EntityId>(a.options[i]) !=
            std::get<battle::EntityId>(b.options[i])) {
          return false;
        }
      } else if (std::get<battle::CardInstanceId>(a.options[i]) !=
                 std::get<battle::CardInstanceId>(b.options[i])) {
        return false;
      }
    }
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
  }
  return true;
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
  函数名称：RealHostConfig
  功    能：取得实际房主配置。
  输入参数：无。
  返 回 值：房间发现配置。
  说    明：供实际核心发现相关用例使用。
 ***************************************************************************/
RoomDiscoveryConfig RealHostConfig() {
  RoomDiscoveryConfig config;
  config.bindAddress = "127.0.0.1";
  config.discoveryPort = 0;
  return config;
}

/***************************************************************************
  函数名称：RealClientConfig
  功    能：取得实际客户端配置。
  输入参数：port：通信端口。
  返 回 值：房间发现配置。
  说    明：供实际核心发现相关用例使用。
 ***************************************************************************/
RoomDiscoveryConfig RealClientConfig(std::uint16_t port) {
  RoomDiscoveryConfig config;
  config.bindAddress = "127.0.0.1";
  config.discoveryPort = port;
  config.queryTargets = {"127.0.0.1"};
  config.queryInterval = std::chrono::milliseconds(30);
  config.refreshMinInterval = std::chrono::milliseconds(10);
  config.roomTtl = std::chrono::milliseconds(1000);
  config.queryLifetime = std::chrono::milliseconds(1000);
  return config;
}

/***************************************************************************
  类型名称：DiscoveryPair
  功    能：保存发现配对相关的注册表、房主、房主客户端。
  说    明：通过 InitAdventure、StartDiscovery、Step 提供相关操作。
 ***************************************************************************/
struct DiscoveryPair {
  Registry registry;
  std::unique_ptr<HostSession> host;
  std::unique_ptr<HostBattleClient> hostClient;
  std::unique_ptr<HostAdventure> adventure;
  std::unique_ptr<RoomDiscoveryHost> discoveryHost;
  std::unique_ptr<RoomDiscoveryClient> discoveryClient;
  std::unique_ptr<GuestBattleClient> guest;
  std::vector<battle::BattleUpdate> hostUpdates;
  std::vector<battle::BattleUpdate> guestUpdates;

  /***************************************************************************
    函数名称：DiscoveryPair
    功    能：初始化 DiscoveryPair 对象。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 TcpSocket::Listen。
   ***************************************************************************/
  DiscoveryPair() {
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
    输入参数：hostDeck：房主牌组；guestDeck：访客牌组。
    返 回 值：无。
    说    明：用 std::move 转移传入数据，避免复制。
   ***************************************************************************/
  void InitAdventure(std::vector<battle::DeckEntry> hostDeck,
                     std::vector<battle::DeckEntry> guestDeck) {
    std::vector<battle::PlayerSetup> players;
    players.push_back(battle::PlayerSetup{
        kHostSeat, kCharacter, 50, 50, std::move(hostDeck), {}});
    players.push_back(battle::PlayerSetup{
        kGuestSeat, kCharacter, 50, 50, std::move(guestDeck), {}});
    adventure = std::make_unique<HostAdventure>(
        registry, kRun, std::move(players),
        std::vector<protocol::AdventureRoomId>{});
  }

  /***************************************************************************
    函数名称：StartDiscovery
    功    能：开始发现。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 RealHostConfig、discoveryHost->Start、RealClientConfig。
   ***************************************************************************/
  bool StartDiscovery() {
    discoveryHost = std::make_unique<RoomDiscoveryHost>(RealHostConfig());
    if (!discoveryHost->Start(*host, "Lan Battle")) {
      return false;
    }
    discoveryClient = std::make_unique<RoomDiscoveryClient>(
        RealClientConfig(discoveryHost->Port()));
    if (!discoveryClient->Start()) {
      return false;
    }
    return Pump([this]() { return discoveryClient->Rooms().size() == 1; });
  }

  /***************************************************************************
    函数名称：Step
    功    能：推进当前测试步骤。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 host->Poll、guest->Poll、discoveryHost->Poll。
   ***************************************************************************/
  void Step() {
    host->Poll();
    if (guest) {
      guest->Poll();
    }
    if (discoveryHost) {
      discoveryHost->Poll();
    }
    if (discoveryClient) {
      discoveryClient->Poll();
    }
    hostClient->Poll();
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
};

/***************************************************************************
  函数名称：TestDiscoverJoinBattleAndDiscoveryStop
  功    能：验证发现加入战斗与发现停止的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.StartDiscovery。
 ***************************************************************************/
void TestDiscoverJoinBattleAndDiscoveryStop() {
  DiscoveryPair pair;
  pair.InitAdventure(BattleDeck({kStrike, kStrike}),
                     BattleDeck({kStrike, kDraw}));
  const bool discovered = pair.StartDiscovery();
  Check(discovered, "real core: discovery finds live host room");
  if (!discovered) {
    return;
  }
  const std::vector<DiscoveredRoom> rooms = pair.discoveryClient->Rooms();
  const DiscoveredRoom room = rooms.front();
  Check(rooms.size() == 1 && room.room == kRoom &&
            room.roomName == "Lan Battle" && room.hostName == "HostPlayer" &&
            room.hostAddress == "127.0.0.1" &&
            room.tcpPort == pair.host->Port() && room.playerCount == 1 &&
            room.maxPlayers == 2 &&
            room.roomPhase == protocol::DiscoveryRoomPhase::Lobby &&
            room.joinable,
        "real core: discovered fields match live host session");

  pair.guest = std::make_unique<GuestBattleClient>(
      room.hostAddress, room.tcpPort, room.room, "GuestPlayer");
  Check(pair.guest->Valid(),
        "real core: guest connects to discovered TCP port");
  if (!pair.guest->Valid()) {
    return;
  }
  Check(pair.guest->StartJoin(), "real core: guest sends join request");
  Check(pair.Pump([&pair]() {
    return pair.host->GuestJoined() && pair.guest->JoinAccepted();
  }),
        "real core: guest joins through existing TCP join validation");
  Check(pair.Pump([&pair]() {
    const std::vector<DiscoveredRoom> latest = pair.discoveryClient->Rooms();
    return latest.size() == 1 && latest.front().playerCount == 2 &&
           !latest.front().joinable &&
           latest.front().roomPhase == protocol::DiscoveryRoomPhase::Lobby;
  }),
        "real core: discovery shows full lobby as not joinable");

  pair.guest->SendReady(true);
  pair.hostClient->SetLocalReady(true);
  Check(pair.Pump([&pair]() {
    const protocol::RoomState state = pair.host->CurrentRoom();
    if (state.players.size() != 2) {
      return false;
    }
    return state.players[0].ready && state.players[1].ready;
  }),
        "real core: both seats ready before battle start");
  Check(pair.Pump([&pair]() {
    const std::vector<DiscoveredRoom> latest = pair.discoveryClient->Rooms();
    return latest.size() == 1 && latest.front().playerCount == 2 &&
           latest.front().roomPhase == protocol::DiscoveryRoomPhase::Lobby &&
           !latest.front().joinable;
  }),
        "real core: lobby phase stays not joinable when full");

  Check(pair.adventure->StartRoomBattle(*pair.host, protocol::BattleId{200},
                                        kFirstRoom, kSeed, Encounter()),
        "real core: host adventure starts real battle");
  Check(
      pair.Pump([&pair]() { return pair.BothSynced(protocol::BattleId{200}); }),
      "real core: initial snapshots synchronized after start");
  const battle::BattleSnapshot initial = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot initialGuest = *pair.guest->latestSnapshot();
  Check(initial.stamp.version == 1 && initial.stamp.round == 1 &&
            initial.phase == battle::BattlePhase::PlayerAction &&
            SameSnapshot(initial, initialGuest),
        "real core: both clients share initial real core snapshot");
  Check(pair.Pump([&pair]() {
    const std::vector<DiscoveredRoom> latest = pair.discoveryClient->Rooms();
    return latest.size() == 1 &&
           latest.front().roomPhase == protocol::DiscoveryRoomPhase::InBattle &&
           !latest.front().joinable && latest.front().playerCount == 2 &&
           latest.front().tcpPort == pair.host->Port();
  }),
        "real core: discovery reports InBattle while battle runs");

  pair.discoveryHost->Stop();
  pair.discoveryClient->Stop();
  pair.discoveryHost->Stop();
  pair.discoveryClient->Stop();
  Check(!pair.discoveryHost->Running() && !pair.discoveryClient->Running(),
        "real core: discovery services stop repeatably during battle");

  battle::BattleSnapshot snap = *pair.hostClient->latestSnapshot();
  const battle::CardView* hostStrike = FindCard(snap, kHostSeat, kStrike);
  Check(hostStrike != nullptr, "real core: host has strike card in hand");
  if (hostStrike == nullptr) {
    return;
  }
  const battle::EntityId enemy = snap.enemies[0].combatant.id;
  pair.hostClient->submit(snap.stamp,
                          battle::PlayCardCommand{hostStrike->id, {enemy}});
  Check(pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> current =
        pair.hostClient->latestSnapshot();
    return current.has_value() && current->enemies[0].combatant.hp == 30 &&
           pair.BothSynced(protocol::BattleId{200});
  }),
        "real core: card play resolves after discovery stops");
  snap = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot guestAfterPlay = *pair.guest->latestSnapshot();
  Check(SameSnapshot(snap, guestAfterPlay) &&
            snap.enemies[0].combatant.hp == 30 &&
            FindPlayer(snap, kHostSeat)->energy == 2 &&
            FindPlayer(snap, kHostSeat)->hand.size() == 1 &&
            FindPlayer(snap, kGuestSeat)->energy == 3,
        "real core: play snapshot matches on both ends");

  pair.hostClient->submit(snap.stamp, battle::EndTurnCommand{});
  Check(pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> current =
        pair.hostClient->latestSnapshot();
    return current.has_value() && FindPlayer(*current, kHostSeat)->ready &&
           pair.BothSynced(protocol::BattleId{200});
  }),
        "real core: host end turn reaches ready state");
  snap = *pair.hostClient->latestSnapshot();
  Check(snap.stamp.round == 1 && FindPlayer(snap, kHostSeat)->ready &&
            !FindPlayer(snap, kGuestSeat)->ready &&
            SameSnapshot(snap, *pair.guest->latestSnapshot()),
        "real core: host ready snapshot consistent");

  pair.guest->submit(snap.stamp, battle::EndTurnCommand{});
  Check(pair.Pump([&pair]() {
    const std::optional<battle::BattleSnapshot> current =
        pair.hostClient->latestSnapshot();
    return current.has_value() && current->stamp.round == 2 &&
           pair.BothSynced(protocol::BattleId{200});
  }),
        "real core: both end turns advances to round two");
  const battle::BattleSnapshot roundTwo = *pair.hostClient->latestSnapshot();
  const battle::BattleSnapshot roundTwoGuest = *pair.guest->latestSnapshot();
  const int hostHp = FindPlayer(roundTwo, kHostSeat)->combatant.hp;
  const int guestHp = FindPlayer(roundTwo, kGuestSeat)->combatant.hp;
  Check(SameSnapshot(roundTwo, roundTwoGuest) && roundTwo.stamp.round == 2 &&
            !FindPlayer(roundTwo, kHostSeat)->ready &&
            !FindPlayer(roundTwo, kGuestSeat)->ready &&
            FindPlayer(roundTwo, kHostSeat)->energy == 3 &&
            FindPlayer(roundTwo, kGuestSeat)->energy == 3 && hostHp == 44 &&
            guestHp == 44 && roundTwo.enemies[0].combatant.hp == 30,
        "real core: round two snapshots match on both ends");
  Check(pair.guest->Connected() && pair.host->BattleRunning(),
        "real core: TCP battle remains active with discovery stopped");
}

/***************************************************************************
  函数名称：TestFullWrongRoomAndClosedListener
  功    能：验证已满错误房间与关闭监听端的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 pair.InitAdventure、BattleDeck、pair.StartDiscovery。
 ***************************************************************************/
void TestFullWrongRoomAndClosedListener() {
  {
    DiscoveryPair pair;
    pair.InitAdventure(BattleDeck({kStrike, kDraw}),
                       BattleDeck({kStrike, kDraw}));
    const bool discovered = pair.StartDiscovery();
    Check(discovered, "full room: discovery finds host");
    if (discovered) {
      const DiscoveredRoom room = pair.discoveryClient->Rooms().front();
      pair.guest = std::make_unique<GuestBattleClient>(
          room.hostAddress, room.tcpPort, room.room, "GuestOne");
      Check(pair.guest->Valid() && pair.guest->StartJoin(),
            "full room: first guest joins");
      Check(pair.Pump([&pair]() {
        return pair.host->GuestJoined() && pair.guest->JoinAccepted();
      }),
            "full room: first guest accepted");
      GuestBattleClient second(room.hostAddress, room.tcpPort, room.room,
                               "GuestTwo");
      Check(second.Valid(), "full room: second guest connects TCP");
      if (second.Valid()) {
        second.StartJoin();
        const bool rejected = pair.Pump([&second]() {
          second.Poll();
          return second.Session()->JoinReason() ==
                 protocol::JoinRejectReason::RoomFull;
        });
        Check(rejected && !second.JoinAccepted(),
              "full room: second guest rejected with RoomFull");
      }
    }
  }
  {
    DiscoveryPair pair;
    pair.InitAdventure(BattleDeck({kStrike, kDraw}),
                       BattleDeck({kStrike, kDraw}));
    const bool discovered = pair.StartDiscovery();
    Check(discovered, "wrong room: discovery finds host");
    if (discovered) {
      const DiscoveredRoom room = pair.discoveryClient->Rooms().front();
      GuestBattleClient wrong(room.hostAddress, room.tcpPort,
                              protocol::RoomId{999}, "WrongRoom");
      Check(wrong.Valid(), "wrong room: guest connects TCP");
      if (wrong.Valid()) {
        wrong.StartJoin();
        const bool rejected = pair.Pump([&pair, &wrong]() {
          pair.host->Poll();
          wrong.Poll();
          return wrong.Session()->JoinReason() ==
                 protocol::JoinRejectReason::RoomNotFound;
        });
        Check(rejected && !wrong.JoinAccepted(),
              "wrong room: guest rejected with RoomNotFound");
      }
    }
  }
  {
    DiscoveryPair pair;
    pair.InitAdventure(BattleDeck({kStrike, kDraw}),
                       BattleDeck({kStrike, kDraw}));
    const bool discovered = pair.StartDiscovery();
    Check(discovered, "closed listener: discovery finds host before close");
    if (discovered) {
      const DiscoveredRoom room = pair.discoveryClient->Rooms().front();
      pair.host->Close();
      std::string error;
      GuestBattleClient late(room.hostAddress, room.tcpPort, room.room,
                             "LateGuest", 300, &error);
      Check(
          !late.Valid() && !error.empty(),
          "closed listener: direct TCP connect to stale discovery entry fails cleanly");
      Check(pair.discoveryHost->Running(),
            "closed listener: discovery service remains running until stopped");
      const bool expired = pair.Pump(
          [&pair]() { return pair.discoveryClient->Rooms().empty(); }, 3000);
      Check(
          expired,
          "closed host stops replying and cached entry expires without Closed item");
      pair.discoveryHost->Stop();
      pair.discoveryClient->Stop();
    }
  }
}

}  // namespace

/***************************************************************************
  函数名称：RunRealCoreDiscoveryTests
  功    能：执行实际核心发现测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 TestDiscoverJoinBattleAndDiscoveryStop、TestFullWrongRoomAndClosedListener、FinishSuite。
 ***************************************************************************/
bool RunRealCoreDiscoveryTests() {
  TestDiscoverJoinBattleAndDiscoveryStop();
  TestFullWrongRoomAndClosedListener();
  return FinishSuite("real core discovery");
}

}  // namespace cts::test
