#pragma once

#include <cstdint>
#include <string>

#include "Content/RunStatistics.h"
#include "Core/Contracts/BattleSystem.h"

namespace cts::content {

// Implemented by the application. Observation must never affect the authority.
class ReplayCapture {
 public:
  virtual ~ReplayCapture() = default;
  virtual void Begin(const std::string& runId, const FightStatistics& fight,
                     const battle::BattleSetup& setup) noexcept = 0;
  virtual void Observe(const battle::BattleFrame& frame,
                       const battle::CommandEnvelope* accepted) noexcept = 0;
  // Returns an attempt key only when a complete recording was queued for storage.
  virtual std::uint64_t Complete(battle::BattleOutcome outcome) noexcept = 0;
  // Seals the observed gameplay frames without a battle outcome, if supported.
  // Do not pass an administrative stop frame to Observe.
  virtual std::uint64_t CompleteAbandoned() noexcept { return 0; }
  virtual void Abort() noexcept = 0;
};

}  // namespace cts::content
