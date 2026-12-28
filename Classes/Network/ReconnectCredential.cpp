/***************************************************************************
  文件名称：ReconnectCredential.cpp
  功    能：实现生成和管理访客重连凭证。
  调用关系：HostSession、OnlineSessionSave、RoomStateMachine 引用本文件的实现。
  说    明：对应 ReconnectCredential.h 的接口，文件内辅助逻辑服务于生成和管理访客重连凭证。
 ***************************************************************************/
#include "Network/ReconnectCredential.h"

#include <array>
#include <cstdint>

#if defined(_WIN32)
#include <windows.h>
#include <bcrypt.h>
#else
#include <random>
#endif

namespace cts::network {

namespace {

/***************************************************************************
  函数名称：HexDigit
  功    能：取得十六进制数字。
  输入参数：value：待处理的值。
  返 回 值：十六进制数字对应的文本。
  说    明：用于联机中的生成和管理访客重连凭证。
 ***************************************************************************/
char HexDigit(std::uint8_t value) {
  return value < 10 ? static_cast<char>('0' + value)
                    : static_cast<char>('a' + (value - 10));
}

/***************************************************************************
  函数名称：RandomBytes
  功    能：随机字节。
  输入参数：out：接收字节的输出位置；size：输入数据的字节数。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 BCryptGenRandom、device。
 ***************************************************************************/
bool RandomBytes(std::uint8_t* out, std::size_t size) {
#if defined(_WIN32)
  return BCryptGenRandom(nullptr, out, static_cast<ULONG>(size),
                         BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
  std::random_device device;
  for (std::size_t i = 0; i < size; ++i) {
    out[i] = static_cast<std::uint8_t>(device() & 0xFFu);
  }
  return true;
#endif
}

}  // namespace

/***************************************************************************
  函数名称：GenerateReconnectCredential
  功    能：生成重连凭证。
  输入参数：无。
  返 回 值：生成重连凭证对应的文本。
  说    明：处理过程中调用 RandomBytes、HexDigit。
 ***************************************************************************/
std::string GenerateReconnectCredential() {
  std::array<std::uint8_t, kReconnectCredentialBytes> bytes{};
  if (!RandomBytes(bytes.data(), bytes.size())) {
    return {};
  }
  std::string text;
  text.reserve(kReconnectCredentialHexBytes);
  for (const std::uint8_t byte : bytes) {
    text.push_back(HexDigit(static_cast<std::uint8_t>(byte >> 4)));
    text.push_back(HexDigit(static_cast<std::uint8_t>(byte & 0x0Fu)));
  }
  return text;
}

/***************************************************************************
  函数名称：IsValidReconnectCredential
  功    能：判断是否有效重连凭证。
  输入参数：credential：用于核对原席位的重连凭证。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool IsValidReconnectCredential(const std::string& credential) {
  if (credential.size() != kReconnectCredentialHexBytes) {
    return false;
  }
  for (const char ch : credential) {
    if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) {
      return false;
    }
  }
  return true;
}

/***************************************************************************
  函数名称：CredentialsEqual
  功    能：凭证相等。
  输入参数：left：左侧输入；right：右侧输入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool CredentialsEqual(const std::string& left, const std::string& right) {
  if (left.empty() || left.size() != right.size()) {
    return false;
  }
  std::uint8_t difference = 0;
  for (std::size_t i = 0; i < left.size(); ++i) {
    difference = static_cast<std::uint8_t>(
        difference | static_cast<std::uint8_t>(left[i] ^ right[i]));
  }
  return difference == 0;
}

}  // namespace cts::network
