/***************************************************************************
  文件名称：RunHistory.h
  功    能：声明用于读取并归档整局战报，重试未写入的结果的接口和数据类型。
  调用关系：GameSession、OnlineGame、RunRecap 引用本文件的声明，
            主要使用 RunStatistics 中的声明。
  说    明：具体实现位于 RunHistory.cpp，调用方通过本文件使用应用公共层接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
#define COCOSTHESPIRE_COMMON_RUN_HISTORY_H_

#include <vector>

#include "Content/RunStatistics.h"

namespace cocosthespire {

/***************************************************************************
  函数名称：LoadRunHistory
  功    能：加载本机历史战报。
  输入参数：无。
  返 回 值：最多一百条归并后的记录。
  说    明：跳过缺失或不可读的文件，按开始时间归并，同一局优先保留胜负记录。
 ***************************************************************************/
std::vector<cts::content::RunStatistics> LoadRunHistory();
/***************************************************************************
  函数名称：StoreRunHistory
  功    能：写入终局战报。
  输入参数：statistics：本局统计信息。
  返 回 值：写入成功时为 true，否则为 false。
  说    明：重复局号只补齐同一结果的回放引用，失败时不入队。
 ***************************************************************************/
bool StoreRunHistory(const cts::content::RunStatistics& statistics);
/***************************************************************************
  函数名称：ArchiveTerminalRun
  功    能：归档已完成或已放弃的冒险。
  输入参数：statistics：本局统计信息。
  返 回 值：已记录、已存在或无需记录时为true。
  说    明：写入失败时按文件排队，各保留最近一百个不同局号。
 ***************************************************************************/
bool ArchiveTerminalRun(const cts::content::RunStatistics& statistics) noexcept;
/***************************************************************************
  函数名称：RetryPendingRunHistory
  功    能：尝试写入所有待归档的战报。
  输入参数：无。
  返 回 值：全部待处理队列清空时为 true。
  说    明：仅处理进程内尚未完成的归档。
 ***************************************************************************/
bool RetryPendingRunHistory() noexcept;
/***************************************************************************
  函数名称：HasPendingRunHistory
  功    能：检查是否存在待处理执行历史。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于应用公共层中的读取并归档整局战报，重试未写入的结果。
 ***************************************************************************/
bool HasPendingRunHistory() noexcept;

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_COMMON_RUN_HISTORY_H_
