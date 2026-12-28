/***************************************************************************
  文件名称：OnlineGame.cpp
  功    能：实现管理跨场景共享的联机大厅。
  调用关系：AppDelegate、BattleScene、OnlineMapScene 引用本文件的实现，
            主要使用 CCFileUtils、ReplayLocal、RunHistory 中的声明。
  说    明：对应 OnlineGame.h 的接口，文件内辅助逻辑服务于管理跨场景共享的联机大厅。
 ***************************************************************************/
#include "Common/OnlineGame.h"

#if defined(__ANDROID__)
#include "platform/CCFileUtils.h"
#endif

#include "Common/ReplayLocal.h"
#include "Common/RunHistory.h"

namespace cocosthespire {

/***************************************************************************
  函数名称：OnlineGame::OnlineGame
  功    能：初始化 OnlineGame 对象。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 cocos2d::FileUtils::getInstance、lobby_.SetMultiplayerSaveDirectory、lobby_.SetReplayRecorderFactory。
 ***************************************************************************/
OnlineGame::OnlineGame() {
#if defined(__ANDROID__)
  // 引擎通过 Context.getFilesDir() 返回应用私有目录，联机凭证单独存放。
  const auto base = cocos2d::FileUtils::getInstance()->getWritablePath();
  if (!base.empty() && base.front() == '/') {
    lobby_.SetMultiplayerSaveDirectory(base + "/multiplayer");
  }
#endif
  lobby_.SetReplayRecorderFactory(OpenLocalReplayRecorder);
  lobby_.SetTerminalHistorySink(
      [](const auto& stats) { (void)ArchiveTerminalRun(stats); });
}

/***************************************************************************
  函数名称：OnlineGame::Get
  功    能：获取跨场景共享的联机对象。
  输入参数：无。
  返 回 值：共享实例的引用。
  说    明：大厅和联机战斗场景访问同一对象。
 ***************************************************************************/
OnlineGame& OnlineGame::Get() {
  static OnlineGame instance;
  return instance;
}

/***************************************************************************
  函数名称：OnlineGame::Reset
  功    能：结束当前联机流程。
  输入参数：无。
  返 回 值：无。
  说    明：用于返回主菜单或放弃当前联机冒险。
 ***************************************************************************/
void OnlineGame::Reset() { lobby_.CloseAll(); }

}  // namespace cocosthespire
