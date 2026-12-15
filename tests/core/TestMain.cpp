#include "Core/CoreSmoke.h"
#include "TestSupport.h"

namespace cts::test
{

    // 运行 ModelTests.cpp 中实现的模型测试组。
    bool runModelTests();
    bool runActionQueueTests();
    bool runActionExecutorTests();

} // namespace cts::test

// cts_core_tests 的程序入口，独立于游戏的 wWinMain()。
int main()
{
    const bool smoke_passed = cts::test::check(
        cts::battle::coreBuildProbe() == 42, "Core library linked successfully");

    // 即使冒烟测试失败，也继续执行模型测试组。
    const bool model_passed = cts::test::runModelTests();

    const bool queue_passed = cts::test::runActionQueueTests();
    const bool executor_passed = cts::test::runActionExecutorTests();

    // CTest 根据进程退出码判断测试成功或失败。
    return smoke_passed && model_passed && queue_passed && executor_passed ? 0 : 1;
}
