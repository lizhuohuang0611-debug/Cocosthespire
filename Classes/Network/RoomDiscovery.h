/***************************************************************************
  文件名称：RoomDiscovery.h
  功    能：声明用于通过 UDP 查询和发布局域网房间的接口和数据类型。
  调用关系：房主持有HostSession与RoomDiscoveryHost，客机持有RoomDiscoveryClient；
            客机点击候选项后仍通过GuestBattleClient走现有TCP加入流程。
  说    明：全部接口默认在游戏更新线程调用，不创建线程。房主借用HostSession，
            必须先Stop再销毁HostSession；发现失败不影响已有TCP战斗。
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

namespace cts::network {

/***************************************************************************
  类型名称：DiscoveryTimePoint
  功    能：为发现时间位置定义类型别名。
  说    明：对应 std::chrono::steady_clock::time_point，用于联机中的发现时间位置。
 ***************************************************************************/
using DiscoveryTimePoint = std::chrono::steady_clock::time_point;
/***************************************************************************
  类型名称：DiscoveryClock
  功    能：为发现时钟定义类型别名。
  说    明：封装可调用对象，参数和返回值由签名约定。
 ***************************************************************************/
using DiscoveryClock = std::function<DiscoveryTimePoint()>;

/***************************************************************************
  类型名称：DiscoveredRoom
  功    能：保存一条候选房间信息，供大厅列表展示与点击加入。
  说    明：hostAddress始终来自recvfrom的响应源IPv4地址，不信任报文自称地址；
            joinable仅为列表提示，最终加入结果以TCPJoinRoomResponse为准。
 ***************************************************************************/
struct DiscoveredRoom {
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
    返 回 值：由来源地址、TCP端口与房间号拼接的字符串。
    说    明：列表刷新后应用可用该键继续选中同一行，避免误加入另一房间。
   ***************************************************************************/
  std::string StableKey() const;
};

/***************************************************************************
  类型名称：RoomDiscoveryConfig
  功    能：配置发现服务绑定地址、UDP发现端口、查询目标与刷新/过期/限流参数。
  说    明：discoveryPort为0时由系统分配临时端口，测试通过Port()读取实际端口；
            queryTargets为空时向255.255.255.255及各网卡子网定向广播地址发送。
 ***************************************************************************/
struct RoomDiscoveryConfig {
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
  功    能：绑定固定UDP发现端口，校验查询报文并按实时房间状态单播响应。
  说    明：借用HostSession，不拥有TCP会话；必须在销毁HostSession前调用Stop。不设置端口复用，
            同一机器第二个房主绑定失败时通过LastError明确报错。
 ***************************************************************************/
class RoomDiscoveryHost {
 public:
  /***************************************************************************
    函数名称：RoomDiscoveryHost
    功    能：构造房主发现服务。
    输入参数：config：发现配置，默认为 {}；clock：可注入时钟，为空时使用steady_clock，默认为 {}。
    返 回 值：无。
    说    明：构造不绑定套接字，需调用Start启动。
   ***************************************************************************/
  explicit RoomDiscoveryHost(RoomDiscoveryConfig config = {},
                             DiscoveryClock clock = {});
  /***************************************************************************
    函数名称：~RoomDiscoveryHost
    功    能：结束 RoomDiscoveryHost 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由 RoomDiscoveryHost 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  ~RoomDiscoveryHost();
  /***************************************************************************
    函数名称：RoomDiscoveryHost
    功    能：禁止复制构造 RoomDiscoveryHost 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  RoomDiscoveryHost(const RoomDiscoveryHost&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 RoomDiscoveryHost 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  RoomDiscoveryHost& operator=(const RoomDiscoveryHost&) = delete;

  /***************************************************************************
    函数名称：Start
    功    能：绑定UDP发现端口并开始响应合法查询。
    输入参数：session：房主会话，要求TCP监听端口有效；roomName：展示用房间名。
    返 回 值：绑定并启动成功返回true，否则返回false并设置LastError。
    说    明：对已在运行的实例重复调用、房间名超过64字节或非法UTF-8、会话无监听端口、发现端口被占用均会失败。
   ***************************************************************************/
  bool Start(HostSession& session, std::string roomName);

  /***************************************************************************
    函数名称：Poll
    功    能：处理当前可读的房间发现查询。
    输入参数：无。
    返 回 值：无。
    说    明：未运行时直接返回，先清理过期的限流记录。
   ***************************************************************************/
  void Poll();

  /***************************************************************************
    函数名称：Stop
    功    能：关闭房间发现房主的通信资源。
    输入参数：无。
    返 回 值：无。
    说    明：可重复调用；不关闭、不修改HostSession的TCP连接。
   ***************************************************************************/
  void Stop();

  /***************************************************************************
    函数名称：Running
    功    能：正在运行。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 RoomDiscoveryHost 当前保存的数据。
   ***************************************************************************/
  bool Running() const;
  /***************************************************************************
    函数名称：Port
    功    能：查询房间发现端口。
    输入参数：无。
    返 回 值：本地 UDP 端口号。
    说    明：从发现套接字读取实际绑定值。
   ***************************************************************************/
  std::uint16_t Port() const;
  /***************************************************************************
    函数名称：LastError
    功    能：取得上一次错误。
    输入参数：无。
    返 回 值：上一次错误对应的文本的引用。
    说    明：查询 RoomDiscoveryHost 当前保存的数据。
   ***************************************************************************/
  const std::string& LastError() const;

 private:
  /***************************************************************************
    类型名称：RateWindow
    功    能：保存比率窗口相关的窗口开始、数量、initialized。
    说    明：包含 windowStart、count、initialized 字段。
   ***************************************************************************/
  struct RateWindow {
    DiscoveryTimePoint windowStart{};
    std::size_t count = 0;
    bool initialized = false;
  };

  /***************************************************************************
    函数名称：Now
    功    能：取得当前时间。
    输入参数：无。
    返 回 值：发现时间位置。
    说    明：查询 RoomDiscoveryHost 当前保存的数据。
   ***************************************************************************/
  DiscoveryTimePoint Now() const;
  /***************************************************************************
    函数名称：PruneRateWindows
    功    能：清除比率Windows。
    输入参数：now：当前时间。
    返 回 值：无。
    说    明：由 RoomDiscoveryHost 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void PruneRateWindows(DiscoveryTimePoint now);
  /***************************************************************************
    函数名称：AllowReply
    功    能：允许答复。
    输入参数：sourceAddress：数据报来源地址；now：当前时间。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 RoomDiscoveryHost 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool AllowReply(const std::string& sourceAddress, DiscoveryTimePoint now);
  /***************************************************************************
    函数名称：BuildReply
    功    能：计算标志中的构造答复。
    输入参数：queryId：发现请求的查询编号；reply：本次答复。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 RoomDiscoveryHost 当前保存的数据。
   ***************************************************************************/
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
  功    能：通过临时UDP端口发送查询、接收房主单播响应并维护候选房间缓存。
  说    明：自动每秒查询、手动刷新按250ms节流、房间按最后一次合法回复起4秒过期；
            去重键为(源IPv4,TCP端口,RoomId)。发现过程不发起TCP连接。
 ***************************************************************************/
class RoomDiscoveryClient {
 public:
  /***************************************************************************
    函数名称：RoomDiscoveryClient
    功    能：构造客机发现服务。
    输入参数：config：发现配置，默认为 {}；clock：可注入时钟，为空时使用steady_clock，默认为 {}。
    返 回 值：无。
    说    明：构造不绑定套接字，需调用Start启动。
   ***************************************************************************/
  explicit RoomDiscoveryClient(RoomDiscoveryConfig config = {},
                               DiscoveryClock clock = {});
  /***************************************************************************
    函数名称：~RoomDiscoveryClient
    功    能：结束 RoomDiscoveryClient 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由 RoomDiscoveryClient 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  ~RoomDiscoveryClient();
  /***************************************************************************
    函数名称：RoomDiscoveryClient
    功    能：禁止复制构造 RoomDiscoveryClient 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  RoomDiscoveryClient(const RoomDiscoveryClient&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 RoomDiscoveryClient 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  RoomDiscoveryClient& operator=(const RoomDiscoveryClient&) = delete;

  /***************************************************************************
    函数名称：Start
    功    能：绑定临时UDP端口并立即发送首次查询。
    输入参数：无。
    返 回 值：绑定并启动成功返回true；已运行或绑定失败返回false。
    说    明：绑定失败原因写入LastError；发送失败也会记录在LastError。
   ***************************************************************************/
  bool Start();

  /***************************************************************************
    函数名称：Refresh
    功    能：请求刷新房间列表。
    输入参数：无。
    返 回 值：无。
    说    明：运行中设置刷新标记，由下一次轮询处理。
   ***************************************************************************/
  void Refresh();

  /***************************************************************************
    函数名称：Poll
    功    能：推进房间查询和响应处理。
    输入参数：无。
    返 回 值：无。
    说    明：根据刷新标记和自动查询时间处理 UDP 数据报。
   ***************************************************************************/
  void Poll();

  /***************************************************************************
    函数名称：Rooms
    功    能：读取仍有效的房间列表。
    输入参数：无。
    返 回 值：未过期的候选房间副本。
    说    明：依据响应接收时间和房间有效期筛选。
   ***************************************************************************/
  std::vector<DiscoveredRoom> Rooms() const;

  /***************************************************************************
    函数名称：Stop
    功    能：关闭房间发现客户端的通信资源。
    输入参数：无。
    返 回 值：无。
    说    明：可重复调用；再次Start可重新使用，不影响TCP会话。
   ***************************************************************************/
  void Stop();

  /***************************************************************************
    函数名称：Running
    功    能：正在运行。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 RoomDiscoveryClient 当前保存的数据。
   ***************************************************************************/
  bool Running() const;
  /***************************************************************************
    函数名称：LastError
    功    能：取得上一次错误。
    输入参数：无。
    返 回 值：上一次错误对应的文本的引用。
    说    明：查询 RoomDiscoveryClient 当前保存的数据。
   ***************************************************************************/
  const std::string& LastError() const;

 private:
  /***************************************************************************
    类型名称：SentQuery
    功    能：保存已发送查询相关的查询编号、已发送位于、顺序。
    说    明：包含 queryId、sentAt、order 字段。
   ***************************************************************************/
  struct SentQuery {
    std::uint64_t queryId = 0;
    DiscoveryTimePoint sentAt{};
    std::uint64_t order = 0;
  };

  /***************************************************************************
    类型名称：RoomEntry
    功    能：保存房间条目相关的房间、received位于、查询顺序。
    说    明：包含 room、receivedAt、queryOrder 字段。
   ***************************************************************************/
  struct RoomEntry {
    DiscoveredRoom room;
    DiscoveryTimePoint receivedAt{};
    std::uint64_t queryOrder = 0;
  };

  /***************************************************************************
    函数名称：Now
    功    能：取得当前时间。
    输入参数：无。
    返 回 值：发现时间位置。
    说    明：查询 RoomDiscoveryClient 当前保存的数据。
   ***************************************************************************/
  DiscoveryTimePoint Now() const;
  /***************************************************************************
    函数名称：SendQuery
    功    能：发送查询。
    输入参数：now：当前时间。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 RoomDiscoveryClient 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool SendQuery(DiscoveryTimePoint now);
  /***************************************************************************
    函数名称：PruneSentQueries
    功    能：清除已发送查询。
    输入参数：now：当前时间。
    返 回 值：无。
    说    明：由 RoomDiscoveryClient 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void PruneSentQueries(DiscoveryTimePoint now);
  /***************************************************************************
    函数名称：PruneRooms
    功    能：清除房间。
    输入参数：now：当前时间。
    返 回 值：无。
    说    明：由 RoomDiscoveryClient 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void PruneRooms(DiscoveryTimePoint now);
  /***************************************************************************
    函数名称：HandleReply
    功    能：处理答复。
    输入参数：reply：本次答复；sourceAddress：数据报来源地址；queryOrder：查询顺序；
              now：当前时间。
    返 回 值：无。
    说    明：查询 RoomDiscoveryClient 当前保存的数据。
   ***************************************************************************/
  void HandleReply(const protocol::DiscoveryReply& reply,
                   const std::string& sourceAddress, std::uint64_t queryOrder,
                   DiscoveryTimePoint now);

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

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_ROOM_DISCOVERY_H_
