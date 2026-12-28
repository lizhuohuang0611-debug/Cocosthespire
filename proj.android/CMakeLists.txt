# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：配置 Android 原生游戏共享库。
# 调用关系：Gradle 调用 CMake，链接引擎及核心、内容、网络、协议和回放库。
# 说    明：引擎和游戏代码分别使用 C++11 和 C++17，JNI 入口编入共享库。
# ***************************************************************************
# 安卓入口使用 CMake 3.22，与桌面端共用游戏源码。
cmake_minimum_required(VERSION 3.22)
include(../cmake/GameSources.cmake)
project(CocosTheSpire VERSION ${CTS_GAME_VERSION} LANGUAGES C CXX)

if(NOT ANDROID)
  message(FATAL_ERROR "请通过 Android NDK 工具链构建此目标。")
endif()

set(CTS_VERSION_LABEL "v${PROJECT_VERSION}")
set(COCOS2DX_ROOT_PATH "${CTS_ROOT}/third_party/cocos2d-x" CACHE PATH "Cocos2d-x 4.0")
set(CMAKE_MODULE_PATH "${COCOS2DX_ROOT_PATH}/cmake/Modules")
set(BUILD_LUA_LIBS OFF)
include(CocosBuildSet)
add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos" "${ENGINE_BINARY_PATH}/cocos/core")
add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos/platform/android" "${ENGINE_BINARY_PATH}/cocos/platform")

# 引擎使用 C++11，游戏库和 JNI 入口使用 C++17。
set(CMAKE_CXX_STANDARD 17)
add_subdirectory("${CTS_ROOT}/Classes/Core" core)
add_subdirectory("${CTS_ROOT}/Classes/Content" content)
add_subdirectory("${CTS_ROOT}/Classes/Protocol" protocol)
add_subdirectory("${CTS_ROOT}/Classes/Network" network)
add_subdirectory("${CTS_ROOT}/Classes/Records" records)
configure_file("${CTS_ROOT}/Classes/App/ProjectVersion.h.in" generated/App/ProjectVersion.h @ONLY)

add_library(cocosthespire SHARED ${CTS_GAME_SOURCES} app/jni/main.cpp)
target_compile_options(cocosthespire PRIVATE -frtti -fexceptions -fsigned-char)
target_include_directories(cocosthespire PRIVATE "${CTS_ROOT}/Classes" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(cocosthespire
  -Wl,--whole-archive cpp_android_spec -Wl,--no-whole-archive
  cocos2d cts_core cts_content cts_network cts_protocol cts_replays
)
setup_cocos_app_config(cocosthespire)
