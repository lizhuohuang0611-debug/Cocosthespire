/***************************************************************************
  文件名称：OnlineGame.h
  功    能：保存跨场景存活的联机大厅与战斗会话。
  调用关系：联机大厅场景与联机战斗场景通过单例共享同一个 OnlineLobby。
  说    明：离开联机流程返回主菜单或放弃本局时调用 Reset 关闭全部连接。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_FRAMEWORK_ONLINE_GAME_H_
#define COCOSTHESPIRE_FRAMEWORK_ONLINE_GAME_H_

#include "Network/OnlineLobby.h"

namespace cocosthespire {

class OnlineGame
{
public:
    static OnlineGame& Get();

    cts::network::OnlineLobby& lobby()
    {
        return lobby_;
    }

    void Reset();

private:
    OnlineGame() = default;

    cts::network::OnlineLobby lobby_;
};

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_FRAMEWORK_ONLINE_GAME_H_
