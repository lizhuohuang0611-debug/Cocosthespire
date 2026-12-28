# ***************************************************************************
# 文件名称：CMakeLists.txt
# 功    能：配置桌面端构建、模块依赖及测试入口。
# 调用关系：加载 GameSources.cmake 和各模块的构建文件，按选项启用游戏和测试。
# 说    明：游戏目标要求 Visual Studio 18 2026、MSVC 和 Win32，核心库可单独配置。
# ***************************************************************************
cmake_minimum_required(VERSION 4.2)
include(cmake/GameSources.cmake)
project(CocosTheSpire VERSION ${CTS_GAME_VERSION} LANGUAGES C CXX)
set(CTS_VERSION_LABEL "v${CocosTheSpire_VERSION}")

# 核心库与测试配置
option(CTS_BUILD_GAME
  "Build the Cocos2d-x game application"
  ON
)

include(CTest)

add_subdirectory(Classes/Core)
add_subdirectory(Classes/Content)
add_subdirectory(Classes/Protocol)
add_subdirectory(Classes/Network)
add_subdirectory(Classes/Records)

if(BUILD_TESTING)
  add_subdirectory(tests/core)
  add_subdirectory(tests/protocol)
  add_subdirectory(tests/network)
  add_subdirectory(tests/integration)
endif()

if(NOT CTS_BUILD_GAME)
  return()
endif()

if(NOT CMAKE_GENERATOR STREQUAL "Visual Studio 18 2026"
  OR NOT CMAKE_VS_PLATFORM_NAME STREQUAL "Win32"
  OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "MSVC"
  OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "CocosTheSpire requires Visual Studio 18 2026 with MSVC and -A Win32.")
endif()

set(COCOS2DX_ROOT_PATH "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cocos2d-x"
  CACHE PATH "Path to a Cocos2d-x 4.0 source tree with Win32 dependencies")

if(NOT EXISTS "${COCOS2DX_ROOT_PATH}/cocos/CMakeLists.txt")
  message(FATAL_ERROR
    "Cocos2d-x 4.0 was not found at '${COCOS2DX_ROOT_PATH}'. "
    "Run 'git submodule update --init -- third_party/cocos2d-x' or set COCOS2DX_ROOT_PATH.")
endif()

if(NOT EXISTS "${COCOS2DX_ROOT_PATH}/external/CMakeLists.txt")
  message(FATAL_ERROR
    "Cocos2d-x dependencies are missing at '${COCOS2DX_ROOT_PATH}/external'. "
    "Run 'powershell -NoProfile -ExecutionPolicy Bypass -File scripts/init-cocos-deps.ps1' "
    "for the submodule, or use an external engine directory with dependencies installed.")
endif()

list(PREPEND CMAKE_MODULE_PATH "${COCOS2DX_ROOT_PATH}/cmake/Modules")
set(BUILD_LUA_LIBS OFF)
include(CocosBuildSet)
add_subdirectory("${COCOS2DX_ROOT_PATH}/cocos" "${ENGINE_BINARY_PATH}/cocos/core")

configure_file(Classes/App/ProjectVersion.h.in generated/App/ProjectVersion.h @ONLY)

add_executable(CocosTheSpire WIN32
  ${CTS_GAME_SOURCES} proj.win32/main.cpp
)
target_include_directories(CocosTheSpire PRIVATE Classes "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(CocosTheSpire
  cocos2d
  cts_core
  cts_content
  cts_network
  cts_protocol
  cts_replays
)
set_target_properties(CocosTheSpire PROPERTIES
  OUTPUT_NAME "${PROJECT_NAME}-${CTS_VERSION_LABEL}"
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/CocosTheSpire"
  VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:CocosTheSpire>"
)
cocos_copy_target_dll(CocosTheSpire)

add_custom_target(CocosTheSpireResources
  COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different
  "${CMAKE_CURRENT_SOURCE_DIR}/Resources"
  "$<TARGET_FILE_DIR:CocosTheSpire>/Resources"
  VERBATIM
)
add_dependencies(CocosTheSpire CocosTheSpireResources)

# 发布包名与 EXE、封面共用同一个版本号；不参与默认构建。
add_custom_target(CocosTheSpireRelease
  COMMAND "${CMAKE_COMMAND}"
  "-DGAME_DIR=$<TARGET_FILE_DIR:CocosTheSpire>"
  "-DGAME_EXE=$<TARGET_FILE_NAME:CocosTheSpire>"
  "-DPACKAGE_NAME=${PROJECT_NAME}-${CTS_VERSION_LABEL}"
  "-DOUTPUT_DIR=${CMAKE_BINARY_DIR}"
  -P "${CMAKE_CURRENT_SOURCE_DIR}/scripts/package-release.cmake"
  VERBATIM
)
add_dependencies(CocosTheSpireRelease CocosTheSpire)
