/***************************************************************************
  文件名称：BinaryReader.h
  功    能：从小端字节缓冲区有边界地读取协议字段。
  说    明：任何越界、非法布尔值、超长字符串或数组都会使读取器进入失败状态，
            调用方只需在解码结束后检查 Ok()。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_PROTOCOL_BINARY_READER_H_
#define COCOSTHESPIRE_CLASSES_PROTOCOL_BINARY_READER_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cts::protocol
{

inline constexpr std::size_t kMaxStringBytes = 256;
inline constexpr std::size_t kMaxCollectionElements = 65536;
// V9 can carry 16,384 candidates in both the pending choice and its request event.
// At 33 bytes per candidate (9-byte option + 24-byte CardView), the lists alone
// use 1,081,344 bytes. Leave room for the snapshot and event overhead.
inline constexpr std::uint32_t kMaxPayloadBytes = 1088u * 1024u;

class BinaryReader
{
public:
    BinaryReader(const std::uint8_t* data, std::size_t size);

    bool Ok() const;
    std::size_t Remaining() const;
    void Fail();

    std::uint8_t U8();
    std::uint16_t U16();
    std::uint32_t U32();
    std::uint64_t U64();
    std::int32_t I32();
    bool Bool();
    std::string String();
    bool Skip(std::size_t size);
    std::uint32_t CollectionSize();
    std::vector<std::uint8_t> Bytes(std::size_t maxSize);

private:
    bool Require(std::size_t count);

    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t pos_;
    bool ok_;
};

} // namespace cts::protocol

#endif // COCOSTHESPIRE_CLASSES_PROTOCOL_BINARY_READER_H_
