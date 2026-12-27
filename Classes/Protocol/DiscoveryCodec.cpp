#include "Protocol/DiscoveryCodec.h"

#include <cstring>

#include "Protocol/BinaryReader.h"
#include "Protocol/BinaryWriter.h"

namespace cts::protocol
{

namespace
{

bool IsContinuation(std::uint8_t byte)
{
    return (byte & 0xC0u) == 0x80u;
}

bool ValidateUtf8(const std::string& text)
{
    std::size_t index = 0;
    const std::size_t size = text.size();
    while (index < size)
    {
        const std::uint8_t lead = static_cast<std::uint8_t>(text[index]);
        if (lead <= 0x7Fu)
        {
            ++index;
            continue;
        }
        if (lead >= 0xC2u && lead <= 0xDFu)
        {
            if (index + 1 >= size || !IsContinuation(static_cast<std::uint8_t>(text[index + 1])))
            {
                return false;
            }
            index += 2;
            continue;
        }
        if (lead >= 0xE0u && lead <= 0xEFu)
        {
            if (index + 2 >= size)
            {
                return false;
            }
            const std::uint8_t second = static_cast<std::uint8_t>(text[index + 1]);
            const std::uint8_t third = static_cast<std::uint8_t>(text[index + 2]);
            if (!IsContinuation(second) || !IsContinuation(third))
            {
                return false;
            }
            if (lead == 0xE0u && second < 0xA0u)
            {
                return false;
            }
            if (lead == 0xEDu && second > 0x9Fu)
            {
                return false;
            }
            index += 3;
            continue;
        }
        if (lead >= 0xF0u && lead <= 0xF4u)
        {
            if (index + 3 >= size)
            {
                return false;
            }
            const std::uint8_t second = static_cast<std::uint8_t>(text[index + 1]);
            const std::uint8_t third = static_cast<std::uint8_t>(text[index + 2]);
            const std::uint8_t fourth = static_cast<std::uint8_t>(text[index + 3]);
            if (!IsContinuation(second) || !IsContinuation(third) || !IsContinuation(fourth))
            {
                return false;
            }
            if (lead == 0xF0u && second < 0x90u)
            {
                return false;
            }
            if (lead == 0xF4u && second > 0x8Fu)
            {
                return false;
            }
            index += 4;
            continue;
        }
        return false;
    }
    return true;
}

bool ValidReplyFields(const DiscoveryReply& reply)
{
    if (reply.queryId == 0)
    {
        return false;
    }
    if (reply.tcpPort == 0)
    {
        return false;
    }
    if (reply.playerCount < 1 || reply.playerCount > kDiscoveryMaxPlayers)
    {
        return false;
    }
    if (reply.maxPlayers != kDiscoveryMaxPlayers)
    {
        return false;
    }
    if (static_cast<std::uint8_t>(reply.roomPhase) > static_cast<std::uint8_t>(DiscoveryRoomPhase::InBattle))
    {
        return false;
    }
    if (!IsValidDiscoveryName(reply.roomName) || !IsValidDiscoveryName(reply.hostName))
    {
        return false;
    }
    if (reply.resumable && reply.runId == 0)
    {
        return false;
    }
    return true;
}

void AppendCommon(BinaryWriter& writer, DiscoveryMessageType type, std::uint64_t queryId)
{
    writer.Raw(kDiscoveryMagic.data(), kDiscoveryMagic.size());
    writer.U16(kDiscoveryVersion);
    writer.U8(static_cast<std::uint8_t>(type));
    writer.U64(queryId);
}

} // namespace

bool IsValidDiscoveryName(const std::string& name)
{
    return name.size() <= kDiscoveryMaxNameBytes && ValidateUtf8(name);
}

bool EncodeDiscoveryQuery(const DiscoveryQuery& query, std::vector<std::uint8_t>& out)
{
    out.clear();
    if (query.queryId == 0)
    {
        return false;
    }
    BinaryWriter writer;
    AppendCommon(writer, DiscoveryMessageType::Query, query.queryId);
    out = writer.Take();
    return out.size() == kDiscoveryQueryBytes && out.size() <= kDiscoveryMaxPacketBytes;
}

bool EncodeDiscoveryReply(const DiscoveryReply& reply, std::vector<std::uint8_t>& out)
{
    out.clear();
    if (!ValidReplyFields(reply))
    {
        return false;
    }
    BinaryWriter writer;
    AppendCommon(writer, DiscoveryMessageType::Reply, reply.queryId);
    writer.U64(reply.roomId);
    writer.U16(reply.tcpPort);
    writer.U8(reply.playerCount);
    writer.U8(reply.maxPlayers);
    writer.U8(static_cast<std::uint8_t>(reply.roomPhase));
    writer.U16(static_cast<std::uint16_t>(reply.roomName.size()));
    writer.Raw(reinterpret_cast<const std::uint8_t*>(reply.roomName.data()), reply.roomName.size());
    writer.U16(static_cast<std::uint16_t>(reply.hostName.size()));
    writer.Raw(reinterpret_cast<const std::uint8_t*>(reply.hostName.data()), reply.hostName.size());
    writer.Bool(reply.resumable);
    writer.U64(reply.runId);
    if (writer.Data().size() > kDiscoveryMaxPacketBytes)
    {
        return false;
    }
    out = writer.Take();
    return true;
}

DiscoveryDecodeStatus DecodeDiscoveryPacket(const std::uint8_t* data, std::size_t size,
                                            DiscoveryPacket& out)
{
    if (data == nullptr || size < kDiscoveryQueryBytes)
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    if (size > kDiscoveryMaxPacketBytes)
    {
        return DiscoveryDecodeStatus::TooLong;
    }
    if (std::memcmp(data, kDiscoveryMagic.data(), kDiscoveryMagic.size()) != 0)
    {
        return DiscoveryDecodeStatus::InvalidMagic;
    }

    BinaryReader reader(data + kDiscoveryMagic.size(), size - kDiscoveryMagic.size());
    const std::uint16_t version = reader.U16();
    if (!reader.Ok())
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    if (version != kDiscoveryVersion)
    {
        return DiscoveryDecodeStatus::UnsupportedVersion;
    }
    const std::uint8_t rawType = reader.U8();
    if (!reader.Ok())
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    if (rawType != static_cast<std::uint8_t>(DiscoveryMessageType::Query) &&
        rawType != static_cast<std::uint8_t>(DiscoveryMessageType::Reply))
    {
        return DiscoveryDecodeStatus::InvalidType;
    }
    const DiscoveryMessageType type = static_cast<DiscoveryMessageType>(rawType);
    const std::uint64_t queryId = reader.U64();
    if (!reader.Ok())
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    if (queryId == 0)
    {
        return DiscoveryDecodeStatus::InvalidField;
    }

    DiscoveryPacket packet;
    packet.type = type;
    packet.query.queryId = queryId;
    if (type == DiscoveryMessageType::Query)
    {
        if (reader.Remaining() != 0)
        {
            return DiscoveryDecodeStatus::InvalidLength;
        }
        out = packet;
        return DiscoveryDecodeStatus::Ok;
    }

    if (reader.Remaining() < kDiscoveryReplyFixedBytes - kDiscoveryQueryBytes)
    {
        return DiscoveryDecodeStatus::TooShort;
    }

    DiscoveryReply reply;
    reply.queryId = queryId;
    reply.roomId = reader.U64();
    reply.tcpPort = reader.U16();
    reply.playerCount = reader.U8();
    reply.maxPlayers = reader.U8();
    const std::uint8_t rawPhase = reader.U8();
    if (!reader.Ok())
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    if (rawPhase > static_cast<std::uint8_t>(DiscoveryRoomPhase::InBattle))
    {
        return DiscoveryDecodeStatus::InvalidField;
    }
    reply.roomPhase = static_cast<DiscoveryRoomPhase>(rawPhase);

    if (reader.Remaining() < 4)
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    std::uint16_t roomNameLength = reader.U16();
    if (!reader.Ok())
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    if (roomNameLength > kDiscoveryMaxNameBytes)
    {
        return DiscoveryDecodeStatus::InvalidLength;
    }
    if (reader.Remaining() < roomNameLength)
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    const std::size_t roomNameOffset = size - reader.Remaining();
    reply.roomName.assign(reinterpret_cast<const char*>(data + roomNameOffset), roomNameLength);
    if (!reader.Skip(roomNameLength) || reader.Remaining() < 2)
    {
        return DiscoveryDecodeStatus::TooShort;
    }

    const std::uint16_t hostNameLength = reader.U16();
    if (!reader.Ok())
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    if (hostNameLength > kDiscoveryMaxNameBytes)
    {
        return DiscoveryDecodeStatus::InvalidLength;
    }
    if (reader.Remaining() < hostNameLength)
    {
        return DiscoveryDecodeStatus::TooShort;
    }
    const std::size_t hostNameOffset = size - reader.Remaining();
    reply.hostName.assign(reinterpret_cast<const char*>(data + hostNameOffset), hostNameLength);
    if (!reader.Skip(hostNameLength) || reader.Remaining() < 9)
    {
        return reader.Remaining() < 9 ? DiscoveryDecodeStatus::TooShort
                                      : DiscoveryDecodeStatus::InvalidLength;
    }
    reply.resumable = reader.Bool();
    reply.runId = reader.U64();
    if (!reader.Ok())
    {
        return DiscoveryDecodeStatus::InvalidField;
    }
    if (reader.Remaining() != 0)
    {
        return DiscoveryDecodeStatus::InvalidLength;
    }
    if (reply.resumable && reply.runId == 0)
    {
        return DiscoveryDecodeStatus::InvalidField;
    }
    if (!IsValidDiscoveryName(reply.roomName) || !IsValidDiscoveryName(reply.hostName))
    {
        return DiscoveryDecodeStatus::InvalidUtf8;
    }

    // 数值字段与 UTF-8 校验完成后才检查结构性范围，避免把截断误判为非法字段。
    if (reply.tcpPort == 0)
    {
        return DiscoveryDecodeStatus::InvalidField;
    }
    if (reply.playerCount < 1 || reply.playerCount > kDiscoveryMaxPlayers)
    {
        return DiscoveryDecodeStatus::InvalidField;
    }
    if (reply.maxPlayers != kDiscoveryMaxPlayers)
    {
        return DiscoveryDecodeStatus::InvalidField;
    }

    packet.reply = reply;
    out = packet;
    return DiscoveryDecodeStatus::Ok;
}

} // namespace cts::protocol
