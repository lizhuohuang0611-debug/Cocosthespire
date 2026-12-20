/***************************************************************************
  文件名称：OnlineLobbyTests.cpp
  功    能：验证联机大厅控制器的房间发现、点击加入、准备状态和手动直连兜底。
  调用关系：独立 CTest 目标 cts_online_lobby_tests；仅本机回环真实 TCP/UDP。
  说    明：使用临时 UDP 发现端口，避免与本机其他测试或真实房间冲突。
 ***************************************************************************/
#include <chrono>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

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
  return ok ? 0 : 1;
}
