#include "Common/OnlineGame.h"

#if defined(__ANDROID__)
#include "platform/CCFileUtils.h"
#endif

#include "Common/ReplayLocal.h"
#include "Common/RunHistory.h"

namespace cocosthespire {

OnlineGame::OnlineGame()
{
#if defined(__ANDROID__)
    // 引擎通过 Context.getFilesDir() 返回应用私有目录，联机凭证单独存放。
    const auto base = cocos2d::FileUtils::getInstance()->getWritablePath();
    if (!base.empty() && base.front() == '/')
    {
        lobby_.SetMultiplayerSaveDirectory(base + "/multiplayer");
    }
#endif
    lobby_.SetReplayRecorderFactory(OpenLocalReplayRecorder);
    lobby_.SetTerminalHistorySink([](const auto& stats) { (void)ArchiveTerminalRun(stats); });
}

OnlineGame& OnlineGame::Get()
{
    static OnlineGame instance;
    return instance;
}

void OnlineGame::Reset()
{
    lobby_.CloseAll();
}

}  // namespace cocosthespire
