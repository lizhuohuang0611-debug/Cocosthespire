# CocosTheSpire · 网络通信与联机协作

**李欣桐** · `feature/d-network` · [分支提交记录](https://github.com/lizhuohuang0611-debug/Cocosthespire/commits/feature/d-network/)

负责通信协议、局域网房间发现、双人大厅、指令传输与状态同步，并参与主菜单和战斗界面设计。该分支保留了联机大厅与房主冒险管理的开发阶段。

## 两名玩家如何进入同一场战斗

1. [RoomDiscovery.cpp](Classes/Network/RoomDiscovery.cpp)　通过 UDP 搜索局域网房间。访客也可按房主地址、TCP 端口和房间号手动加入。
2. [OnlineLobby.cpp](Classes/Network/OnlineLobby.cpp)　管理建房、加入、准备和连接状态，为联机大厅提供操作入口。
3. [Codec.cpp](Classes/Protocol/Codec.cpp)　在 TCP 字节流与游戏消息之间转换，校验帧头、版本和负载长度。
4. [AdventureRunHost.cpp](Classes/Network/AdventureRunHost.cpp)　由房主维护冒险进度，组织战斗入场和奖励写回。恢复房间战斗时使用新的战斗编号，隔离旧指令。

## 验证与阅读

先看[协议测试](tests/protocol/ProtocolCodecTests.cpp)和[大厅回环测试](tests/integration/OnlineLobbyTests.cpp)，再看[冒险联机测试](tests/integration/AdventureRunOnlineTests.cpp)。后续的[整局联机](https://github.com/lizhuohuang0611-debug/Cocosthespire/blob/main/Classes/Network/OnlineAdventure.cpp)与[重连存档](https://github.com/lizhuohuang0611-debug/Cocosthespire/blob/main/Classes/Network/OnlineSessionSave.cpp)见主线。

## 代表提交

- [`2b8670a`](https://github.com/lizhuohuang0611-debug/Cocosthespire/commit/2b8670a72d78fe22a80f08222cf1593356d38697) feat(network): add UDP LAN room discovery and TCP join integration
- [`8436085`](https://github.com/lizhuohuang0611-debug/Cocosthespire/commit/84360854c325377a035fbe103e22108c93260c97) feat(network): host adventure authority, protocol v5 tests and online lobby
- [`5d4b1f9`](https://github.com/lizhuohuang0611-debug/Cocosthespire/commit/5d4b1f906bea74af8f44913891cbaf956ea3f47f) feat(ui): D 的 UI 设计补充

[项目首页与运行说明](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/main) · [团队集成分支](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/develop)
