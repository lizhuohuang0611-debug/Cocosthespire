/***************************************************************************
  文件名称：DiscoveryTypes.h
  功    能：定义房间发现请求、响应和房间状态。
  调用关系：DiscoveryCodec、RoomDiscovery和协议/网络测试共同引用。
  说    明：发现报文独立于现有CTSPTCP帧协议，所有多字节整数使用小端序，字符串使用UTF-8字节序列；
            本文件不持有任何套接字或线程状态。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_PROTOCOL_DISCOVERY_TYPES_H_
#define COCOSTHESPIRE_CLASSES_PROTOCOL_DISCOVERY_TYPES_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace cts::protocol {

inline constexpr std::uint16_t kDiscoveryVersion = 2;
inline constexpr std::array<std::uint8_t, 4> kDiscoveryMagic = {'C', 'T', 'S',
                                                                'D'};
inline constexpr std::uint16_t kDiscoveryDefaultUdpPort = 37020;
inline constexpr std::size_t kDiscoveryMaxPacketBytes = 512;
inline constexpr std::size_t kDiscoveryMaxNameBytes = 64;
inline constexpr std::uint8_t kDiscoveryMaxPlayers = 2;
inline constexpr std::size_t kDiscoveryQueryBytes = 15;
inline constexpr std::size_t kDiscoveryReplyFixedBytes = 37;

/***************************************************************************
  类型名称：DiscoveryMessageType
  功    能：区分发现查询和房主响应。
  说    明：Query 用于访客广播查询，Reply 用于房主单播响应。
 ***************************************************************************/
enum class DiscoveryMessageType : std::uint8_t { Query = 1, Reply = 2 };

/***************************************************************************
  类型名称：DiscoveryRoomPhase
  功    能：描述发现协议中可公开的房间阶段。
  说    明：关闭房间后停止回应查询，不发布 Closed 状态。
 ***************************************************************************/
enum class DiscoveryRoomPhase : std::uint8_t {
  Lobby = 0,
  Starting = 1,
  InBattle = 2
};

/***************************************************************************
  类型名称：DiscoveryDecodeStatus
  功    能：区分发现报文的解码结果。
  说    明：Ok 表示成功，其余值表示具体拒绝原因。
 ***************************************************************************/
enum class DiscoveryDecodeStatus {
  Ok,
  TooShort,
  TooLong,
  InvalidMagic,
  UnsupportedVersion,
  InvalidType,
  InvalidLength,
  InvalidField,
  InvalidUtf8
};

/***************************************************************************
  类型名称：DiscoveryQuery
  功    能：保存房间发现查询编号。
  说    明：queryId 必须非零，房主在响应中原样返回。
 ***************************************************************************/
struct DiscoveryQuery {
  std::uint64_t queryId = 0;
};

/***************************************************************************
  类型名称：DiscoveryReply
  功    能：保存房间号、TCP 端口、实时人数、阶段和显示名称。
  说    明：展示名称使用 UTF-8 编码。
 ***************************************************************************/
struct DiscoveryReply {
  std::uint64_t queryId = 0;
  std::uint64_t roomId = 0;
  std::uint16_t tcpPort = 0;
  std::uint8_t playerCount = 0;
  std::uint8_t maxPlayers = kDiscoveryMaxPlayers;
  DiscoveryRoomPhase roomPhase = DiscoveryRoomPhase::Lobby;
  std::string roomName;
  std::string hostName;
  // 协议 v2 新增：房间是否从多人存档恢复、正在等待原访客凭证重连，以及本次冒险标识。
  bool resumable = false;
  std::uint64_t runId = 0;
};

/***************************************************************************
  类型名称：DiscoveryPacket
  功    能：表示解码后的房间发现报文。
  说    明：根据 type 选择对应的查询或响应字段。
 ***************************************************************************/
struct DiscoveryPacket {
  DiscoveryMessageType type = DiscoveryMessageType::Query;
  DiscoveryQuery query;
  DiscoveryReply reply;
};

}  // namespace cts::protocol

#endif  // COCOSTHESPIRE_CLASSES_PROTOCOL_DISCOVERY_TYPES_H_
