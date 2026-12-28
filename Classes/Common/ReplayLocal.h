/***************************************************************************
  文件名称：ReplayLocal.h
  功    能：声明用于组织本机回放路径和录制入口的接口和数据类型。
  调用关系：AdventureSave、GameSession、OnlineGame 引用本文件的声明，
            主要使用 Replay 中的声明。
  说    明：具体实现位于 ReplayLocal.cpp，调用方通过本文件使用应用公共层接口。
 ***************************************************************************/
#pragma once

#include "Records/Replay.h"

namespace cocosthespire {

/***************************************************************************
  函数名称：OpenLocalReplayRecorder
  功    能：打开本地回放录制器。
  输入参数：无。
  返 回 值：由调用方独占的回放录制器对象。
  说    明：用于应用公共层中的组织本机回放路径和录制入口。
 ***************************************************************************/
std::unique_ptr<cts::content::ReplayCapture> OpenLocalReplayRecorder();
/***************************************************************************
  函数名称：LoadLocalReplay
  功    能：读取本地回放。
  输入参数：runId：本局冒险编号；battle：战斗场次；attempt：本场战斗的尝试编号。
  返 回 值：记录回放读取。
  说    明：用于应用公共层中的组织本机回放路径和录制入口。
 ***************************************************************************/
cts::records::ReplayLoad LoadLocalReplay(const std::string& runId,
                                         cts::battle::BattleId battle,
                                         std::uint64_t attempt);

}  // namespace cocosthespire
