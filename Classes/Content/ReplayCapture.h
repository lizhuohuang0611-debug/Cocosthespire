#pragma once

#include <cstdint>
#include <string>

#include "Content/RunStatistics.h"
#include "Core/Contracts/BattleSystem.h"

namespace cts::content {

// 由应用层实现，观察过程不得改变权威状态。
class ReplayCapture {
 public:
  virtual ~ReplayCapture() = default;
  virtual void Begin(const std::string& runId, const FightStatistics& fight,
                     const battle::BattleSetup& setup) noexcept = 0;
  virtual void Observe(const battle::BattleFrame& frame,
                       const battle::CommandEnvelope* accepted) noexcept = 0;
  // 完整录像进入存储队列后才返回尝试标识。
  virtual std::uint64_t Complete(battle::BattleOutcome outcome) noexcept = 0;
  // 若支持，封存已观察到的游戏帧，不附带战斗结果。
  // 管理性停止帧不得传入 Observe。
  virtual std::uint64_t CompleteAbandoned() noexcept { return 0; }
  virtual void Abort() noexcept = 0;
};

}  // namespace cts::content
