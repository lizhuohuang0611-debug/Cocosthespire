#include "Network/RoomDiscovery.h"

#include <algorithm>
#include <array>
#include <random>
#include <utility>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

#include "Protocol/DiscoveryCodec.h"

namespace cts::network
{

namespace
{

constexpr std::size_t kMaxRateSources = 256;
constexpr std::size_t kMaxSentQueries = 32;
constexpr std::size_t kReceiveBufferBytes = 2048;

std::uint64_t MakeInitialQueryId()
{
    std::random_device device;
    std::uint64_t value = (static_cast<std::uint64_t>(device()) << 32) ^
                          static_cast<std::uint64_t>(device());
    if (value == 0)
    {
        value = 1;
    }
    return value;
}

bool MapRoomPhase(protocol::RoomPhase phase, protocol::DiscoveryRoomPhase& out)
{
    switch (phase)
    {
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

std::string SanitizeHostName(const std::string& name)
{
    if (protocol::IsValidDiscoveryName(name))
    {
        return name;
    }
    const std::size_t upper = std::min(name.size(), protocol::kDiscoveryMaxNameBytes);
    for (std::size_t length = upper; length > 0; --length)
    {
        const std::string prefix = name.substr(0, length);
        if (protocol::IsValidDiscoveryName(prefix))
        {
            return prefix;
        }
    }
    return "Host";
}

bool IsExpired(DiscoveryTimePoint now, DiscoveryTimePoint since,
               std::chrono::milliseconds ttl)
{
    return now - since > ttl;
}

bool IsLoopbackAddress(const std::string& address)
{
    return address.rfind("127.", 0) == 0 || address == "::1" || address == "localhost";
}

} // namespace

std::string DiscoveredRoom::StableKey() const
{
    return hostAddress + ":" + std::to_string(tcpPort) + "/" +
           std::to_string(static_cast<std::uint64_t>(room));
}

RoomDiscoveryHost::RoomDiscoveryHost(RoomDiscoveryConfig config, DiscoveryClock clock)
    : config_(std::move(config)), clock_(std::move(clock))
{
    if (!clock_)
    {
        clock_ = []() { return std::chrono::steady_clock::now(); };
    }
}

RoomDiscoveryHost::~RoomDiscoveryHost()
{
    Stop();
}

DiscoveryTimePoint RoomDiscoveryHost::Now() const
{
    return clock_();
}

bool RoomDiscoveryHost::Running() const
{
    return running_;
}

std::uint16_t RoomDiscoveryHost::Port() const
{
    return socket_.LocalPort();
}

const std::string& RoomDiscoveryHost::LastError() const
{
    return lastError_;
}

bool RoomDiscoveryHost::Start(HostSession& session, std::string roomName)
{
    if (running_)
    {
        lastError_ = "discovery host already running";
        return false;
    }
    if (session.Port() == 0)
    {
        lastError_ = "host session has no listening TCP port";
        return false;
    }
    if (!protocol::IsValidDiscoveryName(roomName))
    {
        lastError_ = "invalid room name";
        return false;
    }
    std::string bindError;
    UdpSocket socket =
        UdpSocket::Bind(config_.bindAddress, config_.discoveryPort, false, &bindError);
    if (!socket.IsValid())
    {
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

void RoomDiscoveryHost::Stop()
{
    socket_.Close();
    session_ = nullptr;
    sourceWindows_.clear();
    globalWindow_ = RateWindow{};
    running_ = false;
}

void RoomDiscoveryHost::PruneRateWindows(DiscoveryTimePoint now)
{
    if (globalWindow_.initialized &&
        now - globalWindow_.windowStart >= config_.rateLimitWindow)
    {
        globalWindow_.count = 0;
        globalWindow_.windowStart = now;
    }
    for (auto iterator = sourceWindows_.begin(); iterator != sourceWindows_.end();)
    {
        if (!iterator->second.initialized ||
            now - iterator->second.windowStart >= config_.rateLimitWindow)
        {
            iterator = sourceWindows_.erase(iterator);
        }
        else
        {
            ++iterator;
        }
    }
}

bool RoomDiscoveryHost::AllowReply(const std::string& sourceAddress, DiscoveryTimePoint now)
{
    if (!globalWindow_.initialized ||
        now - globalWindow_.windowStart >= config_.rateLimitWindow)
    {
        globalWindow_.windowStart = now;
        globalWindow_.count = 0;
        globalWindow_.initialized = true;
    }
    if (globalWindow_.count >= config_.maxRepliesGlobal)
    {
        return false;
    }
    auto found = sourceWindows_.find(sourceAddress);
    if (found == sourceWindows_.end())
    {
        if (sourceWindows_.size() >= kMaxRateSources)
        {
            PruneRateWindows(now);
            if (sourceWindows_.size() >= kMaxRateSources)
            {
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
    if (now - source.windowStart >= config_.rateLimitWindow)
    {
        source.windowStart = now;
        source.count = 0;
    }
    if (source.count >= config_.maxRepliesPerSource)
    {
        return false;
    }
    ++source.count;
    ++globalWindow_.count;
    return true;
}

bool RoomDiscoveryHost::BuildReply(std::uint64_t queryId,
                                   protocol::DiscoveryReply& reply) const
{
    if (session_ == nullptr)
    {
        return false;
    }
    const protocol::RoomState state = session_->CurrentRoom();
    protocol::DiscoveryRoomPhase phase = protocol::DiscoveryRoomPhase::Lobby;
    if (!MapRoomPhase(state.phase, phase))
    {
        return false;
    }
    const std::uint16_t tcpPort = session_->Port();
    if (tcpPort == 0 || state.players.empty() || state.players.size() > protocol::kDiscoveryMaxPlayers)
    {
        return false;
    }
    const protocol::RoomPlayer* host = nullptr;
    for (const protocol::RoomPlayer& player : state.players)
    {
        if (player.isHost)
        {
            host = &player;
            break;
        }
    }
    if (host == nullptr)
    {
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

void RoomDiscoveryHost::Poll()
{
    if (!running_)
    {
        return;
    }
    const DiscoveryTimePoint now = Now();
    PruneRateWindows(now);
    std::array<std::uint8_t, kReceiveBufferBytes> buffer{};
    for (std::size_t processed = 0; processed < config_.maxPacketsPerPoll; ++processed)
    {
        std::string sourceAddress;
        std::uint16_t sourcePort = 0;
        bool wouldBlock = false;
        const int received = socket_.ReceiveFrom(buffer.data(), buffer.size(), &sourceAddress,
                                                 &sourcePort, &wouldBlock);
        if (received < 0)
        {
            if (wouldBlock)
            {
                break;
            }
            break;
        }
        if (received == 0)
        {
            continue;
        }
        protocol::DiscoveryPacket packet;
        if (protocol::DecodeDiscoveryPacket(buffer.data(), static_cast<std::size_t>(received),
                                            packet) != protocol::DiscoveryDecodeStatus::Ok ||
            packet.type != protocol::DiscoveryMessageType::Query)
        {
            continue;
        }
        if (sourceAddress.empty() || sourcePort == 0)
        {
            continue;
        }
        if (!AllowReply(sourceAddress, now))
        {
            continue;
        }
        protocol::DiscoveryReply reply;
        if (!BuildReply(packet.query.queryId, reply))
        {
            continue;
        }
        std::vector<std::uint8_t> bytes;
        if (!protocol::EncodeDiscoveryReply(reply, bytes))
        {
            lastError_ = "failed to encode discovery reply";
            continue;
        }
        bool sendWouldBlock = false;
        const int sent = socket_.SendTo(sourceAddress, sourcePort, bytes, &sendWouldBlock);
#if defined(__ANDROID__)
        __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "UDP query from %s:%u reply=%d",
                            sourceAddress.c_str(), sourcePort, sent);
#endif
        if (sent < 0 && !sendWouldBlock)
        {
            lastError_ = "failed to send discovery reply";
        }
    }
}

RoomDiscoveryClient::RoomDiscoveryClient(RoomDiscoveryConfig config, DiscoveryClock clock)
    : config_(std::move(config)), clock_(std::move(clock)),
      nextQueryId_(MakeInitialQueryId())
{
    if (!clock_)
    {
        clock_ = []() { return std::chrono::steady_clock::now(); };
    }
}

RoomDiscoveryClient::~RoomDiscoveryClient()
{
    Stop();
}

DiscoveryTimePoint RoomDiscoveryClient::Now() const
{
    return clock_();
}

bool RoomDiscoveryClient::Running() const
{
    return running_;
}

const std::string& RoomDiscoveryClient::LastError() const
{
    return lastError_;
}

bool RoomDiscoveryClient::Start()
{
    if (running_)
    {
        lastError_ = "discovery client already running";
        return false;
    }
    std::string bindError;
    UdpSocket socket = UdpSocket::Bind(config_.bindAddress, 0, true, &bindError);
    if (!socket.IsValid())
    {
        lastError_ = bindError.empty() ? "udp discovery client bind failed" : bindError;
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

void RoomDiscoveryClient::Stop()
{
    socket_.Close();
    running_ = false;
    rooms_.clear();
    sentQueries_.clear();
    refreshPending_ = false;
    hasSentQuery_ = false;
}

void RoomDiscoveryClient::Refresh()
{
    if (running_)
    {
        refreshPending_ = true;
    }
}

void RoomDiscoveryClient::PruneSentQueries(DiscoveryTimePoint now)
{
    for (auto iterator = sentQueries_.begin(); iterator != sentQueries_.end();)
    {
        if (IsExpired(now, iterator->sentAt, config_.queryLifetime))
        {
            iterator = sentQueries_.erase(iterator);
        }
        else
        {
            ++iterator;
        }
    }
    while (sentQueries_.size() > kMaxSentQueries)
    {
        sentQueries_.erase(sentQueries_.begin());
    }
}

void RoomDiscoveryClient::PruneRooms(DiscoveryTimePoint now)
{
    for (auto iterator = rooms_.begin(); iterator != rooms_.end();)
    {
        if (IsExpired(now, iterator->receivedAt, config_.roomTtl))
        {
            iterator = rooms_.erase(iterator);
        }
        else
        {
            ++iterator;
        }
    }
}

bool RoomDiscoveryClient::SendQuery(DiscoveryTimePoint now)
{
    protocol::DiscoveryQuery query;
    query.queryId = nextQueryId_;
    ++nextQueryId_;
    if (nextQueryId_ == 0)
    {
        nextQueryId_ = 1;
    }
    std::vector<std::uint8_t> bytes;
    if (!protocol::EncodeDiscoveryQuery(query, bytes))
    {
        lastError_ = "failed to encode discovery query";
        refreshPending_ = false;
        return false;
    }
    std::vector<std::string> targets = config_.queryTargets;
    if (targets.empty())
    {
        targets = ListIPv4BroadcastAddresses();
    }
    if (targets.empty())
    {
        targets.push_back("255.255.255.255");
    }
    bool sentAny = false;
    bool wouldBlockAny = false;
    for (const std::string& target : targets)
    {
        bool wouldBlock = false;
        const int sent = socket_.SendTo(target, config_.discoveryPort, bytes, &wouldBlock);
#if defined(__ANDROID__)
        if (!hasSentQuery_)
        {
            __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "UDP query %s:%u sent=%d",
                                target.c_str(), config_.discoveryPort, sent);
        }
#endif
        if (sent == static_cast<int>(bytes.size()))
        {
            sentAny = true;
        }
        else if (wouldBlock)
        {
            wouldBlockAny = true;
        }
    }
    refreshPending_ = false;
    hasSentQuery_ = true;
    lastQuerySentAt_ = now;
    if (!sentAny)
    {
        lastError_ = wouldBlockAny ? "discovery query would block" : "failed to send discovery query";
        return false;
    }
    lastError_.clear();
    ++queryOrder_;
    sentQueries_.push_back(SentQuery{query.queryId, now, queryOrder_});
    PruneSentQueries(now);
    return true;
}

void RoomDiscoveryClient::HandleReply(const protocol::DiscoveryReply& reply,
                                      const std::string& sourceAddress,
                                      std::uint64_t queryOrder, DiscoveryTimePoint now)
{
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

    for (RoomEntry& entry : rooms_)
    {
        if (entry.room.room == room.room && entry.room.tcpPort == room.tcpPort)
        {
            if (queryOrder < entry.queryOrder)
            {
                return;
            }
            if (IsLoopbackAddress(room.hostAddress) && !IsLoopbackAddress(entry.room.hostAddress))
            {
                room.hostAddress = entry.room.hostAddress;
            }
            entry.room = std::move(room);
            entry.receivedAt = now;
            entry.queryOrder = queryOrder;
            return;
        }
    }
    if (config_.maxRooms == 0)
    {
        return;
    }
    if (rooms_.size() >= config_.maxRooms)
    {
        PruneRooms(now);
    }
    if (rooms_.size() >= config_.maxRooms)
    {
        auto oldest = rooms_.begin();
        for (auto iterator = rooms_.begin(); iterator != rooms_.end(); ++iterator)
        {
            if (iterator->receivedAt < oldest->receivedAt)
            {
                oldest = iterator;
            }
        }
        rooms_.erase(oldest);
    }
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "UDP room from %s:%u", sourceAddress.c_str(),
                        room.tcpPort);
#endif
    RoomEntry entry;
    entry.room = std::move(room);
    entry.receivedAt = now;
    entry.queryOrder = queryOrder;
    rooms_.push_back(std::move(entry));
}

void RoomDiscoveryClient::Poll()
{
    if (!running_)
    {
        return;
    }
    DiscoveryTimePoint now = Now();
    const bool dueAuto =
        !hasSentQuery_ || now - lastQuerySentAt_ >= config_.queryInterval;
    const bool dueRefresh =
        refreshPending_ && (!hasSentQuery_ || now - lastQuerySentAt_ >= config_.refreshMinInterval);
    if (dueAuto || dueRefresh)
    {
        SendQuery(now);
        now = Now();
    }

    std::array<std::uint8_t, kReceiveBufferBytes> buffer{};
    for (std::size_t processed = 0; processed < config_.maxPacketsPerPoll; ++processed)
    {
        std::string sourceAddress;
        std::uint16_t sourcePort = 0;
        bool wouldBlock = false;
        const int received = socket_.ReceiveFrom(buffer.data(), buffer.size(), &sourceAddress,
                                                 &sourcePort, &wouldBlock);
        if (received < 0)
        {
            if (wouldBlock)
            {
                break;
            }
            break;
        }
        if (received == 0)
        {
            continue;
        }
        protocol::DiscoveryPacket packet;
        if (protocol::DecodeDiscoveryPacket(buffer.data(), static_cast<std::size_t>(received),
                                            packet) != protocol::DiscoveryDecodeStatus::Ok ||
            packet.type != protocol::DiscoveryMessageType::Reply)
        {
            continue;
        }
        if (sourceAddress.empty())
        {
            continue;
        }
        const SentQuery* matched = nullptr;
        for (const SentQuery& sent : sentQueries_)
        {
            if (sent.queryId == packet.reply.queryId)
            {
                if (!IsExpired(now, sent.sentAt, config_.queryLifetime))
                {
                    matched = &sent;
                }
                break;
            }
        }
        if (matched == nullptr)
        {
            continue;
        }
        HandleReply(packet.reply, sourceAddress, matched->order, now);
    }
    PruneSentQueries(now);
    PruneRooms(now);
}

std::vector<DiscoveredRoom> RoomDiscoveryClient::Rooms() const
{
    const DiscoveryTimePoint now = Now();
    std::vector<DiscoveredRoom> result;
    for (const RoomEntry& entry : rooms_)
    {
        if (!IsExpired(now, entry.receivedAt, config_.roomTtl))
        {
            result.push_back(entry.room);
        }
    }
    std::stable_sort(result.begin(), result.end(),
                     [](const DiscoveredRoom& left, const DiscoveredRoom& right)
                     {
                         if (left.joinable != right.joinable)
                         {
                             return left.joinable && !right.joinable;
                         }
                         if (left.roomName != right.roomName)
                         {
                             return left.roomName < right.roomName;
                         }
                         if (left.hostName != right.hostName)
                         {
                             return left.hostName < right.hostName;
                         }
                         if (left.room != right.room)
                         {
                             return static_cast<std::uint64_t>(left.room) <
                                    static_cast<std::uint64_t>(right.room);
                         }
                         if (left.hostAddress != right.hostAddress)
                         {
                             return left.hostAddress < right.hostAddress;
                         }
                         return left.tcpPort < right.tcpPort;
                     });
    return result;
}

} // namespace cts::network
