/***************************************************************************
  文件名称：Codec.h
  功    能：声明用于编解码联机消息并从 TCP 字节流中提取完整帧的接口和数据类型。
  调用关系：网络层以 Message 传递消息，FrameDecoder 负责按帧拆分输入。
  说    明：输入可能跨多次读取，帧错误状态保留至显式重置。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_PROTOCOL_CODEC_H_
#define COCOSTHESPIRE_CLASSES_PROTOCOL_CODEC_H_

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Protocol/WireTypes.h"

namespace cts::protocol {

inline constexpr std::uint16_t kProtocolVersion =
    26;  // 凭证重连改变大厅消息格式。
inline constexpr std::uint16_t kBattleFramePayloadVersion =
    25;  // 战斗帧负载与大厅握手独立。
inline constexpr std::size_t kFrameHeaderBytes = 12;

/***************************************************************************
  类型名称：MessageType
  功    能：区分消息类型的取值。
  说    明：取值包括 JoinRoomRequest、JoinRoomResponse、RoomStateUpdate、ReadyRequest、StartBattle 等。
 ***************************************************************************/
enum class MessageType : std::uint16_t {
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

/***************************************************************************
  类型名称：FrameHeader
  功    能：保存协议版本、消息类型和载荷长度。
  说    明：按固定字节布局读写，载荷长度不包含帧头。
 ***************************************************************************/
struct FrameHeader {
  std::uint16_t version = 0;
  std::uint16_t type = 0;
  std::uint32_t payloadLength = 0;
};

/***************************************************************************
  类型名称：FrameStatus
  功    能：区分解帧状态的取值。
  说    明：取值包括 Ok、NeedMore、InvalidMagic、UnsupportedVersion、PayloadTooLarge 等。
 ***************************************************************************/
enum class FrameStatus {
  Ok,
  NeedMore,
  InvalidMagic,
  UnsupportedVersion,
  PayloadTooLarge,
  UnknownMessage
};

/***************************************************************************
  类型名称：DecodeStatus
  功    能：区分解码状态的取值。
  说    明：取值包括 Ok、UnknownType、InvalidPayload。
 ***************************************************************************/
enum class DecodeStatus { Ok, UnknownType, InvalidPayload };

// 发布或编码前校验章节视图的取值范围。
/***************************************************************************
  函数名称：IsValidBattleMap
  功    能：判断是否有效战斗地图。
  输入参数：map：当前章节地图。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于通信协议中的编解码联机消息并从 TCP 字节流中提取完整帧。
 ***************************************************************************/
bool IsValidBattleMap(const BattleMapView& map);

// 将消息编码为完整帧（含 12 字节帧头）；缺少必填用药槽位、地图或变牌事件无效时返回空数组。
/***************************************************************************
  函数名称：EncodeMessage
  功    能：编码可发送的完整消息帧。
  输入参数：message：错误提示或待处理的消息。
  返 回 值：帧头和载荷组成的字节序列，编码失败时为空。
  说    明：依次写入魔数、协议版本、消息类型及载荷长度。
 ***************************************************************************/
std::vector<std::uint8_t> EncodeMessage(const Message& message);

// 只编码负载，并可选输出消息类型编号；无效数据同样返回空数组。
/***************************************************************************
  函数名称：EncodePayload
  功    能：校验消息内容并编码载荷。
  输入参数：message：错误提示或待处理的消息；typeOut：用于接收消息类型的可选指针。
  返 回 值：消息载荷，校验未通过时为空。
  说    明：成功时通过非空 typeOut 写入消息类型，帧头由外层编码。
 ***************************************************************************/
std::vector<std::uint8_t> EncodePayload(const Message& message,
                                        std::uint16_t* typeOut);

// 将给定类型的负载解码为消息；负载末尾存在多余字节也视为无效。
/***************************************************************************
  函数名称：DecodeMessage
  功    能：根据消息类型分派载荷解码函数。
  输入参数：type：消息类型编号；payload：待传输的消息内容；size：输入数据的字节数；
            out：接收协议消息的输出位置，通过引用传入。
  返 回 值：解码状态，成功时通过 out 提供消息。
  说    明：按类型选择对应的读取入口，调用方根据状态决定是否使用输出。
 ***************************************************************************/
DecodeStatus DecodeMessage(std::uint16_t type, const std::uint8_t* payload,
                           std::size_t size, Message& out);

// 从连续 TCP 字节流中切分协议帧，支持半包、粘包与边界错误检测。
/***************************************************************************
  类型名称：FrameDecoder
  功    能：维护尚未消费的 TCP 字节并逐帧解析。
  说    明：使用 head_ 记录消费位置，半包等待后续字节，非法帧使解码器进入错误状态。
 ***************************************************************************/
class FrameDecoder {
 public:
  /***************************************************************************
    函数名称：Append
    功    能：将新到达的字节追加到缓冲区。
    输入参数：data：输入字节缓冲区的起始地址；size：输入数据的字节数。
    返 回 值：无。
    说    明：保留已接收的半包，下一次 Next 继续解析。
   ***************************************************************************/
  void Append(const std::uint8_t* data, std::size_t size);
  /***************************************************************************
    函数名称：Next
    功    能：从缓冲区读取一帧。
    输入参数：header：接收帧头的输出指针；payload：待传输的消息内容。
    返 回 值：Ok 表示取出完整帧，NeedMore 表示字节不足，其余状态表示帧错误。
    说    明：校验帧头后再读取载荷，只有完整帧才移动消费位置。
   ***************************************************************************/
  FrameStatus Next(FrameHeader* header, std::vector<std::uint8_t>* payload);
  /***************************************************************************
    函数名称：Reset
    功    能：清除解帧状态。
    输入参数：无。
    返 回 值：无。
    说    明：重置缓冲区、消费位置和错误标记。
   ***************************************************************************/
  void Reset();
  /***************************************************************************
    函数名称：BufferedBytes
    功    能：查询尚未消费的字节数。
    输入参数：无。
    返 回 值：缓冲区总长度减去消费位置。
    说    明：包含未完成帧的字节。
   ***************************************************************************/
  std::size_t BufferedBytes() const;

 private:
  /***************************************************************************
    函数名称：Compact
    功    能：回收已经消费的帧数据。
    输入参数：无。
    返 回 值：无。
    说    明：保留尚未处理的字节并调整消费位置。
   ***************************************************************************/
  void Compact();

  std::vector<std::uint8_t> buffer_;
  std::size_t head_ = 0;
  FrameStatus fatalStatus_ = FrameStatus::Ok;
};

}  // namespace cts::protocol

#endif  // COCOSTHESPIRE_CLASSES_PROTOCOL_CODEC_H_
