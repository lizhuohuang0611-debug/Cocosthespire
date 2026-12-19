/***************************************************************************
  文件名称：TcpSocket.h
  功    能：封装跨平台 TCP 套接字（Windows Winsock2 / POSIX），统一使用非阻塞收发。
  调用关系：HostSession 持有监听套接字和访客连接；ClientSession 持有出站连接。
  说    明：所有操作不做阻塞等待；Connect 使用有限超时；套接字仅可移动不可复制。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_TCP_SOCKET_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_TCP_SOCKET_H_

#include <cstddef>
#include <cstdint>
#include <string>

namespace cts::network
{

class TcpSocket
{
public:
    TcpSocket();
    ~TcpSocket();
    TcpSocket(TcpSocket&& other) noexcept;
    TcpSocket& operator=(TcpSocket&& other) noexcept;
    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;

    // 在 bindAddress 上监听。port 为 0 时由系统分配空闲端口，可用 LocalPort 读取。
    static TcpSocket Listen(const std::string& bindAddress, std::uint16_t port,
                            int backlog, std::string* error);

    // 以 timeoutMs 为上限连接远端，返回后套接字保持非阻塞模式。
    static TcpSocket Connect(const std::string& host, std::uint16_t port,
                             int timeoutMs, std::string* error);

    // 非阻塞接受一个连接；没有待处理连接或失败时返回 false。
    bool Accept(TcpSocket& out);

    bool IsValid() const;
    bool PeerClosed() const;
    std::uint16_t LocalPort() const;
    void Close();

    // 返回实际发送字节数；-1 表示错误或需要等待，wouldBlock 区分两者。
    int Send(const std::uint8_t* data, std::size_t size, bool* wouldBlock);

    // 返回读取字节数；0 表示对端关闭；-1 表示需要等待或错误，wouldBlock 区分两者。
    int Receive(std::uint8_t* buffer, std::size_t capacity, bool* wouldBlock);

    bool WaitReadable(int timeoutMs) const;
    bool WaitWritable(int timeoutMs) const;

private:
    explicit TcpSocket(std::intptr_t handle);

    std::intptr_t handle_;
    bool peerClosed_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_TCP_SOCKET_H_
