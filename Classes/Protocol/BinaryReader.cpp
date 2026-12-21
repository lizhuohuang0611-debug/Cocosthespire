#include "Protocol/BinaryReader.h"

namespace cts::protocol
{

BinaryReader::BinaryReader(const std::uint8_t* data, std::size_t size)
    : data_(data), size_(size), pos_(0), ok_(true)
{
}

bool BinaryReader::Ok() const
{
    return ok_;
}

std::size_t BinaryReader::Remaining() const
{
    return size_ - pos_;
}

void BinaryReader::Fail()
{
    ok_ = false;
}

bool BinaryReader::Require(std::size_t count)
{
    if (!ok_)
    {
        return false;
    }
    if (count > size_ - pos_)
    {
        ok_ = false;
        return false;
    }
    return true;
}

std::uint8_t BinaryReader::U8()
{
    if (!Require(1))
    {
        return 0;
    }
    return data_[pos_++];
}

std::uint16_t BinaryReader::U16()
{
    if (!Require(2))
    {
        return 0;
    }
    std::uint16_t value = static_cast<std::uint16_t>(data_[pos_]) |
                          static_cast<std::uint16_t>(static_cast<std::uint16_t>(data_[pos_ + 1]) << 8);
    pos_ += 2;
    return value;
}

std::uint32_t BinaryReader::U32()
{
    if (!Require(4))
    {
        return 0;
    }
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i)
    {
        value |= static_cast<std::uint32_t>(data_[pos_ + i]) << (8 * i);
    }
    pos_ += 4;
    return value;
}

std::uint64_t BinaryReader::U64()
{
    if (!Require(8))
    {
        return 0;
    }
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i)
    {
        value |= static_cast<std::uint64_t>(data_[pos_ + i]) << (8 * i);
    }
    pos_ += 8;
    return value;
}

std::int32_t BinaryReader::I32()
{
    return static_cast<std::int32_t>(U32());
}

bool BinaryReader::Bool()
{
    const std::uint8_t value = U8();
    if (!ok_)
    {
        return false;
    }
    if (value > 1)
    {
        ok_ = false;
        return false;
    }
    return value == 1;
}

std::string BinaryReader::String()
{
    const std::uint32_t length = U32();
    if (!ok_)
    {
        return std::string();
    }
    if (length > kMaxStringBytes || !Require(length))
    {
        ok_ = false;
        return std::string();
    }
    std::string value(reinterpret_cast<const char*>(data_ + pos_), length);
    pos_ += length;
    return value;
}

bool BinaryReader::Skip(std::size_t size)
{
    if (!Require(size))
    {
        return false;
    }
    pos_ += size;
    return true;
}

std::uint32_t BinaryReader::CollectionSize()
{
    const std::uint32_t count = U32();
    if (!ok_)
    {
        return 0;
    }
    if (count > kMaxCollectionElements)
    {
        ok_ = false;
        return 0;
    }
    return count;
}

std::vector<std::uint8_t> BinaryReader::Bytes(std::size_t maxSize)
{
    const std::uint32_t size = U32();
    if (!ok_ || size > maxSize || !Require(size))
    {
        ok_ = false;
        return {};
    }
    std::vector<std::uint8_t> result(data_ + pos_, data_ + pos_ + size);
    pos_ += size;
    return result;
}

} // namespace cts::protocol
