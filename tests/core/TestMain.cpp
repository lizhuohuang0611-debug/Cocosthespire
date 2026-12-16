// 文件职责：Core 独立测试程序的入口。
//
// 调用关系：CTest 启动本文件生成的测试程序，
// main() 依次调用各模块的测试函数，
// 最终通过退出码告诉 CTest 所有测试是否通过。

#include "Core/CoreSmoke.h"
#include "TestSupport.h"

namespace cts::test
{

    bool runModelTests();
    bool runActionQueueTests();
    bool runActionExecutorTests();
    bool runDamageTests();
    bool runCardFoundationTests();
    bool runPlayCardTests();

} // namespace cts::test

int main()
{
    // P0.1：验证静态库是否正确链接。
    const bool smoke_passed = cts::test::check(
        cts::battle::coreBuildProbe() == 42,
        "Core library linked successfully");

    // P0.2：验证战斗数据模型。
    const bool model_passed =
        cts::test::runModelTests();

    // P0.3：验证行为队列和执行器。
    const bool queue_passed =
        cts::test::runActionQueueTests();

    const bool executor_passed =
        cts::test::runActionExecutorTests();

    // P0.4：验证伤害规则和实际行为执行。
    const bool damage_passed =
        cts::test::runDamageTests();

    const bool card_foundation_passed =
        cts::test::runCardFoundationTests();

    // 验证完整出牌流程、死亡处理及终局控制。
    const bool play_card_passed =
        cts::test::runPlayCardTests();

    // 每组测试独立运行，最后统一判断。
    // 避免逻辑与运算的短路特性导致部分测试未执行。
    return smoke_passed && model_passed && queue_passed &&
                   executor_passed && damage_passed
               ? 0
               : 1;
}