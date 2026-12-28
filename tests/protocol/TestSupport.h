/***************************************************************************
  文件名称：TestSupport.h
  功    能：提供测试断言与结果输出。
  调用关系：由protocol测试用例引用。
  说    明：测试辅助函数负责记录或输出断言结果。
 ***************************************************************************/
#pragma once

#include <iostream>
#include <string>

namespace cts::test {

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：condition：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：条件满足时为 true，否则为 false。
  说    明：向输出流写入检查结果。
 ***************************************************************************/
inline bool Check(bool condition, const std::string& message) {
  if (!condition) {
    std::cerr << "[FAIL] " << message << '\n';
    return false;
  }
  std::cout << "[PASS] " << message << '\n';
  return true;
}

}  // namespace cts::test
