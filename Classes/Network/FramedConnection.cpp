#include "Network/FramedConnection.h"

#include <utility>

namespace cts::network
{

FramedConnection::FramedConnection(TcpSocket socket)
    : socket_(std::move(socket)), open_(socket_.IsValid())
{
}

FramedConnection::FramedConnection(FramedConnection&& other) noexcept
    : socket_(std::move(other.socket_)),
      decoder_(std::move(other.decoder_)),
      txBuffer_(std::move(other.txBuffer_)),
      txOffset_(other.txOffset_),
      open_(other.open_),
      peerClosed_(other.peerClosed_),
      protocolError_(other.protocolError_),
      lastError_(std::move(other.lastError_))
{
    other.open_ = false;
}

FramedConnection& FramedConnection::operator=(FramedConnection&& other) noexcept
{
    if (this != &other)
    {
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

bool FramedConnection::Send(const protocol::Message& message)
{
    if (!open_)
    {
        return false;
    }
    const std::vector<std::uint8_t> bytes = protocol::EncodeMessage(message);
    if (bytes.empty())
    {
        lastError_ = "cannot encode message";
        return false;
    }
    txBuffer_.insert(txBuffer_.end(), bytes.begin(), bytes.end());
    return Flush();
}

bool FramedConnection::Flush()
{
    while (IsOpen() && txOffset_ < txBuffer_.size())
    {
        bool wouldBlock = false;
        const int sent = socket_.Send(txBuffer_.data() + txOffset_, txBuffer_.size() - txOffset_, &wouldBlock);
        if (sent > 0)
        {
            txOffset_ += static_cast<std::size_t>(sent);
            continue;
        }
        if (wouldBlock)
        {
            break;
        }
        lastError_ = "socket send failed";
        open_ = false;
        socket_.Close();
        return false;
    }
    if (txOffset_ == txBuffer_.size())
    {
        txBuffer_.clear();
        txOffset_ = 0;
    }
    else if (txOffset_ > 8192)
    {
        txBuffer_.erase(txBuffer_.begin(), txBuffer_.begin() + static_cast<std::ptrdiff_t>(txOffset_));
        txOffset_ = 0;
    }
    return IsOpen();
}

bool FramedConnection::DecodeAvailable(std::vector<protocol::Message>& out)
{
    while (true)
    {
        protocol::FrameHeader header;
        std::vector<std::uint8_t> payload;
        const protocol::FrameStatus status = decoder_.Next(&header, &payload);
        if (status == protocol::FrameStatus::NeedMore)
        {
            return true;
        }
        if (status != protocol::FrameStatus::Ok)
        {
            protocolError_ = true;
            lastError_ = status == protocol::FrameStatus::UnsupportedVersion
                ? "unsupported protocol version" : "invalid frame header or payload length";
            open_ = false;
            socket_.Close();
            return false;
        }
        protocol::Message message;
        const protocol::DecodeStatus decoded =
            protocol::DecodeMessage(header.type, payload.data(), payload.size(), message);
        if (decoded != protocol::DecodeStatus::Ok)
        {
            protocolError_ = true;
            lastError_ = "invalid message payload";
            open_ = false;
            socket_.Close();
            return false;
        }
        out.push_back(std::move(message));
    }
}

ConnectionPollStatus FramedConnection::Poll(std::vector<protocol::Message>& out)
{
    if (protocolError_)
    {
        return ConnectionPollStatus::ProtocolError;
    }
    if (!open_)
    {
        return ConnectionPollStatus::Closed;
    }
    Flush();
    if (!open_)
    {
        return ConnectionPollStatus::IoError;
    }

    std::uint8_t buffer[4096];
    bool ioFailed = false;
    while (true)
    {
        bool wouldBlock = false;
        const int received = socket_.Receive(buffer, sizeof(buffer), &wouldBlock);
        if (received > 0)
        {
            decoder_.Append(buffer, static_cast<std::size_t>(received));
            if (!DecodeAvailable(out))
            {
                return ConnectionPollStatus::ProtocolError;
            }
            continue;
        }
        if (received == 0)
        {
            peerClosed_ = true;
            break;
        }
        if (wouldBlock)
        {
            break;
        }
        ioFailed = true;
        lastError_ = "socket receive failed";
        break;
    }

    if (protocolError_)
    {
        return ConnectionPollStatus::ProtocolError;
    }
    if (peerClosed_ || ioFailed)
    {
        open_ = false;
        socket_.Close();
        return ioFailed ? ConnectionPollStatus::IoError : ConnectionPollStatus::Closed;
    }
    return ConnectionPollStatus::Ok;
}

void FramedConnection::Close()
{
    open_ = false;
    socket_.Close();
}

bool FramedConnection::IsOpen() const
{
    return open_;
}

bool FramedConnection::HasProtocolError() const
{
    return protocolError_;
}

const std::string& FramedConnection::LastError() const
{
    return lastError_;
}

} // namespace cts::network
