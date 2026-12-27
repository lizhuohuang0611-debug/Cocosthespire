/***************************************************************************
  文件名称：RoomDiscovery.h
  功    能：局域网 UDP 房间发现服务：房主响应查询，客机广播查询并维护候选房间缓存。
  调用关系：房主持有 HostSession 与 RoomDiscoveryHost，客机持有 RoomDiscoveryClient；
            客机点击候选项后仍通过 GuestBattleClient 走现有 TCP 加入流程。
  说    明：全部接口默认在游戏更新线程调用，不创建线程。房主借用 HostSession，
            必须先 Stop 再销毁 HostSession；发现失败不影响已有 TCP 战斗。
***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ROOM_DISCOVERY_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ROOM_DISCOVERY_H_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "Network/HostSession.h"
#include "Network/UdpSocket.h"
#include "Protocol/DiscoveryTypes.h"
#include "Protocol/WireTypes.h"

namespace cts::network
{

using DiscoveryTimePoint = std::chrono::steady_clock::time_point;
using DiscoveryClock = std::function<DiscoveryTimePoint()>;

/***************************************************************************
  类型名称：DiscoveredRoom
  功    能：保存一条候选房间信息，供大厅列表展示与点击加入。
  说    明：hostAddress 始终来自 recvfrom 的响应源 IPv4 地址，不信任报文自称地址；
            joinable 仅为列表提示，最终加入结果以 TCP JoinRoomResponse 为准。
***************************************************************************/
struct DiscoveredRoom
{
    protocol::RoomId room{};
    std::string roomName;
    std::string hostName;
    std::string hostAddress;
    std::uint16_t tcpPort = 0;
    std::uint8_t playerCount = 0;
    std::uint8_t maxPlayers = protocol::kDiscoveryMaxPlayers;
    protocol::DiscoveryRoomPhase roomPhase = protocol::DiscoveryRoomPhase::Lobby;
    bool joinable = false;
    // 房主从多人存档恢复、正在等待原访客凭证重连时为 true。
    bool resumable = false;
    protocol::RunId runId{};

    /***************************************************************************
      函数名称：StableKey
      功    能：生成跨刷新稳定的界面选择键。
      输入参数：无。
      返 回 值：由来源地址、TCP 端口与房间号拼接的字符串。
      说    明：列表刷新后应用可用该键继续选中同一行，避免误加入另一房间。
    ***************************************************************************/
    std::string StableKey() const;
};

/***************************************************************************
  类型名称：RoomDiscoveryConfig
  功    能：配置发现服务绑定地址、UDP 发现端口、查询目标与刷新/过期/限流参数。
  说    明：discoveryPort 为 0 时由系统分配临时端口，测试通过 Port() 读取实际端口；
            queryTargets 为空时向 255.255.255.255 及各网卡子网定向广播地址发送。
***************************************************************************/
struct RoomDiscoveryConfig
{
    std::string bindAddress = "0.0.0.0";
    std::uint16_t discoveryPort = protocol::kDiscoveryDefaultUdpPort;
    std::vector<std::string> queryTargets;
    std::chrono::milliseconds queryInterval{1000};
    std::chrono::milliseconds refreshMinInterval{250};
    std::chrono::milliseconds roomTtl{4000};
    std::chrono::milliseconds queryLifetime{4000};
    std::chrono::milliseconds rateLimitWindow{1000};
    std::size_t maxPacketsPerPoll = 64;
    std::size_t maxRooms = 128;
    std::size_t maxRepliesPerSource = 10;
    std::size_t maxRepliesGlobal = 100;
    // 移动端允许在 UDP 端口不可用时通过 TCP 直连。
#if defined(__ANDROID__)
    bool allowDirectOnly = true;
#else
    bool allowDirectOnly = false;
#endif
};

/***************************************************************************
  类型名称：RoomDiscoveryHost
  功    能：绑定固定 UDP 发现端口，校验查询报文并按实时房间状态单播响应。
  说    明：借用 HostSession，不拥有 TCP 会话；必须在销毁 HostSession 前调用 Stop。
            不设置端口复用，同一机器第二个房主绑定失败时通过 LastError 明确报错。
***************************************************************************/
class RoomDiscoveryHost
{
public:
    /***************************************************************************
      函数名称：RoomDiscoveryHost
      功    能：构造房主发现服务。
      输入参数：config：发现配置；clock：可注入时钟，为空时使用 steady_clock。
      返 回 值：无。
      说    明：构造不绑定套接字，需调用 Start 启动。
    ***************************************************************************/
    explicit RoomDiscoveryHost(RoomDiscoveryConfig config = {}, DiscoveryClock clock = {});
    ~RoomDiscoveryHost();
    RoomDiscoveryHost(const RoomDiscoveryHost&) = delete;
    RoomDiscoveryHost& operator=(const RoomDiscoveryHost&) = delete;

    /***************************************************************************
      函数名称：Start
      功    能：绑定 UDP 发现端口并开始响应合法查询。
      输入参数：session：房主会话，要求 TCP 监听端口有效；roomName：展示用房间名。
      返 回 值：绑定并启动成功返回 true，否则返回 false 并设置 LastError。
      说    明：对已在运行的实例重复调用、房间名超过 64 字节或非法 UTF-8、
                会话无监听端口、发现端口被占用均会失败。
    ***************************************************************************/
    bool Start(HostSession& session, std::string roomName);

    /***************************************************************************
      函数名称：Poll
      功    能：非阻塞读取查询、应用限流并反映最新房间状态发送单播响应。
      输入参数：无。
      返 回 值：无。
      说    明：单次最多处理 maxPacketsPerPoll 个报文；房间关闭或 TCP 端口为 0
                时停止回应，不发布 Closed 条目。
    ***************************************************************************/
    void Poll();

    /***************************************************************************
      函数名称：Stop
      功    能：停止响应并关闭发现套接字。
      输入参数：无。
      返 回 值：无。
      说    明：可重复调用；不关闭、不修改 HostSession 的 TCP 连接。
    ***************************************************************************/
    void Stop();

    bool Running() const;
    std::uint16_t Port() const;
    const std::string& LastError() const;

private:
    struct RateWindow
    {
        DiscoveryTimePoint windowStart{};
        std::size_t count = 0;
        bool initialized = false;
    };

    DiscoveryTimePoint Now() const;
    void PruneRateWindows(DiscoveryTimePoint now);
    bool AllowReply(const std::string& sourceAddress, DiscoveryTimePoint now);
    bool BuildReply(std::uint64_t queryId, protocol::DiscoveryReply& reply) const;

    HostSession* session_ = nullptr;
    RoomDiscoveryConfig config_;
    DiscoveryClock clock_;
    UdpSocket socket_;
    std::string roomName_;
    std::string lastError_;
    bool running_ = false;
    RateWindow globalWindow_;
    std::map<std::string, RateWindow> sourceWindows_;
};

/***************************************************************************
  类型名称：RoomDiscoveryClient
  功    能：通过临时 UDP 端口发送查询、接收房主单播响应并维护候选房间缓存。
  说    明：自动每秒查询、手动刷新按 250ms 节流、房间按最后一次合法回复起
            4 秒过期；去重键为 (源 IPv4, TCP 端口, RoomId)。发现过程不发起 TCP 连接。
***************************************************************************/
class RoomDiscoveryClient
{
public:
    /***************************************************************************
      函数名称：RoomDiscoveryClient
      功    能：构造客机发现服务。
      输入参数：config：发现配置；clock：可注入时钟，为空时使用 steady_clock。
      返 回 值：无。
      说    明：构造不绑定套接字，需调用 Start 启动。
    ***************************************************************************/
    explicit RoomDiscoveryClient(RoomDiscoveryConfig config = {}, DiscoveryClock clock = {});
    ~RoomDiscoveryClient();
    RoomDiscoveryClient(const RoomDiscoveryClient&) = delete;
    RoomDiscoveryClient& operator=(const RoomDiscoveryClient&) = delete;

    /***************************************************************************
      函数名称：Start
      功    能：绑定临时 UDP 端口并立即发送首次查询。
      输入参数：无。
      返 回 值：绑定并启动成功返回 true；已运行或绑定失败返回 false。
      说    明：绑定失败原因写入 LastError；发送失败也会记录在 LastError。
    ***************************************************************************/
    bool Start();

    /***************************************************************************
      函数名称：Refresh
      功    能：请求尽快重新查询，不清除仍然有效的缓存房间。
      输入参数：无。
      返 回 值：无。
      说    明：不阻塞；重复调用在 Poll 中按 refreshMinInterval 合并节流。
    ***************************************************************************/
    void Refresh();

    /***************************************************************************
      函数名称：Poll
      功    能：驱动定时查询、手动刷新、回应接收、去重、过期移除与数量限制。
      输入参数：无。
      返 回 值：无。
      说    明：单次最多处理 maxPacketsPerPoll 个报文，其余留待下一轮；
                当前缓存最多保留 maxRooms 个房间。
    ***************************************************************************/
    void Poll();

    /***************************************************************************
      函数名称：Rooms
      功    能：返回当前有效候选房间的值拷贝列表。
      输入参数：无。
      返 回 值：按可加入优先、房间名、房主名、房间号、地址、端口稳定排序的列表。
      说    明：调用方不持有内部缓存引用；已超过 roomTtl 的条目不会被返回。
    ***************************************************************************/
    std::vector<DiscoveredRoom> Rooms() const;

    /***************************************************************************
      函数名称：Stop
      功    能：停止查询并关闭套接字、清空缓存与待发送状态。
      输入参数：无。
      返 回 值：无。
      说    明：可重复调用；再次 Start 可重新使用，不影响 TCP 会话。
    ***************************************************************************/
    void Stop();

    bool Running() const;
    const std::string& LastError() const;

private:
    struct SentQuery
    {
        std::uint64_t queryId = 0;
        DiscoveryTimePoint sentAt{};
        std::uint64_t order = 0;
    };

    struct RoomEntry
    {
        DiscoveredRoom room;
        DiscoveryTimePoint receivedAt{};
        std::uint64_t queryOrder = 0;
    };

    DiscoveryTimePoint Now() const;
    bool SendQuery(DiscoveryTimePoint now);
    void PruneSentQueries(DiscoveryTimePoint now);
    void PruneRooms(DiscoveryTimePoint now);
    void HandleReply(const protocol::DiscoveryReply& reply, const std::string& sourceAddress,
                     std::uint64_t queryOrder, DiscoveryTimePoint now);

    RoomDiscoveryConfig config_;
    DiscoveryClock clock_;
    UdpSocket socket_;
    std::string lastError_;
    bool running_ = false;
    std::uint64_t nextQueryId_ = 1;
    std::uint64_t queryOrder_ = 0;
    std::vector<SentQuery> sentQueries_;
    bool hasSentQuery_ = false;
    DiscoveryTimePoint lastQuerySentAt_{};
    bool refreshPending_ = false;
    std::vector<RoomEntry> rooms_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_ROOM_DISCOVERY_H_
