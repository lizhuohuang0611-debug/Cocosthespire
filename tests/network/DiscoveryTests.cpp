/***************************************************************************
  文件名称：DiscoveryTests.cpp
  功    能：验证发现相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 FakeBattleCore、HostSession、OnlineBattleClient 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "FakeBattleCore.h"
#include "Network/HostSession.h"
#include "Network/OnlineBattleClient.h"
#include "Network/RoomDiscovery.h"
#include "Network/TcpSocket.h"
#include "Network/UdpSocket.h"
#include "Protocol/DiscoveryCodec.h"
#include "TestSupport.h"

namespace cts::test {

namespace {

using namespace cts::network;
namespace protocol = cts::protocol;

constexpr protocol::RoomId kDiscoveryRoom{42};

/***************************************************************************
  类型名称：FakeClock
  功    能：保存模拟时钟相关的当前时间。
  说    明：通过 Fn、Advance 提供相关操作。
 ***************************************************************************/
struct FakeClock {
  DiscoveryTimePoint now = DiscoveryTimePoint(std::chrono::seconds(10000));

  /***************************************************************************
    函数名称：Fn
    功    能：获取函数信息。
    输入参数：无。
    返 回 值：发现时钟。
    说    明：由 FakeClock 提供，使用当前实例的状态。
   ***************************************************************************/
  DiscoveryClock Fn() {
    return [this]() { return now; };
  }

  /***************************************************************************
    函数名称：Advance
    功    能：推进当前测试流程。
    输入参数：delta：变化量。
    返 回 值：无。
    说    明：由 FakeClock 提供，使用当前实例的状态。
   ***************************************************************************/
  void Advance(std::chrono::milliseconds delta) { now += delta; }
};

/***************************************************************************
  函数名称：MakeHost
  功    能：计算房主会话对象中的构造房主。
  输入参数：room：房间标识，默认为 kDiscoveryRoom；name：标识对象的名称，
            默认为 "HostPlayer"。
  返 回 值：由调用方独占的房主会话对象。
  说    明：处理过程中调用 TcpSocket::Listen。
 ***************************************************************************/
std::unique_ptr<HostSession> MakeHost(protocol::RoomId room = kDiscoveryRoom,
                                      const std::string& name = "HostPlayer") {
  std::string error;
  TcpSocket listener = TcpSocket::Listen("127.0.0.1", 0, 8, &error);
  return std::make_unique<HostSession>(std::move(listener), room, name,
                                       std::make_unique<FakeBattleCore>());
}

/***************************************************************************
  函数名称：LoopbackHostConfig
  功    能：取得回环房主配置。
  输入参数：port：通信端口。
  返 回 值：房间发现配置。
  说    明：供发现相关用例使用。
 ***************************************************************************/
RoomDiscoveryConfig LoopbackHostConfig(std::uint16_t port) {
  RoomDiscoveryConfig config;
  config.bindAddress = "127.0.0.1";
  config.discoveryPort = port;
  return config;
}

/***************************************************************************
  函数名称：LoopbackClientConfig
  功    能：取得回环客户端配置。
  输入参数：port：通信端口。
  返 回 值：房间发现配置。
  说    明：供发现相关用例使用。
 ***************************************************************************/
RoomDiscoveryConfig LoopbackClientConfig(std::uint16_t port) {
  RoomDiscoveryConfig config;
  config.bindAddress = "127.0.0.1";
  config.discoveryPort = port;
  config.queryTargets = {"127.0.0.1"};
  return config;
}

/***************************************************************************
  函数名称：MakeReply
  功    能：计算发现答复中的构造答复。
  输入参数：queryId：发现请求的查询编号；roomId：当前房间编号；tcpPort：TCP端口；
            playerCount：参与人数；phase：当前战斗阶段；roomName：房间名称；
            hostName：房主显示名称。
  返 回 值：发现答复。
  说    明：供发现相关用例使用。
 ***************************************************************************/
protocol::DiscoveryReply MakeReply(std::uint64_t queryId, std::uint64_t roomId,
                                   std::uint16_t tcpPort,
                                   std::uint8_t playerCount,
                                   protocol::DiscoveryRoomPhase phase,
                                   const std::string& roomName,
                                   const std::string& hostName) {
  protocol::DiscoveryReply reply;
  reply.queryId = queryId;
  reply.roomId = roomId;
  reply.tcpPort = tcpPort;
  reply.playerCount = playerCount;
  reply.maxPlayers = protocol::kDiscoveryMaxPlayers;
  reply.roomPhase = phase;
  reply.roomName = roomName;
  reply.hostName = hostName;
  return reply;
}

/***************************************************************************
  函数名称：ReceiveQuery
  功    能：接收查询。
  输入参数：socket：本次连接使用的套接字；query：房间发现请求；sourceAddress：数据报来源地址；
            sourcePort：数据报来源端口；timeoutMs：等待上限，单位为毫秒，默认为 2000。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 socket.ReceiveFrom、protocol::DecodeDiscoveryPacket。
 ***************************************************************************/
bool ReceiveQuery(UdpSocket& socket, protocol::DiscoveryQuery& query,
                  std::string& sourceAddress, std::uint16_t& sourcePort,
                  int timeoutMs = 2000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  std::uint8_t buffer[1024] = {};
  while (std::chrono::steady_clock::now() < deadline) {
    bool wouldBlock = false;
    const int received = socket.ReceiveFrom(
        buffer, sizeof(buffer), &sourceAddress, &sourcePort, &wouldBlock);
    if (received > 0) {
      protocol::DiscoveryPacket packet;
      if (protocol::DecodeDiscoveryPacket(
              buffer, static_cast<std::size_t>(received), packet) ==
              protocol::DiscoveryDecodeStatus::Ok &&
          packet.type == protocol::DiscoveryMessageType::Query) {
        query = packet.query;
        return true;
      }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return false;
}

/***************************************************************************
  函数名称：ExpectNoPacket
  功    能：预期无数据包。
  输入参数：socket：本次连接使用的套接字；waitMs：等待Ms。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 socket.ReceiveFrom。
 ***************************************************************************/
bool ExpectNoPacket(UdpSocket& socket, int waitMs) {
  std::uint8_t buffer[1024] = {};
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(waitMs);
  while (std::chrono::steady_clock::now() < deadline) {
    std::string address;
    std::uint16_t port = 0;
    bool wouldBlock = false;
    const int received = socket.ReceiveFrom(buffer, sizeof(buffer), &address,
                                            &port, &wouldBlock);
    if (received >= 0) {
      return false;
    }
    if (!wouldBlock) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return true;
}

/***************************************************************************
  函数名称：DrainPackets
  功    能：取得排空数据包。
  输入参数：socket：本次连接使用的套接字；timeoutMs：等待上限，单位为毫秒。
  返 回 值：字节列表列表。
  说    明：处理过程中调用 socket.ReceiveFrom。
 ***************************************************************************/
std::vector<std::vector<std::uint8_t>> DrainPackets(UdpSocket& socket,
                                                    int timeoutMs) {
  std::vector<std::vector<std::uint8_t>> packets;
  std::uint8_t buffer[2048] = {};
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  int quietChecks = 0;
  while (std::chrono::steady_clock::now() < deadline && quietChecks < 10) {
    std::string address;
    std::uint16_t port = 0;
    bool wouldBlock = false;
    const int received = socket.ReceiveFrom(buffer, sizeof(buffer), &address,
                                            &port, &wouldBlock);
    if (received > 0) {
      packets.emplace_back(buffer, buffer + received);
      quietChecks = 0;
    } else if (wouldBlock) {
      ++quietChecks;
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } else {
      break;
    }
  }
  return packets;
}

/***************************************************************************
  函数名称：SendReply
  功    能：发送答复。
  输入参数：responder：响应方；address：对端地址；port：通信端口；reply：本次答复。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 protocol::EncodeDiscoveryReply、responder.SendTo。
 ***************************************************************************/
bool SendReply(UdpSocket& responder, const std::string& address,
               std::uint16_t port, const protocol::DiscoveryReply& reply) {
  std::vector<std::uint8_t> bytes;
  if (!protocol::EncodeDiscoveryReply(reply, bytes)) {
    return false;
  }
  bool wouldBlock = false;
  return responder.SendTo(address, port, bytes, &wouldBlock) ==
         static_cast<int>(bytes.size());
}

/***************************************************************************
  函数名称：SendQueryPacket
  功    能：发送查询数据包。
  输入参数：socket：本次连接使用的套接字；address：对端地址；port：通信端口；
            queryId：发现请求的查询编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 protocol::EncodeDiscoveryQuery、socket.SendTo。
 ***************************************************************************/
bool SendQueryPacket(UdpSocket& socket, const std::string& address,
                     std::uint16_t port, std::uint64_t queryId) {
  protocol::DiscoveryQuery query;
  query.queryId = queryId;
  std::vector<std::uint8_t> bytes;
  if (!protocol::EncodeDiscoveryQuery(query, bytes)) {
    return false;
  }
  bool wouldBlock = false;
  return socket.SendTo(address, port, bytes, &wouldBlock) ==
         static_cast<int>(bytes.size());
}

/***************************************************************************
  函数名称：PumpDiscovery
  功    能：轮询发现。
  输入参数：host：房主；client：客户端；done：是否已经完成；timeoutMs：等待上限，单位为毫秒，
            默认为 2000。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host.Poll、client.Poll、done。
 ***************************************************************************/
template <typename Done>
bool PumpDiscovery(RoomDiscoveryHost& host, RoomDiscoveryClient& client,
                   Done done, int timeoutMs = 2000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  while (true) {
    host.Poll();
    client.Poll();
    if (done()) {
      return true;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

/***************************************************************************
  函数名称：PumpClient
  功    能：轮询客户端。
  输入参数：client：客户端；done：是否已经完成；timeoutMs：等待上限，单位为毫秒，默认为 2000。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 client.Poll、done。
 ***************************************************************************/
template <typename Done>
bool PumpClient(RoomDiscoveryClient& client, Done done, int timeoutMs = 2000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  while (true) {
    client.Poll();
    if (done()) {
      return true;
    }
    if (std::chrono::steady_clock::now() >= deadline) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

/***************************************************************************
  函数名称：TestUdpSocketBasics
  功    能：验证UDP套接字基础的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 UdpSocket::Bind、Check、receiver.IsValid。
 ***************************************************************************/
void TestUdpSocketBasics() {
  std::string error;
  UdpSocket receiver = UdpSocket::Bind("127.0.0.1", 0, false, &error);
  Check(receiver.IsValid() && receiver.LocalPort() != 0,
        "udp bind ephemeral port");
  UdpSocket sender = UdpSocket::Bind("127.0.0.1", 0, false, &error);
  Check(sender.IsValid() && sender.LocalPort() != 0, "udp bind second sender");

  UdpSocket conflict =
      UdpSocket::Bind("127.0.0.1", receiver.LocalPort(), false, &error);
  Check(!conflict.IsValid() && !error.empty(),
        "udp fixed port conflict rejected without reuse");

  std::uint8_t buffer[64] = {};
  std::string source;
  std::uint16_t sourcePort = 0;
  bool wouldBlock = false;
  Check(receiver.ReceiveFrom(buffer, sizeof(buffer), &source, &sourcePort,
                             &wouldBlock) < 0 &&
            wouldBlock,
        "udp empty receive reports wouldBlock");

  const std::vector<std::uint8_t> payload = {1, 2, 3, 4};
  Check(sender.SendTo("127.0.0.1", receiver.LocalPort(), payload,
                      &wouldBlock) == 4,
        "udp send to loopback succeeds");
  bool got = false;
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
  while (std::chrono::steady_clock::now() < deadline && !got) {
    const int received = receiver.ReceiveFrom(buffer, sizeof(buffer), &source,
                                              &sourcePort, &wouldBlock);
    if (received == 4) {
      got = buffer[0] == 1 && buffer[1] == 2 && buffer[2] == 3 &&
            buffer[3] == 4 && source == "127.0.0.1" &&
            sourcePort == sender.LocalPort();
    } else {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
  }
  Check(got, "udp receive keeps payload and source endpoint");

  Check(sender.SendTo("not-an-ip", receiver.LocalPort(), payload, &wouldBlock) <
            0,
        "udp send rejects invalid address");
  sender.Close();
  Check(!sender.IsValid() && sender.LocalPort() == 0,
        "udp close invalidates socket");

  const std::vector<std::string> broadcasts = ListIPv4BroadcastAddresses();
  Check(!broadcasts.empty() && broadcasts.front() == "255.255.255.255",
        "broadcast list starts with limited broadcast");
}

/***************************************************************************
  函数名称：TestHostLifecycleAndPortConflict
  功    能：验证房主生命周期与端口冲突的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MakeHost、LoopbackHostConfig、Check。
 ***************************************************************************/
void TestHostLifecycleAndPortConflict() {
  std::unique_ptr<HostSession> session = MakeHost();
  RoomDiscoveryHost host(LoopbackHostConfig(0));
  Check(
      !host.Start(*session, std::string(65, 'x')) && !host.LastError().empty(),
      "host start rejects overlong room name");
  Check(session->Port() != 0, "invalid discovery start keeps TCP listener");
  Check(!host.Start(*session, "\xFF") && !host.LastError().empty(),
        "host start rejects invalid UTF-8 room name");
  Check(host.Start(*session, "Room One") && host.Running() && host.Port() != 0,
        "host start binds ephemeral udp port");
  Check(!host.Start(*session, "Room Two") && host.Running(),
        "host start while running fails cleanly");
  host.Stop();
  host.Stop();
  Check(!host.Running() && host.Port() == 0,
        "host stop is repeatable and closes socket");

  UdpSocket blocker = UdpSocket::Bind("127.0.0.1", 0, false, nullptr);
  const std::uint16_t fixedPort = blocker.LocalPort();
  RoomDiscoveryHost conflictHost(LoopbackHostConfig(fixedPort));
  Check(!conflictHost.Start(*session, "Room One") &&
            !conflictHost.LastError().empty(),
        "host reports error when discovery udp port is occupied");
  Check(session->Port() != 0, "port conflict keeps direct TCP session usable");
  blocker.Close();
  Check(conflictHost.Start(*session, "Room One") &&
            conflictHost.Port() == fixedPort,
        "host start succeeds after conflicting socket closes");
  conflictHost.Stop();

  std::string error;
  TcpSocket listener = TcpSocket::Listen("127.0.0.1", 0, 8, &error);
  std::unique_ptr<HostSession> closedHost = std::make_unique<HostSession>(
      std::move(listener), kDiscoveryRoom, "HostPlayer",
      std::make_unique<FakeBattleCore>());
  closedHost->Close();
  RoomDiscoveryHost closedDiscovery(LoopbackHostConfig(0));
  Check(!closedDiscovery.Start(*closedHost, "Room One") &&
            !closedDiscovery.LastError().empty(),
        "host start rejects session without TCP listener");
}

/***************************************************************************
  函数名称：TestLiveHostAndClientDiscovery
  功    能：验证存活房主与客户端发现的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MakeHost、LoopbackHostConfig、Check。
 ***************************************************************************/
void TestLiveHostAndClientDiscovery() {
  std::unique_ptr<HostSession> session = MakeHost();
  RoomDiscoveryConfig hostConfig = LoopbackHostConfig(0);
  RoomDiscoveryHost host(hostConfig);
  Check(host.Start(*session, "Sky Room"), "live host discovery starts");

  RoomDiscoveryConfig clientConfig = LoopbackClientConfig(host.Port());
  clientConfig.queryInterval = std::chrono::milliseconds(40);
  clientConfig.refreshMinInterval = std::chrono::milliseconds(10);
  clientConfig.roomTtl = std::chrono::milliseconds(250);
  clientConfig.queryLifetime = std::chrono::milliseconds(500);
  RoomDiscoveryClient client(clientConfig);
  Check(client.Start() && client.Running(), "live client discovery starts");
  Check(!client.Start() && client.Running(),
        "live client second start fails cleanly");

  std::vector<DiscoveredRoom> rooms;
  const bool discovered = PumpDiscovery(host, client, [&]() {
    rooms = client.Rooms();
    return rooms.size() == 1;
  });
  Check(discovered, "live loopback query discovers host room");
  if (discovered) {
    const DiscoveredRoom& room = rooms.front();
    Check(room.room == kDiscoveryRoom && room.roomName == "Sky Room" &&
              room.hostName == "HostPlayer" &&
              room.hostAddress == "127.0.0.1" &&
              room.tcpPort == session->Port() && room.playerCount == 1 &&
              room.maxPlayers == 2 &&
              room.roomPhase == protocol::DiscoveryRoomPhase::Lobby &&
              room.joinable,
          "discovered room reflects live host fields and joinable state");
    Check(room.StableKey() ==
              "127.0.0.1:" + std::to_string(session->Port()) + "/42",
          "discovered room stable key uses endpoint and room id");
  }

  if (discovered) {
    const DiscoveredRoom room = rooms.front();
    GuestBattleClient guest(room.hostAddress, room.tcpPort, room.room,
                            "GuestPlayer");
    Check(guest.Valid(), "guest connects to discovered TCP endpoint");
    if (guest.Valid()) {
      guest.StartJoin();
      const bool joined = PumpDiscovery(host, client, [&]() {
        session->Poll();
        guest.Poll();
        return guest.JoinAccepted() && session->GuestJoined();
      });
      Check(joined,
            "guest joins using discovered endpoint through existing TCP flow");
      const bool updated = PumpDiscovery(host, client, [&]() {
        session->Poll();
        guest.Poll();
        const std::vector<DiscoveredRoom> latest = client.Rooms();
        return latest.size() == 1 && latest.front().playerCount == 2 &&
               !latest.front().joinable;
      });
      Check(updated,
            "discovery refreshes player count and joinable state live");
    }

    host.Stop();
    host.Stop();
    Check(!host.Running(), "stopping discovery host is repeatable");
    session->Poll();
    guest.Poll();
    Check(guest.Valid() && session->GuestConnected(),
          "stopping discovery does not disturb established TCP session");
    const bool expired = PumpDiscovery(
        host, client, [&]() { return client.Rooms().empty(); }, 1500);
    Check(expired, "stopped host entries expire after room TTL");

    client.Stop();
    client.Stop();
    Check(!client.Running() && client.Rooms().empty(),
          "client stop is repeatable and clears cache");
    Check(host.Start(*session, "Sky Room"),
          "host discovery restarts on fresh port");
    RoomDiscoveryConfig restartConfig = LoopbackClientConfig(host.Port());
    restartConfig.queryInterval = std::chrono::milliseconds(40);
    restartConfig.refreshMinInterval = std::chrono::milliseconds(10);
    restartConfig.roomTtl = std::chrono::milliseconds(250);
    RoomDiscoveryClient restarted(restartConfig);
    Check(restarted.Start(), "client start works again after stop");
    const bool rediscovered = PumpDiscovery(host, restarted, [&]() {
      session->Poll();
      guest.Poll();
      const std::vector<DiscoveredRoom> latest = restarted.Rooms();
      return latest.size() == 1 && latest.front().playerCount == 2 &&
             !latest.front().joinable;
    });
    Check(rediscovered, "restarted host discovery reports current full lobby");
    restarted.Stop();
    host.Stop();
  }
  client.Stop();
  host.Stop();
}

/***************************************************************************
  函数名称：TestScriptedResponderCacheAndDedupe
  功    能：验证预设响应方缓存与去重的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 UdpSocket::Bind、Check、responder.IsValid。
 ***************************************************************************/
void TestScriptedResponderCacheAndDedupe() {
  std::string error;
  UdpSocket responder = UdpSocket::Bind("127.0.0.1", 0, false, &error);
  Check(responder.IsValid(), "scripted responder binds loopback udp");
  FakeClock clock;
  RoomDiscoveryClient client(LoopbackClientConfig(responder.LocalPort()),
                             clock.Fn());
  Check(client.Start(), "scripted client starts and sends immediate query");
  protocol::DiscoveryQuery query;
  std::string clientAddress;
  std::uint16_t clientPort = 0;
  Check(ReceiveQuery(responder, query, clientAddress, clientPort),
        "responder receives first query");
  Check(query.queryId != 0, "query id is non-zero");

  std::vector<std::uint8_t> junk;
  junk.push_back(1);
  junk.push_back(2);
  junk.push_back(3);
  bool wouldBlock = false;
  responder.SendTo(clientAddress, clientPort, junk, &wouldBlock);
  std::vector<std::uint8_t> queryPacket;
  protocol::DiscoveryQuery stray;
  stray.queryId = 77;
  protocol::EncodeDiscoveryQuery(stray, queryPacket);
  responder.SendTo(clientAddress, clientPort, queryPacket, &wouldBlock);
  SendReply(responder, clientAddress, clientPort,
            MakeReply(999999, 5, 5000, 1, protocol::DiscoveryRoomPhase::Lobby,
                      "Unknown", "H"));
  client.Poll();
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  client.Poll();
  Check(client.Rooms().empty(),
        "invalid packets and unknown query ids are ignored");

  SendReply(responder, clientAddress, clientPort,
            MakeReply(query.queryId, 100, 5001, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Zeta", "HostA"));
  const bool gotA =
      PumpClient(client, [&]() { return client.Rooms().size() == 1; });
  Check(gotA, "valid reply adds cached room");
  if (gotA) {
    const DiscoveredRoom room = client.Rooms().front();
    Check(room.room == protocol::RoomId{100} && room.tcpPort == 5001 &&
              room.roomName == "Zeta" && room.hostName == "HostA" &&
              room.hostAddress == "127.0.0.1" && room.playerCount == 1 &&
              room.maxPlayers == 2 && room.joinable,
          "cached room uses recvfrom source IP and reply fields");
  }

  SendReply(responder, clientAddress, clientPort,
            MakeReply(query.queryId, 100, 5001, 2,
                      protocol::DiscoveryRoomPhase::Lobby, "Alpha", "HostA"));
  const bool updatedA = PumpClient(client, [&]() {
    const std::vector<DiscoveredRoom> rooms = client.Rooms();
    return rooms.size() == 1 && rooms.front().roomName == "Alpha" &&
           rooms.front().playerCount == 2 && !rooms.front().joinable;
  });
  Check(updatedA,
        "duplicate reply refreshes existing entry without duplicating");

  SendReply(responder, clientAddress, clientPort,
            MakeReply(query.queryId, 101, 5002, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Beta", "HostB"));
  SendReply(responder, clientAddress, clientPort,
            MakeReply(query.queryId, 100, 5003, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Gamma", "HostC"));
  const bool gotThree =
      PumpClient(client, [&]() { return client.Rooms().size() == 3; });
  Check(gotThree, "distinct endpoints are cached as separate entries");
  if (gotThree) {
    const std::vector<DiscoveredRoom> rooms = client.Rooms();
    Check(rooms.size() == 3 && rooms[0].roomName == "Beta" &&
              rooms[0].joinable && rooms[1].roomName == "Gamma" &&
              rooms[1].joinable && rooms[2].roomName == "Alpha" &&
              !rooms[2].joinable,
          "rooms are stably sorted joinable-first then by room name");
    Check(rooms[0].StableKey() != rooms[2].StableKey(),
          "same room id on different TCP port keeps distinct stable keys");
    Check(rooms[0].hostAddress == "127.0.0.1" &&
              rooms[1].hostAddress == "127.0.0.1",
          "all scripted replies keep actual source address");
  }

  SendReply(responder, clientAddress, clientPort,
            MakeReply(query.queryId, 100, 5001, 1,
                      protocol::DiscoveryRoomPhase::Starting, "AlphaStarting",
                      "HostA"));
  const bool phaseUpdated = PumpClient(client, [&]() {
    const std::vector<DiscoveredRoom> rooms = client.Rooms();
    return rooms.size() == 3 && rooms[2].roomName == "AlphaStarting" &&
           rooms[2].roomPhase == protocol::DiscoveryRoomPhase::Starting &&
           !rooms[2].joinable;
  });
  Check(phaseUpdated, "duplicate reply updates phase and joinable state");

  responder.SendTo(clientAddress, clientPort, junk, &wouldBlock);
  client.Poll();
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  client.Poll();
  Check(client.Rooms().size() == 3,
        "malformed packet does not disturb cached rooms");
  client.Stop();
}

/***************************************************************************
  函数名称：TestMultipleClientsEphemeralPorts
  功    能：验证多个客户端短暂端口的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 UdpSocket::Bind、Check、responder.IsValid。
 ***************************************************************************/
void TestMultipleClientsEphemeralPorts() {
  std::string error;
  UdpSocket responder = UdpSocket::Bind("127.0.0.1", 0, false, &error);
  Check(responder.IsValid(), "multi-client responder binds loopback udp");
  FakeClock clock;
  RoomDiscoveryConfig config = LoopbackClientConfig(responder.LocalPort());
  RoomDiscoveryClient first(config, clock.Fn());
  RoomDiscoveryClient second(config, clock.Fn());
  Check(first.Start() && second.Start(),
        "two clients bind separate ephemeral udp ports");
  protocol::DiscoveryQuery q1;
  protocol::DiscoveryQuery q2;
  std::string address1;
  std::string address2;
  std::uint16_t port1 = 0;
  std::uint16_t port2 = 0;
  Check(ReceiveQuery(responder, q1, address1, port1) &&
            ReceiveQuery(responder, q2, address2, port2),
        "responder receives queries from both clients");
  Check(address1 == "127.0.0.1" && address2 == "127.0.0.1" && port1 != 0 &&
            port2 != 0 && port1 != port2,
        "two clients use distinct non-zero source ports");
  SendReply(responder, address1, port1,
            MakeReply(q1.queryId, 55, 7000, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Shared", "Host"));
  SendReply(responder, address2, port2,
            MakeReply(q2.queryId, 55, 7000, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Shared", "Host"));
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
  bool both = false;
  while (std::chrono::steady_clock::now() < deadline) {
    first.Poll();
    second.Poll();
    const std::vector<DiscoveredRoom> firstRooms = first.Rooms();
    const std::vector<DiscoveredRoom> secondRooms = second.Rooms();
    if (firstRooms.size() == 1 && secondRooms.size() == 1 &&
        firstRooms.front().roomName == "Shared" &&
        secondRooms.front().roomName == "Shared" &&
        firstRooms.front().tcpPort == 7000 &&
        secondRooms.front().tcpPort == 7000) {
      both = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  Check(both, "both clients receive and cache their own unicast replies");
  first.Stop();
  second.Stop();
}

/***************************************************************************
  函数名称：TestAutoQueryRefreshThrottle
  功    能：验证自动查询刷新限流的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 UdpSocket::Bind、LoopbackClientConfig、responder.LocalPort。
 ***************************************************************************/
void TestAutoQueryRefreshThrottle() {
  std::string error;
  UdpSocket responder = UdpSocket::Bind("127.0.0.1", 0, false, &error);
  FakeClock clock;
  RoomDiscoveryClient client(LoopbackClientConfig(responder.LocalPort()),
                             clock.Fn());
  Check(client.Start(), "auto refresh client starts");
  protocol::DiscoveryQuery query;
  std::string address;
  std::uint16_t port = 0;
  Check(ReceiveQuery(responder, query, address, port),
        "initial query sent immediately");
  const std::uint64_t firstId = query.queryId;

  SendReply(responder, address, port,
            MakeReply(firstId, 1, 6000, 1, protocol::DiscoveryRoomPhase::Lobby,
                      "Cached", "H"));
  Check(PumpClient(client, [&]() { return client.Rooms().size() == 1; }),
        "room cached before refresh tests");

  clock.Advance(std::chrono::milliseconds(500));
  client.Poll();
  Check(ExpectNoPacket(responder, 30),
        "no auto query before one second interval");
  clock.Advance(std::chrono::milliseconds(500));
  client.Poll();
  protocol::DiscoveryQuery second;
  Check(ReceiveQuery(responder, second, address, port) &&
            second.queryId != firstId,
        "auto query fires at one second with new query id");

  client.Refresh();
  client.Poll();
  Check(ExpectNoPacket(responder, 20),
        "manual refresh throttled immediately after query");
  clock.Advance(std::chrono::milliseconds(249));
  client.Poll();
  Check(ExpectNoPacket(responder, 20), "manual refresh blocked before 250ms");
  clock.Advance(std::chrono::milliseconds(1));
  client.Poll();
  protocol::DiscoveryQuery third;
  Check(ReceiveQuery(responder, third, address, port) &&
            third.queryId != second.queryId,
        "manual refresh fires at 250ms boundary");
  Check(
      client.Rooms().size() == 1 && client.Rooms().front().roomName == "Cached",
      "refresh does not clear still-valid cached rooms");

  client.Refresh();
  client.Refresh();
  client.Poll();
  clock.Advance(std::chrono::milliseconds(250));
  client.Poll();
  protocol::DiscoveryQuery fourth;
  Check(ReceiveQuery(responder, fourth, address, port),
        "repeated refresh calls coalesce into one query");
  clock.Advance(std::chrono::milliseconds(100));
  client.Poll();
  Check(ExpectNoPacket(responder, 20), "coalesced refresh clears pending flag");

  clock.Advance(std::chrono::milliseconds(800));
  client.Poll();
  Check(ExpectNoPacket(responder, 20),
        "auto query waits full interval after manual refresh");
  clock.Advance(std::chrono::milliseconds(100));
  client.Poll();
  protocol::DiscoveryQuery fifth;
  Check(ReceiveQuery(responder, fifth, address, port),
        "auto query resumes after refresh");
  client.Stop();
}

/***************************************************************************
  函数名称：TestTtlAndDuplicateRefresh
  功    能：验证生存时间与重复刷新的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 UdpSocket::Bind、LoopbackClientConfig、responder.LocalPort。
 ***************************************************************************/
void TestTtlAndDuplicateRefresh() {
  std::string error;
  UdpSocket responder = UdpSocket::Bind("127.0.0.1", 0, false, &error);
  FakeClock clock;
  RoomDiscoveryConfig config = LoopbackClientConfig(responder.LocalPort());
  config.queryInterval = std::chrono::milliseconds(100000);
  config.queryLifetime = std::chrono::milliseconds(10000);
  RoomDiscoveryClient client(config, clock.Fn());
  Check(client.Start(), "ttl client starts");
  protocol::DiscoveryQuery query;
  std::string address;
  std::uint16_t port = 0;
  Check(ReceiveQuery(responder, query, address, port),
        "ttl client initial query received");

  SendReply(responder, address, port,
            MakeReply(query.queryId, 1, 6000, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Room", "H"));
  Check(PumpClient(client, [&]() { return client.Rooms().size() == 1; }),
        "ttl room cached at start time");
  clock.Advance(std::chrono::milliseconds(4000));
  Check(client.Rooms().size() == 1, "room valid exactly at TTL boundary");
  clock.Advance(std::chrono::milliseconds(1));
  Check(client.Rooms().empty(),
        "Rooms filters entry just past TTL without poll");
  client.Poll();
  Check(client.Rooms().empty(), "Poll removes expired entry");

  RoomDiscoveryConfig refreshConfig =
      LoopbackClientConfig(responder.LocalPort());
  refreshConfig.queryInterval = std::chrono::milliseconds(100000);
  refreshConfig.queryLifetime = std::chrono::milliseconds(4000);
  FakeClock clock2;
  RoomDiscoveryClient client2(refreshConfig, clock2.Fn());
  Check(client2.Start(), "duplicate refresh ttl client starts");
  protocol::DiscoveryQuery query2;
  Check(ReceiveQuery(responder, query2, address, port),
        "duplicate refresh initial query received");
  SendReply(responder, address, port,
            MakeReply(query2.queryId, 2, 6001, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Room2", "H"));
  Check(PumpClient(client2, [&]() { return client2.Rooms().size() == 1; }),
        "duplicate refresh room cached");
  clock2.Advance(std::chrono::milliseconds(3000));
  SendReply(responder, address, port,
            MakeReply(query2.queryId, 2, 6001, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Room2", "H"));
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  client2.Poll();
  clock2.Advance(std::chrono::milliseconds(3500));
  Check(client2.Rooms().size() == 1,
        "duplicate reply refreshes TTL from latest receipt");
  clock2.Advance(std::chrono::milliseconds(501));
  Check(client2.Rooms().empty(),
        "refreshed entry expires after TTL from duplicate receipt");
  client.Stop();
  client2.Stop();
}

/***************************************************************************
  函数名称：TestOlderAndExpiredQueryReplies
  功    能：验证较早与过期查询答复的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 UdpSocket::Bind、LoopbackClientConfig、responder.LocalPort。
 ***************************************************************************/
void TestOlderAndExpiredQueryReplies() {
  std::string error;
  UdpSocket responder = UdpSocket::Bind("127.0.0.1", 0, false, &error);
  FakeClock clock;
  RoomDiscoveryConfig config = LoopbackClientConfig(responder.LocalPort());
  RoomDiscoveryClient client(config, clock.Fn());
  Check(client.Start(), "late reply client starts");
  protocol::DiscoveryQuery q1;
  std::string address;
  std::uint16_t port = 0;
  Check(ReceiveQuery(responder, q1, address, port), "q1 received");
  clock.Advance(std::chrono::milliseconds(1000));
  client.Poll();
  protocol::DiscoveryQuery q2;
  Check(ReceiveQuery(responder, q2, address, port), "q2 received");
  SendReply(responder, address, port,
            MakeReply(q2.queryId, 7, 6010, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "New", "H"));
  Check(PumpClient(client,
                   [&]() {
                     const std::vector<DiscoveredRoom> rooms = client.Rooms();
                     return rooms.size() == 1 &&
                            rooms.front().roomName == "New";
                   }),
        "newer query reply populates entry");

  SendReply(responder, address, port,
            MakeReply(q1.queryId, 7, 6010, 2,
                      protocol::DiscoveryRoomPhase::Lobby, "Old", "H"));
  client.Poll();
  std::this_thread::sleep_for(std::chrono::milliseconds(15));
  client.Poll();
  Check(client.Rooms().size() == 1 &&
            client.Rooms().front().roomName == "New" &&
            client.Rooms().front().playerCount == 1,
        "reply for older query cannot overwrite newer adopted info");

  SendReply(responder, address, port,
            MakeReply(q2.queryId, 7, 6010, 2,
                      protocol::DiscoveryRoomPhase::Lobby, "Newer", "H"));
  Check(PumpClient(client,
                   [&]() {
                     const std::vector<DiscoveredRoom> rooms = client.Rooms();
                     return rooms.size() == 1 &&
                            rooms.front().roomName == "Newer" &&
                            rooms.front().playerCount == 2;
                   }),
        "reply for same query updates entry");
  client.Stop();

  RoomDiscoveryConfig expireConfig =
      LoopbackClientConfig(responder.LocalPort());
  expireConfig.queryLifetime = std::chrono::milliseconds(1000);
  expireConfig.roomTtl = std::chrono::milliseconds(10000);
  FakeClock clock2;
  RoomDiscoveryClient client2(expireConfig, clock2.Fn());
  Check(client2.Start(), "expired query client starts");
  protocol::DiscoveryQuery e1;
  Check(ReceiveQuery(responder, e1, address, port),
        "expired query e1 received");
  SendReply(responder, address, port,
            MakeReply(e1.queryId, 8, 6011, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Old", "H"));
  Check(PumpClient(client2, [&]() { return client2.Rooms().size() == 1; }),
        "expired query initial room cached");
  clock2.Advance(std::chrono::milliseconds(1001));
  client2.Poll();
  protocol::DiscoveryQuery e2;
  Check(ReceiveQuery(responder, e2, address, port),
        "auto query e2 sent after expiry");
  SendReply(responder, address, port,
            MakeReply(e1.queryId, 8, 6011, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Stale", "H"));
  client2.Poll();
  std::this_thread::sleep_for(std::chrono::milliseconds(15));
  client2.Poll();
  Check(
      client2.Rooms().size() == 1 && client2.Rooms().front().roomName == "Old",
      "reply for expired query is ignored");
  SendReply(responder, address, port,
            MakeReply(e2.queryId, 8, 6011, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "Fresh", "H"));
  Check(PumpClient(client2,
                   [&]() {
                     return client2.Rooms().size() == 1 &&
                            client2.Rooms().front().roomName == "Fresh";
                   }),
        "reply for current query updates entry");
  client2.Stop();
}

/***************************************************************************
  函数名称：TestCacheCapacityAndEviction
  功    能：验证缓存容量与移除的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 UdpSocket::Bind、LoopbackClientConfig、responder.LocalPort。
 ***************************************************************************/
void TestCacheCapacityAndEviction() {
  std::string error;
  UdpSocket responder = UdpSocket::Bind("127.0.0.1", 0, false, &error);
  FakeClock clock;
  RoomDiscoveryConfig config = LoopbackClientConfig(responder.LocalPort());
  config.queryInterval = std::chrono::milliseconds(100000);
  config.queryLifetime = std::chrono::milliseconds(10000);
  config.maxRooms = 2;
  RoomDiscoveryClient client(config, clock.Fn());
  Check(client.Start(), "capacity client starts");
  protocol::DiscoveryQuery query;
  std::string address;
  std::uint16_t port = 0;
  Check(ReceiveQuery(responder, query, address, port),
        "capacity client query received");

  SendReply(responder, address, port,
            MakeReply(query.queryId, 1, 6020, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "R1", "H"));
  Check(PumpClient(client, [&]() { return client.Rooms().size() == 1; }),
        "R1 cached");
  clock.Advance(std::chrono::milliseconds(10));
  SendReply(responder, address, port,
            MakeReply(query.queryId, 2, 6020, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "R2", "H"));
  Check(PumpClient(client, [&]() { return client.Rooms().size() == 2; }),
        "R2 cached");
  clock.Advance(std::chrono::milliseconds(10));
  SendReply(responder, address, port,
            MakeReply(query.queryId, 3, 6020, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "R3", "H"));
  const bool evicted = PumpClient(client, [&]() {
    const std::vector<DiscoveredRoom> rooms = client.Rooms();
    return rooms.size() == 2 && rooms[0].roomName == "R2" &&
           rooms[1].roomName == "R3";
  });
  Check(evicted, "maxRooms evicts oldest entry when full");
  clock.Advance(std::chrono::milliseconds(4001));
  SendReply(responder, address, port,
            MakeReply(query.queryId, 4, 6020, 1,
                      protocol::DiscoveryRoomPhase::Lobby, "R4", "H"));
  const bool pruned = PumpClient(client, [&]() {
    const std::vector<DiscoveredRoom> rooms = client.Rooms();
    return rooms.size() == 1 && rooms.front().roomName == "R4";
  });
  Check(pruned, "maxRooms insertion prunes expired entries before eviction");
  client.Stop();
}

/***************************************************************************
  函数名称：TestMaxPacketsPerPoll
  功    能：验证最大数据包每轮询的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 UdpSocket::Bind、LoopbackClientConfig、responder.LocalPort。
 ***************************************************************************/
void TestMaxPacketsPerPoll() {
  std::string error;
  UdpSocket responder = UdpSocket::Bind("127.0.0.1", 0, false, &error);
  FakeClock clock;
  RoomDiscoveryConfig config = LoopbackClientConfig(responder.LocalPort());
  config.queryInterval = std::chrono::milliseconds(100000);
  config.maxPacketsPerPoll = 2;
  RoomDiscoveryClient client(config, clock.Fn());
  Check(client.Start(), "packet limit client starts");
  protocol::DiscoveryQuery query;
  std::string address;
  std::uint16_t port = 0;
  Check(ReceiveQuery(responder, query, address, port),
        "packet limit query received");
  for (std::uint64_t index = 1; index <= 5; ++index) {
    SendReply(responder, address, port,
              MakeReply(query.queryId, index, 6030, 1,
                        protocol::DiscoveryRoomPhase::Lobby,
                        "P" + std::to_string(index), "H"));
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(30));
  client.Poll();
  Check(client.Rooms().size() == 2,
        "Poll handles at most maxPacketsPerPoll packets first call");
  client.Poll();
  Check(client.Rooms().size() == 4, "second Poll handles next two packets");
  client.Poll();
  Check(client.Rooms().size() == 5, "third Poll handles remaining packet");
  client.Stop();
}

/***************************************************************************
  函数名称：TestHostRateLimitsAndMalformed
  功    能：验证房主比率限制与格式错误的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MakeHost、LoopbackHostConfig、clock.Fn。
 ***************************************************************************/
void TestHostRateLimitsAndMalformed() {
  std::unique_ptr<HostSession> session = MakeHost();
  FakeClock clock;
  RoomDiscoveryConfig hostConfig = LoopbackHostConfig(0);
  RoomDiscoveryHost host(hostConfig, clock.Fn());
  Check(host.Start(*session, "Rate Room"), "rate limit host starts");

  UdpSocket probe = UdpSocket::Bind("127.0.0.1", 0, false, nullptr);
  Check(probe.IsValid(), "rate probe binds loopback");
  bool wouldBlock = false;
  const std::vector<std::uint8_t> junk = {9, 8, 7};
  probe.SendTo("127.0.0.1", host.Port(), junk, &wouldBlock);
  std::vector<std::uint8_t> replyPacket;
  protocol::EncodeDiscoveryReply(
      MakeReply(1, 1, 5000, 1, protocol::DiscoveryRoomPhase::Lobby, "R", "H"),
      replyPacket);
  probe.SendTo("127.0.0.1", host.Port(), replyPacket, &wouldBlock);
  const std::vector<std::uint8_t> zeroQuery = {'C', 'T', 'S', 'D', 1, 0, 1, 0,
                                               0,   0,   0,   0,   0, 0, 0};
  probe.SendTo("127.0.0.1", host.Port(), zeroQuery, &wouldBlock);
  host.Poll();
  Check(ExpectNoPacket(probe, 40),
        "host ignores malformed, zero-id and reply-type packets");

  std::vector<std::uint64_t> sentIds;
  for (std::uint64_t index = 1; index <= 15; ++index) {
    const std::uint64_t id = 1000 + index;
    sentIds.push_back(id);
    Check(SendQueryPacket(probe, "127.0.0.1", host.Port(), id),
          "probe sends query");
  }
  host.Poll();
  const std::vector<std::vector<std::uint8_t>> replies =
      DrainPackets(probe, 100);
  bool allValid = replies.size() == 10;
  std::vector<std::uint64_t> uniqueIds;
  for (const std::vector<std::uint8_t>& bytes : replies) {
    protocol::DiscoveryPacket packet;
    if (protocol::DecodeDiscoveryPacket(bytes.data(), bytes.size(), packet) !=
            protocol::DiscoveryDecodeStatus::Ok ||
        packet.type != protocol::DiscoveryMessageType::Reply ||
        std::find(sentIds.begin(), sentIds.end(), packet.reply.queryId) ==
            sentIds.end() ||
        std::find(uniqueIds.begin(), uniqueIds.end(), packet.reply.queryId) !=
            uniqueIds.end()) {
      allValid = false;
      continue;
    }
    uniqueIds.push_back(packet.reply.queryId);
  }
  Check(allValid, "host replies to at most 10 queries per source per second");

  clock.Advance(std::chrono::milliseconds(1000));
  host.Poll();
  Check(SendQueryPacket(probe, "127.0.0.1", host.Port(), 5000),
        "probe sends query after window");
  host.Poll();
  const std::vector<std::vector<std::uint8_t>> afterReset =
      DrainPackets(probe, 100);
  bool resetOk = afterReset.size() == 1;
  if (resetOk) {
    protocol::DiscoveryPacket packet;
    resetOk = protocol::DecodeDiscoveryPacket(afterReset[0].data(),
                                              afterReset[0].size(), packet) ==
                  protocol::DiscoveryDecodeStatus::Ok &&
              packet.reply.queryId == 5000;
  }
  Check(resetOk, "host rate window resets with injected clock");
  host.Stop();

  RoomDiscoveryConfig globalConfig = LoopbackHostConfig(0);
  globalConfig.maxRepliesGlobal = 3;
  RoomDiscoveryHost globalHost(globalConfig, clock.Fn());
  Check(globalHost.Start(*session, "Global Rate"), "global rate host starts");
  std::uint64_t queryId = 6000;
  for (int i = 0; i < 5; ++i) {
    SendQueryPacket(probe, "127.0.0.1", globalHost.Port(), queryId);
    ++queryId;
  }
  globalHost.Poll();
  const std::vector<std::vector<std::uint8_t>> limited =
      DrainPackets(probe, 100);
  Check(limited.size() == 3, "host enforces global replies-per-second limit");
  clock.Advance(std::chrono::milliseconds(1000));
  globalHost.Poll();
  SendQueryPacket(probe, "127.0.0.1", globalHost.Port(), 7000);
  SendQueryPacket(probe, "127.0.0.1", globalHost.Port(), 7001);
  globalHost.Poll();
  const std::vector<std::vector<std::uint8_t>> resumed =
      DrainPackets(probe, 100);
  Check(resumed.size() == 2, "global rate limit resets after window");
  globalHost.Stop();

  SendQueryPacket(probe, "127.0.0.1", host.Port(), 8000);
  host.Poll();
  Check(ExpectNoPacket(probe, 30), "stopped host does not answer queries");
}

}  // namespace

/***************************************************************************
  函数名称：RunDiscoveryTests
  功    能：执行发现测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 TestUdpSocketBasics、TestHostLifecycleAndPortConflict、TestLiveHostAndClientDiscovery。
 ***************************************************************************/
bool RunDiscoveryTests() {
  TestUdpSocketBasics();
  TestHostLifecycleAndPortConflict();
  TestLiveHostAndClientDiscovery();
  TestScriptedResponderCacheAndDedupe();
  TestMultipleClientsEphemeralPorts();
  TestAutoQueryRefreshThrottle();
  TestTtlAndDuplicateRefresh();
  TestOlderAndExpiredQueryReplies();
  TestCacheCapacityAndEviction();
  TestMaxPacketsPerPoll();
  TestHostRateLimitsAndMalformed();
  return FinishSuite("discovery");
}

}  // namespace cts::test
