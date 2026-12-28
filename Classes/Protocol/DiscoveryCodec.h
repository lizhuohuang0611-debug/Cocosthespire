/***************************************************************************
  文件名称：DiscoveryCodec.h
  功    能：声明用于编解码 UDP 房间查询和响应数据报的接口和数据类型。
  调用关系：RoomDiscoveryHost/RoomDiscoveryClient收发时调用；
            DiscoveryCodecTests直接验证往返与非法报文边界。
  说    明：完整UDP报文最多512字节；Query仅含公共字段，Reply追加房间信息。不允许尾部未声明字段，
            字符串必须为合法UTF-8且不超过64字节。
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
  输入参数：name：UTF-8字节串，可为空。
  返 回 值：长度不超过64字节且为合法UTF-8时返回true。
  说    明：拒绝过长编码、代理区、截断序列与超过U+10FFFF的码点。
 ***************************************************************************/
bool IsValidDiscoveryName(const std::string& name);

/***************************************************************************
  函数名称：EncodeDiscoveryQuery
  功    能：编码一条发现查询报文。
  输入参数：query：查询值对象；out：输出字节向量，失败时清空。
  返 回 值：成功写出精确15字节返回true，否则返回false。
  说    明：queryId必须非零；字段按小端序写入，不直接复制结构体内存。
 ***************************************************************************/
bool EncodeDiscoveryQuery(const DiscoveryQuery& query,
                          std::vector<std::uint8_t>& out);

/***************************************************************************
  函数名称：EncodeDiscoveryReply
  功    能：编码一条发现响应报文。
  输入参数：reply：房间响应值对象；out：输出字节向量，失败时清空。
  返 回 值：字段合法且总长不超过512字节返回true，否则返回false。
  说    明：名称使用u16字节长度前缀加原始UTF-8字节，不追加未声明字段。
 ***************************************************************************/
bool EncodeDiscoveryReply(const DiscoveryReply& reply,
                          std::vector<std::uint8_t>& out);

/***************************************************************************
  函数名称：DecodeDiscoveryPacket
  功    能：解码并校验一条完整UDP发现报文。
  输入参数：data：输入字节缓冲区的起始地址；size：输入数据的字节数；out：成功时写入解析结果。
  返 回 值：Ok表示成功，其余枚举表示具体拒绝原因。
  说    明：校验magic、版本、类型、长度、字段范围、UTF-8与尾部多余字节；失败时不修改out，调用方应丢弃该报文。
 ***************************************************************************/
DiscoveryDecodeStatus DecodeDiscoveryPacket(const std::uint8_t* data,
                                            std::size_t size,
                                            DiscoveryPacket& out);

}  // namespace cts::protocol

#endif  // COCOSTHESPIRE_CLASSES_PROTOCOL_DISCOVERY_CODEC_H_
