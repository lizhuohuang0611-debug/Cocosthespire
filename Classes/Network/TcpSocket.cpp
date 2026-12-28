/***************************************************************************
  文件名称：TcpSocket.cpp
  功    能：实现封装跨平台 TCP 监听、连接、读写和关闭。
  调用关系：MissingColorlessTests、RoninCardRuntimeTests、FramedConnection 引用本文件的实现。
  说    明：对应 TcpSocket.h 的接口，文件内辅助逻辑服务于封装跨平台 TCP 监听、连接、读写和关闭。
 ***************************************************************************/
#include "Network/TcpSocket.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#if defined(__ANDROID__)
#include <android/log.h>
#endif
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
  函数名称：EnsureWinsock
  功    能：确保Winsock。
  输入参数：error：错误信息的输出位置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool EnsureWinsock(std::string* error) {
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

/***************************************************************************
  函数名称：SetNoDelay
  功    能：设置 TCP_NODELAY，减少小消息的发送延迟。
  输入参数：socket：本次连接使用的套接字。
  返 回 值：无。
  说    明：Windows 通过 Winsock 设置套接字选项。
 ***************************************************************************/
void SetNoDelay(NativeSocket socket) {
  int enabled = 1;
  setsockopt(socket, IPPROTO_TCP, TCP_NODELAY,
             reinterpret_cast<const char*>(&enabled), sizeof(enabled));
#if defined(TCP_KEEPIDLE) && defined(TCP_KEEPINTVL) && defined(TCP_KEEPCNT)
  // Wi-Fi 断开时，Windows 房主也需要及时释放原访客的传输连接。
  const int idle = 5;
  const int interval = 2;
  const int probes = 3;
  setsockopt(socket, SOL_SOCKET, SO_KEEPALIVE,
             reinterpret_cast<const char*>(&enabled), sizeof(enabled));
  setsockopt(socket, IPPROTO_TCP, TCP_KEEPIDLE,
             reinterpret_cast<const char*>(&idle), sizeof(idle));
  setsockopt(socket, IPPROTO_TCP, TCP_KEEPINTVL,
             reinterpret_cast<const char*>(&interval), sizeof(interval));
  setsockopt(socket, IPPROTO_TCP, TCP_KEEPCNT,
             reinterpret_cast<const char*>(&probes), sizeof(probes));
#endif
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
  函数名称：EnsureWinsock
  功    能：确保Winsock。
  输入参数：未命名参数：字符串。
  返 回 值：true。
  说    明：以 true 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool EnsureWinsock(std::string*) { return true; }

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

/***************************************************************************
  函数名称：SetNoDelay
  功    能：设置 TCP_NODELAY，减少小消息的发送延迟。
  输入参数：socket：本次连接使用的套接字。
  返 回 值：无。
  说    明：使用 POSIX 套接字选项，Android 另行配置连接探测。
 ***************************************************************************/
void SetNoDelay(NativeSocket socket) {
  int enabled = 1;
  setsockopt(socket, IPPROTO_TCP, TCP_NODELAY, &enabled, sizeof(enabled));
#if defined(__ANDROID__)
  // Wi-Fi 离线时可能收不到 FIN，空闲连接由内核探测，断开后沿用现有回档流程。
  const int idle = 5;
  const int interval = 2;
  const int probes = 3;
  setsockopt(socket, SOL_SOCKET, SO_KEEPALIVE, &enabled, sizeof(enabled));
  setsockopt(socket, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
  setsockopt(socket, IPPROTO_TCP, TCP_KEEPINTVL, &interval, sizeof(interval));
  setsockopt(socket, IPPROTO_TCP, TCP_KEEPCNT, &probes, sizeof(probes));
#endif
}
#endif

/***************************************************************************
  函数名称：WaitNativeWritable
  功    能：等待原生可写。
  输入参数：socket：本次连接使用的套接字；timeoutMs：等待上限，单位为毫秒。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 FD_ZERO、FD_SET、::select。
 ***************************************************************************/
bool WaitNativeWritable(NativeSocket socket, int timeoutMs) {
  fd_set writeSet;
  FD_ZERO(&writeSet);
  FD_SET(socket, &writeSet);
  timeval timeout;
  timeout.tv_sec = timeoutMs / 1000;
  timeout.tv_usec = (timeoutMs % 1000) * 1000;
#ifdef _WIN32
  const int rc = ::select(0, nullptr, &writeSet, nullptr, &timeout);
#else
  const int rc = ::select(socket + 1, nullptr, &writeSet, nullptr, &timeout);
#endif
  return rc > 0 && FD_ISSET(socket, &writeSet);
}

/***************************************************************************
  函数名称：ErrorMessage
  功    能：取得错误消息。
  输入参数：prefix：字符串前缀；code：用于区分错误或状态的编号。
  返 回 值：错误消息对应的文本。
  说    明：用于联机中的封装跨平台 TCP 监听、连接、读写和关闭。
 ***************************************************************************/
std::string ErrorMessage(const std::string& prefix, int code) {
  return prefix + " (code " + std::to_string(code) + ")";
}

}  // namespace

/***************************************************************************
  函数名称：TcpSocket::TcpSocket
  功    能：初始化 TcpSocket 对象。
  输入参数：无。
  返 回 值：无。
  说    明：由 TcpSocket 提供，使用当前实例的状态。
 ***************************************************************************/
TcpSocket::TcpSocket()
    : handle_(static_cast<std::intptr_t>(kInvalidNative)), peerClosed_(false) {}

/***************************************************************************
  函数名称：TcpSocket::TcpSocket
  功    能：初始化 TcpSocket 对象，接收处理。
  输入参数：handle：平台套接字句柄。
  返 回 值：无。
  说    明：由 TcpSocket 提供，使用当前实例的状态。
 ***************************************************************************/
TcpSocket::TcpSocket(std::intptr_t handle)
    : handle_(handle), peerClosed_(false) {}

/***************************************************************************
  函数名称：TcpSocket::~TcpSocket
  功    能：结束 TcpSocket 对象的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Close。
 ***************************************************************************/
TcpSocket::~TcpSocket() { Close(); }

/***************************************************************************
  函数名称：TcpSocket::TcpSocket
  功    能：初始化 TcpSocket 对象，接收其他。
  输入参数：other：参与操作的另一个对象，允许移走其内容。
  返 回 值：无。
  说    明：由 TcpSocket 提供，使用当前实例的状态。
 ***************************************************************************/
TcpSocket::TcpSocket(TcpSocket&& other) noexcept
    : handle_(other.handle_), peerClosed_(other.peerClosed_) {
  other.handle_ = static_cast<std::intptr_t>(kInvalidNative);
  other.peerClosed_ = false;
}

/***************************************************************************
  函数名称：TcpSocket::operator=
  功    能：将右侧对象的状态赋给当前对象。
  输入参数：other：参与操作的另一个对象，允许移走其内容。
  返 回 值：当前对象的引用。
  说    明：处理过程中调用 Close。
 ***************************************************************************/
TcpSocket& TcpSocket::operator=(TcpSocket&& other) noexcept {
  if (this != &other) {
    Close();
    handle_ = other.handle_;
    peerClosed_ = other.peerClosed_;
    other.handle_ = static_cast<std::intptr_t>(kInvalidNative);
    other.peerClosed_ = false;
  }
  return *this;
}

/***************************************************************************
  函数名称：TcpSocket::Listen
  功    能：创建绑定指定地址的监听套接字。
  输入参数：bindAddress：本地绑定地址；port：通信端口；backlog：待接受连接队列的上限；
            error：错误信息的输出位置。
  返 回 值：可用的监听套接字，失败时返回无效对象。
  说    明：端口为零时使用系统分配的端口。
 ***************************************************************************/
TcpSocket TcpSocket::Listen(const std::string& bindAddress, std::uint16_t port,
                            int backlog, std::string* error) {
  if (!EnsureWinsock(error)) {
    return TcpSocket();
  }
  addrinfo hints;
  std::memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_protocol = IPPROTO_TCP;
  hints.ai_flags = AI_PASSIVE;

  addrinfo* results = nullptr;
  const std::string service = std::to_string(port);
  const int rc =
      getaddrinfo(bindAddress.empty() ? nullptr : bindAddress.c_str(),
                  service.c_str(), &hints, &results);
  if (rc != 0) {
    if (error != nullptr) {
      *error = ErrorMessage("getaddrinfo failed", rc);
    }
    return TcpSocket();
  }

  NativeSocket socket = kInvalidNative;
  for (addrinfo* entry = results; entry != nullptr; entry = entry->ai_next) {
    socket = ::socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
    if (socket == kInvalidNative) {
      continue;
    }
    int reuse = 1;
    setsockopt(socket, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&reuse), sizeof(reuse));
    if (::bind(socket, entry->ai_addr, static_cast<int>(entry->ai_addrlen)) ==
            0 &&
        ::listen(socket, backlog) == 0) {
      break;
    }
    CloseNative(socket);
    socket = kInvalidNative;
  }
  freeaddrinfo(results);

  if (socket == kInvalidNative) {
    if (error != nullptr) {
      *error = ErrorMessage("listen failed", LastSocketError());
    }
    return TcpSocket();
  }
  if (!SetNonBlocking(socket)) {
    CloseNative(socket);
    if (error != nullptr) {
      *error = ErrorMessage("set non-blocking failed", LastSocketError());
    }
    return TcpSocket();
  }
  return TcpSocket(static_cast<std::intptr_t>(socket));
}

/***************************************************************************
  函数名称：TcpSocket::Connect
  功    能：在限定时间内连接远端。
  输入参数：host：房主；port：通信端口；timeoutMs：等待上限，单位为毫秒；error：错误信息的输出位置。
  返 回 值：已连接的套接字，失败时返回无效对象。
  说    明：连接完成后保持非阻塞模式。
 ***************************************************************************/
TcpSocket TcpSocket::Connect(const std::string& host, std::uint16_t port,
                             int timeoutMs, std::string* error) {
  if (!EnsureWinsock(error)) {
    return TcpSocket();
  }
  addrinfo hints;
  std::memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_protocol = IPPROTO_TCP;

  addrinfo* results = nullptr;
  const std::string service = std::to_string(port);
  const int rc = getaddrinfo(host.c_str(), service.c_str(), &hints, &results);
  if (rc != 0) {
    if (error != nullptr) {
      *error = ErrorMessage("getaddrinfo failed", rc);
    }
    return TcpSocket();
  }

  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
  TcpSocket connected;
  int connectError = 0;
  bool timedOut = false;
  for (addrinfo* entry = results; entry != nullptr && !connected.IsValid();
       entry = entry->ai_next) {
    NativeSocket socket =
        ::socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
    if (socket == kInvalidNative) {
      connectError = LastSocketError();
      continue;
    }
    if (!SetNonBlocking(socket)) {
      connectError = LastSocketError();
      CloseNative(socket);
      continue;
    }
    int result =
        ::connect(socket, entry->ai_addr, static_cast<int>(entry->ai_addrlen));
    // 非阻塞连接完成后仍需检查 SO_ERROR，写就绪也可能代表拒绝连接。
    connectError = result == 0 ? 0 : LastSocketError();
#ifdef _WIN32
    const bool inProgress =
        connectError == WSAEINPROGRESS || connectError == WSAEWOULDBLOCK;
#else
    const bool inProgress = connectError == EINPROGRESS ||
                            connectError == EWOULDBLOCK ||
                            connectError == EAGAIN;
#endif
    if (result != 0 && !inProgress) {
      CloseNative(socket);
      continue;
    }
    if (inProgress) {
      const auto now = std::chrono::steady_clock::now();
      const auto remaining =
          std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now)
              .count();
      if (remaining <= 0 ||
          !WaitNativeWritable(socket, static_cast<int>(remaining))) {
        timedOut = true;
        CloseNative(socket);
        continue;
      }
      int soError = 0;
#ifdef _WIN32
      int length = static_cast<int>(sizeof(soError));
#else
      socklen_t length = sizeof(soError);
#endif
      if (getsockopt(socket, SOL_SOCKET, SO_ERROR,
                     reinterpret_cast<char*>(&soError), &length) != 0) {
        soError = LastSocketError();
      }
      connectError = soError;
      if (soError != 0) {
        CloseNative(socket);
        continue;
      }
    }
    SetNoDelay(socket);
    connected.Close();
    connected.handle_ = static_cast<std::intptr_t>(socket);
    connected.peerClosed_ = false;
  }
  freeaddrinfo(results);
  if (!connected.IsValid() && error != nullptr) {
    *error = timedOut ? "连接超时，请检查局域网和房主地址"
                      : ErrorMessage("连接失败", connectError);
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_WARN, "CTS_NET",
                        "connect %s:%u failed errno=%d timeout=%d",
                        host.c_str(), port, connectError, timedOut);
#endif
  }
  return connected;
}

/***************************************************************************
  函数名称：TcpSocket::Accept
  功    能：尝试接受一个入站连接。
  输入参数：out：接收TCP套接字的输出位置，通过引用传入。
  返 回 值：已接受连接时为 true，没有待处理连接或失败时为 false。
  说    明：成功时通过 out 交付新套接字。
 ***************************************************************************/
bool TcpSocket::Accept(TcpSocket& out) {
  if (!IsValid()) {
    return false;
  }
  const NativeSocket accepted =
      ::accept(static_cast<NativeSocket>(handle_), nullptr, nullptr);
  if (accepted == kInvalidNative) {
    return false;
  }
  if (!SetNonBlocking(accepted)) {
    CloseNative(accepted);
    return false;
  }
  SetNoDelay(accepted);
  out.Close();
  out.handle_ = static_cast<std::intptr_t>(accepted);
  out.peerClosed_ = false;
  return true;
}

/***************************************************************************
  函数名称：TcpSocket::IsValid
  功    能：判断是否有效。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 handle_ != static_cast<std::intptr_t>(kInvalidNative) 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool TcpSocket::IsValid() const {
  return handle_ != static_cast<std::intptr_t>(kInvalidNative);
}

/***************************************************************************
  函数名称：TcpSocket::PeerClosed
  功    能：读取对端关闭。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 peerClosed_。
 ***************************************************************************/
bool TcpSocket::PeerClosed() const { return peerClosed_; }

/***************************************************************************
  函数名称：TcpSocket::LocalPort
  功    能：取得本地端口。
  输入参数：无。
  返 回 值：本地端口。
  说    明：处理过程中调用 IsValid、getsockname、ntohs。
 ***************************************************************************/
std::uint16_t TcpSocket::LocalPort() const {
  if (!IsValid()) {
    return 0;
  }
  sockaddr_in address;
  std::memset(&address, 0, sizeof(address));
#ifdef _WIN32
  int length = static_cast<int>(sizeof(address));
#else
  socklen_t length = sizeof(address);
#endif
  if (getsockname(static_cast<NativeSocket>(handle_),
                  reinterpret_cast<sockaddr*>(&address), &length) != 0) {
    return 0;
  }
  return ntohs(address.sin_port);
}

/***************************************************************************
  函数名称：TcpSocket::Close
  功    能：关闭TCP套接字的通信资源。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 IsValid、CloseNative。
 ***************************************************************************/
void TcpSocket::Close() {
  if (IsValid()) {
    CloseNative(static_cast<NativeSocket>(handle_));
    handle_ = static_cast<std::intptr_t>(kInvalidNative);
  }
}

/***************************************************************************
  函数名称：TcpSocket::Send
  功    能：尝试发送指定缓冲区中的字节。
  输入参数：data：输入字节缓冲区的起始地址；size：输入数据的字节数；
            wouldBlock：标记读写是否需要等待的输出参数。
  返 回 值：实际发送字节数，出错或需等待时为 -1。
  说    明：通过 wouldBlock 区分暂时不可写与实际错误。
 ***************************************************************************/
int TcpSocket::Send(const std::uint8_t* data, std::size_t size,
                    bool* wouldBlock) {
  if (wouldBlock != nullptr) {
    *wouldBlock = false;
  }
  if (!IsValid() || size == 0) {
    return IsValid() ? 0 : -1;
  }
  const int request = static_cast<int>(std::min<std::size_t>(size, 1u << 20));
  // 对端已经关闭时，避免 POSIX 的 SIGPIPE 终止游戏进程。
#ifdef MSG_NOSIGNAL
  constexpr int flags = MSG_NOSIGNAL;
#else
  constexpr int flags = 0;
#endif
  const int sent = ::send(static_cast<NativeSocket>(handle_),
                          reinterpret_cast<const char*>(data), request, flags);
  if (sent < 0) {
    if (wouldBlock != nullptr && WouldBlockError()) {
      *wouldBlock = true;
    }
    return -1;
  }
  return sent;
}

/***************************************************************************
  函数名称：TcpSocket::Receive
  功    能：读取当前可用的 TCP 字节。
  输入参数：buffer：存放字节的缓冲区；capacity：缓冲区容量；wouldBlock：标记读写是否需要等待的输出参数。
  返 回 值：读取字节数，零表示对端关闭，负一表示错误或需要等待。
  说    明：通过 wouldBlock 区分暂时不可读和实际错误。
 ***************************************************************************/
int TcpSocket::Receive(std::uint8_t* buffer, std::size_t capacity,
                       bool* wouldBlock) {
  if (wouldBlock != nullptr) {
    *wouldBlock = false;
  }
  if (!IsValid() || capacity == 0) {
    return -1;
  }
  const int request =
      static_cast<int>(std::min<std::size_t>(capacity, 1u << 20));
  const int received = ::recv(static_cast<NativeSocket>(handle_),
                              reinterpret_cast<char*>(buffer), request, 0);
  if (received == 0) {
    peerClosed_ = true;
    return 0;
  }
  if (received < 0) {
    if (wouldBlock != nullptr && WouldBlockError()) {
      *wouldBlock = true;
    }
    return -1;
  }
  return received;
}

/***************************************************************************
  函数名称：TcpSocket::WaitReadable
  功    能：等待可读。
  输入参数：timeoutMs：等待上限，单位为毫秒。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsValid、FD_ZERO、FD_SET。
 ***************************************************************************/
bool TcpSocket::WaitReadable(int timeoutMs) const {
  if (!IsValid()) {
    return false;
  }
  fd_set readSet;
  FD_ZERO(&readSet);
  FD_SET(static_cast<NativeSocket>(handle_), &readSet);
  timeval timeout;
  timeout.tv_sec = timeoutMs / 1000;
  timeout.tv_usec = (timeoutMs % 1000) * 1000;
#ifdef _WIN32
  const int rc = ::select(0, &readSet, nullptr, nullptr, &timeout);
#else
  const int rc = ::select(static_cast<NativeSocket>(handle_) + 1, &readSet,
                          nullptr, nullptr, &timeout);
#endif
  return rc > 0 && FD_ISSET(static_cast<NativeSocket>(handle_), &readSet);
}

/***************************************************************************
  函数名称：TcpSocket::WaitWritable
  功    能：等待可写。
  输入参数：timeoutMs：等待上限，单位为毫秒。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsValid、FD_ZERO、FD_SET。
 ***************************************************************************/
bool TcpSocket::WaitWritable(int timeoutMs) const {
  if (!IsValid()) {
    return false;
  }
  fd_set writeSet;
  FD_ZERO(&writeSet);
  FD_SET(static_cast<NativeSocket>(handle_), &writeSet);
  timeval timeout;
  timeout.tv_sec = timeoutMs / 1000;
  timeout.tv_usec = (timeoutMs % 1000) * 1000;
#ifdef _WIN32
  const int rc = ::select(0, nullptr, &writeSet, nullptr, &timeout);
#else
  const int rc = ::select(static_cast<NativeSocket>(handle_) + 1, nullptr,
                          &writeSet, nullptr, &timeout);
#endif
  return rc > 0 && FD_ISSET(static_cast<NativeSocket>(handle_), &writeSet);
}

}  // namespace cts::network
