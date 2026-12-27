#ifndef COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
#define COCOSTHESPIRE_COMMON_RUN_HISTORY_H_

#include <vector>

#include "Content/RunStatistics.h"

namespace cocosthespire {

/// Returns up to 100 local results. Missing or unreadable files are skipped independently.
/// Recording order is preserved per file; the next result from each file is compared by start
/// time. If both files contain an id, the victory/defeat takes precedence.
std::vector<cts::content::RunStatistics> LoadRunHistory();
/// Records an unassisted terminal result in its local history file. Within that file, an already
/// recorded run id is a successful no-op except for missing replay references on a matching result.
/// Does not queue failures.
bool StoreRunHistory(const cts::content::RunStatistics& statistics);
/// Called with the authoritative result at run completion or abandonment. Returns true if that
/// result was recorded, already present, or ineligible. Failed writes are retained in separate
/// process-local queues (the newest 100 distinct run ids per file) for retry.
bool ArchiveTerminalRun(const cts::content::RunStatistics& statistics) noexcept;
/// Tries to persist all pending results; returns true only if none remain.
bool RetryPendingRunHistory() noexcept;
bool HasPendingRunHistory() noexcept;

} // namespace cocosthespire

#endif // COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
