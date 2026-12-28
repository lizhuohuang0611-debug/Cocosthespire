/***************************************************************************
  文件名称：SessionIntegrationTests.cpp
  功    能：验证会话集成相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 FakeBattleCore、ClientSession、FramedConnection 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <chrono>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

#include "FakeBattleCore.h"
#include "Network/ClientSession.h"
#include "Network/FramedConnection.h"
#include "Network/HostSession.h"
#include "Network/TcpSocket.h"
#include "Protocol/WireTypes.h"
#include "TestSupport.h"

namespace cts::test {

using namespace cts::network;
using namespace cts::protocol;

namespace {

constexpr RoomId kRoom = 42;
constexpr BattleId kBattle{100};
constexpr BattleId kRestoredBattle{101};

/***************************************************************************
  函数名称：MakeDeck
  功    能：计算卡牌定义编号列表中的构造牌组。
  输入参数：definitions：定义。
  返 回 值：卡牌定义编号列表。
  说    明：供会话集成相关用例使用。
 ***************************************************************************/
std::vector<CardDefinitionId> MakeDeck(
    std::initializer_list<std::uint32_t> definitions) {
  std::vector<CardDefinitionId> deck;
  for (std::uint32_t definition : definitions) {
    deck.push_back(static_cast<CardDefinitionId>(definition));
  }
  return deck;
}

const std::vector<CardDefinitionId> kHostDeck = MakeDeck({1, 77, 3, 4, 5, 6});
const std::vector<CardDefinitionId> kGuestDeck =
    MakeDeck({10, 11, 12, 13, 14, 15});

/***************************************************************************
  函数名称：PumpUntil
  功    能：轮询直到。
  输入参数：pollAll：轮询全部；done：是否已经完成；timeoutMs：等待上限，单位为毫秒，默认为 4000。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pollAll、done。
 ***************************************************************************/
template <typename PollAll, typename Done>
bool PumpUntil(PollAll pollAll, Done done, int timeoutMs = 4000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  while (true) {
    pollAll();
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
  函数名称：ConnectTo
  功    能：计算分帧连接中的连接转为。
  输入参数：port：通信端口。
  返 回 值：分帧连接。
  说    明：处理过程中调用 TcpSocket::Connect、FramedConnection。
 ***************************************************************************/
FramedConnection ConnectTo(std::uint16_t port) {
  std::string error;
  TcpSocket socket = TcpSocket::Connect("127.0.0.1", port, 2000, &error);
  return FramedConnection(std::move(socket));
}

/***************************************************************************
  函数名称：MakePlayer
  功    能：计算玩家入场配置中的构造玩家。
  输入参数：player：玩家身份；character：角色定义编号；deck：玩家永久牌组。
  返 回 值：玩家入场配置。
  说    明：供会话集成相关用例使用。
 ***************************************************************************/
PlayerSetup MakePlayer(PlayerId player, CharacterDefinitionId character,
                       const std::vector<CardDefinitionId>& deck) {
  PlayerSetup setup;
  setup.player = player;
  setup.character = character;
  setup.hp = 50;
  setup.maxHp = 50;
  for (CardDefinitionId definition : deck) {
    setup.permanentDeck.push_back(DeckEntry{definition, false});
  }
  return setup;
}

/***************************************************************************
  函数名称：MakeSetup
  功    能：构造入场配置。
  输入参数：battle：战斗场次。
  返 回 值：入场配置。
  说    明：处理过程中调用 MakePlayer。
 ***************************************************************************/
BattleSetup MakeSetup(BattleId battle) {
  BattleSetup setup;
  setup.battle = battle;
  setup.seed = 12345;
  setup.players.push_back(
      MakePlayer(kHostPlayer, CharacterDefinitionId{1}, kHostDeck));
  setup.players.push_back(
      MakePlayer(kGuestPlayer, CharacterDefinitionId{2}, kGuestDeck));
  setup.encounter.push_back(EnemyDefinitionId{1});
  return setup;
}

/***************************************************************************
  函数名称：MakeCheckpoint
  功    能：构造检查点。
  输入参数：无。
  返 回 值：房间检查点。
  说    明：处理过程中调用 MakePlayer。
 ***************************************************************************/
RoomCheckpoint MakeCheckpoint() {
  RoomCheckpoint checkpoint;
  checkpoint.beforeRoom.run = RunId{5};
  checkpoint.beforeRoom.players.push_back(
      MakePlayer(kHostPlayer, CharacterDefinitionId{1}, kHostDeck));
  checkpoint.beforeRoom.players.push_back(
      MakePlayer(kGuestPlayer, CharacterDefinitionId{2}, kGuestDeck));
  checkpoint.entry.room = AdventureRoomId{9};
  checkpoint.entry.battleSeed = 777;
  checkpoint.entry.encounter.push_back(EnemyDefinitionId{1});
  return checkpoint;
}

/***************************************************************************
  函数名称：MakeRestoreFactory
  功    能：构造恢复工厂。
  输入参数：无。
  返 回 值：恢复战斗工厂。
  说    明：供会话集成相关用例使用。
 ***************************************************************************/
RestoreBattleFactory MakeRestoreFactory() {
  return [](const RoomCheckpoint& checkpoint, BattleId fresh) {
    BattleSetup setup;
    setup.battle = fresh;
    setup.seed = checkpoint.entry.battleSeed;
    for (const RunPlayerState& player : checkpoint.beforeRoom.players) {
      setup.players.push_back(player);
    }
    for (EnemyDefinitionId enemy : checkpoint.entry.encounter) {
      setup.encounter.push_back(enemy);
    }
    return setup;
  };
}

/***************************************************************************
  函数名称：StampOf
  功    能：取得状态标记的。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：战斗标记。
  说    明：供会话集成相关用例使用。
 ***************************************************************************/
BattleViewStamp StampOf(const BattleSnapshot& snapshot) {
  BattleViewStamp stamp;
  stamp.battle = snapshot.stamp.battle;
  stamp.round = snapshot.stamp.round;
  stamp.version = snapshot.stamp.version;
  return stamp;
}

/***************************************************************************
  函数名称：FindPlayer
  功    能：计算玩家视图中的查找玩家。
  输入参数：snapshot：已发布的战斗状态快照；player：玩家身份。
  返 回 值：玩家视图指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
const PlayerView* FindPlayer(const BattleSnapshot& snapshot, PlayerId player) {
  for (const PlayerView& view : snapshot.players) {
    if (view.player == player) {
      return &view;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：FindCardByCost
  功    能：查找牌按费用。
  输入参数：player：玩家席位标识；cost：本次所需的费用。
  返 回 值：供界面读取的卡牌视图指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
const CardView* FindCardByCost(const PlayerView& player, std::int32_t cost) {
  for (const CardView& card : player.hand) {
    if (card.energyCost == cost) {
      return &card;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：FindResult
  功    能：计算命令回执中的查找结果。
  输入参数：results：结果；id：待定位的命令编号。
  返 回 值：命令的受理状态及错误信息指针，未找到时返回 nullptr。
  说    明：遇到不满足条件的输入时提前返回 nullptr。
 ***************************************************************************/
const CommandResult* FindResult(const std::vector<CommandResult>& results,
                                CommandId id) {
  for (const CommandResult& result : results) {
    if (result.key.id == id) {
      return &result;
    }
  }
  return nullptr;
}

/***************************************************************************
  函数名称：EventSequences
  功    能：取得事件序列。
  输入参数：events：本次发布的事件列表。
  返 回 值：事件序号列表。
  说    明：供会话集成相关用例使用。
 ***************************************************************************/
std::vector<EventSequence> EventSequences(
    const std::vector<BattleEvent>& events) {
  std::vector<EventSequence> result;
  for (const BattleEvent& event : events) {
    result.push_back(event.sequence);
  }
  return result;
}

/***************************************************************************
  函数名称：SameSnapshot
  功    能：比较两个快照是否一致。
  输入参数：left：左侧输入；right：右侧输入。
  返 回 值：匹配时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool SameSnapshot(const BattleSnapshot& left, const BattleSnapshot& right) {
  if (left.stamp.battle != right.stamp.battle ||
      left.stamp.round != right.stamp.round ||
      left.stamp.version != right.stamp.version) {
    return false;
  }
  if (left.phase != right.phase || left.outcome != right.outcome ||
      left.lastEvent != right.lastEvent) {
    return false;
  }
  if (left.pendingChoice.has_value() != right.pendingChoice.has_value()) {
    return false;
  }
  if (left.pendingChoice.has_value()) {
    const ChoiceView& a = *left.pendingChoice;
    const ChoiceView& b = *right.pendingChoice;
    if (a.request != b.request || a.owner != b.owner ||
        a.rule.domain != b.rule.domain || a.rule.minCount != b.rule.minCount ||
        a.rule.maxCount != b.rule.maxCount ||
        a.options.size() != b.options.size()) {
      return false;
    }
  }
  if (left.players.size() != right.players.size() ||
      left.enemies.size() != right.enemies.size()) {
    return false;
  }
  for (std::size_t i = 0; i < left.players.size(); ++i) {
    const PlayerView& a = left.players[i];
    const PlayerView& b = right.players[i];
    if (a.player != b.player || a.energy != b.energy || a.ready != b.ready ||
        a.combatant.id != b.combatant.id || a.combatant.hp != b.combatant.hp ||
        a.combatant.maxHp != b.combatant.maxHp ||
        a.combatant.block != b.combatant.block) {
      return false;
    }
    if (a.piles.draw != b.piles.draw || a.piles.discard != b.piles.discard ||
        a.piles.exhaust != b.piles.exhaust) {
      return false;
    }
    if (a.hand.size() != b.hand.size()) {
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
    const EnemyView& a = left.enemies[i];
    const EnemyView& b = right.enemies[i];
    if (a.combatant.id != b.combatant.id || a.combatant.hp != b.combatant.hp ||
        a.combatant.maxHp != b.combatant.maxHp ||
        a.combatant.block != b.combatant.block ||
        a.intent.has_value() != b.intent.has_value()) {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  类型名称：UpdateSummary
  功    能：保存更新摘要相关的结果、帧、已停止。
  说    明：包含 results、frames、stopped、resolutions 字段。
 ***************************************************************************/
struct UpdateSummary {
  std::vector<CommandResult> results;
  std::vector<BattleUpdate> frames;
  std::vector<BattleStopReason> stopped;
  std::vector<BattleResolution> resolutions;
};

/***************************************************************************
  函数名称：Summarize
  功    能：获取汇总信息。
  输入参数：updates：待处理的更新列表。
  返 回 值：更新摘要。
  说    明：供会话集成相关用例使用。
 ***************************************************************************/
UpdateSummary Summarize(const std::vector<BattleUpdate>& updates) {
  UpdateSummary summary;
  for (const BattleUpdate& update : updates) {
    for (const CommandResult& result : update.results) {
      summary.results.push_back(result);
    }
    if (update.frame.has_value()) {
      summary.frames.push_back(update);
    }
    if (update.stopped.has_value()) {
      summary.stopped.push_back(*update.stopped);
    }
    if (update.resolution.has_value()) {
      summary.resolutions.push_back(*update.resolution);
    }
  }
  return summary;
}

/***************************************************************************
  类型名称：TestHost
  功    能：保存测试房主相关的会话。
  说    明：通过 operator->、Core、Port 提供相关操作。
 ***************************************************************************/
struct TestHost {
  FakeBattleCore* core = nullptr;
  std::unique_ptr<HostSession> session;

  /***************************************************************************
    函数名称：TestHost
    功    能：初始化 TestHost 对象，接收敌人最大生命值、房间。
    输入参数：enemyMaxHp：敌人最大生命值，默认为 30；room：房间标识，默认为 kRoom。
    返 回 值：无。
    说    明：处理过程中调用 TcpSocket::Listen。
   ***************************************************************************/
  explicit TestHost(int enemyMaxHp = 30, RoomId room = kRoom) {
    std::string error;
    TcpSocket listener = TcpSocket::Listen("127.0.0.1", 0, 8, &error);
    auto owned = std::make_unique<FakeBattleCore>(enemyMaxHp);
    core = owned.get();
    session = std::make_unique<HostSession>(std::move(listener), room,
                                            "HostPlayer", std::move(owned));
  }

  /***************************************************************************
    函数名称：operator->
    功    能：实现 operator-> 运算。
    输入参数：无。
    返 回 值：房主会话指针。
    说    明：以 session.get() 为依据。
   ***************************************************************************/
  HostSession* operator->() const { return session.get(); }

  /***************************************************************************
    函数名称：Core
    功    能：获取核心信息。
    输入参数：无。
    返 回 值：模拟战斗核心的引用。
    说    明：以 *core 为依据。
   ***************************************************************************/
  FakeBattleCore& Core() { return *core; }

  /***************************************************************************
    函数名称：Port
    功    能：获取端口信息。
    输入参数：无。
    返 回 值：端口。
    说    明：以 session->Port() 为依据。
   ***************************************************************************/
  std::uint16_t Port() const { return session->Port(); }
};

/***************************************************************************
  类型名称：TestClient
  功    能：标识测试客户端这一分支。
  说    明：继承 ClientSession。
 ***************************************************************************/
struct TestClient : ClientSession {
  /***************************************************************************
    函数名称：TestClient
    功    能：初始化 TestClient 对象，接收端口、房间、名称。
    输入参数：port：通信端口；room：房间标识，默认为 kRoom；name：标识对象的名称，默认为 "Guest"。
    返 回 值：无。
    说    明：由 TestClient 提供，使用当前实例的状态。
   ***************************************************************************/
  TestClient(std::uint16_t port, RoomId room = kRoom,
             const std::string& name = "Guest")
      : ClientSession(ConnectTo(port), room, name) {}
};

/***************************************************************************
  类型名称：RawPeer
  功    能：保存原始对端相关的连接、inbox。
  说    明：通过 Poll、Send、Last 提供相关操作。
 ***************************************************************************/
struct RawPeer {
  FramedConnection connection;
  std::vector<Message> inbox;

  /***************************************************************************
    函数名称：RawPeer
    功    能：初始化 RawPeer 对象，接收端口。
    输入参数：port：通信端口。
    返 回 值：无。
    说    明：由 RawPeer 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit RawPeer(std::uint16_t port) : connection(ConnectTo(port)) {}

  /***************************************************************************
    函数名称：Poll
    功    能：轮询被测对象的最新状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 connection.Poll。
   ***************************************************************************/
  void Poll() {
    std::vector<Message> messages;
    connection.Poll(messages);
    for (Message& message : messages) {
      inbox.push_back(std::move(message));
    }
  }

  /***************************************************************************
    函数名称：Send
    功    能：发送。
    输入参数：message：用于定位测试用例的提示文本。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 connection.Send(message) 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool Send(const Message& message) { return connection.Send(message); }

  /***************************************************************************
    函数名称：Last
    功    能：取得上一次。
    输入参数：无。
    返 回 值：T指针，未找到时返回 nullptr。
    说    明：处理过程中调用 inbox.rbegin、inbox.rend。
   ***************************************************************************/
  template <typename T>
  const T* Last() const {
    for (auto it = inbox.rbegin(); it != inbox.rend(); ++it) {
      if (const T* found = std::get_if<T>(&(*it))) {
        return found;
      }
    }
    return nullptr;
  }

  /***************************************************************************
    函数名称：Count
    功    能：获取数量信息。
    输入参数：无。
    返 回 值：数量。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  template <typename T>
  int Count() const {
    int count = 0;
    for (const Message& message : inbox) {
      if (std::holds_alternative<T>(message)) {
        ++count;
      }
    }
    return count;
  }
};

/***************************************************************************
  类型名称：StandardBattle
  功    能：保存标准战斗相关的房主、访客、房主更新。
  说    明：通过 operator=、Boot、Poll 提供相关操作。
 ***************************************************************************/
class StandardBattle {
 public:
  /***************************************************************************
    函数名称：StandardBattle
    功    能：初始化 StandardBattle 对象，接收敌人最大生命值。
    输入参数：enemyMaxHp：敌人最大生命值，默认为 30。
    返 回 值：无。
    说    明：由 StandardBattle 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit StandardBattle(int enemyMaxHp = 30) : host_(enemyMaxHp) {}

  /***************************************************************************
    函数名称：~StandardBattle
    功    能：结束 StandardBattle 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 host_.session->Close。
   ***************************************************************************/
  ~StandardBattle() {
    if (host_.session != nullptr) {
      host_.session->Close();
    }
  }

  /***************************************************************************
    函数名称：StandardBattle
    功    能：禁止复制构造 StandardBattle 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  StandardBattle(const StandardBattle&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 StandardBattle 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  StandardBattle& operator=(const StandardBattle&) = delete;

  /***************************************************************************
    函数名称：Boot
    功    能：启动。
    输入参数：restoreFactory：根据检查点重建战斗的回调，默认为 MakeRestoreFactory()。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 host_->Poll、host_.Port、guest->Start。
   ***************************************************************************/
  bool Boot(RestoreBattleFactory restoreFactory = MakeRestoreFactory()) {
    host_->Poll();
    guest = std::make_unique<TestClient>(host_.Port());
    guest->Start();
    if (!PumpUntil([this]() { Poll(); },
                   [this]() {
                     return guest->CurrentRoom().has_value() &&
                            host_->GuestJoined();
                   })) {
      return false;
    }
    host_->SetLocalReady(true);
    guest->SendReady(true);
    if (!PumpUntil([this]() { Poll(); },
                   [this]() {
                     const RoomState room = host_->CurrentRoom();
                     return room.players.size() == 2 && room.players[0].ready &&
                            room.players[1].ready;
                   })) {
      return false;
    }
    if (!host_->StartBattleLocal(MakeSetup(kBattle), MakeCheckpoint(),
                                 restoreFactory)) {
      return false;
    }
    if (!PumpUntil([this]() { Poll(); },
                   [this]() {
                     return guest->LatestSnapshot().has_value() &&
                            host_->BattleRunning();
                   })) {
      return false;
    }
    hostUpdates = host_->PollLocalUpdates();
    guestUpdates = guest->PollUpdates();
    return true;
  }

  /***************************************************************************
    函数名称：Poll
    功    能：轮询被测对象的最新状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 host_->Poll、guest->Poll。
   ***************************************************************************/
  void Poll() {
    host_->Poll();
    if (guest != nullptr) {
      guest->Poll();
    }
  }

  /***************************************************************************
    函数名称：Host
    功    能：获取房主信息。
    输入参数：无。
    返 回 值：房主会话的引用。
    说    明：以 *host_.session 为依据。
   ***************************************************************************/
  HostSession& Host() { return *host_.session; }

  /***************************************************************************
    函数名称：Core
    功    能：获取核心信息。
    输入参数：无。
    返 回 值：模拟战斗核心的引用。
    说    明：以 *host_.core 为依据。
   ***************************************************************************/
  FakeBattleCore& Core() { return *host_.core; }

  TestHost host_;
  std::unique_ptr<TestClient> guest;
  std::vector<BattleUpdate> hostUpdates;
  std::vector<BattleUpdate> guestUpdates;
};

/***************************************************************************
  类型名称：ScriptServer
  功    能：保存脚本服务端相关的监听端、连接、inbox。
  说    明：通过 Port、Poll、Send 提供相关操作。
 ***************************************************************************/
struct ScriptServer {
  TcpSocket listener;
  std::optional<FramedConnection> connection;
  std::vector<Message> inbox;

  /***************************************************************************
    函数名称：ScriptServer
    功    能：初始化 ScriptServer 对象。
    输入参数：无。
    返 回 值：无。
    说    明：由 ScriptServer 提供，使用当前实例的状态。
   ***************************************************************************/
  ScriptServer() : listener(TcpSocket::Listen("127.0.0.1", 0, 4, nullptr)) {}

  /***************************************************************************
    函数名称：Port
    功    能：获取端口信息。
    输入参数：无。
    返 回 值：端口。
    说    明：以 listener.LocalPort() 为依据。
   ***************************************************************************/
  std::uint16_t Port() const { return listener.LocalPort(); }

  /***************************************************************************
    函数名称：Poll
    功    能：轮询被测对象的最新状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 listener.Accept、connection.emplace、connection->Poll。
   ***************************************************************************/
  void Poll() {
    if (!connection.has_value()) {
      TcpSocket incoming;
      if (listener.Accept(incoming)) {
        connection.emplace(std::move(incoming));
      }
    }
    if (connection.has_value()) {
      std::vector<Message> messages;
      connection->Poll(messages);
      for (Message& message : messages) {
        inbox.push_back(std::move(message));
      }
    }
  }

  /***************************************************************************
    函数名称：Send
    功    能：发送。
    输入参数：message：用于定位测试用例的提示文本。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 connection.has_value() && connection->Send(message) 为依据，
              返回值随当前状态变化。
   ***************************************************************************/
  bool Send(const Message& message) {
    return connection.has_value() && connection->Send(message);
  }

  /***************************************************************************
    函数名称：Count
    功    能：获取数量信息。
    输入参数：无。
    返 回 值：数量。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  template <typename T>
  int Count() const {
    int count = 0;
    for (const Message& message : inbox) {
      if (std::holds_alternative<T>(message)) {
        ++count;
      }
    }
    return count;
  }
};

/***************************************************************************
  函数名称：ScriptSnapshot
  功    能：取得脚本快照。
  输入参数：battle：战斗场次；version：当前版本号；lastEvent：上一次事件；round：当前轮次。
  返 回 值：当前发布状态的快照副本。
  说    明：供会话集成相关用例使用。
 ***************************************************************************/
BattleSnapshot ScriptSnapshot(BattleId battle, BattleVersion version,
                              EventSequence lastEvent, std::uint32_t round) {
  BattleSnapshot snapshot;
  snapshot.stamp.battle = battle;
  snapshot.stamp.round = round;
  snapshot.stamp.version = version;
  snapshot.phase = BattlePhase::PlayerAction;
  snapshot.lastEvent = lastEvent;
  return snapshot;
}

/***************************************************************************
  函数名称：ScriptFrame
  功    能：取得脚本状态帧。
  输入参数：battle：战斗场次；version：当前版本号；lastEvent：上一次事件；round：当前轮次；
            sequences：序列。
  返 回 值：战斗帧。
  说    明：处理过程中调用 ScriptSnapshot。
 ***************************************************************************/
BattleFrame ScriptFrame(BattleId battle, BattleVersion version,
                        EventSequence lastEvent, std::uint32_t round,
                        const std::vector<EventSequence>& sequences) {
  BattleFrame frame;
  frame.snapshot = ScriptSnapshot(battle, version, lastEvent, round);
  for (EventSequence sequence : sequences) {
    BattleEvent event;
    event.battle = battle;
    event.version = version;
    event.sequence = sequence;
    event.data = PhaseChangedEvent{BattlePhase::PlayerAction, round};
    frame.events.push_back(event);
  }
  return frame;
}

// 在本机分配临时端口，关闭监听后验证连接拒绝不会产生有效套接字。
/***************************************************************************
  函数名称：TestConnectionRefused
  功    能：验证连接拒绝的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 TcpSocket::Listen、listener.LocalPort、Check。
 ***************************************************************************/
void TestConnectionRefused() {
  std::string error;
  auto listener = TcpSocket::Listen("127.0.0.1", 0, 1, &error);
  const auto port = listener.LocalPort();
  Check(listener.IsValid() && port != 0, "connect: reserve loopback port");
  listener.Close();
  auto client = TcpSocket::Connect("127.0.0.1", port, 2000, &error);
  Check(!client.IsValid() && !error.empty(),
        "connect: refused port is not a connected socket");
}

/***************************************************************************
  函数名称：TestRoomLifecycleAndStart
  功    能：验证房间生命周期与开始的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、host.Port、client.Start。
 ***************************************************************************/
void TestRoomLifecycleAndStart() {
  TestHost host;
  Check(host.Port() != 0, "start: host listener bound ephemeral port");
  TestClient client(host.Port());
  client.Start();
  const bool joined = PumpUntil(
      [&]() {
        host->Poll();
        client.Poll();
      },
      [&]() {
        return client.CurrentRoom().has_value() && host->GuestJoined();
      });
  Check(joined, "start: guest join accepted");
  Check(client.JoinAccepted(), "start: client reports join accepted");
  Check(client.Self() == kGuestPlayer, "start: guest bound to seat 2");
  Check(host->CurrentRoom().players.size() == 2 &&
            host->CurrentRoom().phase == RoomPhase::Lobby,
        "start: host room has two players in Lobby");
  Check(client.CurrentRoom().has_value() &&
            client.CurrentRoom()->players.size() == 2,
        "start: client sees room state");
  if (client.CurrentRoom().has_value() &&
      client.CurrentRoom()->players.size() == 2) {
    Check(client.CurrentRoom()->players[0].isHost &&
              !client.CurrentRoom()->players[1].isHost,
          "start: client sees host and guest seats");
    Check(client.CurrentRoom()->players[0].displayName == "HostPlayer" &&
              client.CurrentRoom()->players[1].displayName == "Guest",
          "start: display names propagated");
  }

  const BattleSetup setup = MakeSetup(kBattle);
  const RoomCheckpoint checkpoint = MakeCheckpoint();
  const RestoreBattleFactory factory = MakeRestoreFactory();
  Check(!host->StartBattleLocal(setup, checkpoint, factory),
        "start: rejected before anyone ready");
  Check(host->CurrentRoom().phase == RoomPhase::Lobby,
        "start: room stays Lobby after rejected start");
  Check(host->SetLocalReady(true), "start: host sets local ready");
  const bool hostReadySeen = PumpUntil(
      [&]() {
        host->Poll();
        client.Poll();
      },
      [&]() {
        const auto& state = client.CurrentRoom();
        return state.has_value() && state->players.size() == 2 &&
               state->players[0].ready;
      });
  Check(hostReadySeen, "start: guest sees host ready");
  Check(client.CurrentRoom().has_value() &&
            !client.CurrentRoom()->players[1].ready,
        "start: guest not ready yet");
  Check(!host->StartBattleLocal(setup, checkpoint, factory),
        "start: rejected while guest not ready");

  Check(client.SendReady(true), "start: guest sends ready");
  const bool bothReady = PumpUntil(
      [&]() {
        host->Poll();
        client.Poll();
      },
      [&]() {
        const RoomState state = host->CurrentRoom();
        return state.players.size() == 2 && state.players[0].ready &&
               state.players[1].ready;
      });
  Check(bothReady, "start: host sees both ready");
  Check(client.CurrentRoom().has_value() &&
            client.CurrentRoom()->players[1].ready,
        "start: guest sees own ready");

  Check(host->StartBattleLocal(setup, checkpoint, factory),
        "start: accepted when both ready");
  const bool started = PumpUntil(
      [&]() {
        host->Poll();
        client.Poll();
      },
      [&]() {
        return client.ActiveBattle().has_value() &&
               client.LatestSnapshot().has_value();
      });
  Check(started, "start: guest receives battle start and initial frame");
  Check(host->BattleRunning(), "start: host battle running");
  Check(host->ActiveBattle().has_value() && *host->ActiveBattle() == kBattle,
        "start: host active battle id");
  Check(host->CurrentRoom().phase == RoomPhase::InBattle,
        "start: host room InBattle");
  Check(host->CurrentRoom().battle.has_value() &&
            *host->CurrentRoom().battle == kBattle,
        "start: room state carries battle id");
  Check(client.ActiveBattle().has_value() && *client.ActiveBattle() == kBattle,
        "start: client active battle id");
  Check(client.CurrentSetup().has_value() &&
            client.CurrentSetup()->battle == kBattle &&
            client.CurrentSetup()->players.size() == 2,
        "start: client received battle setup");
  Check(client.CurrentRoom().has_value() &&
            client.CurrentRoom()->phase == RoomPhase::InBattle,
        "start: client sees InBattle");
  Check(client.NextClientSequence() == 1, "start: guest sequence starts at 1");

  const BattleSnapshot guestSnapshot = *client.LatestSnapshot();
  Check(guestSnapshot.stamp.battle == kBattle &&
            guestSnapshot.stamp.round == 1 && guestSnapshot.stamp.version == 1,
        "start: initial snapshot battle/round/version");
  Check(guestSnapshot.phase == BattlePhase::PlayerAction,
        "start: initial phase PlayerAction");
  Check(guestSnapshot.players.size() == 2 && guestSnapshot.enemies.size() == 1,
        "start: initial actors present");
  Check(guestSnapshot.lastEvent == 11,
        "start: initial frame lastEvent counts phase and ten draws");
  const PlayerView* guestView = FindPlayer(guestSnapshot, kGuestPlayer);
  Check(guestView != nullptr && guestView->hand.size() == 5 &&
            guestView->energy == 3 && guestView->combatant.hp == 50,
        "start: guest initial view");
  const EnemyView* enemy =
      guestSnapshot.enemies.empty() ? nullptr : &guestSnapshot.enemies[0];
  Check(enemy != nullptr && enemy->combatant.hp == 30 &&
            enemy->combatant.id == EntityId{900},
        "start: initial enemy view");

  const UpdateSummary hostSummary = Summarize(host->PollLocalUpdates());
  const UpdateSummary guestSummary = Summarize(client.PollUpdates());
  Check(hostSummary.results.empty() && guestSummary.results.empty(),
        "start: no command results on battle start");
  Check(hostSummary.frames.size() == 1 && guestSummary.frames.size() == 1,
        "start: both sides receive initial frame");
  if (hostSummary.frames.size() == 1 && guestSummary.frames.size() == 1) {
    const BattleFrame& hostFrame = *hostSummary.frames[0].frame;
    const BattleFrame& guestFrame = *guestSummary.frames[0].frame;
    Check(SameSnapshot(hostFrame.snapshot, guestFrame.snapshot),
          "start: initial snapshots identical on both sides");
    Check(SameSnapshot(hostFrame.snapshot, guestSnapshot),
          "start: initial frame matches client latest snapshot");
    Check(hostFrame.events.size() == 11 && guestFrame.events.size() == 11,
          "start: initial frame carries 11 events");
    Check(EventSequences(guestFrame.events) ==
              std::vector<EventSequence>({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}),
          "start: initial events in sequence order");
  }
}

/***************************************************************************
  函数名称：TestLegalAndIllegalCommands
  功    能：验证合法与非法命令的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、battle.Boot、battle.guest->LatestSnapshot。
 ***************************************************************************/
void TestLegalAndIllegalCommands() {
  StandardBattle battle;
  Check(battle.Boot(), "commands: standard battle boots");
  const BattleSnapshot startSnapshot = *battle.guest->LatestSnapshot();
  const BattleViewStamp startStamp = StampOf(startSnapshot);
  const PlayerView* guestView = FindPlayer(startSnapshot, kGuestPlayer);
  const CardView* guestCost1 =
      guestView == nullptr ? nullptr : FindCardByCost(*guestView, 1);
  const CardView* guestCost2 =
      guestView == nullptr ? nullptr : FindCardByCost(*guestView, 2);
  const CardView* guestCost3 =
      guestView == nullptr ? nullptr : FindCardByCost(*guestView, 3);
  const EntityId enemyId = startSnapshot.enemies[0].combatant.id;
  Check(guestCost1 != nullptr && guestCost2 != nullptr && guestCost3 != nullptr,
        "commands: guest hand lookup");

  const CommandId first = battle.guest->Submit(
      startStamp, PlayCardCommand{guestCost1->id, {enemyId}});
  Check(first == CommandId{1}, "commands: first guest command id is 1");
  Check(battle.guest->NextClientSequence() == 2,
        "commands: guest sequence advances after submit");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 2; }),
        "commands: guest legal play reaches version 2");
  const UpdateSummary guestAfterPlay = Summarize(battle.guest->PollUpdates());
  const UpdateSummary hostAfterPlay =
      Summarize(battle.Host().PollLocalUpdates());
  Check(guestAfterPlay.results.size() == 1,
        "commands: guest receives own receipt");
  const CommandResult* guestReceipt = FindResult(guestAfterPlay.results, first);
  Check(guestReceipt != nullptr, "commands: guest receipt keyed by command id");
  if (guestReceipt != nullptr) {
    Check(guestReceipt->state == CommandState::Resolved &&
              guestReceipt->error == CommandError::None,
          "commands: legal guest play resolved");
    Check(guestReceipt->order.has_value() && *guestReceipt->order == 1 &&
              guestReceipt->nextExpectedSequence == 2 &&
              guestReceipt->version == 2,
          "commands: legal guest receipt order/next/version");
    Check(!guestReceipt->pendingChoice.has_value(),
          "commands: no pending choice after plain card");
  }
  Check(guestAfterPlay.frames.size() == 1,
        "commands: guest gets one state frame");
  if (guestAfterPlay.frames.size() == 1) {
    const BattleFrame& frame = *guestAfterPlay.frames[0].frame;
    Check(frame.snapshot.stamp.version == 2 && frame.snapshot.lastEvent == 14,
          "commands: guest frame version 2 lastEvent 14");
    Check(EventSequences(frame.events) ==
              std::vector<EventSequence>({12, 13, 14}),
          "commands: guest events 12..14");
    Check(std::holds_alternative<CardPlayedEvent>(frame.events[0].data) &&
              std::holds_alternative<CardMovedEvent>(frame.events[1].data) &&
              std::holds_alternative<DamageAppliedEvent>(frame.events[2].data),
          "commands: guest event types ordered");
    const PlayerView* view = FindPlayer(frame.snapshot, kGuestPlayer);
    Check(view != nullptr && view->energy == 2 && view->hand.size() == 4,
          "commands: guest energy 2 hand 4");
    Check(frame.snapshot.enemies[0].combatant.hp == 25,
          "commands: enemy hp 25 after 5 damage");
  }
  Check(hostAfterPlay.results.empty(),
        "commands: guest receipt not routed to host");
  Check(hostAfterPlay.frames.size() == 1 &&
            hostAfterPlay.frames[0].frame->snapshot.stamp.version == 2,
        "commands: host receives authoritative frame only");
  if (hostAfterPlay.frames.size() == 1) {
    Check(SameSnapshot(hostAfterPlay.frames[0].frame->snapshot,
                       *battle.guest->LatestSnapshot()),
          "commands: both snapshots equal at version 2");
  }

  BattleSnapshot hostSnapshot = *battle.guest->LatestSnapshot();
  const PlayerView* hostView = FindPlayer(hostSnapshot, kHostPlayer);
  const CardView* hostCost1 =
      hostView == nullptr ? nullptr : FindCardByCost(*hostView, 1);
  Check(hostCost1 != nullptr, "commands: host hand lookup");
  const CommandId hostFirst = battle.Host().SubmitLocal(
      StampOf(hostSnapshot), PlayCardCommand{hostCost1->id, {enemyId}});
  Check(hostFirst == CommandId{1}, "commands: first host command id is 1");
  const UpdateSummary hostAfterOwn =
      Summarize(battle.Host().PollLocalUpdates());
  Check(hostAfterOwn.results.size() == 1,
        "commands: host receives local receipt");
  const CommandResult* hostReceipt =
      FindResult(hostAfterOwn.results, hostFirst);
  Check(hostReceipt != nullptr, "commands: host receipt keyed by command id");
  if (hostReceipt != nullptr) {
    Check(hostReceipt->state == CommandState::Resolved &&
              hostReceipt->error == CommandError::None,
          "commands: host legal play resolved");
    Check(hostReceipt->order.has_value() && *hostReceipt->order == 2 &&
              hostReceipt->nextExpectedSequence == 2 &&
              hostReceipt->version == 3,
          "commands: host legal receipt order 2 next 2 version 3");
  }
  Check(hostAfterOwn.frames.size() == 1 &&
            hostAfterOwn.frames[0].frame->snapshot.enemies[0].combatant.hp ==
                20 &&
            hostAfterOwn.frames[0].frame->snapshot.lastEvent == 17,
        "commands: host frame enemy hp 20 lastEvent 17");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 3; }),
        "commands: guest reaches version 3");
  const UpdateSummary guestAfterHost = Summarize(battle.guest->PollUpdates());
  Check(guestAfterHost.results.empty(),
        "commands: host receipt not sent to guest");
  Check(guestAfterHost.frames.size() == 1, "commands: guest gets host frame");
  if (guestAfterHost.frames.size() == 1) {
    const BattleFrame& frame = *guestAfterHost.frames[0].frame;
    Check(EventSequences(frame.events) ==
              std::vector<EventSequence>({15, 16, 17}),
          "commands: guest sees events 15..17");
    Check(frame.snapshot.enemies[0].combatant.hp == 20 &&
              frame.snapshot.stamp.version == 3,
          "commands: guest snapshot enemy hp 20 version 3");
    const PlayerView* hostInGuest = FindPlayer(frame.snapshot, kHostPlayer);
    Check(hostInGuest != nullptr && hostInGuest->energy == 2 &&
              hostInGuest->hand.size() == 4,
          "commands: host state visible on guest");
  }
  const BattleSnapshot version3 = *battle.guest->LatestSnapshot();
  if (hostAfterOwn.frames.size() == 1) {
    Check(SameSnapshot(version3, hostAfterOwn.frames[0].frame->snapshot),
          "commands: snapshots identical at version 3");
  }

  const int appliedBefore = battle.Core().AppliedCount();
  int expectedOrder = 2;
  auto CheckRejectGuest = [&](const BattleViewStamp& observed,
                              const BattleCommand& command,
                              CommandError expectedError,
                              ClientSequence expectedNext,
                              const std::string& label) {
    const CommandId id = battle.guest->Submit(observed, command);
    Check(id != CommandId{0}, label + ": submit returns id");
    const bool got =
        PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->HasPendingUpdates(); });
    Check(got, label + ": receipt received");
    const UpdateSummary summary = Summarize(battle.guest->PollUpdates());
    const CommandResult* receipt = FindResult(summary.results, id);
    Check(summary.results.size() == 1 && receipt != nullptr,
          label + ": single receipt for command");
    if (receipt != nullptr) {
      Check(receipt->state == CommandState::Rejected &&
                receipt->error == expectedError,
            label + ": rejected with expected error");
      Check(receipt->nextExpectedSequence == expectedNext,
            label + ": reports expected next sequence");
      Check(receipt->version == 3, label + ": receipt version unchanged");
      Check(!receipt->pendingChoice.has_value(), label + ": no pending choice");
      ++expectedOrder;
      Check(receipt->order.has_value() && *receipt->order == expectedOrder,
            label + ": consumed host order");
    }
    Check(summary.frames.empty(), label + ": no frame published");
    const BattleSnapshot current = *battle.guest->LatestSnapshot();
    Check(current.stamp.version == 3 && current.lastEvent == 17,
          label + ": version and lastEvent unchanged");
    Check(battle.guest->Sync().AppliedVersion() == 3 &&
              battle.guest->Sync().LastAppliedEvent() == 17,
          label + ": sync baseline unchanged");
    Check(current.enemies[0].combatant.hp == 20,
          label + ": enemy hp unchanged");
    const PlayerView* guestNow = FindPlayer(current, kGuestPlayer);
    const PlayerView* hostNow = FindPlayer(current, kHostPlayer);
    Check(guestNow != nullptr && guestNow->energy == 2 &&
              guestNow->hand.size() == 4 && hostNow != nullptr &&
              hostNow->energy == 2 && hostNow->hand.size() == 4,
          label + ": hands and energy unchanged");
    Check(battle.Core().AppliedCount() == appliedBefore,
          label + ": core applied count unchanged");
  };

  const BattleViewStamp version3Stamp = StampOf(version3);
  CheckRejectGuest(version3Stamp,
                   PlayCardCommand{guestCost2->id, {EntityId{9999}}},
                   CommandError::InvalidTarget, 3, "commands: invalid target");
  CheckRejectGuest(version3Stamp, PlayCardCommand{guestCost3->id, {enemyId}},
                   CommandError::InsufficientEnergy, 4,
                   "commands: insufficient energy");
  CheckRejectGuest(
      version3Stamp, PlayCardCommand{CardInstanceId{999999}, {enemyId}},
      CommandError::CardNotInHand, 5, "commands: card not in hand");
  Check(battle.guest->NextClientSequence() == 5,
        "commands: guest sequence adopted rejections");

  const CardView* hostCost4 =
      hostView == nullptr ? nullptr : FindCardByCost(*hostView, 4);
  Check(hostCost4 != nullptr, "commands: host costly card lookup");
  const CommandId hostBad = battle.Host().SubmitLocal(
      version3Stamp, PlayCardCommand{hostCost4->id, {enemyId}});
  const UpdateSummary hostReject = Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* hostRejectReceipt =
      FindResult(hostReject.results, hostBad);
  Check(hostReject.results.size() == 1 && hostRejectReceipt != nullptr &&
            hostReject.frames.empty(),
        "commands: host rejection has receipt only");
  if (hostRejectReceipt != nullptr) {
    Check(hostRejectReceipt->state == CommandState::Rejected &&
              hostRejectReceipt->error == CommandError::InsufficientEnergy,
          "commands: host insufficient energy rejected");
    ++expectedOrder;
    Check(hostRejectReceipt->order.has_value() &&
              *hostRejectReceipt->order == expectedOrder &&
              hostRejectReceipt->nextExpectedSequence == 3 &&
              hostRejectReceipt->version == 3,
          "commands: host rejection order and next sequence");
  }
  Check(battle.Core().AppliedCount() == appliedBefore,
        "commands: host rejection does not apply");
  const BattleSnapshot afterHostReject = *battle.guest->LatestSnapshot();
  Check(afterHostReject.stamp.version == 3 && afterHostReject.lastEvent == 17 &&
            afterHostReject.enemies[0].combatant.hp == 20,
        "commands: host rejection leaves state unchanged");

  const CommandId guestNext = battle.guest->Submit(
      version3Stamp, PlayCardCommand{guestCost2->id, {enemyId}});
  Check(guestNext == CommandId{5},
        "commands: guest command id continues after rejections");
  Check(battle.guest->NextClientSequence() == 6,
        "commands: guest sequence 5 consumed by legal play");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() {
                    return battle.guest->Sync().AppliedVersion() >= 4 &&
                           battle.guest->HasPendingUpdates();
                  }),
        "commands: guest legal play after rejections reaches version 4");
  const UpdateSummary guestAfterNext = Summarize(battle.guest->PollUpdates());
  const CommandResult* nextReceipt =
      FindResult(guestAfterNext.results, guestNext);
  Check(nextReceipt != nullptr, "commands: receipt after rejections present");
  if (nextReceipt != nullptr) {
    ++expectedOrder;
    Check(
        nextReceipt->state == CommandState::Resolved &&
            nextReceipt->order.has_value() &&
            *nextReceipt->order == expectedOrder &&
            nextReceipt->nextExpectedSequence == 6 && nextReceipt->version == 4,
        "commands: post-rejection legal play resolved with order and next sequence");
  }
  const BattleSnapshot version4 = *battle.guest->LatestSnapshot();
  Check(version4.stamp.version == 4 && version4.lastEvent == 20 &&
            version4.enemies[0].combatant.hp == 15,
        "commands: version 4 enemy hp 15 lastEvent 20");
  const PlayerView* guestAfter = FindPlayer(version4, kGuestPlayer);
  Check(guestAfter != nullptr && guestAfter->energy == 0 &&
            guestAfter->hand.size() == 3,
        "commands: guest spent remaining energy");
  if (guestAfterNext.frames.size() == 1) {
    Check(EventSequences(guestAfterNext.frames[0].frame->events) ==
              std::vector<EventSequence>({18, 19, 20}),
          "commands: post-rejection events 18..20");
  } else {
    Check(false, "commands: post-rejection frame present");
  }
  Check(battle.Core().AppliedCount() == appliedBefore + 1,
        "commands: only legal plays applied");
}

/***************************************************************************
  函数名称：TestRawPeerEnforcement
  功    能：验证原始对端强制执行的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 host.Port、host->Poll、Check。
 ***************************************************************************/
void TestRawPeerEnforcement() {
  TestHost host;
  RawPeer raw(host.Port());
  host->Poll();
  Check(raw.Send(Message{JoinRoomRequest{kRoom, true, "RawGuest"}}),
        "raw: join request sent");
  bool ok = PumpUntil(
      [&]() {
        host->Poll();
        raw.Poll();
      },
      [&]() { return raw.Last<JoinRoomResponse>() != nullptr; });
  Check(ok, "raw: join response received");
  const JoinRoomResponse* join = raw.Last<JoinRoomResponse>();
  Check(join != nullptr && join->accepted && join->player == kGuestPlayer,
        "raw: join accepted as seat 2");
  Check(raw.Last<RoomStateUpdate>() != nullptr,
        "raw: room state broadcast after join");
  Check(host->SetLocalReady(true), "raw: host ready");
  Check(raw.Send(Message{ReadyRequest{true}}), "raw: ready request sent");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        raw.Poll();
      },
      [&]() {
        const RoomState state = host->CurrentRoom();
        return state.players.size() == 2 && state.players[0].ready &&
               state.players[1].ready;
      });
  Check(ok, "raw: guest ready applied");
  Check(host->StartBattleLocal(MakeSetup(kBattle), MakeCheckpoint(),
                               MakeRestoreFactory()),
        "raw: battle started");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        raw.Poll();
      },
      [&]() { return raw.Last<BattleFrameMessage>() != nullptr; });
  Check(ok, "raw: initial battle frame received");
  const auto* launch = raw.Last<StartBattleMessage>();
  Check(
      launch && launch->setup.battle == kBattle && launch->setup.seed == 0 &&
          launch->setup.players.size() == 2 &&
          launch->setup.players[0].permanentDeck.empty() &&
          !launch->setup.players[1].permanentDeck.empty() &&
          host->CurrentSetup() &&
          host->CurrentSetup()->seed == MakeSetup(kBattle).seed &&
          !host->CurrentSetup()->players[0].permanentDeck.empty(),
      "raw: start setup hides seed and the other seat's deck without changing the host setup");
  Check(raw.Last<BattleFrameMessage>() != nullptr &&
            raw.Last<BattleFrameMessage>()->frame.snapshot.stamp.version == 1,
        "raw: initial frame version 1");
  const BattleSnapshot start = raw.Last<BattleFrameMessage>()->frame.snapshot;
  const PlayerView* guestView = FindPlayer(start, kGuestPlayer);
  const CardView* card1 =
      guestView == nullptr ? nullptr : FindCardByCost(*guestView, 1);
  const CardView* card2 =
      guestView == nullptr ? nullptr : FindCardByCost(*guestView, 2);
  const EntityId enemyId = start.enemies[0].combatant.id;
  const BattleViewStamp startStamp = StampOf(start);
  Check(card1 != nullptr && card2 != nullptr, "raw: guest hand lookup");
  int expectedResults = 0;

  auto MakeEnvelope = [&](CommandId id, ClientSequence sequence,
                          PlayerId claimed, const BattleCommand& command) {
    CommandEnvelope envelope;
    envelope.observed = startStamp;
    envelope.claimedPlayer = claimed;
    envelope.id = id;
    envelope.clientSequence = sequence;
    envelope.command = command;
    return envelope;
  };
  auto SendEnvelope = [&](const CommandEnvelope& envelope) {
    Check(raw.Send(Message{CommandEnvelopeMessage{envelope}}),
          "raw: envelope sent");
  };
  auto WaitForResults = [&]() {
    ++expectedResults;
    return PumpUntil(
        [&]() {
          host->Poll();
          raw.Poll();
        },
        [&]() { return raw.Count<CommandResultMessage>() >= expectedResults; });
  };

  // 越权声明房主席位：连接绑定为 PlayerId 2，核心按绑定席位核对并拒绝。
  SendEnvelope(MakeEnvelope(CommandId{1}, 1, kHostPlayer,
                            PlayCardCommand{card1->id, {enemyId}}));
  Check(WaitForResults(), "raw: spoof receipt received");
  const CommandResultMessage* spoof = raw.Last<CommandResultMessage>();
  Check(spoof != nullptr && spoof->routedTo == kGuestPlayer,
        "raw: spoof receipt routed to sending seat");
  Check(spoof != nullptr && spoof->result.key.player == kGuestPlayer &&
            spoof->result.key.id == CommandId{1},
        "raw: spoof rejection key uses authenticated sender");
  Check(spoof != nullptr && spoof->result.state == CommandState::Rejected &&
            spoof->result.error == CommandError::WrongPlayer,
        "raw: spoofed seat rejected WrongPlayer");
  Check(spoof != nullptr && !spoof->result.order.has_value() &&
            spoof->result.nextExpectedSequence == 0 &&
            spoof->result.version == 1,
        "raw: spoof rejected before sequence and order");
  Check(raw.Count<BattleFrameMessage>() == 1, "raw: spoof produces no frame");
  Check(host.Core().AppliedCount() == 0, "raw: spoof does not modify state");

  // 跳号：期望 1，发送 3。
  SendEnvelope(MakeEnvelope(CommandId{2}, 3, kGuestPlayer,
                            PlayCardCommand{card1->id, {enemyId}}));
  Check(WaitForResults(), "raw: gap receipt received");
  const CommandResultMessage* gap = raw.Last<CommandResultMessage>();
  Check(gap != nullptr && gap->result.state == CommandState::Rejected &&
            gap->result.error == CommandError::SequenceGap,
        "raw: sequence gap rejected SequenceGap");
  Check(gap != nullptr && gap->result.nextExpectedSequence == 1 &&
            !gap->result.order.has_value() && gap->result.version == 1,
        "raw: gap reports expected sequence 1 without consuming");
  Check(raw.Count<BattleFrameMessage>() == 1, "raw: gap produces no frame");
  Check(host.Core().AppliedCount() == 0, "raw: gap does not modify state");

  // 合法命令：序号 1。
  SendEnvelope(MakeEnvelope(CommandId{4}, 1, kGuestPlayer,
                            PlayCardCommand{card1->id, {enemyId}}));
  Check(WaitForResults(), "raw: legal receipt received");
  const CommandResultMessage* legal = raw.Last<CommandResultMessage>();
  Check(legal != nullptr && legal->result.state == CommandState::Resolved &&
            legal->result.error == CommandError::None,
        "raw: legal command resolved");
  Check(legal != nullptr && legal->result.order.has_value() &&
            *legal->result.order == 1 &&
            legal->result.nextExpectedSequence == 2 &&
            legal->result.version == 2,
        "raw: legal receipt order 1 next 2 version 2");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              raw.Poll();
            },
            [&]() { return raw.Count<BattleFrameMessage>() == 2; }),
        "raw: legal command broadcasts frame");
  const BattleFrameMessage* frame = raw.Last<BattleFrameMessage>();
  Check(frame != nullptr && frame->frame.snapshot.stamp.version == 2 &&
            frame->frame.snapshot.lastEvent == 14 &&
            frame->frame.snapshot.enemies[0].combatant.hp == 25,
        "raw: frame version 2 enemy hp 25");
  Check(frame != nullptr && EventSequences(frame->frame.events) ==
                                std::vector<EventSequence>({12, 13, 14}),
        "raw: frame events 12..14");
  const BattleSnapshot afterLegal = host.Core().Snapshot();
  const PlayerView* guestAfter = FindPlayer(afterLegal, kGuestPlayer);
  Check(guestAfter != nullptr && guestAfter->energy == 2 &&
            guestAfter->hand.size() == 4,
        "raw: guest energy and hand updated");
  Check(host.Core().AppliedCount() == 1, "raw: legal command applied once");

  // 纯重发：相同信封得到相同回执，不再执行、不再发帧。
  SendEnvelope(MakeEnvelope(CommandId{4}, 1, kGuestPlayer,
                            PlayCardCommand{card1->id, {enemyId}}));
  Check(WaitForResults(), "raw: duplicate receipt received");
  const CommandResultMessage* duplicate = raw.Last<CommandResultMessage>();
  Check(duplicate != nullptr &&
            duplicate->result.state == CommandState::Resolved &&
            duplicate->result.order.has_value() &&
            *duplicate->result.order == 1 &&
            duplicate->result.nextExpectedSequence == 2 &&
            duplicate->result.version == 2,
        "raw: duplicate returns identical receipt");
  BattleSnapshot afterDuplicate = host.Core().Snapshot();
  Check(host.Core().AppliedCount() == 1, "raw: duplicate not re-applied");
  Check(raw.Count<BattleFrameMessage>() == 2,
        "raw: duplicate produces no frame");
  Check(afterDuplicate.stamp.version == 2 && afterDuplicate.lastEvent == 14 &&
            afterDuplicate.enemies[0].combatant.hp == 25,
        "raw: duplicate leaves state unchanged");

  // 已过去且找不到相同命令的序号 → StaleSequence。
  SendEnvelope(MakeEnvelope(CommandId{5}, 1, kGuestPlayer,
                            PlayCardCommand{card2->id, {enemyId}}));
  Check(WaitForResults(), "raw: stale receipt received");
  const CommandResultMessage* stale = raw.Last<CommandResultMessage>();
  Check(stale != nullptr && stale->result.state == CommandState::Rejected &&
            stale->result.error == CommandError::StaleSequence,
        "raw: stale sequence rejected StaleSequence");
  Check(stale != nullptr && stale->result.nextExpectedSequence == 2 &&
            !stale->result.order.has_value() && stale->result.version == 2,
        "raw: stale reports expected sequence 2");
  Check(raw.Count<BattleFrameMessage>() == 2, "raw: stale produces no frame");

  // 同键异载荷：BattleId + PlayerId + CommandId 相同但内容不同 → CommandIdConflict。
  SendEnvelope(MakeEnvelope(CommandId{4}, 2, kGuestPlayer, EndTurnCommand{}));
  Check(WaitForResults(), "raw: conflict receipt received");
  const CommandResultMessage* conflict = raw.Last<CommandResultMessage>();
  Check(conflict != nullptr &&
            conflict->result.state == CommandState::Rejected &&
            conflict->result.error == CommandError::CommandIdConflict,
        "raw: conflicting payload rejected CommandIdConflict");
  Check(conflict != nullptr && conflict->result.nextExpectedSequence == 2 &&
            !conflict->result.order.has_value() &&
            conflict->result.version == 2,
        "raw: conflict does not consume sequence or order");
  Check(raw.Count<BattleFrameMessage>() == 2,
        "raw: conflict produces no frame");
  BattleSnapshot afterConflict = host.Core().Snapshot();
  const PlayerView* guestConflict = FindPlayer(afterConflict, kGuestPlayer);
  Check(afterConflict.stamp.version == 2 &&
            afterConflict.enemies[0].combatant.hp == 25 &&
            guestConflict != nullptr && guestConflict->energy == 2 &&
            guestConflict->hand.size() == 4 && !guestConflict->ready,
        "raw: conflict leaves state unchanged");
  Check(host.Core().AppliedCount() == 1, "raw: conflict not applied");

  // 冲突未消费序号：发送 3 仍为跳号，期望 2。
  SendEnvelope(MakeEnvelope(CommandId{6}, 3, kGuestPlayer,
                            PlayCardCommand{card2->id, {enemyId}}));
  Check(WaitForResults(), "raw: post-conflict gap receipt received");
  const CommandResultMessage* gap2 = raw.Last<CommandResultMessage>();
  Check(gap2 != nullptr && gap2->result.error == CommandError::SequenceGap &&
            gap2->result.nextExpectedSequence == 2 &&
            !gap2->result.order.has_value(),
        "raw: conflict did not consume sequence");

  // 序号 2 的合法命令继续受理。
  SendEnvelope(MakeEnvelope(CommandId{7}, 2, kGuestPlayer,
                            PlayCardCommand{card2->id, {enemyId}}));
  Check(WaitForResults(), "raw: second legal receipt received");
  const CommandResultMessage* legal2 = raw.Last<CommandResultMessage>();
  Check(legal2 != nullptr && legal2->result.state == CommandState::Resolved &&
            legal2->result.order.has_value() && *legal2->result.order == 2 &&
            legal2->result.nextExpectedSequence == 3 &&
            legal2->result.version == 3,
        "raw: second legal command order 2 next 3 version 3");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              raw.Poll();
            },
            [&]() { return raw.Count<BattleFrameMessage>() == 3; }),
        "raw: second legal command broadcasts frame");
  const BattleFrameMessage* frame3 = raw.Last<BattleFrameMessage>();
  Check(frame3 != nullptr &&
            EventSequences(frame3->frame.events) ==
                std::vector<EventSequence>({15, 16, 17}) &&
            frame3->frame.snapshot.enemies[0].combatant.hp == 20 &&
            frame3->frame.snapshot.lastEvent == 17,
        "raw: frame version 3 events 15..17 enemy hp 20");

  // Ping / Pong 与在线快照请求。
  Check(raw.Send(Message{PingMessage{777}}), "raw: ping sent");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              raw.Poll();
            },
            [&]() { return raw.Last<PongMessage>() != nullptr; }),
        "raw: pong received");
  Check(raw.Last<PongMessage>() != nullptr &&
            raw.Last<PongMessage>()->nonce == 777,
        "raw: pong echoes nonce");

  Check(raw.Send(Message{SnapshotRequestMessage{kBattle}}),
        "raw: snapshot request sent");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              raw.Poll();
            },
            [&]() { return raw.Last<SnapshotResponseMessage>() != nullptr; }),
        "raw: snapshot response received");
  const SnapshotResponseMessage* snapshotResponse =
      raw.Last<SnapshotResponseMessage>();
  Check(snapshotResponse != nullptr &&
            snapshotResponse->snapshot.stamp.battle == kBattle &&
            snapshotResponse->snapshot.stamp.version == 3 &&
            snapshotResponse->snapshot.lastEvent == 17 &&
            snapshotResponse->snapshot.enemies[0].combatant.hp == 20,
        "raw: snapshot response matches authority");

  Check(raw.Send(Message{SnapshotRequestMessage{BattleId{999}}}),
        "raw: wrong-battle snapshot request sent");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              raw.Poll();
            },
            [&]() {
              return raw.Last<ProtocolErrorMessage>() != nullptr &&
                     raw.Last<ProtocolErrorMessage>()->code == 404;
            }),
        "raw: snapshot request for other battle rejected 404");

  Check(raw.Send(Message{ReadyRequest{true}}),
        "raw: ready request during battle sent");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              raw.Poll();
            },
            [&]() {
              return raw.Last<ProtocolErrorMessage>() != nullptr &&
                     raw.Last<ProtocolErrorMessage>()->code == 409;
            }),
        "raw: room ready change rejected 409 during battle");

  Check(raw.Send(Message{PongMessage{1}}), "raw: unexpected message sent");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              raw.Poll();
            },
            [&]() {
              return raw.Last<ProtocolErrorMessage>() != nullptr &&
                     raw.Last<ProtocolErrorMessage>()->code == 400;
            }),
        "raw: unexpected guest message rejected 400");

  // 已加入访客重复加入：返回 RoomFull 并按断线处理，中止战斗等待读档重开。
  Check(raw.Send(Message{JoinRoomRequest{kRoom, true, "RawAgain"}}),
        "raw: duplicate join sent");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              raw.Poll();
            },
            [&]() { return raw.Count<JoinRoomResponse>() == 2; }),
        "raw: duplicate join answered");
  const JoinRoomResponse* again = raw.Last<JoinRoomResponse>();
  Check(again != nullptr && !again->accepted &&
            again->reason == JoinRejectReason::RoomInProgress,
        "raw: duplicate join during battle rejected RoomInProgress");
  Check(
      PumpUntil(
          [&]() {
            host->Poll();
            raw.Poll();
          },
          [&]() { return !host->GuestConnected() && !host->BattleRunning(); }),
      "raw: duplicate join treated as disconnect");
  Check(host.Core().AbortCount() == 1 &&
            host->PendingRestoredBattle().has_value() &&
            *host->PendingRestoredBattle() == kRestoredBattle,
        "raw: duplicate join aborts and queues restored battle");
  const UpdateSummary stopped = Summarize(host->PollLocalUpdates());
  Check(stopped.stopped.size() == 1 &&
            stopped.stopped[0] == BattleStopReason::RoomAborted,
        "raw: host notified battle stopped");
}

/***************************************************************************
  函数名称：TestRawJoinRejections
  功    能：验证原始加入拒绝的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 host->Poll、host.Port、Check。
 ***************************************************************************/
void TestRawJoinRejections() {
  TestHost host;
  host->Poll();

  RawPeer wrongRoom(host.Port());
  Check(wrongRoom.Send(Message{JoinRoomRequest{kRoom + 1, true, "Wrong"}}),
        "join: wrong room request sent");
  bool ok = PumpUntil(
      [&]() {
        host->Poll();
        wrongRoom.Poll();
      },
      [&]() { return wrongRoom.Last<JoinRoomResponse>() != nullptr; });
  Check(ok, "join: wrong room gets response");
  const JoinRoomResponse* response = wrongRoom.Last<JoinRoomResponse>();
  Check(response != nullptr && !response->accepted &&
            response->reason == JoinRejectReason::RoomNotFound,
        "join: wrong room rejected RoomNotFound");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        wrongRoom.Poll();
      },
      [&]() { return !wrongRoom.connection.IsOpen(); });
  Check(ok, "join: wrong room connection closed");
  Check(!host->GuestConnected() && !host->GuestJoined(),
        "join: host releases connection after wrong room");

  RawPeer noRoom(host.Port());
  Check(noRoom.Send(Message{JoinRoomRequest{0, false, "NoRoom"}}),
        "join: missing room request sent");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        noRoom.Poll();
      },
      [&]() { return noRoom.Last<JoinRoomResponse>() != nullptr; });
  Check(ok, "join: missing room gets response");
  const JoinRoomResponse* missing = noRoom.Last<JoinRoomResponse>();
  Check(missing != nullptr && !missing->accepted &&
            missing->reason == JoinRejectReason::RoomNotFound,
        "join: missing room rejected RoomNotFound");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        noRoom.Poll();
      },
      [&]() { return !noRoom.connection.IsOpen(); });
  Check(ok, "join: missing room connection closed");

  RawPeer emptyName(host.Port());
  Check(emptyName.Send(Message{JoinRoomRequest{kRoom, true, ""}}),
        "join: empty name request sent");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        emptyName.Poll();
      },
      [&]() { return emptyName.Last<JoinRoomResponse>() != nullptr; });
  Check(ok, "join: empty name gets response");
  const JoinRoomResponse* invalid = emptyName.Last<JoinRoomResponse>();
  Check(invalid != nullptr && !invalid->accepted &&
            invalid->reason == JoinRejectReason::InvalidName,
        "join: empty name rejected InvalidName");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        emptyName.Poll();
      },
      [&]() { return host->GuestConnected(); });
  Check(ok && !host->GuestJoined(),
        "join: empty-name connection kept open but not joined");
  Check(emptyName.Send(Message{ReadyRequest{true}}),
        "join: ready before join sent");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        emptyName.Poll();
      },
      [&]() { return emptyName.Last<ProtocolErrorMessage>() != nullptr; });
  Check(ok && emptyName.Last<ProtocolErrorMessage>()->code == 401,
        "join: ready before join rejected 401");

  CommandEnvelopeMessage stray;
  stray.envelope.observed.battle = kBattle;
  stray.envelope.observed.round = 1;
  stray.envelope.observed.version = 1;
  stray.envelope.claimedPlayer = kGuestPlayer;
  stray.envelope.id = CommandId{1};
  stray.envelope.clientSequence = 1;
  stray.envelope.command = EndTurnCommand{};
  Check(emptyName.Send(Message{stray}), "join: command before join sent");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        emptyName.Poll();
      },
      [&]() { return emptyName.Count<ProtocolErrorMessage>() >= 2; });
  Check(ok && emptyName.Last<ProtocolErrorMessage>()->code == 401,
        "join: command before join rejected 401");
  Check(host.Core().AppliedCount() == 0,
        "join: command before join never reaches core");

  Check(emptyName.Send(Message{JoinRoomRequest{kRoom, true, "RetryName"}}),
        "join: retry join sent");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        emptyName.Poll();
      },
      [&]() {
        const JoinRoomResponse* latest = emptyName.Last<JoinRoomResponse>();
        return latest != nullptr && latest->accepted;
      });
  Check(ok, "join: retry on same connection accepted");
  Check(host->GuestJoined() && host->CurrentRoom().players.size() == 2 &&
            host->CurrentRoom().players[1].displayName == "RetryName",
        "join: retry guest seated with name");

  RawPeer third(host.Port());
  Check(third.Send(Message{JoinRoomRequest{kRoom, true, "Third"}}),
        "join: third connection join sent");
  ok = PumpUntil(
      [&]() {
        host->Poll();
        emptyName.Poll();
        third.Poll();
      },
      [&]() { return third.Last<JoinRoomResponse>() != nullptr; });
  Check(ok, "join: extra connection answered");
  const JoinRoomResponse* full = third.Last<JoinRoomResponse>();
  Check(full != nullptr && !full->accepted &&
            full->reason == JoinRejectReason::RoomFull,
        "join: extra connection rejected RoomFull");
  Check(host->GuestJoined() &&
            host->CurrentRoom().players[1].displayName == "RetryName",
        "join: existing guest unaffected by extra connection");
  Check(emptyName.connection.IsOpen(),
        "join: existing guest connection stays open");
}

/***************************************************************************
  函数名称：TestCrossSubmission
  功    能：验证跨越提交的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、battle.Boot、battle.guest->LatestSnapshot。
 ***************************************************************************/
void TestCrossSubmission() {
  StandardBattle battle;
  Check(battle.Boot(), "cross: standard battle boots");
  const BattleSnapshot guestStart = *battle.guest->LatestSnapshot();
  Check(
      battle.hostUpdates.size() == 1 && battle.hostUpdates[0].frame.has_value(),
      "cross: host start frame present");
  const BattleSnapshot hostStart = battle.hostUpdates[0].frame->snapshot;
  const EntityId enemyId = guestStart.enemies[0].combatant.id;
  const PlayerView* guestView = FindPlayer(guestStart, kGuestPlayer);
  const PlayerView* hostView = FindPlayer(hostStart, kHostPlayer);
  const CardView* guestCost1 =
      guestView == nullptr ? nullptr : FindCardByCost(*guestView, 1);
  const CardView* hostCost1 =
      hostView == nullptr ? nullptr : FindCardByCost(*hostView, 1);
  Check(guestCost1 != nullptr && hostCost1 != nullptr, "cross: hand lookup");

  // 房主先提交（版本 1 → 2），访客随后仍基于版本 1 提交。
  const CommandId hostCommand = battle.Host().SubmitLocal(
      StampOf(hostStart), PlayCardCommand{hostCost1->id, {enemyId}});
  const UpdateSummary hostOwn = Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* hostReceipt = FindResult(hostOwn.results, hostCommand);
  Check(hostReceipt != nullptr &&
            hostReceipt->state == CommandState::Resolved &&
            hostReceipt->order.has_value() && *hostReceipt->order == 1 &&
            hostReceipt->nextExpectedSequence == 2 && hostReceipt->version == 2,
        "cross: host command order 1 version 2");
  Check(hostOwn.frames.size() == 1 &&
            hostOwn.frames[0].frame->snapshot.stamp.version == 2 &&
            EventSequences(hostOwn.frames[0].frame->events) ==
                std::vector<EventSequence>({12, 13, 14}),
        "cross: host frame version 2 events 12..14");

  const CommandId guestCommand = battle.guest->Submit(
      StampOf(guestStart), PlayCardCommand{guestCost1->id, {enemyId}});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() {
                    return battle.guest->Sync().AppliedVersion() >= 3 &&
                           battle.guest->HasPendingUpdates();
                  }),
        "cross: guest reaches version 3");
  const UpdateSummary guestSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* guestReceipt =
      FindResult(guestSummary.results, guestCommand);
  Check(guestReceipt != nullptr &&
            guestReceipt->state == CommandState::Resolved &&
            guestReceipt->order.has_value() && *guestReceipt->order == 2 &&
            guestReceipt->nextExpectedSequence == 2 &&
            guestReceipt->version == 3,
        "cross: guest command accepted on old round version with order 2");
  Check(guestSummary.frames.size() == 2,
        "cross: guest receives both sequential frames");
  if (guestSummary.frames.size() == 2) {
    const BattleFrame& firstFrame = *guestSummary.frames[0].frame;
    const BattleFrame& secondFrame = *guestSummary.frames[1].frame;
    Check(firstFrame.snapshot.stamp.version == 2 &&
              EventSequences(firstFrame.events) ==
                  std::vector<EventSequence>({12, 13, 14}),
          "cross: first guest frame from host command version 2");
    Check(secondFrame.snapshot.stamp.version == 3 &&
              EventSequences(secondFrame.events) ==
                  std::vector<EventSequence>({15, 16, 17}),
          "cross: second guest frame from guest command version 3");
  }
  const BattleSnapshot finalGuest = *battle.guest->LatestSnapshot();
  Check(finalGuest.stamp.version == 3 && finalGuest.stamp.round == 1 &&
            finalGuest.lastEvent == 17,
        "cross: final snapshot version 3 round 1 lastEvent 17");
  Check(finalGuest.enemies[0].combatant.hp == 20 &&
            finalGuest.players[0].player == kHostPlayer &&
            finalGuest.players[0].energy == 2 &&
            finalGuest.players[0].hand.size() == 4 &&
            finalGuest.players[1].player == kGuestPlayer &&
            finalGuest.players[1].energy == 2 &&
            finalGuest.players[1].hand.size() == 4,
        "cross: final snapshot reflects both plays once");
  const UpdateSummary hostAfterGuest =
      Summarize(battle.Host().PollLocalUpdates());
  Check(hostAfterGuest.results.empty(),
        "cross: guest receipt not delivered to host");
  Check(hostAfterGuest.frames.size() == 1 &&
            hostAfterGuest.frames[0].frame->snapshot.stamp.version == 3 &&
            EventSequences(hostAfterGuest.frames[0].frame->events) ==
                std::vector<EventSequence>({15, 16, 17}),
        "cross: host receives guest frame version 3");
  if (hostAfterGuest.frames.size() == 1) {
    Check(SameSnapshot(finalGuest, hostAfterGuest.frames[0].frame->snapshot),
          "cross: both sides identical at final snapshot");
  }

  // 未来版本与错误轮次按 API 返回错误，且规则前拒绝仍消费序号并占用房主顺序。
  BattleViewStamp futureStamp = StampOf(finalGuest);
  futureStamp.version = 99;
  const CardView* guestCost2 =
      FindCardByCost(*FindPlayer(finalGuest, kGuestPlayer), 2);
  const CommandId futureId = battle.guest->Submit(
      futureStamp, PlayCardCommand{guestCost2->id, {enemyId}});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->HasPendingUpdates(); }),
        "cross: future version receipt received");
  const UpdateSummary futureSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* futureReceipt =
      FindResult(futureSummary.results, futureId);
  Check(futureReceipt != nullptr &&
            futureReceipt->state == CommandState::Rejected &&
            futureReceipt->error == CommandError::FutureVersion,
        "cross: future version rejected");
  Check(
      futureReceipt != nullptr && futureReceipt->order.has_value() &&
          *futureReceipt->order == 3 &&
          futureReceipt->nextExpectedSequence == 3 &&
          futureReceipt->version == 3,
      "cross: future version consumes order and sequence without version change");
  Check(futureSummary.frames.empty(),
        "cross: future version produces no frame");

  BattleViewStamp wrongRound = StampOf(finalGuest);
  wrongRound.round = 2;
  const CommandId wrongRoundId = battle.guest->Submit(
      wrongRound, PlayCardCommand{guestCost2->id, {enemyId}});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->HasPendingUpdates(); }),
        "cross: wrong round receipt received");
  const UpdateSummary wrongRoundSummary =
      Summarize(battle.guest->PollUpdates());
  const CommandResult* wrongRoundReceipt =
      FindResult(wrongRoundSummary.results, wrongRoundId);
  Check(wrongRoundReceipt != nullptr &&
            wrongRoundReceipt->state == CommandState::Rejected &&
            wrongRoundReceipt->error == CommandError::WrongRound,
        "cross: wrong round rejected");
  Check(wrongRoundReceipt != nullptr && wrongRoundReceipt->order.has_value() &&
            *wrongRoundReceipt->order == 4 &&
            wrongRoundReceipt->nextExpectedSequence == 4 &&
            wrongRoundReceipt->version == 3,
        "cross: wrong round consumes order and sequence");
  Check(wrongRoundSummary.frames.empty(),
        "cross: wrong round produces no frame");
  Check(battle.guest->NextClientSequence() == 4,
        "cross: client adopted sequence after rejections");
  const BattleSnapshot afterRejects = *battle.guest->LatestSnapshot();
  Check(afterRejects.stamp.version == 3 && afterRejects.lastEvent == 17 &&
            afterRejects.enemies[0].combatant.hp == 20,
        "cross: rejected commands leave state unchanged");
}

/***************************************************************************
  函数名称：TestEndTurnCancelRaceHostFirst
  功    能：验证结束回合取消竞争房主首个的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、battle.Boot、battle.guest->LatestSnapshot。
 ***************************************************************************/
void TestEndTurnCancelRaceHostFirst() {
  StandardBattle battle;
  Check(battle.Boot(), "race1: standard battle boots");
  const BattleSnapshot start = *battle.guest->LatestSnapshot();
  const BattleViewStamp startStamp = StampOf(start);

  const CommandId hostEnd =
      battle.Host().SubmitLocal(startStamp, EndTurnCommand{});
  const UpdateSummary hostEndSummary =
      Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* hostEndReceipt =
      FindResult(hostEndSummary.results, hostEnd);
  Check(hostEndReceipt != nullptr &&
            hostEndReceipt->state == CommandState::Resolved &&
            hostEndReceipt->order.has_value() && *hostEndReceipt->order == 1 &&
            hostEndReceipt->nextExpectedSequence == 2 &&
            hostEndReceipt->version == 2,
        "race1: host end turn order 1 version 2");
  Check(hostEndSummary.frames.size() == 1,
        "race1: host end turn frame present");
  if (hostEndSummary.frames.size() == 1) {
    const BattleFrame& frame = *hostEndSummary.frames[0].frame;
    Check(EventSequences(frame.events) == std::vector<EventSequence>({12}) &&
              std::holds_alternative<ReadyChangedEvent>(frame.events[0].data),
          "race1: host end turn emits only host ready event");
    const PlayerView* hostView = FindPlayer(frame.snapshot, kHostPlayer);
    const PlayerView* guestView = FindPlayer(frame.snapshot, kGuestPlayer);
    Check(hostView != nullptr && hostView->ready && guestView != nullptr &&
              !guestView->ready && frame.snapshot.stamp.round == 1 &&
              frame.snapshot.phase == BattlePhase::PlayerAction,
          "race1: host ready does not settle while guest not ready");
  }
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 2; }),
        "race1: guest reaches version 2");
  const UpdateSummary guestSeesHostEnd = Summarize(battle.guest->PollUpdates());
  Check(guestSeesHostEnd.results.empty() && guestSeesHostEnd.frames.size() == 1,
        "race1: guest gets host ready frame only");

  const BattleViewStamp version2Stamp =
      StampOf(*battle.guest->LatestSnapshot());
  const CommandId cancelId =
      battle.guest->Submit(version2Stamp, CancelEndTurnCommand{});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->HasPendingUpdates(); }),
        "race1: guest cancel receipt received");
  const UpdateSummary cancelSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* cancelReceipt =
      FindResult(cancelSummary.results, cancelId);
  Check(cancelReceipt != nullptr &&
            cancelReceipt->state == CommandState::Rejected &&
            cancelReceipt->error == CommandError::NotReady,
        "race1: guest cancel rejected NotReady");
  Check(cancelReceipt != nullptr && cancelReceipt->order.has_value() &&
            *cancelReceipt->order == 2 &&
            cancelReceipt->nextExpectedSequence == 2 &&
            cancelReceipt->version == 2,
        "race1: guest cancel consumed order 2 sequence 1 version 2");
  Check(cancelSummary.frames.empty(), "race1: guest cancel produces no frame");
  const BattleSnapshot afterCancel = *battle.guest->LatestSnapshot();
  Check(afterCancel.stamp.version == 2 && afterCancel.lastEvent == 12 &&
            FindPlayer(afterCancel, kHostPlayer)->ready &&
            !FindPlayer(afterCancel, kGuestPlayer)->ready,
        "race1: cancel leaves host ready and state unchanged");

  const CommandId guestEnd =
      battle.guest->Submit(version2Stamp, EndTurnCommand{});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() {
                    return battle.guest->Sync().AppliedVersion() >= 3 &&
                           battle.guest->HasPendingUpdates();
                  }),
        "race1: settlement reaches version 3");
  const UpdateSummary guestEndSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* guestEndReceipt =
      FindResult(guestEndSummary.results, guestEnd);
  Check(guestEndReceipt != nullptr &&
            guestEndReceipt->state == CommandState::Resolved &&
            guestEndReceipt->order.has_value() &&
            *guestEndReceipt->order == 3 &&
            guestEndReceipt->nextExpectedSequence == 3 &&
            guestEndReceipt->version == 3,
        "race1: guest end turn order 3 version 3");
  Check(guestEndSummary.frames.size() == 1, "race1: settlement frame present");
  if (guestEndSummary.frames.size() == 1) {
    const BattleFrame& frame = *guestEndSummary.frames[0].frame;
    Check(EventSequences(frame.events) ==
              std::vector<EventSequence>({13, 14, 15, 16, 17, 18}),
          "race1: settlement events 13..18");
    Check(frame.snapshot.stamp.round == 2 &&
              frame.snapshot.phase == BattlePhase::PlayerAction,
          "race1: settlement advanced to round 2");
    const PlayerView* hostView = FindPlayer(frame.snapshot, kHostPlayer);
    const PlayerView* guestView = FindPlayer(frame.snapshot, kGuestPlayer);
    Check(hostView != nullptr && hostView->combatant.hp == 48 &&
              hostView->energy == 3 && !hostView->ready &&
              guestView != nullptr && guestView->combatant.hp == 50 &&
              guestView->energy == 3 && !guestView->ready,
          "race1: enemy attacked host, round reset ready and energy");
    Check(frame.snapshot.lastEvent == 18 && frame.snapshot.stamp.version == 3,
          "race1: settlement snapshot version 3 lastEvent 18");
  }
  const UpdateSummary hostAfterGuestEnd =
      Summarize(battle.Host().PollLocalUpdates());
  Check(
      hostAfterGuestEnd.results.empty() && hostAfterGuestEnd.frames.size() == 1,
      "race1: host gets settlement frame only");
  if (hostAfterGuestEnd.frames.size() == 1 &&
      guestEndSummary.frames.size() == 1) {
    Check(SameSnapshot(*battle.guest->LatestSnapshot(),
                       hostAfterGuestEnd.frames[0].frame->snapshot),
          "race1: both sides identical after settlement");
  }
}

/***************************************************************************
  函数名称：TestEndTurnCancelRaceGuestFirst
  功    能：验证结束回合取消竞争访客首个的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、battle.Boot、StampOf。
 ***************************************************************************/
void TestEndTurnCancelRaceGuestFirst() {
  StandardBattle battle;
  Check(battle.Boot(), "race2: standard battle boots");
  const BattleViewStamp startStamp = StampOf(*battle.guest->LatestSnapshot());

  const CommandId guestEnd = battle.guest->Submit(startStamp, EndTurnCommand{});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() {
                    return battle.guest->Sync().AppliedVersion() >= 2 &&
                           battle.guest->HasPendingUpdates();
                  }),
        "race2: guest end turn reaches version 2");
  const UpdateSummary guestEndSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* guestEndReceipt =
      FindResult(guestEndSummary.results, guestEnd);
  Check(guestEndReceipt != nullptr &&
            guestEndReceipt->state == CommandState::Resolved &&
            guestEndReceipt->order.has_value() &&
            *guestEndReceipt->order == 1 &&
            guestEndReceipt->nextExpectedSequence == 2 &&
            guestEndReceipt->version == 2,
        "race2: guest end turn order 1 version 2");
  Check(guestEndSummary.frames.size() == 1 &&
            EventSequences(guestEndSummary.frames[0].frame->events) ==
                std::vector<EventSequence>({12}),
        "race2: guest end turn emits guest ready event 12");
  const UpdateSummary hostSeesGuestEnd =
      Summarize(battle.Host().PollLocalUpdates());
  Check(hostSeesGuestEnd.results.empty() && hostSeesGuestEnd.frames.size() == 1,
        "race2: host gets guest ready frame");
  const BattleSnapshot version2 =
      hostSeesGuestEnd.frames.empty()
          ? *battle.guest->LatestSnapshot()
          : hostSeesGuestEnd.frames[0].frame->snapshot;
  Check(version2.stamp.version == 2 &&
            FindPlayer(version2, kGuestPlayer)->ready &&
            !FindPlayer(version2, kHostPlayer)->ready,
        "race2: guest ready host not ready");

  const CommandId hostCancel =
      battle.Host().SubmitLocal(StampOf(version2), CancelEndTurnCommand{});
  const UpdateSummary hostCancelSummary =
      Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* hostCancelReceipt =
      FindResult(hostCancelSummary.results, hostCancel);
  Check(hostCancelReceipt != nullptr &&
            hostCancelReceipt->state == CommandState::Rejected &&
            hostCancelReceipt->error == CommandError::NotReady,
        "race2: host cancel rejected NotReady");
  Check(hostCancelReceipt != nullptr && hostCancelReceipt->order.has_value() &&
            *hostCancelReceipt->order == 2 &&
            hostCancelReceipt->nextExpectedSequence == 2 &&
            hostCancelReceipt->version == 2,
        "race2: host cancel consumed order 2 sequence 1 version 2");
  Check(hostCancelSummary.frames.empty(),
        "race2: host cancel produces no frame");
  BattleSnapshot afterCancel = battle.Core().Snapshot();
  Check(afterCancel.stamp.version == 2 && afterCancel.lastEvent == 12 &&
            FindPlayer(afterCancel, kGuestPlayer)->ready &&
            !FindPlayer(afterCancel, kHostPlayer)->ready,
        "race2: cancel leaves guest ready and state unchanged");

  const CommandId hostEnd =
      battle.Host().SubmitLocal(StampOf(version2), EndTurnCommand{});
  const UpdateSummary hostEndSummary =
      Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* hostEndReceipt =
      FindResult(hostEndSummary.results, hostEnd);
  Check(hostEndReceipt != nullptr &&
            hostEndReceipt->state == CommandState::Resolved &&
            hostEndReceipt->order.has_value() && *hostEndReceipt->order == 3 &&
            hostEndReceipt->nextExpectedSequence == 3 &&
            hostEndReceipt->version == 3,
        "race2: host end turn order 3 version 3");
  Check(hostEndSummary.frames.size() == 1,
        "race2: host settlement frame present");
  if (hostEndSummary.frames.size() == 1) {
    const BattleFrame& frame = *hostEndSummary.frames[0].frame;
    Check(EventSequences(frame.events) ==
              std::vector<EventSequence>({13, 14, 15, 16, 17, 18}),
          "race2: settlement events 13..18");
    const PlayerView* hostView = FindPlayer(frame.snapshot, kHostPlayer);
    const PlayerView* guestView = FindPlayer(frame.snapshot, kGuestPlayer);
    Check(frame.snapshot.stamp.round == 2 &&
              frame.snapshot.phase == BattlePhase::PlayerAction &&
              hostView != nullptr && hostView->combatant.hp == 48 &&
              hostView->energy == 3 && guestView != nullptr &&
              guestView->combatant.hp == 50 && guestView->energy == 3 &&
              !hostView->ready && !guestView->ready,
          "race2: settlement advanced round and reset players");
  }
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 3; }),
        "race2: guest receives settlement");
  const UpdateSummary guestAfterSettlement =
      Summarize(battle.guest->PollUpdates());
  Check(guestAfterSettlement.results.empty() &&
            guestAfterSettlement.frames.size() == 1,
        "race2: guest gets settlement frame only");
  if (guestAfterSettlement.frames.size() == 1 &&
      hostEndSummary.frames.size() == 1) {
    Check(SameSnapshot(*battle.guest->LatestSnapshot(),
                       hostEndSummary.frames[0].frame->snapshot),
          "race2: both sides identical after settlement");
  }
}

/***************************************************************************
  函数名称：TestPendingChoice
  功    能：验证待处理的选择请求的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、battle.Boot、FindPlayer。
 ***************************************************************************/
void TestPendingChoice() {
  StandardBattle battle;
  Check(battle.Boot(), "choice: standard battle boots");
  const BattleSnapshot hostStart = battle.hostUpdates[0].frame->snapshot;
  const EntityId enemyId = hostStart.enemies[0].combatant.id;
  const PlayerView* hostView = FindPlayer(hostStart, kHostPlayer);
  const CardView* choiceCard =
      hostView == nullptr ? nullptr : FindCardByCost(*hostView, 2);
  Check(choiceCard != nullptr && choiceCard->definition == kChoiceDefinition,
        "choice: choice card in host hand");

  const CommandId choiceCommand = battle.Host().SubmitLocal(
      StampOf(hostStart), PlayCardCommand{choiceCard->id, {enemyId}});
  const UpdateSummary hostChoice = Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* choiceReceipt =
      FindResult(hostChoice.results, choiceCommand);
  Check(choiceReceipt != nullptr &&
            choiceReceipt->state == CommandState::WaitingForInput &&
            choiceReceipt->error == CommandError::None,
        "choice: play card waits for input");
  Check(choiceReceipt != nullptr && choiceReceipt->order.has_value() &&
            *choiceReceipt->order == 1 &&
            choiceReceipt->nextExpectedSequence == 2 &&
            choiceReceipt->version == 2 &&
            choiceReceipt->pendingChoice.has_value() &&
            *choiceReceipt->pendingChoice == ChoiceRequestId{1},
        "choice: receipt carries pending choice request 1");
  Check(hostChoice.frames.size() == 1,
        "choice: pending choice frame published");
  if (hostChoice.frames.size() == 1) {
    const BattleFrame& frame = *hostChoice.frames[0].frame;
    Check(
        EventSequences(frame.events) ==
                std::vector<EventSequence>({12, 13, 14}) &&
            std::holds_alternative<ChoiceRequestedEvent>(frame.events[2].data),
        "choice: events end with choice requested");
    Check(
        frame.snapshot.pendingChoice.has_value() &&
            frame.snapshot.pendingChoice->request == ChoiceRequestId{1} &&
            frame.snapshot.pendingChoice->owner == kHostPlayer &&
            frame.snapshot.pendingChoice->rule.domain ==
                TargetDomain::LivingEnemies &&
            frame.snapshot.pendingChoice->rule.minCount == 1 &&
            frame.snapshot.pendingChoice->rule.maxCount == 1 &&
            frame.snapshot.pendingChoice->options.size() == 1 &&
            std::get_if<EntityId>(&frame.snapshot.pendingChoice->options[0]) !=
                nullptr &&
            *std::get_if<EntityId>(&frame.snapshot.pendingChoice->options[0]) ==
                enemyId,
        "choice: snapshot pending choice describes options");
    Check(frame.snapshot.enemies[0].combatant.hp == 30 &&
              frame.snapshot.stamp.version == 2 &&
              frame.snapshot.lastEvent == 14,
          "choice: enemy untouched while waiting");
  }
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 2; }),
        "choice: guest reaches version 2");
  const UpdateSummary guestChoice = Summarize(battle.guest->PollUpdates());
  Check(guestChoice.results.empty() && guestChoice.frames.size() == 1 &&
            guestChoice.frames[0].frame->snapshot.pendingChoice.has_value() &&
            guestChoice.frames[0].frame->snapshot.pendingChoice->request ==
                ChoiceRequestId{1},
        "choice: guest sees pending choice");
  const BattleSnapshot pendingSnapshot = *battle.guest->LatestSnapshot();
  const BattleViewStamp pendingStamp = StampOf(pendingSnapshot);
  const int appliedWhilePending = battle.Core().AppliedCount();

  // 等待期间普通命令收到等待反馈，不改状态、不发帧。
  const PlayerView* guestView = FindPlayer(pendingSnapshot, kGuestPlayer);
  const CardView* guestCost1 =
      guestView == nullptr ? nullptr : FindCardByCost(*guestView, 1);
  const CommandId guestOrdinary = battle.guest->Submit(
      pendingStamp, PlayCardCommand{guestCost1->id, {enemyId}});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->HasPendingUpdates(); }),
        "choice: guest ordinary command answered");
  const UpdateSummary guestOrdinarySummary =
      Summarize(battle.guest->PollUpdates());
  const CommandResult* guestOrdinaryReceipt =
      FindResult(guestOrdinarySummary.results, guestOrdinary);
  Check(guestOrdinaryReceipt != nullptr &&
            guestOrdinaryReceipt->state == CommandState::WaitingForInput &&
            guestOrdinaryReceipt->error == CommandError::WaitingForChoice,
        "choice: ordinary guest command waits");
  Check(guestOrdinaryReceipt != nullptr &&
            guestOrdinaryReceipt->order.has_value() &&
            *guestOrdinaryReceipt->order == 2 &&
            guestOrdinaryReceipt->nextExpectedSequence == 2 &&
            guestOrdinaryReceipt->version == 2 &&
            guestOrdinaryReceipt->pendingChoice.has_value() &&
            *guestOrdinaryReceipt->pendingChoice == ChoiceRequestId{1},
        "choice: waiting receipt carries order 2 and choice 1");
  Check(guestOrdinarySummary.frames.empty(),
        "choice: waiting guest command produces no frame");
  const BattleSnapshot afterGuestOrdinary = *battle.guest->LatestSnapshot();
  const PlayerView* guestAfterOrdinary =
      FindPlayer(afterGuestOrdinary, kGuestPlayer);
  const PlayerView* hostAfterOrdinary =
      FindPlayer(afterGuestOrdinary, kHostPlayer);
  Check(afterGuestOrdinary.stamp.version == 2 &&
            afterGuestOrdinary.lastEvent == 14 &&
            afterGuestOrdinary.enemies[0].combatant.hp == 30 &&
            guestAfterOrdinary != nullptr && guestAfterOrdinary->energy == 3 &&
            guestAfterOrdinary->hand.size() == 5 &&
            hostAfterOrdinary != nullptr && hostAfterOrdinary->energy == 1 &&
            hostAfterOrdinary->hand.size() == 4 &&
            afterGuestOrdinary.pendingChoice.has_value(),
        "choice: guest ordinary command leaves state unchanged");

  const CommandId hostOrdinary =
      battle.Host().SubmitLocal(pendingStamp, EndTurnCommand{});
  const UpdateSummary hostOrdinarySummary =
      Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* hostOrdinaryReceipt =
      FindResult(hostOrdinarySummary.results, hostOrdinary);
  Check(hostOrdinaryReceipt != nullptr &&
            hostOrdinaryReceipt->state == CommandState::WaitingForInput &&
            hostOrdinaryReceipt->error == CommandError::WaitingForChoice,
        "choice: ordinary host command waits");
  Check(hostOrdinaryReceipt != nullptr &&
            hostOrdinaryReceipt->order.has_value() &&
            *hostOrdinaryReceipt->order == 3 &&
            hostOrdinaryReceipt->nextExpectedSequence == 3 &&
            hostOrdinaryReceipt->version == 2 &&
            hostOrdinaryReceipt->pendingChoice.has_value() &&
            *hostOrdinaryReceipt->pendingChoice == ChoiceRequestId{1},
        "choice: host waiting receipt order 3");
  Check(hostOrdinarySummary.frames.empty(),
        "choice: waiting host command produces no frame");
  Check(!battle.Core().Snapshot().players[0].ready &&
            battle.Core().AppliedCount() == appliedWhilePending,
        "choice: host end turn not applied while waiting");

  // 非归属玩家回应：拒绝。
  const CommandId guestChoose = battle.guest->Submit(
      pendingStamp, ChooseTargetCommand{ChoiceRequestId{1}, {enemyId}});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->HasPendingUpdates(); }),
        "choice: non-owner response answered");
  const UpdateSummary guestChooseSummary =
      Summarize(battle.guest->PollUpdates());
  const CommandResult* guestChooseReceipt =
      FindResult(guestChooseSummary.results, guestChoose);
  Check(guestChooseReceipt != nullptr &&
            guestChooseReceipt->state == CommandState::Rejected &&
            guestChooseReceipt->error == CommandError::InvalidChoice,
        "choice: non-owner response rejected InvalidChoice");
  Check(guestChooseReceipt != nullptr &&
            guestChooseReceipt->order.has_value() &&
            *guestChooseReceipt->order == 4 &&
            guestChooseReceipt->nextExpectedSequence == 3 &&
            guestChooseReceipt->version == 2 &&
            guestChooseReceipt->pendingChoice.has_value() &&
            *guestChooseReceipt->pendingChoice == ChoiceRequestId{1},
        "choice: non-owner response consumes order and sequence");
  Check(guestChooseSummary.frames.empty(),
        "choice: non-owner response produces no frame");
  Check(battle.Core().AppliedCount() == appliedWhilePending &&
            battle.Core().Snapshot().enemies[0].combatant.hp == 30 &&
            battle.Core().Snapshot().pendingChoice.has_value(),
        "choice: non-owner response leaves choice pending");

  auto CheckHostReject = [&](const BattleCommand& command, int expectedOrder,
                             int expectedNext, const std::string& label) {
    const CommandId id = battle.Host().SubmitLocal(pendingStamp, command);
    const UpdateSummary summary = Summarize(battle.Host().PollLocalUpdates());
    const CommandResult* receipt = FindResult(summary.results, id);
    Check(receipt != nullptr && receipt->state == CommandState::Rejected &&
              receipt->error == CommandError::InvalidChoice,
          label + ": rejected InvalidChoice");
    Check(receipt != nullptr && receipt->order.has_value() &&
              *receipt->order == expectedOrder &&
              receipt->nextExpectedSequence == expectedNext &&
              receipt->version == 2 && receipt->pendingChoice.has_value() &&
              *receipt->pendingChoice == ChoiceRequestId{1},
          label + ": order, sequence and pending choice reported");
    Check(summary.frames.empty(), label + ": no frame published");
    const BattleSnapshot snapshot = battle.Core().Snapshot();
    Check(snapshot.stamp.version == 2 &&
              snapshot.enemies[0].combatant.hp == 30 &&
              snapshot.pendingChoice.has_value() &&
              snapshot.pendingChoice->request == ChoiceRequestId{1} &&
              battle.Core().AppliedCount() == appliedWhilePending,
          label + ": state unchanged");
  };
  CheckHostReject(ChooseTargetCommand{ChoiceRequestId{2}, {enemyId}}, 5, 4,
                  "choice: wrong request id");
  CheckHostReject(ChooseTargetCommand{ChoiceRequestId{1}, {EntityId{4242}}}, 6,
                  5, "choice: option not offered");
  CheckHostReject(ChooseTargetCommand{ChoiceRequestId{1}, {}}, 7, 6,
                  "choice: too few targets");

  // 合法回应：结算一次，清除待选择。
  const CommandId chooseCommand = battle.Host().SubmitLocal(
      pendingStamp, ChooseTargetCommand{ChoiceRequestId{1}, {enemyId}});
  const UpdateSummary hostChoose = Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* chooseReceipt =
      FindResult(hostChoose.results, chooseCommand);
  Check(chooseReceipt != nullptr &&
            chooseReceipt->state == CommandState::Resolved &&
            chooseReceipt->error == CommandError::None,
        "choice: valid response resolved");
  Check(chooseReceipt != nullptr && chooseReceipt->order.has_value() &&
            *chooseReceipt->order == 8 &&
            chooseReceipt->nextExpectedSequence == 7 &&
            chooseReceipt->version == 3 &&
            !chooseReceipt->pendingChoice.has_value(),
        "choice: valid response order 8 next 7 version 3");
  Check(hostChoose.frames.size() == 1, "choice: resolution frame published");
  if (hostChoose.frames.size() == 1) {
    const BattleFrame& frame = *hostChoose.frames[0].frame;
    Check(EventSequences(frame.events) == std::vector<EventSequence>({15}) &&
              std::holds_alternative<DamageAppliedEvent>(frame.events[0].data),
          "choice: single damage event 15");
    const DamageAppliedEvent& damage =
        std::get<DamageAppliedEvent>(frame.events[0].data);
    Check(damage.hpLost == 5 && damage.target == enemyId &&
              damage.source.has_value() && *damage.source == EntityId{100},
          "choice: damage from host to target enemy");
    Check(!frame.snapshot.pendingChoice.has_value() &&
              frame.snapshot.enemies[0].combatant.hp == 25 &&
              frame.snapshot.stamp.version == 3 &&
              frame.snapshot.lastEvent == 15,
          "choice: snapshot cleared pending choice and applied damage once");
  }
  Check(battle.Core().AppliedCount() == appliedWhilePending + 1,
        "choice: resolution applied once");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 3; }),
        "choice: guest reaches version 3");
  const UpdateSummary guestResolution = Summarize(battle.guest->PollUpdates());
  Check(guestResolution.results.empty() && guestResolution.frames.size() == 1 &&
            EventSequences(guestResolution.frames[0].frame->events) ==
                std::vector<EventSequence>({15}) &&
            !guestResolution.frames[0]
                 .frame->snapshot.pendingChoice.has_value() &&
            guestResolution.frames[0].frame->snapshot.enemies[0].combatant.hp ==
                25,
        "choice: guest sees resolution once");

  // 重发已完成的回应：返回已知回执，不再触发剩余效果。
  const int appliedAfterResolution = battle.Core().AppliedCount();
  Check(battle.Host().ResendLocal(chooseCommand),
        "choice: resend resolved response reaches core");
  const UpdateSummary hostResend = Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* resendReceipt =
      FindResult(hostResend.results, chooseCommand);
  Check(resendReceipt != nullptr &&
            resendReceipt->state == CommandState::Resolved &&
            resendReceipt->order.has_value() && *resendReceipt->order == 8 &&
            resendReceipt->nextExpectedSequence == 7 &&
            resendReceipt->version == 3 &&
            !resendReceipt->pendingChoice.has_value(),
        "choice: resend returns stored receipt");
  Check(hostResend.frames.empty() && hostResend.resolutions.empty(),
        "choice: resend produces no frame or resolution");
  battle.Poll();
  Check(battle.Core().AppliedCount() == appliedAfterResolution &&
            battle.Core().Snapshot().enemies[0].combatant.hp == 25 &&
            !battle.guest->HasPendingUpdates(),
        "choice: resend not applied again and guest sees nothing");

  // 旧请求 ID 再次使用：待选择已清除，按无效选择拒绝。
  const BattleViewStamp version3Stamp = StampOf(battle.Core().Snapshot());
  const CommandId staleChoose = battle.Host().SubmitLocal(
      version3Stamp, ChooseTargetCommand{ChoiceRequestId{1}, {enemyId}});
  const UpdateSummary staleChooseSummary =
      Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* staleChooseReceipt =
      FindResult(staleChooseSummary.results, staleChoose);
  Check(staleChooseReceipt != nullptr &&
            staleChooseReceipt->state == CommandState::Rejected &&
            staleChooseReceipt->error == CommandError::InvalidChoice &&
            staleChooseReceipt->order.has_value() &&
            *staleChooseReceipt->order == 9 &&
            staleChooseReceipt->nextExpectedSequence == 8 &&
            staleChooseReceipt->version == 3 &&
            !staleChooseReceipt->pendingChoice.has_value(),
        "choice: reused old request id rejected");
  Check(staleChooseSummary.frames.empty() &&
            battle.Core().Snapshot().enemies[0].combatant.hp == 25,
        "choice: reused old request id leaves state unchanged");

  // 选择结束后普通命令恢复可用。
  const BattleSnapshot afterChoice = battle.Core().Snapshot();
  const PlayerView* hostAfterChoice = FindPlayer(afterChoice, kHostPlayer);
  const CardView* hostCost1 = hostAfterChoice == nullptr
                                  ? nullptr
                                  : FindCardByCost(*hostAfterChoice, 1);
  Check(hostCost1 != nullptr, "choice: host still has cost 1 card");
  const CommandId resumeCommand = battle.Host().SubmitLocal(
      version3Stamp, PlayCardCommand{hostCost1->id, {enemyId}});
  const UpdateSummary hostResume = Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* resumeReceipt =
      FindResult(hostResume.results, resumeCommand);
  Check(resumeReceipt != nullptr &&
            resumeReceipt->state == CommandState::Resolved &&
            resumeReceipt->error == CommandError::None,
        "choice: ordinary command works after choice resolved");
  Check(resumeReceipt != nullptr && resumeReceipt->order.has_value() &&
            *resumeReceipt->order == 10 &&
            resumeReceipt->nextExpectedSequence == 9 &&
            resumeReceipt->version == 4,
        "choice: resumed command order 10 next 9 version 4");
  Check(
      hostResume.frames.size() == 1 &&
          hostResume.frames[0].frame->snapshot.enemies[0].combatant.hp == 20 &&
          EventSequences(hostResume.frames[0].frame->events) ==
              std::vector<EventSequence>({16, 17, 18}),
      "choice: resumed command emits events 16..18 and damages enemy");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 4; }),
        "choice: guest reaches version 4");
  const BattleSnapshot guestFinal = *battle.guest->LatestSnapshot();
  Check(guestFinal.stamp.version == 4 && guestFinal.lastEvent == 18 &&
            guestFinal.enemies[0].combatant.hp == 20 &&
            SameSnapshot(guestFinal, battle.Core().Snapshot()),
        "choice: guest final snapshot matches authority");
}

/***************************************************************************
  函数名称：TestClientResendDuplicate
  功    能：验证客户端重发重复的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、battle.Boot、battle.guest->LatestSnapshot。
 ***************************************************************************/
void TestClientResendDuplicate() {
  StandardBattle battle;
  Check(battle.Boot(), "resend: standard battle boots");
  const BattleSnapshot start = *battle.guest->LatestSnapshot();
  const PlayerView* guestView = FindPlayer(start, kGuestPlayer);
  const CardView* guestCost1 =
      guestView == nullptr ? nullptr : FindCardByCost(*guestView, 1);
  const CardView* guestCost2 =
      guestView == nullptr ? nullptr : FindCardByCost(*guestView, 2);
  const EntityId enemyId = start.enemies[0].combatant.id;
  Check(guestCost1 != nullptr && guestCost2 != nullptr, "resend: hand lookup");

  const CommandId id = battle.guest->Submit(
      StampOf(start), PlayCardCommand{guestCost1->id, {enemyId}});
  Check(id == CommandId{1}, "resend: first guest command id 1");
  Check(battle.guest->Resend(id), "resend: pending command resent");
  Check(!battle.guest->Resend(CommandId{99}),
        "resend: unknown command id refused");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() {
                    return battle.guest->Sync().AppliedVersion() >= 2 &&
                           battle.guest->NextClientSequence() == 2;
                  }),
        "resend: battle advances to version 2");
  for (int i = 0; i < 10; ++i) {
    battle.Poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  const UpdateSummary summary = Summarize(battle.guest->PollUpdates());
  Check(summary.results.size() == 2, "resend: duplicate yields two receipts");
  for (const CommandResult& result : summary.results) {
    Check(result.key.id == id && result.key.player == kGuestPlayer &&
              result.state == CommandState::Resolved &&
              result.error == CommandError::None && result.order.has_value() &&
              *result.order == 1 && result.nextExpectedSequence == 2 &&
              result.version == 2,
          "resend: duplicate receipts identical");
  }
  Check(summary.frames.size() == 1, "resend: only one state frame published");
  if (summary.frames.size() == 1) {
    const BattleFrame& frame = *summary.frames[0].frame;
    Check(EventSequences(frame.events) ==
                  std::vector<EventSequence>({12, 13, 14}) &&
              frame.snapshot.enemies[0].combatant.hp == 25,
          "resend: frame version 2 enemy hp 25");
  }
  const BattleSnapshot afterResend = *battle.guest->LatestSnapshot();
  const PlayerView* guestAfter = FindPlayer(afterResend, kGuestPlayer);
  Check(guestAfter != nullptr && guestAfter->energy == 2 &&
            guestAfter->hand.size() == 4 && afterResend.stamp.version == 2 &&
            afterResend.lastEvent == 14,
        "resend: energy, hand, damage applied once");
  Check(battle.Core().AppliedCount() == 1, "resend: core applied once");
  Check(battle.guest->NextClientSequence() == 2,
        "resend: duplicate receipt does not regress sequence");
  Check(!battle.guest->Resend(id),
        "resend: resolved command no longer resendable");

  const CommandId second = battle.guest->Submit(
      StampOf(afterResend), PlayCardCommand{guestCost2->id, {enemyId}});
  Check(second == CommandId{2}, "resend: next command id 2");
  Check(battle.guest->NextClientSequence() == 3,
        "resend: next sequence continues at 2 consumed");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() {
                    return battle.guest->Sync().AppliedVersion() >= 3 &&
                           battle.guest->HasPendingUpdates();
                  }),
        "resend: next command reaches version 3");
  const UpdateSummary secondSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* secondReceipt =
      FindResult(secondSummary.results, second);
  Check(secondReceipt != nullptr &&
            secondReceipt->state == CommandState::Resolved &&
            secondReceipt->order.has_value() && *secondReceipt->order == 2 &&
            secondReceipt->nextExpectedSequence == 3 &&
            secondReceipt->version == 3,
        "resend: next command resolved with order 2");
  Check(
      secondSummary.frames.size() == 1 &&
          EventSequences(secondSummary.frames[0].frame->events) ==
              std::vector<EventSequence>({15, 16, 17}) &&
          secondSummary.frames[0].frame->snapshot.enemies[0].combatant.hp == 20,
      "resend: next command frame events 15..17 enemy hp 20");
}

/***************************************************************************
  函数名称：TestTerminalVictory
  功    能：验证终局胜利的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、battle.Boot、battle.guest->LatestSnapshot。
 ***************************************************************************/
void TestTerminalVictory() {
  StandardBattle battle(10);
  Check(battle.Boot(), "terminal: low-health battle boots");
  const BattleSnapshot hostStart = battle.hostUpdates[0].frame->snapshot;
  const BattleSnapshot guestStart = *battle.guest->LatestSnapshot();
  const EntityId enemyId = hostStart.enemies[0].combatant.id;
  Check(hostStart.enemies[0].combatant.hp == 10,
        "terminal: enemy starts at 10 hp");
  const CardView* hostCost1 =
      FindCardByCost(*FindPlayer(hostStart, kHostPlayer), 1);
  const CardView* guestCost1 =
      FindCardByCost(*FindPlayer(guestStart, kGuestPlayer), 1);
  Check(hostCost1 != nullptr && guestCost1 != nullptr, "terminal: hand lookup");

  const CommandId hostFirst = battle.Host().SubmitLocal(
      StampOf(hostStart), PlayCardCommand{hostCost1->id, {enemyId}});
  const UpdateSummary hostFirstSummary =
      Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* hostFirstReceipt =
      FindResult(hostFirstSummary.results, hostFirst);
  Check(
      hostFirstReceipt != nullptr &&
          hostFirstReceipt->state == CommandState::Resolved &&
          hostFirstReceipt->order.has_value() &&
          *hostFirstReceipt->order == 1 && hostFirstReceipt->version == 2 &&
          hostFirstSummary.frames.size() == 1 &&
          hostFirstSummary.frames[0].frame->snapshot.enemies[0].combatant.hp ==
              5 &&
          !hostFirstSummary.frames[0].frame->snapshot.outcome.has_value(),
      "terminal: host first hit leaves enemy at 5 without outcome");
  Check(hostFirstSummary.resolutions.empty(),
        "terminal: no resolution before battle ends");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 2; }),
        "terminal: guest reaches version 2");
  battle.guest->PollUpdates();

  const BattleViewStamp version2Stamp =
      StampOf(*battle.guest->LatestSnapshot());
  const CommandId guestKill = battle.guest->Submit(
      version2Stamp, PlayCardCommand{guestCost1->id, {enemyId}});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() {
                    return battle.guest->Sync().AppliedVersion() >= 3 &&
                           battle.guest->HasPendingUpdates();
                  }),
        "terminal: kill reaches version 3");
  const UpdateSummary guestKillSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* guestKillReceipt =
      FindResult(guestKillSummary.results, guestKill);
  Check(guestKillReceipt != nullptr &&
            guestKillReceipt->state == CommandState::Resolved &&
            guestKillReceipt->order.has_value() &&
            *guestKillReceipt->order == 2 &&
            guestKillReceipt->nextExpectedSequence == 2 &&
            guestKillReceipt->version == 3,
        "terminal: killing command resolved with order 2");
  Check(guestKillSummary.frames.size() == 1,
        "terminal: killing frame received");
  if (guestKillSummary.frames.size() == 1) {
    const BattleFrame& frame = *guestKillSummary.frames[0].frame;
    Check(EventSequences(frame.events) ==
                  std::vector<EventSequence>({15, 16, 17, 18, 19, 20}) &&
              std::holds_alternative<EnemyDiedEvent>(frame.events[3].data) &&
              std::holds_alternative<BattleEndedEvent>(frame.events[5].data),
          "terminal: kill frame events 15..20 end with battle ended");
    Check(frame.snapshot.outcome.has_value() &&
              *frame.snapshot.outcome == BattleOutcome::Victory &&
              frame.snapshot.phase == BattlePhase::Victory &&
              frame.snapshot.enemies[0].combatant.hp == 0 &&
              !frame.snapshot.enemies[0].intent.has_value() &&
              frame.snapshot.stamp.version == 3 &&
              frame.snapshot.lastEvent == 20,
          "terminal: snapshot carries Victory outcome");
  }
  const UpdateSummary hostAfterKill =
      Summarize(battle.Host().PollLocalUpdates());
  Check(hostAfterKill.results.empty() && hostAfterKill.frames.size() == 1,
        "terminal: host receives terminal frame");
  if (hostAfterKill.frames.size() == 1) {
    Check(SameSnapshot(*battle.guest->LatestSnapshot(),
                       hostAfterKill.frames[0].frame->snapshot),
          "terminal: both sides identical at terminal snapshot");
  }
  Check(hostAfterKill.resolutions.size() == 1,
        "terminal: host receives one battle resolution");
  if (hostAfterKill.resolutions.size() == 1) {
    const BattleResolution& resolution = hostAfterKill.resolutions[0];
    Check(resolution.battle == kBattle &&
              resolution.outcome == BattleOutcome::Victory &&
              resolution.players.size() == 2 &&
              resolution.players[0].player == kHostPlayer &&
              resolution.players[0].hp == 50 &&
              resolution.players[1].player == kGuestPlayer,
          "terminal: resolution records battle, outcome and players");
  }
  Check(!battle.Host().BattleRunning() &&
            !battle.Host().ActiveBattle().has_value(),
        "terminal: host ends active battle");
  const RoomState hostRoom = battle.Host().CurrentRoom();
  Check(hostRoom.phase == RoomPhase::Lobby && !hostRoom.battle.has_value() &&
            hostRoom.players.size() == 2 && !hostRoom.players[0].ready &&
            !hostRoom.players[1].ready,
        "terminal: host room returns to Lobby keeping guest");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() {
                    return battle.guest->CurrentRoom().has_value() &&
                           battle.guest->CurrentRoom()->phase ==
                               RoomPhase::Lobby;
                  }),
        "terminal: guest sees room return to Lobby");
  Check(battle.guest->CurrentRoom()->players.size() == 2 &&
            !battle.guest->CurrentRoom()->battle.has_value(),
        "terminal: guest room state has both players without battle");

  // 终局后重发：不重新结算、不再发帧；结果写回由 A 的冒险状态按 BattleId 幂等处理（见文档）。
  const int appliedAtEnd = battle.Core().AppliedCount();
  Check(battle.Host().ResendLocal(hostFirst),
        "terminal: post-battle resend reaches core");
  const UpdateSummary hostResend = Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* resendReceipt =
      FindResult(hostResend.results, hostFirst);
  Check(resendReceipt != nullptr &&
            resendReceipt->state == CommandState::Rejected &&
            resendReceipt->error == CommandError::BattleClosed &&
            resendReceipt->version == 3 &&
            resendReceipt->nextExpectedSequence == 0,
        "terminal: post-battle resend rejected BattleClosed");
  Check(hostResend.frames.empty() && hostResend.resolutions.empty(),
        "terminal: post-battle resend yields no frame or resolution");
  Check(battle.Core().AppliedCount() == appliedAtEnd &&
            battle.Core().Snapshot().enemies[0].combatant.hp == 0,
        "terminal: post-battle resend does not re-apply");

  const BattleSnapshot terminal = *battle.guest->LatestSnapshot();
  const CardView* guestCost2 =
      FindCardByCost(*FindPlayer(terminal, kGuestPlayer), 2);
  const CommandId lateCommand = battle.guest->Submit(
      StampOf(terminal), PlayCardCommand{guestCost2->id, {enemyId}});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->HasPendingUpdates(); }),
        "terminal: post-battle guest command answered");
  const UpdateSummary lateSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* lateReceipt =
      FindResult(lateSummary.results, lateCommand);
  Check(lateReceipt != nullptr &&
            lateReceipt->state == CommandState::Rejected &&
            lateReceipt->error == CommandError::BattleClosed &&
            lateReceipt->version == 3 && lateReceipt->nextExpectedSequence == 0,
        "terminal: post-battle guest command rejected BattleClosed");
  Check(lateSummary.frames.empty(),
        "terminal: post-battle guest command produces no frame");
  Check(battle.guest->NextClientSequence() == 2,
        "terminal: client rolls back unconsumed sequence");
  Check(SameSnapshot(*battle.guest->LatestSnapshot(), terminal),
        "terminal: snapshot remains terminal state");
  Check(battle.Core().AppliedCount() == appliedAtEnd,
        "terminal: post-battle guest command not applied");
}

/***************************************************************************
  函数名称：TestDisconnectDuringChoiceAndRestore
  功    能：验证断线期间选择与恢复的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、battle.Boot、FindCardByCost。
 ***************************************************************************/
void TestDisconnectDuringChoiceAndRestore() {
  StandardBattle battle;
  int restoreCalls = 0;
  RestoreBattleFactory factory =
      [&restoreCalls](const RoomCheckpoint& checkpoint, BattleId fresh) {
        ++restoreCalls;
        const RestoreBattleFactory base = MakeRestoreFactory();
        return base(checkpoint, fresh);
      };
  Check(battle.Boot(factory), "restore: standard battle boots");
  Check(
      battle.hostUpdates.size() == 1 && battle.hostUpdates[0].frame.has_value(),
      "restore: host start frame recorded");
  const BattleSnapshot hostStart = battle.hostUpdates[0].frame->snapshot;
  const EntityId enemyId = hostStart.enemies[0].combatant.id;
  const CardView* choiceCard =
      FindCardByCost(*FindPlayer(hostStart, kHostPlayer), 2);
  Check(choiceCard != nullptr && choiceCard->definition == kChoiceDefinition,
        "restore: choice card lookup");

  battle.Host().SubmitLocal(StampOf(hostStart),
                            PlayCardCommand{choiceCard->id, {enemyId}});
  const UpdateSummary hostChoice = Summarize(battle.Host().PollLocalUpdates());
  Check(hostChoice.results.size() == 1 && hostChoice.frames.size() == 1 &&
            hostChoice.frames[0].frame->snapshot.pendingChoice.has_value() &&
            hostChoice.frames[0].frame->snapshot.pendingChoice->request ==
                ChoiceRequestId{1},
        "restore: choice pending before disconnect");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 2; }),
        "restore: guest sees pending choice");
  Check(battle.guest->LatestSnapshot().has_value() &&
            battle.guest->LatestSnapshot()->pendingChoice.has_value() &&
            battle.guest->LatestSnapshot()->pendingChoice->request ==
                ChoiceRequestId{1},
        "restore: guest snapshot has pending choice");
  battle.guest->PollUpdates();

  // 访客断线：关闭会话销毁套接字。
  const int oldApplied = battle.Core().AppliedCount();
  const std::string reconnectCredential = battle.guest->IssuedCredential();
  battle.guest.reset();
  const bool closed = PumpUntil([&]() { battle.Host().Poll(); },
                                [&]() {
                                  return !battle.Host().GuestConnected() &&
                                         !battle.Host().BattleRunning();
                                });
  Check(closed, "restore: host detects guest disconnect");
  Check(battle.Core().AbortCount() == 1 &&
            battle.Core().AbortedBattle().has_value() &&
            *battle.Core().AbortedBattle() == kBattle,
        "restore: core aborted old battle");
  Check(restoreCalls == 1,
        "restore: checkpoint used once to build fresh setup");
  Check(!battle.Host().ActiveBattle().has_value() &&
            battle.Host().PendingRestoredBattle().has_value() &&
            *battle.Host().PendingRestoredBattle() == kRestoredBattle,
        "restore: fresh battle queued with new id");
  Check(!battle.Host().GuestConnected() && !battle.Host().GuestJoined(),
        "restore: guest connection released while seat is reserved");
  const RoomState roomAfterDrop = battle.Host().CurrentRoom();
  Check(roomAfterDrop.phase == RoomPhase::Lobby &&
            roomAfterDrop.players.size() == 2 &&
            !roomAfterDrop.players[0].ready &&
            !roomAfterDrop.players[1].connected &&
            !roomAfterDrop.battle.has_value(),
        "restore: host room back to Lobby with reserved guest seat");
  const UpdateSummary hostStopped = Summarize(battle.Host().PollLocalUpdates());
  Check(hostStopped.stopped.size() == 1 &&
            hostStopped.stopped[0] == BattleStopReason::RoomAborted &&
            hostStopped.frames.empty() && hostStopped.results.empty() &&
            hostStopped.resolutions.empty(),
        "restore: host receives stopped RoomAborted");
  Check(battle.Core().AppliedCount() == oldApplied &&
            !battle.Core().Snapshot().pendingChoice.has_value(),
        "restore: old battle choice cleared by abort");

  Check(battle.Host().SetLocalReady(true), "restore: host re-readies in Lobby");
  Check(battle.Host().PendingRestoredBattle().has_value() &&
            *battle.Host().PendingRestoredBattle() == kRestoredBattle &&
            !battle.Host().BattleRunning(),
        "restore: fresh battle waits for guest before launching");
  Check(battle.Core().StartCount() == 1,
        "restore: core not restarted before guest returns");

  // 新连接携带原凭证重新加入并准备。
  battle.guest = std::make_unique<TestClient>(battle.Host().Port());
  battle.guest->SetCredential(reconnectCredential);
  battle.guest->Start();
  const bool rejoined =
      PumpUntil([&]() { battle.Poll(); },
                [&]() {
                  return battle.guest->CurrentRoom().has_value() &&
                         battle.Host().GuestJoined();
                });
  Check(rejoined, "restore: new guest connection joins same room");
  Check(battle.guest->Self() == kGuestPlayer && battle.guest->JoinAccepted(),
        "restore: new guest bound to seat 2");
  const RoomState rejoinedRoom = battle.guest->CurrentRoom().has_value()
                                     ? *battle.guest->CurrentRoom()
                                     : RoomState{};
  Check(rejoinedRoom.phase == RoomPhase::Lobby &&
            rejoinedRoom.players.size() == 2 && rejoinedRoom.players[0].ready &&
            !rejoinedRoom.players[1].ready &&
            rejoinedRoom.battle == std::nullopt,
        "restore: rejoined room shows host ready guest not ready");
  Check(!battle.guest->ActiveBattle().has_value() &&
            !battle.guest->LatestSnapshot().has_value(),
        "restore: new guest has no battle before ready");

  Check(battle.guest->SendReady(true), "restore: new guest ready sent");
  const bool relaunched =
      PumpUntil([&]() { battle.Poll(); },
                [&]() {
                  return battle.guest->ActiveBattle().has_value() &&
                         battle.guest->LatestSnapshot().has_value() &&
                         battle.Host().BattleRunning();
                });
  Check(relaunched, "restore: fresh battle auto-launches when both ready");
  Check(restoreCalls == 1 && battle.Core().StartCount() == 2 &&
            battle.Core().AbortCount() == 1,
        "restore: core started fresh battle once and aborted old battle once");
  Check(battle.Host().BattleRunning() &&
            battle.Host().ActiveBattle().has_value() &&
            *battle.Host().ActiveBattle() == kRestoredBattle &&
            !battle.Host().PendingRestoredBattle().has_value(),
        "restore: host active battle is fresh id");
  Check(battle.Host().CurrentRoom().phase == RoomPhase::InBattle &&
            battle.Host().CurrentRoom().battle.has_value() &&
            *battle.Host().CurrentRoom().battle == kRestoredBattle,
        "restore: host room InBattle with fresh id");
  Check(battle.guest->ActiveBattle().has_value() &&
            *battle.guest->ActiveBattle() == kRestoredBattle &&
            battle.guest->CurrentSetup().has_value() &&
            battle.guest->CurrentSetup()->battle == kRestoredBattle,
        "restore: guest sees fresh battle id");
  const BattleSnapshot freshSnapshot = *battle.guest->LatestSnapshot();
  Check(freshSnapshot.stamp.battle == kRestoredBattle &&
            freshSnapshot.stamp.version == 1 &&
            freshSnapshot.stamp.round == 1 && freshSnapshot.lastEvent == 11 &&
            freshSnapshot.privatePiles &&
            freshSnapshot.privatePiles->owner == kGuestPlayer &&
            battle.guest->CurrentSetup()->seed == 0 &&
            battle.guest->CurrentSetup()->players[0].permanentDeck.empty() &&
            !freshSnapshot.pendingChoice.has_value() &&
            freshSnapshot.enemies[0].combatant.hp == 30,
        "restore: fresh battle snapshot starts clean");
  const int freshApplied = battle.Core().AppliedCount();
  const UpdateSummary newHostLaunch =
      Summarize(battle.Host().PollLocalUpdates());
  const UpdateSummary newGuestLaunch = Summarize(battle.guest->PollUpdates());
  Check(newHostLaunch.frames.size() == 1 && newHostLaunch.results.empty() &&
            newHostLaunch.frames[0].frame->snapshot.stamp.battle ==
                kRestoredBattle,
        "restore: host receives fresh launch frame");
  Check(newGuestLaunch.frames.size() == 1 && newGuestLaunch.results.empty() &&
            EventSequences(newGuestLaunch.frames[0].frame->events) ==
                std::vector<EventSequence>({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}),
        "restore: guest receives fresh launch events from sequence 1");

  // 旧战斗命令不能作用于新战斗。
  const PlayerView* freshGuestView = FindPlayer(freshSnapshot, kGuestPlayer);
  const CardView* freshGuestCost1 =
      freshGuestView == nullptr ? nullptr : FindCardByCost(*freshGuestView, 1);
  const BattleViewStamp oldBattleStamp{kBattle, 1, 2};
  const CommandId oldCommand = battle.guest->Submit(
      oldBattleStamp, PlayCardCommand{freshGuestCost1->id, {enemyId}});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->HasPendingUpdates(); }),
        "restore: old-battle command answered");
  const UpdateSummary oldSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* oldReceipt = FindResult(oldSummary.results, oldCommand);
  Check(oldReceipt != nullptr && oldReceipt->state == CommandState::Rejected &&
            oldReceipt->error == CommandError::WrongBattle &&
            oldReceipt->version == 1 && oldReceipt->nextExpectedSequence == 0,
        "restore: old-battle command rejected WrongBattle");
  Check(
      oldSummary.frames.empty() && battle.guest->NextClientSequence() == 1,
      "restore: old-battle command produces no frame and rolls back sequence");
  Check(battle.Core().AppliedCount() == freshApplied &&
            SameSnapshot(*battle.guest->LatestSnapshot(), freshSnapshot),
        "restore: fresh battle state untouched by old-battle command");

  const CommandId oldChoice = battle.guest->Submit(
      oldBattleStamp, ChooseTargetCommand{ChoiceRequestId{1}, {enemyId}});
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->HasPendingUpdates(); }),
        "restore: old-battle choice answered");
  const UpdateSummary oldChoiceSummary = Summarize(battle.guest->PollUpdates());
  const CommandResult* oldChoiceReceipt =
      FindResult(oldChoiceSummary.results, oldChoice);
  Check(oldChoiceReceipt != nullptr &&
            oldChoiceReceipt->state == CommandState::Rejected &&
            oldChoiceReceipt->error == CommandError::WrongBattle,
        "restore: old-battle choice rejected WrongBattle");
  Check(oldChoiceSummary.frames.empty() &&
            battle.guest->NextClientSequence() == 1 &&
            battle.Core().AppliedCount() == freshApplied,
        "restore: old-battle choice has no effect");

  // 旧选择令牌即使附带新战斗标记也无法作用于新战斗。
  const CommandId staleToken = battle.Host().SubmitLocal(
      StampOf(freshSnapshot),
      ChooseTargetCommand{ChoiceRequestId{1}, {enemyId}});
  const UpdateSummary staleTokenSummary =
      Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* staleTokenReceipt =
      FindResult(staleTokenSummary.results, staleToken);
  Check(staleTokenReceipt != nullptr &&
            staleTokenReceipt->state == CommandState::Rejected &&
            staleTokenReceipt->error == CommandError::InvalidChoice,
        "restore: old choice token rejected on fresh battle");
  Check(staleTokenReceipt != nullptr && staleTokenReceipt->order.has_value() &&
            *staleTokenReceipt->order == 1 &&
            staleTokenReceipt->nextExpectedSequence == 2 &&
            staleTokenReceipt->version == 1 &&
            !staleTokenReceipt->pendingChoice.has_value(),
        "restore: stale token consumes host order and sequence");
  Check(staleTokenSummary.frames.empty() &&
            SameSnapshot(battle.Core().Snapshot(), freshSnapshot),
        "restore: fresh battle unchanged after stale token");

  // 新战斗正常受理双端命令。
  const CommandId freshGuestCommand = battle.guest->Submit(
      StampOf(freshSnapshot), PlayCardCommand{freshGuestCost1->id, {enemyId}});
  Check(freshGuestCommand == CommandId{3},
        "restore: new guest command id sequence continues");
  Check(battle.guest->NextClientSequence() == 2,
        "restore: guest sequence 1 consumed on fresh battle");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() {
                    return battle.guest->Sync().AppliedVersion() >= 2 &&
                           battle.guest->HasPendingUpdates();
                  }),
        "restore: fresh battle advances to version 2");
  const UpdateSummary freshGuestSummary =
      Summarize(battle.guest->PollUpdates());
  const CommandResult* freshGuestReceipt =
      FindResult(freshGuestSummary.results, freshGuestCommand);
  Check(freshGuestReceipt != nullptr &&
            freshGuestReceipt->state == CommandState::Resolved &&
            freshGuestReceipt->order.has_value() &&
            *freshGuestReceipt->order == 2 &&
            freshGuestReceipt->nextExpectedSequence == 2 &&
            freshGuestReceipt->version == 2,
        "restore: fresh battle accepts guest command with order 2");
  Check(
      freshGuestSummary.frames.size() == 1 &&
          freshGuestSummary.frames[0].frame->snapshot.stamp.battle ==
              kRestoredBattle &&
          freshGuestSummary.frames[0].frame->snapshot.enemies[0].combatant.hp ==
              25 &&
          freshGuestSummary.frames[0].frame->snapshot.lastEvent == 14,
      "restore: guest frame belongs to fresh battle with damage 5");
  const BattleSnapshot freshVersion2 = *battle.guest->LatestSnapshot();
  const CardView* freshHostCost1 =
      FindCardByCost(*FindPlayer(freshVersion2, kHostPlayer), 1);
  const CommandId freshHostCommand = battle.Host().SubmitLocal(
      StampOf(freshVersion2), PlayCardCommand{freshHostCost1->id, {enemyId}});
  const UpdateSummary freshHostSummary =
      Summarize(battle.Host().PollLocalUpdates());
  const CommandResult* freshHostReceipt =
      FindResult(freshHostSummary.results, freshHostCommand);
  Check(freshHostReceipt != nullptr &&
            freshHostReceipt->state == CommandState::Resolved &&
            freshHostReceipt->order.has_value() &&
            *freshHostReceipt->order == 3 &&
            freshHostReceipt->nextExpectedSequence == 3 &&
            freshHostReceipt->version == 3,
        "restore: fresh battle accepts host command with order 3");
  Check(PumpUntil([&]() { battle.Poll(); },
                  [&]() { return battle.guest->Sync().AppliedVersion() >= 3; }),
        "restore: guest reaches fresh battle version 3");
  battle.guest->PollUpdates();
  const BattleSnapshot freshFinal = *battle.guest->LatestSnapshot();
  Check(freshFinal.stamp.battle == kRestoredBattle &&
            freshFinal.stamp.version == 3 &&
            freshFinal.enemies[0].combatant.hp == 20 &&
            SameSnapshot(freshFinal, battle.Core().Snapshot()),
        "restore: both sides consistent on fresh battle version 3");
}

/***************************************************************************
  函数名称：TestStartFailureKeepsLobby
  功    能：验证开始失败保留大厅的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 host.Port、client.Start、Check。
 ***************************************************************************/
void TestStartFailureKeepsLobby() {
  TestHost host;
  TestClient client(host.Port());
  client.Start();
  Check(PumpUntil(
            [&]() {
              host->Poll();
              client.Poll();
            },
            [&]() {
              return client.CurrentRoom().has_value() && host->GuestJoined();
            }),
        "startfail: guest joined");
  host->SetLocalReady(true);
  Check(client.SendReady(true), "startfail: guest ready sent");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              client.Poll();
            },
            [&]() {
              const RoomState state = host->CurrentRoom();
              return state.players.size() == 2 && state.players[0].ready &&
                     state.players[1].ready;
            }),
        "startfail: both ready");

  BattleSetup invalid = MakeSetup(kBattle);
  invalid.players.clear();
  Check(
      !host->StartBattleLocal(invalid, MakeCheckpoint(), MakeRestoreFactory()),
      "startfail: core rejects invalid setup");
  Check(!host->BattleRunning() && !host->ActiveBattle().has_value(),
        "startfail: host not running battle");
  Check(host->CurrentRoom().phase == RoomPhase::Lobby &&
            host->CurrentRoom().players.size() == 2 &&
            !host->CurrentRoom().players[0].ready &&
            !host->CurrentRoom().players[1].ready,
        "startfail: room returns to Lobby with ready cleared");
  Check(host.Core().StartCount() == 0, "startfail: failed start not counted");
  Check(PumpUntil(
            [&]() {
              host->Poll();
              client.Poll();
            },
            [&]() {
              return client.CurrentRoom().has_value() &&
                     client.CurrentRoom()->phase == RoomPhase::Lobby &&
                     !client.CurrentRoom()->players[0].ready;
            }),
        "startfail: guest sees room back in Lobby");
  Check(!client.ActiveBattle().has_value() &&
            !client.CurrentSetup().has_value() &&
            !client.LatestSnapshot().has_value(),
        "startfail: guest never sees phantom battle start");
  Check(!host->LastError().empty(), "startfail: host records last error");
}

/***************************************************************************
  函数名称：TestScriptedHostGapFill
  功    能：验证预设房主缺口填充的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、server.Port、client.Start。
 ***************************************************************************/
void TestScriptedHostGapFill() {
  ScriptServer server;
  Check(server.Port() != 0, "syncwire: scripted server listening");
  TestClient client(server.Port());
  client.Start();
  const bool accepted = PumpUntil(
      [&]() {
        server.Poll();
        client.Poll();
      },
      [&]() {
        return server.connection.has_value() &&
               server.Count<JoinRoomRequest>() == 1;
      });
  Check(accepted, "syncwire: server accepted connection and read join request");
  JoinRoomResponse join;
  join.accepted = true;
  join.reason = JoinRejectReason::None;
  join.player = kGuestPlayer;
  join.state.room = kRoom;
  join.state.phase = RoomPhase::Lobby;
  RoomPlayer hostPlayer;
  hostPlayer.player = kHostPlayer;
  hostPlayer.displayName = "Host";
  hostPlayer.isHost = true;
  RoomPlayer guestPlayer;
  guestPlayer.player = kGuestPlayer;
  guestPlayer.displayName = "Guest";
  join.state.players.push_back(hostPlayer);
  join.state.players.push_back(guestPlayer);
  Check(server.Send(Message{join}), "syncwire: join response sent");
  Check(PumpUntil(
            [&]() {
              server.Poll();
              client.Poll();
            },
            [&]() {
              return client.CurrentRoom().has_value() &&
                     client.Self() == kGuestPlayer;
            }),
        "syncwire: client accepts join");

  Check(server.Send(Message{StartBattleMessage{MakeSetup(kBattle)}}),
        "syncwire: start battle sent");
  BattleFrame firstFrame =
      ScriptFrame(kBattle, 1, 11, 1, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11});
  Check(server.Send(Message{BattleFrameMessage{firstFrame}}),
        "syncwire: first frame sent");
  Check(PumpUntil(
            [&]() {
              server.Poll();
              client.Poll();
            },
            [&]() {
              return client.Sync().AppliedVersion() == 1 &&
                     client.HasPendingUpdates();
            }),
        "syncwire: client applies first frame");
  UpdateSummary firstSummary = Summarize(client.PollUpdates());
  Check(firstSummary.frames.size() == 1 &&
            firstSummary.frames[0].frame->snapshot.stamp.version == 1 &&
            EventSequences(firstSummary.frames[0].frame->events) ==
                std::vector<EventSequence>({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}),
        "syncwire: first frame events played in full");

  // 缺口帧：缺少事件 12，只带 13、14。
  BattleFrame gapFrame = ScriptFrame(kBattle, 2, 14, 1, {13, 14});
  Check(server.Send(Message{BattleFrameMessage{gapFrame}}),
        "syncwire: gap frame sent");
  Check(PumpUntil(
            [&]() {
              server.Poll();
              client.Poll();
            },
            [&]() {
              return client.Sync().AppliedVersion() == 2 &&
                     server.Count<SnapshotRequestMessage>() == 1;
            }),
        "syncwire: client detects gap and requests snapshot");
  const SnapshotRequestMessage* request = nullptr;
  for (const Message& message : server.inbox) {
    if (const SnapshotRequestMessage* found =
            std::get_if<SnapshotRequestMessage>(&message)) {
      request = found;
    }
  }
  Check(request != nullptr && request->battle == kBattle,
        "syncwire: snapshot request names battle");
  Check(client.Sync().NeedsResync() &&
            client.Sync().SnapshotRequestOutstanding() &&
            client.Sync().LastAppliedEvent() == 14,
        "syncwire: tracker marks resync and adopts frame baseline");
  const UpdateSummary gapSummary = Summarize(client.PollUpdates());
  Check(gapSummary.frames.size() == 1 &&
            gapSummary.frames[0].frame->events.empty() &&
            gapSummary.frames[0].frame->snapshot.stamp.version == 2 &&
            gapSummary.frames[0].frame->snapshot.lastEvent == 14,
        "syncwire: gap frame updates snapshot without playing events");

  // 服务端返回完整快照：客户端用 lastEvent 重建基准。
  SnapshotResponseMessage snapshotResponse;
  snapshotResponse.snapshot = ScriptSnapshot(kBattle, 5, 20, 2);
  snapshotResponse.snapshot.privatePiles =
      PrivatePileView{kGuestPlayer, {{CardDefinitionId{4}, true, 2}}, {}, {}};
  Check(server.Send(Message{snapshotResponse}),
        "syncwire: snapshot response sent");
  Check(PumpUntil(
            [&]() {
              server.Poll();
              client.Poll();
            },
            [&]() {
              return client.Sync().AppliedVersion() == 5 &&
                     client.HasPendingUpdates();
            }),
        "syncwire: client applies snapshot response");
  Check(client.Sync().LastAppliedEvent() == 20 &&
            !client.Sync().NeedsResync() &&
            !client.Sync().SnapshotRequestOutstanding(),
        "syncwire: snapshot rebuilds baseline and clears resync");
  const UpdateSummary snapshotSummary = Summarize(client.PollUpdates());
  Check(
      snapshotSummary.frames.size() == 1 &&
          snapshotSummary.frames[0].frame->events.empty() &&
          snapshotSummary.frames[0].frame->snapshot.lastEvent == 20 &&
          snapshotSummary.frames[0].frame->snapshot.stamp.round == 2 &&
          client.LatestSnapshot()->privatePiles &&
          client.LatestSnapshot()->privatePiles->draw.size() == 1 &&
          client.LatestSnapshot()->privatePiles->draw[0].definition ==
              CardDefinitionId{4},
      "syncwire: snapshot recovery also restores the authenticated seat's pile faces");

  // 新基准之后的事件继续推进。
  BattleFrame nextFrame = ScriptFrame(kBattle, 6, 22, 2, {21, 22});
  nextFrame.snapshot.privatePiles =
      PrivatePileView{kGuestPlayer, {}, {{CardDefinitionId{4}, true, 2}}, {}};
  Check(server.Send(Message{BattleFrameMessage{nextFrame}}),
        "syncwire: post-snapshot frame sent");
  Check(PumpUntil(
            [&]() {
              server.Poll();
              client.Poll();
            },
            [&]() {
              return client.Sync().AppliedVersion() == 6 &&
                     client.HasPendingUpdates();
            }),
        "syncwire: post-snapshot frame applied");
  const UpdateSummary nextSummary = Summarize(client.PollUpdates());
  Check(nextSummary.frames.size() == 1 &&
            EventSequences(nextSummary.frames[0].frame->events) ==
                std::vector<EventSequence>({21, 22}) &&
            client.Sync().LastAppliedEvent() == 22 &&
            !client.Sync().NeedsResync(),
        "syncwire: events continue from rebuilt baseline");
  Check(server.Count<SnapshotRequestMessage>() == 1,
        "syncwire: no extra snapshot requests for clean frames");

  // 旧版本帧被忽略，不产生更新。
  BattleFrame staleFrame = ScriptFrame(kBattle, 4, 18, 1, {19, 20});
  staleFrame.snapshot.privatePiles =
      PrivatePileView{kGuestPlayer, {{CardDefinitionId{99}, false, 1}}, {}, {}};
  Check(server.Send(Message{BattleFrameMessage{staleFrame}}),
        "syncwire: stale frame sent");
  auto wrongOwner = ScriptSnapshot(kBattle, 7, 25, 2);
  wrongOwner.privatePiles =
      PrivatePileView{kHostPlayer, {{CardDefinitionId{99}, false, 1}}, {}, {}};
  Check(server.Send(Message{SnapshotResponseMessage{wrongOwner}}),
        "syncwire: wrong-seat snapshot sent");
  Check(server.Send(Message{PingMessage{55}}),
        "syncwire: ping sent after stale frame");
  Check(PumpUntil(
            [&]() {
              server.Poll();
              client.Poll();
            },
            [&]() { return server.Count<PongMessage>() == 1; }),
        "syncwire: client answers ping");
  Check(
      client.Sync().AppliedVersion() == 6 &&
          client.Sync().LastAppliedEvent() == 22 &&
          client.LatestSnapshot()->privatePiles &&
          client.LatestSnapshot()->privatePiles->draw.empty() &&
          client.LatestSnapshot()->privatePiles->discard.size() == 1,
      "syncwire: stale and wrong-seat pile data cannot overwrite the current snapshot");
  Check(!client.HasPendingUpdates(),
        "syncwire: stale frame produces no update");
}

/***************************************************************************
  函数名称：TestScriptedBattleMapLifetime
  功    能：验证预设战斗地图生命周期的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 server.Port、client.Start、Check。
 ***************************************************************************/
void TestScriptedBattleMapLifetime() {
  ScriptServer server;
  TestClient client(server.Port());
  client.Start();
  auto poll = [&]() {
    server.Poll();
    client.Poll();
  };
  Check(PumpUntil(poll, [&]() { return server.Count<JoinRoomRequest>() == 1; }),
        "battlemap: client connected");

  const BattleMapView map{1, 0, {{1, 1, RoomType::Monster, true, {}}}};
  Check(!client.CurrentBattleMap(), "battlemap: none before battle start");
  server.Send(Message{StartBattleMessage{MakeSetup(kBattle), map}});
  Check(PumpUntil(poll,
                  [&]() { return client.CurrentBattleMap().has_value(); }) &&
            client.CurrentSetup()->battle == kBattle &&
            client.CurrentBattleMap()->stage == 1,
        "battlemap: stored with its battle setup");

  // 新开战时不继承上一场的可选地图。
  server.Send(Message{StartBattleMessage{MakeSetup(kRestoredBattle)}});
  Check(PumpUntil(poll,
                  [&]() { return client.ActiveBattle() == kRestoredBattle; }) &&
            !client.CurrentBattleMap(),
        "battlemap: start without map clears previous map");

  server.Send(Message{StartBattleMessage{MakeSetup(kBattle), map}});
  Check(
      PumpUntil(poll, [&]() { return client.CurrentBattleMap().has_value(); }),
      "battlemap: stored again");
  server.Send(
      Message{BattleStoppedMessage{kBattle, BattleStopReason::RoomAborted}});
  Check(PumpUntil(poll, [&]() { return !client.ActiveBattle(); }) &&
            !client.CurrentSetup() && !client.CurrentBattleMap(),
        "battlemap: stop clears setup and map");

  server.Send(Message{StartBattleMessage{MakeSetup(kRestoredBattle), map}});
  Check(
      PumpUntil(poll, [&]() { return client.CurrentBattleMap().has_value(); }),
      "battlemap: stored after restart");
  server.connection->Close();
  Check(PumpUntil([&]() { client.Poll(); },
                  [&]() { return !client.Connected(); }) &&
            !client.CurrentBattleMap(),
        "battlemap: closed connection clears map");
}

}  // namespace

/***************************************************************************
  函数名称：RunSessionIntegrationTests
  功    能：执行会话集成测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 TestConnectionRefused、TestRoomLifecycleAndStart、TestLegalAndIllegalCommands。
 ***************************************************************************/
bool RunSessionIntegrationTests() {
  TestConnectionRefused();
  TestRoomLifecycleAndStart();
  TestLegalAndIllegalCommands();
  TestRawPeerEnforcement();
  TestRawJoinRejections();
  TestCrossSubmission();
  TestEndTurnCancelRaceHostFirst();
  TestEndTurnCancelRaceGuestFirst();
  TestPendingChoice();
  TestClientResendDuplicate();
  TestTerminalVictory();
  TestDisconnectDuringChoiceAndRestore();
  TestStartFailureKeepsLobby();
  TestScriptedHostGapFill();
  TestScriptedBattleMapLifetime();
  return FinishSuite("SessionIntegration");
}

}  // namespace cts::test
