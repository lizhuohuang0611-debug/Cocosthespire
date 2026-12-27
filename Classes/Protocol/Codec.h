/***************************************************************************
  文件名称：Codec.h
  功    能：定义协议帧格式、消息类型编号以及消息与字节流之间的编解码接口。
  调用关系：Network 层的 FramedConnection 发送和接收 Message；
            ProtocolCodecTests 直接验证往返与边界解码。
  说    明：帧头固定 12 字节：magic[4]("CTSP") + version(u16) + type(u16) + length(u32)，
            所有整数均为小端序。版本不匹配、非法魔数或超长负载视为不可恢复的帧错误。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_PROTOCOL_CODEC_H_
#define COCOSTHESPIRE_CLASSES_PROTOCOL_CODEC_H_

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Protocol/WireTypes.h"

namespace cts::protocol
{

inline constexpr std::uint16_t kProtocolVersion = 26;  // 凭证重连改变大厅消息格式。
inline constexpr std::uint16_t kBattleFramePayloadVersion = 25;  // 战斗帧负载与大厅握手独立。
inline constexpr std::size_t kFrameHeaderBytes = 12;

enum class MessageType : std::uint16_t
{
    JoinRoomRequest = 1,
    JoinRoomResponse = 2,
    RoomStateUpdate = 3,
    ReadyRequest = 4,
    StartBattle = 5,
    CommandEnvelope = 6,
    CommandResult = 7,
    BattleFrame = 8,
    SnapshotRequest = 9,
    SnapshotResponse = 10,
    BattleStopped = 11,
    Ping = 12,
    Pong = 13,
    ProtocolError = 14,
    AdventureAction = 15,
    AdventureState = 16,
    LeaveRoomRequest = 17,
    LeaveRoomAck = 18,
    RoomPausedNotice = 19
};

struct FrameHeader
{
    std::uint16_t version = 0;
    std::uint16_t type = 0;
    std::uint32_t payloadLength = 0;
};

enum class FrameStatus
{
    Ok,
    NeedMore,
    InvalidMagic,
    UnsupportedVersion,
    PayloadTooLarge,
    UnknownMessage
};

enum class DecodeStatus
{
    Ok,
    UnknownType,
    InvalidPayload
};

// Validate the bounded stage projection before publishing or encoding it.
bool IsValidBattleMap(const BattleMapView& map);

// 将消息编码为完整帧（含 12 字节帧头）；缺少必填用药槽位、地图或变牌事件无效时返回空数组。
std::vector<std::uint8_t> EncodeMessage(const Message& message);

// 只编码负载，并可选输出消息类型编号；无效数据同样返回空数组。
std::vector<std::uint8_t> EncodePayload(const Message& message, std::uint16_t* typeOut);

// 将给定类型的负载解码为消息；负载末尾存在多余字节也视为无效。
DecodeStatus DecodeMessage(std::uint16_t type, const std::uint8_t* payload,
                           std::size_t size, Message& out);

// 从连续 TCP 字节流中切分协议帧，支持半包、粘包与边界错误检测。
class FrameDecoder
{
public:
    void Append(const std::uint8_t* data, std::size_t size);
    FrameStatus Next(FrameHeader* header, std::vector<std::uint8_t>* payload);
    void Reset();
    std::size_t BufferedBytes() const;

private:
    void Compact();

    std::vector<std::uint8_t> buffer_;
    std::size_t head_ = 0;
    FrameStatus fatalStatus_ = FrameStatus::Ok;
};

} // namespace cts::protocol

#endif // COCOSTHESPIRE_CLASSES_PROTOCOL_CODEC_H_
