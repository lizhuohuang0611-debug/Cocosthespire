/***************************************************************************
  文件名称：DiscoveryCodec.h
  功    能：局域网 UDP 房间发现报文编码、解码与合法性校验。
  调用关系：RoomDiscoveryHost / RoomDiscoveryClient 收发时调用；
            DiscoveryCodecTests 直接验证往返与非法报文边界。
  说    明：完整 UDP 报文最多 512 字节；Query 仅含公共字段，Reply 追加房间信息。
            不允许尾部未声明字段，字符串必须为合法 UTF-8 且不超过 64 字节。
***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_PROTOCOL_DISCOVERY_CODEC_H_
#define COCOSTHESPIRE_CLASSES_PROTOCOL_DISCOVERY_CODEC_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Protocol/DiscoveryTypes.h"

namespace cts::protocol {

/***************************************************************************
  函数名称：IsValidDiscoveryName
  功    能：校验发现协议展示名称是否合法。
  输入参数：name：UTF-8 字节串，可为空。
  返 回 值：长度不超过 64 字节且为合法 UTF-8 时返回 true。
  说    明：拒绝过长编码、代理区、截断序列与超过 U+10FFFF 的码点。
***************************************************************************/
bool IsValidDiscoveryName(const std::string& name);

/***************************************************************************
  函数名称：EncodeDiscoveryQuery
  功    能：编码一条发现查询报文。
  输入参数：query：查询值对象；out：输出字节向量，失败时清空。
  返 回 值：成功写出精确 15 字节返回 true，否则返回 false。
  说    明：queryId 必须非零；字段按小端序写入，不直接复制结构体内存。
***************************************************************************/
bool EncodeDiscoveryQuery(const DiscoveryQuery& query,
                          std::vector<std::uint8_t>& out);

/***************************************************************************
  函数名称：EncodeDiscoveryReply
  功    能：编码一条发现响应报文。
  输入参数：reply：房间响应值对象；out：输出字节向量，失败时清空。
  返 回 值：字段合法且总长不超过 512 字节返回 true，否则返回 false。
  说    明：名称使用 u16 字节长度前缀加原始 UTF-8 字节，不追加未声明字段。
***************************************************************************/
bool EncodeDiscoveryReply(const DiscoveryReply& reply,
                          std::vector<std::uint8_t>& out);

/***************************************************************************
  函数名称：DecodeDiscoveryPacket
  功    能：解码并校验一条完整 UDP 发现报文。
  输入参数：data/size：报文首地址与长度；out：成功时写入解析结果。
  返 回 值：Ok 表示成功，其余枚举表示具体拒绝原因。
  说    明：校验 magic、版本、类型、长度、字段范围、UTF-8 与尾部多余字节；
            失败时不修改 out，调用方应丢弃该报文。
***************************************************************************/
DiscoveryDecodeStatus DecodeDiscoveryPacket(const std::uint8_t* data,
                                            std::size_t size,
                                            DiscoveryPacket& out);

}  // namespace cts::protocol

#endif  // COCOSTHESPIRE_CLASSES_PROTOCOL_DISCOVERY_CODEC_H_
