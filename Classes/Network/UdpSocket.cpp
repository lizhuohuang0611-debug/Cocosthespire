/***************************************************************************
  文件名称：UdpSocket.cpp
  功    能：实现封装 UDP 绑定、广播与数据报收发。
  调用关系：RoomDiscovery、DiscoveryTests 引用本文件的实现。
  说    明：对应 UdpSocket.h 的接口，文件内辅助逻辑服务于封装 UDP 绑定、广播与数据报收发。
 ***************************************************************************/
#include "Network/UdpSocket.h"

#include <algorithm>
#include <cstring>
#include <mutex>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#endif

namespace cts::network {

namespace {

#ifdef _WIN32
/***************************************************************************
  类型名称：NativeSocket
  功    能：为原生套接字定义类型别名。
  说    明：对应 SOCKET，用于联机中的原生套接字。
 ***************************************************************************/
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidNative = INVALID_SOCKET;

/***************************************************************************
  函数名称：EnsureUdpWinsock
  功    能：确保UDPWinsock。
  输入参数：error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool EnsureUdpWinsock(std::string* error) {
  static std::once_flag flag;
  static int result = 0;
  std::call_once(flag, []() {
    WSADATA data;
    result = WSAStartup(MAKEWORD(2, 2), &data);
  });
  if (result != 0) {
    if (error != nullptr) {
      *error = "WSAStartup failed: " + std::to_string(result);
    }
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：WouldBlockError
  功    能：需要格挡错误。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 WSAGetLastError() == WSAEWOULDBLOCK 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool WouldBlockError() { return WSAGetLastError() == WSAEWOULDBLOCK; }

/***************************************************************************
  函数名称：RetryableReceiveError
  功    能：可重试接收错误。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 code == WSAEWOULDBLOCK || code == WSAECONNRESET 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool RetryableReceiveError() {
  const int code = WSAGetLastError();
  return code == WSAEWOULDBLOCK || code == WSAECONNRESET;
}

/***************************************************************************
  函数名称：LastSocketError
  功    能：取得上一次套接字错误。
  输入参数：无。
  返 回 值：上一次套接字错误。
  说    明：以 WSAGetLastError() 为依据。
 ***************************************************************************/
int LastSocketError() { return WSAGetLastError(); }

/***************************************************************************
  函数名称：CloseNative
  功    能：关闭原生。
  输入参数：socket：本次连接使用的套接字。
  返 回 值：无。
  说    明：处理过程中调用 closesocket。
 ***************************************************************************/
void CloseNative(NativeSocket socket) { closesocket(socket); }

/***************************************************************************
  函数名称：SetNonBlocking
  功    能：设置非阻塞。
  输入参数：socket：本次连接使用的套接字。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ioctlsocket。
 ***************************************************************************/
bool SetNonBlocking(NativeSocket socket) {
  u_long mode = 1;
  return ioctlsocket(socket, FIONBIO, &mode) == 0;
}
#else
/***************************************************************************
  类型名称：NativeSocket
  功    能：为原生套接字定义类型别名。
  说    明：对应 int，用于联机中的原生套接字。
 ***************************************************************************/
using NativeSocket = int;
constexpr NativeSocket kInvalidNative = -1;

/***************************************************************************
  函数名称：EnsureUdpWinsock
  功    能：确保UDPWinsock。
  输入参数：未命名参数：字符串。
  返 回 值：true。
  说    明：以 true 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool EnsureUdpWinsock(std::string*) { return true; }

/***************************************************************************
  函数名称：WouldBlockError
  功    能：需要格挡错误。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 errno == EWOULDBLOCK || errno == EAGAIN 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool WouldBlockError() { return errno == EWOULDBLOCK || errno == EAGAIN; }

/***************************************************************************
  函数名称：RetryableReceiveError
  功    能：可重试接收错误。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的封装 UDP 绑定、广播与数据报收发。
 ***************************************************************************/
bool RetryableReceiveError() {
  return errno == EWOULDBLOCK || errno == EAGAIN || errno == ECONNRESET;
}

/***************************************************************************
  函数名称：LastSocketError
  功    能：取得上一次套接字错误。
  输入参数：无。
  返 回 值：上一次套接字错误。
  说    明：以 errno 为依据。
 ***************************************************************************/
int LastSocketError() { return errno; }

/***************************************************************************
  函数名称：CloseNative
  功    能：关闭原生。
  输入参数：socket：本次连接使用的套接字。
  返 回 值：无。
  说    明：处理过程中调用 close。
 ***************************************************************************/
void CloseNative(NativeSocket socket) { close(socket); }

/***************************************************************************
  函数名称：SetNonBlocking
  功    能：设置非阻塞。
  输入参数：socket：本次连接使用的套接字。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 fcntl。
 ***************************************************************************/
bool SetNonBlocking(NativeSocket socket) {
  const int flags = fcntl(socket, F_GETFL, 0);
  if (flags < 0) {
    return false;
  }
  return fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
}
#endif

/***************************************************************************
  函数名称：ErrorMessage
  功    能：取得错误消息。
  输入参数：prefix：字符串前缀；code：用于区分错误或状态的编号。
  返 回 值：错误消息对应的文本。
  说    明：用于联机中的封装 UDP 绑定、广播与数据报收发。
 ***************************************************************************/
std::string ErrorMessage(const std::string& prefix, int code) {
  return prefix + " (code " + std::to_string(code) + ")";
}

/***************************************************************************
  函数名称：FormatIPv4
  功    能：取得格式IPv4。
  输入参数：hostOrderAddress：房主顺序地址。
  返 回 值：格式IPv4对应的文本。
  说    明：处理过程中调用 htonl、inet_ntop。
 ***************************************************************************/
std::string FormatIPv4(std::uint32_t hostOrderAddress) {
  const std::uint32_t networkOrder = htonl(hostOrderAddress);
  in_addr address;
  std::memcpy(&address, &networkOrder, sizeof(address));
  char buffer[INET_ADDRSTRLEN] = {};
  if (inet_ntop(AF_INET, &address, buffer, sizeof(buffer)) == nullptr) {
    return std::string();
  }
  return std::string(buffer);
}

/***************************************************************************
  函数名称：AddUnique
  功    能：添加唯一。
  输入参数：values：按选择顺序提交的选项；value：待处理的值。
  返 回 值：无。
  说    明：用于联机中的封装 UDP 绑定、广播与数据报收发。
 ***************************************************************************/
void AddUnique(std::vector<std::string>& values, const std::string& value) {
  if (value.empty()) {
    return;
  }
  if (std::find(values.begin(), values.end(), value) == values.end()) {
    values.push_back(value);
  }
}

/***************************************************************************
  函数名称：IsLoopbackIPv4
  功    能：判断是否回环IPv4。
  输入参数：hostOrderAddress：房主顺序地址。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 (hostOrderAddress >> 24) == 127u 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool IsLoopbackIPv4(std::uint32_t hostOrderAddress) {
  return (hostOrderAddress >> 24) == 127u;
}

/***************************************************************************
  函数名称：BroadcastAddress
  功    能：取得广播地址。
  输入参数：hostOrderAddress：房主顺序地址；hostOrderMask：房主顺序Mask。
  返 回 值：广播地址。
  说    明：用于联机中的封装 UDP 绑定、广播与数据报收发。
 ***************************************************************************/
std::uint32_t BroadcastAddress(std::uint32_t hostOrderAddress,
                               std::uint32_t hostOrderMask) {
  return (hostOrderAddress & hostOrderMask) | ~hostOrderMask;
}

#ifdef _WIN32
/***************************************************************************
  函数名称：EnumerateIPv4Interfaces
  功    能：枚举IPv4接口。
  输入参数：local：本地记录；broadcast：广播地址。
  返 回 值：无。
  说    明：处理过程中调用 buffer.resize、GetAdaptersAddresses、ntohl。
 ***************************************************************************/
void EnumerateIPv4Interfaces(std::vector<std::string>& local,
                             std::vector<std::string>& broadcast) {
  ULONG bufferSize = 16u * 1024u;
  std::vector<unsigned char> buffer(bufferSize);
  PIP_ADAPTER_ADDRESSES addresses = nullptr;
  ULONG result = ERROR_BUFFER_OVERFLOW;
  for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW;
       ++attempt) {
    buffer.resize(bufferSize);
    addresses = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());
    result =
        GetAdaptersAddresses(AF_INET,
                             GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                 GAA_FLAG_SKIP_DNS_SERVER,
                             nullptr, addresses, &bufferSize);
  }
  if (result != NO_ERROR) {
    return;
  }
  for (PIP_ADAPTER_ADDRESSES adapter = addresses; adapter != nullptr;
       adapter = adapter->Next) {
    if (adapter->OperStatus != IfOperStatusUp) {
      continue;
    }
    for (PIP_ADAPTER_UNICAST_ADDRESS unicast = adapter->FirstUnicastAddress;
         unicast != nullptr; unicast = unicast->Next) {
      if (unicast->Address.lpSockaddr == nullptr ||
          unicast->Address.lpSockaddr->sa_family != AF_INET) {
        continue;
      }
      const sockaddr_in* socketAddress =
          reinterpret_cast<const sockaddr_in*>(unicast->Address.lpSockaddr);
      const std::uint32_t hostAddress = ntohl(socketAddress->sin_addr.s_addr);
      if (IsLoopbackIPv4(hostAddress)) {
        continue;
      }
      AddUnique(local, FormatIPv4(hostAddress));
      const unsigned long prefix = unicast->OnLinkPrefixLength;
      if (prefix > 0 && prefix < 32) {
        const std::uint32_t mask = 0xFFFFFFFFu << (32u - prefix);
        AddUnique(broadcast, FormatIPv4(BroadcastAddress(hostAddress, mask)));
      }
    }
  }
}
#else
/***************************************************************************
  函数名称：EnumerateIPv4Interfaces
  功    能：枚举IPv4接口。
  输入参数：local：本地记录；broadcast：广播地址。
  返 回 值：无。
  说    明：处理过程中调用 getifaddrs、ntohl、IsLoopbackIPv4。
 ***************************************************************************/
void EnumerateIPv4Interfaces(std::vector<std::string>& local,
                             std::vector<std::string>& broadcast) {
  ifaddrs* interfaces = nullptr;
  if (getifaddrs(&interfaces) != 0) {
    return;
  }
  for (ifaddrs* entry = interfaces; entry != nullptr; entry = entry->ifa_next) {
    if (entry->ifa_addr == nullptr || entry->ifa_addr->sa_family != AF_INET) {
      continue;
    }
    if ((entry->ifa_flags & IFF_UP) == 0 ||
        (entry->ifa_flags & IFF_LOOPBACK) != 0) {
      continue;
    }
    const sockaddr_in* socketAddress =
        reinterpret_cast<const sockaddr_in*>(entry->ifa_addr);
    const std::uint32_t hostAddress = ntohl(socketAddress->sin_addr.s_addr);
    if (IsLoopbackIPv4(hostAddress)) {
      continue;
    }
#if defined(__ANDROID__)
    // 优先列出无线局域网和热点，过滤蜂窝、VPN 隧道及无广播能力的接口。
    const std::string name = entry->ifa_name;
    if ((entry->ifa_flags & IFF_BROADCAST) == 0 ||
        (entry->ifa_flags & IFF_RUNNING) == 0 || name.rfind("rmnet", 0) == 0 ||
        name.rfind("ccmni", 0) == 0 || name.rfind("p2p", 0) == 0 ||
        hostAddress == 0) {
      continue;
    }
    const auto address = FormatIPv4(hostAddress);
    if (name.rfind("wlan", 0) == 0 || name.rfind("ap", 0) == 0) {
      if (std::find(local.begin(), local.end(), address) == local.end()) {
        local.insert(local.begin(), address);
      }
    } else {
      AddUnique(local, address);
    }
#else
    AddUnique(local, FormatIPv4(hostAddress));
#endif
    if (entry->ifa_netmask != nullptr &&
        entry->ifa_netmask->sa_family == AF_INET) {
      const sockaddr_in* maskAddress =
          reinterpret_cast<const sockaddr_in*>(entry->ifa_netmask);
      const std::uint32_t mask = ntohl(maskAddress->sin_addr.s_addr);
      if (mask != 0 && mask != 0xFFFFFFFFu) {
        AddUnique(broadcast, FormatIPv4(BroadcastAddress(hostAddress, mask)));
      }
    }
  }
  freeifaddrs(interfaces);
}
#endif

}  // namespace

/***************************************************************************
  函数名称：UdpSocket::UdpSocket
  功    能：初始化 UdpSocket 对象。
  输入参数：无。
  返 回 值：无。
  说    明：由 UdpSocket 提供，使用当前实例的状态。
 ***************************************************************************/
UdpSocket::UdpSocket() : handle_(static_cast<std::intptr_t>(kInvalidNative)) {}

/***************************************************************************
  函数名称：UdpSocket::UdpSocket
  功    能：初始化 UdpSocket 对象，接收处理。
  输入参数：handle：平台套接字句柄。
  返 回 值：无。
  说    明：由 UdpSocket 提供，使用当前实例的状态。
 ***************************************************************************/
UdpSocket::UdpSocket(std::intptr_t handle) : handle_(handle) {}

/***************************************************************************
  函数名称：UdpSocket::~UdpSocket
  功    能：结束 UdpSocket 对象的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Close。
 ***************************************************************************/
UdpSocket::~UdpSocket() { Close(); }

/***************************************************************************
  函数名称：UdpSocket::UdpSocket
  功    能：初始化 UdpSocket 对象，接收其他。
  输入参数：other：参与操作的另一个对象，允许移走其内容。
  返 回 值：无。
  说    明：由 UdpSocket 提供，使用当前实例的状态。
 ***************************************************************************/
UdpSocket::UdpSocket(UdpSocket&& other) noexcept : handle_(other.handle_) {
  other.handle_ = static_cast<std::intptr_t>(kInvalidNative);
}

/***************************************************************************
  函数名称：UdpSocket::operator=
  功    能：将右侧对象的状态赋给当前对象。
  输入参数：other：参与操作的另一个对象，允许移走其内容。
  返 回 值：当前对象的引用。
  说    明：处理过程中调用 Close。
 ***************************************************************************/
UdpSocket& UdpSocket::operator=(UdpSocket&& other) noexcept {
  if (this != &other) {
    Close();
    handle_ = other.handle_;
    other.handle_ = static_cast<std::intptr_t>(kInvalidNative);
  }
  return *this;
}

/***************************************************************************
  函数名称：UdpSocket::Bind
  功    能：绑定本地 UDP 地址及端口。
  输入参数：bindAddress：本地绑定地址；port：通信端口；enableBroadcast：是否允许广播；
            error：错误信息的输出位置。
  返 回 值：UDP套接字。
  说    明：处理过程中调用 EnsureUdpWinsock、UdpSocket、htonl。
 ***************************************************************************/
UdpSocket UdpSocket::Bind(const std::string& bindAddress, std::uint16_t port,
                          bool enableBroadcast, std::string* error) {
  if (!EnsureUdpWinsock(error)) {
    return UdpSocket();
  }
  in_addr parsed;
  std::memset(&parsed, 0, sizeof(parsed));
  if (bindAddress.empty()) {
    parsed.s_addr = htonl(INADDR_ANY);
  } else if (inet_pton(AF_INET, bindAddress.c_str(), &parsed) != 1) {
    if (error != nullptr) {
      *error = "invalid IPv4 bind address: " + bindAddress;
    }
    return UdpSocket();
  }
  const NativeSocket socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (socket == kInvalidNative) {
    if (error != nullptr) {
      *error = ErrorMessage("udp socket failed", LastSocketError());
    }
    return UdpSocket();
  }
  if (enableBroadcast) {
    int broadcast = 1;
    if (setsockopt(socket, SOL_SOCKET, SO_BROADCAST,
                   reinterpret_cast<const char*>(&broadcast),
                   sizeof(broadcast)) != 0) {
      const int code = LastSocketError();
      CloseNative(socket);
      if (error) *error = ErrorMessage("SO_BROADCAST failed", code);
      return UdpSocket();
    }
  }
  sockaddr_in local;
  std::memset(&local, 0, sizeof(local));
  local.sin_family = AF_INET;
  local.sin_addr = parsed;
  local.sin_port = htons(port);
  if (::bind(socket, reinterpret_cast<const sockaddr*>(&local),
             sizeof(local)) != 0) {
    const int code = LastSocketError();
    CloseNative(socket);
    if (error != nullptr) {
      *error = ErrorMessage("udp bind failed", code);
    }
    return UdpSocket();
  }
  if (!SetNonBlocking(socket)) {
    const int code = LastSocketError();
    CloseNative(socket);
    if (error != nullptr) {
      *error = ErrorMessage("set non-blocking failed", code);
    }
    return UdpSocket();
  }
  return UdpSocket(static_cast<std::intptr_t>(socket));
}

/***************************************************************************
  函数名称：UdpSocket::IsValid
  功    能：判断是否有效。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 handle_ != static_cast<std::intptr_t>(kInvalidNative) 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool UdpSocket::IsValid() const {
  return handle_ != static_cast<std::intptr_t>(kInvalidNative);
}

/***************************************************************************
  函数名称：UdpSocket::LocalPort
  功    能：取得本地端口。
  输入参数：无。
  返 回 值：本地端口。
  说    明：处理过程中调用 IsValid、getsockname、ntohs。
 ***************************************************************************/
std::uint16_t UdpSocket::LocalPort() const {
  if (!IsValid()) {
    return 0;
  }
  sockaddr_in local;
  std::memset(&local, 0, sizeof(local));
#ifdef _WIN32
  int length = static_cast<int>(sizeof(local));
#else
  socklen_t length = sizeof(local);
#endif
  if (getsockname(static_cast<NativeSocket>(handle_),
                  reinterpret_cast<sockaddr*>(&local), &length) != 0) {
    return 0;
  }
  return ntohs(local.sin_port);
}

/***************************************************************************
  函数名称：UdpSocket::Close
  功    能：关闭UDP套接字的通信资源。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 IsValid、CloseNative。
 ***************************************************************************/
void UdpSocket::Close() {
  if (IsValid()) {
    CloseNative(static_cast<NativeSocket>(handle_));
    handle_ = static_cast<std::intptr_t>(kInvalidNative);
  }
}

/***************************************************************************
  函数名称：UdpSocket::SendTo
  功    能：计算数值中的发送转为。
  输入参数：address：对端地址；port：通信端口；data：输入字节缓冲区的起始地址；size：输入数据的字节数；
            wouldBlock：标记读写是否需要等待的输出参数。
  返 回 值：发送转为。
  说    明：处理过程中调用 IsValid、htons、inet_pton。
 ***************************************************************************/
int UdpSocket::SendTo(const std::string& address, std::uint16_t port,
                      const std::uint8_t* data, std::size_t size,
                      bool* wouldBlock) {
  if (wouldBlock != nullptr) {
    *wouldBlock = false;
  }
  if (!IsValid() || data == nullptr || size == 0 || port == 0) {
    return -1;
  }
  sockaddr_in destination;
  std::memset(&destination, 0, sizeof(destination));
  destination.sin_family = AF_INET;
  destination.sin_port = htons(port);
  if (inet_pton(AF_INET, address.c_str(), &destination.sin_addr) != 1) {
    return -1;
  }
  const int sent = ::sendto(
      static_cast<NativeSocket>(handle_), reinterpret_cast<const char*>(data),
      static_cast<int>(std::min<std::size_t>(size, 1u << 20)), 0,
      reinterpret_cast<const sockaddr*>(&destination), sizeof(destination));
  if (sent < 0) {
    if (wouldBlock != nullptr && WouldBlockError()) {
      *wouldBlock = true;
    }
    return -1;
  }
  return sent;
}

/***************************************************************************
  函数名称：UdpSocket::SendTo
  功    能：计算数值中的发送转为。
  输入参数：address：对端地址；port：通信端口；data：输入字节缓冲区的起始地址；
            wouldBlock：标记读写是否需要等待的输出参数。
  返 回 值：发送转为。
  说    明：处理过程中调用 SendTo。
 ***************************************************************************/
int UdpSocket::SendTo(const std::string& address, std::uint16_t port,
                      const std::vector<std::uint8_t>& data, bool* wouldBlock) {
  return SendTo(address, port, data.data(), data.size(), wouldBlock);
}

/***************************************************************************
  函数名称：UdpSocket::ReceiveFrom
  功    能：计算数值中的接收来源。
  输入参数：buffer：存放字节的缓冲区；capacity：缓冲区容量；sourceAddress：数据报来源地址；
            sourcePort：数据报来源端口；wouldBlock：标记读写是否需要等待的输出参数。
  返 回 值：接收来源。
  说    明：处理过程中调用 IsValid、::recvfrom、RetryableReceiveError。
 ***************************************************************************/
int UdpSocket::ReceiveFrom(std::uint8_t* buffer, std::size_t capacity,
                           std::string* sourceAddress,
                           std::uint16_t* sourcePort, bool* wouldBlock) {
  if (wouldBlock != nullptr) {
    *wouldBlock = false;
  }
  if (!IsValid() || buffer == nullptr || capacity == 0) {
    return -1;
  }
  sockaddr_in source;
  std::memset(&source, 0, sizeof(source));
#ifdef _WIN32
  int length = static_cast<int>(sizeof(source));
#else
  socklen_t length = sizeof(source);
#endif
  const int received = ::recvfrom(
      static_cast<NativeSocket>(handle_), reinterpret_cast<char*>(buffer),
      static_cast<int>(std::min<std::size_t>(capacity, 65535u)), 0,
      reinterpret_cast<sockaddr*>(&source), &length);
  if (received < 0) {
    if (wouldBlock != nullptr && RetryableReceiveError()) {
      *wouldBlock = true;
    }
    return -1;
  }
  if (sourceAddress != nullptr) {
    char text[INET_ADDRSTRLEN] = {};
    if (inet_ntop(AF_INET, &source.sin_addr, text, sizeof(text)) != nullptr) {
      *sourceAddress = text;
    } else {
      sourceAddress->clear();
    }
  }
  if (sourcePort != nullptr) {
    *sourcePort = ntohs(source.sin_port);
  }
  return received;
}

/***************************************************************************
  函数名称：ListLocalIPv4Addresses
  功    能：取得列表本地IPv4地址。
  输入参数：无。
  返 回 值：文本列表。
  说    明：处理过程中调用 EnumerateIPv4Interfaces。
 ***************************************************************************/
std::vector<std::string> ListLocalIPv4Addresses() {
  std::vector<std::string> local;
  std::vector<std::string> broadcast;
  EnumerateIPv4Interfaces(local, broadcast);
  return local;
}

/***************************************************************************
  函数名称：ListIPv4BroadcastAddresses
  功    能：取得列表IPv4广播地址。
  输入参数：无。
  返 回 值：文本列表。
  说    明：处理过程中调用 EnumerateIPv4Interfaces、AddUnique。
 ***************************************************************************/
std::vector<std::string> ListIPv4BroadcastAddresses() {
  std::vector<std::string> result;
  result.push_back("255.255.255.255");
  std::vector<std::string> local;
  std::vector<std::string> directed;
  EnumerateIPv4Interfaces(local, directed);
  for (const std::string& address : directed) {
    AddUnique(result, address);
  }
  return result;
}

}  // namespace cts::network
