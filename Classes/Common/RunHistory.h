#ifndef COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
#define COCOSTHESPIRE_COMMON_RUN_HISTORY_H_

#include <vector>

#include "Content/RunStatistics.h"

namespace cocosthespire {

/// 最多返回 100 条本地结果，分别跳过缺失或不可读的文件。
/// 各文件内按记录顺序读取，跨文件按开始时间归并。同一局优先保留胜负记录。
std::vector<cts::content::RunStatistics> LoadRunHistory();
/// 直接写入本地终局记录。重复局号只为相同结果补齐回放引用，写入失败不入队。
bool StoreRunHistory(const cts::content::RunStatistics& statistics);
/// 在完成或放弃冒险时传入权威结果。已记录、已存在或无需记录时返回真。失败项按文件在进程内排队，各保留最近 100 个不同局号。
bool ArchiveTerminalRun(const cts::content::RunStatistics& statistics) noexcept;
/// 尝试写入所有待处理结果，队列全部清空才返回真。
bool RetryPendingRunHistory() noexcept;
bool HasPendingRunHistory() noexcept;

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
