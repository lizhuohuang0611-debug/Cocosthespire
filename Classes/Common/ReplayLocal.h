#pragma once

#include "Records/Replay.h"

namespace cocosthespire {

std::unique_ptr<cts::content::ReplayCapture> OpenLocalReplayRecorder();
cts::records::ReplayLoad LoadLocalReplay(const std::string& runId,
                                         cts::battle::BattleId battle,
                                         std::uint64_t attempt);

}  // namespace cocosthespire
