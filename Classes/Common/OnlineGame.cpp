#include "Common/OnlineGame.h"

namespace cocosthespire {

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
