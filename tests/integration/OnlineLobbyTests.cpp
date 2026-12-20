/***************************************************************************
  文件名称：OnlineLobbyTests.cpp
  功    能：验证联机大厅控制器的房间发现、点击加入、准备状态和手动直连兜底。
  调用关系：独立 CTest 目标 cts_online_lobby_tests；仅本机回环真实 TCP/UDP。
  说    明：使用临时 UDP 发现端口，避免与本机其他测试或真实房间冲突。
 ***************************************************************************/
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>

#include "Common/BattleFacadeAdapter.h"
#include "Integration/OnlineBattleView.h"
#include "Network/OnlineLobby.h"

namespace {
namespace network = cts::network;
namespace protocol = cts::protocol;

void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

template <typename Predicate>
void Pump(network::OnlineLobby& host, network::OnlineLobby& guest, Predicate done,
          bool refresh = false) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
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

network::RoomDiscoveryConfig HostConfig() {
  network::RoomDiscoveryConfig config;
  config.discoveryPort = 0;
  config.queryInterval = std::chrono::milliseconds(50);
  config.refreshMinInterval = std::chrono::milliseconds(10);
  config.roomTtl = std::chrono::milliseconds(4000);
  config.queryLifetime = std::chrono::milliseconds(10000);
  return config;
}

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

void CheckDiscoveryJoinAndReady() {
  network::OnlineLobby host;
  Require(host.StartHost("测试房间", "房主", nullptr, protocol::RoomId{8888}, HostConfig()),
          "Host failed to start");
  Require(host.Hosting() && host.HostRoomId() == protocol::RoomId{8888} &&
              host.HostTcpPort() != 0 && host.HostDiscoveryPort() != 0,
          "Host ports or room identity invalid");
  network::OnlineLobby guest;
  Require(guest.StartDiscovery("访客", GuestConfig(host.HostDiscoveryPort())),
          "Guest discovery failed to start");
  Pump(host, guest, [&] { return !guest.Rooms().empty(); }, true);
  const auto rooms = guest.Rooms();
  Require(rooms.size() == 1 && rooms[0].room == protocol::RoomId{8888} &&
              rooms[0].roomName == "测试房间" && rooms[0].hostName == "房主" &&
              rooms[0].hostAddress == "127.0.0.1" &&
              rooms[0].tcpPort == host.HostTcpPort() && rooms[0].playerCount == 1 &&
              rooms[0].joinable, "Discovered room fields invalid");
  Require(guest.JoinRoom(rooms[0]), "Click join failed");
  Pump(host, guest, [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.HostRoomState().players.size() == 2, "Host did not register guest");
  Require(host.ReadyHost(true) && guest.ReadyGuest(true), "Ready request failed");
  Pump(host, guest, [&] { return host.BothReady() && guest.GuestRoomState().has_value() &&
                                 guest.GuestRoomState()->players.size() == 2 &&
                                 guest.GuestRoomState()->players[0].ready &&
                                 guest.GuestRoomState()->players[1].ready; });
  host.StopHost();
  size_t polls = 0;
  while (guest.GuestConnected() && polls < 200) {
    guest.Poll();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    ++polls;
  }
  guest.Poll();
  Require(!guest.GuestConnected() && !guest.LastError().empty(),
          "Guest did not report host shutdown");
  std::cout << "[PASS] OnlineLobby: discovery, join, both ready and host shutdown\n";
}

void CheckDirectJoinAndRejections() {
  network::OnlineLobby host;
  Require(host.StartHost("直连房间", "房主二", nullptr, protocol::RoomId{9999}, HostConfig()),
          "Second host failed to start");
  network::OnlineLobby guest;
  Require(!guest.JoinDirect("", 0, protocol::RoomId{9999}) && !guest.LastError().empty(),
          "Invalid direct target accepted");
  Require(guest.JoinDirect("127.0.0.1", host.HostTcpPort(), protocol::RoomId{9999}),
          "Direct join connection failed");
  Pump(host, guest, [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(guest.GuestRejectReason() == protocol::JoinRejectReason::None,
          "Valid direct join reported rejection");

  network::OnlineLobby wrongRoomHost;
  Require(wrongRoomHost.StartHost("空房间", "房主三", nullptr, protocol::RoomId{7777},
                                  HostConfig()),
          "Third host failed to start");
  network::OnlineLobby wrongGuest;
  Require(wrongGuest.JoinDirect("127.0.0.1", wrongRoomHost.HostTcpPort(),
                                protocol::RoomId{1234}),
          "Wrong room request did not connect");
  Pump(wrongRoomHost, wrongGuest, [&] {
    return wrongGuest.GuestRejectReason() == protocol::JoinRejectReason::RoomNotFound &&
           wrongGuest.LastError() == "房间不存在，可能已关闭";
  });
  Require(!wrongGuest.GuestJoined(), "Wrong room accepted");
  std::cout << "[PASS] OnlineLobby: direct join and room-not-found feedback\n";
}

void CheckAdventureStartAndBattleSync() {
  network::OnlineLobby host;
  Require(host.StartAdventureHost("冒险房间", "房主一", 20261220, protocol::RoomId{6789},
                                  HostConfig()),
          "Adventure host failed to start");
  Require(host.HostRun() != nullptr && host.HostAdventureHost() != nullptr &&
              host.HostClient() != nullptr,
          "Adventure host state missing");
  Require(!host.StartAdventureBattle() && !host.LastError().empty(),
          "Battle started before both players ready");

  network::OnlineLobby guest;
  Require(guest.StartDiscovery("访客一", GuestConfig(host.HostDiscoveryPort())),
          "Adventure guest discovery failed");
  Pump(host, guest, [&] { return !guest.Rooms().empty(); }, true);
  Require(guest.JoinRoom(guest.Rooms()[0]), "Adventure guest join failed");
  Pump(host, guest, [&] { return host.Host()->GuestJoined() && guest.GuestJoined(); });
  Require(host.ReadyHost(true) && guest.ReadyGuest(true), "Adventure ready failed");
  Pump(host, guest, [&] {
    return host.BothReady() && guest.GuestRoomState().has_value() &&
           guest.GuestRoomState()->players.size() == 2 &&
           guest.GuestRoomState()->players[0].ready &&
           guest.GuestRoomState()->players[1].ready;
  });
  Require(host.StartAdventureBattle(), "Adventure battle start failed");
  Pump(host, guest, [&] { return host.HostBattleStarted() && guest.GuestBattleStarted(); });

  const auto host_snapshot = host.HostClient()->latestSnapshot();
  const auto guest_snapshot = guest.GuestClient()->latestSnapshot();
  Require(host_snapshot && guest_snapshot &&
              host_snapshot->stamp.battle == guest_snapshot->stamp.battle,
          "Battle snapshots missing or mismatched");
  Require(host_snapshot->players.size() == 2 && !host_snapshot->enemies.empty(),
          "Battle content missing");
  Require(guest.GuestClient()->Session()->CurrentSetup().has_value(),
          "Guest did not receive authoritative setup");

  auto host_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*host.HostClient()),
      cts::battle::PlayerId{1});
  auto guest_facade = std::make_unique<cocosthespire::BattleFacadeAdapter>(
      std::make_unique<cocosthespire::OnlineBattleView>(*guest.GuestClient()),
      cts::battle::PlayerId{2});
  Require(host_facade->GetState().ally.present && guest_facade->GetState().ally.present,
          "Ally view missing in online facade");
  Require(!host_facade->GetState().hand.empty() && !guest_facade->GetState().hand.empty(),
          "Local hand missing in online facade");
  Require(host_facade->GetState().player.hp == host_snapshot->players[0].combatant.hp &&
              guest_facade->GetState().player.hp == host_snapshot->players[1].combatant.hp,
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
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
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
  Require(round_advanced, "Round did not advance after both players ended turns");
  Require(guest_facade->Revision() > guest_revision, "Guest revision did not advance");
  host.StopHost();
  std::cout << "[PASS] OnlineLobby: adventure start, online facade and round sync\n";
}

}  // namespace

int main() {
  bool ok = true;
  try { CheckDiscoveryJoinAndReady(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby discovery: " << e.what() << '\n';
    ok = false;
  }
  try { CheckDirectJoinAndRejections(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby direct: " << e.what() << '\n';
    ok = false;
  }
  try { CheckAdventureStartAndBattleSync(); }
  catch (const std::exception& e) {
    std::cerr << "[FAIL] OnlineLobby adventure: " << e.what() << '\n';
    ok = false;
  }
  return ok ? 0 : 1;
}
