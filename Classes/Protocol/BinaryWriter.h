/***************************************************************************
  文件名称：BinaryWriter.h
  功    能：按小端序写入固定宽度整数、布尔值、字符串和字节串。
  说    明：所有协议负载由本写入器生成，避免平台字节序差异。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_PROTOCOL_BINARY_WRITER_H_
#define COCOSTHESPIRE_CLASSES_PROTOCOL_BINARY_WRITER_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cts::protocol
{

class BinaryWriter
{
public:
    void U8(std::uint8_t value);
    void U16(std::uint16_t value);
    void U32(std::uint32_t value);
    void U64(std::uint64_t value);
    void I32(std::int32_t value);
    void Bool(bool value);
    void String(const std::string& value);
    void Raw(const std::uint8_t* data, std::size_t size);

    const std::vector<std::uint8_t>& Data() const;
    std::vector<std::uint8_t> Take();

private:
    std::vector<std::uint8_t> buffer_;
};

} // namespace cts::protocol

#endif // COCOSTHESPIRE_CLASSES_PROTOCOL_BINARY_WRITER_H_
