#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "Protocol/DiscoveryCodec.h"
#include "Protocol/DiscoveryTypes.h"
#include "TestSupport.h"

namespace cts::test
{

namespace
{

using namespace cts::protocol;

void AppendU16(std::vector<std::uint8_t>& bytes, std::uint16_t value)
{
    bytes.push_back(static_cast<std::uint8_t>(value & 0xFFu));
    bytes.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
}

void AppendU64(std::vector<std::uint8_t>& bytes, std::uint64_t value)
{
    for (int i = 0; i < 8; ++i)
    {
        bytes.push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
    }
}

void AppendText(std::vector<std::uint8_t>& bytes, const std::string& text)
{
    bytes.insert(bytes.end(), text.begin(), text.end());
}

std::vector<std::uint8_t> QueryBytes(std::uint64_t queryId)
{
    std::vector<std::uint8_t> bytes;
    AppendText(bytes, "CTSD");
    AppendU16(bytes, kDiscoveryVersion);
    bytes.push_back(static_cast<std::uint8_t>(DiscoveryMessageType::Query));
    AppendU64(bytes, queryId);
    return bytes;
}

std::vector<std::uint8_t> ReplyBytes(std::uint64_t queryId, std::uint64_t roomId,
                                     std::uint16_t tcpPort, std::uint8_t playerCount,
                                     std::uint8_t maxPlayers, std::uint8_t phase,
                                     const std::string& roomName, const std::string& hostName)
{
    std::vector<std::uint8_t> bytes;
    AppendText(bytes, "CTSD");
    AppendU16(bytes, kDiscoveryVersion);
    bytes.push_back(static_cast<std::uint8_t>(DiscoveryMessageType::Reply));
    AppendU64(bytes, queryId);
    AppendU64(bytes, roomId);
    AppendU16(bytes, tcpPort);
    bytes.push_back(playerCount);
    bytes.push_back(maxPlayers);
    bytes.push_back(phase);
    AppendU16(bytes, static_cast<std::uint16_t>(roomName.size()));
    AppendText(bytes, roomName);
    AppendU16(bytes, static_cast<std::uint16_t>(hostName.size()));
    AppendText(bytes, hostName);
    bytes.push_back(0);
    AppendU64(bytes, 0);
    return bytes;
}

DiscoveryDecodeStatus Decode(const std::vector<std::uint8_t>& bytes, DiscoveryPacket& out)
{
    return DecodeDiscoveryPacket(bytes.empty() ? nullptr : bytes.data(), bytes.size(), out);
}

DiscoveryReply ValidReply()
{
    DiscoveryReply reply;
    reply.queryId = 0x0102030405060708ULL;
    reply.roomId = 0x1112131415161718ULL;
    reply.tcpPort = 37021;
    reply.playerCount = 1;
    reply.maxPlayers = kDiscoveryMaxPlayers;
    reply.roomPhase = DiscoveryRoomPhase::Lobby;
    reply.roomName = "Test Room";
    reply.hostName = "HostPlayer";
    return reply;
}

bool TestQueryLayoutAndRoundTrip()
{
    bool ok = true;
    DiscoveryQuery query;
    query.queryId = 0x0102030405060708ULL;
    std::vector<std::uint8_t> bytes;
    ok = ok && Check(EncodeDiscoveryQuery(query, bytes), "query encode succeeds");
    ok = ok && Check(bytes.size() == kDiscoveryQueryBytes && bytes.size() == 15,
                     "query is exact 15 bytes");
    const std::vector<std::uint8_t> expected = {0x43, 0x54, 0x53, 0x44, 0x02, 0x00, 0x01,
                                                0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02,
                                                0x01};
    ok = ok && Check(bytes == expected, "query bytes are little-endian CTSD v2");

    DiscoveryPacket packet;
    ok = ok && Check(DecodeDiscoveryPacket(bytes.data(), bytes.size(), packet) ==
                         DiscoveryDecodeStatus::Ok,
                     "query decode ok");
    ok = ok && Check(packet.type == DiscoveryMessageType::Query &&
                         packet.query.queryId == query.queryId,
                     "query round-trip keeps type and queryId");
    return ok;
}

bool TestReplyLayoutAndRoundTrip()
{
    bool ok = true;
    DiscoveryReply reply = ValidReply();
    reply.roomName = "R";
    reply.hostName = "H";
    std::vector<std::uint8_t> bytes;
    ok = ok && Check(EncodeDiscoveryReply(reply, bytes), "reply encode succeeds");
    ok = ok && Check(bytes.size() == kDiscoveryReplyFixedBytes + 6 && bytes.size() == 43,
                     "reply with 1-byte names is 43 bytes");
    const std::uint8_t prefix[] = {'C', 'T', 'S', 'D', 0x02, 0x00, 0x02};
    ok = ok && Check(std::equal(prefix, prefix + sizeof(prefix), bytes.begin()),
                     "reply header uses CTSD v2 type 2");
    ok = ok && Check(bytes[7] == 0x08 && bytes[14] == 0x01, "reply queryId is little-endian");
    ok = ok && Check(bytes[15] == 0x18 && bytes[22] == 0x11, "reply roomId is little-endian");
    ok = ok && Check(bytes[23] == static_cast<std::uint8_t>(37021u & 0xFFu) &&
                         bytes[24] == static_cast<std::uint8_t>(37021u >> 8) &&
                         bytes[25] == 1 && bytes[26] == 4 && bytes[27] == 0,
                     "reply fixed fields laid out as specified");
    ok = ok && Check(bytes[28] == 1 && bytes[29] == 0 && bytes[30] == 'R' &&
                         bytes[31] == 1 && bytes[32] == 0 && bytes[33] == 'H',
                     "reply names use u16 byte length prefixes");

    DiscoveryPacket packet;
    ok = ok && Check(DecodeDiscoveryPacket(bytes.data(), bytes.size(), packet) ==
                         DiscoveryDecodeStatus::Ok,
                     "reply decode ok");
    ok = ok && Check(packet.type == DiscoveryMessageType::Reply &&
                         packet.reply.queryId == reply.queryId &&
                         packet.reply.roomId == reply.roomId &&
                         packet.reply.tcpPort == reply.tcpPort &&
                         packet.reply.playerCount == reply.playerCount &&
                         packet.reply.maxPlayers == reply.maxPlayers &&
                         packet.reply.roomPhase == reply.roomPhase &&
                         packet.reply.roomName == reply.roomName &&
                         packet.reply.hostName == reply.hostName,
                     "reply round-trip preserves every field");

    ok = ok && Check(EncodeDiscoveryReply(ValidReply(), bytes), "reply with names encodes");
    DiscoveryPacket withNames;
    ok = ok && Check(DecodeDiscoveryPacket(bytes.data(), bytes.size(), withNames) ==
                         DiscoveryDecodeStatus::Ok,
                     "reply with longer names decodes");
    ok = ok && Check(withNames.reply.tcpPort == 37021 && withNames.reply.roomPhase ==
                         DiscoveryRoomPhase::Lobby,
                     "reply values survive longer names");
    return ok;
}

bool TestUtf8AndNameLimits()
{
    bool ok = true;
    const std::string chinese =
        "\xE6\xAC\xA3\xE6\xA1\x90\xE7\x9A\x84\xE6\x88\xBF\xE9\x97\xB4";
    const std::string emoji = "\xF0\x9F\x98\x80";
    ok = ok && Check(IsValidDiscoveryName(""), "empty name valid");
    ok = ok && Check(IsValidDiscoveryName(std::string(64, 'a')), "64 ASCII bytes valid");
    ok = ok && Check(!IsValidDiscoveryName(std::string(65, 'a')), "65 ASCII bytes invalid");
    ok = ok && Check(IsValidDiscoveryName(chinese), "Chinese UTF-8 valid");
    ok = ok && Check(IsValidDiscoveryName(emoji), "4-byte emoji UTF-8 valid");
    ok = ok && Check(!IsValidDiscoveryName("\xFF"), "0xFF invalid UTF-8");
    ok = ok && Check(!IsValidDiscoveryName("\xC0\xAF"), "overlong 2-byte invalid UTF-8");
    ok = ok && Check(!IsValidDiscoveryName("\xE0\x80\xAF"), "overlong 3-byte invalid UTF-8");
    ok = ok && Check(!IsValidDiscoveryName("\xE6\xAC"), "truncated 3-byte invalid UTF-8");
    ok = ok && Check(!IsValidDiscoveryName("\xED\xA0\x80"), "UTF-16 surrogate invalid");
    ok = ok && Check(!IsValidDiscoveryName("\xF4\x90\x80\x80"), "above U+10FFFF invalid");
    ok = ok && Check(!IsValidDiscoveryName(std::string("\xE6\xAC\xA3", 2) + "a"),
                     "truncated multi-byte followed by ASCII invalid");

    DiscoveryReply reply = ValidReply();
    reply.roomName = chinese;
    reply.hostName = emoji;
    std::vector<std::uint8_t> bytes;
    ok = ok && Check(EncodeDiscoveryReply(reply, bytes), "UTF-8 names encode");
    DiscoveryPacket packet;
    ok = ok && Check(Decode(bytes, packet) ==
                         DiscoveryDecodeStatus::Ok &&
                         packet.reply.roomName == chinese && packet.reply.hostName == emoji,
                     "UTF-8 names round-trip unchanged");

    reply.roomName = std::string(64, 'r');
    reply.hostName = std::string(64, 'h');
    ok = ok && Check(EncodeDiscoveryReply(reply, bytes) && bytes.size() <= kDiscoveryMaxPacketBytes,
                     "max-length reply encodes within 512 bytes");
    ok = ok && Check(DecodeDiscoveryPacket(bytes.data(), bytes.size(), packet) ==
                         DiscoveryDecodeStatus::Ok &&
                         packet.reply.roomName.size() == 64 &&
                         packet.reply.hostName.size() == 64,
                     "max-length names round-trip");

    reply.roomName = std::string(65, 'r');
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "65-byte roomName encode rejected");
    reply.roomName = "ok";
    reply.hostName = std::string(65, 'h');
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "65-byte hostName encode rejected");
    reply = ValidReply();
    reply.roomName = "\xFF";
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "invalid UTF-8 roomName encode rejected");
    reply = ValidReply();
    reply.hostName = "\xC0\xAF";
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "invalid UTF-8 hostName encode rejected");
    return ok;
}

bool TestEncodeFieldValidation()
{
    bool ok = true;
    std::vector<std::uint8_t> bytes;
    DiscoveryQuery query;
    query.queryId = 0;
    ok = ok && Check(!EncodeDiscoveryQuery(query, bytes) && bytes.empty(),
                     "zero queryId query encode rejected");

    DiscoveryReply reply = ValidReply();
    reply.queryId = 0;
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "zero queryId reply encode rejected");
    reply = ValidReply();
    reply.tcpPort = 0;
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "zero tcpPort reply encode rejected");
    reply = ValidReply();
    reply.playerCount = 0;
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "zero playerCount encode rejected");
    reply = ValidReply();
    reply.playerCount = 5;
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "playerCount 5 encode rejected");
    reply = ValidReply();
    reply.maxPlayers = 1;
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "maxPlayers 1 encode rejected");
    reply = ValidReply();
    reply.maxPlayers = 5;
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "maxPlayers 5 encode rejected");
    reply = ValidReply();
    reply.roomPhase = static_cast<DiscoveryRoomPhase>(3);
    ok = ok && Check(!EncodeDiscoveryReply(reply, bytes), "phase 3 encode rejected");
    reply = ValidReply();
    reply.playerCount = 4;
    reply.roomPhase = DiscoveryRoomPhase::InBattle;
    ok = ok && Check(EncodeDiscoveryReply(reply, bytes) && !bytes.empty(),
                     "playerCount 4 InBattle encodes");
    return ok;
}

bool TestDecodeStructuralErrors()
{
    bool ok = true;
    DiscoveryPacket packet;
    ok = ok && Check(DecodeDiscoveryPacket(nullptr, 15, packet) ==
                         DiscoveryDecodeStatus::TooShort,
                     "null buffer rejected as TooShort");
    std::vector<std::uint8_t> bytes;
    ok = ok && Check(Decode(bytes, packet) == DiscoveryDecodeStatus::TooShort,
                     "empty packet TooShort");
    bytes = QueryBytes(9);
    bytes.pop_back();
    ok = ok && Check(Decode(bytes, packet) == DiscoveryDecodeStatus::TooShort,
                     "14-byte query TooShort");
    bytes = QueryBytes(9);
    bytes[0] = 'X';
    ok = ok && Check(Decode(bytes, packet) == DiscoveryDecodeStatus::InvalidMagic,
                     "wrong magic InvalidMagic");
    bytes = QueryBytes(9);
    bytes[4] = 3;
    ok = ok && Check(Decode(bytes, packet) == DiscoveryDecodeStatus::UnsupportedVersion,
                     "version 3 UnsupportedVersion");
    bytes = QueryBytes(9);
    bytes[6] = 3;
    ok = ok && Check(Decode(bytes, packet) == DiscoveryDecodeStatus::InvalidType,
                     "type 3 InvalidType");
    bytes = QueryBytes(9);
    bytes[6] = 0;
    ok = ok && Check(Decode(bytes, packet) == DiscoveryDecodeStatus::InvalidType,
                     "type 0 InvalidType");
    bytes = QueryBytes(0);
    ok = ok && Check(Decode(bytes, packet) == DiscoveryDecodeStatus::InvalidField,
                     "zero queryId InvalidField");
    bytes = QueryBytes(9);
    bytes.push_back(0);
    ok = ok && Check(Decode(bytes, packet) == DiscoveryDecodeStatus::InvalidLength,
                     "query with trailing byte InvalidLength");

    bytes = ReplyBytes(9, 4, 37020, 1, 2, 0, "R", "H");
    std::vector<std::uint8_t> trimmed = bytes;
    trimmed.pop_back();
    ok = ok && Check(Decode(trimmed, packet) == DiscoveryDecodeStatus::TooShort,
                     "truncated hostName TooShort");
    trimmed = bytes;
    trimmed.resize(27);
    ok = ok && Check(Decode(trimmed, packet) == DiscoveryDecodeStatus::TooShort,
                     "truncated reply fixed fields TooShort");
    trimmed = ReplyBytes(9, 4, 37020, 1, 2, 0, "R", "H");
    trimmed.resize(31);
    ok = ok && Check(Decode(trimmed, packet) == DiscoveryDecodeStatus::TooShort,
                     "missing hostName length prefix TooShort");
    trimmed = ReplyBytes(9, 4, 37020, 1, 2, 0, "R", "H");
    trimmed.push_back(0);
    ok = ok && Check(Decode(trimmed, packet) == DiscoveryDecodeStatus::InvalidLength,
                     "reply with trailing byte InvalidLength");

    bytes = ReplyBytes(9, 4, 37020, 1, 2, 0, "R", "H");
    bytes.resize(kDiscoveryMaxPacketBytes + 1, 0);
    ok = ok && Check(DecodeDiscoveryPacket(bytes.data(), bytes.size(), packet) ==
                         DiscoveryDecodeStatus::TooLong,
                     "513-byte packet TooLong");

    bytes = ReplyBytes(9, 4, 37020, 1, 2, 0, "R", "H");
    std::vector<std::uint8_t> declared = bytes;
    declared[28] = 5;
    declared[29] = 0;
    ok = ok && Check(Decode(declared, packet) == DiscoveryDecodeStatus::TooShort,
                     "roomName length exceeding remaining bytes TooShort");
    declared = bytes;
    declared[28] = 65;
    declared[29] = 0;
    ok = ok && Check(Decode(declared, packet) == DiscoveryDecodeStatus::InvalidLength,
                     "roomName length 65 InvalidLength");

    std::vector<std::uint8_t> longName = ReplyBytes(9, 4, 37020, 1, 2, 0, std::string(64, 'r'), "H");
    longName[28] = 65;
    longName[29] = 0;
    ok = ok && Check(Decode(longName, packet) == DiscoveryDecodeStatus::InvalidLength,
                     "declared 65-byte roomName InvalidLength");
    longName = ReplyBytes(9, 4, 37020, 1, 2, 0, "R", std::string(64, 'h'));
    const std::size_t hostLengthOffset = 28 + 2 + 1;
    longName[hostLengthOffset] = 65;
    longName[hostLengthOffset + 1] = 0;
    ok = ok && Check(Decode(longName, packet) == DiscoveryDecodeStatus::InvalidLength,
                     "declared 65-byte hostName InvalidLength");
    return ok;
}

bool TestDecodeFieldAndUtf8Errors()
{
    bool ok = true;
    DiscoveryPacket packet;
    ok = ok && Check(Decode(ReplyBytes(0, 4, 37020, 1, 2, 0, "R", "H"), packet) ==
                         DiscoveryDecodeStatus::InvalidField,
                     "reply queryId 0 InvalidField");
    ok = ok && Check(Decode(ReplyBytes(9, 4, 0, 1, 2, 0, "R", "H"), packet) ==
                         DiscoveryDecodeStatus::InvalidField,
                     "reply tcpPort 0 InvalidField");
    ok = ok && Check(Decode(ReplyBytes(9, 4, 37020, 0, 2, 0, "R", "H"), packet) ==
                         DiscoveryDecodeStatus::InvalidField,
                     "reply playerCount 0 InvalidField");
    ok = ok && Check(Decode(ReplyBytes(9, 4, 37020, 5, 4, 0, "R", "H"), packet) ==
                         DiscoveryDecodeStatus::InvalidField,
                     "reply playerCount 5 InvalidField");
    ok = ok && Check(Decode(ReplyBytes(9, 4, 37020, 1, 1, 0, "R", "H"), packet) ==
                         DiscoveryDecodeStatus::InvalidField,
                     "reply maxPlayers 1 InvalidField");
    ok = ok && Check(Decode(ReplyBytes(9, 4, 37020, 1, 5, 0, "R", "H"), packet) ==
                         DiscoveryDecodeStatus::InvalidField,
                     "reply maxPlayers 3 InvalidField");
    ok = ok && Check(Decode(ReplyBytes(9, 4, 37020, 1, 2, 3, "R", "H"), packet) ==
                         DiscoveryDecodeStatus::InvalidField,
                     "reply phase 3 InvalidField");
    ok = ok && Check(Decode(ReplyBytes(9, 4, 37020, 1, 2, 0, "\xFF", "H"), packet) ==
                         DiscoveryDecodeStatus::InvalidUtf8,
                     "invalid UTF-8 roomName InvalidUtf8");
    ok = ok && Check(Decode(ReplyBytes(9, 4, 37020, 1, 2, 0, "R", "\xE6\xAC"), packet) ==
                         DiscoveryDecodeStatus::InvalidUtf8,
                     "truncated UTF-8 hostName InvalidUtf8");
    ok = ok && Check(Decode(ReplyBytes(9, 4, 37020, 4, 4, 2, "", ""), packet) ==
                         DiscoveryDecodeStatus::Ok &&
                         packet.reply.playerCount == 4 &&
                         packet.reply.roomPhase == DiscoveryRoomPhase::InBattle &&
                         packet.reply.roomName.empty() && packet.reply.hostName.empty(),
                     "empty names and InBattle fields accepted");
    return ok;
}

} // namespace

bool RunDiscoveryCodecTests()
{
    bool ok = true;
    ok = TestQueryLayoutAndRoundTrip() && ok;
    ok = TestReplyLayoutAndRoundTrip() && ok;
    ok = TestUtf8AndNameLimits() && ok;
    ok = TestEncodeFieldValidation() && ok;
    ok = TestDecodeStructuralErrors() && ok;
    ok = TestDecodeFieldAndUtf8Errors() && ok;
    return ok;
}

} // namespace cts::test
