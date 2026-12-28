/***************************************************************************
  文件名称：OnlineLobbyTests.cpp
  功    能：验证联机大厅相关的行为和边界条件。
  调用关系：独立CTest目标cts_online_lobby_tests；仅本机回环真实TCP/UDP。
  说    明：使用临时UDP发现端口，避免与本机其他测试或真实房间冲突。
 ***************************************************************************/
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/EnemyReactions.h"
#include "Common/BattleFacadeAdapter.h"
#include "Content/AdventureRun.h"
#include "Content/CardCatalog.h"
#include "Content/CardRewards.h"
#include "Content/Monsters.h"
#include "Content/Relics/AncientRelics.h"
#include "Core/Contracts/StatusIds.h"
#include "Integration/OnlineBattleView.h"
#include "Model/PlayerState.h"
#include "Network/BattleCoreAdapter.h"
#include "Network/HostAdventure.h"
#include "Network/OnlineAdventure.h"
#include "Network/OnlineLobby.h"
#include "Network/ProtocolConversions.h"
#include "Records/Replay.h"

namespace {
namespace network = cts::network;
namespace protocol = cts::protocol;

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：OnlineTestDirectory
  功    能：保存联机测试目录相关的路径。
  说    明：包含 path 字段。
 ***************************************************************************/
struct OnlineTestDirectory {
  std::filesystem::path path;
  /***************************************************************************
    函数名称：OnlineTestDirectory
    功    能：初始化 OnlineTestDirectory 对象。
    输入参数：无。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  OnlineTestDirectory() {
    std::random_device random;
    const auto root = std::filesystem::temp_directory_path();
    for (int i = 0; i < 8; ++i) {
      auto candidate = root / ("cts-lobby-test-" + std::to_string(random()) +
                               "-" + std::to_string(random()));
      if (std::filesystem::create_directory(candidate)) {
        path = std::move(candidate);
        return;
      }
    }
    throw std::runtime_error(
        "Could not reserve an isolated TCP lobby test directory");
  }
  /***************************************************************************
    函数名称：~OnlineTestDirectory
    功    能：结束 OnlineTestDirectory 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineTestDirectory 提供，使用当前实例的状态。
   ***************************************************************************/
  ~OnlineTestDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

/***************************************************************************
  类型名称：TestLobby
  功    能：保存测试大厅相关的存档目录。
  说    明：继承 network::OnlineLobby。
 ***************************************************************************/
class TestLobby final : public network::OnlineLobby {
 public:
  /***************************************************************************
    函数名称：TestLobby
    功    能：验证大厅的处理结果。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 SetMultiplayerSaveDirectory、save_directory_.path.u8string。
   ***************************************************************************/
  TestLobby() { SetMultiplayerSaveDirectory(save_directory_.path.u8string()); }

 private:
  OnlineTestDirectory save_directory_;
};

/***************************************************************************
  函数名称：Pump
  功    能：推进测试连接的消息收发。
  输入参数：host：房主；guest：访客；done：是否已经完成；refresh：是否刷新，默认为 false。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
template <typename Predicate>
void Pump(network::OnlineLobby& host, network::OnlineLobby& guest,
          Predicate done, bool refresh = false) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(5);
  int tick = 0;
  do {
    host.Poll();
    guest.Poll();
    if (refresh && tick % 5 == 0) guest.RefreshRooms();
    if (done()) return;
    ++tick;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } while (std::chrono::steady_clock::now() < deadline);
  throw std::runtime_error("Timed out waiting for lobby state: host=" +
                           host.LastError() + " guest=" + guest.LastError());
}

/***************************************************************************
  函数名称：HostConfig
  功    能：取得房主配置。
  输入参数：无。
  返 回 值：网络房间发现配置。
  说    明：供联机大厅相关用例使用。
 ***************************************************************************/
network::RoomDiscoveryConfig HostConfig() {
  network::RoomDiscoveryConfig config;
  config.discoveryPort = 0;
  config.queryInterval = std::chrono::milliseconds(50);
  config.refreshMinInterval = std::chrono::milliseconds(10);
  config.roomTtl = std::chrono::milliseconds(4000);
  config.queryLifetime = std::chrono::milliseconds(10000);
  return config;
}

/***************************************************************************
  函数名称：GuestConfig
  功    能：取得访客配置。
  输入参数：discoveryPort：发现端口。
  返 回 值：网络房间发现配置。
  说    明：供联机大厅相关用例使用。
 ***************************************************************************/
network::RoomDiscoveryConfig GuestConfig(std::uint16_t discoveryPort) {
  network::RoomDiscoveryConfig config;
  config.discoveryPort = discoveryPort;
  config.queryTargets = {"127.0.0.1"};
  config.queryInterval = std::chrono::milliseconds(50);
  config.refreshMinInterval = std::chrono::milliseconds(10);
  config.roomTtl = std::chrono::milliseconds(4000);
  config.queryLifetime = std::chrono::milliseconds(10000);
  return config;
}

// 注入只读战斗帧，不替换正式渲染或数值计算；预览不允许提交命令。
/***************************************************************************
  类型名称：PreviewClient
  功    能：保存预览客户端相关的快照、攻击、技能。
  说    明：继承 cocosthespire::IBattleViewClient，
            实现 submit、latestSnapshot、pollUpdates。
 ***************************************************************************/
class PreviewClient final : public cocosthespire::IBattleViewClient {
 public:
  cts::battle::BattleSnapshot snapshot{};
  cocosthespire::CardData attack{};
  cocosthespire::CardData skill{};
  int submissions = 0;

  /***************************************************************************
    函数名称：submit
    功    能：计算命令编号中的提交。
    输入参数：未命名参数：战斗标记；未命名参数：战斗命令。
    返 回 值：标识本次请求的命令编号。
    说    明：覆写基类的 submit 接口。
   ***************************************************************************/
  cts::battle::CommandId submit(cts::battle::BattleViewStamp,
                                cts::battle::BattleCommand) override {
    ++submissions;
    return {};
  }
  /***************************************************************************
    函数名称：latestSnapshot
    功    能：计算可选战斗快照中的最新快照。
    输入参数：无。
    返 回 值：战斗快照，通过 optional 表示结果是否存在。
    说    明：以 snapshot 为依据。
   ***************************************************************************/
  std::optional<cts::battle::BattleSnapshot> latestSnapshot() const override {
    return snapshot;
  }
  /***************************************************************************
    函数名称：pollUpdates
    功    能：计算战斗更新列表中的轮询更新。
    输入参数：无。
    返 回 值：战斗更新列表。
    说    明：覆写基类的 pollUpdates 接口。
   ***************************************************************************/
  std::vector<cts::battle::BattleUpdate> pollUpdates() override { return {}; }
  /***************************************************************************
    函数名称：FindCard
    功    能：计算cocosthespire牌数据中的查找牌。
    输入参数：id：卡牌定义编号。
    返 回 值：供界面显示的卡牌数据指针。
    说    明：覆写基类的 FindCard 接口。
   ***************************************************************************/
  const cocosthespire::CardData* FindCard(
      cts::battle::CardDefinitionId id) const override {
    return id == cts::battle::CardDefinitionId{1} ? &attack : &skill;
  }
  /***************************************************************************
    函数名称：EnemyName
    功    能：取得敌人名称。
    输入参数：未命名参数：实体编号。
    返 回 值：敌人名称对应的文本。
    说    明：覆写基类的 EnemyName 接口。
   ***************************************************************************/
  std::string EnemyName(cts::battle::EntityId) const override { return "敌人"; }
};

/***************************************************************************
  函数名称：CheckAimedDamagePreview
  功    能：验证瞄准伤害预览的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、facade.GetState、facade.PreviewAttackDamage。
 ***************************************************************************/
void CheckAimedDamagePreview() {
  using namespace cts::battle;
  using namespace cocosthespire;
  auto client = std::make_unique<PreviewClient>();
  auto* source = client.get();
  source->attack.name = "打击";
  source->attack.damage = 6;
  source->attack.target = TargetType::kSingleEnemy;
  source->skill.type = CardType::kSkill;
  source->skill.target = TargetType::kSingleEnemy;
  source->skill.damage = 3;
  auto& snapshot = source->snapshot;
  snapshot.phase = BattlePhase::PlayerAction;
  snapshot.players.push_back(
      {PlayerId{1},
       {EntityId{1}, 50, 50, 0, {{kFocusStatus, 3, std::nullopt}}},
       3,
       false,
       {{CardInstanceId{31}, CardDefinitionId{1}, false, 1},
        {CardInstanceId{32}, CardDefinitionId{2}, false, 1}},
       {}});
  snapshot.enemies.push_back({{EntityId{10}, 20, 20, 0, {}}, std::nullopt});
  snapshot.enemies.push_back(
      {{EntityId{11}, 20, 20, 0, {{kRendStatus, 1, std::nullopt}}},
       std::nullopt});
  snapshot.enemies.push_back(
      {{EntityId{12}, 0, 20, 0, {{kRendStatus, 2, std::nullopt}}},
       std::nullopt});

  BattleFacadeAdapter facade(std::move(client));
  Require(facade.GetState().hand[0].damage == 9 &&
              facade.PreviewAttackDamage(31, 11) == 12 &&
              facade.PreviewAttackDamage(31, 10) == 9,
          "Focus/Rend preview must follow the aimed enemy");
  Require(
      !facade.PreviewAttackDamage(31, -1) &&
          !facade.PreviewAttackDamage(31, 12) &&
          !facade.PreviewAttackDamage(31, 99) &&
          !facade.PreviewAttackDamage(99, 11) &&
          !facade.PreviewAttackDamage(32, 11),
      "Only a valid single-target attack against a living enemy can preview");
  snapshot.enemies[1].combatant.statuses.push_back(
      {kVulnerableStatus, 1, std::nullopt});
  Require(
      facade.PreviewAttackDamage(31, 11) == 18 &&
          facade.GetState().hand[0].damage == 9 && source->submissions == 0,
      "Preview must use the latest frame without changing the idle card or submitting");
  source->attack.damage = 9;
  source->attack.focus_multiplier = 3;
  Require(
      facade.PreviewAttackDamage(31, 10) == 18 &&
          facade.PreviewAttackDamage(31, 11) == 40,
      "Crescent Slash must multiply only the Focus portion, then apply Rend and Vulnerable");
  source->attack.target = TargetType::kAllEnemies;
  Require(!facade.PreviewAttackDamage(31, 11),
          "Group attacks must not preview one enemy as their whole damage");
  for (bool upgraded : {false, true}) {
    const auto definition =
        cts::content::CardId(cts::content::CardPool::Ronin, 203);
    source->attack =
        ToCardData(*cts::content::FindCardInfo(definition), upgraded);
    const int base = upgraded ? 8 : 6;
    Require(
        source->attack.leftmost_damage && source->attack.damage == base &&
            source->attack.description.find(std::to_string(base) + "点伤害") !=
                std::string::npos,
        "Public card data and damage-text anchor must match the real leftmost effect");
    auto& hand = snapshot.players[0].hand;
    hand = {{CardInstanceId{31}, CardDefinitionId{1}, upgraded, 1},
            {CardInstanceId{33}, CardDefinitionId{1}, upgraded, 1}};
    Require(
        facade.GetState().hand.front().base_damage == base &&
            facade.GetState().hand.front().damage == base * 3 + 3 &&
            facade.GetState().hand.back().damage == base + 3 &&
            facade.PreviewAttackDamage(31, 11) == (base * 3 + 6) * 3 / 2,
        "Only the leftmost instance triples its base before Focus and target modifiers");
    std::swap(hand[0], hand[1]);
    Require(
        facade.PreviewAttackDamage(31, 11) == (base + 6) * 3 / 2 &&
            facade.PreviewAttackDamage(33, 10) == base * 3 + 3,
        "Reordering must transfer the leftmost preview to the actual front instance");
  }
  snapshot.players[0].combatant.statuses.push_back(
      {kAttackDexterityViewStatus, 3, std::nullopt});
  source->skill = ToCardData(*cts::content::FindCardInfo(cts::content::CardId(
                                 cts::content::CardPool::Ironclad, 2)),
                             false);
  Require(source->skill.block == 5 &&
              source->skill.description.find("5点格挡") != std::string::npos,
          "Real reduced card text must retain its dynamic block anchor");
  source->attack.block = 6;
  snapshot.players[0].hand.push_back(
      {CardInstanceId{32}, CardDefinitionId{2}, false, 1});
  Require(
      facade.GetState().hand.back().block == 8 &&
          facade.GetState().hand.front().block == 6,
      "Breathing raises Skill block only, disappearing before an Attack's block effect");
  snapshot.enemies[0].intent = EnemyIntent{};
  snapshot.enemies[0].intent->moveId = 701;
  snapshot.enemies[0].combatant.statuses.push_back(
      {kDragonGreedViewStatus, 1, std::nullopt});
  Require(facade.GetState().enemies.front().intent.follow_up ==
              "回合结束：力量 +6 · 格挡 +6",
          "Dragon forecast must reflect the actual hand and energy");
  snapshot.players[0].energy = 1;
  snapshot.players[0].hand.pop_back();
  Require(
      facade.GetState().enemies.front().intent.follow_up ==
          "回合结束：力量 +2 · 格挡 +4",
      "Dragon forecast must refresh from the same published frame as player resources");
  source->attack = {};
  source->attack.damage = 6;
  source->attack.target = TargetType::kSingleEnemy;
  snapshot.players[0].combatant.statuses = {{kFocusStatus, 2, std::nullopt}};
  snapshot.players[0].hand = {
      {CardInstanceId{31}, CardDefinitionId{1}, false, 1}};
  snapshot.enemies = {{{EntityId{11},
                        200,
                        210,
                        60,
                        {{kWeakStatus, 2, 2},
                         {kVulnerableStatus, 4, 4},
                         {kRendStatus, 3, std::nullopt},
                         {kShatterStatus, 1, std::nullopt},
                         {kPoisonStatus, 5, std::nullopt},
                         {kStrengthStatus, 3, std::nullopt}}},
                       EnemyIntent{}}};
  auto& giant = snapshot.enemies.front();
  giant.intent->moveId = 301;
  giant.intent->targets = {EntityId{1}};
  giant.intent->previews = {
      {cts::battle::IntentKind::Attack, 16, 1, std::nullopt},
      {cts::battle::IntentKind::Special, 0, 1, kSleepingStatus}};
  Require(
      facade.GetState().enemies.front().intent.text.find(
          "入睡：暂时压制减益") != std::string::npos,
      "Giant's opening intent must announce suppression, not a cleanse or immunity");

  giant.intent->moveId = 302;
  giant.intent->previews.clear();
  auto& statuses = giant.combatant.statuses;
  statuses.push_back({kSleepingStatus, 1, std::nullopt});
  const auto hasBadge = [&](StatusType type, int amount, bool suppressed) {
    const auto& badges = facade.GetState().enemies.front().statuses;
    return std::any_of(badges.begin(), badges.end(), [&](const auto& badge) {
      return badge.type == type && badge.amount == amount &&
             badge.suppressed == suppressed;
    });
  };
  Require(
      facade.PreviewAttackDamage(31, 11) == 8 &&
          facade.GetState().hand[0].damage == 8 &&
          hasBadge(StatusType::kVulnerable, 4, true) &&
          hasBadge(StatusType::kRend, 3, true) &&
          hasBadge(StatusType::kShatter, 1, true) &&
          hasBadge(StatusType::kPoison, 5, true) &&
          hasBadge(StatusType::kStrength, 3, false),
      "Sleeping Giant must retain visible debuff stacks while excluding them from attack previews");
  statuses.pop_back();
  giant.intent->moveId = 303;
  Require(
      facade.PreviewAttackDamage(31, 11) == 22 &&
          facade.GetState().hand[0].damage == 22 &&
          hasBadge(StatusType::kVulnerable, 4, false) &&
          hasBadge(StatusType::kRend, 3, false) &&
          hasBadge(StatusType::kShatter, 1, false) &&
          hasBadge(StatusType::kPoison, 5, false) && source->submissions == 0,
      "Both damage displays and the badges must reactivate the remaining debuffs as soon as Giant wakes");
  std::cout
      << "[PASS] Aimed damage, positional and Breathing previews, Dragon forecast and Giant sleep"
      << std::endl;
}

/***************************************************************************
  函数名称：CheckDiscoveryJoinAndReady
  功    能：验证发现加入与准备状态的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、host.StartHost、HostConfig。
 ***************************************************************************/
void CheckDiscoveryJoinAndReady() {
  TestLobby host;
  Require(host.StartHost("测试房间", "房主", nullptr, protocol::RoomId{8888},
                         HostConfig()),
          "Host failed to start");
  Require(host.Hosting() && host.HostRoomId() == protocol::RoomId{8888} &&
              host.HostTcpPort() != 0 && host.HostDiscoveryPort() != 0,
          "Host ports or room identity invalid");
  TestLobby guest;
  Require(guest.StartDiscovery("访客", GuestConfig(host.HostDiscoveryPort())),
          "Guest discovery failed to start");
  Pump(host, guest, [&] { return !guest.Rooms().empty(); }, true);
  const auto rooms = guest.Rooms();
  Require(rooms.size() == 1 && rooms[0].room == protocol::RoomId{8888} &&
              rooms[0].roomName == "测试房间" && rooms[0].hostName == "房主" &&
              rooms[0].hostAddress == "127.0.0.1" &&
              rooms[0].tcpPort == host.HostTcpPort() &&
              rooms[0].playerCount == 1 && rooms[0].joinable,
          "Discovered room fields invalid");
  Require(guest.JoinRoom(rooms[0]), "Click join failed");
  Pump(host, guest,
       [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.HostRoomState().players.size() == 2,
          "Host did not register guest");
  Require(host.ReadyHost(true) && guest.ReadyGuest(true),
          "Ready request failed");
  Pump(host, guest, [&] {
    return host.BothReady() && guest.GuestRoomState().has_value() &&
           guest.GuestRoomState()->players.size() == 2 &&
           guest.GuestRoomState()->players[0].ready &&
           guest.GuestRoomState()->players[1].ready;
  });
  host.StopHost();
  size_t polls = 0;
  while (guest.GuestConnected() && polls < 200) {
    guest.Poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ++polls;
  }
  guest.Poll();
  Require(!guest.GuestConnected() && !guest.GuestJoined() &&
              !guest.LastError().empty(),
          "Guest did not report host shutdown");
  std::cout
      << "[PASS] OnlineLobby: discovery, join, both ready and host shutdown\n";
}

// 验证手动输入边界及失败时输出不被部分覆盖。
/***************************************************************************
  函数名称：CheckDirectInput
  功    能：验证直接输入的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、network::ParseDirectInput。
 ***************************************************************************/
void CheckDirectInput() {
  std::string address;
  std::uint16_t port = 0;
  protocol::RoomId room = 0;
  Require(network::ParseDirectInput("192.168.0.10/65535/18446744073709551615",
                                    address, port, room) &&
              address == "192.168.0.10" && port == 65535 && room == UINT64_MAX,
          "Valid direct endpoint rejected");
  Require(
      network::ParseDirectInput("192。168．0。10/65535/18446744073709551615",
                                address, port, room) &&
          address == "192.168.0.10" && port == 65535 && room == UINT64_MAX,
      "IME punctuation should produce a canonical IPv4 address");
  for (const char* input :
       {"0.0.0.0/1/1", "255.255.255.255/1/1", "1.2.3.256/1/1", "1.2.3/1/1",
        "1.2.3.04/1/1", "1.2.3.4/0/1", "1.2.3.4/65536/1", "1.2.3.4/1/0",
        "1.2.3.4/1/1/1", "1.2.3.4/1/18446744073709551616", "1.2.3.4/1/-2"}) {
    Require(!network::ParseDirectInput(input, address, port, room) &&
                address == "192.168.0.10" && port == 65535 &&
                room == UINT64_MAX,
            "Invalid direct endpoint accepted or output modified");
  }
}

// 模拟另一个应用占用发现端口，确认手动直连和关闭监听仍然有效。
/***************************************************************************
  函数名称：CheckDirectOnlyHost
  功    能：验证直接仅房主的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 HostConfig、network::UdpSocket::Bind、Require。
 ***************************************************************************/
void CheckDirectOnlyHost() {
  TestLobby host;
  TestLobby guest;
  auto config = HostConfig();
  std::string error;
  auto occupied =
      network::UdpSocket::Bind(config.bindAddress, 0, false, &error);
  Require(occupied.IsValid(), "Could not reserve the UDP port");
  config.discoveryPort = occupied.LocalPort();
  config.allowDirectOnly = true;
  Require(host.StartHost("Direct", "Host", nullptr, 0, config) &&
              host.HostDiscoveryPort() == 0 && host.HostTcpPort() != 0,
          "TCP should remain available when discovery fails");
  const auto port = host.HostTcpPort();
  Require(guest.JoinDirect("127.0.0.1", port, host.HostRoomId()),
          "Direct-only join failed");
  Pump(host, guest,
       [&] { return guest.GuestJoined() && host.Host()->GuestJoined(); });
  guest.LeaveGuest();
  host.StopHost();
  Require(
      !network::TcpSocket::Connect("127.0.0.1", port, 1000, &error).IsValid(),
      "Stopped host still accepts TCP connections");
  Require(host.StartHost("Direct", "Host", nullptr, 0, config),
          "Host could not be recreated");
}

/***************************************************************************
  函数名称：CheckDirectJoinAndRejections
  功    能：验证直接加入与拒绝的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CheckDirectInput、CheckDirectOnlyHost、Require。
 ***************************************************************************/
void CheckDirectJoinAndRejections() {
  CheckDirectInput();
  CheckDirectOnlyHost();
  TestLobby host;
  Require(host.StartHost("直连房间", "房主二", nullptr, protocol::RoomId{9999},
                         HostConfig()),
          "Second host failed to start");
  TestLobby guest;
  Require(!guest.JoinDirect("", 0, protocol::RoomId{9999}) &&
              !guest.LastError().empty(),
          "Invalid direct target accepted");
  Require(
      guest.JoinDirect("127.0.0.1", host.HostTcpPort(), protocol::RoomId{9999}),
      "Direct join connection failed");
  Pump(host, guest,
       [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(guest.GuestRejectReason() == protocol::JoinRejectReason::None,
          "Valid direct join reported rejection");

  TestLobby wrongRoomHost;
  Require(wrongRoomHost.StartHost("空房间", "房主三", nullptr,
                                  protocol::RoomId{7777}, HostConfig()),
          "Third host failed to start");
  TestLobby wrongGuest;
  Require(wrongGuest.JoinDirect("127.0.0.1", wrongRoomHost.HostTcpPort(),
                                protocol::RoomId{1234}),
          "Wrong room request did not connect");
  Pump(wrongRoomHost, wrongGuest, [&] {
    return wrongGuest.GuestRejectReason() ==
               protocol::JoinRejectReason::RoomNotFound &&
           wrongGuest.LastError() == "房间不存在，可能已关闭";
  });
  Require(!wrongGuest.GuestJoined() && wrongGuest.GuestDisconnected(),
          "Wrong room accepted");
  wrongGuest.LeaveGuest();
  Require(wrongGuest.JoinDirect("127.0.0.1", wrongRoomHost.HostTcpPort(),
                                wrongRoomHost.HostRoomId()),
          "Retry after rejection failed");
  Pump(wrongRoomHost, wrongGuest, [&] { return wrongGuest.GuestJoined(); });
  wrongGuest.SetMultiplayerSaveDirectory(
      (wrongGuest.SaveDirectory() + "/cts_multi_guest.dat"));
  Require(!wrongGuest.SaveGuestAndQuit() && wrongGuest.GuestJoined(),
          "Failed save should keep the connected guest in the room");
  std::cout << "[PASS] OnlineLobby: direct join and room-not-found feedback\n";
}

/***************************************************************************
  函数名称：SendSetupAction
  功    能：发送入场配置行为。
  输入参数：lobby：大厅；type：要处理的类别；arg：数值参数，默认为 -1；arg2：数值参数，默认为 -1。
  返 回 值：无。
  说    明：处理过程中调用 Require、lobby.SubmitAdventureAction。
 ***************************************************************************/
void SendSetupAction(network::OnlineLobby& lobby,
                     network::OnlineAdventureActionType type, int arg = -1,
                     int arg2 = -1) {
  Require(lobby.SubmitAdventureAction({type, arg, arg2}),
          "Adventure setup action failed");
}

/***************************************************************************
  函数名称：ConfirmOnlineCharacters
  功    能：确认联机角色。
  输入参数：host：房主；guest：访客；guestFirst：是否访客首个，默认为 false。
  返 回 值：无。
  说    明：处理过程中调用 SendSetupAction、Pump、Require。
 ***************************************************************************/
void ConfirmOnlineCharacters(network::OnlineLobby& host,
                             network::OnlineLobby& guest,
                             bool guestFirst = false) {
  constexpr int hostCharacter = 1;
  constexpr int guestCharacter = 2;
  SendSetupAction(host, network::OnlineAdventureActionType::ChooseCharacter,
                  hostCharacter);
  SendSetupAction(guest, network::OnlineAdventureActionType::ChooseCharacter,
                  guestCharacter);
  Pump(host, guest, [&] {
    const auto view = host.AdventureView();
    const auto guest_view = guest.AdventureView();
    return view.players.size() == 2 &&
           view.players[0].character ==
               static_cast<std::uint32_t>(hostCharacter) &&
           view.players[1].character ==
               static_cast<std::uint32_t>(guestCharacter) &&
           guest_view.revision == view.revision &&
           guest_view.phase == view.phase;
  });
  SendSetupAction(guestFirst ? guest : host,
                  network::OnlineAdventureActionType::ConfirmCharacter);
  Pump(host, guest, [&] {
    const auto view = host.AdventureView();
    const auto remote = guest.AdventureView();
    return view.phase == network::OnlineAdventurePhase::CharacterSelect &&
           view.players[guestFirst ? 1 : 0].characterConfirmed &&
           !view.players[guestFirst ? 0 : 1].characterConfirmed &&
           remote.revision == view.revision;
  });
  Require(!host.SubmitAdventureAction(
              {network::OnlineAdventureActionType::ChooseAncient, 0}),
          "Ancient accepted before both roles confirmed");
  SendSetupAction(guestFirst ? host : guest,
                  network::OnlineAdventureActionType::ConfirmCharacter);
  Pump(host, guest, [&] {
    const auto view = host.AdventureView();
    return view.phase == network::OnlineAdventurePhase::AncientSelect &&
           view.players.size() == 2 && view.players[0].characterConfirmed &&
           view.players[1].characterConfirmed &&
           !view.players[0].ancientChoices.empty() &&
           !view.players[1].ancientChoices.empty() &&
           guest.AdventureView().revision == view.revision &&
           guest.AdventureView().phase ==
               network::OnlineAdventurePhase::AncientSelect;
  });
}

/***************************************************************************
  函数名称：PotionAction
  功    能：取得药水行为。
  输入参数：type：要处理的类别；seat：当前席位；arg：数值参数；expected：预期结果，默认为 -1。
  返 回 值：网络联机冒险行为。
  说    明：供联机大厅相关用例使用。
 ***************************************************************************/
network::OnlineAdventureAction PotionAction(
    network::OnlineAdventureActionType type,
    const network::OnlinePlayerAdventureView& seat, int arg,
    int expected = -1) {
  network::OnlineAdventureAction action{type, arg, expected};
  action.potionToken = seat.potionToken;
  return action;
}

/***************************************************************************
  函数名称：FinishOnlineSetup
  功    能：结束联机入场配置。
  输入参数：host：房主；guest：访客。
  返 回 值：无。
  说    明：处理过程中调用 ConfirmOnlineCharacters、SendSetupAction、Pump。
 ***************************************************************************/
void FinishOnlineSetup(network::OnlineLobby& host,
                       network::OnlineLobby& guest) {
  ConfirmOnlineCharacters(host, guest);
  SendSetupAction(host, network::OnlineAdventureActionType::ChooseAncient, 0);
  SendSetupAction(guest, network::OnlineAdventureActionType::ChooseAncient, 0);
  Pump(host, guest, [&] {
    const auto view = host.AdventureView();
    return view.players.size() == 2 && view.players[0].ancientSelection == 0 &&
           view.players[1].ancientSelection == 0 &&
           guest.AdventureView().revision == view.revision;
  });
  const auto setup = host.AdventureView();
  for (int seat = 0; seat < 2; ++seat) {
    for (std::size_t group = 0;
         group < setup.players[seat].ancientCardGroups.size(); ++group) {
      SendSetupAction(seat == 0 ? host : guest,
                      network::OnlineAdventureActionType::SelectAncientCard,
                      static_cast<int>(group), 2);
    }
  }
  Pump(host, guest, [&] {
    const auto view = host.AdventureView();
    return view.players[0].ancientReady && view.players[1].ancientReady &&
           guest.AdventureView().revision == view.revision;
  });
  SendSetupAction(host, network::OnlineAdventureActionType::ConfirmAncient);
  SendSetupAction(guest, network::OnlineAdventureActionType::ConfirmAncient);
  /***************************************************************************
    类型名称：Phase
    功    能：为阶段定义类型别名。
    说    明：对应 network::OnlineAdventurePhase，用于测试中的阶段。
   ***************************************************************************/
  using Phase = network::OnlineAdventurePhase;
  for (int step = 0; step < 8; ++step) {
    Pump(host, guest, [&] {
      const auto view = host.AdventureView();
      const auto remote = guest.AdventureView();
      return host.HostRun() && view.players.size() == 2 &&
             remote.revision == view.revision && remote.phase == view.phase;
    });
    const auto view = host.AdventureView();
    if (view.phase == Phase::Map) return;
    Require(view.phase == Phase::RewardPotion,
            "Unexpected setup phase after confirming Ancients");
    for (std::size_t i = 0; i < view.players.size(); ++i) {
      if (view.players[i].done) continue;
      Require((i == 0 ? host : guest)
                  .SubmitAdventureAction(PotionAction(
                      network::OnlineAdventureActionType::ChoosePotionReward,
                      view.players[i], -2)),
              "Could not skip setup potion in the seeded battle fixture");
    }
    Pump(host, guest,
         [&] { return host.AdventureView().revision > view.revision; });
  }
  Require(false, "Setup potion phases did not settle");
}

/***************************************************************************
  函数名称：SameReceiptCard
  功    能：比较两个回执牌是否一致。
  输入参数：actual：实际；expected：预期结果。
  返 回 值：匹配时为 true，否则为 false。
  说    明：供联机大厅相关用例使用。
 ***************************************************************************/
bool SameReceiptCard(const network::OnlineCardRef& actual,
                     const network::OnlineCardRef& expected) {
  return actual.definition == expected.definition &&
         actual.upgraded == expected.upgraded;
}

/***************************************************************************
  函数名称：RequireCardNotice
  功    能：要求牌提示。
  输入参数：notice：待处理的通知；source：操作来源；actual：实际；previous：上一，
            默认为 nullptr。
  返 回 值：无。
  说    明：处理过程中调用 Require、SameReceiptCard。
 ***************************************************************************/
void RequireCardNotice(const network::OnlineEventCardNotice& notice,
                       network::OnlineCardNoticeSource source,
                       const network::OnlineCardRef& actual,
                       const network::OnlineCardRef* previous = nullptr) {
  Require(
      notice.source == source && SameReceiptCard(notice.card, actual) &&
          notice.previous.has_value() == (previous != nullptr) &&
          (!previous || SameReceiptCard(*notice.previous, *previous)),
      "Receipt did not match the committed card form and its exact original");
}

/***************************************************************************
  函数名称：CheckOnlineAncientTargets
  功    能：验证联机先古遗物目标集合的行为。
  输入参数：guestAncient：访客先古遗物。
  返 回 值：无。
  说    明：处理过程中调用 content::AncientOffer::DrawPlayable、red->preview、green->preview。
 ***************************************************************************/
void CheckOnlineAncientTargets(cts::battle::RelicDefinitionId guestAncient) {
  namespace content = cts::content;
  /***************************************************************************
    类型名称：Action
    功    能：为行为定义类型别名。
    说    明：对应 network::OnlineAdventureActionType，用于测试中的行为。
   ***************************************************************************/
  using Action = network::OnlineAdventureActionType;
  // 使用各席位相同的初始化随机流寻找跨平台种子，断言仅依据实际下发的视图和持久化冒险数据。
  /***************************************************************************
    类型名称：FixtureRandom
    功    能：保存测试环境随机相关的引擎。
    说    明：继承 cts::battle::DecisionRandom，实现 uniformIndex。
   ***************************************************************************/
  struct FixtureRandom final : cts::battle::DecisionRandom {
    /***************************************************************************
      函数名称：FixtureRandom
      功    能：初始化 FixtureRandom 对象，接收种子。
      输入参数：seed：用于复现随机序列的种子。
      返 回 值：无。
      说    明：由 FixtureRandom 提供，使用当前实例的状态。
     ***************************************************************************/
    explicit FixtureRandom(std::uint64_t seed) : engine(seed) {}
    /***************************************************************************
      函数名称：uniformIndex
      功    能：在指定范围内均匀抽取索引。
      输入参数：count：本次处理的数量。
      返 回 值：大于等于零且小于 count 的索引。
      说    明：覆写基类的 uniformIndex 接口。
     ***************************************************************************/
    std::uint32_t uniformIndex(std::uint32_t count) override {
      return count <= 1 ? 0
                        : std::uniform_int_distribution<std::uint32_t>(
                              0, count - 1)(engine);
    }
    std::mt19937_64 engine;
  };
  std::uint64_t seed = 0;
  for (; seed < 4096; ++seed) {
    FixtureRandom hostRandom(seed ^ 0xC0FFEE123456789ULL);
    FixtureRandom guestRandom(seed ^ 0x9E3779B97F4A7C15ULL);
    const auto red = content::AncientOffer::DrawPlayable(
        content::CardPool::Ironclad, true, hostRandom);
    const auto green = content::AncientOffer::DrawPlayable(
        content::CardPool::Silent, true, guestRandom);
    if (red && green &&
        red->preview().candidates[1].id == content::ancient::B05 &&
        green->preview().candidates[0].id == guestAncient)
      break;
  }
  Require(seed < 4096, "Unable to draw classic Ancient fixture offers");

  TestLobby host;
  TestLobby guest;
  Require(
      host.StartAdventureHost("Ancient", "Host", seed, protocol::RoomId{4105},
                              HostConfig()) &&
          guest.JoinDirect("127.0.0.1", host.HostTcpPort(), host.HostRoomId()),
      "Ancient fixture join failed");
  Pump(host, guest,
       [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.ReadyHost(true) && guest.ReadyGuest(true),
          "Ancient fixture ready failed");
  Pump(host, guest, [&] { return host.BothReady(); });
  Require(host.StartAdventure(), "Ancient fixture start failed");
  Pump(host, guest, [&] { return guest.GuestAdventureStarted(); });
  Require(!host.SubmitAdventureAction({Action::ConfirmCharacter}),
          "Unselected role confirmed");
  SendSetupAction(host, Action::ChooseCharacter, 3);
  SendSetupAction(guest, Action::ChooseCharacter, 3);
  ConfirmOnlineCharacters(host, guest, guestAncient == content::ancient::A05);

  SendSetupAction(host, Action::ChooseAncient, 1);
  SendSetupAction(guest, Action::ChooseAncient, 0);
  const auto sync = [&](auto done) {
    Pump(host, guest, [&] {
      const auto view = guest.AdventureView();
      return view.revision == host.AdventureView().revision && done(view);
    });
  };
  sync([](const auto& view) { return view.players[1].ancientSelection == 0; });
  const auto shown = guest.AdventureView();
  const auto& hostDraft = shown.players[0];
  const auto& guestDraft = shown.players[1];
  const bool canSkip = guestAncient != content::ancient::A03;
  Require(
      hostDraft.ancientId ==
              static_cast<std::uint64_t>(content::ancient::B05) &&
          hostDraft.ancientStarterTargets.size() ==
              hostDraft.deckCards.size() &&
          guestDraft.ancientId == static_cast<std::uint64_t>(guestAncient) &&
          guestDraft.ancientCardGroups.size() == (canSkip ? 2u : 1u) &&
          guestDraft.ancientCanSkipCardGroups == canSkip &&
          !hostDraft.ancientReady && !guestDraft.ancientReady,
      "Invalid Ancient previews or auto-targets");

  const int transform = static_cast<int>(hostDraft.deckCards.size()) - 1;
  const int remove = transform - 1;
  Require(
      !host.SubmitAdventureAction({Action::SelectAncientStarter, remove, 0}) &&
          !host.SubmitAdventureAction(
              {Action::SelectAncientStarter, transform + 1, 1}) &&
          !host.SubmitAdventureAction({Action::ConfirmAncient}) &&
          host.AdventureView().revision == shown.revision,
      "Invalid host targets changed the offer");
  SendSetupAction(host, Action::SelectAncientStarter, remove, 1);
  Require(!host.SubmitAdventureAction({Action::ConfirmAncient}),
          "Incomplete B05 confirmed");
  SendSetupAction(host, Action::SelectAncientStarter, transform, 1);
  Require(!host.SubmitAdventureAction({Action::SelectAncientStarter, 0, 1}),
          "Excess B05 target accepted");
  SendSetupAction(host, Action::SelectAncientStarter, remove, 1);
  Require(host.AdventureView().players[0].ancientSelectedStarters.empty(),
          "Removing the B05 delete choice reassigned the transform target");
  SendSetupAction(host, Action::SelectAncientStarter, remove, 1);
  SendSetupAction(host, Action::SelectAncientStarter, transform, 1);
  SendSetupAction(host, Action::ConfirmAncient);
  Require(!host.SubmitAdventureAction({Action::ChooseAncient, -1}),
          "Confirmed B05 was editable");

  // 返回重选时恢复相同候选，清除暂存选择。
  SendSetupAction(guest, Action::SelectAncientCard, 0, 1);
  sync([](const auto& view) {
    const auto& picks = view.players[1].ancientCardPicks;
    return !picks.empty() && picks.front() == 1;
  });
  SendSetupAction(guest, Action::ChooseAncient, -1);
  sync([](const auto& view) { return view.players[1].ancientSelection == -1; });
  SendSetupAction(guest, Action::ChooseAncient, 0);
  sync([](const auto& view) { return view.players[1].ancientSelection == 0; });
  auto reset = guest.AdventureView().players[1];
  const auto awarded = guestDraft.ancientCardGroups[0][2];
  Require(!reset.ancientReady && reset.ancientCardPicks[0] == -2 &&
              reset.ancientCardGroups[0][2].definition == awarded.definition &&
              reset.ancientCardGroups[0][2].upgraded == awarded.upgraded,
          "Backing out redrew the Ancient");

  SendSetupAction(guest, Action::SelectAncientCard, 0, 3);
  if (!canSkip) SendSetupAction(guest, Action::SelectAncientCard, 0, -1);
  SendSetupAction(guest, Action::ConfirmAncient);
  SendSetupAction(guest, Action::SelectAncientCard, 0, 2);
  if (canSkip) SendSetupAction(guest, Action::SelectAncientCard, 1, -1);
  sync([](const auto& view) {
    return view.phase == network::OnlineAdventurePhase::AncientSelect &&
           view.players[0].ancientConfirmed &&
           !view.players[1].ancientConfirmed && view.players[1].ancientReady;
  });
  const auto waiting = guest.AdventureView();
  const auto& selected = waiting.players[1];
  const auto& hostConfirmed = waiting.players[0];
  Require(
      hostConfirmed.cardNotices.size() == 1 && selected.cardNotices.empty(),
      "Waiting B05 must publish one transform and no receipt for the removed card or unconfirmed guest");
  /***************************************************************************
    类型名称：Source
    功    能：为来源定义类型别名。
    说    明：对应 network::OnlineCardNoticeSource，用于测试中的来源。
   ***************************************************************************/
  using Source = network::OnlineCardNoticeSource;
  RequireCardNotice(hostConfirmed.cardNotices.front(), Source::Ancient,
                    hostConfirmed.deckCards[transform - 1],
                    &hostDraft.deckCards[transform]);
  host.MarkCardNoticePresented(1);  // 尚未展示的牌不能跳过。
  Require(host.PresentedCardNoticeCount() == 0,
          "Local receipt cursor skipped the first card");
  host.MarkCardNoticePresented(0);
  Require(selected.ancientCardPicks ==
              (canSkip ? std::vector<int>{2, -1} : std::vector<int>{2}),
          "Guest card group selection was not reflected by the host");
  SendSetupAction(guest, Action::ConfirmAncient);
  sync([](const auto& view) {
    return view.phase == network::OnlineAdventurePhase::Map;
  });

  const auto map = guest.AdventureView();
  Require(
      map.players[0].cardNotices.size() == 1 &&
          map.players[1].cardNotices.size() == 1 &&
          host.PresentedCardNoticeCount() == 1 &&
          guest.PresentedCardNoticeCount() == 0,
      "Setup to map must preserve receipts and each local display cursor independently");
  RequireCardNotice(map.players[0].cardNotices.front(), Source::Ancient,
                    map.players[0].deckCards[transform - 1],
                    &hostDraft.deckCards[transform]);
  RequireCardNotice(map.players[1].cardNotices.front(), Source::Ancient,
                    map.players[1].deckCards.back());
  Require(SameReceiptCard(map.players[1].cardNotices.front().card, awarded),
          "Guest receipt was not its drafted form");
  host.MarkCardNoticePresented(0);  // 重建场景后不能重复消费同一下标。
  Require(host.PresentedCardNoticeCount() == 1,
          "An already presented notice changed the cursor");

  Require(host.HostRun() != nullptr,
          "Ancient confirmation did not start the run");
  const auto& run = host.HostRun()->Resources();
  const auto& red = run.Players()[0];
  const auto& green = run.Players()[1];
  const auto same = [](const cts::battle::DeckEntry& actual,
                       const network::OnlineCardRef& expected) {
    return static_cast<std::uint32_t>(actual.definition) ==
               expected.definition &&
           actual.upgraded == expected.upgraded;
  };
  Require(red.deck.size() + 1 == hostDraft.deckCards.size() &&
              red.maxHp == hostDraft.maxHp - 5 &&
              run.Assets(red.player)->relics.count(content::ancient::B05) == 1,
          "B05 did not commit");
  for (int slot = 0; slot < remove; ++slot) {
    Require(same(red.deck[slot], hostDraft.deckCards[slot]),
            "B05 modified the wrong original");
  }
  const auto transforms = content::TransformCandidates(
      static_cast<cts::battle::CardDefinitionId>(
          hostDraft.deckCards[transform].definition),
      true);
  Require(std::any_of(transforms.begin(), transforms.end(),
                      [&](const auto& card) {
                        return red.deck.back().definition == card.definition &&
                               red.deck.back().upgraded == card.upgraded;
                      }),
          "B05 did not transform the selected original to a real candidate");
  Require(green.deck.size() == guestDraft.deckCards.size() + 1 &&
              same(green.deck.back(), awarded) &&
              run.Assets(green.player)->relics.count(guestAncient) == 1,
          "Chosen form did not commit to guest deck");
  for (std::size_t slot = 0; slot < guestDraft.deckCards.size(); ++slot) {
    Require(same(green.deck[slot], guestDraft.deckCards[slot]),
            "B05 affected the other seat's starter deck");
  }
  std::cout
      << "[PASS] OnlineLobby: independent classic Ancient targets, pre-confirm edits and committed decks\n";
}

/***************************************************************************
  函数名称：CheckHostSeedRoll
  功    能：验证房主种子随机抽取的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 network::OnlineLobby::RollAdventureSeed、Require、host.HostAdventureSeed。
 ***************************************************************************/
void CheckHostSeedRoll() {
  namespace content = cts::content;
  TestLobby host, guest;
  const auto initial = network::OnlineLobby::RollAdventureSeed();
  Require(
      !host.HostAdventureSeed() && !host.RerollAdventureSeed() &&
          host.StartAdventureHost("Seed", "Host", initial,
                                  protocol::RoomId{4106}, HostConfig()) &&
          host.HostAdventureSeed() == initial && host.RerollAdventureSeed() &&
          host.HostAdventureSeed() != initial,
      "Random creation and host reroll must update only a real adventure lobby");
  const auto locked = host.HostAdventureSeed().value();
  Require(guest.JoinDirect("127.0.0.1", host.HostTcpPort(), host.HostRoomId()),
          "Seed fixture join failed");
  Pump(host, guest,
       [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.ReadyHost(true) && guest.ReadyGuest(true),
          "Seed fixture ready failed");
  Pump(host, guest, [&] { return host.BothReady(); });
  Require(
      host.StartAdventure() && !host.RerollAdventureSeed() &&
          host.HostAdventureSeed() == locked && !guest.HostAdventureSeed() &&
          !guest.RerollAdventureSeed(),
      "Only the host lobby may reroll; its seed locks at character selection");
  Pump(host, guest, [&] { return guest.GuestAdventureStarted(); });
  ConfirmOnlineCharacters(host, guest);
  /***************************************************************************
    类型名称：SeedRandom
    功    能：保存种子随机相关的引擎。
    说    明：继承 cts::battle::DecisionRandom，实现 uniformIndex。
   ***************************************************************************/
  struct SeedRandom final : cts::battle::DecisionRandom {
    /***************************************************************************
      函数名称：SeedRandom
      功    能：初始化 SeedRandom 对象，接收种子。
      输入参数：seed：用于复现随机序列的种子。
      返 回 值：无。
      说    明：由 SeedRandom 提供，使用当前实例的状态。
     ***************************************************************************/
    explicit SeedRandom(std::uint64_t seed) : engine(seed) {}
    /***************************************************************************
      函数名称：uniformIndex
      功    能：在指定范围内均匀抽取索引。
      输入参数：count：本次处理的数量。
      返 回 值：大于等于零且小于 count 的索引。
      说    明：覆写基类的 uniformIndex 接口。
     ***************************************************************************/
    std::uint32_t uniformIndex(std::uint32_t count) override {
      return count <= 1 ? 0
                        : std::uniform_int_distribution<std::uint32_t>(
                              0, count - 1)(engine);
    }
    std::mt19937_64 engine;
  };
  SeedRandom rng(locked ^ 0xC0FFEE123456789ULL);
  const auto expected = content::AncientOffer::DrawPlayable(
      content::CardPool::Ironclad, true, rng);
  const auto shown = guest.AdventureView().players[0].ancientChoices;
  Require(expected && shown.size() == expected->preview().candidates.size() &&
              std::equal(shown.begin(), shown.end(),
                         expected->preview().candidates.begin(),
                         [](const auto& view, const auto& candidate) {
                           return view.id ==
                                  static_cast<std::uint64_t>(candidate.id);
                         }),
          "Rerolled seed did not reach the production setup RNG");
  std::cout
      << "[PASS] OnlineLobby: host random seed reroll, scope and start lock\n";
}

/***************************************************************************
  函数名称：CheckAdventureStartAndBattleSync
  功    能：验证冒险开始与战斗同步的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、host.StartAdventureHost、HostConfig。
 ***************************************************************************/
void CheckAdventureStartAndBattleSync() {
  TestLobby host;
  Require(host.StartAdventureHost("冒险房间", "房主一", 20261220,
                                  protocol::RoomId{6789}, HostConfig()),
          "Adventure host failed to start");
  Require(host.HostClient() != nullptr && host.HostAdventureSeed() == 20261220,
          "Explicit deterministic adventure seed missing");
  Require(!host.StartAdventureBattle() && !host.LastError().empty(),
          "Battle started before both players ready");

  TestLobby guest;
  Require(guest.StartDiscovery("访客一", GuestConfig(host.HostDiscoveryPort())),
          "Adventure guest discovery failed");
  Pump(host, guest, [&] { return !guest.Rooms().empty(); }, true);
  Require(guest.JoinRoom(guest.Rooms()[0]), "Adventure guest join failed");
  Pump(host, guest,
       [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.ReadyHost(true) && guest.ReadyGuest(true),
          "Adventure ready failed");
  Pump(host, guest, [&] {
    return host.BothReady() && guest.GuestRoomState().has_value() &&
           guest.GuestRoomState()->players.size() == 2 &&
           guest.GuestRoomState()->players[0].ready &&
           guest.GuestRoomState()->players[1].ready;
  });
  Require(host.StartAdventure(), "Adventure start failed");
  Pump(host, guest, [&] {
    return host.HostAdventureStarted() && guest.GuestAdventureStarted();
  });
  Require(host.HostRun() == nullptr && host.HostAdventureHost() == nullptr &&
              host.AdventureView().phase ==
                  network::OnlineAdventurePhase::CharacterSelect,
          "Adventure did not start with character selection");
  FinishOnlineSetup(host, guest);
  const auto start_view = host.AdventureView();
  Require(start_view.phase == network::OnlineAdventurePhase::Map &&
              !start_view.available.empty() && start_view.players.size() == 2,
          "Adventure did not open on the first map");
  int chosen = start_view.available[0];
  for (const int id : start_view.available) {
    const auto it =
        std::find_if(start_view.nodes.begin(), start_view.nodes.end(),
                     [&](const auto& node) { return node.id == id; });
    if (it != start_view.nodes.end() &&
        it->type == cts::content::RoomType::Monster) {
      chosen = id;
      break;
    }
  }
  const std::uint64_t before_vote = start_view.revision;
  network::OnlineAdventureAction vote;
  vote.type = network::OnlineAdventureActionType::MapVote;
  vote.arg = chosen;
  Require(host.SubmitAdventureAction(vote), "Host map vote failed");
  Require(guest.SubmitAdventureAction(vote), "Guest map vote failed");
  Pump(host, guest, [&] {
    return host.AdventureView().revision > before_vote &&
           guest.AdventureView().revision == host.AdventureView().revision &&
           guest.AdventureView().phase != network::OnlineAdventurePhase::Map;
  });
  if (host.AdventureView().phase == network::OnlineAdventurePhase::Battle) {
    Pump(host, guest, [&] {
      return host.HostBattleStarted() && guest.GuestBattleStarted();
    });
  }

  const auto host_snapshot = host.HostClient()->latestSnapshot();
  const auto guest_snapshot = guest.GuestClient()->latestSnapshot();
  Require(host_snapshot && guest_snapshot &&
              host_snapshot->stamp.battle == guest_snapshot->stamp.battle,
          "Battle snapshots missing or mismatched");
  Require(host_snapshot->players.size() == 2 && !host_snapshot->enemies.empty(),
          "Battle content missing");
  const auto setup = host.HostRun()->StartedSetup();
  Require(setup.has_value() &&
              setup->encounter.size() == host_snapshot->enemies.size(),
          "Started adventure setup missing or encounter mismatch");
  for (std::size_t i = 0; i < setup->encounter.size(); ++i) {
    const auto definition = cts::battle::EnemyDefinitionId{
        static_cast<std::uint32_t>(setup->encounter[i])};
    const auto* monster = cts::content::MonsterForDefinition(definition);
    if (monster != nullptr) {
      const int soloHp = cts::battle::EnemyReactions::OpeningHp(
          monster->solo, setup->seed, i, 1);
      const int expectedHp = (soloHp * 22 + 9) / 10;
      const int expectedBlock = (monster->solo.openingBlock * 22 + 9) / 10;
      const auto& enemy = host_snapshot->enemies[i].combatant;
      const auto& remote = guest_snapshot->enemies[i].combatant;
      Require(
          enemy.hp == expectedHp && enemy.maxHp == expectedHp &&
              enemy.block == expectedBlock && remote.hp == expectedHp &&
              remote.maxHp == expectedHp && remote.block == expectedBlock,
          "Both TCP seats must see the first chapter's 2.2x enemy HP and opening Block");
    }
    const auto& intent = host_snapshot->enemies[i].intent;
    Require(intent.has_value(), "Enemy intent missing at round start");
    if (monster != nullptr) {
      const auto* move = monster->FindMove(intent->moveId);
      Require(move != nullptr,
              "Enemy intent move missing from monster catalog");
      bool targetsPlayer = false;
      bool attacks = false;
      for (const auto& effect : move->effects) {
        const auto& primitive =
            std::get<cts::battle::PrimitiveEffectSpec>(effect);
        if (primitive.targets != cts::battle::TargetBinding::IntentTargets)
          continue;
        targetsPlayer = true;
        attacks |= std::holds_alternative<cts::battle::DealDamageSpec>(
            primitive.effect);
      }
      const std::size_t expected = attacks ? host_snapshot->players.size()
                                   : targetsPlayer ? 1
                                                   : 0;
      Require(intent->targets.size() == expected,
              "Enemy intent must expand attacks only");
      if (attacks) {
        for (const auto& player : host_snapshot->players) {
          Require(
              std::count(intent->targets.begin(), intent->targets.end(),
                         player.combatant.id) == 1,
              "Duo enemy attack intent must list each living player exactly once");
        }
      }
    }
  }
  Require(guest.GuestClient()->Session()->CurrentSetup().has_value(),
          "Guest did not receive authoritative setup");

  auto host_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*host.HostClient()),
      cts::battle::PlayerId{1});
  auto guest_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*guest.GuestClient()),
      cts::battle::PlayerId{2});
  Require(host_facade->GetState().ally.present &&
              guest_facade->GetState().ally.present,
          "Ally view missing in online facade");
  Require(!host_facade->GetState().hand.empty() &&
              !guest_facade->GetState().hand.empty(),
          "Local hand missing in online facade");
  Require(host_facade->GetState().player.hp ==
                  host_snapshot->players[0].combatant.hp &&
              guest_facade->GetState().player.hp ==
                  host_snapshot->players[1].combatant.hp,
          "Facade did not select local player");

  Require(host_facade->EndTurn().ok(), "Host end turn failed");
  Pump(host, guest, [&] {
    host_facade->Poll();
    guest_facade->Poll();
    return guest_facade->GetState().ally.ready;
  });
  const std::uint64_t guest_revision = guest_facade->Revision();
  Require(guest_facade->EndTurn().ok(), "Guest end turn failed");
  bool round_advanced = false;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(5);
  do {
    host.Poll();
    guest.Poll();
    host_facade->Poll();
    guest_facade->Poll();
    if (host_facade->GetState().turn_number >= 2 &&
        guest_facade->GetState().turn_number >= 2) {
      round_advanced = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } while (std::chrono::steady_clock::now() < deadline);
  Require(round_advanced,
          "Round did not advance after both players ended turns");
  Require(guest_facade->Revision() > guest_revision,
          "Guest revision did not advance");
  host.StopHost();
  std::cout
      << "[PASS] OnlineLobby: adventure start, online facade and round sync\n";
}

// 仅固定战斗环境；牌的效果、抽牌、命令与帧都走正式实现。
/***************************************************************************
  类型名称：ReplayRegistry
  功    能：保存回放注册表相关的角色、敌人。
  说    明：继承 cts::content::CardRegistry, public cts::battle::IEnemyPolicy，
            实现 findCharacter、findEnemy、findEnemyPolicy。
 ***************************************************************************/
class ReplayRegistry final : public cts::content::CardRegistry,
                             public cts::battle::IEnemyPolicy {
 public:
  /***************************************************************************
    类型名称：CharacterDefinition
    功    能：描述角色的开场属性与初始牌组。
    说    明：内容库保存定义，入场时按玩家席位构建独立状态。
   ***************************************************************************/
  using CharacterDefinition = cts::battle::CharacterDefinition;
  /***************************************************************************
    类型名称：EnemyDefinition
    功    能：为敌人定义定义类型别名。
    说    明：对应 cts::battle::EnemyDefinition，用于测试中的敌人定义。
   ***************************************************************************/
  using EnemyDefinition = cts::battle::EnemyDefinition;
  const CharacterDefinition hero{
      cts::battle::CharacterDefinitionId{1}, 100, 3, 2, {}, {}};
  const EnemyDefinition enemy{cts::battle::EnemyDefinitionId{1}, 100,
                              cts::battle::EnemyPolicyId{1}, std::nullopt};

  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findCharacter 接口。
   ***************************************************************************/
  const CharacterDefinition* findCharacter(
      cts::battle::CharacterDefinitionId id) const override {
    return id == hero.id ? &hero : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const EnemyDefinition* findEnemy(
      cts::battle::EnemyDefinitionId id) const override {
    return id == enemy.id ? &enemy : nullptr;
  }
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：覆写基类的 findEnemyPolicy 接口。
   ***************************************************************************/
  const cts::battle::IEnemyPolicy* findEnemyPolicy(
      cts::battle::EnemyPolicyId id) const override {
    return id == enemy.policy ? this : nullptr;
  }
  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：未命名参数：用于规划的只读敌方决策视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  cts::battle::EnemyPlan plan(const cts::battle::EnemyDecisionView&,
                              cts::battle::DecisionRandom&) const override {
    return {1, cts::battle::EnemyTargetPolicy::Fixed, {}, {}};
  }
};

/***************************************************************************
  函数名称：CheckOnlineReplayDisplay
  功    能：验证联机回放显示的行为。
  输入参数：upgraded：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、DrawSystem::SeedShuffleRandom、DrawSystem::ShuffleInitialDeck。
 ***************************************************************************/
void CheckOnlineReplayDisplay(bool upgraded) {
  using namespace cts::battle;
  using cts::content::CardId;
  using cts::content::CardPool;
  static constexpr PlayerId kGuest{2};
  constexpr protocol::RoomId kRoom{7890};
  constexpr std::uint64_t kSeed = 2718;
  constexpr auto kGem = CardId(CardPool::Colorless, 63);
  constexpr auto kDraw = CardId(CardPool::Silent, 218);
  static constexpr auto kAttack = CardId(CardPool::Colorless, 53);
  constexpr auto kBurn = CardId(CardPool::Special, 5);
  const int replays = upgraded ? 3 : 2;

  // 反排入场牌组让宝石、独门技术先上手，唯一可获重放的攻击留在抽牌堆。
  const std::vector<DeckEntry> order{
      {kGem, upgraded}, {kDraw}, {kAttack}, {kBurn}};
  PlayerState indices;
  for (std::size_t i = 0; i < order.size(); ++i)
    indices.piles.draw.push_back(CardInstanceId{i});
  DrawSystem::SeedShuffleRandom(indices, kSeed, 1);
  DrawSystem::ShuffleInitialDeck(indices);
  std::vector<DeckEntry> deck(order.size());
  auto top = indices.piles.draw.rbegin();
  for (const auto& entry : order)
    deck[static_cast<std::size_t>(*top++)] = entry;

  ReplayRegistry registry;
  network::HostAdventure adventure(
      registry, protocol::RunId{1},
      {{PlayerId{1}, registry.hero.id, 100, 100, {{kAttack}}, {}, 0, {}},
       {kGuest, registry.hero.id, 100, 100, std::move(deck), {}, 0, {}}});
  TestLobby host;
  TestLobby guest;
  Require(host.StartHost("Replay fixture", "Host",
                         std::make_unique<network::BattleCoreAdapter>(registry),
                         kRoom, HostConfig()),
          "Replay host failed to start");
  Require(guest.JoinDirect("127.0.0.1", host.HostTcpPort(), kRoom),
          "Replay guest join failed");
  Pump(host, guest,
       [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.ReadyHost(true) && guest.ReadyGuest(true),
          "Replay seats could not ready");
  Pump(host, guest, [&] { return host.BothReady(); });
  Require(adventure.StartRoomBattle(*host.Host(), protocol::BattleId{1},
                                    protocol::AdventureRoomId{1}, kSeed,
                                    {network::ToProtocol(registry.enemy.id)}),
          "Replay battle failed to start");
  Pump(host, guest,
       [&] { return host.HostBattleStarted() && guest.GuestBattleStarted(); });

  auto& client = *guest.GuestClient();
  cocosthespire::BattleFacadeAdapter facade(
      std::make_unique<cocosthespire::OnlineBattleView>(client), kGuest);
  const auto seat = [](const BattleSnapshot& snapshot) -> const PlayerView& {
    const auto it = std::find_if(
        snapshot.players.begin(), snapshot.players.end(),
        [](const auto& player) { return player.player == kGuest; });
    Require(it != snapshot.players.end(), "Replay guest seat missing");
    return *it;
  };
  const auto play = [&](CardDefinitionId definition,
                        std::vector<EntityId> targets = {}) {
    const auto before = client.latestSnapshot().value();
    const auto& hand = seat(before).hand;
    const auto card =
        std::find_if(hand.begin(), hand.end(), [definition](const auto& entry) {
          return entry.definition == definition;
        });
    Require(card != hand.end(), "Replay fixture card missing from guest hand");
    const auto id = client.submit(
        before.stamp, PlayCardCommand{card->id, std::move(targets)});
    Require(id != CommandId{}, "Guest replay command could not be submitted");
    bool resolved = false;
    std::optional<BattleFrame> frame;
    Pump(host, guest, [&] {
      for (auto& update : client.pollUpdates()) {
        Require(!update.stopped, "Replay battle stopped");
        for (const auto& result : update.results) {
          if (result.key.id != id) continue;
          Require(result.state == CommandState::Resolved,
                  "Guest replay command did not resolve");
          resolved = true;
        }
        if (update.frame) frame = std::move(update.frame);
      }
      return resolved && frame &&
             host.HostClient()->latestSnapshot()->stamp.version ==
                 frame->snapshot.stamp.version;
    });
    Require(frame->snapshot.stamp.version == before.stamp.version + 1,
            "A single guest command must publish one state advance");
    return std::move(*frame);
  };

  const auto initial = client.latestSnapshot().value();
  Require(seat(initial).piles.draw == 2 && facade.GetState().hand.size() == 2,
          "Replay fixture opening piles are incorrect");
  for (const auto& card : facade.GetState().hand) {
    Require(card.replay == 0 && card.InstanceTags().empty() &&
                card.ListLabel().find("重放") == std::string::npos,
            "An unmodified guest card must not show replay or added keywords");
  }
  play(kGem);
  const auto drawn = play(kDraw);
  const auto& hand = seat(drawn.snapshot).hand;
  const auto attack =
      std::find_if(hand.begin(), hand.end(),
                   [](const auto& card) { return card.definition == kAttack; });
  Require(attack != hand.end() && seat(drawn.snapshot).piles.draw == 0,
          "Real draw did not bring the replay target into the guest hand");
  Require(
      std::count_if(drawn.events.begin(), drawn.events.end(),
                    [&](const auto& event) {
                      const auto* draw =
                          std::get_if<CardDrawnEvent>(&event.data);
                      return draw && draw->player == kGuest &&
                             draw->card.id == attack->id;
                    }) == 1,
      "Guest frame did not record exactly one real draw of the replayed instance");
  const auto host_before = host.HostClient()->latestSnapshot().value();
  const auto& host_hand = seat(host_before).hand;
  const auto authoritative =
      std::find_if(host_hand.begin(), host_hand.end(), [&](const auto& card) {
        return card.id == attack->id && card.definition == kAttack;
      });
  Require(
      authoritative != host_hand.end() && authoritative->replay == replays &&
          attack->replay == authoritative->replay &&
          authoritative->addedKeywords == kAddedRetain &&
          attack->addedKeywords == authoritative->addedKeywords,
      "TCP guest hand did not preserve authoritative replay and temporary retain");
  const auto& view = facade.GetState().hand;
  const auto displayed =
      std::find_if(view.begin(), view.end(), [&](const auto& card) {
        return card.instance_id == static_cast<int>(attack->id);
      });
  const std::string tag = "重放×" + std::to_string(replays);
  Require(
      displayed != view.end() && displayed->replay == replays &&
          displayed->added_retain &&
          displayed->InstanceTags() == std::vector<std::string>{tag, "保留"} &&
          displayed->ListLabel() == "究极打击  ·  1费  ·  " + tag + "  ·  保留",
      "Guest facade did not display the exact replay count and temporary keyword");

  const auto& enemy = host_before.enemies.at(0).combatant;
  const auto played = play(kAttack, {enemy.id});
  int executions = 0;
  int damage_segments = 0;
  constexpr int kDamage = 14;
  for (const auto& event : played.events) {
    if (const auto* card = std::get_if<CardPlayedEvent>(&event.data)) {
      Require(card->player == kGuest && card->card.id == attack->id,
              "Wrong replayed instance");
      ++executions;
    }
    if (const auto* damage = std::get_if<DamageAppliedEvent>(&event.data)) {
      Require(damage->source == seat(host_before).combatant.id &&
                  damage->target == enemy.id && damage->hpLost == kDamage &&
                  damage->blockAbsorbed == 0,
              "Wrong replay damage segment");
      ++damage_segments;
    }
  }
  const auto host_after = host.HostClient()->latestSnapshot().value();
  const int expected_hp = enemy.hp - kDamage * (1 + replays);
  Require(
      executions == 1 + replays && damage_segments == executions &&
          host_after.enemies.at(0).combatant.hp == expected_hp &&
          played.snapshot.enemies.at(0).combatant.hp == expected_hp,
      "One guest play must execute and deal damage exactly once plus its displayed replay count");
  Require(seat(played.snapshot).energy == seat(host_before).energy - 1 &&
              seat(played.snapshot).piles.discard ==
                  seat(host_before).piles.discard + 1,
          "Replays must not charge or discard the card more than once");
  std::cout << "[PASS] OnlineLobby: guest replay x" << replays
            << ", temporary retain and exact execution\n";
}

/***************************************************************************
  函数名称：DriveBattle
  功    能：驱动战斗。
  输入参数：host：房主；guest：访客；host_facade：房主战斗接口；guest_facade：访客战斗接口；
            pass_only：是否pass仅，默认为 false；
            poll_host_adventure：是否轮询房主冒险，默认为 true。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host.Poll、host.HostClient、guest.Poll。
 ***************************************************************************/
bool DriveBattle(network::OnlineLobby& host, network::OnlineLobby& guest,
                 cocosthespire::IBattleFacade& host_facade,
                 cocosthespire::IBattleFacade& guest_facade,
                 bool pass_only = false, bool poll_host_adventure = true) {
  const auto deadline = std::chrono::steady_clock::now() +
                        std::chrono::seconds(pass_only ? 10 : 90);
  auto act = [pass_only](cocosthespire::IBattleFacade& facade) {
    auto& state = facade.GetState();
    if (state.battle_over) return true;
    if (state.pending_choice.active) {
      if (state.pending_choice.read_only ||
          state.pending_choice.option_ids.empty()) {
        return false;
      }
      std::size_t count =
          static_cast<std::size_t>(std::max(1, state.pending_choice.min_count));
      count = std::min(count, state.pending_choice.option_ids.size());
      std::vector<int> chosen(state.pending_choice.option_ids.begin(),
                              state.pending_choice.option_ids.begin() + count);
      cocosthespire::PlayResult result = state.pending_choice.card_choice
                                             ? facade.ChooseCards(chosen)
                                             : facade.ChooseTargets(chosen);
      return result.ok();
    }
    if (state.phase != cocosthespire::TurnPhase::kPlayerTurn) return false;
    if (pass_only) return facade.EndTurn().ok();
    for (int i = static_cast<int>(state.hand.size()) - 1; i >= 0; --i) {
      const auto& card = state.hand[static_cast<std::size_t>(i)];
      if (!card.playable) continue;
      int target = -1;
      if (card.target == cocosthespire::TargetType::kSingleEnemy) {
        for (const auto& enemy : state.enemies) {
          if (enemy.alive) {
            target = enemy.id;
            break;
          }
        }
        if (target < 0) continue;
      }
      if (facade.PlayCard(i, target).ok()) return true;
    }
    return facade.EndTurn().ok();
  };
  while (std::chrono::steady_clock::now() < deadline) {
    if (poll_host_adventure)
      host.Poll();
    else
      host.HostClient()->Poll();
    guest.Poll();
    host_facade.Poll();
    guest_facade.Poll();
    if (host_facade.IsOver() && guest_facade.IsOver()) return true;
    const bool host_acted = act(host_facade);
    const bool guest_acted = act(guest_facade);
    if (!host_acted && !guest_acted) {
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  }
  return host_facade.IsOver() && guest_facade.IsOver();
}

/***************************************************************************
  函数名称：StartOnlineAdventure
  功    能：开始联机冒险。
  输入参数：host：房主；guest：访客；seed：用于复现随机序列的种子。
  返 回 值：无。
  说    明：处理过程中调用 Require、host.StartAdventureHost、HostConfig。
 ***************************************************************************/
void StartOnlineAdventure(network::OnlineLobby& host,
                          network::OnlineLobby& guest, std::uint64_t seed) {
  Require(host.StartAdventureHost("整局测试", "房主", seed,
                                  protocol::RoomId{6788}, HostConfig()),
          "Adventure host failed to start");
  Require(guest.StartDiscovery("访客", GuestConfig(host.HostDiscoveryPort())),
          "Adventure guest discovery failed");
  Pump(host, guest, [&] { return !guest.Rooms().empty(); }, true);
  Require(guest.JoinRoom(guest.Rooms()[0]), "Adventure guest join failed");
  Pump(host, guest,
       [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.ReadyHost(true) && guest.ReadyGuest(true),
          "Adventure ready failed");
  Pump(host, guest, [&] {
    return host.BothReady() && guest.GuestRoomState().has_value() &&
           guest.GuestRoomState()->players.size() == 2 &&
           guest.GuestRoomState()->players[0].ready &&
           guest.GuestRoomState()->players[1].ready;
  });
  Require(host.StartAdventure(), "Adventure start failed");
  Pump(host, guest, [&] {
    return host.HostAdventureStarted() && guest.GuestAdventureStarted();
  });
  FinishOnlineSetup(host, guest);
}

/***************************************************************************
  函数名称：RequireSharedStatistics
  功    能：要求共享统计。
  输入参数：host：房主；guest：访客。
  返 回 值：无。
  说    明：处理过程中调用 Require、cts::content::EncodeRunStatistics。
 ***************************************************************************/
void RequireSharedStatistics(const network::OnlineAdventureView& host,
                             const network::OnlineAdventureView& guest) {
  Require(host.statistics && guest.statistics &&
              host.statistics->seats.size() == 2 &&
              guest.statistics->seats.size() == 2 && host.players.size() == 2 &&
              guest.players.size() == 2,
          "Host and guest must each receive both recap seats");
  const auto projection = cts::content::RunStatisticsEncoding::OnlineProjection;
  const auto bytes =
      cts::content::EncodeRunStatistics(*host.statistics, projection);
  Require(
      !bytes.empty() &&
          bytes == cts::content::EncodeRunStatistics(*guest.statistics) &&
          host.statistics->seed == 0 && guest.statistics->seed == 0,
      "Host and guest recap payloads must match without exposing the campaign seed");
  for (std::size_t i = 0; i < host.statistics->seats.size(); ++i) {
    const auto& seat = host.statistics->seats[i];
    Require(
        seat.player == cts::battle::PlayerId{i + 1} &&
            static_cast<std::uint64_t>(seat.player) ==
                guest.players[i].player &&
            static_cast<std::uint32_t>(seat.character) ==
                guest.players[i].character &&
            seat.deck.size() == guest.players[i].deckCards.size() &&
            std::equal(seat.deck.begin(), seat.deck.end(),
                       guest.players[i].deckCards.begin(),
                       [](const auto& card, const auto& ref) {
                         return static_cast<std::uint32_t>(card.definition) ==
                                    ref.definition &&
                                card.upgraded == ref.upgraded;
                       }),
        "Recap seats or permanent deck order differ from the adventure view");
  }
}

/***************************************************************************
  函数名称：EnterFirstOnlineBattle
  功    能：取得进入首个联机战斗。
  输入参数：host：房主；guest：访客。
  返 回 值：进入首个联机战斗。
  说    明：处理过程中调用 host.AdventureView、Require、host.SubmitAdventureAction。
 ***************************************************************************/
int EnterFirstOnlineBattle(network::OnlineLobby& host,
                           network::OnlineLobby& guest) {
  const auto view = host.AdventureView();
  Require(view.phase == network::OnlineAdventurePhase::Map &&
              !view.available.empty(),
          "Adventure map missing");
  const int chosen = view.available[0];
  network::OnlineAdventureAction vote;
  vote.type = network::OnlineAdventureActionType::MapVote;
  vote.arg = chosen;
  Require(host.SubmitAdventureAction(vote), "Host vote failed");
  Require(guest.SubmitAdventureAction(vote), "Guest vote failed");
  Pump(host, guest, [&] {
    return host.AdventureView().phase != network::OnlineAdventurePhase::Map &&
           guest.AdventureView().revision == host.AdventureView().revision;
  });
  Require(host.AdventureView().phase == network::OnlineAdventurePhase::Battle &&
              host.AdventureView().current == chosen,
          "Same map vote did not enter the shared node");
  Pump(host, guest,
       [&] { return host.HostBattleStarted() && guest.GuestBattleStarted(); });
  return chosen;
}

// 复用结算断言，分别验证房主重置和访客重连。
/***************************************************************************
  函数名称：CheckOnlinePlayableBattleLoop
  功    能：验证联机可执行战斗循环的行为。
  输入参数：reconnect：是否重连。
  返 回 值：无。
  说    明：处理过程中调用 StartOnlineAdventure、EnterFirstOnlineBattle、host.AdventureView。
 ***************************************************************************/
void CheckOnlinePlayableBattleLoop(bool reconnect) {
  using namespace cts::battle;
  TestLobby host;
  TestLobby guest;
  StartOnlineAdventure(host, guest, 20261220);
  const int chosen = EnterFirstOnlineBattle(host, guest);
  const auto opening = host.AdventureView();
  RequireSharedStatistics(opening, guest.AdventureView());
  auto no_statistics = opening;
  no_statistics.statistics.reset();
  auto oversized = network::EncodeOnlineAdventureView(no_statistics);
  constexpr auto invalid_size = cts::content::kMaxStatisticsBytes + 1;
  for (unsigned i = 0; i < 4; ++i) {
    oversized[oversized.size() - 4 + i] =
        static_cast<std::uint8_t>(invalid_size >> (8 * i));
  }
  oversized.resize(oversized.size() + invalid_size);
  network::OnlineAdventureView invalid_view;
  Require(!network::DecodeOnlineAdventureView(oversized, invalid_view),
          "Oversized online recap payload must be rejected");

  const auto before_restart_host = host.HostClient()->latestSnapshot();
  Require(before_restart_host.has_value(),
          "Initial online battle snapshot missing");
  const auto* guest_session = guest.GuestClient()->Session();
  Require(
      guest_session && guest_session->CurrentBattleMap().has_value(),
      "The room map must still be available after character and Ancient selection");
#ifdef NDEBUG
  Require(!host.DebugWinAdventureBattle() &&
              !host.HostClient()->latestSnapshot()->outcome,
          "Release must not expose the host's debug victory shortcut");
#endif
  const auto old_battle = before_restart_host->stamp.battle;
  Require(opening.statistics->active &&
              opening.statistics->active->id == old_battle &&
              opening.statistics->active->rounds == 1 &&
              opening.statistics->fights.empty(),
          "Opening recap must contain only the current fight");

  auto& guest_client = *guest.GuestClient();
  const auto guest_opening = guest_client.latestSnapshot().value();
  const auto& guest_hand = guest_opening.players.at(1).hand;
  const auto strike_id =
      cts::content::CardId(cts::content::CardPool::Silent, 1);
  const auto strike = std::find_if(
      guest_hand.begin(), guest_hand.end(),
      [strike_id](const auto& card) { return card.definition == strike_id; });
  Require(strike != guest_hand.end(),
          "Seeded opening must contain a guest Strike");
  const auto enemy = guest_opening.enemies.at(0).combatant;
  Require(guest_client.submit(guest_opening.stamp,
                              PlayCardCommand{strike->id, {enemy.id}}) !=
              CommandId{},
          "Unable to submit guest Strike");
  Pump(host, guest, [&] {
    const auto frame = guest_client.latestSnapshot();
    const auto recap = guest.AdventureView();
    return frame && frame->stamp.version > guest_opening.stamp.version &&
           recap.revision > opening.revision &&
           recap.revision == host.AdventureView().revision;
  });
  const auto after_play = host.AdventureView();
  RequireSharedStatistics(after_play, guest.AdventureView());
  const auto hit = guest_client.latestSnapshot()->enemies.at(0).combatant;
  const auto dealt = static_cast<std::uint64_t>(enemy.hp - hit.hp);
  const auto absorbed = static_cast<std::uint64_t>(enemy.block - hit.block);
  const auto& guest_statistics = after_play.statistics->seats[1];
  // 钻头机器人开场格挡可完全吸收初始打击。
  Require(
      dealt + absorbed > 0 && after_play.statistics->active &&
          after_play.statistics->fights.empty() &&
          after_play.statistics->active->seats[0].plays == 0 &&
          after_play.statistics->active->seats[1].plays == 1 &&
          after_play.statistics->active->seats[1].damage == dealt &&
          guest_statistics.totals.plays == 1 &&
          guest_statistics.totals.damage == dealt &&
          guest_statistics.totals.enemyBlock == absorbed &&
          guest_statistics.cards.size() == 1 &&
          guest_statistics.cards.front().card.definition == strike_id &&
          guest_statistics.cards.front().plays == 1,
      "A real guest TCP play did not update the correct seat and card in both live recaps");
  host.Poll();
  guest.Poll();
  Require(host.AdventureView().revision == after_play.revision &&
              guest.AdventureView().revision == after_play.revision,
          "An unchanged frame must not publish another recap revision");

  if (reconnect) {
    // 释放传输连接，保留大厅中用于重连的房间地址和访客状态。
    {
      auto disconnected = std::move(*guest.GuestClient()->Session());
      Require(disconnected.Connected(), "Guest was already disconnected");
    }
    Pump(host, guest, [&] {
      return guest.GuestDisconnected() && !host.Host()->GuestJoined() &&
             host.Host()->PendingRestoredBattle().has_value();
    });
    Require(guest.ReconnectGuest(),
            "Guest could not reconnect to the same lobby");
    Pump(host, guest,
         [&] { return guest.GuestJoined() && host.Host()->GuestJoined(); });
    Require(guest.GuestClient()->Self() == protocol::kGuestPlayer,
            "Reconnected guest changed seats");
  } else {
    Require(host.RestartAdventureBattle(), "Host reset battle (SL) failed");
  }
  Pump(host, guest, [&] {
    const auto host_snapshot = host.HostClient()->latestSnapshot();
    const auto guest_snapshot = guest.GuestClient()->latestSnapshot();
    return host_snapshot && guest_snapshot &&
           host_snapshot->stamp.battle != old_battle &&
           host_snapshot->stamp.battle == guest_snapshot->stamp.battle &&
           host_snapshot->stamp.version == 1 &&
           host_snapshot->stamp.round == 1 && host.HostBattleStarted() &&
           guest.GuestBattleStarted() &&
           guest.AdventureView().revision == host.AdventureView().revision;
  });
  const auto restarted_host = host.HostClient()->latestSnapshot();
  const auto restarted_guest = guest.GuestClient()->latestSnapshot();
  Require(restarted_host && restarted_guest &&
              restarted_host->players.size() ==
                  before_restart_host->players.size() &&
              restarted_host->players[0].combatant.hp ==
                  before_restart_host->players[0].combatant.hp &&
              restarted_host->players[0].hand.size() == 5 &&
              restarted_guest->players[0].hand.size() == 5,
          "Restarted battle did not restore the opening snapshot");
  if (reconnect) {
    Require(restarted_host->stamp.battle ==
                BattleId{static_cast<std::uint64_t>(old_battle) + 1},
            "Reconnect did not advance the battle ID");
    Require(!guest.GuestClient()->Session()->CurrentBattleMap()->nodes.empty(),
            "Reconnect did not restore the battle map");
  }
  const auto restart = host.AdventureView();
  RequireSharedStatistics(restart, guest.AdventureView());
  Require(
      restart.statistics->id == opening.statistics->id &&
          restart.statistics->active &&
          restart.statistics->active->id == restarted_host->stamp.battle &&
          restart.statistics->active->rounds == 1 &&
          restart.statistics->fights.empty() &&
          restart.statistics->seats[1].totals.plays == 0 &&
          restart.statistics->seats[1].totals.damage == 0 &&
          restart.statistics->seats[1].cards.empty(),
      "Restart leaked provisional damage or card usage from the cancelled attempt");

  auto host_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*host.HostClient()),
      cts::battle::PlayerId{1});
  auto guest_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*guest.GuestClient()),
      cts::battle::PlayerId{2});
  Require(DriveBattle(host, guest, *host_facade, *guest_facade),
          "Automated online battle did not finish");
  const auto snapshot = host.HostClient()->latestSnapshot();
  Require(snapshot && snapshot->outcome.has_value(), "Battle outcome missing");
  Require(*snapshot->outcome == cts::battle::BattleOutcome::Victory,
          "Automated starter battle was not won");
  Pump(host, guest, [&] {
    return host.AdventureView().phase !=
               network::OnlineAdventurePhase::Battle &&
           guest.AdventureView().phase == host.AdventureView().phase &&
           guest.AdventureView().revision == host.AdventureView().revision;
  });
  const auto settled = host.AdventureView();
  RequireSharedStatistics(settled, guest.AdventureView());
  Require(
      !host.Host()->Completed() &&
          host.HostRoomState().phase == protocol::RoomPhase::Lobby &&
          guest.HasGuestSave() && !settled.statistics->active &&
          !settled.statistics->outcome &&
          settled.statistics->fights.size() == 1 &&
          settled.statistics->fights.front().id ==
              restarted_host->stamp.battle &&
          settled.statistics->fights.front().outcome == BattleOutcome::Victory,
      "Settlement must commit only the winning attempt, without ending the run or clearing the guest save");
  for (std::size_t i = 0; i < settled.statistics->seats.size(); ++i) {
    const auto& contribution = settled.statistics->fights.front().seats.at(i);
    const auto& total = settled.statistics->seats[i].totals;
    Require(
        total.plays > 0 && contribution.plays == total.plays &&
            contribution.damage == total.damage,
        "Settled fight contribution was lost, added twice, or assigned to the opposite seat");
  }
  for (int step = 0; step < 8; ++step) {
    const auto current = host.AdventureView();
    if (current.phase == network::OnlineAdventurePhase::Map ||
        current.phase == network::OnlineAdventurePhase::Defeat ||
        current.phase == network::OnlineAdventurePhase::Finished) {
      break;
    }
    if (current.phase == network::OnlineAdventurePhase::RewardCards) {
      for (int seat = 0; seat < 2; ++seat) {
        if (current.players[static_cast<std::size_t>(seat)].done) continue;
        network::OnlineAdventureAction pick;
        pick.type = network::OnlineAdventureActionType::ChooseCard;
        pick.arg = current.players[static_cast<std::size_t>(seat)].cards.empty()
                       ? -1
                       : 0;
        pick.arg2 =
            current.players[static_cast<std::size_t>(seat)].rewardCardGroup;
        Require(seat == 0 ? host.SubmitAdventureAction(pick)
                          : guest.SubmitAdventureAction(pick),
                "Reward card action failed");
      }
    } else if (current.phase == network::OnlineAdventurePhase::RewardPotion) {
      for (std::size_t i = 0; i < current.players.size(); ++i) {
        if (current.players[i].done) continue;
        Require((i == 0 ? host : guest)
                    .SubmitAdventureAction(PotionAction(
                        network::OnlineAdventureActionType::ChoosePotionReward,
                        current.players[i], -2)),
                "TCP battle potion action failed");
      }
    }
    Pump(host, guest, [&] {
      return host.AdventureView().revision > current.revision &&
             guest.AdventureView().revision == host.AdventureView().revision;
    });
  }
  const auto view = host.AdventureView();
  Require(view.phase == network::OnlineAdventurePhase::Map,
          "Adventure did not return to map after reward");
  Require(view.current == chosen && !view.available.empty(),
          "Adventure did not advance past the cleared floor");
  for (const int id : view.available) {
    for (const auto& node : view.nodes) {
      if (node.id == id) {
        Require(node.floor > view.floor,
                "Next map choices are not on a later floor");
      }
    }
  }
  const auto nodes_after = view.nodes;
  const bool cleared = std::any_of(
      nodes_after.begin(), nodes_after.end(),
      [&](const auto& node) { return node.id == chosen && node.visited; });
  Require(cleared, "Cleared map node not marked visited");

  // 冲突路线：双方各选不同节点，结果必须是二者之一且两端一致。
  Require(view.available.size() >= 2,
          "Need two available nodes to test route conflict");
  const int host_pick = view.available[0];
  const int guest_pick = view.available[1];
  const std::uint64_t before_conflict = view.revision;
  const network::OnlineAdventureAction host_vote{
      network::OnlineAdventureActionType::MapVote, host_pick};
  const network::OnlineAdventureAction guest_vote{
      network::OnlineAdventureActionType::MapVote, guest_pick};
  Require(host.SubmitAdventureAction(host_vote), "Host conflict vote failed");
  Require(guest.SubmitAdventureAction(guest_vote),
          "Guest conflict vote failed");
  Pump(host, guest, [&] {
    return host.AdventureView().revision > before_conflict &&
           host.AdventureView().phase != network::OnlineAdventurePhase::Map &&
           host.AdventureView().phase !=
               network::OnlineAdventurePhase::RouteDraw &&
           guest.AdventureView().revision == host.AdventureView().revision;
  });
  const auto conflict_view = host.AdventureView();
  Require(
      conflict_view.current == host_pick || conflict_view.current == guest_pick,
      "Route conflict chose a node nobody voted for");
  Require(guest.AdventureView().current == conflict_view.current,
          "Route conflict mismatch between host and guest");
  host.StopHost();
  std::cout
      << "[PASS] OnlineLobby: automated battle, reward, map advance and route conflict\n";
}

/***************************************************************************
  类型名称：OnlineReplayDirectory
  功    能：标识联机回放目录这一分支。
  说    明：继承 OnlineTestDirectory。
 ***************************************************************************/
struct OnlineReplayDirectory : OnlineTestDirectory {
  /***************************************************************************
    函数名称：~OnlineReplayDirectory
    功    能：结束 OnlineReplayDirectory 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 cts::records::FlushReplayWrites。
   ***************************************************************************/
  ~OnlineReplayDirectory() { cts::records::FlushReplayWrites(); }
};

/***************************************************************************
  类型名称：OnlineReplayTrace
  功    能：保存联机回放跟踪相关的尝试、begins、战斗。
  说    明：包含 attempt、begins、battle、valid、hostSeen 等字段。
 ***************************************************************************/
struct OnlineReplayTrace {
  std::uint64_t attempt = 0;
  unsigned begins = 0, aborts = 0, completes = 0;
  cts::battle::BattleId battle{};
  bool valid = true;
  bool hostSeen = false, guestSeen = false;
  std::optional<cts::battle::BattleOutcome> terminal;
};

/***************************************************************************
  类型名称：OnlineReplaySpy
  功    能：保存联机回放观察器相关的录制器。
  说    明：继承 cts::content::ReplayCapture，
            实现 Begin、Observe、Complete。
 ***************************************************************************/
class OnlineReplaySpy final : public cts::content::ReplayCapture {
 public:
  /***************************************************************************
    函数名称：OnlineReplaySpy
    功    能：初始化 OnlineReplaySpy 对象，接收跟踪、路径。
    输入参数：trace：跟踪；path：目标文件路径。
    返 回 值：无。
    说    明：由 OnlineReplaySpy 提供，使用当前实例的状态。
   ***************************************************************************/
  OnlineReplaySpy(OnlineReplayTrace& trace, const std::filesystem::path& path)
      : trace_(trace), recorder_(cts::records::MakeReplayRecorder(path)) {}

  /***************************************************************************
    函数名称：Begin
    功    能：初始化当前测试场景。
    输入参数：runId：本局冒险编号；fight：关联的战斗记录；setup：本场战斗的入场配置。
    返 回 值：无。
    说    明：处理过程中调用 recorder_->Begin。
   ***************************************************************************/
  void Begin(const std::string& runId,
             const cts::content::FightStatistics& fight,
             const cts::battle::BattleSetup& setup) noexcept override {
    ++trace_.begins;
    trace_.battle = fight.id;
    trace_.valid &= !runId.empty() && setup.battle == fight.id &&
                    setup.enemyHitsAllPlayers && setup.players.size() == 2;
    trace_.hostSeen = trace_.guestSeen = false;
    trace_.terminal.reset();
    recorder_->Begin(runId, fight, setup);
  }

  /***************************************************************************
    函数名称：Observe
    功    能：记录测试接收到的战斗更新。
    输入参数：frame：当前状态帧；command：待提交的战斗操作。
    返 回 值：无。
    说    明：处理过程中调用 recorder_->Observe。
   ***************************************************************************/
  void Observe(const cts::battle::BattleFrame& frame,
               const cts::battle::CommandEnvelope* command) noexcept override {
    trace_.valid &= frame.snapshot.stamp.battle == trace_.battle;
    if (command) {
      trace_.hostSeen |= command->claimedPlayer == cts::battle::PlayerId{1};
      trace_.guestSeen |= command->claimedPlayer == cts::battle::PlayerId{2};
    }
    trace_.terminal = frame.snapshot.outcome;
    recorder_->Observe(frame, command);
  }

  /***************************************************************************
    函数名称：Complete
    功    能：结束测试记录并返回结果。
    输入参数：outcome：战斗胜负。
    返 回 值：完成。
    说    明：处理过程中调用 recorder_->Complete。
   ***************************************************************************/
  std::uint64_t Complete(cts::battle::BattleOutcome outcome) noexcept override {
    ++trace_.completes;
    trace_.valid &= trace_.terminal == outcome;
    trace_.attempt = recorder_->Complete(outcome);
    return trace_.attempt;
  }

  /***************************************************************************
    函数名称：Abort
    功    能：中止当前测试记录。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 recorder_->Abort。
   ***************************************************************************/
  void Abort() noexcept override {
    ++trace_.aborts;
    recorder_->Abort();
  }

 private:
  OnlineReplayTrace& trace_;
  std::unique_ptr<cts::content::ReplayCapture> recorder_;
};

/***************************************************************************
  函数名称：CheckOnlineDefeatStatistics
  功    能：验证联机战败统计的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 host.SetTerminalHistorySink、guest.SetTerminalHistorySink、host.SetReplayRecorderFactory。
 ***************************************************************************/
void CheckOnlineDefeatStatistics() {
  using namespace cts::battle;
  const OnlineReplayDirectory directory;
  OnlineReplayTrace trace;
  unsigned factories = 0;
  std::vector<cts::content::RunStatistics> host_history, guest_history;
  TestLobby host;
  TestLobby guest;
  host.SetTerminalHistorySink([&](const auto& stats) {
    Require(host.AdventureView().phase == network::OnlineAdventurePhase::Defeat,
            "Host sink ran before the settled phase was visible");
    host_history.push_back(stats);
  });
  guest.SetTerminalHistorySink([&](const auto& stats) {
    Require(
        guest.AdventureView().phase == network::OnlineAdventurePhase::Defeat &&
            guest.HasGuestSave(),
        "Guest must accept and archive the terminal view before clearing its reconnect save");
    guest_history.push_back(stats);
  });
  host.SetReplayRecorderFactory([&] {
    ++factories;
    return std::make_unique<OnlineReplaySpy>(trace, directory.path);
  });
  StartOnlineAdventure(host, guest, 20261220);
  EnterFirstOnlineBattle(host, guest);
  const auto first = host.HostClient()->latestSnapshot().value().stamp.battle;
  Require(factories == 1 && trace.begins == 1 && trace.battle == first,
          "Host setup did not install the recorder for the TCP battle");
  guest.LeaveGuest();
  Pump(host, guest, [&] {
    return !host.Host()->GuestJoined() && host.Host()->PendingRestoredBattle();
  });
  Require(
      trace.aborts == 1 && trace.completes == 0 &&
          host.HostRun()->Statistics().fights.empty() &&
          !host.FinishAdventureBattle() && host_history.empty() &&
          guest_history.empty(),
      "Disconnect did not invalidate the old attempt, or it archived a withdrawal");
  Require(
      guest.HasGuestSave() &&
          guest.JoinDirect("127.0.0.1", host.HostTcpPort(), host.HostRoomId()),
      "Could not reconnect to the same TCP room with the saved seat");
  Pump(host, guest,
       [&] { return host.HostBattleStarted() && guest.GuestBattleStarted(); });
  Require(
      guest.GuestClient()->JoinResumed() && trace.begins == 2 &&
          trace.battle != first && trace.aborts == 1 && factories == 1,
      "Recovery must auto-ready the reserved guest and reuse the host recorder for a fresh attempt");
  const auto guest_snapshot = guest.GuestClient()->latestSnapshot().value();
  const auto& hand = guest_snapshot.players[1].hand;
  const auto defend_id =
      cts::content::CardId(cts::content::CardPool::Silent, 2);
  const auto defend = std::find_if(
      hand.begin(), hand.end(),
      [=](const auto& card) { return card.definition == defend_id; });
  Require(defend != hand.end() &&
              guest.GuestClient()->submit(guest_snapshot.stamp,
                                          PlayCardCommand{defend->id, {}}) !=
                  CommandId{},
          "Rejoined guest could not play a card from its private hand");
  Pump(host, guest, [&] {
    return guest.GuestClient()->latestSnapshot()->stamp.version >
           guest_snapshot.stamp.version;
  });
  auto inconsistent = host.AdventureView();
  inconsistent.phase = network::OnlineAdventurePhase::Defeat;
  inconsistent.defeated = true;
  Require(host.Host()->SendAdventureState(
              inconsistent.revision,
              network::EncodeOnlineAdventureView(inconsistent)),
          "Could not send the uncommitted terminal-phase fixture");
  Pump(host, guest,
       [&] { return guest.AdventureView().phase == inconsistent.phase; });
  Require(
      guest_history.empty() && guest.HasGuestSave(),
      "An active fight disguised as a terminal phase must neither archive nor clear the reconnect save");
  // 触发实际失败前恢复实时视图。
  const auto live = host.AdventureView();
  Require(host.Host()->SendAdventureState(
              live.revision, network::EncodeOnlineAdventureView(live)),
          "Could not resend the live view");
  Pump(host, guest, [&] { return guest.AdventureView().phase == live.phase; });

  cocosthespire::BattleFacadeAdapter host_facade(
      std::make_unique<cocosthespire::OnlineBattleView>(*host.HostClient()),
      PlayerId{1});
  cocosthespire::BattleFacadeAdapter guest_facade(
      std::make_unique<cocosthespire::OnlineBattleView>(*guest.GuestClient()),
      PlayerId{2});
  Require(DriveBattle(host, guest, host_facade, guest_facade, true, false),
          "Passing both turns in the seeded TCP battle must reach defeat");
  const auto final_frame = host.HostClient()->latestSnapshot().value();
  Require(
      final_frame.outcome == BattleOutcome::Defeat &&
          guest.GuestClient()->latestSnapshot()->outcome ==
              BattleOutcome::Defeat &&
          guest.AdventureView().phase ==
              network::OnlineAdventurePhase::Battle &&
          host.HostRoomState().phase == protocol::RoomPhase::Lobby &&
          !host.Host()->Completed() && guest.HasGuestSave() &&
          host_history.empty() && guest_history.empty() && trace.completes == 0,
      "A final battle frame must return the session to Lobby without completing or archiving the run by itself");
  Pump(host, guest, [&] {
    const auto remote = guest.AdventureView();
    return remote.phase == network::OnlineAdventurePhase::Defeat &&
           remote.revision == host.AdventureView().revision;
  });
  const auto terminal = host.AdventureView();
  const auto remote = guest.AdventureView();
  RequireSharedStatistics(terminal, remote);
  Require(
      host_history.size() == 1 && guest_history.size() == 1 &&
          host_history[0].id == guest_history[0].id &&
          host_history[0].seed == 0 &&
          host_history[0].fights.at(0).id == final_frame.stamp.battle &&
          host_history[0].fights.at(0).replayAttempt == trace.attempt &&
          guest_history[0].fights.at(0).replayAttempt == 0 &&
          cts::content::EncodeRunStatistics(
              host_history[0],
              cts::content::RunStatisticsEncoding::OnlineProjection) ==
              cts::content::EncodeRunStatistics(
                  guest_history[0],
                  cts::content::RunStatisticsEncoding::OnlineProjection),
      "The TCP sinks must receive the same stable run, with the replay key only on the host");
  Require(
      host.FinishAdventureBattle() && host.FinishAdventureBattle() &&
          host.AdventureView().revision == terminal.revision &&
          host_history.size() == 1 && trace.valid && trace.hostSeen &&
          trace.guestSeen && trace.completes == 1 && trace.aborts == 1 &&
          terminal.statistics->fights.size() == 1 &&
          remote.statistics->fights.size() == 1 && trace.attempt != 0 &&
          terminal.statistics->fights[0].replayAttempt == trace.attempt &&
          remote.statistics->fights[0].replayAttempt == 0,
      "Compatibility calls must acknowledge the result without recording again");
  cts::records::FlushReplayWrites();
  const auto replay =
      cts::records::LoadReplay(directory.path, terminal.statistics->id,
                               final_frame.stamp.battle, trace.attempt);
  Require(
      replay.status == cts::records::ReplayStatus::Ready && replay.record &&
          replay.record->seats.size() == 2 && !replay.record->steps.empty() &&
          replay.record->steps.back().frame.snapshot.outcome ==
              protocol::BattleOutcome::Defeat,
      "Host did not persist the restarted TCP battle through the terminal frame");
  const auto& steps = replay.record->steps;
  Require(!steps.front().frame.snapshot.players[0].hand.empty() &&
              steps.front().handCounts[1] == hand.size() &&
              steps.front().handCounts[1] > 0,
          "Replay must keep the host hand and a nonempty guest hand count");
  bool guestPlay = false;
  for (const auto& step : steps) {
    Require(
        !step.frame.snapshot.privatePiles &&
            step.frame.snapshot.players[1].hand.empty() &&
            step.frame.snapshot.players[1].potions.empty() &&
            (!step.frame.snapshot.pendingChoice ||
             step.frame.snapshot.pendingChoice->owner !=
                 protocol::kGuestPlayer),
        "Recorder exposed guest hand, potions, pending choices or pile order");
    for (const auto& event : step.frame.events) {
      if (const auto* played =
              std::get_if<protocol::CardPlayedEvent>(&event.data);
          played && played->player == protocol::kGuestPlayer) {
        guestPlay = true;
        Require(played->card.id == protocol::CardInstanceId{},
                "Guest public play leaked its private card ID");
      }
    }
  }
  Require(guestPlay, "Replay did not show the guest's publicly played card");
  const auto files = std::count_if(
      std::filesystem::directory_iterator(directory.path),
      std::filesystem::directory_iterator{},
      [](const auto& file) { return file.path().extension() == ".ctsreplay"; });
  Require(files == 1, "Disconnected attempt left an extra replay on disk");
  Require(
      terminal.defeated &&
          terminal.statistics->outcome == BattleOutcome::Defeat &&
          !terminal.statistics->active &&
          terminal.statistics->fights.size() == 1 &&
          terminal.statistics->fights.front().id == final_frame.stamp.battle &&
          terminal.statistics->fights.front().outcome ==
              BattleOutcome::Defeat &&
          terminal.statistics->fights.front().rounds == final_frame.stamp.round,
      "Both online result views must retain the settled defeat");
  for (std::size_t i = 0; i < terminal.statistics->seats.size(); ++i) {
    const auto& contribution = terminal.statistics->fights.front().seats.at(i);
    Require(
        contribution.taken > 0 && contribution.downs == 1 &&
            terminal.statistics->seats[i].totals.taken == contribution.taken,
        "Terminal recap is missing a defeated seat's actual HP loss or down");
  }
  Require(
      host.Host()->Completed() && !guest.HasGuestSave(),
      "Settled defeat must retire the room and the connected guest's reconnect save");
  // 即使主动离开终局界面也不得回滚冒险。
  Require(guest.GuestClient()->LeaveRoom(protocol::LeaveRoomReason::Left),
          "Could not leave the completed room");
  Pump(host, guest,
       [&] { return !host.Host()->GuestJoined() && !guest.GuestConnected(); });
  Require(
      !host.Host()->Resumable() &&
          host.AdventureView().revision == terminal.revision &&
          host.AdventureView().phase == terminal.phase &&
          host_history.size() == 1 && guest_history.size() == 1 &&
          trace.completes == 1,
      "Leaving a completed room must preserve the settled result without recording again");
  TestLobby late_guest;
  unsigned late_history = 0;
  late_guest.SetTerminalHistorySink([&](const auto&) { ++late_history; });
  Require(
      late_guest.JoinDirect("127.0.0.1", host.HostTcpPort(), host.HostRoomId()),
      "Could not connect a fresh client to check the completed-room response");
  Pump(host, late_guest, [&] {
    return late_guest.GuestRejectReason() ==
           protocol::JoinRejectReason::RoomCompleted;
  });
  Require(
      !late_guest.GuestJoined() && !late_guest.GuestAdventureStarted() &&
          late_history == 0,
      "A completed room must reject fresh clients instead of replaying the terminal view");
  std::cout
      << "[PASS] OnlineLobby: settled defeat with both recap seats over TCP\n";
}

/***************************************************************************
  函数名称：CheckSavedBattleResumeAndCompletion
  功    能：验证已保存战斗恢复与完成的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckSavedBattleResumeAndCompletion() {
  using namespace cts::battle;
  /***************************************************************************
    类型名称：Phase
    功    能：为阶段定义类型别名。
    说    明：对应 network::OnlineAdventurePhase，用于测试中的阶段。
   ***************************************************************************/
  using Phase = network::OnlineAdventurePhase;
  TestLobby host, guest;
  StartOnlineAdventure(host, guest, 20261220);
  const int room_entry = EnterFirstOnlineBattle(host, guest);
  const auto run = host.Host()->RunId();
  const auto first_battle = host.HostActiveBattle();
  const auto first_frame = host.HostClient()->latestSnapshot().value();
  Require(guest.HasGuestSave() && host.SaveHostAndQuit() && host.HasHostSave(),
          "Saving during a battle did not retain both sides' resume state");
  Pump(host, guest, [&] { return guest.GuestDisconnected(); });
  guest.Poll();
  Require(
      guest.GuestRoomPaused() && guest.HasGuestSave() &&
          guest.LastError() == "房主已保存并退出，房间暂时关闭",
      "EOF must not replace the saved-and-paused notice or clear the reconnect save");

  Require(
      host.RestoreHostFromSave(HostConfig()) && host.Host()->RunId() == run &&
          host.Host()->Resumable() && host.Host()->PendingRestoredBattle() &&
          host.Host()->PendingRestoredBattle() != first_battle,
      "Restoring a battle must reserve the guest seat and arm a fresh fight");
  // 即使旧 TCP 端口恢复失败，发现消息仍携带局号。
  guest.LeaveGuest();
  Require(guest.StartDiscovery("访客", GuestConfig(host.HostDiscoveryPort())),
          "Could not discover the restored room");
  Pump(host, guest, [&] { return !guest.Rooms().empty(); }, true);
  const auto room = guest.Rooms().front();
  Require(room.runId == run && room.resumable && guest.JoinRoom(room),
          "Discovery must resume the original saved run");
  Pump(host, guest, [&] {
    return host.HostBattleStarted() && guest.GuestBattleStarted() &&
           guest.AdventureView().phase == Phase::Battle &&
           guest.AdventureView().current == room_entry;
  });
  Require(
      guest.GuestClient()->JoinResumed() && !guest.GuestRoomPaused() &&
          host.HostActiveBattle() != first_battle,
      "The resumed guest must auto-ready into a new battle at the saved room entry");

  auto& local = *host.HostClient();
  auto& remote = *guest.GuestClient();
  const auto opening = remote.latestSnapshot().value();
  Require(opening.enemies.size() == first_frame.enemies.size(),
          "Restored enemy lineup changed");
  for (std::size_t i = 0; i < opening.enemies.size(); ++i) {
    const auto& before = first_frame.enemies[i].combatant;
    const auto& after = opening.enemies[i].combatant;
    Require(
        before.hp == after.hp && before.maxHp == after.maxHp &&
            before.block == after.block,
        "Restoring a saved fight must reproduce the same scaled opening HP and Block");
  }
  std::optional<BattleFrame> guestFrame;
  const auto submit = [&](network::OnlineBattleClient& client,
                          BattleCommand command) {
    const auto before = client.latestSnapshot().value();
    guestFrame.reset();
    Require(client.submit(before.stamp, std::move(command)) != CommandId{},
            "Could not send command to restored TCP battle");
    // 此处暂停房主冒险流程轮询，下方单独验证结算。
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(5);
    do {
      local.Poll();
      guest.Poll();
      const auto a = local.latestSnapshot();
      for (auto& update : remote.pollUpdates()) {
        if (update.frame &&
            update.frame->snapshot.stamp.battle == opening.stamp.battle &&
            update.frame->snapshot.stamp.version == before.stamp.version + 1) {
          guestFrame = std::move(update.frame);
        }
      }
      if (a && guestFrame && a->stamp.battle == opening.stamp.battle &&
          a->stamp.round == guestFrame->snapshot.stamp.round &&
          a->stamp.version == guestFrame->snapshot.stamp.version) {
        const auto& b = guestFrame->snapshot;
        for (std::size_t i = 0; i < a->players.size(); ++i) {
          Require(a->players[i].combatant.hp == b.players.at(i).combatant.hp &&
                      a->players[i].combatant.block ==
                          b.players.at(i).combatant.block,
                  "Restored battle HP or Block differs between the TCP seats");
        }
        return b;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    } while (std::chrono::steady_clock::now() < deadline);
    throw std::runtime_error("Restored TCP battle command did not synchronize");
  };
  const auto target = [](const EnemyView& enemy, EntityId seat) {
    return enemy.intent && std::count(enemy.intent->targets.begin(),
                                      enemy.intent->targets.end(), seat) == 1;
  };
  const auto isAttack = [](const EnemyView& enemy) {
    return enemy.intent &&
           std::any_of(enemy.intent->previews.begin(),
                       enemy.intent->previews.end(), [](const auto& effect) {
                         return effect.kind == IntentKind::Attack;
                       });
  };
  auto attackRound = opening;
  // 钻头机器人开场获得格挡和力量，首招不攻击。
  for (int i = 0; i < 3 && std::none_of(attackRound.enemies.begin(),
                                        attackRound.enemies.end(), isAttack);
       ++i) {
    submit(local, EndTurnCommand{});
    attackRound = submit(remote, EndTurnCommand{});
  }
  Require(std::any_of(attackRound.enemies.begin(), attackRound.enemies.end(),
                      isAttack),
          "Restored encounter did not reach an enemy attack");
  for (const auto& enemy : attackRound.enemies) {
    if (!isAttack(enemy)) continue;
    Require(enemy.intent->targets.size() == 2 &&
                target(enemy, attackRound.players[0].combatant.id) &&
                target(enemy, attackRound.players[1].combatant.id),
            "Restored enemy attack intent must list both living seats once");
  }
  const auto defend_id =
      cts::content::CardId(cts::content::CardPool::Silent, 2);
  const auto& hand = attackRound.players.at(1).hand;
  const auto defend = std::find_if(
      hand.begin(), hand.end(),
      [defend_id](const auto& card) { return card.definition == defend_id; });
  Require(defend != hand.end(),
          "Restored guest starter hand is missing Defend");
  const auto protectedRound = submit(remote, PlayCardCommand{defend->id, {}});
  Require(
      protectedRound.players[1].combatant.block >
          protectedRound.players[0].combatant.block,
      "Guest's Defend did not give the restored seats different mitigation");
  submit(local, EndTurnCommand{});
  auto state = submit(remote, EndTurnCommand{});
  const int hostLoss =
      attackRound.players[0].combatant.hp - state.players[0].combatant.hp;
  const int guestLoss =
      attackRound.players[1].combatant.hp - state.players[1].combatant.hp;
  const auto totals = [&](EntityId target) {
    int lost = 0, absorbed = 0;
    for (const auto& event : guestFrame->events) {
      const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
      if (hit && hit->target == target && hit->kind == DamageKind::Attack) {
        lost += hit->hpLost;
        absorbed += hit->blockAbsorbed;
      }
    }
    return std::pair{lost, absorbed};
  };
  const auto [hostDamage, hostBlocked] = totals(state.players[0].combatant.id);
  const auto [guestDamage, guestBlocked] =
      totals(state.players[1].combatant.id);
  Require(
      state.stamp.round == attackRound.stamp.round + 1 &&
          hostLoss > guestLoss && hostLoss == hostDamage &&
          guestLoss == guestDamage && guestBlocked > hostBlocked &&
          hostDamage + hostBlocked == guestDamage + guestBlocked,
      "Restored enemy attacks must hit both seats and honor each seat's own Block");

  bool sawSurvivorAttack = false;
  for (int i = 0; i < 100 && !state.outcome; ++i) {
    const bool hostAlive = state.players[0].combatant.hp > 0;
    const bool guestAlive = state.players[1].combatant.hp > 0;
    if (hostAlive && guestAlive) {
      // 保护生命较高的席位直至另一席倒下，避免依赖初始生命和抽牌顺序。
      const bool protectHost =
          state.players[0].combatant.hp >= state.players[1].combatant.hp;
      const auto& defender = state.players[protectHost ? 0 : 1];
      const auto definition =
          protectHost
              ? cts::content::CardId(cts::content::CardPool::Ironclad, 2)
              : defend_id;
      const auto block = std::find_if(
          defender.hand.begin(), defender.hand.end(), [&](const auto& card) {
            return card.definition == definition &&
                   card.energyCost <= defender.energy;
          });
      if (block != defender.hand.end()) {
        network::OnlineBattleClient& client =
            protectHost ? static_cast<network::OnlineBattleClient&>(local)
                        : remote;
        submit(client, PlayCardCommand{block->id, {}});
      }
      submit(local, EndTurnCommand{});
      state = submit(remote, EndTurnCommand{});
      continue;
    }
    const auto survivor = state.players.at(hostAlive ? 0 : 1).combatant;
    bool hasAttack = false;
    for (const auto& enemy : state.enemies) {
      if (!isAttack(enemy)) continue;
      hasAttack = true;
      Require(
          enemy.intent->targets.size() == 1 && target(enemy, survivor.id),
          "After a seat goes down, attack intent must target only the survivor");
    }
    state = submit(
        hostAlive ? static_cast<network::OnlineBattleClient&>(local) : remote,
        EndTurnCommand{});
    if (hasAttack) {
      const auto& down = state.players[hostAlive ? 1 : 0].combatant;
      Require(
          totals(survivor.id).first > 0 && totals(down.id) == std::pair{0, 0} &&
              down.hp == 0,
          "A restored enemy attack did not resolve solely against the surviving seat");
      sawSurvivorAttack = true;
    }
  }
  Require(
      sawSurvivorAttack && state.outcome == BattleOutcome::Defeat &&
          host.FinishAdventureBattle() && host.Host()->Completed() &&
          !host.HasHostSave(),
      "Restored survivor coverage and explicit defeat settlement must retire the host save");
  Pump(host, guest,
       [&] { return guest.AdventureView().phase == Phase::Defeat; });
  Require(
      !guest.HasGuestSave(),
      "The resumed guest must retire its save on receiving the settled result");
}

/***************************************************************************
  函数名称：CheckStoppedAdventureDoesNotSettle
  功    能：验证已停止冒险Does不结算的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 host.SetTerminalHistorySink、guest.SetTerminalHistorySink、StartOnlineAdventure。
 ***************************************************************************/
void CheckStoppedAdventureDoesNotSettle() {
  TestLobby host;
  TestLobby guest;
  unsigned published = 0;
  host.SetTerminalHistorySink([&](const auto&) { ++published; });
  guest.SetTerminalHistorySink([&](const auto&) { ++published; });
  StartOnlineAdventure(host, guest, 20261220);
  EnterFirstOnlineBattle(host, guest);
  protocol::BattleUpdate stopped;
  stopped.stopped = protocol::BattleStopReason::InternalFault;
  host.Host()->InjectLocalUpdate(stopped);
  Pump(host, guest, [&] { return !guest.GuestClient()->ActiveBattle(); });

  // 迟到的疑似终局帧不能恢复已停止的对局。
  protocol::BattleUpdate late;
  late.frame.emplace();
  late.frame->snapshot = network::ToProtocol(host.HostRun()->Snapshot());
  late.frame->snapshot.phase = protocol::BattlePhase::Defeat;
  late.frame->snapshot.outcome = protocol::BattleOutcome::Defeat;
  host.Host()->InjectLocalUpdate(late);
  host.Poll();
  guest.Poll();
  const auto view = host.AdventureView();
  Require(
      view.phase == network::OnlineAdventurePhase::Battle && view.statistics &&
          view.statistics->fights.empty() && !view.statistics->outcome &&
          !host.FinishAdventureBattle() && published == 0,
      "Technical stop or stale terminal-looking frame incorrectly settled an adventure");
}

namespace battle = cts::battle;
namespace content = cts::content;
/***************************************************************************
  类型名称：Action
  功    能：为行为定义类型别名。
  说    明：对应 network::OnlineAdventureActionType，用于测试中的行为。
 ***************************************************************************/
using Action = network::OnlineAdventureActionType;
/***************************************************************************
  类型名称：Phase
  功    能：为阶段定义类型别名。
  说    明：对应 network::OnlineAdventurePhase，用于测试中的阶段。
 ***************************************************************************/
using Phase = network::OnlineAdventurePhase;
constexpr battle::PlayerId kHostSeat{1};
constexpr battle::PlayerId kGuestSeat{2};

/***************************************************************************
  函数名称：FixtureRoute
  功    能：取得测试环境路线。
  输入参数：types：允许的类型。
  返 回 值：本章地图及房间连接关系。
  说    明：供联机大厅相关用例使用。
 ***************************************************************************/
content::StageMap FixtureRoute(std::initializer_list<content::RoomType> types) {
  content::StageMap route;
  route.stage = 1;
  route.boss = content::StageBoss::Taotie;
  for (const auto type : types) {
    const auto index = route.nodes.size();
    if (index != 0) route.nodes.back().next.push_back(index);
    route.nodes.push_back({1, static_cast<int>(index + 1), type, {}});
  }
  return route;
}

// 仅注入冒险路线和初始席位。访客操作与视图经过正式 TCP 消息，所有状态变更由房主执行。
/***************************************************************************
  类型名称：AdventureFlowPair
  功    能：保存冒险流程配对相关的流程、房主、访客。
  说    明：通过 Submit、SubmitPotion、SendPotion 提供相关操作。
 ***************************************************************************/
class AdventureFlowPair {
 public:
  /***************************************************************************
    函数名称：AdventureFlowPair
    功    能：初始化 AdventureFlowPair 对象，接收执行、种子。
    输入参数：run：所属的冒险会话；seed：用于复现随机序列的种子。
    返 回 值：无。
    说    明：处理过程中调用 Require、host_.StartHost、HostConfig。
   ***************************************************************************/
  AdventureFlowPair(content::AdventureRun& run, std::uint64_t seed)
      : flow_(run, seed) {
    constexpr protocol::RoomId room{6790};
    Require(host_.StartHost("Campaign fixture", "Host", nullptr, room,
                            HostConfig()),
            "Campaign fixture could not open its room");
    Require(guest_.JoinDirect("127.0.0.1", host_.HostTcpPort(), room),
            "Campaign fixture could not connect its guest");
    Pump(host_, guest_,
         [&] { return host_.Host()->GuestJoined() && guest_.GuestJoined(); });
    Require(host_.ReadyHost(true) && guest_.ReadyGuest(true),
            "Campaign seats could not ready");
    Pump(host_, guest_, [&] { return host_.BothReady(); });
    host_.Host()->SetAdventureHandler([this](protocol::PlayerId player,
                                             const auto& payload) {
      network::OnlineAdventureAction action;
      Require(player == protocol::kGuestPlayer &&
                  network::DecodeOnlineAdventureAction(payload, action),
              "Campaign guest action lost its seat or could not be decoded");
      guestResult_ = flow_.Apply(network::ToBattle(player), action);
    });
    flow_.Initialize();
    Publish();
  }

  /***************************************************************************
    函数名称：Submit
    功    能：提交。
    输入参数：seat：当前席位；type：要处理的类别；arg：数值参数，默认为 -1；arg2：数值参数，默认为 -1。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Send。
   ***************************************************************************/
  bool Submit(battle::PlayerId seat, Action type, int arg = -1, int arg2 = -1) {
    return Send(seat, {type, arg, arg2, ++requestId_});
  }

  /***************************************************************************
    函数名称：SubmitPotion
    功    能：提交药水。
    输入参数：seat：当前席位；type：要处理的类别；arg：数值参数；expected：预期结果，默认为 -1。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 PotionAction、View、SendPotion。
   ***************************************************************************/
  bool SubmitPotion(battle::PlayerId seat, Action type, int arg,
                    int expected = -1) {
    auto action = PotionAction(
        type, View().players.at(seat == kHostSeat ? 0 : 1), arg, expected);
    return SendPotion(seat, action);
  }

  /***************************************************************************
    函数名称：SendPotion
    功    能：发送药水。
    输入参数：seat：当前席位；action：待执行的行为。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Send。
   ***************************************************************************/
  bool SendPotion(battle::PlayerId seat,
                  network::OnlineAdventureAction action) {
    action.requestId = ++requestId_;
    return Send(seat, action);
  }

  /***************************************************************************
    函数名称：ConfirmTargets
    功    能：确认目标集合。
    输入参数：seat：当前席位；type：要处理的类别；option：选项下标；token：用于区分本次操作的标记；
              targets：按选择顺序提供的目标集合。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Send。
   ***************************************************************************/
  bool ConfirmTargets(battle::PlayerId seat, Action type, int option, int token,
                      std::vector<std::size_t> targets) {
    return Send(seat, {type, option, token, ++requestId_, std::move(targets)});
  }

  /***************************************************************************
    函数名称：Replay
    功    能：回放。
    输入参数：seat：当前席位；type：要处理的类别；arg：数值参数；arg2：数值参数。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Send。
   ***************************************************************************/
  bool Replay(battle::PlayerId seat, Action type, int arg, int arg2) {
    return Send(seat, {type, arg, arg2, requestId_});
  }

  /***************************************************************************
    函数名称：Send
    功    能：发送。
    输入参数：seat：当前席位；action：待执行的行为。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 flow_.Apply、Require、guest_.GuestClient。
   ***************************************************************************/
  bool Send(battle::PlayerId seat,
            const network::OnlineAdventureAction& action) {
    bool accepted;
    if (seat == kHostSeat) {
      accepted = flow_.Apply(seat, action);
    } else {
      Require(seat == kGuestSeat, "Invalid campaign fixture seat");
      guestResult_.reset();
      Require(
          guest_.GuestClient()->SendAdventureAction(
              action.requestId, network::EncodeOnlineAdventureAction(action)),
          "Could not send guest campaign action");
      Pump(host_, guest_, [&] { return guestResult_.has_value(); });
      accepted = *guestResult_;
    }
    Publish();
    return accepted;
  }

  /***************************************************************************
    函数名称：View
    功    能：获取视图信息。
    输入参数：无。
    返 回 值：网络联机冒险视图。
    说    明：以 guest_.AdventureView() 为依据。
   ***************************************************************************/
  network::OnlineAdventureView View() { return guest_.AdventureView(); }

  /***************************************************************************
    函数名称：Enter
    功    能：进入冒险流程配对的操作。
    输入参数：node：当前章节的房间编号；phase：当前战斗阶段。
    返 回 值：无。
    说    明：处理过程中调用 Require、Submit、View。
   ***************************************************************************/
  void Enter(int node, Phase phase) {
    Require(Submit(kHostSeat, Action::MapVote, node) &&
                Submit(kGuestSeat, Action::MapVote, node),
            "Campaign fixture votes could not enter room");
    const auto view = View();
    Require(view.phase == phase && view.current == node,
            "Campaign fixture entered wrong room");
  }

  /***************************************************************************
    函数名称：TakePendingBattle
    功    能：取出待处理战斗。
    输入参数：无。
    返 回 值：战斗场次，通过 optional 表示结果是否存在。
    说    明：以 flow_.TakePendingBattle() 为依据。
   ***************************************************************************/
  std::optional<protocol::BattleId> TakePendingBattle() {
    return flow_.TakePendingBattle();
  }

  /***************************************************************************
    函数名称：StartBattle
    功    能：计算入场结果中的开始战斗。
    输入参数：run：所属的冒险会话；pending：当前等待的选择请求。
    返 回 值：入场校验错误或开场更新。
    说    明：处理过程中调用 run.StartBattle、network::ToBattle、flow_.BattleSeed。
   ***************************************************************************/
  battle::BattleStartResult StartBattle(content::AdventureRun& run,
                                        protocol::BattleId pending) {
    return run.StartBattle(network::ToBattle(pending),
                           flow_.BattleSeed(pending));
  }

  /***************************************************************************
    函数名称：PublishBattleFinish
    功    能：发布战斗结束。
    输入参数：settlement：本次战斗的结算信息。
    返 回 值：无。
    说    明：处理过程中调用 Require、flow_.OnBattleFinished、Publish。
   ***************************************************************************/
  void PublishBattleFinish(
      std::optional<content::BattleSettlement> settlement) {
    Require(flow_.OnBattleFinished(std::move(settlement)),
            "Could not publish campaign battle settlement");
    Publish();
  }

  /***************************************************************************
    函数名称：WinBattle
    功    能：胜利战斗。
    输入参数：run：所属的冒险会话。
    返 回 值：无。
    说    明：处理过程中调用 flow_.TakePendingBattle、Require、run.StartBattle。
   ***************************************************************************/
  void WinBattle(content::AdventureRun& run) {
    const auto pending = flow_.TakePendingBattle();
    Require(pending.has_value(), "Missing fixture battle");
    const battle::BattleId id{static_cast<std::uint64_t>(*pending)};
    Require(run.StartBattle(id, flow_.BattleSeed(*pending))
                    .update.frame.has_value() &&
                run.DebugWin(id).frame.has_value() &&
                flow_.OnBattleFinished(run.Finish()),
            "Could not settle fixture battle");
    Publish();
  }

 private:
  /***************************************************************************
    函数名称：Publish
    功    能：发布冒险流程配对的操作。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 flow_.View、network::EncodeOnlineAdventureView、Require。
   ***************************************************************************/
  void Publish() {
    const auto view = flow_.View();
    const auto encoded = network::EncodeOnlineAdventureView(view);
    Require(host_.Host()->SendAdventureState(view.revision, encoded),
            "Could not send campaign state");
    Pump(host_, guest_, [&] {
      return guest_.GuestAdventureStarted() &&
             guest_.AdventureView().revision == view.revision;
    });
    Require(
        network::EncodeOnlineAdventureView(guest_.AdventureView()) == encoded,
        "Guest campaign view differs from the authoritative view");
  }

  network::OnlineAdventureFlow flow_;
  TestLobby host_;
  TestLobby guest_;
  std::optional<bool> guestResult_;
  std::uint64_t requestId_ = 0;
};

/***************************************************************************
  函数名称：CheckPotionRewardsAndInventory
  功    能：验证药水奖励与库存的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::StarterDeck、FixtureRoute、initial.Checkpoint。
 ***************************************************************************/
void CheckPotionRewardsAndInventory() {
  using content::RoomType;
  /***************************************************************************
    类型名称：Source
    功    能：为来源定义类型别名。
    说    明：对应 content::PotionRewardSource，用于测试中的来源。
   ***************************************************************************/
  using Source = content::PotionRewardSource;
  /***************************************************************************
    类型名称：Id
    功    能：为编号定义类型别名。
    说    明：对应 content::PotionId，用于测试中的编号。
   ***************************************************************************/
  using Id = content::PotionId;
  constexpr std::uint64_t seed = 12;
  constexpr auto blood = static_cast<int>(Id::BloodPotion);
  constexpr auto juice = static_cast<int>(Id::FruitJuice);
  content::AncientResult starting{
      content::ancient::C01, content::StarterDeck(content::CardPool::Ironclad),
      55, 80};
  starting.goldBonus = 1000;
  content::AdventureRun initial(
      {{kHostSeat, content::kIroncladCharacter, starting},
       {kGuestSeat, content::kIroncladCharacter, starting}},
      FixtureRoute({RoomType::Monster, RoomType::Elite, RoomType::Shop}), seed,
      {}, {15, 15, 35, 35, 100});
  auto checkpoint = initial.Checkpoint().value();
  // 只注入初始库存，保留待测的战斗掉落与商店生成流程。
  auto& host =
      *const_cast<content::SeatAssets*>(checkpoint.resources.Assets(kHostSeat));
  auto& guest = *const_cast<content::SeatAssets*>(
      checkpoint.resources.Assets(kGuestSeat));
  const auto install = [](content::SeatAssets& seat,
                          std::initializer_list<Id> ids) {
    std::vector<battle::PotionDefinitionId> potions;
    for (const auto id : ids)
      potions.push_back(static_cast<battle::PotionDefinitionId>(id));
    Require(seat.potions.ReplaceBattleContents(potions),
            "Could not set starter potion fixture");
  };
  install(host, {Id::BloodPotion, Id::BloodPotion, Id::FruitJuice});
  install(guest, {Id::BlockPotion, Id::BlockPotion, Id::BloodPotion});
  host.QueuePotionDrop(Id::StrengthPotion, Source::Relic);
  content::AdventureRun run(std::move(checkpoint));
  AdventureFlowPair pair(run, seed);
  const auto opening = pair.View();
  Require(opening.phase == Phase::Map && opening.players[0].potionToken &&
              opening.players[1].potionToken,
          "Map inventory must carry per-seat tokens");
  const auto crossSeat =
      PotionAction(Action::DiscardAdventurePotion, opening.players[0], 0,
                   static_cast<int>(Id::BlockPotion));
  Require(
      !pair.SendPotion(kGuestSeat, crossSeat) &&
          !pair.SubmitPotion(kGuestSeat, Action::DiscardAdventurePotion, 0,
                             blood) &&
          !pair.SubmitPotion(kGuestSeat, Action::UseAdventurePotion, 0,
                             static_cast<int>(Id::BlockPotion)),
      "Host accepted another seat's token, the wrong potion ID, or a battle-only potion");
  // 即使换用新请求编号且移位后的药水相同，也不能重复执行点击。
  const auto drink =
      PotionAction(Action::UseAdventurePotion, opening.players[0], 0, blood);
  Require(
      pair.SendPotion(kHostSeat, drink) && !pair.SendPotion(kHostSeat, drink),
      "Map potion replay was accepted");
  const auto second = pair.View();
  Require(
      second.players[0].hp == 71 && second.players[0].potions.size() == 2 &&
          second.players[1].potionToken == opening.players[1].potionToken &&
          second.players[1].potions == opening.players[1].potions,
      "Map use did not heal the correct seat and invalidate only its inventory token");
  const auto preBattle =
      PotionAction(Action::DiscardAdventurePotion, second.players[1], 0,
                   static_cast<int>(Id::BlockPotion));
  auto completeCards = [&] {
    Require(pair.View().phase == Phase::RewardCards,
            "Expected card rewards before potions");
    for (int round = 0; round < 8 && pair.View().phase == Phase::RewardCards;
         ++round) {
      const auto view = pair.View();
      for (std::size_t seat = 0; seat < 2; ++seat) {
        if (view.players[seat].done) continue;
        Require(
            !view.players[seat].potionReward &&
                pair.Submit(seat == 0 ? kHostSeat : kGuestSeat,
                            Action::ChooseCard, -1,
                            view.players[seat].rewardCardGroup),
            "Potion offer appeared before both seats finished all card groups");
      }
    }
  };
  pair.Enter(0, Phase::Battle);
  Require(!pair.SendPotion(kGuestSeat, preBattle),
          "In-battle discard used a map token");
  pair.WinBattle(run);
  completeCards();
  const auto drops = pair.View();
  const auto& hostDrop = drops.players[0];
  const auto& guestDrop = drops.players[1];
  Require(
      drops.phase == Phase::RewardPotion &&
          hostDrop.potionRewardSource == Source::Battle &&
          hostDrop.potionReward ==
              static_cast<std::uint32_t>(
                  run.Resources().Assets(kHostSeat)->drops.front()) &&
          run.Resources().Assets(kHostSeat)->dropSources.front() ==
              Source::Battle &&
          guestDrop.potionRewardSource == Source::Battle &&
          hostDrop.potionReward && guestDrop.potionReward,
      "Battle rewards did not reveal the actual locked and correctly tagged drops");
  Require(
      !pair.SubmitPotion(kGuestSeat, Action::ChoosePotionReward, -1) &&
          !pair.SubmitPotion(kGuestSeat, Action::ChoosePotionReward, 8) &&
          !pair.SubmitPotion(kHostSeat, Action::ChoosePotionReward, 0),
      "Accepted a full inventory without replacement or an invalid replacement");
  const auto replace = PotionAction(Action::ChoosePotionReward, guestDrop, 1);
  Require(
      pair.SendPotion(kGuestSeat, replace) &&
          !pair.SendPotion(kGuestSeat, replace) &&
          pair.View().phase == Phase::RewardPotion &&
          pair.View().players[1].done &&
          pair.View().players[1].potions[1] == guestDrop.potionReward &&
          pair.View().players[1].potions[0] == guestDrop.potions[0] &&
          !pair.Submit(kGuestSeat, Action::MapVote, 1),
      "Guest replacement was not exact, replay-safe, and independent of host confirmation");
  Require(pair.SubmitPotion(kHostSeat, Action::ChoosePotionReward, -1) &&
              pair.View().phase == Phase::Map &&
              pair.View().players[0].potions.back() == hostDrop.potionReward &&
              run.Resources().Assets(kHostSeat)->drops ==
                  std::vector{Id::StrengthPotion},
          "Host claim did not resume the map or ate the unrelated relic queue");
  pair.Enter(1, Phase::Battle);
  pair.WinBattle(run);
  completeCards();
  Require(
      pair.View().phase == Phase::RewardPotion &&
          pair.SubmitPotion(kHostSeat, Action::ChoosePotionReward, -2) &&
          pair.SubmitPotion(kGuestSeat, Action::ChoosePotionReward, -2) &&
          pair.View().phase == Phase::RewardRelic &&
          pair.View().players[0].potions.size() == 3,
      "Skipping an elite drop must leave the full bag intact and continue to relic rewards");
  Require(pair.Submit(kHostSeat, Action::ChooseRelic, -1) &&
              pair.Submit(kGuestSeat, Action::ChooseRelic, -1),
          "Both seats must be able to leave an elite after potions and relics");
  pair.Enter(2, Phase::Shop);
  const auto shop = pair.View();
  const auto stale =
      PotionAction(Action::DiscardAdventurePotion, shop.players[1], 0,
                   static_cast<int>(shop.players[1].potions[0]));
  Require(
      pair.SubmitPotion(kHostSeat, Action::UseAdventurePotion, 1, juice) &&
          pair.View().players[0].maxHp == shop.players[0].maxHp + 5 &&
          pair.View().players[1].potionToken == shop.players[1].potionToken &&
          pair.Submit(kGuestSeat, Action::LeaveRoom) &&
          !pair.SendPotion(kGuestSeat, stale),
      "Valid shop use must update only its seat; a left guest must not discard");
  Require(pair.SubmitPotion(kHostSeat, Action::ShopBuyPotion, 0) &&
              pair.Submit(kHostSeat, Action::LeaveRoom) &&
              pair.View().phase == Phase::Map &&
              !pair.SendPotion(kGuestSeat, stale),
          "Shop completion must invalidate old shop clicks on the map");
  Require(pair.SubmitPotion(kGuestSeat, Action::DiscardAdventurePotion, 0,
                            stale.arg2) &&
              pair.View().players[1].potions.size() == 2,
          "Fresh map discard did not update its own seat");
  std::cout
      << "[PASS] Post-card potion drops, exact replacement, continuation, and stale inventory actions\n";
}

/***************************************************************************
  函数名称：CheckEventAndRelicPotionSources
  功    能：验证事件与遗物药水来源的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::StarterDeck、FixtureRoute、content::EventCatalog。
 ***************************************************************************/
void CheckEventAndRelicPotionSources() {
  using content::EventId;
  using content::RoomType;
  /***************************************************************************
    类型名称：Source
    功    能：为来源定义类型别名。
    说    明：对应 content::PotionRewardSource，用于测试中的来源。
   ***************************************************************************/
  using Source = content::PotionRewardSource;
  content::AncientResult start{
      content::ancient::C01, content::StarterDeck(content::CardPool::Ironclad),
      80, 80};
  start.goldBonus = 1000;
  const std::vector<content::AdventureSeat> seats{
      {kHostSeat, content::kIroncladCharacter, start},
      {kGuestSeat, content::kIroncladCharacter, start}};
  for (const auto eventId : {EventId::T06, EventId::T04}) {
    const auto route =
        FixtureRoute({RoomType::Campfire, RoomType::Event, RoomType::Shop});
    std::set<EventId> seen;
    for (const auto& event : content::EventCatalog())
      if (event.id != eventId) seen.insert(event.id);
    const auto nextSeed = [&]() -> std::optional<std::uint64_t> {
      for (std::uint64_t seed = 0; seed < 128; ++seed) {
        content::AdventureRun probe(seats, route, seed, seen);
        if (probe.Enter(0) &&
            probe.Camp(kHostSeat, content::CampAction::Rest) &&
            probe.Camp(kGuestSeat, content::CampAction::Rest) &&
            probe.Enter(1) && probe.Rooms().Current() &&
            probe.Rooms().Current()->id == eventId)
          return seed;
      }
      return std::nullopt;
    }();
    Require(nextSeed.has_value(), "Could not find the named event fixture");
    content::AdventureRun run(seats, route, *nextSeed, seen,
                              {15, 15, 35, 35, 100});
    AdventureFlowPair pair(run, *nextSeed);
    pair.Enter(0, Phase::Campfire);
    Require(pair.Submit(kHostSeat, Action::Camp, 0) &&
                pair.Submit(kGuestSeat, Action::Camp, 0),
            "Could not finish fixture campfire");
    pair.Enter(1, Phase::Event);
    const int choice = eventId == EventId::T06 ? 0 : 1;
    Require(pair.Submit(kHostSeat, Action::EventVote, choice) &&
                (pair.View().phase != Phase::Event ||
                 pair.Submit(kGuestSeat, Action::EventVote, choice)),
            "Could not choose the fixture event action");
    if (eventId == EventId::T06) {
      Require(pair.View().phase == Phase::Battle,
              "Escorting should start an ordinary event fight");
      pair.WinBattle(run);
      for (int step = 0; step < 8 && pair.View().phase == Phase::RewardCards;
           ++step) {
        const auto reward = pair.View();
        for (const auto& seat : reward.players)
          if (!seat.done) {
            Require(pair.Submit(battle::PlayerId{seat.player},
                                Action::ChooseCard, -1, seat.rewardCardGroup),
                    "Escorting battle card rewards could not settle");
          }
      }
      Require(!run.Rooms().Receipt(1),
              "Escorting paid event bonus before battle drops were settled");
    }
    const Source expected =
        eventId == EventId::T06 ? Source::Battle : Source::Event;
    for (int round = 0; round < (eventId == EventId::T06 ? 1 : 2); ++round) {
      const auto reward = pair.View();
      Require(
          reward.phase == Phase::RewardPotion &&
              reward.players[0].potionRewardSource == expected &&
              reward.players[1].potionRewardSource == expected,
          "Escorting normal loot and apothecary rewards must use distinct sources");
      Require(pair.SubmitPotion(kHostSeat, Action::ChoosePotionReward, -2) &&
                  pair.SubmitPotion(kGuestSeat, Action::ChoosePotionReward, -2),
              "Could not settle event potions");
    }
    Require(pair.View().phase == Phase::Map && run.Rooms().Receipt(1),
            "Event did not finish after potion settlement");
    pair.Enter(2, Phase::Shop);
  }

  const auto cauldron = content::ShopRelic(1);
  const auto route = FixtureRoute({RoomType::Shop, RoomType::Campfire});
  std::optional<std::uint64_t> fixtureSeed;
  for (std::uint64_t seed = 0; seed < 256 && !fixtureSeed; ++seed) {
    content::AdventureRun probe(seats, route, seed);
    if (!probe.Enter(0)) continue;
    const auto stock = probe.OpenRelics(kHostSeat);
    if (stock && std::any_of(stock->slots.begin(), stock->slots.end(),
                             [cauldron](const auto& slot) {
                               return slot.id == cauldron;
                             }))
      fixtureSeed = seed;
  }
  Require(fixtureSeed.has_value(), "Cauldron missing from fixture shop");
  content::AdventureRun run(seats, route, *fixtureSeed);
  AdventureFlowPair pair(run, *fixtureSeed);
  pair.Enter(0, Phase::Shop);
  const auto shop = pair.View();
  const auto& slots = shop.players[0].relicChoices;
  const auto slot =
      std::find_if(slots.begin(), slots.end(), [cauldron](const auto& item) {
        return item.id == static_cast<std::uint64_t>(cauldron);
      });
  Require(slot != slots.end() &&
              pair.Submit(kHostSeat, Action::ShopBuyRelic,
                          static_cast<int>(slot - slots.begin())),
          "Could not buy cauldron");
  const auto first =
      PotionAction(Action::ChoosePotionReward, pair.View().players[0], -2);
  for (int i = 0; i < 5; ++i) {
    const auto offer = pair.View();
    Require(offer.phase == Phase::RewardPotion &&
                offer.players[0].potionRewardSource == Source::Relic &&
                offer.players[1].done && offer.players[1].potionReward == 0 &&
                pair.SubmitPotion(kHostSeat, Action::ChoosePotionReward, -2),
            "Cauldron must reveal five relic potions to its buyer only");
    Require(!pair.SendPotion(kHostSeat, first),
            "Old cauldron action applied to another bottle");
  }
  Require(
      pair.View().phase == Phase::Shop &&
          pair.View().players[0].gold == shop.players[0].gold - slot->price &&
          run.Resources().Assets(kHostSeat)->drops.empty() &&
          pair.Submit(kHostSeat, Action::LeaveRoom) &&
          pair.Submit(kGuestSeat, Action::LeaveRoom),
      "Cauldron must resume the same shop without a second charge, then allow map progress");
  pair.Enter(1, Phase::Campfire);
  std::cout
      << "[PASS] Escort, event potion requests and shop cauldron stay in their own reward queues\n";
}

/***************************************************************************
  函数名称：CheckOnlineBossStamp
  功    能：验证联机首领状态标记的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::BossRelicId、content::CardId、seat。
 ***************************************************************************/
void CheckOnlineBossStamp() {
  constexpr std::uint64_t seed = 293;
  constexpr battle::BattleId first{901};
  const auto stamp = content::BossRelicId(content::StageBoss::Mirror, 3);
  const auto stampId = static_cast<std::uint64_t>(stamp);
  const auto strike = content::CardId(content::CardPool::Ironclad, 1);
  const auto bound = content::CardId(content::CardPool::Special, 7);
  const auto eventBase = content::CardId(content::CardPool::Event, 21);
  const auto eventNext = content::CardId(content::CardPool::Event, 22);
  auto seat = [&](battle::PlayerId player, std::size_t boundIndex) {
    auto deck = content::StarterDeck(content::CardPool::Ironclad);
    deck[boundIndex] = {bound};
    deck[2] = {strike, true};
    if (player == kGuestSeat) deck.push_back({eventBase});
    return content::AdventureSeat{
        player, content::kIroncladCharacter,
        content::AncientResult{content::ancient::C01, std::move(deck), 80, 80}};
  };
  using content::RoomType;
  content::AdventureRun run({seat(kHostSeat, 0), seat(kGuestSeat, 1)},
                            FixtureRoute({RoomType::Boss}), seed);
  Require(run.Enter(0) && run.StartBattle(first, seed).update.frame &&
              run.DebugWin(first).frame && run.Finish(),
          "Could not prepare stage one for the stamp fixture");
  /***************************************************************************
    类型名称：FirstPick
    功    能：组织首个选择的均匀索引。
    说    明：继承 battle::DecisionRandom，实现 uniformIndex。
   ***************************************************************************/
  struct FirstPick final : battle::DecisionRandom {
    /***************************************************************************
      函数名称：uniformIndex
      功    能：在指定范围内均匀抽取索引。
      输入参数：未命名参数：32 位无符号整数。
      返 回 值：大于等于零且小于 count 的索引。
      说    明：以 0 为依据。
     ***************************************************************************/
    std::uint32_t uniformIndex(std::uint32_t) override { return 0; }
  } random;
  for (const auto player : {kHostSeat, kGuestSeat}) {
    Require(run.OpenCards(first, player, random) &&
                run.ChooseCard(first, player, std::nullopt),
            "Stage one reward could not be skipped");
  }
  for (const auto player : {kHostSeat, kGuestSeat}) {
    const auto offer = run.OpenBossRelics(player);
    Require(offer && run.ChooseBossRelic(player, offer->boss, offer->relics[2]),
            "Stage one relic failed");
  }
  auto mirror = FixtureRoute({RoomType::Boss});
  mirror.stage = 2;
  mirror.boss = content::StageBoss::Mirror;
  Require(run.AdvanceStage(std::move(mirror)),
          "Could not advance to Mirror fixture");
  AdventureFlowPair pair(run, seed);
  pair.Enter(0, Phase::Battle);
  pair.WinBattle(run);
  for (int i = 0; i < 2; ++i) {
    const auto view = pair.View();
    Require(view.phase == Phase::RewardCards &&
                pair.Submit(i == 0 ? kHostSeat : kGuestSeat, Action::ChooseCard,
                            -1, view.players[i].rewardCardGroup),
            "Mirror card reward failed");
  }
  const auto before = pair.View();
  const auto& host = before.players[0];
  const auto& guest = before.players[1];
  const int eventIndex = static_cast<int>(guest.deckCards.size()) - 1;
  const auto hasTarget = [](const auto& player, std::size_t index) {
    return std::binary_search(player.bossStampTargets.begin(),
                              player.bossStampTargets.end(), index);
  };
  Require(before.phase == Phase::RewardBossRelic &&
              host.relicChoices.at(2).id == stampId &&
              guest.relicChoices.at(2).id == stampId && !hasTarget(host, 0) &&
              hasTarget(guest, 0) && hasTarget(host, 1) &&
              !hasTarget(guest, 1) && !hasTarget(host, eventIndex) &&
              hasTarget(guest, eventIndex),
          "Stamp did not sync the actual slots for each owner");
  for (const auto invalid : {-1, 1, eventIndex + 1}) {
    Require(
        !pair.Submit(kGuestSeat, Action::ChooseBossRelic, 2, invalid) &&
            network::EncodeOnlineAdventureView(pair.View()) ==
                network::EncodeOnlineAdventureView(before) &&
            !run.Resources().Assets(kGuestSeat)->relics.count(stamp),
        "Missing, out-of-range or host-only stamp slot changed the authoritative view");
  }
  auto malformed = before;
  malformed.players[1].bossStampTargets.push_back(guest.deckCards.size());
  network::OnlineAdventureView rejected;
  Require(!network::DecodeOnlineAdventureView(
              network::EncodeOnlineAdventureView(malformed), rejected),
          "Stamp view codec accepted an out-of-range target");

  const auto confirm = [&](battle::PlayerId seat, int slot, int stage,
                           std::size_t target) {
    return pair.ConfirmTargets(seat, Action::ConfirmBossRelicTargets, slot,
                               stage, {target});
  };
  Require(!confirm(kGuestSeat, 2, before.stage - 1,
                   static_cast<std::size_t>(eventIndex)) &&
              !confirm(kGuestSeat, 2, before.stage, 1) &&
              network::EncodeOnlineAdventureView(pair.View()) ==
                  network::EncodeOnlineAdventureView(before),
          "Stamp confirmation accepted a stale stage or foreign slot");
  Require(confirm(kGuestSeat, 2, before.stage,
                  static_cast<std::size_t>(eventIndex)),
          "Guest stamp target was rejected");
  const auto waiting = pair.View();
  const auto& guestAfter = waiting.players[1];
  Require(
      waiting.phase == Phase::RewardBossRelic && guestAfter.done &&
          !waiting.players[0].done && guestAfter.bossStampTargets.empty() &&
          guestAfter.deckSize == guest.deckSize + 1 &&
          guestAfter.deckCards[eventIndex].definition ==
              static_cast<std::uint32_t>(eventNext) &&
          guestAfter.deckCards.back().definition ==
              static_cast<std::uint32_t>(eventNext) &&
          !guestAfter.deckCards[eventIndex].upgraded &&
          !guestAfter.deckCards.back().upgraded &&
          waiting.players[0].deckSize == host.deckSize &&
          !pair.Replay(kGuestSeat, Action::ChooseBossRelic, 2, eventIndex) &&
          !confirm(kGuestSeat, 2, before.stage,
                   static_cast<std::size_t>(eventIndex)) &&
          network::EncodeOnlineAdventureView(pair.View()) ==
              network::EncodeOnlineAdventureView(waiting),
      "Guest stamp did not upgrade then copy exactly once, or modified the other owner");

  Require(
      confirm(kHostSeat, 2, before.stage, 1) &&
          pair.View().phase == Phase::Map && pair.View().stage == 3 &&
          !confirm(kGuestSeat, 2, before.stage,
                   static_cast<std::size_t>(eventIndex)),
      "Both owners must finish before advancing, and old actions must then fail");
  const auto& deck = run.Resources().Players()[0].deck;
  Require(
      deck.size() == host.deckCards.size() + 1 &&
          deck[1].definition == strike && deck[1].upgraded &&
          deck[2].definition == strike && deck[2].upgraded &&
          deck.back().definition == strike && deck.back().upgraded &&
          !deck[3].upgraded,
      "Host stamp did not modify only the chosen duplicate and append one copy");
  std::cout
      << "[PASS] OnlineAdventureFlow: B04-3 owner slots, real upgrades, invalid/stale and duplicate actions\n";
}

/***************************************************************************
  函数名称：CheckOnlineGeneralBossTargets
  功    能：验证联机通用首领目标集合的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::GeneralBossRelicId、FixtureRoute、seat。
 ***************************************************************************/
void CheckOnlineGeneralBossTargets() {
  constexpr auto cage = content::GeneralBossRelicId(14);
  constexpr auto astrolabe = content::GeneralBossRelicId(12);
  constexpr battle::BattleId battleId{905};
  const auto route = FixtureRoute({content::RoomType::Boss});
  auto seat = [](battle::PlayerId id, std::size_t blocked) {
    auto deck = content::StarterDeck(content::CardPool::Ironclad);
    deck.resize(16, deck.front());
    deck[blocked] = {content::CardId(content::CardPool::Special, 7)};
    return content::AdventureSeat{
        id, content::kIroncladCharacter,
        content::AncientResult{content::ancient::C01, std::move(deck), 80, 80}};
  };
  const std::vector<content::AdventureSeat> seats{seat(kHostSeat, 14),
                                                  seat(kGuestSeat, 15)};
  /***************************************************************************
    类型名称：FirstPick
    功    能：组织首个选择的均匀索引。
    说    明：继承 battle::DecisionRandom，实现 uniformIndex。
   ***************************************************************************/
  struct FirstPick final : battle::DecisionRandom {
    /***************************************************************************
      函数名称：uniformIndex
      功    能：在指定范围内均匀抽取索引。
      输入参数：未命名参数：32 位无符号整数。
      返 回 值：大于等于零且小于 count 的索引。
      说    明：以 0 为依据。
     ***************************************************************************/
    std::uint32_t uniformIndex(std::uint32_t) override { return 0; }
  } random;
  std::optional<std::uint64_t> seed;
  for (std::uint64_t trial = 0; trial < 512 && !seed; ++trial) {
    content::AdventureRun probe(seats, route, trial);
    if (!probe.Enter(0) || !probe.StartBattle(battleId, trial).update.frame ||
        !probe.DebugWin(battleId).frame || !probe.Finish())
      continue;
    if (!probe.OpenCards(battleId, kHostSeat, random) ||
        !probe.ChooseCard(battleId, kHostSeat, std::nullopt) ||
        !probe.OpenCards(battleId, kGuestSeat, random) ||
        !probe.ChooseCard(battleId, kGuestSeat, std::nullopt))
      continue;
    const auto host = probe.OpenBossRelics(kHostSeat);
    const auto guest = probe.OpenBossRelics(kGuestSeat);
    if (host && guest &&
        std::find(host->relics.begin(), host->relics.end(), cage) !=
            host->relics.end() &&
        std::find(guest->relics.begin(), guest->relics.end(), astrolabe) !=
            guest->relics.end())
      seed = trial;
  }
  Require(seed.has_value(),
          "Could not find an Empty Cage / Astrolabe boss offer fixture");
  content::AdventureRun run(seats, route, *seed);
  AdventureFlowPair pair(run, *seed);
  pair.Enter(0, Phase::Battle);
  pair.WinBattle(run);
  for (int i = 0; i < 2; ++i) {
    const auto view = pair.View();
    Require(view.phase == Phase::RewardCards &&
                pair.Submit(i == 0 ? kHostSeat : kGuestSeat, Action::ChooseCard,
                            -1, view.players[i].rewardCardGroup),
            "General boss fixture card reward failed");
  }
  const auto before = pair.View();
  const auto slotFor = [](const auto& owner, auto id) {
    const auto it =
        std::find_if(owner.relicChoices.begin(), owner.relicChoices.end(),
                     [id](const auto& item) {
                       return item.id == static_cast<std::uint64_t>(id);
                     });
    Require(it != owner.relicChoices.end(),
            "Missing targeted boss relic in offer");
    return static_cast<int>(it - owner.relicChoices.begin());
  };
  const auto cageSlot = slotFor(before.players[0], cage);
  const auto astrolabeSlot = slotFor(before.players[1], astrolabe);
  const auto confirm = [&](battle::PlayerId owner, int slot,
                           std::vector<std::size_t> targets) {
    return pair.ConfirmTargets(owner, Action::ConfirmBossRelicTargets, slot,
                               before.stage, std::move(targets));
  };
  Require(
      !pair.Submit(kHostSeat, Action::ChooseBossRelic, cageSlot) &&
          !pair.Submit(kGuestSeat, Action::ChooseBossRelic, astrolabeSlot) &&
          !confirm(kHostSeat, cageSlot, {13, 14}) &&
          !confirm(kGuestSeat, astrolabeSlot, {12, 13, 15}) &&
          !confirm(kHostSeat, cageSlot, {13}) &&
          !confirm(kHostSeat, cageSlot, {13, 13}) &&
          network::EncodeOnlineAdventureView(pair.View()) ==
              network::EncodeOnlineAdventureView(before),
      "General boss relic accepted an implicit, wrong-count, duplicate or owner-ineligible selection");
  Require(confirm(kGuestSeat, astrolabeSlot, {12, 13, 14}),
          "Astrolabe rejected exact late slots");
  const auto after = pair.View();
  Require(after.phase == Phase::RewardBossRelic && after.players[1].done &&
              !after.players[0].done,
          "Astrolabe completion should wait for Empty Cage");
  for (std::size_t i = 0; i < after.players[1].deckCards.size(); ++i) {
    const auto& old = before.players[1].deckCards[i];
    const auto& updated = after.players[1].deckCards[i];
    Require(
        i >= 12 && i <= 14
            ? updated.definition != old.definition && updated.upgraded
            : updated.definition == old.definition &&
                  updated.upgraded == old.upgraded,
        "Astrolabe did not transform exactly the requested owner deck instances");
  }
  Require(
      confirm(kHostSeat, cageSlot, {13, 15}) && pair.View().phase == Phase::Map,
      "Empty Cage did not remove exact late slots and advance");
  const auto stageMap = pair.View();
  const auto& afterCage = stageMap.players[0].deckCards;
  /***************************************************************************
    类型名称：Source
    功    能：为来源定义类型别名。
    说    明：对应 network::OnlineCardNoticeSource，用于测试中的来源。
   ***************************************************************************/
  using Source = network::OnlineCardNoticeSource;
  for (const auto* snapshot : {&after, &stageMap}) {
    Require(
        snapshot->players[0].cardNotices.empty() &&
            snapshot->players[1].cardNotices.size() == 3,
        "Only the Astrolabe owner receives receipts even after the other owner advances the map");
    for (std::size_t i = 0; i < 3; ++i)
      RequireCardNotice(snapshot->players[1].cardNotices[i], Source::BossRelic,
                        snapshot->players[1].deckCards[12 + i],
                        &before.players[1].deckCards[12 + i]);
  }
  Require(afterCage.size() + 2 == before.players[0].deckCards.size(),
          "Empty Cage removed the wrong count");
  for (std::size_t old = 0, kept = 0; old < before.players[0].deckCards.size();
       ++old) {
    if (old == 13 || old == 15) continue;
    const auto& previous = before.players[0].deckCards[old];
    Require(afterCage[kept].definition == previous.definition &&
                afterCage[kept].upgraded == previous.upgraded,
            "Empty Cage removed or reordered a non-selected instance");
    ++kept;
  }
  std::cout
      << "[PASS] OnlineAdventureFlow: Astrolabe and Empty Cage exact owner targets\n";
}

/***************************************************************************
  函数名称：CheckShopMembership
  功    能：验证商店归属的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::ShopRelic、FixtureRoute、content::StarterDeck。
 ***************************************************************************/
void CheckShopMembership() {
  constexpr auto membership = content::ShopRelic(9);
  const auto route =
      FixtureRoute({content::RoomType::Shop, content::RoomType::Shop});
  content::AncientResult funded{
      content::ancient::C01, content::StarterDeck(content::CardPool::Ironclad),
      80, 80};
  funded.goldBonus = 1000;
  const std::vector<content::AdventureSeat> seats{
      {kHostSeat, content::kIroncladCharacter, funded},
      {kGuestSeat, content::kIroncladCharacter, funded}};
  const auto hasMembership = [membership](const auto& slot) {
    return slot.id == membership;
  };
  const auto regularPurchase = [](const auto& slot) {
    const auto* info = content::FindRelicInfo(slot.id);
    return info && info->source == content::RelicSource::Regular &&
           slot.id != content::RareRelic(19);  // 获取该遗物时获得金币。
  };
  std::optional<std::uint64_t> fixtureSeed;
  for (std::uint64_t seed = 0; seed < 256 && !fixtureSeed; ++seed) {
    content::AdventureRun probe(seats, route, seed);
    if (!probe.Enter(0)) continue;
    const auto guestOffer = probe.OpenRelics(kGuestSeat);
    const auto hostOffer = probe.OpenRelics(kHostSeat);
    const auto& cards =
        probe.Resources().Assets(kGuestSeat)->shops.at({1, 0}).cards;
    if (guestOffer && hostOffer &&
        std::any_of(guestOffer->slots.begin(), guestOffer->slots.end(),
                    hasMembership) &&
        std::none_of(hostOffer->slots.begin(), hostOffer->slots.end(),
                     hasMembership) &&
        std::any_of(guestOffer->slots.begin(), guestOffer->slots.end(),
                    regularPurchase) &&
        std::any_of(hostOffer->slots.begin(), hostOffer->slots.end(),
                    regularPurchase) &&
        std::any_of(cards.begin(), cards.end(), [](const auto& item) {
          return item.halfPriceCard &&
                 item.price % 4 == 1;  // 检查多次折扣之间的取整。
        })) {
      fixtureSeed = seed;
    }
  }
  Require(fixtureSeed.has_value(),
          "Could not find a shop with SH09 and a rounding-sensitive sale card");
  content::AdventureRun run(seats, route, *fixtureSeed);
  AdventureFlowPair pair(run, *fixtureSeed);
  const auto& resources = run.Resources();
  pair.Enter(0, Phase::Shop);

  const auto initial = pair.View();
  const auto slotFor = [&](std::size_t seat, const auto& predicate) {
    const auto& slots =
        resources.Assets(seats.at(seat).player)->relicOffers.at({1, 0}).slots;
    const auto it = std::find_if(slots.begin(), slots.end(), predicate);
    Require(it != slots.end(), "Expected relic not found on fixture shelf");
    return static_cast<std::size_t>(it - slots.begin());
  };
  const auto membershipSlot = slotFor(1, hasMembership);
  const auto membershipPrice = resources.Assets(kGuestSeat)
                                   ->relicOffers.at({1, 0})
                                   .slots[membershipSlot]
                                   .price;
  Require(membershipPrice > 0 &&
              initial.players.at(1).relicChoices.at(membershipSlot).price ==
                  membershipPrice &&
              initial.players.at(0).removalPrice == 75 &&
              initial.players.at(1).removalPrice == 75,
          "SH09 must be offered at its locked full price before purchase");
  Require(pair.Submit(kGuestSeat, Action::ShopBuyRelic,
                      static_cast<int>(membershipSlot)),
          "Guest could not buy SH09");
  const auto discounted = pair.View();
  Require(
      resources.Assets(kGuestSeat)->relics.count(membership) &&
          !resources.Assets(kHostSeat)->relics.count(membership) &&
          discounted.players.at(1).gold ==
              initial.players.at(1).gold - membershipPrice &&
          discounted.players.at(1).relicChoices.at(membershipSlot).taken &&
          discounted.players.at(0).gold == initial.players.at(0).gold,
      "SH09 must charge its old price and belong solely to the buying seat");

  // 对照已锁定的未打折商品，避免用另一个定价接口自证。
  const auto checkPrices = [&](const network::OnlineAdventureView& view,
                               int node, int fullRemoval, int memberRemoval) {
    for (std::size_t seat = 0; seat < seats.size(); ++seat) {
      const bool member = seat == 1;
      const auto* assets = resources.Assets(seats[seat].player);
      const auto& stock = assets->shops.at({1, node});
      const auto& relics = assets->relicOffers.at({1, node}).slots;
      const auto& player = view.players.at(seat);
      const auto rounded = [](int raw, int divisor) {
        return (raw + divisor / 2) / divisor;
      };
      const int factor = member ? 2 : 1;
      Require(
          player.player == static_cast<std::uint64_t>(seats[seat].player) &&
              player.removalPrice == (member ? memberRemoval : fullRemoval) &&
              player.shopCards.size() == stock.cards.size() &&
              player.shopPotions.size() == stock.potions.size() &&
              player.relicChoices.size() == relics.size(),
          "Shop view used the wrong seat, stock, or removal price");
      for (std::size_t i = 0; i < stock.cards.size(); ++i) {
        const auto& raw = stock.cards[i];
        const auto& shown = player.shopCards[i];
        Require(
            !shown.sold &&
                shown.card.definition ==
                    static_cast<std::uint32_t>(raw.card.definition) &&
                shown.card.upgraded == raw.card.upgraded &&
                shown.price ==
                    rounded(raw.price, factor * (raw.halfPriceCard ? 2 : 1)),
            "Card price must combine the sale and seat's SH09 before rounding once");
      }
      for (std::size_t i = 0; i < stock.potions.size(); ++i) {
        const auto& shown = player.shopPotions[i];
        Require(!shown.sold &&
                    shown.potion ==
                        static_cast<std::uint32_t>(stock.potions[i].potion) &&
                    shown.price == rounded(stock.potions[i].price, factor),
                "Potion stock or membership price is incorrect");
      }
      for (std::size_t i = 0; i < relics.size(); ++i) {
        const auto& shown = player.relicChoices[i];
        Require(shown.id == static_cast<std::uint64_t>(relics[i].id) &&
                    shown.taken == relics[i].taken &&
                    (shown.taken ||
                     shown.price == rounded(relics[i].price, factor)),
                "Unsold relic must show the buying seat's actual price");
      }
    }
  };
  checkPrices(discounted, 0, 75, 38);
  for (std::size_t seat = 0; seat < seats.size(); ++seat) {
    const auto id = seats[seat].player;
    const auto& rawCards = resources.Assets(id)->shops.at({1, 0}).cards;
    const auto sale =
        std::find_if(rawCards.begin(), rawCards.end(),
                     [](const auto& item) { return item.halfPriceCard; });
    Require(sale != rawCards.end(), "Fixture missing the sale card");
    const auto cardSlot = static_cast<std::size_t>(sale - rawCards.begin());
    const auto relicSlot = slotFor(seat, regularPurchase);
    const auto relic =
        resources.Assets(id)->relicOffers.at({1, 0}).slots[relicSlot].id;
    const auto begin = pair.View();
    const auto& stock = begin.players.at(seat);
    const auto peerGold = begin.players.at(1 - seat).gold;
    const auto peerDeck = resources.Players().at(1 - seat).deck;
    const auto peerId = seats[1 - seat].player;
    const auto peerRelics = resources.Assets(peerId)->relics;
    const auto peerPotions = resources.Assets(peerId)->potions.held();
    const auto peerRemovals = resources.Assets(peerId)->removalShops;
    const auto sameCard = [](const auto& a, const auto& b) {
      return a.definition == b.definition && a.upgraded == b.upgraded;
    };
    const auto purchase = [&](Action action, std::size_t slot, int cost,
                              int target = -1) {
      const auto before = pair.View().players.at(seat).gold;
      const auto submit = [&] {
        return action == Action::ShopBuyPotion
                   ? pair.SubmitPotion(id, action, static_cast<int>(slot),
                                       target)
                   : pair.Submit(id, action, static_cast<int>(slot), target);
      };
      Require(submit(), "Shop purchase failed");
      const auto after = pair.View();
      const auto& currentPeerDeck = resources.Players().at(1 - seat).deck;
      const auto* peer = resources.Assets(peerId);
      Require(
          after.players.at(seat).gold == before - cost &&
              resources.Players().at(seat).gold == before - cost &&
              after.players.at(1 - seat).gold == peerGold &&
              std::equal(currentPeerDeck.begin(), currentPeerDeck.end(),
                         peerDeck.begin(), peerDeck.end(), sameCard) &&
              peer->relics == peerRelics &&
              peer->potions.held() == peerPotions &&
              peer->removalShops == peerRemovals,
          "Shop transaction must deduct exactly the shown price and change only the buying seat");
      Require(!submit() && pair.View().players.at(seat).gold == before - cost,
              "Shop transaction applied twice");
      return after.players.at(seat);
    };
    const auto card = stock.shopCards.at(cardSlot).card;
    const auto afterCard = purchase(Action::ShopBuyCard, cardSlot,
                                    stock.shopCards.at(cardSlot).price);
    const auto& added = resources.Players().at(seat).deck.back();
    Require(
        afterCard.shopCards.at(cardSlot).sold &&
            afterCard.deckSize == stock.deckSize + 1 &&
            static_cast<std::uint32_t>(added.definition) == card.definition &&
            added.upgraded == card.upgraded,
        "The paid card was not added to the buyer's deck");
    const auto afterPotion =
        purchase(Action::ShopBuyPotion, 0, stock.shopPotions.at(0).price);
    Require(afterPotion.shopPotions.at(0).sold &&
                resources.Assets(id)->potions.held() ==
                    std::vector{static_cast<content::PotionId>(
                        stock.shopPotions.at(0).potion)},
            "The paid potion was not added to the buyer's inventory");
    const auto afterRelic = purchase(Action::ShopBuyRelic, relicSlot,
                                     stock.relicChoices.at(relicSlot).price);
    Require(afterRelic.relicChoices.at(relicSlot).taken &&
                resources.Assets(id)->relics.count(relic),
            "The paid relic was not granted to its buyer");
    const auto beforeRemoval = resources.Players().at(seat).deck;
    const auto afterRemoval =
        purchase(Action::ShopRemoveCard, 0, stock.removalPrice, 0);
    const auto& remaining = resources.Players().at(seat).deck;
    Require(
        afterRemoval.removalPrice == 0 &&
            afterRemoval.deckSize + 1 == afterRelic.deckSize &&
            std::equal(remaining.begin(), remaining.end(),
                       beforeRemoval.begin() + 1, beforeRemoval.end(),
                       sameCard) &&
            resources.Assets(id)->removalShops.count({1, 0}),
        "Paid removal must delete the selected card and close only that seat's service");
  }
  Require(pair.Submit(kHostSeat, Action::LeaveRoom) &&
              pair.Submit(kGuestSeat, Action::LeaveRoom),
          "Seats could not leave the first shop");
  pair.Enter(1, Phase::Shop);
  checkPrices(pair.View(), 1, 100, 50);
  std::cout
      << "[PASS] OnlineAdventureFlow: SH09 per-seat prices, purchases and persistent discount\n";
}

/***************************************************************************
  函数名称：CheckOnlineDollyMirror
  功    能：验证联机玩偶镜像的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::ShopRelic、FixtureRoute、content::CardId。
 ***************************************************************************/
void CheckOnlineDollyMirror() {
  constexpr auto mirror = content::ShopRelic(4);
  constexpr auto membership = content::ShopRelic(9);
  const auto route =
      FixtureRoute({content::RoomType::Shop, content::RoomType::Shop});
  const auto strike = content::CardId(content::CardPool::Ironclad, 1);
  const auto defend = content::CardId(content::CardPool::Ironclad, 2);
  const auto bound = content::CardId(content::CardPool::Special, 7);
  content::AncientResult hostStart{
      content::ancient::C01,
      {{defend}, {strike}, {defend}, {bound}, {defend}},
      80,
      80};
  content::AncientResult guestStart{
      content::ancient::C01,
      {{strike}, {bound}, {strike, true}, {defend}},
      80,
      80};
  hostStart.goldBonus = guestStart.goldBonus = 1000;
  const std::vector<content::AdventureSeat> seats{
      {kHostSeat, content::kIroncladCharacter, hostStart},
      {kGuestSeat, content::kIroncladCharacter, guestStart}};
  const auto slotFor = [](content::AdventureRun& run, battle::PlayerId seat,
                          battle::RelicDefinitionId id) -> std::optional<int> {
    const auto offer = run.OpenRelics(seat);
    if (!offer || offer->closed) return std::nullopt;
    const auto it = std::find_if(
        offer->slots.begin(), offer->slots.end(),
        [id](const auto& slot) { return slot.id == id && !slot.taken; });
    return it == offer->slots.end()
               ? std::nullopt
               : std::optional<int>(it - offer->slots.begin());
  };
  std::optional<std::uint64_t> seed;
  for (std::uint64_t i = 0; i < 256 && !seed; ++i) {
    content::AdventureRun probe(seats, route, i);
    if (!probe.Enter(0)) continue;
    const auto membershipSlot = slotFor(probe, kGuestSeat, membership);
    if (membershipSlot &&
        probe.ChooseRelic(kGuestSeat, 1, 0, *membershipSlot) &&
        probe.ChooseRelic(kHostSeat, 1, 0, std::nullopt) &&
        probe.ChooseRelic(kGuestSeat, 1, 0, std::nullopt) && probe.Enter(1) &&
        slotFor(probe, kGuestSeat, mirror) &&
        slotFor(probe, kHostSeat, mirror)) {
      seed = i;
    }
  }
  Require(seed.has_value(),
          "Could not find a two-seat SH04 shop after guest-only SH09 purchase");
  content::AdventureRun run(seats, route, *seed);
  AdventureFlowPair pair(run, *seed);
  pair.Enter(0, Phase::Shop);
  const auto firstSlot = slotFor(run, kGuestSeat, membership);
  Require(firstSlot &&
              pair.Submit(kGuestSeat, Action::ShopBuyRelic, *firstSlot) &&
              pair.Submit(kHostSeat, Action::LeaveRoom) &&
              pair.Submit(kGuestSeat, Action::LeaveRoom),
          "Could not fund the SH04 guest discount in the first shop");
  pair.Enter(1, Phase::Shop);

  const auto& resources = run.Resources();
  const auto before = pair.View();
  const int guestSlot = slotFor(run, kGuestSeat, mirror).value();
  const int hostSlot = slotFor(run, kHostSeat, mirror).value();
  const auto& guest = before.players.at(1);
  const auto& host = before.players.at(0);
  const auto& raw =
      resources.Assets(kGuestSeat)->relicOffers.at({1, 1}).slots.at(guestSlot);
  const int price = (raw.price + 1) / 2;
  Require(
      guest.shopRelicCopyTargets == std::vector<int>{0, 2, 3} &&
          host.shopRelicCopyTargets == std::vector<int>{0, 1, 2, 4} &&
          guest.relicChoices.at(guestSlot).price == price,
      "TCP SH04 stock must expose exact per-seat permanent positions and the locked SH09 price");
  const auto unchanged = network::EncodeOnlineAdventureView(before);
  const auto reject = [&](int slot, int target) {
    Require(
        !pair.Submit(kGuestSeat, Action::ShopBuyRelic, slot, target) &&
            network::EncodeOnlineAdventureView(pair.View()) == unchanged,
        "Invalid SH04 purchase changed the shop, deck, gold, relics, or revision");
  };
  reject(guestSlot, -1);  // 不默认选择第一张牌。
  reject(guestSlot, -2);
  reject(guestSlot, 1);  // 只有房主能复制此位置，访客的牌与牌组绑定。
  reject(guestSlot, 4);  // 只有房主牌组存在此位置。
  reject(static_cast<int>(guest.relicChoices.size()), 2);
  reject(-1, 2);  // 取消选牌不能转成带目标的关闭商店请求。
  reject((guestSlot + 1) % static_cast<int>(guest.relicChoices.size()), 2);

  const auto hostRelics = resources.Assets(kHostSeat)->relics;
  const auto sameCard = [](const auto& a, const auto& b) {
    return a.definition == b.definition && a.upgraded == b.upgraded;
  };
  Require(pair.Submit(kGuestSeat, Action::ShopBuyRelic, guestSlot, 2),
          "Guest SH04 confirmation failed");
  const auto after = pair.View();
  const auto& committed = after.players.at(1);
  const auto& guestDeck = resources.Players().at(1).deck;
  const auto& hostDeck = resources.Players().at(0).deck;
  Require(
      after.phase == Phase::Shop && after.current == 1 && !committed.done &&
          committed.gold == guest.gold - price &&
          committed.relicChoices.at(guestSlot).taken &&
          committed.shopRelicCopyTargets.empty() &&
          resources.Assets(kGuestSeat)->relics.count(mirror) &&
          guestDeck.size() == guest.deckCards.size() + 1 &&
          guestDeck.back().definition == strike && guestDeck.back().upgraded &&
          std::equal(guestDeck.begin(), guestDeck.end() - 1,
                     guestStart.deck.begin(), guestStart.deck.end(), sameCard),
      "SH04 must charge the locked price and append exactly the selected upgraded duplicate unchanged");
  Require(
      after.players.at(0).gold == host.gold &&
          !after.players.at(0).relicChoices.at(hostSlot).taken &&
          after.players.at(0).shopRelicCopyTargets ==
              host.shopRelicCopyTargets &&
          resources.Assets(kHostSeat)->relics == hostRelics &&
          std::equal(hostDeck.begin(), hostDeck.end(), hostStart.deck.begin(),
                     hostStart.deck.end(), sameCard),
      "Guest SH04 affected the host's stock, gold, relics, or deck");
  Require(after.players[0].cardNotices.empty() &&
              after.players[1].cardNotices.size() == 1,
          "Only the Dolly's Mirror buyer receives the actual appended copy");
  RequireCardNotice(after.players[1].cardNotices.front(),
                    network::OnlineCardNoticeSource::ShopRelic,
                    after.players[1].deckCards.back());
  Require(!pair.Replay(kGuestSeat, Action::ShopBuyRelic, guestSlot, 2) &&
              !pair.Submit(kGuestSeat, Action::ShopBuyRelic, guestSlot, 2) &&
              network::EncodeOnlineAdventureView(pair.View()) ==
                  network::EncodeOnlineAdventureView(after),
          "Already sold SH04 settled more than once");
  Require(pair.Submit(kHostSeat, Action::LeaveRoom) &&
              pair.View().phase == Phase::Shop &&
              pair.View().players.at(0).shopRelicCopyTargets.empty() &&
              !pair.Submit(kHostSeat, Action::ShopBuyRelic, hostSlot, 1) &&
              pair.Submit(kGuestSeat, Action::LeaveRoom) &&
              pair.View().phase == Phase::Map,
          "SH04 changed independent shop exit semantics");
  std::cout
      << "[PASS] OnlineAdventureFlow: SH04 exact owner targets, upgraded copy, invalid actions and price\n";
}

/***************************************************************************
  函数名称：CheckOnlineEventCardReceipt
  功    能：验证联机事件牌回执的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 FixtureRoute、seat、content::EventCatalog。
 ***************************************************************************/
void CheckOnlineEventCardReceipt() {
  const auto route =
      FixtureRoute({content::RoomType::Chest, content::RoomType::Event,
                    content::RoomType::Shop});
  const auto seat = [](battle::PlayerId id,
                       battle::CharacterDefinitionId character,
                       content::CardPool pool, std::size_t blocked) {
    auto deck = content::StarterDeck(pool);
    deck.resize(16, deck.front());
    deck[blocked] = {content::CardId(content::CardPool::Special, 7)};
    return content::AdventureSeat{
        id, character,
        content::AncientResult{content::ancient::C01, std::move(deck), 80, 80}};
  };
  const std::vector<content::AdventureSeat> seats{
      seat(kHostSeat, content::kIroncladCharacter, content::CardPool::Ironclad,
           14),
      seat(kGuestSeat, content::kRoninCharacter, content::CardPool::Ronin, 15)};
  std::set<content::EventId> seen;
  for (const auto& event : content::EventCatalog())
    if (event.id != content::EventId::T02) seen.insert(event.id);
  std::optional<std::uint64_t> seed;
  for (std::uint64_t i = 0; i < 256 && !seed; ++i) {
    content::AdventureRun trial(seats, route, i, seen);
    if (trial.Enter(0) && trial.ChooseRelic(kHostSeat, 1, 0, std::nullopt) &&
        trial.ChooseRelic(kGuestSeat, 1, 0, std::nullopt) && trial.Enter(1) &&
        trial.Rooms().Current() &&
        trial.Rooms().Current()->id == content::EventId::T02)
      seed = i;
  }
  Require(seed.has_value(), "Could not find the card transformation event");
  content::AdventureRun run(seats, route, *seed, seen);
  AdventureFlowPair pair(run, *seed);
  pair.Enter(0, Phase::Chest);
  Require(pair.Submit(kHostSeat, Action::LeaveRoom) &&
              pair.Submit(kGuestSeat, Action::LeaveRoom),
          "Could not leave the starting chest");
  pair.Enter(1, Phase::Event);
  Require(pair.Submit(kGuestSeat, Action::EventVote, 1) &&
              pair.View().players[1].cardNotices.empty(),
          "A vote alone may not reveal a card mutation");
  Require(pair.Submit(kHostSeat, Action::EventVote, 1),
          "Could not resolve the transformation ballot");
  const auto pending = pair.View();
  const auto confirm = [&](battle::PlayerId owner, int option, int room,
                           std::vector<std::size_t> slots) {
    return pair.ConfirmTargets(owner, Action::ConfirmEventTargets, option, room,
                               std::move(slots));
  };
  Require(
      pending.phase == Phase::Event && !run.Rooms().Receipt(1) &&
          !pair.TakePendingBattle() && pending.players[0].cardNotices.empty() &&
          pending.players[1].cardNotices.empty() &&
          pending.players[0].eventTargetOption == 1 &&
          pending.players[0].eventTargetMin == 1 &&
          pending.players[1].eventTargetMax == 1 &&
          std::binary_search(pending.players[0].eventTargetSlots.begin(),
                             pending.players[0].eventTargetSlots.end(), 15) &&
          std::binary_search(pending.players[1].eventTargetSlots.begin(),
                             pending.players[1].eventTargetSlots.end(), 14),
      "Resolved ballot did not publish both exact target prompts without settling");
  auto malformed = pending;
  malformed.players[1].eventTargetSlots.push_back(16);
  network::OnlineAdventureView rejected;
  Require(!network::DecodeOnlineAdventureView(
              network::EncodeOnlineAdventureView(malformed), rejected),
          "Event view codec accepted an out-of-range target");
  Require(
      !confirm(kGuestSeat, 0, 1, {14}) && !confirm(kGuestSeat, 1, 0, {14}) &&
          !confirm(kGuestSeat, 1, 1, {}) && !confirm(kGuestSeat, 1, 1, {15}) &&
          !pair.Submit(kGuestSeat, Action::EventVote, 0) &&
          !run.Rooms().Receipt(1),
      "Event accepted a wrong branch, node, missing or owner-ineligible target, or reopened voting");
  Require(confirm(kGuestSeat, 1, 1, {14}) && pair.View().players[1].done &&
              !pair.View().players[0].done && !run.Rooms().Receipt(1) &&
              pair.View().players[1].cardNotices.empty() &&
              !confirm(kGuestSeat, 1, 1, {13}),
          "Event spent or accepted a repeat before all owners confirmed");
  Require(confirm(kHostSeat, 1, 1, {15}) && !confirm(kGuestSeat, 1, 1, {14}),
          "Exact event targets did not settle once after both confirmations");
  const auto settled = pair.View();
  Require(settled.phase == Phase::Map && settled.players.size() == 2,
          "The settled event must publish a single notice revision");
  for (std::size_t i = 0; i < settled.players.size(); ++i) {
    const auto& player = settled.players[i];
    const auto chosen = 15 - i;
    for (std::size_t j = 0; j < player.deckCards.size(); ++j) {
      const auto& previous = pending.players[i].deckCards[j];
      const auto& current = player.deckCards[j];
      Require(
          j == chosen ? current.definition != previous.definition
                      : (current.definition == previous.definition &&
                         current.upgraded == previous.upgraded),
          "Only the selected duplicate beyond the first page may transform");
    }
    Require(player.cardNotices.size() == 1,
            "Each seat must receive exactly its own transformation");
    const auto& notice = player.cardNotices.front();
    RequireCardNotice(notice, network::OnlineCardNoticeSource::Event,
                      player.deckCards[chosen],
                      &pending.players[i].deckCards[chosen]);
  }
  pair.Enter(2, Phase::Shop);
  const auto next = pair.View();
  Require(
      next.players[0].cardNotices.size() == 1 &&
          next.players[1].cardNotices.size() == 1,
      "Advancing the room lost a potentially unread receipt or created a stale duplicate");
  auto malformedNotice = next;
  malformedNotice.players[1].cardNotices.front().source =
      static_cast<network::OnlineCardNoticeSource>(255);
  Require(!network::DecodeOnlineAdventureView(
              network::EncodeOnlineAdventureView(malformedNotice), rejected),
          "Adventure view accepted an invalid card notice source");
  std::cout << "[PASS] Co-op event card reveal follows the host receipt"
            << std::endl;
}

/***************************************************************************
  函数名称：CheckT27TradeTargets
  功    能：验证T27交易目标集合的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content::CommonRelic、FixtureRoute、content::StarterDeck。
 ***************************************************************************/
void CheckT27TradeTargets() {
  constexpr auto hostRelic = content::CommonRelic(2);
  constexpr auto guestStarterRelic = content::CommonRelic(1);
  const auto route =
      FixtureRoute({content::RoomType::Chest, content::RoomType::Event,
                    content::RoomType::Shop});
  content::AncientResult hostStart{
      content::ancient::A02, content::StarterDeck(content::CardPool::Ironclad),
      80, 80};
  content::AncientResult guestStart = hostStart;
  hostStart.shownRelic = hostStart.gainedRelic = hostRelic;
  guestStart.shownRelic = guestStart.gainedRelic = guestStarterRelic;
  const std::vector<content::AdventureSeat> seats{
      {kHostSeat, content::kIroncladCharacter, hostStart},
      {kGuestSeat, content::kIroncladCharacter, guestStart}};
  std::set<content::EventId> seen;
  for (const auto& event : content::EventCatalog()) {
    if (event.id != content::EventId::T27) seen.insert(event.id);
  }
  std::optional<std::uint64_t> fixtureSeed;
  battle::RelicDefinitionId selected{};
  for (std::uint64_t seed = 0; seed < 256 && !fixtureSeed; ++seed) {
    content::AdventureRun probe(seats, route, seed, seen);
    if (!probe.Enter(0)) continue;
    const auto offer = probe.OpenRelics(kGuestSeat);
    if (!offer || offer->slots.empty()) continue;
    const auto id = offer->slots.front().id;
    if (id == hostRelic || id <= guestStarterRelic ||
        !content::CanTradeInRelic(id))
      continue;
    if (probe.ChooseRelic(kGuestSeat, 1, 0, 0) &&
        probe.ChooseRelic(kHostSeat, 1, 0, std::nullopt) && probe.Enter(1) &&
        probe.Rooms().Current() &&
        probe.Rooms().Current()->id == content::EventId::T27) {
      fixtureSeed = seed;
      selected = id;
    }
  }
  Require(fixtureSeed.has_value(),
          "Could not find T27 with two eligible guest relics");
  content::AdventureRun run(seats, route, *fixtureSeed, seen);
  AdventureFlowPair pair(run, *fixtureSeed);
  const auto& resources = run.Resources();
  pair.Enter(0, Phase::Chest);
  Require(pair.Submit(kGuestSeat, Action::ChooseRelic, 0) &&
              pair.Submit(kHostSeat, Action::LeaveRoom),
          "Guest could not claim the second tradeable relic from a real chest");
  pair.Enter(1, Phase::Event);
  const auto entered = pair.View();
  Require(entered.eventTrade && entered.eventOptions.size() == 2 &&
              entered.players.at(0).eventTradeCandidates ==
                  std::vector{hostRelic} &&
              entered.players.at(1).eventTradeCandidates ==
                  std::vector{guestStarterRelic, selected},
          "T27 must send each seat its eligible owned relic IDs");
  const auto hostBefore = resources.Assets(kHostSeat)->relics;
  const auto guestBefore = resources.Assets(kGuestSeat)->relics;
  const auto target = static_cast<int>(selected);
  const auto stillWaiting = [&](bool guestDone) {
    const auto view = pair.View();
    Require(
        view.phase == Phase::Event && view.eventTrade &&
            !view.players.at(0).done && view.players.at(0).vote == -1 &&
            view.players.at(1).done == guestDone &&
            view.players.at(1).vote == (guestDone ? 0 : -1) &&
            resources.Assets(kHostSeat)->relics == hostBefore &&
            resources.Assets(kGuestSeat)->relics == guestBefore &&
            !run.Rooms().Receipt(1),
        "T27 mutated the run or confirmed the wrong seat before both chose");
  };

  Require(!pair.Submit(kGuestSeat, Action::EventVote, 0) &&
              !pair.Submit(kGuestSeat, Action::EventVote, 0, 1) &&
              !pair.Submit(kGuestSeat, Action::EventVote, 0,
                           static_cast<int>(hostRelic)) &&
              !pair.Submit(kGuestSeat, Action::EventVote, 0,
                           static_cast<int>(content::ancient::A02)),
          "T27 accepted a missing, index, other-seat, or untradeable target");
  stillWaiting(false);
  Require(pair.Submit(kGuestSeat, Action::EventVote, 0, target),
          "Guest's selected T27 trade failed");
  stillWaiting(true);
  Require(
      !pair.Submit(kGuestSeat, Action::EventVote, 0,
                   static_cast<int>(guestStarterRelic)) &&
          !pair.Submit(kHostSeat, Action::EventVote, 0, target) &&
          !pair.Submit(kHostSeat, Action::EventVote, 1,
                       static_cast<int>(hostRelic)),
      "T27 allowed a confirmed seat to switch, a foreign trade, or a leave with a target");
  stillWaiting(true);
  Require(pair.Submit(kHostSeat, Action::EventVote, 1),
          "Host's independent leave did not settle T27");
  const auto settled = pair.View();
  const auto* receipt = run.Rooms().Receipt(1);
  Require(settled.phase == Phase::Map && !settled.eventTrade &&
              settled.available == std::vector{2} && receipt &&
              receipt->id == content::EventId::T27 && !receipt->option &&
              receipt->changes.size() == 2,
          "T27 did not settle the separate seat choices and return to the map");
  const auto change =
      [&](battle::PlayerId player) -> const content::EventChange& {
    const auto it =
        std::find_if(receipt->changes.begin(), receipt->changes.end(),
                     [&](const auto& value) { return value.player == player; });
    Require(it != receipt->changes.end(), "T27 receipt is missing a seat");
    return *it;
  };
  const auto* guestAssets = resources.Assets(kGuestSeat);
  const auto& offer = guestAssets->relicOffers.at({1, 1});
  Require(offer.closed && offer.slots.size() == 1 && offer.slots.front().taken,
          "T27 did not close a single paid-out reward");
  const auto reward = offer.slots.front().id;
  const auto* rewardInfo = content::FindRelicInfo(reward);
  auto expectedGuestRelics = guestBefore;
  expectedGuestRelics.erase(selected);
  expectedGuestRelics.insert(reward);
  Require(
      change(kHostSeat).option == 1 && !change(kHostSeat).tradedRelic &&
          change(kGuestSeat).option == 0 &&
          change(kGuestSeat).tradedRelic == selected && rewardInfo &&
          rewardInfo->source == content::RelicSource::Regular &&
          rewardInfo->rarity == content::Rarity::Uncommon &&
          !guestBefore.count(reward) &&
          guestAssets->relics == expectedGuestRelics &&
          resources.Assets(kHostSeat)->relics == hostBefore,
      "T27 must exchange the guest-selected non-first relic for one regular uncommon, leaving the host untouched");
  Require(!pair.Submit(kGuestSeat, Action::EventVote, 0, target) &&
              !pair.Submit(kHostSeat, Action::EventVote, 1) &&
              resources.Assets(kGuestSeat)->relics == expectedGuestRelics &&
              resources.Assets(kHostSeat)->relics == hostBefore,
          "T27 replayed a completed transaction");
  pair.Enter(2, Phase::Shop);
  Require(!pair.View().eventTrade &&
              resources.Assets(kGuestSeat)->relics == expectedGuestRelics,
          "T27 did not allow the run to continue with the settled relics");
  std::cout
      << "[PASS] OnlineAdventureFlow: T27 actual seat targets, wait, single settlement and continuation\n";
}

/***************************************************************************
  类型名称：FlowStrongSeat
  功    能：组织流程强席位的席位。
  说    明：通过 Seat 提供相关操作。
 ***************************************************************************/
struct FlowStrongSeat {
  /***************************************************************************
    函数名称：Seat
    功    能：获取席位信息。
    输入参数：id：玩家身份；hp：当前生命值，默认为 200。
    返 回 值：冒险席位。
    说    明：处理过程中调用 cts::content::CardId。
   ***************************************************************************/
  cts::content::AdventureSeat Seat(cts::battle::PlayerId id,
                                   int hp = 200) const {
    const auto kBreak =
        cts::content::CardId(cts::content::CardPool::Ironclad, 501);
    const auto kSwift =
        cts::content::CardId(cts::content::CardPool::Colorless, 27);
    cts::content::AncientResult start{cts::content::ancient::A03,
                                      {{kBreak, true},
                                       {kBreak, true},
                                       {kBreak, true},
                                       {kBreak, true},
                                       {kBreak, true},
                                       {kBreak, true},
                                       {kBreak, true},
                                       {kBreak, true},
                                       {kSwift, true},
                                       {kSwift, true}},
                                      hp,
                                      hp};
    return cts::content::AdventureSeat{id, cts::content::kIroncladCharacter,
                                       start};
  }
};

/***************************************************************************
  函数名称：DriveAdventureBattleToEnd
  功    能：驱动冒险战斗转为结束。
  输入参数：run：所属的冒险会话；id：本次战斗的场次编号。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void DriveAdventureBattleToEnd(cts::content::AdventureRun& run,
                               cts::battle::BattleId id) {
  using namespace cts::battle;
  std::uint64_t command_id = 0;
  std::map<PlayerId, std::uint64_t> sequences;
  auto state = run.Snapshot();
  Require(state.stamp.battle == id, "Adventure battle id mismatch");
  auto describe = [](const BattleCommand& command) {
    return std::visit(
        [](const auto& value) {
          /***************************************************************************
            类型名称：T
            功    能：为T定义类型别名。
            说    明：对应 std::decay_t<decltype(value)>，用于测试中的T。
           ***************************************************************************/
          using T = std::decay_t<decltype(value)>;
          if constexpr (std::is_same_v<T, PlayCardCommand>)
            return "play:" +
                   std::to_string(static_cast<std::uint64_t>(value.card));
          else if constexpr (std::is_same_v<T, EndTurnCommand>)
            return std::string("end");
          else if constexpr (std::is_same_v<T, ChooseCardsCommand>)
            return std::string("cards");
          else if constexpr (std::is_same_v<T, ChooseTargetCommand>)
            return std::string("targets");
          else
            return std::string("other");
        },
        command);
  };
  std::vector<std::string> trace;
  auto submit = [&](const PlayerView& player, BattleCommand command) {
    const std::uint64_t sequence = ++sequences[player.player];
    const auto pending_before = state.pendingChoice.has_value();
    std::string played_info;
    if (const auto* play = std::get_if<PlayCardCommand>(&command)) {
      for (const auto& card : player.hand) {
        if (card.id == play->card) {
          const auto* info = cts::content::FindCardInfo(card.definition);
          played_info =
              " [" + (info ? std::string(info->name) : std::string("?")) +
              " def=" +
              std::to_string(static_cast<std::uint64_t>(card.definition)) + "]";
        }
      }
    }
    const auto update =
        run.Submit(player.player, {state.stamp, player.player,
                                   CommandId{++command_id}, sequence, command});
    if (!update.frame.has_value() || update.stopped) {
      std::string detail =
          "Adventure command failed seq=" + std::to_string(sequence) +
          " player=" +
          std::to_string(static_cast<std::uint64_t>(player.player)) +
          " hand=" + std::to_string(player.hand.size()) +
          " energy=" + std::to_string(player.energy) +
          " phase=" + std::to_string(static_cast<int>(state.phase)) +
          " round=" + std::to_string(state.stamp.round) +
          " pending=" + std::to_string(state.pendingChoice.has_value()) +
          " cmd=" + describe(command);
      detail += char(10);
      for (const auto& line : trace) detail += line + char(10);
      for (std::size_t i = 0; i < state.players.size(); ++i) {
        detail += " hand" + std::to_string(i + 1) + ":";
        for (const auto& card : state.players[i].hand) {
          const auto* info = cts::content::FindCardInfo(card.definition);
          detail += " " + std::to_string(static_cast<std::uint64_t>(card.id)) +
                    "=" + (info ? std::string(info->name) : std::string("?"));
        }
        detail += char(10);
      }
      for (const auto& result : update.results) {
        detail += " err=" + std::to_string(static_cast<int>(result.error)) +
                  " state=" + std::to_string(static_cast<int>(result.state));
      }
      throw std::runtime_error(detail);
    }
    if (trace.size() > 15) trace.erase(trace.begin());
    std::string line =
        "  " + describe(command) + played_info +
        " p=" + std::to_string(static_cast<std::uint64_t>(player.player)) +
        " r=" + std::to_string(state.stamp.round) +
        " v=" + std::to_string(state.stamp.version) +
        " pb=" + std::to_string(pending_before) + " ->";
    for (const auto& result : update.results)
      line += " st=" + std::to_string(static_cast<int>(result.state)) +
              " e=" + std::to_string(static_cast<int>(result.error));
    const auto& next = *update.frame;
    line += " ->r=" + std::to_string(next.snapshot.stamp.round) +
            " pend=" + std::to_string(next.snapshot.pendingChoice.has_value()) +
            " p1ready=" +
            std::to_string(next.snapshot.players.size() > 0 &&
                           next.snapshot.players[0].ready) +
            " p2ready=" +
            std::to_string(next.snapshot.players.size() > 1 &&
                           next.snapshot.players[1].ready);
    trace.push_back(line);
    state = update.frame->snapshot;
  };
  while (!state.outcome) {
    Require(command_id < 5000, "Adventure battle command budget exceeded");
    if (state.pendingChoice.has_value()) {
      const ChoiceView& choice = *state.pendingChoice;
      const auto owner =
          std::find_if(state.players.begin(), state.players.end(),
                       [&](const auto& p) { return p.player == choice.owner; });
      Require(owner != state.players.end(), "Pending choice owner missing");
      const std::size_t need =
          std::min<std::size_t>(choice.options.size(),
                                std::max<std::size_t>(1, choice.rule.minCount));
      if (IsCardChoiceDomain(choice.rule.domain)) {
        ChooseCardsCommand command;
        command.request = choice.request;
        for (std::size_t i = 0; i < need && i < choice.options.size(); ++i) {
          if (const auto* card =
                  std::get_if<CardInstanceId>(&choice.options[i])) {
            command.cards.push_back(*card);
          }
        }
        submit(*owner, command);
      } else {
        ChooseTargetCommand command;
        command.request = choice.request;
        for (std::size_t i = 0; i < need && i < choice.options.size(); ++i) {
          if (const auto* entity = std::get_if<EntityId>(&choice.options[i])) {
            command.targets.push_back(*entity);
          }
        }
        submit(*owner, command);
      }
      continue;
    }
    bool acted = false;
    for (std::size_t i = 0; i < state.players.size() && !state.outcome &&
                            !state.pendingChoice.has_value();
         ++i) {
      const auto player = state.players[i];
      if (player.combatant.hp <= 0 || player.ready) continue;
      const auto kCoin =
          cts::content::CardId(cts::content::CardPool::Special, 3);
      const auto kTemptation =
          cts::content::CardId(cts::content::CardPool::Special, 6);
      BattleCommand command = EndTurnCommand{};
      for (const auto& card : player.hand) {
        if (card.energyCost > player.energy) continue;
        if (card.definition == kCoin) {
          if (player.energy >= 2) {
            continue;
          }
          bool canSpend = false;
          for (const auto& other : player.hand) {
            if (other.id != card.id && other.energyCost > player.energy &&
                other.energyCost <= player.energy + 2) {
              canSpend = true;
            }
          }
          if (!canSpend) {
            continue;
          }
        }
        if (card.definition == kTemptation && player.hand.size() > 8) {
          continue;
        }
        const auto* info = cts::content::FindCardInfo(card.definition);
        if (info == nullptr || !info->playable) continue;
        const auto& form = card.upgraded && info->playable->upgraded
                               ? *info->playable->upgraded
                               : info->playable->base;
        if (form.unplayable) {
          continue;
        }
        const auto domain = form.playTargets.domain;
        if (domain == TargetDomain::LivingEnemies) {
          if (form.playTargets.maxCount != 1) continue;
          const auto enemy = std::find_if(
              state.enemies.begin(), state.enemies.end(), [](const auto& e) {
                const auto& status = e.combatant.statuses;
                return e.combatant.hp > 0 &&
                       std::none_of(
                           status.begin(), status.end(), [](const auto& s) {
                             return s.stacks > 0 &&
                                    (s.type ==
                                         kDragonTransitionGuardViewStatus ||
                                     s.type == kFeigningViewStatus ||
                                     s.type == kEscapedViewStatus);
                           });
              });
          // 所有目标都受保护时，只使用无目标辅助牌或结束当前席位的行动。
          if (enemy == state.enemies.end()) continue;
          command = PlayCardCommand{card.id, {enemy->combatant.id}};
        } else if (domain == TargetDomain::None ||
                   domain == TargetDomain::Self) {
          command = PlayCardCommand{card.id, {}};
        } else {
          continue;
        }
        break;
      }
      submit(player, command);
      acted = true;
    }
    if (!acted && !state.pendingChoice.has_value()) {
      for (const auto& player : state.players) {
        if (player.combatant.hp > 0 && !player.ready) {
          submit(player, EndTurnCommand{});
          acted = true;
          break;
        }
      }
    }
    Require(acted || state.pendingChoice.has_value(),
            "Adventure battle stuck with no actionable player");
  }
}

/***************************************************************************
  函数名称：CheckT23Arena
  功    能：验证T23竞技场的行为。
  输入参数：rematch：是否重赛。
  返 回 值：无。
  说    明：处理过程中调用 FixtureRoute、content::EventCatalog、strong.Seat。
 ***************************************************************************/
void CheckT23Arena(bool rematch) {
  using content::EventId;
  using content::EventPhase;
  using content::RoomType;
  constexpr std::uint64_t seed = 2;  // 首个问号房间揭示为事件，排除商店和怪物。
  constexpr int arena = 5;  // 路线下标从零开始，实际进入 T23 时必须位于第六层。
  constexpr auto arenaKey = std::pair{1, content::MapNodeId{arena}};
  const auto route = FixtureRoute(
      {RoomType::Campfire, RoomType::Campfire, RoomType::Campfire,
       RoomType::Campfire, RoomType::Chest, RoomType::Event, RoomType::Shop});
  std::set<EventId> seen;
  for (const auto& event : content::EventCatalog())
    if (event.id != EventId::T23) seen.insert(event.id);
  FlowStrongSeat strong;
  // 普通战斗必定掉落金币和药水，便于发现任一奖励误发。
  content::AdventureRun run({strong.Seat(kHostSeat), strong.Seat(kGuestSeat)},
                            route, seed, seen, {15, 15, 35, 35, 100},
                            content::AdventureMode::Campaign, std::nullopt,
                            true);
  AdventureFlowPair pair(run, seed);
  for (int node = 0; node < 4; ++node) {
    pair.Enter(node, Phase::Campfire);
    Require(pair.Submit(kHostSeat, Action::Camp, 0) &&
                pair.Submit(kGuestSeat, Action::Camp, 0),
            "Both seats must rest to reach the arena");
  }
  pair.Enter(4, Phase::Chest);
  Require(pair.Submit(kHostSeat, Action::LeaveRoom) &&
              pair.Submit(kGuestSeat, Action::LeaveRoom),
          "Both seats must skip the floor-five chest");
  pair.Enter(arena, Phase::Event);
  const auto before = pair.View();
  Require(
      before.stage == 1 && before.floor == 6 && before.players.size() == 2 &&
          run.Rooms().Current() && run.Rooms().Current()->id == EventId::T23 &&
          before.eventGroup == 0 && before.eventOptions.size() == 2 &&
          before.eventOptions[0].find("登台") == 0 &&
          before.eventOptions[1].find("离开") == 0,
      "Expected the real T23 entry and first-round option IDs at floor six");

  const auto waitForVotes = [&](EventPhase phase, int group, int hostVote) {
    const auto view = pair.View();
    const auto* room = run.Rooms().Current();
    Require(
        view.phase == Phase::Event && view.current == arena &&
            view.eventGroup == group && view.eventChoice == -1 &&
            view.players.at(0).vote == hostVote &&
            view.players.at(1).vote == -1 && room && room->phase == phase &&
            room->votes.count(kGuestSeat) == 0 && !pair.TakePendingBattle() &&
            !run.Rooms().Receipt(arena),
        "T23 must wait in the same round without starting a fight or paying a reward");
  };
  const auto fight = [&](protocol::BattleId pending, bool isRematch) {
    const auto ready = pair.View();
    Require(ready.phase == Phase::Battle && ready.stage == before.stage &&
                ready.floor == before.floor && ready.current == arena &&
                run.Rooms().Rooms().Current() ==
                    static_cast<content::MapNodeId>(arena),
            "T23 battle must start from the same event node");
    const auto started = pair.StartBattle(run, pending);
    const auto id = network::ToBattle(pending);
    const auto* opponent =
        content::FindMonster(isRematch ? 111 : 101);  // S01 对阵 W01。
    const auto* room = run.Rooms().Current();
    Require(
        !started.error && !started.update.stopped && started.update.frame &&
            run.StartedSetup() && room && room->battle == id &&
            room->rematch == isRematch && opponent &&
            run.StartedSetup()->encounter ==
                content::EnemyLineup{opponent->duo.id} &&
            started.update.frame->snapshot.enemies.size() == 1 &&
            !pair.TakePendingBattle(),
        "T23 must start exactly one battle with the prescribed lineup for this round");
    const auto lineup = run.StartedSetup()->encounter;
    DriveAdventureBattleToEnd(run, id);
    Require(run.Snapshot().outcome == battle::BattleOutcome::Victory,
            "T23 did not end in an actual BattleSystem victory");
    const auto settled = run.Finish();
    Require(
        settled && settled->outcome == battle::BattleOutcome::Victory &&
            !run.StartedSetup(),
        "T23 victory did not settle or incorrectly opened ordinary card rewards");
    pair.PublishBattleFinish(settled);
    return lineup;
  };
  const auto checkLoot = [&](int goldDelta, bool wonRelic) {
    const auto view = pair.View();
    for (std::size_t i = 0; i < before.players.size(); ++i) {
      const auto& initial = before.players[i];
      const auto& player = view.players.at(i);
      const auto id = battle::PlayerId{initial.player};
      const auto* assets = run.Resources().Assets(id);
      Require(assets && player.player == initial.player &&
                  player.gold == initial.gold + goldDelta &&
                  run.Resources().Players().at(i).gold == player.gold &&
                  player.cards.empty() && player.relicChoices.empty() &&
                  !run.PendingCardRewardGroup(id) &&
                  player.deckSize == initial.deckSize &&
                  player.potions == initial.potions && assets->drops.empty() &&
                  !assets->showingDrop && assets->pending.empty(),
              "T23 granted ordinary combat loot or the wrong gold amount");
      auto expectedRelics = initial.relics;
      const auto offer = assets->relicOffers.find(arenaKey);
      if (wonRelic) {
        Require(offer != assets->relicOffers.end() && offer->second.closed &&
                    offer->second.slots.size() == 1 &&
                    offer->second.slots.front().taken,
                "T23 must close exactly one paid-out relic slot for each seat");
        const auto reward = offer->second.slots.front().id;
        const auto* info = content::FindRelicInfo(reward);
        const auto wireId = static_cast<std::uint64_t>(reward);
        Require(info && info->source == content::RelicSource::Regular &&
                    info->rarity == content::Rarity::Uncommon &&
                    std::find(expectedRelics.begin(), expectedRelics.end(),
                              wireId) == expectedRelics.end() &&
                    assets->pool.Seen(reward) &&
                    assets->relics.count(reward) == 1,
                "T23 must grant one new regular uncommon relic per seat");
        expectedRelics.push_back(wireId);
      } else {
        Require(offer == assets->relicOffers.end(),
                "T23 opened a relic offer before a rematch victory");
      }
      Require(player.relics == expectedRelics &&
                  assets->relics.size() == expectedRelics.size(),
              "T23 published a missing, extra or duplicate relic");
    }
  };

  Require(!pair.Submit(kGuestSeat, Action::EventVote, 0, 1),
          "T23 accepted a rematch token on entry");
  waitForVotes(EventPhase::Choosing, 0, -1);
  Require(pair.Submit(kHostSeat, Action::EventVote, 0),
          "T23 host challenge vote failed");
  waitForVotes(EventPhase::Choosing, 0, 0);
  Require(pair.Submit(kGuestSeat, Action::EventVote, 0),
          "T23 guest challenge vote failed");
  const auto first = pair.TakePendingBattle();
  Require(first && *first != protocol::BattleId{0},
          "T23 did not request the first battle");
  const auto firstLineup = fight(*first, false);
  waitForVotes(EventPhase::Rematch, 1, -1);
  const auto decision = pair.View();
  Require(decision.eventOptions.size() == 2 &&
              decision.eventOptions[0].find("收手") == 0 &&
              decision.eventOptions[1].find("加赛") == 0,
          "First victory must publish 0=收手 and 1=加赛 over TCP");
  checkLoot(0, false);

  const int option = rematch ? 1 : 0;
  Require(pair.Submit(kHostSeat, Action::EventVote, option, 1),
          "T23 host second-round vote failed");
  waitForVotes(EventPhase::Rematch, 1, option);
  Require(!pair.Submit(kGuestSeat, Action::EventVote, 0),
          "T23 accepted a stale first-round challenge");
  waitForVotes(EventPhase::Rematch, 1, option);
  checkLoot(0, false);
  Require(pair.Submit(kGuestSeat, Action::EventVote, option, 1),
          "T23 guest second-round vote failed");
  const auto second = pair.TakePendingBattle();
  if (rematch) {
    Require(second && *second != protocol::BattleId{0} && *second != *first,
            "Both rematch votes must request a fresh BattleId");
    Require(fight(*second, true) != firstLineup,
            "T23 rematch reused the first battle's lineup");
  } else {
    Require(!second, "T23 taking gold incorrectly started a second fight");
  }

  const auto paid = pair.View();
  const auto* receipt = run.Rooms().Receipt(arena);
  const int gold = rematch ? 0 : 45;
  Require(paid.phase == Phase::Map && paid.current == arena &&
              paid.available == std::vector{6} && receipt &&
              receipt->id == EventId::T23 && receipt->changes.size() == 2,
          "T23 must settle both seats and return to the map");
  for (std::size_t i = 0; i < receipt->changes.size(); ++i) {
    const auto& change = receipt->changes[i];
    Require(
        change.player == battle::PlayerId{before.players[i].player} &&
            change.goldDelta == gold &&
            (rematch ? change.request == content::EventRequest::UncommonRelic
                     : !change.request),
        "T23 receipt did not record the correct result for each seat");
  }
  checkLoot(gold, rematch);
  Require(!pair.Replay(kGuestSeat, Action::EventVote, option, 1) &&
              !pair.Submit(kHostSeat, Action::EventVote, option, 1) &&
              !run.SettleEvent() && !pair.TakePendingBattle(),
          "T23 allowed replay of a completed settlement");
  checkLoot(gold, rematch);
  pair.Enter(6, Phase::Shop);
  std::cout << "[PASS] OnlineAdventureFlow: T23 "
            << (rematch ? "rematch relics" : "take gold") << '\n';
}

/***************************************************************************
  函数名称：CheckFullOnlineAdventureFlow
  功    能：验证已满联机冒险流程的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckFullOnlineAdventureFlow() {
  constexpr std::uint64_t seed = 236;
  auto map = cts::content::GenerateStageMap(1, seed);
  Require(map.has_value(), "Stage map generation failed");
  FlowStrongSeat strong;
  std::vector<cts::content::AdventureSeat> seats;
  // 路线测试不使用防御牌组，提高测试席位耐力，以便用真实卡牌完成缩放后更长的巨龙战。
  seats.push_back(strong.Seat(cts::battle::PlayerId{1}, 800));
  seats.push_back(strong.Seat(cts::battle::PlayerId{2}, 800));
  cts::content::AdventureRun run(seats, std::move(*map), seed);
  network::OnlineAdventureFlow flow(run, seed);
  flow.Initialize();
  std::map<int, int> visited_types;
  int steps = 0;
  while (steps++ < 2000) {
    auto view = flow.View();
    std::vector<std::uint8_t> encoded =
        network::EncodeOnlineAdventureView(view);
    network::OnlineAdventureView decoded;
    Require(network::DecodeOnlineAdventureView(encoded, decoded) &&
                decoded.revision == view.revision &&
                decoded.phase == view.phase &&
                decoded.nodes.size() == view.nodes.size() &&
                decoded.players.size() == view.players.size(),
            "Adventure view codec mismatch");

    auto submit = [&](int seat, network::OnlineAdventureAction action) {
      const cts::battle::PlayerId player{static_cast<std::uint64_t>(seat + 1)};
      return flow.Apply(player, action);
    };
    if (view.phase == network::OnlineAdventurePhase::Map) {
      Require(!view.available.empty(), "Map has no available node");
      auto priority = [&](cts::content::RoomType type) {
        switch (type) {
          case cts::content::RoomType::Event:
            return 0;
          case cts::content::RoomType::Shop:
            return 1;
          case cts::content::RoomType::Campfire:
            return 2;
          case cts::content::RoomType::Chest:
            return 3;
          case cts::content::RoomType::Elite:
            return 4;
          case cts::content::RoomType::Boss:
            return 5;
          case cts::content::RoomType::Monster:
            return 6;
          case cts::content::RoomType::Dragon:
            return 7;
        }
        return 8;
      };
      int chosen = view.available[0];
      int best = 99;
      for (const int id : view.available) {
        for (const auto& node : view.nodes) {
          if (node.id == id && priority(node.type) < best) {
            best = priority(node.type);
            chosen = id;
          }
        }
      }
      network::OnlineAdventureAction action;
      action.type = network::OnlineAdventureActionType::MapVote;
      action.arg = chosen;
      Require(submit(0, action), "Flow host map vote failed");
      Require(submit(1, action), "Flow guest map vote failed");
      const auto next = flow.View();
      Require(next.current == chosen, "Same vote did not enter node");
      ++visited_types[static_cast<int>(next.phase)];
    } else if (view.phase == network::OnlineAdventurePhase::Battle) {
      const auto pending = flow.TakePendingBattle();
      Require(pending.has_value(), "Battle phase missing pending battle");
      const auto battle =
          cts::battle::BattleId{static_cast<std::uint64_t>(*pending)};
      const auto started = run.StartBattle(battle, flow.BattleSeed(*pending));
      Require(!started.error.has_value(), "Flow battle start failed");
      DriveAdventureBattleToEnd(run, battle);
      const auto settlement = run.Finish();
      Require(settlement.has_value() && flow.OnBattleFinished(settlement),
              "Flow battle finish failed");
    } else if (view.phase == network::OnlineAdventurePhase::RewardCards) {
      bool any = false;
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done) continue;
        network::OnlineAdventureAction action;
        action.type = network::OnlineAdventureActionType::ChooseCard;
        action.arg = -1;
        action.arg2 = pv.rewardCardGroup;
        Require(submit(seat, action), "Flow reward card action failed");
        any = true;
      }
      Require(any, "RewardCards phase has no pending seat");
    } else if (view.phase == Phase::RewardPotion) {
      bool any = false;
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players.at(static_cast<std::size_t>(seat));
        if (pv.done) continue;
        Require(submit(seat, PotionAction(Action::ChoosePotionReward, pv, -2)),
                "Flow potion skip failed");
        any = true;
      }
      Require(any, "RewardPotion phase has no pending seat");
    } else if (view.phase == network::OnlineAdventurePhase::RewardRelic ||
               view.phase == network::OnlineAdventurePhase::Chest ||
               view.phase == network::OnlineAdventurePhase::Shop) {
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done) continue;
        network::OnlineAdventureAction action;
        if (view.phase == network::OnlineAdventurePhase::Shop) {
          action.type = network::OnlineAdventureActionType::LeaveRoom;
          Require(submit(seat, action), "Flow shop leave failed");
        } else {
          action.type = network::OnlineAdventureActionType::ChooseRelic;
          int slot = -1;
          for (std::size_t i = 0; i < pv.relicChoices.size(); ++i) {
            if (!pv.relicChoices[i].taken) {
              slot = static_cast<int>(i);
              break;
            }
          }
          action.arg = slot;
          Require(submit(seat, action), "Flow relic action failed");
        }
      }
    } else if (view.phase == network::OnlineAdventurePhase::RewardBossRelic) {
      bool any = false;
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done) continue;
        Require(!pv.relicChoices.empty(), "Boss relic choices missing");
        network::OnlineAdventureAction action;
        action.type = network::OnlineAdventureActionType::ChooseBossRelic;
        action.arg = 0;
        const auto id = cts::battle::RelicDefinitionId{
            static_cast<std::uint32_t>(pv.relicChoices.front().id)};
        const bool stamp =
            id == content::BossRelicId(content::StageBoss::Mirror, 3);
        const std::size_t count = id == content::GeneralBossRelicId(12)   ? 3
                                  : id == content::GeneralBossRelicId(14) ? 2
                                  : stamp                                 ? 1
                                                                          : 0;
        if (count > 0) {
          const auto& legal =
              stamp ? pv.bossStampTargets : pv.bossEditableTargets;
          Require(legal.size() >= count,
                  "Flow boss relic is missing its required targets");
          action.type = Action::ConfirmBossRelicTargets;
          action.arg2 = view.stage;
          action.targets.assign(legal.begin(), legal.begin() + count);
        }
        Require(submit(seat, action), "Flow boss relic action failed");
        any = true;
      }
      Require(any, "Boss relic phase has no pending seat");
    } else if (view.phase == network::OnlineAdventurePhase::Campfire) {
      bool any = false;
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done) continue;
        network::OnlineAdventureAction action;
        action.type = network::OnlineAdventureActionType::Camp;
        action.arg = 0;
        action.arg2 = -1;
        Require(submit(seat, action), "Flow camp action failed");
        any = true;
      }
      Require(any, "Campfire phase has no pending seat");
    } else if (view.phase == network::OnlineAdventurePhase::Event) {
      bool any = false;
      for (int seat = 0; seat < 2 && !any; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.eventTargetOption >= 0 && !pv.done) {
          Require(pv.eventTargetSlots.size() >= pv.eventTargetMin,
                  "Flow event cannot satisfy its target rule");
          network::OnlineAdventureAction action;
          action.type = Action::ConfirmEventTargets;
          action.arg = pv.eventTargetOption;
          action.arg2 = view.current;
          action.targets.assign(
              pv.eventTargetSlots.begin(),
              pv.eventTargetSlots.begin() + pv.eventTargetMin);
          Require(submit(seat, action),
                  "Flow event target confirmation failed");
          any = true;
          continue;
        }
        if (pv.vote >= 0 || pv.done) continue;
        for (std::size_t option = 0; option < view.eventOptions.size();
             ++option) {
          network::OnlineAdventureAction action;
          action.type = network::OnlineAdventureActionType::EventVote;
          action.arg = static_cast<int>(option);
          if (view.eventGroup == 1) action.arg2 = view.eventGroup;
          if (view.eventTrade && option == 0) {
            if (pv.eventTradeCandidates.empty()) continue;
            action.arg2 = static_cast<int>(pv.eventTradeCandidates.front());
          }
          if (submit(seat, action)) {
            any = true;
            break;
          }
        }
      }
      Require(any, "Event phase cannot accept any vote");
    } else if (view.phase == network::OnlineAdventurePhase::EventCards) {
      bool any = false;
      for (int seat = 0; seat < 2; ++seat) {
        const auto& pv = view.players[static_cast<std::size_t>(seat)];
        if (pv.done || pv.cards.empty()) continue;
        network::OnlineAdventureAction action;
        action.type = network::OnlineAdventureActionType::EventCard;
        action.arg = 0;
        action.arg2 = view.eventGroup;
        Require(submit(seat, action), "Flow event card action failed");
        any = true;
      }
      Require(any, "EventCards phase has no pending seat");
    } else if (view.phase == network::OnlineAdventurePhase::Finished ||
               view.phase == network::OnlineAdventurePhase::Defeat) {
      if (view.phase != network::OnlineAdventurePhase::Finished || !view.won ||
          !run.Won()) {
        std::string detail =
            "Full online adventure flow did not finish in victory phase=" +
            std::to_string(static_cast<int>(view.phase)) +
            " won=" + std::to_string(view.won) +
            " runWon=" + std::to_string(run.Won()) +
            " steps=" + std::to_string(steps) +
            " stage=" + std::to_string(view.stage) + " hp=";
        for (const auto& pv : view.players) {
          detail +=
              std::to_string(pv.hp) + "/" + std::to_string(pv.maxHp) + ",";
        }
        throw std::runtime_error(detail);
      }
      Require(view.stage == 4 && run.Resources().Players().size() == 2,
              "Full online adventure final stage or players invalid");
      RequireSharedStatistics(view, decoded);
      Require(
          view.statistics->outcome == battle::BattleOutcome::Victory &&
              !view.statistics->active && !view.statistics->fights.empty() &&
              view.statistics->fights.back().room ==
                  content::RoomType::Dragon &&
              view.statistics->fights.back().outcome ==
                  battle::BattleOutcome::Victory &&
              view.statistics->fights.back().seats.size() == 2,
          "Dragon victory must survive the view codec as a settled two-seat recap");
      Require(visited_types.count(
                  static_cast<int>(network::OnlineAdventurePhase::Event)) > 0 &&
                  visited_types.count(static_cast<int>(
                      network::OnlineAdventurePhase::Shop)) > 0,
              "Full flow did not exercise event and shop rooms");
      flow.OnBattleFinished(std::nullopt);
      std::cout
          << "[PASS] OnlineAdventureFlow: two-player map, rooms, rewards, boss relics, "
             "stage advance and dragon victory\n";
      return;
    } else {
      Require(false, "Unknown adventure phase");
    }
  }
  {
    auto view = flow.View();
    std::string detail =
        "Full online adventure flow exceeded step budget phase=" +
        std::to_string(static_cast<int>(view.phase)) +
        " steps=" + std::to_string(steps) +
        " stage=" + std::to_string(view.stage);
    throw std::runtime_error(detail);
  }
}

}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行联机大厅相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  bool ok = true;
  try {
    CheckDiscoveryJoinAndReady();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby discovery: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckDirectJoinAndRejections();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby direct: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckAimedDamagePreview();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] aim preview: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineAncientTargets(cts::content::ancient::A03);
    CheckOnlineAncientTargets(cts::content::ancient::A05);
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby classic Ancient: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckAdventureStartAndBattleSync();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby adventure: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineReplayDisplay(false);
    CheckOnlineReplayDisplay(true);
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby replay display: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlinePlayableBattleLoop(false);
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby playable loop: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlinePlayableBattleLoop(true);
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby reconnect: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineDefeatStatistics();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby terminal statistics: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckSavedBattleResumeAndCompletion();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby saved battle resume: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckStoppedAdventureDoesNotSettle();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby technical stop: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineGeneralBossTargets();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow general boss targets: " << e.what()
              << '\n';
    ok = false;
  }
  try {
    CheckOnlineBossStamp();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow B04-3: " << e.what() << '\n';
    return 1;
  }
  try {
    CheckShopMembership();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow SH09: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineDollyMirror();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow SH04: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckOnlineEventCardReceipt();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] Online event card receipt: " << e.what() << std::endl;
    ok = false;
  }
  try {
    CheckT27TradeTargets();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow T27: " << e.what() << '\n';
    ok = false;
  }
  for (const bool rematch : {true, false}) {
    try {
      CheckT23Arena(rematch);
    } catch (const std::exception& e) {
      std::cerr << "[FAIL] OnlineAdventureFlow T23 "
                << (rematch ? "rematch" : "take gold") << ": " << e.what()
                << '\n';
      ok = false;
    }
  }
  try {
    CheckHostSeedRoll();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby seed: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckPotionRewardsAndInventory();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow potions: " << e.what() << '\n';
    ok = false;
  }
  try {
    CheckEventAndRelicPotionSources();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow event/relic potions: " << e.what()
              << '\n';
    ok = false;
  }
  try {
    CheckFullOnlineAdventureFlow();
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineAdventureFlow full run: " << e.what() << '\n';
    ok = false;
  }
  return ok ? 0 : 1;
}
