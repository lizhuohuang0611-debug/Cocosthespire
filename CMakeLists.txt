cmake_minimum_required(VERSION 4.2)
project(CocosTheSpire VERSION 0.3.5 LANGUAGES C CXX)
set(CTS_VERSION_LABEL "v${CocosTheSpire_VERSION}")

# Core and test configuration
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
    Classes/App/AppDelegate.cpp
    Classes/App/AppDelegate.h
    Classes/Audio/MusicManager.cpp
    Classes/Audio/MusicManager.h
    Classes/Common/AdventureSave.cpp
    Classes/Common/AdventureSave.h
    Classes/Common/BattleApi.h
    Classes/Common/BattleFacadeAdapter.cpp
    Classes/Common/BattleFacadeAdapter.h
    Classes/Common/BattleViewState.h
    Classes/Common/BossTestConfig.h
    Classes/Common/Constants.h
    Classes/Common/Display.cpp
    Classes/Common/Display.h
    Classes/Common/GameSession.cpp
    Classes/Common/GameSession.h
    Classes/Common/GameTypes.h
    Classes/Common/IBattleFacade.h
    Classes/Common/IBattleViewClient.h
    Classes/Common/OnlineGame.cpp
    Classes/Common/OnlineGame.h
    Classes/Common/RelicInfo.h
    Classes/Common/ReplayLocal.cpp
    Classes/Common/ReplayLocal.h
    Classes/Common/RunHistory.cpp
    Classes/Common/RunHistory.h
    Classes/Common/SceneRouter.cpp
    Classes/Common/SceneRouter.h
    Classes/Common/TutorialController.cpp
    Classes/Common/TutorialController.h
    Classes/Common/TutorialRunContext.h
    Classes/Common/TutorialScenario.h
    Classes/Common/UiRandom.h
    Classes/Integration/AdventureBattleView.cpp
    Classes/Integration/AdventureBattleView.h
    Classes/Integration/LocalBattleView.cpp
    Classes/Integration/LocalBattleView.h
    Classes/Integration/OnlineBattleView.cpp
    Classes/Integration/OnlineBattleView.h
    Classes/Integration/TestContent.h
    Classes/Mock/MockBattleClient.cpp
    Classes/Mock/MockBattleClient.h
    Classes/Mock/MockBattleFacade.cpp
    Classes/Mock/MockBattleFacade.h
    Classes/Mock/MockContent.cpp
    Classes/Mock/MockContent.h
    Classes/Scenes/BattleScene.cpp
    Classes/Scenes/BattleScene.h
    Classes/Scenes/BossTestScene.cpp
    Classes/Scenes/CardLibraryScene.cpp
    Classes/Scenes/CharacterSelectScene.cpp
    Classes/Scenes/MainMenuScene.cpp
    Classes/Scenes/MapScene.cpp
    Classes/Scenes/OnlineMapScene.cpp
    Classes/Scenes/OnlineScene.cpp
    Classes/Scenes/ResultScene.cpp
    Classes/Scenes/RewardScene.cpp
    Classes/Scenes/Scenes.h
    Classes/Scenes/TutorialDemos.h
    Classes/Scenes/TutorialCombatDemo.cpp
    Classes/Scenes/TutorialRouteDemo.cpp
    Classes/UI/BattleArt.h
    Classes/UI/BattleLogView.cpp
    Classes/UI/BattleLogView.h
    Classes/UI/BattleMapPreview.cpp
    Classes/UI/BattleMapPreview.h
    Classes/UI/CardLibraryData.cpp
    Classes/UI/CardLibraryData.h
    Classes/UI/CardView.cpp
    Classes/UI/CardView.h
    Classes/UI/CustomDeckBuilder.cpp
    Classes/UI/CustomDeckBuilder.h
    Classes/UI/EnergyOrb.cpp
    Classes/UI/EnergyOrb.h
    Classes/UI/HandLayout.cpp
    Classes/UI/HandLayout.h
    Classes/UI/HealthBar.cpp
    Classes/UI/HealthBar.h
    Classes/UI/RelicBar.cpp
    Classes/UI/RelicBar.h
    Classes/UI/PotionBar.cpp
    Classes/UI/PotionBar.h
    Classes/UI/IntentBadge.cpp
    Classes/UI/IntentBadge.h
    Classes/UI/ReplayPlayer.cpp
    Classes/UI/RunRecap.cpp
    Classes/UI/RunRecap.h
    Classes/UI/StatusRow.cpp
    Classes/UI/StatusRow.h
    Classes/UI/Theme.cpp
    Classes/UI/Theme.h
    Classes/UI/Toast.cpp
    Classes/UI/Toast.h
    Classes/UI/TutorialOverlay.cpp
    Classes/UI/TutorialOverlay.h
    proj.win32/main.cpp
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
