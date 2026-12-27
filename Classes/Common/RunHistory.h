#ifndef COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
#define COCOSTHESPIRE_COMMON_RUN_HISTORY_H_

#include <vector>

#include "Content/RunStatistics.h"

namespace cocosthespire {

/// Returns the latest local results, most recently recorded first. Missing or unreadable history returns empty.
std::vector<cts::content::RunStatistics> LoadRunHistory();
/// Records an unassisted terminal result; an already recorded run id is a successful no-op,
/// except for adding missing local replay references to a matching result. Does not queue failures.
bool StoreRunHistory(const cts::content::RunStatistics& statistics);
/// Called with the authoritative result at run completion. Returns true if recorded, already
/// present, or ineligible. Failed writes of eligible results are kept in a bounded process-local
/// queue (the newest 100 distinct run ids) and can be retried without the original run object.
bool ArchiveTerminalRun(const cts::content::RunStatistics& statistics) noexcept;
/// Tries to persist all pending results; returns true only if none remain.
bool RetryPendingRunHistory() noexcept;
bool HasPendingRunHistory() noexcept;

} // namespace cocosthespire

#endif // COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
