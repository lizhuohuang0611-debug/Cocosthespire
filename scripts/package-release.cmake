# ***************************************************************************
# 文件名称：package-release.cmake
# 功    能：将已构建的应用、动态库和资源归档为 Win32 ZIP。
# 调用关系：CocosTheSpireRelease 目标传入程序和输出目录等参数。
# 说    明：先检查目标文件是否存在，再在独立暂存目录中组织内容。
# ***************************************************************************
# 把已构建的游戏打成带版本号的 ZIP；由 CocosTheSpireRelease 目标调用。
# 参数：GAME_DIR（EXE 所在目录）、GAME_EXE、PACKAGE_NAME、OUTPUT_DIR。
set(archive "${OUTPUT_DIR}/${PACKAGE_NAME}-Win32.zip")
if(EXISTS "${archive}")
  message(FATAL_ERROR "发布包已存在，不覆盖：${archive}")
endif()

set(staging "${OUTPUT_DIR}/release-staging")
file(REMOVE_RECURSE "${staging}")
file(MAKE_DIRECTORY "${staging}/${PACKAGE_NAME}")
file(GLOB libraries "${GAME_DIR}/*.dll")
file(COPY "${GAME_DIR}/${GAME_EXE}" ${libraries} "${GAME_DIR}/Resources"
     DESTINATION "${staging}/${PACKAGE_NAME}")

execute_process(
  COMMAND "${CMAKE_COMMAND}" -E tar cf "${archive}" --format=zip "${PACKAGE_NAME}"
  WORKING_DIRECTORY "${staging}"
  COMMAND_ERROR_IS_FATAL ANY
)
message(STATUS "发布包：${archive}")
