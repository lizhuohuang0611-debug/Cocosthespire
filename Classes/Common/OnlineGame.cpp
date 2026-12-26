#include "Common/OnlineGame.h"

#include "Common/ReplayLocal.h"

namespace cocosthespire {

OnlineGame::OnlineGame()
{
    lobby_.SetReplayRecorderFactory(OpenLocalReplayRecorder);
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
