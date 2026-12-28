/***************************************************************************
  文件名称：TestSupport.h
  功    能：提供测试断言与结果输出。
  调用关系：由network测试用例引用。
  说    明：测试辅助函数负责记录或输出断言结果。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_TESTS_NETWORK_TEST_SUPPORT_H_
#define COCOSTHESPIRE_TESTS_NETWORK_TEST_SUPPORT_H_

#include <iostream>
#include <string>

namespace cts::test {

/***************************************************************************
  函数名称：NetworkFailureCount
  功    能：访问网络测试的失败计数。
  输入参数：无。
  返 回 值：进程内静态计数器的引用。
  说    明：各网络测试用例共享该计数。
 ***************************************************************************/
inline int& NetworkFailureCount() {
  static int count = 0;
  return count;
}

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；label：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：输出检查结果，失败时递增失败计数。
 ***************************************************************************/
inline void Check(bool condition, const std::string& label) {
  if (condition) {
    std::cout << "[PASS] " << label << std::endl;
  } else {
    ++NetworkFailureCount();
    std::cout << "[FAIL] " << label << std::endl;
  }
}

/***************************************************************************
  函数名称：FinishSuite
  功    能：汇总当前测试集的失败数量。
  输入参数：suite：测试集。
  返 回 值：无失败记录时为 true，否则为 false。
  说    明：打印测试集名称及失败数。
 ***************************************************************************/
inline bool FinishSuite(const char* suite) {
  const int failures = NetworkFailureCount();
  std::cout << "[" << suite << "] failures: " << failures << std::endl;
  return failures == 0;
}

}  // namespace cts::test

#endif  // COCOSTHESPIRE_TESTS_NETWORK_TEST_SUPPORT_H_
