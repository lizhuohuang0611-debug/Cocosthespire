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

// 发现报文类型：Query 为客机广播查询，Reply 为房主单播响应。
/***************************************************************************
  类型名称：DiscoveryMessageType
  功    能：区分发现消息类型的取值。
  说    明：取值包括 Query、Reply。
 ***************************************************************************/
enum class DiscoveryMessageType : std::uint8_t { Query = 1, Reply = 2 };

// 发现层房间阶段：不发布 Closed，关闭房间直接停止回应。
/***************************************************************************
  类型名称：DiscoveryRoomPhase
  功    能：区分发现房间阶段的取值。
  说    明：取值包括 Lobby、Starting、InBattle。
 ***************************************************************************/
enum class DiscoveryRoomPhase : std::uint8_t {
  Lobby = 0,
  Starting = 1,
  InBattle = 2
};

// 解码结果：Ok 成功，其余值表示被拒绝的具体原因。
/***************************************************************************
  类型名称：DiscoveryDecodeStatus
  功    能：区分发现解码状态的取值。
  说    明：取值包括 Ok、TooShort、TooLong、InvalidMagic、UnsupportedVersion 等。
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

// 查询报文：queryId 非零，房主响应时原样回显。
/***************************************************************************
  类型名称：DiscoveryQuery
  功    能：保存发现查询相关的查询编号。
  说    明：包含 queryId 字段。
 ***************************************************************************/
struct DiscoveryQuery {
  std::uint64_t queryId = 0;
};

// 响应报文：房间号、TCP 端口、实时人数、阶段与 UTF-8 展示名称。
/***************************************************************************
  类型名称：DiscoveryReply
  功    能：保存发现答复相关的查询编号、房间编号、TCP端口。
  说    明：包含 queryId、roomId、tcpPort、playerCount、maxPlayers 等字段。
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

// 解码后的通用报文容器，按 type 区分有效字段。
/***************************************************************************
  类型名称：DiscoveryPacket
  功    能：保存发现数据包相关的类型、查询、答复。
  说    明：包含 type、query、reply 字段。
 ***************************************************************************/
struct DiscoveryPacket {
  DiscoveryMessageType type = DiscoveryMessageType::Query;
  DiscoveryQuery query;
  DiscoveryReply reply;
};

}  // namespace cts::protocol

#endif  // COCOSTHESPIRE_CLASSES_PROTOCOL_DISCOVERY_TYPES_H_
