/***************************************************************************
  文件名称：UdpSocket.h
  功    能：IPv4 UDP 套接字 RAII 封装与本地网卡地址/广播地址枚举。
  调用关系：RoomDiscoveryHost / RoomDiscoveryClient 持有并使用；
            测试可单独绑定套接字发送或接收发现报文。
  说    明：仅支持 IPv4；所有收发非阻塞；不设置地址复用，固定发现端口被占用时
            第二个房主会明确启动失败。普通无数据读取通过 wouldBlock 区分，不视为错误。
***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_UDP_SOCKET_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_UDP_SOCKET_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace cts::network
{

/***************************************************************************
  类型名称：UdpSocket
  功    能：管理 IPv4 UDP 套接字句柄的非阻塞收发与自动关闭。
  说    明：仅可移动不可复制；Windows 使用 Winsock2，POSIX 使用标准 BSD 套接字。
***************************************************************************/
class UdpSocket
{
public:
    UdpSocket();
    ~UdpSocket();
    UdpSocket(UdpSocket&& other) noexcept;
    UdpSocket& operator=(UdpSocket&& other) noexcept;
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    /***************************************************************************
      函数名称：Bind
      功    能：创建并绑定 IPv4 UDP 套接字，设置为非阻塞模式。
      输入参数：bindAddress：IPv4 地址，空串表示 INADDR_ANY；port：端口，0 表示临时端口；
                enableBroadcast：是否开启 SO_BROADCAST；error：失败原因输出，可为空。
      返 回 值：有效套接字对象；失败时对象 IsValid() 为 false。
      说    明：不设置 SO_REUSEADDR，固定端口冲突时会明确失败。
    ***************************************************************************/
    static UdpSocket Bind(const std::string& bindAddress, std::uint16_t port,
                          bool enableBroadcast, std::string* error);

    bool IsValid() const;
    std::uint16_t LocalPort() const;
    void Close();

    /***************************************************************************
      函数名称：SendTo
      功    能：向指定 IPv4 地址和端口发送一个 UDP 数据报。
      输入参数：address/port：目标端点；data/size 或 data：报文内容；wouldBlock：是否因缓冲区满未发送。
      返 回 值：实际发送字节数，-1 表示失败或 wouldBlock。
      说    明：地址非法、端口为 0、空报文或套接字无效时直接返回 -1。
    ***************************************************************************/
    int SendTo(const std::string& address, std::uint16_t port, const std::uint8_t* data,
               std::size_t size, bool* wouldBlock);
    int SendTo(const std::string& address, std::uint16_t port,
               const std::vector<std::uint8_t>& data, bool* wouldBlock);

    /***************************************************************************
      函数名称：ReceiveFrom
      功    能：非阻塞接收一个数据报并返回实际来源 IPv4 地址与端口。
      输入参数：buffer/capacity：接收缓冲区；sourceAddress/sourcePort：来源输出；
                wouldBlock：无数据可读时为 true。
      返 回 值：非负为接收字节数（0 表示空数据报），-1 表示无数据或错误。
      说    明：wouldBlock 为 true 属正常轮询结果，不应视为错误。
    ***************************************************************************/
    int ReceiveFrom(std::uint8_t* buffer, std::size_t capacity, std::string* sourceAddress,
                    std::uint16_t* sourcePort, bool* wouldBlock);

private:
    explicit UdpSocket(std::intptr_t handle);

    std::intptr_t handle_;
};

/***************************************************************************
  函数名称：ListLocalIPv4Addresses
  功    能：枚举当前启用网卡的非回环 IPv4 本机地址（去重）。
  输入参数：无。
  返 回 值：可用地址列表；枚举失败或无可用网卡时为空。
  说    明：不包含 127.0.0.1；用于房主界面展示可连接的局域网地址。
***************************************************************************/
std::vector<std::string> ListLocalIPv4Addresses();

/***************************************************************************
  函数名称：ListIPv4BroadcastAddresses
  功    能：列出受限广播地址与各启用网卡按掩码计算的子网定向广播地址。
  输入参数：无。
  返 回 值：首项固定为 255.255.255.255，其后为去重的定向广播地址。
  说    明：不进行网段逐个 IP 扫描，仅用于发送发现查询。
***************************************************************************/
std::vector<std::string> ListIPv4BroadcastAddresses();

} // namespace cts::network

#endif // COCOSTHESPIRE_CLASSES_NETWORK_UDP_SOCKET_H_
