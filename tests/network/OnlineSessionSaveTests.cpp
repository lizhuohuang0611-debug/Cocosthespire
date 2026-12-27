#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Network/OnlineSessionSave.h"
#include "Network/ReconnectCredential.h"
#include "Protocol/WireTypes.h"

namespace {

using cts::network::OnlineGuestSave;
using cts::network::OnlineHostSave;
using cts::network::OnlineSeatSave;
using cts::protocol::PlayerId;

void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

OnlineHostSave MakeHostSave() {
  OnlineHostSave save;
  save.room = 7001;
  save.runId = cts::protocol::RunId{9001};
  save.seed = 123456;
  save.roomName = "save-test";
  save.hostName = "host";
  save.preferredTcpPort = 43123;
  save.atRoomEntry = true;
  save.savePhase = 2;
  save.roomType = 4;
  save.battleSeed = 987654;
  save.nextBattleId = 12;
  save.randomDraws = 19;
  save.stage = 2;
  save.current = 7;
  save.visited = {1, 3, 7};
  save.checkpointBytes = {1, 2, 3, 4, 5};
  save.seats = {
      OnlineSeatSave{PlayerId{1}, true, "host", {}, 1001},
      OnlineSeatSave{PlayerId{2}, false, "guest",
                     cts::network::GenerateReconnectCredential(), 1002},
  };
  return save;
}

OnlineGuestSave MakeGuestSave() {
  OnlineGuestSave save;
  save.room = 7001;
  save.runId = cts::protocol::RunId{9001};
  save.roomName = "save-test";
  save.hostName = "host";
  save.displayName = "guest";
  save.player = PlayerId{2};
  save.credential = cts::network::GenerateReconnectCredential();
  save.lastHostAddress = "192.168.1.44";
  save.lastTcpPort = 43123;
  return save;
}

void CheckRoundTrip() {
  const auto host = MakeHostSave();
  std::vector<std::uint8_t> bytes;
  std::string error;
  Require(cts::network::EncodeHostSaveFile(host, bytes, &error),
          "host save encode failed");
  Require(
      bytes.size() > 16 && bytes[12] == 25 && bytes[13] == 0 &&
          bytes[14] == 0 && bytes[15] == 0,
      "lobby handshake changes must not change the existing host save payload version");
  OnlineHostSave decoded;
  Require(cts::network::DecodeHostSaveFile(bytes, decoded, &error),
          "host save decode failed");
  Require(decoded.room == host.room && decoded.runId == host.runId &&
              decoded.seed == host.seed && decoded.roomName == host.roomName &&
              decoded.seats.size() == 2 &&
              decoded.seats[1].credential == host.seats[1].credential &&
              decoded.checkpointBytes == host.checkpointBytes,
          "host save round trip changed data");

  const auto guest = MakeGuestSave();
  bytes.clear();
  Require(cts::network::EncodeGuestSaveFile(guest, bytes, &error),
          "guest save encode failed");
  OnlineGuestSave guestDecoded;
  Require(cts::network::DecodeGuestSaveFile(bytes, guestDecoded, &error),
          "guest save decode failed");
  Require(guestDecoded.room == guest.room &&
              guestDecoded.player == guest.player &&
              guestDecoded.credential == guest.credential &&
              guestDecoded.lastHostAddress == guest.lastHostAddress,
          "guest save round trip changed data");
  std::cout << "[PASS] OnlineSessionSave round trip\n";
}

void CheckCorruptionAndBackup() {
  const auto root =
      std::filesystem::temp_directory_path() /
      ("cts-online-save-" + cts::network::GenerateReconnectCredential());
  std::error_code ec;
  Require(std::filesystem::create_directory(root, ec),
          "could not create save test directory");
  const auto path = (root / "host.dat").u8string();
  const auto first = MakeHostSave();
  std::string error;
  Require(cts::network::WriteHostSave(first, path, &error),
          "first host save write failed");
  auto second = first;
  second.seed = 222;
  Require(cts::network::WriteHostSave(second, path, &error),
          "second host save write failed");

  {
    std::fstream stream(std::filesystem::u8path(path),
                        std::ios::binary | std::ios::in | std::ios::out);
    stream.seekg(-1, std::ios::end);
    const auto byte = stream.get();
    stream.seekp(-1, std::ios::end);
    stream.put(static_cast<char>(byte ^ 1));
    Require(stream.good(), "could not corrupt test file");
  }
  OnlineHostSave recovered;
  Require(cts::network::ReadHostSave(recovered, path, &error),
          "host save read failed");
  Require(recovered.seed == first.seed,
          "corrupt main save did not fall back to backup");

  std::filesystem::remove_all(root, ec);
  std::cout << "[PASS] OnlineSessionSave CRC and backup recovery\n";
}

void CheckInvalidCredentialAndWriteFailure() {
  Require(!cts::network::IsValidReconnectCredential("short"),
          "short reconnect credential was accepted");
  const auto credential = cts::network::GenerateReconnectCredential();
  Require(cts::network::IsValidReconnectCredential(credential),
          "generated reconnect credential was rejected");
  Require(cts::network::CredentialsEqual(credential, credential),
          "credential equality failed");

  OnlineHostSave save = MakeHostSave();
  std::string error;
  Require(!cts::network::WriteHostSave(save, "", &error),
          "empty save path unexpectedly succeeded");
  Require(!error.empty(), "save failure did not report an error");
  std::cout << "[PASS] OnlineSessionSave validation and write failure\n";
}

}  // namespace

int main() {
  try {
    CheckRoundTrip();
    CheckCorruptionAndBackup();
    CheckInvalidCredentialAndWriteFailure();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] OnlineSessionSave: " << error.what() << '\n';
    return 1;
  }
}
