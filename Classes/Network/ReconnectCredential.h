/***************************************************************************
  文件名称：ReconnectCredential.h
  功    能：声明用于生成和管理访客重连凭证的接口和数据类型。
  调用关系：HostSession在访客新加入时签发，并在凭证重连时验证；访客端把凭证写入本地多人存档，不输出到日志。
  说    明：凭证为32字节密码学随机数的64位小写十六进制文本，Windows下由BCryptGenRandom生成。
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
/***************************************************************************
  函数名称：GenerateReconnectCredential
  功    能：生成重连凭证。
  输入参数：无。
  返 回 值：生成重连凭证对应的文本。
  说    明：用于联机中的生成和管理访客重连凭证。
 ***************************************************************************/
std::string GenerateReconnectCredential();

// 是否为合法的 64 位小写十六进制凭证。
/***************************************************************************
  函数名称：IsValidReconnectCredential
  功    能：判断是否有效重连凭证。
  输入参数：credential：用于核对原席位的重连凭证。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于联机中的生成和管理访客重连凭证。
 ***************************************************************************/
bool IsValidReconnectCredential(const std::string& credential);

// 恒定时间比较两个凭证，长度不同或任一为空时返回 false。
/***************************************************************************
  函数名称：CredentialsEqual
  功    能：凭证相等。
  输入参数：left：左侧输入；right：右侧输入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的生成和管理访客重连凭证。
 ***************************************************************************/
bool CredentialsEqual(const std::string& left, const std::string& right);

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_RECONNECT_CREDENTIAL_H_
