/***************************************************************************
  文件名称：OnlineSessionSaveTests.cpp
  功    能：验证联机会话存档相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 OnlineSessionSave、ReconnectCredential、WireTypes 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：MakeHostSave
  功    能：构造房主存档。
  输入参数：无。
  返 回 值：联机房主存档。
  说    明：处理过程中调用 cts::network::GenerateReconnectCredential。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：MakeGuestSave
  功    能：构造访客存档。
  输入参数：无。
  返 回 值：联机访客存档。
  说    明：处理过程中调用 cts::network::GenerateReconnectCredential。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：CheckRoundTrip
  功    能：验证轮次行程的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 MakeHostSave、Require、cts::network::EncodeHostSaveFile。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：CheckCorruptionAndBackup
  功    能：验证腐化与备份的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 cts::network::GenerateReconnectCredential、Require、MakeHostSave。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：CheckInvalidCredentialAndWriteFailure
  功    能：验证无效凭证与写入失败的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、cts::network::IsValidReconnectCredential、cts::network::GenerateReconnectCredential。
 ***************************************************************************/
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

/***************************************************************************
  函数名称：main
  功    能：执行联机会话存档相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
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
