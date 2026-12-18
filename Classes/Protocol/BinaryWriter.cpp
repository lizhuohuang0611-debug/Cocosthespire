#include "Protocol/BinaryWriter.h"

namespace cts::protocol
{

void BinaryWriter::U8(std::uint8_t value)
{
    buffer_.push_back(value);
}

void BinaryWriter::U16(std::uint16_t value)
{
    buffer_.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    buffer_.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
}

void BinaryWriter::U32(std::uint32_t value)
{
    for (int shift = 0; shift < 32; shift += 8)
    {
        buffer_.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
    }
}

void BinaryWriter::U64(std::uint64_t value)
{
    for (int shift = 0; shift < 64; shift += 8)
    {
        buffer_.push_back(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
    }
}

void BinaryWriter::I32(std::int32_t value)
{
    U32(static_cast<std::uint32_t>(value));
}

void BinaryWriter::Bool(bool value)
{
    U8(value ? 1u : 0u);
}

void BinaryWriter::String(const std::string& value)
{
    U32(static_cast<std::uint32_t>(value.size()));
    Raw(reinterpret_cast<const std::uint8_t*>(value.data()), value.size());
}

void BinaryWriter::Raw(const std::uint8_t* data, std::size_t size)
{
    if (size == 0)
    {
        return;
    }
    buffer_.insert(buffer_.end(), data, data + size);
}

const std::vector<std::uint8_t>& BinaryWriter::Data() const
{
    return buffer_;
}

std::vector<std::uint8_t> BinaryWriter::Take()
{
    return std::move(buffer_);
}

} // namespace cts::protocol
