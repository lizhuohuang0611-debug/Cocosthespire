/***************************************************************************
  文件名称：FramedConnection.cpp
  功    能：实现在 TCP 连接上缓存待发字节并解析消息帧。
  调用关系：ClientSession、HostSession、OnlineBattleClient 引用本文件的实现。
  说    明：对应 FramedConnection.h 的接口，
            文件内辅助逻辑服务于在 TCP 连接上缓存待发字节并解析消息帧。
 ***************************************************************************/
#include "Network/FramedConnection.h"

#include <utility>

namespace cts::network {

/***************************************************************************
  函数名称：FramedConnection::FramedConnection
  功    能：初始化 FramedConnection 对象，接收套接字。
  输入参数：socket：本次连接使用的套接字。
  返 回 值：无。
  说    明：由 FramedConnection 提供，使用当前实例的状态。
 ***************************************************************************/
FramedConnection::FramedConnection(TcpSocket socket)
    : socket_(std::move(socket)), open_(socket_.IsValid()) {}

/***************************************************************************
  函数名称：FramedConnection::FramedConnection
  功    能：初始化 FramedConnection 对象，接收其他。
  输入参数：other：参与操作的另一个对象，允许移走其内容。
  返 回 值：无。
  说    明：由 FramedConnection 提供，使用当前实例的状态。
 ***************************************************************************/
FramedConnection::FramedConnection(FramedConnection&& other) noexcept
    : socket_(std::move(other.socket_)),
      decoder_(std::move(other.decoder_)),
      txBuffer_(std::move(other.txBuffer_)),
      txOffset_(other.txOffset_),
      open_(other.open_),
      peerClosed_(other.peerClosed_),
      protocolError_(other.protocolError_),
      lastError_(std::move(other.lastError_)) {
  other.open_ = false;
}

/***************************************************************************
  函数名称：FramedConnection::operator=
  功    能：将右侧对象的状态赋给当前对象。
  输入参数：other：参与操作的另一个对象，允许移走其内容。
  返 回 值：当前对象的引用。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
FramedConnection& FramedConnection::operator=(
    FramedConnection&& other) noexcept {
  if (this != &other) {
    socket_ = std::move(other.socket_);
    decoder_ = std::move(other.decoder_);
    txBuffer_ = std::move(other.txBuffer_);
    txOffset_ = other.txOffset_;
    open_ = other.open_;
    peerClosed_ = other.peerClosed_;
    protocolError_ = other.protocolError_;
    lastError_ = std::move(other.lastError_);
    other.open_ = false;
  }
  return *this;
}

/***************************************************************************
  函数名称：FramedConnection::Send
  功    能：将消息编码后加入发送缓冲区。
  输入参数：message：错误提示或待处理的消息。
  返 回 值：接受消息并刷新成功时为 true，错误时为 false。
  说    明：部分写入时保留待发送的字节。
 ***************************************************************************/
bool FramedConnection::Send(const protocol::Message& message) {
  if (!open_) {
    return false;
  }
  const std::vector<std::uint8_t> bytes = protocol::EncodeMessage(message);
  if (bytes.empty()) {
    lastError_ = "cannot encode message";
    return false;
  }
  txBuffer_.insert(txBuffer_.end(), bytes.begin(), bytes.end());
  return Flush();
}

/***************************************************************************
  函数名称：FramedConnection::Flush
  功    能：刷新。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 IsOpen、socket_.Send、socket_.Close。
 ***************************************************************************/
bool FramedConnection::Flush() {
  while (IsOpen() && txOffset_ < txBuffer_.size()) {
    bool wouldBlock = false;
    const int sent = socket_.Send(txBuffer_.data() + txOffset_,
                                  txBuffer_.size() - txOffset_, &wouldBlock);
    if (sent > 0) {
      txOffset_ += static_cast<std::size_t>(sent);
      continue;
    }
    if (wouldBlock) {
      break;
    }
    lastError_ = "socket send failed";
    open_ = false;
    socket_.Close();
    return false;
  }
  if (txOffset_ == txBuffer_.size()) {
    txBuffer_.clear();
    txOffset_ = 0;
  } else if (txOffset_ > 8192) {
    txBuffer_.erase(txBuffer_.begin(),
                    txBuffer_.begin() + static_cast<std::ptrdiff_t>(txOffset_));
    txOffset_ = 0;
  }
  return IsOpen();
}

/***************************************************************************
  函数名称：FramedConnection::DecodeAvailable
  功    能：计算标志中的解码可用。
  输入参数：out：接收协议消息列表的输出位置，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 decoder_.Next、socket_.Close、protocol::DecodeMessage。
 ***************************************************************************/
bool FramedConnection::DecodeAvailable(std::vector<protocol::Message>& out) {
  while (true) {
    protocol::FrameHeader header;
    std::vector<std::uint8_t> payload;
    const protocol::FrameStatus status = decoder_.Next(&header, &payload);
    if (status == protocol::FrameStatus::NeedMore) {
      return true;
    }
    if (status != protocol::FrameStatus::Ok) {
      protocolError_ = true;
      lastError_ = status == protocol::FrameStatus::UnsupportedVersion
                       ? "unsupported protocol version"
                       : "invalid frame header or payload length";
      open_ = false;
      socket_.Close();
      return false;
    }
    protocol::Message message;
    const protocol::DecodeStatus decoded = protocol::DecodeMessage(
        header.type, payload.data(), payload.size(), message);
    if (decoded != protocol::DecodeStatus::Ok) {
      protocolError_ = true;
      lastError_ = "invalid message payload";
      open_ = false;
      socket_.Close();
      return false;
    }
    out.push_back(std::move(message));
  }
}

/***************************************************************************
  函数名称：FramedConnection::Poll
  功    能：读取当前可用字节并解析消息。
  输入参数：out：接收协议消息列表的输出位置，通过引用传入。
  返 回 值：连接轮询状态。
  说    明：通过 out 返回已解码的消息，未完成的帧留到下一次轮询。
 ***************************************************************************/
ConnectionPollStatus FramedConnection::Poll(
    std::vector<protocol::Message>& out) {
  if (protocolError_) {
    return ConnectionPollStatus::ProtocolError;
  }
  if (!open_) {
    return ConnectionPollStatus::Closed;
  }
  Flush();
  if (!open_) {
    return ConnectionPollStatus::IoError;
  }

  std::uint8_t buffer[4096];
  bool ioFailed = false;
  while (true) {
    bool wouldBlock = false;
    const int received = socket_.Receive(buffer, sizeof(buffer), &wouldBlock);
    if (received > 0) {
      decoder_.Append(buffer, static_cast<std::size_t>(received));
      if (!DecodeAvailable(out)) {
        return ConnectionPollStatus::ProtocolError;
      }
      continue;
    }
    if (received == 0) {
      peerClosed_ = true;
      break;
    }
    if (wouldBlock) {
      break;
    }
    ioFailed = true;
    lastError_ = "socket receive failed";
    break;
  }

  if (protocolError_) {
    return ConnectionPollStatus::ProtocolError;
  }
  if (peerClosed_ || ioFailed) {
    open_ = false;
    socket_.Close();
    return ioFailed ? ConnectionPollStatus::IoError
                    : ConnectionPollStatus::Closed;
  }
  return ConnectionPollStatus::Ok;
}

/***************************************************************************
  函数名称：FramedConnection::Close
  功    能：关闭分帧连接的通信资源。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 socket_.Close。
 ***************************************************************************/
void FramedConnection::Close() {
  open_ = false;
  socket_.Close();
}

/***************************************************************************
  函数名称：FramedConnection::IsOpen
  功    能：计算标志中的读取打开。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 open_。
 ***************************************************************************/
bool FramedConnection::IsOpen() const { return open_; }

/***************************************************************************
  函数名称：FramedConnection::HasProtocolError
  功    能：读取协议错误。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：直接访问成员 protocolError_。
 ***************************************************************************/
bool FramedConnection::HasProtocolError() const { return protocolError_; }

/***************************************************************************
  函数名称：FramedConnection::LastError
  功    能：读取上一次错误。
  输入参数：无。
  返 回 值：上一次错误对应的文本的引用。
  说    明：直接访问成员 lastError_。
 ***************************************************************************/
const std::string& FramedConnection::LastError() const { return lastError_; }

}  // namespace cts::network
