/***************************************************************************
  文件名称：ReconnectCredential.h
  功    能：生成、校验和恒定时间比较多人房间的重连凭证。
  调用关系：HostSession 在访客新加入时签发，并在凭证重连时验证；
            访客端把凭证写入本地多人存档，不输出到日志。
  说    明：凭证为 32 字节密码学随机数的 64 位小写十六进制文本，
            Windows 下由 BCryptGenRandom 生成。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_RECONNECT_CREDENTIAL_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_RECONNECT_CREDENTIAL_H_

#include <cstddef>
#include <string>

namespace cts::network {

inline constexpr std::size_t kReconnectCredentialBytes = 32;
inline constexpr std::size_t kReconnectCredentialHexBytes =
    kReconnectCredentialBytes * 2;

// 生成新的随机重连凭证；系统随机源失败时返回空字符串。
std::string GenerateReconnectCredential();

// 是否为合法的 64 位小写十六进制凭证。
bool IsValidReconnectCredential(const std::string& credential);

// 恒定时间比较两个凭证，长度不同或任一为空时返回 false。
bool CredentialsEqual(const std::string& left, const std::string& right);

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_RECONNECT_CREDENTIAL_H_
