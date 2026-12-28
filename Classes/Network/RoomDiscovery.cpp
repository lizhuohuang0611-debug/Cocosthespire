/***************************************************************************
  文件名称：RoomDiscovery.cpp
  功    能：实现通过 UDP 查询和发布局域网房间。
  调用关系：OnlineLobby、DiscoveryTests、RealCoreDiscoveryTests 引用本文件的实现，
            主要使用 DiscoveryCodec 中的声明。
  说    明：对应 RoomDiscovery.h 的接口，文件内辅助逻辑服务于通过 UDP 查询和发布局域网房间。
 ***************************************************************************/
#include "Network/RoomDiscovery.h"

#include <algorithm>
#include <array>
#include <random>
#include <utility>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

#include "Protocol/DiscoveryCodec.h"

namespace cts::network {

namespace {

constexpr std::size_t kMaxRateSources = 256;
constexpr std::size_t kMaxSentQueries = 32;
constexpr std::size_t kReceiveBufferBytes = 2048;

/***************************************************************************
  函数名称：MakeInitialQueryId
  功    能：构造初始查询编号。
  输入参数：无。
  返 回 值：创建初始查询编号。
  说    明：处理过程中调用 device。
 ***************************************************************************/
std::uint64_t MakeInitialQueryId() {
  std::random_device device;
  std::uint64_t value = (static_cast<std::uint64_t>(device()) << 32) ^
                        static_cast<std::uint64_t>(device());
  if (value == 0) {
    value = 1;
  }
  return value;
}

/***************************************************************************
  函数名称：MapRoomPhase
  功    能：地图房间阶段。
  输入参数：phase：当前战斗阶段；out：接收发现房间阶段的输出位置，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool MapRoomPhase(protocol::RoomPhase phase,
                  protocol::DiscoveryRoomPhase& out) {
  switch (phase) {
    case protocol::RoomPhase::Lobby:
      out = protocol::DiscoveryRoomPhase::Lobby;
      return true;
    case protocol::RoomPhase::Starting:
      out = protocol::DiscoveryRoomPhase::Starting;
      return true;
    case protocol::RoomPhase::InBattle:
      out = protocol::DiscoveryRoomPhase::InBattle;
      return true;
    default:
      return false;
  }
}

/***************************************************************************
  函数名称：SanitizeHostName
  功    能：取得规范化房主名称。
  输入参数：name：标识对象的名称。
  返 回 值：规范化房主名称对应的文本。
  说    明：处理过程中调用 protocol::IsValidDiscoveryName、name.substr。
 ***************************************************************************/
std::string SanitizeHostName(const std::string& name) {
  if (protocol::IsValidDiscoveryName(name)) {
    return name;
  }
  const std::size_t upper =
      std::min(name.size(), protocol::kDiscoveryMaxNameBytes);
  for (std::size_t length = upper; length > 0; --length) {
    const std::string prefix = name.substr(0, length);
    if (protocol::IsValidDiscoveryName(prefix)) {
      return prefix;
    }
  }
  return "Host";
}

/***************************************************************************
  函数名称：IsExpired
  功    能：判断是否过期。
  输入参数：now：当前时间；since：发现时间位置参数；ttl：生存时间。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 now - since > ttl 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool IsExpired(DiscoveryTimePoint now, DiscoveryTimePoint since,
               std::chrono::milliseconds ttl) {
  return now - since > ttl;
}

/***************************************************************************
  函数名称：IsLoopbackAddress
  功    能：判断是否回环地址。
  输入参数：address：对端地址。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 address.rfind。
 ***************************************************************************/
bool IsLoopbackAddress(const std::string& address) {
  return address.rfind("127.", 0) == 0 || address == "::1" ||
         address == "localhost";
}

}  // namespace

/***************************************************************************
  函数名称：DiscoveredRoom::StableKey
  功    能：取得稳定键。
  输入参数：无。
  返 回 值：稳定键对应的文本。
  说    明：由 DiscoveredRoom 提供，使用当前实例的状态。
 ***************************************************************************/
std::string DiscoveredRoom::StableKey() const {
  return hostAddress + ":" + std::to_string(tcpPort) + "/" +
         std::to_string(static_cast<std::uint64_t>(room));
}

/***************************************************************************
  函数名称：RoomDiscoveryHost::RoomDiscoveryHost
  功    能：初始化 RoomDiscoveryHost 对象，接收配置、时钟。
  输入参数：config：本次操作的配置；clock：提供当前时间的回调。
  返 回 值：无。
  说    明：由 RoomDiscoveryHost 提供，使用当前实例的状态。
 ***************************************************************************/
RoomDiscoveryHost::RoomDiscoveryHost(RoomDiscoveryConfig config,
                                     DiscoveryClock clock)
    : config_(std::move(config)), clock_(std::move(clock)) {
  if (!clock_) {
    clock_ = []() { return std::chrono::steady_clock::now(); };
  }
}

/***************************************************************************
  函数名称：RoomDiscoveryHost::~RoomDiscoveryHost
  功    能：结束 RoomDiscoveryHost 对象的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Stop。
 ***************************************************************************/
RoomDiscoveryHost::~RoomDiscoveryHost() { Stop(); }

/***************************************************************************
  函数名称：RoomDiscoveryHost::Now
  功    能：取得当前时间。
  输入参数：无。
  返 回 值：发现时间位置。
  说    明：以 clock_() 为依据。
 ***************************************************************************/
DiscoveryTimePoint RoomDiscoveryHost::Now() const { return clock_(); }

/***************************************************************************
  函数名称：RoomDiscoveryHost::Running
  功    能：读取正在运行。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 running_。
 ***************************************************************************/
bool RoomDiscoveryHost::Running() const { return running_; }

/***************************************************************************
  函数名称：RoomDiscoveryHost::Port
  功    能：查询房间发现端口。
  输入参数：无。
  返 回 值：本地 UDP 端口号。
  说    明：从发现套接字读取实际绑定值。
 ***************************************************************************/
std::uint16_t RoomDiscoveryHost::Port() const { return socket_.LocalPort(); }

/***************************************************************************
  函数名称：RoomDiscoveryHost::LastError
  功    能：读取上一次错误。
  输入参数：无。
  返 回 值：上一次错误对应的文本的引用。
  说    明：直接访问成员 lastError_。
 ***************************************************************************/
const std::string& RoomDiscoveryHost::LastError() const { return lastError_; }

/***************************************************************************
  函数名称：RoomDiscoveryHost::Start
  功    能：开始。
  输入参数：session：当前会话；roomName：房间名称。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 session.Port、protocol::IsValidDiscoveryName、UdpSocket::Bind。
 ***************************************************************************/
bool RoomDiscoveryHost::Start(HostSession& session, std::string roomName) {
  if (running_) {
    lastError_ = "discovery host already running";
    return false;
  }
  if (session.Port() == 0) {
    lastError_ = "host session has no listening TCP port";
    return false;
  }
  if (!protocol::IsValidDiscoveryName(roomName)) {
    lastError_ = "invalid room name";
    return false;
  }
  std::string bindError;
  UdpSocket socket = UdpSocket::Bind(config_.bindAddress, config_.discoveryPort,
                                     false, &bindError);
  if (!socket.IsValid()) {
    lastError_ = bindError.empty() ? "udp discovery bind failed" : bindError;
    return false;
  }
  socket_ = std::move(socket);
  roomName_ = std::move(roomName);
  session_ = &session;
  sourceWindows_.clear();
  globalWindow_ = RateWindow{};
  lastError_.clear();
  running_ = true;
  return true;
}

/***************************************************************************
  函数名称：RoomDiscoveryHost::Stop
  功    能：关闭房间发现房主的通信资源。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 socket_.Close。
 ***************************************************************************/
void RoomDiscoveryHost::Stop() {
  socket_.Close();
  session_ = nullptr;
  sourceWindows_.clear();
  globalWindow_ = RateWindow{};
  running_ = false;
}

/***************************************************************************
  函数名称：RoomDiscoveryHost::PruneRateWindows
  功    能：清除比率Windows。
  输入参数：now：当前时间。
  返 回 值：无。
  说    明：按容器中的顺序逐项处理。
 ***************************************************************************/
void RoomDiscoveryHost::PruneRateWindows(DiscoveryTimePoint now) {
  if (globalWindow_.initialized &&
      now - globalWindow_.windowStart >= config_.rateLimitWindow) {
    globalWindow_.count = 0;
    globalWindow_.windowStart = now;
  }
  for (auto iterator = sourceWindows_.begin();
       iterator != sourceWindows_.end();) {
    if (!iterator->second.initialized ||
        now - iterator->second.windowStart >= config_.rateLimitWindow) {
      iterator = sourceWindows_.erase(iterator);
    } else {
      ++iterator;
    }
  }
}

/***************************************************************************
  函数名称：RoomDiscoveryHost::AllowReply
  功    能：允许答复。
  输入参数：sourceAddress：数据报来源地址；now：当前时间。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 PruneRateWindows、sourceWindows_.emplace。
 ***************************************************************************/
bool RoomDiscoveryHost::AllowReply(const std::string& sourceAddress,
                                   DiscoveryTimePoint now) {
  if (!globalWindow_.initialized ||
      now - globalWindow_.windowStart >= config_.rateLimitWindow) {
    globalWindow_.windowStart = now;
    globalWindow_.count = 0;
    globalWindow_.initialized = true;
  }
  if (globalWindow_.count >= config_.maxRepliesGlobal) {
    return false;
  }
  auto found = sourceWindows_.find(sourceAddress);
  if (found == sourceWindows_.end()) {
    if (sourceWindows_.size() >= kMaxRateSources) {
      PruneRateWindows(now);
      if (sourceWindows_.size() >= kMaxRateSources) {
        return false;
      }
    }
    RateWindow window;
    window.windowStart = now;
    window.count = 0;
    window.initialized = true;
    found = sourceWindows_.emplace(sourceAddress, window).first;
  }
  RateWindow& source = found->second;
  if (now - source.windowStart >= config_.rateLimitWindow) {
    source.windowStart = now;
    source.count = 0;
  }
  if (source.count >= config_.maxRepliesPerSource) {
    return false;
  }
  ++source.count;
  ++globalWindow_.count;
  return true;
}

/***************************************************************************
  函数名称：RoomDiscoveryHost::BuildReply
  功    能：计算标志中的构造答复。
  输入参数：queryId：发现请求的查询编号；reply：本次答复。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 session_->CurrentRoom、MapRoomPhase、session_->Port。
 ***************************************************************************/
bool RoomDiscoveryHost::BuildReply(std::uint64_t queryId,
                                   protocol::DiscoveryReply& reply) const {
  if (session_ == nullptr) {
    return false;
  }
  const protocol::RoomState state = session_->CurrentRoom();
  protocol::DiscoveryRoomPhase phase = protocol::DiscoveryRoomPhase::Lobby;
  if (!MapRoomPhase(state.phase, phase)) {
    return false;
  }
  const std::uint16_t tcpPort = session_->Port();
  if (tcpPort == 0 || state.players.empty() ||
      state.players.size() > protocol::kDiscoveryMaxPlayers) {
    return false;
  }
  const protocol::RoomPlayer* host = nullptr;
  for (const protocol::RoomPlayer& player : state.players) {
    if (player.isHost) {
      host = &player;
      break;
    }
  }
  if (host == nullptr) {
    host = &state.players.front();
  }
  reply.queryId = queryId;
  reply.roomId = static_cast<std::uint64_t>(state.room);
  reply.tcpPort = tcpPort;
  reply.playerCount = static_cast<std::uint8_t>(state.players.size());
  reply.maxPlayers = protocol::kDiscoveryMaxPlayers;
  reply.roomPhase = phase;
  reply.roomName = roomName_;
  reply.hostName = SanitizeHostName(host->displayName);
  reply.resumable = session_->Resumable();
  reply.runId = static_cast<std::uint64_t>(session_->RunId());
  return true;
}

/***************************************************************************
  函数名称：RoomDiscoveryHost::Poll
  功    能：处理当前可读的房间发现查询。
  输入参数：无。
  返 回 值：无。
  说    明：未运行时直接返回，先清理过期的限流记录。
 ***************************************************************************/
void RoomDiscoveryHost::Poll() {
  if (!running_) {
    return;
  }
  const DiscoveryTimePoint now = Now();
  PruneRateWindows(now);
  std::array<std::uint8_t, kReceiveBufferBytes> buffer{};
  for (std::size_t processed = 0; processed < config_.maxPacketsPerPoll;
       ++processed) {
    std::string sourceAddress;
    std::uint16_t sourcePort = 0;
    bool wouldBlock = false;
    const int received = socket_.ReceiveFrom(
        buffer.data(), buffer.size(), &sourceAddress, &sourcePort, &wouldBlock);
    if (received < 0) {
      if (wouldBlock) {
        break;
      }
      break;
    }
    if (received == 0) {
      continue;
    }
    protocol::DiscoveryPacket packet;
    if (protocol::DecodeDiscoveryPacket(
            buffer.data(), static_cast<std::size_t>(received), packet) !=
            protocol::DiscoveryDecodeStatus::Ok ||
        packet.type != protocol::DiscoveryMessageType::Query) {
      continue;
    }
    if (sourceAddress.empty() || sourcePort == 0) {
      continue;
    }
    if (!AllowReply(sourceAddress, now)) {
      continue;
    }
    protocol::DiscoveryReply reply;
    if (!BuildReply(packet.query.queryId, reply)) {
      continue;
    }
    std::vector<std::uint8_t> bytes;
    if (!protocol::EncodeDiscoveryReply(reply, bytes)) {
      lastError_ = "failed to encode discovery reply";
      continue;
    }
    bool sendWouldBlock = false;
    const int sent =
        socket_.SendTo(sourceAddress, sourcePort, bytes, &sendWouldBlock);
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "CTS_NET",
                        "UDP query from %s:%u reply=%d", sourceAddress.c_str(),
                        sourcePort, sent);
#endif
    if (sent < 0 && !sendWouldBlock) {
      lastError_ = "failed to send discovery reply";
    }
  }
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::RoomDiscoveryClient
  功    能：初始化 RoomDiscoveryClient 对象，接收配置、时钟。
  输入参数：config：本次操作的配置；clock：提供当前时间的回调。
  返 回 值：无。
  说    明：由 RoomDiscoveryClient 提供，使用当前实例的状态。
 ***************************************************************************/
RoomDiscoveryClient::RoomDiscoveryClient(RoomDiscoveryConfig config,
                                         DiscoveryClock clock)
    : config_(std::move(config)),
      clock_(std::move(clock)),
      nextQueryId_(MakeInitialQueryId()) {
  if (!clock_) {
    clock_ = []() { return std::chrono::steady_clock::now(); };
  }
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::~RoomDiscoveryClient
  功    能：结束 RoomDiscoveryClient 对象的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Stop。
 ***************************************************************************/
RoomDiscoveryClient::~RoomDiscoveryClient() { Stop(); }

/***************************************************************************
  函数名称：RoomDiscoveryClient::Now
  功    能：取得当前时间。
  输入参数：无。
  返 回 值：发现时间位置。
  说    明：以 clock_() 为依据。
 ***************************************************************************/
DiscoveryTimePoint RoomDiscoveryClient::Now() const { return clock_(); }

/***************************************************************************
  函数名称：RoomDiscoveryClient::Running
  功    能：读取正在运行。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 running_。
 ***************************************************************************/
bool RoomDiscoveryClient::Running() const { return running_; }

/***************************************************************************
  函数名称：RoomDiscoveryClient::LastError
  功    能：读取上一次错误。
  输入参数：无。
  返 回 值：上一次错误对应的文本的引用。
  说    明：直接访问成员 lastError_。
 ***************************************************************************/
const std::string& RoomDiscoveryClient::LastError() const { return lastError_; }

/***************************************************************************
  函数名称：RoomDiscoveryClient::Start
  功    能：开始。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 UdpSocket::Bind、socket.IsValid、SendQuery。
 ***************************************************************************/
bool RoomDiscoveryClient::Start() {
  if (running_) {
    lastError_ = "discovery client already running";
    return false;
  }
  std::string bindError;
  UdpSocket socket = UdpSocket::Bind(config_.bindAddress, 0, true, &bindError);
  if (!socket.IsValid()) {
    lastError_ =
        bindError.empty() ? "udp discovery client bind failed" : bindError;
    return false;
  }
  socket_ = std::move(socket);
  rooms_.clear();
  sentQueries_.clear();
  refreshPending_ = false;
  hasSentQuery_ = false;
  queryOrder_ = 0;
  lastError_.clear();
  running_ = true;
  SendQuery(Now());
  return true;
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::Stop
  功    能：关闭房间发现客户端的通信资源。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 socket_.Close。
 ***************************************************************************/
void RoomDiscoveryClient::Stop() {
  socket_.Close();
  running_ = false;
  rooms_.clear();
  sentQueries_.clear();
  refreshPending_ = false;
  hasSentQuery_ = false;
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::Refresh
  功    能：请求刷新房间列表。
  输入参数：无。
  返 回 值：无。
  说    明：运行中设置刷新标记，由下一次轮询处理。
 ***************************************************************************/
void RoomDiscoveryClient::Refresh() {
  if (running_) {
    refreshPending_ = true;
  }
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::PruneSentQueries
  功    能：清除已发送查询。
  输入参数：now：当前时间。
  返 回 值：无。
  说    明：处理过程中调用 IsExpired。
 ***************************************************************************/
void RoomDiscoveryClient::PruneSentQueries(DiscoveryTimePoint now) {
  for (auto iterator = sentQueries_.begin(); iterator != sentQueries_.end();) {
    if (IsExpired(now, iterator->sentAt, config_.queryLifetime)) {
      iterator = sentQueries_.erase(iterator);
    } else {
      ++iterator;
    }
  }
  while (sentQueries_.size() > kMaxSentQueries) {
    sentQueries_.erase(sentQueries_.begin());
  }
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::PruneRooms
  功    能：清除房间。
  输入参数：now：当前时间。
  返 回 值：无。
  说    明：处理过程中调用 IsExpired。
 ***************************************************************************/
void RoomDiscoveryClient::PruneRooms(DiscoveryTimePoint now) {
  for (auto iterator = rooms_.begin(); iterator != rooms_.end();) {
    if (IsExpired(now, iterator->receivedAt, config_.roomTtl)) {
      iterator = rooms_.erase(iterator);
    } else {
      ++iterator;
    }
  }
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::SendQuery
  功    能：发送查询。
  输入参数：now：当前时间。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 protocol::EncodeDiscoveryQuery、ListIPv4BroadcastAddresses、socket_.SendTo。
 ***************************************************************************/
bool RoomDiscoveryClient::SendQuery(DiscoveryTimePoint now) {
  protocol::DiscoveryQuery query;
  query.queryId = nextQueryId_;
  ++nextQueryId_;
  if (nextQueryId_ == 0) {
    nextQueryId_ = 1;
  }
  std::vector<std::uint8_t> bytes;
  if (!protocol::EncodeDiscoveryQuery(query, bytes)) {
    lastError_ = "failed to encode discovery query";
    refreshPending_ = false;
    return false;
  }
  std::vector<std::string> targets = config_.queryTargets;
  if (targets.empty()) {
    targets = ListIPv4BroadcastAddresses();
  }
  if (targets.empty()) {
    targets.push_back("255.255.255.255");
  }
  bool sentAny = false;
  bool wouldBlockAny = false;
  for (const std::string& target : targets) {
    bool wouldBlock = false;
    const int sent =
        socket_.SendTo(target, config_.discoveryPort, bytes, &wouldBlock);
#if defined(__ANDROID__)
    if (!hasSentQuery_) {
      __android_log_print(ANDROID_LOG_INFO, "CTS_NET",
                          "UDP query %s:%u sent=%d", target.c_str(),
                          config_.discoveryPort, sent);
    }
#endif
    if (sent == static_cast<int>(bytes.size())) {
      sentAny = true;
    } else if (wouldBlock) {
      wouldBlockAny = true;
    }
  }
  refreshPending_ = false;
  hasSentQuery_ = true;
  lastQuerySentAt_ = now;
  if (!sentAny) {
    lastError_ = wouldBlockAny ? "discovery query would block"
                               : "failed to send discovery query";
    return false;
  }
  lastError_.clear();
  ++queryOrder_;
  sentQueries_.push_back(SentQuery{query.queryId, now, queryOrder_});
  PruneSentQueries(now);
  return true;
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::HandleReply
  功    能：处理答复。
  输入参数：reply：本次答复；sourceAddress：数据报来源地址；queryOrder：查询顺序；now：当前时间。
  返 回 值：无。
  说    明：处理过程中调用 IsLoopbackAddress、PruneRooms、__android_log_print。
 ***************************************************************************/
void RoomDiscoveryClient::HandleReply(const protocol::DiscoveryReply& reply,
                                      const std::string& sourceAddress,
                                      std::uint64_t queryOrder,
                                      DiscoveryTimePoint now) {
  DiscoveredRoom room;
  room.room = static_cast<protocol::RoomId>(reply.roomId);
  room.roomName = reply.roomName;
  room.hostName = reply.hostName;
  room.hostAddress = sourceAddress;
  room.tcpPort = reply.tcpPort;
  room.playerCount = reply.playerCount;
  room.maxPlayers = reply.maxPlayers;
  room.roomPhase = reply.roomPhase;
  room.resumable = reply.resumable;
  room.runId = protocol::RunId{reply.runId};
  room.joinable = reply.resumable ||
                  (reply.roomPhase == protocol::DiscoveryRoomPhase::Lobby &&
                   reply.playerCount < reply.maxPlayers);

  for (RoomEntry& entry : rooms_) {
    if (entry.room.room == room.room && entry.room.tcpPort == room.tcpPort) {
      if (queryOrder < entry.queryOrder) {
        return;
      }
      if (IsLoopbackAddress(room.hostAddress) &&
          !IsLoopbackAddress(entry.room.hostAddress)) {
        room.hostAddress = entry.room.hostAddress;
      }
      entry.room = std::move(room);
      entry.receivedAt = now;
      entry.queryOrder = queryOrder;
      return;
    }
  }
  if (config_.maxRooms == 0) {
    return;
  }
  if (rooms_.size() >= config_.maxRooms) {
    PruneRooms(now);
  }
  if (rooms_.size() >= config_.maxRooms) {
    auto oldest = rooms_.begin();
    for (auto iterator = rooms_.begin(); iterator != rooms_.end(); ++iterator) {
      if (iterator->receivedAt < oldest->receivedAt) {
        oldest = iterator;
      }
    }
    rooms_.erase(oldest);
  }
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "UDP room from %s:%u",
                      sourceAddress.c_str(), room.tcpPort);
#endif
  RoomEntry entry;
  entry.room = std::move(room);
  entry.receivedAt = now;
  entry.queryOrder = queryOrder;
  rooms_.push_back(std::move(entry));
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::Poll
  功    能：推进房间查询和响应处理。
  输入参数：无。
  返 回 值：无。
  说    明：根据刷新标记和自动查询时间处理 UDP 数据报。
 ***************************************************************************/
void RoomDiscoveryClient::Poll() {
  if (!running_) {
    return;
  }
  DiscoveryTimePoint now = Now();
  const bool dueAuto =
      !hasSentQuery_ || now - lastQuerySentAt_ >= config_.queryInterval;
  const bool dueRefresh =
      refreshPending_ &&
      (!hasSentQuery_ || now - lastQuerySentAt_ >= config_.refreshMinInterval);
  if (dueAuto || dueRefresh) {
    SendQuery(now);
    now = Now();
  }

  std::array<std::uint8_t, kReceiveBufferBytes> buffer{};
  for (std::size_t processed = 0; processed < config_.maxPacketsPerPoll;
       ++processed) {
    std::string sourceAddress;
    std::uint16_t sourcePort = 0;
    bool wouldBlock = false;
    const int received = socket_.ReceiveFrom(
        buffer.data(), buffer.size(), &sourceAddress, &sourcePort, &wouldBlock);
    if (received < 0) {
      if (wouldBlock) {
        break;
      }
      break;
    }
    if (received == 0) {
      continue;
    }
    protocol::DiscoveryPacket packet;
    if (protocol::DecodeDiscoveryPacket(
            buffer.data(), static_cast<std::size_t>(received), packet) !=
            protocol::DiscoveryDecodeStatus::Ok ||
        packet.type != protocol::DiscoveryMessageType::Reply) {
      continue;
    }
    if (sourceAddress.empty()) {
      continue;
    }
    const SentQuery* matched = nullptr;
    for (const SentQuery& sent : sentQueries_) {
      if (sent.queryId == packet.reply.queryId) {
        if (!IsExpired(now, sent.sentAt, config_.queryLifetime)) {
          matched = &sent;
        }
        break;
      }
    }
    if (matched == nullptr) {
      continue;
    }
    HandleReply(packet.reply, sourceAddress, matched->order, now);
  }
  PruneSentQueries(now);
  PruneRooms(now);
}

/***************************************************************************
  函数名称：RoomDiscoveryClient::Rooms
  功    能：读取仍有效的房间列表。
  输入参数：无。
  返 回 值：未过期的候选房间副本。
  说    明：依据响应接收时间和房间有效期筛选。
 ***************************************************************************/
std::vector<DiscoveredRoom> RoomDiscoveryClient::Rooms() const {
  const DiscoveryTimePoint now = Now();
  std::vector<DiscoveredRoom> result;
  for (const RoomEntry& entry : rooms_) {
    if (!IsExpired(now, entry.receivedAt, config_.roomTtl)) {
      result.push_back(entry.room);
    }
  }
  std::stable_sort(result.begin(), result.end(),
                   [](const DiscoveredRoom& left, const DiscoveredRoom& right) {
                     if (left.joinable != right.joinable) {
                       return left.joinable && !right.joinable;
                     }
                     if (left.roomName != right.roomName) {
                       return left.roomName < right.roomName;
                     }
                     if (left.hostName != right.hostName) {
                       return left.hostName < right.hostName;
                     }
                     if (left.room != right.room) {
                       return static_cast<std::uint64_t>(left.room) <
                              static_cast<std::uint64_t>(right.room);
                     }
                     if (left.hostAddress != right.hostAddress) {
                       return left.hostAddress < right.hostAddress;
                     }
                     return left.tcpPort < right.tcpPort;
                   });
  return result;
}

}  // namespace cts::network
