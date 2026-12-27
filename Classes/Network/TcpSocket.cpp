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

namespace cts::network
{

namespace
{

#ifdef _WIN32
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidNative = INVALID_SOCKET;

bool EnsureWinsock(std::string* error)
{
    static std::once_flag flag;
    static int result = 0;
    std::call_once(flag, []()
    {
        WSADATA data;
        result = WSAStartup(MAKEWORD(2, 2), &data);
    });
    if (result != 0)
    {
        if (error != nullptr)
        {
            *error = "WSAStartup failed: " + std::to_string(result);
        }
        return false;
    }
    return true;
}

bool WouldBlockError()
{
    return WSAGetLastError() == WSAEWOULDBLOCK;
}

int LastSocketError()
{
    return WSAGetLastError();
}

void CloseNative(NativeSocket socket)
{
    closesocket(socket);
}

bool SetNonBlocking(NativeSocket socket)
{
    u_long mode = 1;
    return ioctlsocket(socket, FIONBIO, &mode) == 0;
}

void SetNoDelay(NativeSocket socket)
{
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
using NativeSocket = int;
constexpr NativeSocket kInvalidNative = -1;

bool EnsureWinsock(std::string*)
{
    return true;
}

bool WouldBlockError()
{
    return errno == EWOULDBLOCK || errno == EAGAIN;
}

int LastSocketError()
{
    return errno;
}

void CloseNative(NativeSocket socket)
{
    close(socket);
}

bool SetNonBlocking(NativeSocket socket)
{
    const int flags = fcntl(socket, F_GETFL, 0);
    if (flags < 0)
    {
        return false;
    }
    return fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
}

void SetNoDelay(NativeSocket socket)
{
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

bool WaitNativeWritable(NativeSocket socket, int timeoutMs)
{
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

std::string ErrorMessage(const std::string& prefix, int code)
{
    return prefix + " (code " + std::to_string(code) + ")";
}

} // namespace

TcpSocket::TcpSocket()
    : handle_(static_cast<std::intptr_t>(kInvalidNative)), peerClosed_(false)
{
}

TcpSocket::TcpSocket(std::intptr_t handle)
    : handle_(handle), peerClosed_(false)
{
}

TcpSocket::~TcpSocket()
{
    Close();
}

TcpSocket::TcpSocket(TcpSocket&& other) noexcept
    : handle_(other.handle_), peerClosed_(other.peerClosed_)
{
    other.handle_ = static_cast<std::intptr_t>(kInvalidNative);
    other.peerClosed_ = false;
}

TcpSocket& TcpSocket::operator=(TcpSocket&& other) noexcept
{
    if (this != &other)
    {
        Close();
        handle_ = other.handle_;
        peerClosed_ = other.peerClosed_;
        other.handle_ = static_cast<std::intptr_t>(kInvalidNative);
        other.peerClosed_ = false;
    }
    return *this;
}

TcpSocket TcpSocket::Listen(const std::string& bindAddress, std::uint16_t port,
                            int backlog, std::string* error)
{
    if (!EnsureWinsock(error))
    {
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
    const int rc = getaddrinfo(bindAddress.empty() ? nullptr : bindAddress.c_str(),
                               service.c_str(), &hints, &results);
    if (rc != 0)
    {
        if (error != nullptr)
        {
            *error = ErrorMessage("getaddrinfo failed", rc);
        }
        return TcpSocket();
    }

    NativeSocket socket = kInvalidNative;
    for (addrinfo* entry = results; entry != nullptr; entry = entry->ai_next)
    {
        socket = ::socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
        if (socket == kInvalidNative)
        {
            continue;
        }
        int reuse = 1;
        setsockopt(socket, SOL_SOCKET, SO_REUSEADDR,
                   reinterpret_cast<const char*>(&reuse), sizeof(reuse));
        if (::bind(socket, entry->ai_addr, static_cast<int>(entry->ai_addrlen)) == 0 &&
            ::listen(socket, backlog) == 0)
        {
            break;
        }
        CloseNative(socket);
        socket = kInvalidNative;
    }
    freeaddrinfo(results);

    if (socket == kInvalidNative)
    {
        if (error != nullptr)
        {
            *error = ErrorMessage("listen failed", LastSocketError());
        }
        return TcpSocket();
    }
    if (!SetNonBlocking(socket))
    {
        CloseNative(socket);
        if (error != nullptr)
        {
            *error = ErrorMessage("set non-blocking failed", LastSocketError());
        }
        return TcpSocket();
    }
    return TcpSocket(static_cast<std::intptr_t>(socket));
}

TcpSocket TcpSocket::Connect(const std::string& host, std::uint16_t port,
                             int timeoutMs, std::string* error)
{
    if (!EnsureWinsock(error))
    {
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
    if (rc != 0)
    {
        if (error != nullptr)
        {
            *error = ErrorMessage("getaddrinfo failed", rc);
        }
        return TcpSocket();
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    TcpSocket connected;
    int connectError = 0;
    bool timedOut = false;
    for (addrinfo* entry = results; entry != nullptr && !connected.IsValid(); entry = entry->ai_next)
    {
        NativeSocket socket = ::socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
        if (socket == kInvalidNative)
        {
            connectError = LastSocketError();
            continue;
        }
        if (!SetNonBlocking(socket))
        {
            connectError = LastSocketError();
            CloseNative(socket);
            continue;
        }
        int result = ::connect(socket, entry->ai_addr, static_cast<int>(entry->ai_addrlen));
        // 非阻塞连接完成后仍需检查 SO_ERROR，写就绪也可能代表拒绝连接。
        connectError = result == 0 ? 0 : LastSocketError();
#ifdef _WIN32
        const bool inProgress = connectError == WSAEINPROGRESS || connectError == WSAEWOULDBLOCK;
#else
        const bool inProgress = connectError == EINPROGRESS || connectError == EWOULDBLOCK ||
                                connectError == EAGAIN;
#endif
        if (result != 0 && !inProgress)
        {
            CloseNative(socket);
            continue;
        }
        if (inProgress)
        {
            const auto now = std::chrono::steady_clock::now();
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count();
            if (remaining <= 0 || !WaitNativeWritable(socket, static_cast<int>(remaining)))
            {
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
                           reinterpret_cast<char*>(&soError), &length) != 0)
            {
                soError = LastSocketError();
            }
            connectError = soError;
            if (soError != 0)
            {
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
    if (!connected.IsValid() && error != nullptr)
    {
        *error = timedOut ? "连接超时，请检查局域网和房主地址" :
                           ErrorMessage("连接失败", connectError);
#if defined(__ANDROID__)
        __android_log_print(ANDROID_LOG_WARN, "CTS_NET", "connect %s:%u failed errno=%d timeout=%d",
                            host.c_str(), port, connectError, timedOut);
#endif
    }
    return connected;
}

bool TcpSocket::Accept(TcpSocket& out)
{
    if (!IsValid())
    {
        return false;
    }
    const NativeSocket accepted = ::accept(static_cast<NativeSocket>(handle_), nullptr, nullptr);
    if (accepted == kInvalidNative)
    {
        return false;
    }
    if (!SetNonBlocking(accepted))
    {
        CloseNative(accepted);
        return false;
    }
    SetNoDelay(accepted);
    out.Close();
    out.handle_ = static_cast<std::intptr_t>(accepted);
    out.peerClosed_ = false;
    return true;
}

bool TcpSocket::IsValid() const
{
    return handle_ != static_cast<std::intptr_t>(kInvalidNative);
}

bool TcpSocket::PeerClosed() const
{
    return peerClosed_;
}

std::uint16_t TcpSocket::LocalPort() const
{
    if (!IsValid())
    {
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
                    reinterpret_cast<sockaddr*>(&address), &length) != 0)
    {
        return 0;
    }
    return ntohs(address.sin_port);
}

void TcpSocket::Close()
{
    if (IsValid())
    {
        CloseNative(static_cast<NativeSocket>(handle_));
        handle_ = static_cast<std::intptr_t>(kInvalidNative);
    }
}

int TcpSocket::Send(const std::uint8_t* data, std::size_t size, bool* wouldBlock)
{
    if (wouldBlock != nullptr)
    {
        *wouldBlock = false;
    }
    if (!IsValid() || size == 0)
    {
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
    if (sent < 0)
    {
        if (wouldBlock != nullptr && WouldBlockError())
        {
            *wouldBlock = true;
        }
        return -1;
    }
    return sent;
}

int TcpSocket::Receive(std::uint8_t* buffer, std::size_t capacity, bool* wouldBlock)
{
    if (wouldBlock != nullptr)
    {
        *wouldBlock = false;
    }
    if (!IsValid() || capacity == 0)
    {
        return -1;
    }
    const int request = static_cast<int>(std::min<std::size_t>(capacity, 1u << 20));
    const int received = ::recv(static_cast<NativeSocket>(handle_),
                                reinterpret_cast<char*>(buffer), request, 0);
    if (received == 0)
    {
        peerClosed_ = true;
        return 0;
    }
    if (received < 0)
    {
        if (wouldBlock != nullptr && WouldBlockError())
        {
            *wouldBlock = true;
        }
        return -1;
    }
    return received;
}

bool TcpSocket::WaitReadable(int timeoutMs) const
{
    if (!IsValid())
    {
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
    const int rc = ::select(static_cast<NativeSocket>(handle_) + 1, &readSet, nullptr, nullptr, &timeout);
#endif
    return rc > 0 && FD_ISSET(static_cast<NativeSocket>(handle_), &readSet);
}

bool TcpSocket::WaitWritable(int timeoutMs) const
{
    if (!IsValid())
    {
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
    const int rc = ::select(static_cast<NativeSocket>(handle_) + 1, nullptr, &writeSet, nullptr, &timeout);
#endif
    return rc > 0 && FD_ISSET(static_cast<NativeSocket>(handle_), &writeSet);
}

} // namespace cts::network
