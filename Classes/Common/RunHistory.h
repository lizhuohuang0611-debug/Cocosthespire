#ifndef COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
#define COCOSTHESPIRE_COMMON_RUN_HISTORY_H_

#include <vector>

#include "Content/RunStatistics.h"

namespace cocosthespire {

/// Returns the latest local results, most recently recorded first. Missing or unreadable history returns empty.
std::vector<cts::content::RunStatistics> LoadRunHistory();
/// Records an unassisted terminal result; an already recorded run id is a successful no-op.
bool StoreRunHistory(const cts::content::RunStatistics& statistics);

} // namespace cocosthespire

#endif // COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
