#include "Common/OnlineGame.h"

#include "Common/ReplayLocal.h"
#include "Common/RunHistory.h"

namespace cocosthespire {

OnlineGame::OnlineGame()
{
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
