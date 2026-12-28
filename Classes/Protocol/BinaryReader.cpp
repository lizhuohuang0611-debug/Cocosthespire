/***************************************************************************
  文件名称：BinaryReader.cpp
  功    能：实现按小端格式读取字段并检查剩余字节和集合长度。
  调用关系：OnlineAdventure、Codec、DiscoveryCodec 引用本文件的实现。
  说    明：对应 BinaryReader.h 的接口，文件内辅助逻辑服务于按小端格式读取字段并检查剩余字节和集合长度。
 ***************************************************************************/
#include "Protocol/BinaryReader.h"

namespace cts::protocol {

/***************************************************************************
  函数名称：BinaryReader::BinaryReader
  功    能：初始化 BinaryReader 对象，接收数据、尺寸。
  输入参数：data：输入字节缓冲区的起始地址；size：输入数据的字节数。
  返 回 值：无。
  说    明：由 BinaryReader 提供，使用当前实例的状态。
 ***************************************************************************/
BinaryReader::BinaryReader(const std::uint8_t* data, std::size_t size)
    : data_(data), size_(size), pos_(0), ok_(true) {}

/***************************************************************************
  函数名称：BinaryReader::Ok
  功    能：计算标志中的读取成功。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 ok_。
 ***************************************************************************/
bool BinaryReader::Ok() const { return ok_; }

/***************************************************************************
  函数名称：BinaryReader::Remaining
  功    能：查询尚未读取的字节数。
  输入参数：无。
  返 回 值：剩余字节数。
  说    明：用于校验可变长度字段。
 ***************************************************************************/
std::size_t BinaryReader::Remaining() const { return size_ - pos_; }

/***************************************************************************
  函数名称：BinaryReader::Fail
  功    能：标记解码失败。
  输入参数：无。
  返 回 值：无。
  说    明：后续读取通过 Ok 检查失败状态。
 ***************************************************************************/
void BinaryReader::Fail() { ok_ = false; }

/***************************************************************************
  函数名称：BinaryReader::Require
  功    能：要求。
  输入参数：count：本次处理的数量。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool BinaryReader::Require(std::size_t count) {
  if (!ok_) {
    return false;
  }
  if (count > size_ - pos_) {
    ok_ = false;
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：BinaryReader::U8
  功    能：读取8位无符号整数。
  输入参数：无。
  返 回 值：解码后的整数。
  说    明：按小端顺序读取，读取后通过 Ok 检查状态。
 ***************************************************************************/
std::uint8_t BinaryReader::U8() {
  if (!Require(1)) {
    return 0;
  }
  return data_[pos_++];
}

/***************************************************************************
  函数名称：BinaryReader::U16
  功    能：读取16位无符号整数。
  输入参数：无。
  返 回 值：解码后的整数。
  说    明：按小端顺序读取，读取后通过 Ok 检查状态。
 ***************************************************************************/
std::uint16_t BinaryReader::U16() {
  if (!Require(2)) {
    return 0;
  }
  std::uint16_t value = static_cast<std::uint16_t>(data_[pos_]) |
                        static_cast<std::uint16_t>(
                            static_cast<std::uint16_t>(data_[pos_ + 1]) << 8);
  pos_ += 2;
  return value;
}

/***************************************************************************
  函数名称：BinaryReader::U32
  功    能：读取32位无符号整数。
  输入参数：无。
  返 回 值：解码后的整数。
  说    明：按小端顺序读取，读取后通过 Ok 检查状态。
 ***************************************************************************/
std::uint32_t BinaryReader::U32() {
  if (!Require(4)) {
    return 0;
  }
  std::uint32_t value = 0;
  for (int i = 0; i < 4; ++i) {
    value |= static_cast<std::uint32_t>(data_[pos_ + i]) << (8 * i);
  }
  pos_ += 4;
  return value;
}

/***************************************************************************
  函数名称：BinaryReader::U64
  功    能：读取64位无符号整数。
  输入参数：无。
  返 回 值：解码后的整数。
  说    明：按小端顺序读取，读取后通过 Ok 检查状态。
 ***************************************************************************/
std::uint64_t BinaryReader::U64() {
  if (!Require(8)) {
    return 0;
  }
  std::uint64_t value = 0;
  for (int i = 0; i < 8; ++i) {
    value |= static_cast<std::uint64_t>(data_[pos_ + i]) << (8 * i);
  }
  pos_ += 8;
  return value;
}

/***************************************************************************
  函数名称：BinaryReader::I32
  功    能：读取32位有符号整数。
  输入参数：无。
  返 回 值：解码后的整数。
  说    明：按小端顺序读取，读取后通过 Ok 检查状态。
 ***************************************************************************/
std::int32_t BinaryReader::I32() { return static_cast<std::int32_t>(U32()); }

/***************************************************************************
  函数名称：BinaryReader::Bool
  功    能：读取单字节布尔标记。
  输入参数：无。
  返 回 值：解码后的布尔值。
  说    明：仅接受协议允许的布尔编码，错误时置失败标记。
 ***************************************************************************/
bool BinaryReader::Bool() {
  const std::uint8_t value = U8();
  if (!ok_) {
    return false;
  }
  if (value > 1) {
    ok_ = false;
    return false;
  }
  return value == 1;
}

/***************************************************************************
  函数名称：BinaryReader::String
  功    能：读取带长度前缀的字符串。
  输入参数：无。
  返 回 值：解码后的字符串。
  说    明：检查长度上限和剩余字节，调用方通过 Ok 区分空串和错误。
 ***************************************************************************/
std::string BinaryReader::String() {
  const std::uint32_t length = U32();
  if (!ok_) {
    return std::string();
  }
  if (length > kMaxStringBytes || !Require(length)) {
    ok_ = false;
    return std::string();
  }
  std::string value(reinterpret_cast<const char*>(data_ + pos_), length);
  pos_ += length;
  return value;
}

/***************************************************************************
  函数名称：BinaryReader::Skip
  功    能：跳过。
  输入参数：size：输入数据的字节数。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Require。
 ***************************************************************************/
bool BinaryReader::Skip(std::size_t size) {
  if (!Require(size)) {
    return false;
  }
  pos_ += size;
  return true;
}

/***************************************************************************
  函数名称：BinaryReader::CollectionSize
  功    能：计算32 位无符号整数中的集合尺寸。
  输入参数：无。
  返 回 值：集合尺寸。
  说    明：处理过程中调用 U32。
 ***************************************************************************/
std::uint32_t BinaryReader::CollectionSize() {
  const std::uint32_t count = U32();
  if (!ok_) {
    return 0;
  }
  if (count > kMaxCollectionElements) {
    ok_ = false;
    return 0;
  }
  return count;
}

/***************************************************************************
  函数名称：BinaryReader::Bytes
  功    能：读取带长度前缀的字节序列。
  输入参数：maxSize：允许的最大字节数。
  返 回 值：已读取的字节列表。
  说    明：检查指定的最大长度并通过读取器状态报告错误。
 ***************************************************************************/
std::vector<std::uint8_t> BinaryReader::Bytes(std::size_t maxSize) {
  const std::uint32_t size = U32();
  if (!ok_ || size > maxSize || !Require(size)) {
    ok_ = false;
    return {};
  }
  std::vector<std::uint8_t> result(data_ + pos_, data_ + pos_ + size);
  pos_ += size;
  return result;
}

}  // namespace cts::protocol
