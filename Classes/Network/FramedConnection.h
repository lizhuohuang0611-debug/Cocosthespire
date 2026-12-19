/***************************************************************************
  文件名称：FramedConnection.h
  功    能：在 TCP 套接字之上提供带发送缓冲和流式解帧的消息收发。
  调用关系：HostSession 与 ClientSession 使用；Protocol 的 FrameDecoder/Codec 完成编解码。
  说    明：Poll 为非阻塞调用，可处理半包、粘包和发送缓冲区部分写入；
            出现帧格式错误时连接被标记为协议错误并关闭。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_FRAMED_CONNECTION_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_FRAMED_CONNECTION_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "Network/TcpSocket.h"
#include "Protocol/Codec.h"
#include "Protocol/WireTypes.h"

namespace cts::network
{

enum class ConnectionPollStatus
{
    Ok,
    Closed,
    ProtocolError,
    IoError
};

class FramedConnection
{
public:
    explicit FramedConnection(TcpSocket socket);
    FramedConnection(FramedConnection&& other) noexcept;
    FramedConnection& operator=(FramedConnection&& other) noexcept;
    FramedConnection(const FramedConnection&) = delete;
    FramedConnection& operator=(const FramedConnection&) = delete;

    // 将消息编码入发送缓冲并立即尝试刷新；失败时返回 false。
    bool Send(const protocol::Message& message);

    // 读取并解析当前可读的消息到 out；不阻塞。
    ConnectionPollStatus Poll(std::vector<protocol::Message>& out);

    void Close();
    bool IsOpen() const;
    bool HasProtocolError() const;
    const std::string& LastError() const;

private:
    bool Flush();
    bool DecodeAvailable(std::vector<protocol::Message>& out);

    TcpSocket socket_;
    protocol::FrameDecoder decoder_;
    std::vector<std::uint8_t> txBuffer_;
    std::size_t txOffset_ = 0;
    bool open_ = false;
    bool peerClosed_ = false;
    bool protocolError_ = false;
    std::string lastError_;
};

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_FRAMED_CONNECTION_H_
