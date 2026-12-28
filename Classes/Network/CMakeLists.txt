# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：配置网络库及平台通信依赖。
# 调用关系：cts_network 链接协议、核心和内容库。
# 说    明：房间发现、连接和联机冒险统一编入静态库。
# ***************************************************************************
# 构建通信模块静态库：TCP 连接、房间状态机、房主/访客会话和同步跟踪器。
add_library(cts_network STATIC
  TcpSocket.h
  TcpSocket.cpp
  FramedConnection.h
  FramedConnection.cpp
  RoomStateMachine.h
  RoomStateMachine.cpp
  BattleCore.h
  BattleSyncTracker.h
  BattleSyncTracker.cpp
  ClientSession.h
  ClientSession.cpp
  HostSession.h
  HostSession.cpp
  ProtocolConversions.h
  ProtocolConversions.cpp
  BattleCoreAdapter.h
  BattleCoreAdapter.cpp
  OnlineBattleClient.h
  OnlineBattleClient.cpp
  HostAdventure.h
  HostAdventure.cpp
  AdventureRunHost.h
  AdventureRunHost.cpp
  UdpSocket.h
  UdpSocket.cpp
  RoomDiscovery.h
  RoomDiscovery.cpp
  OnlineAdventure.h
  OnlineAdventure.cpp
  OnlineLobby.h
  OnlineLobby.cpp
  ReconnectCredential.h
  ReconnectCredential.cpp
  OnlineSessionSave.h
  OnlineSessionSave.cpp
)

target_include_directories(cts_network PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/.."
)
target_link_libraries(cts_network PUBLIC cts_protocol cts_core cts_content)
if(WIN32)
  target_link_libraries(cts_network PUBLIC ws2_32 iphlpapi bcrypt)
endif()

target_compile_features(cts_network PUBLIC cxx_std_17)
set_target_properties(cts_network PROPERTIES CXX_EXTENSIONS OFF)

if(MSVC)
  target_compile_options(cts_network PUBLIC /utf-8)
  target_compile_options(cts_network PRIVATE /W4)
else()
  target_compile_options(cts_network PRIVATE -Wall -Wextra -Wpedantic)
endif()
