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
    /***************************************************************************
     函数名称：runDrawTests
    功    能：运行普通抽牌、洗牌和依赖调度测试。
    输入参数：无。
    返 回 值：全部检查通过为 true。
    说    明：由主测试入口调用，定义在 DrawTests.cpp。
    ***************************************************************************/
    bool runDrawTests();

    /***************************************************************************
      函数名称：runDrawPlayTests
      功    能：运行真实 P1 出牌入口与 P2 的集成测试。
      输入参数：无。
      返 回 值：全部检查通过为 true。
      说    明：由主测试入口调用，定义在 DrawPlayTests.cpp。
     ***************************************************************************/
    bool runDrawPlayTests();

} // namespace cts::test

/***************************************************************************
  函数名称：runTurnTests / runTurnPlayTests
  功    能：声明 P3 回合与真实出牌集成测试入口。
  输入参数：无。
  返 回 值：每组全部通过时为 true。
  说    明：与此前测试并列执行，不因前组失败而跳过。
 ***************************************************************************/
namespace cts::test {
bool runTurnTests();
bool runTurnPlayTests();
}  // namespace cts::test

/***************************************************************************
  函数名称：runStatusTests / runStatusTurnTests
  功    能：声明 P4 规则及回合集成测试。
  输入参数：无。
  返 回 值：每组全部通过时 true。
  说    明：保留并独立执行前面所有阶段的测试。
 ***************************************************************************/
namespace cts::test {
bool runStatusTests();
bool runStatusTurnTests();
}  // namespace cts::test

/***************************************************************************
  函数名称：runContentPlanningTests
  功    能：声明内容装配与敌人计划测试。
  输入参数：无。
  返 回 值：全部通过为 true。
  说    明：保留旧测试。
 ***************************************************************************/
namespace cts::test { bool runContentPlanningTests(); }


namespace cts::test { bool runRuntimeEffectTests(); }


/***************************************************************************
  函数名称：runChoiceTests
  功    能：声明选择规则测试入口。
  输入参数：无。
  返 回 值：全部通过时 true。
  说    明：与旧测试并列执行。
 ***************************************************************************/
namespace cts::test { bool runChoiceTests(); }

namespace cts::test { bool runChoiceResumeTests(); }

namespace cts::test { bool runBattleSystemTests(); }

namespace cts::test {
  bool runBattleEventTests();
  bool runBattleClientTests();
}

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

    const bool draw_passed = cts::test::runDrawTests();
    const bool draw_play_passed = cts::test::runDrawPlayTests();

    // 每组测试独立运行，最后统一判断。
    // 避免逻辑与运算的短路特性导致部分测试未执行。
    // CTS_P3_TEST_ENTRY：保留原有退出码，同时独立执行新增测试。
  const int p3_previous_exit = (smoke_passed && model_passed && queue_passed &&
                   executor_passed && damage_passed && card_foundation_passed &&
                   play_card_passed && draw_passed && draw_play_passed
               ? 0
               : 1);
  const bool p3_turn_passed = cts::test::runTurnTests();
  const bool p3_turn_play_passed = cts::test::runTurnPlayTests();
  // CTS_P4_TEST_ENTRY：保留旧退出码并独立执行新测试。
  const int p4_previous_exit = (p3_previous_exit != 0 ? p3_previous_exit
                              : (p3_turn_passed && p3_turn_play_passed ? 0 : 1));
  const bool p4_status_passed = cts::test::runStatusTests();
  const bool p4_turn_passed = cts::test::runStatusTurnTests();
  // CTS_P48_TEST_ENTRY：独立运行本阶段测试。
  const int p48_previous_exit = (p4_previous_exit != 0 ? p4_previous_exit
                              : (p4_status_passed && p4_turn_passed ? 0 : 1));
  const bool p48_passed = cts::test::runContentPlanningTests();
  // CTS_P48B_TEST_ENTRY：独立执行新测试，不因旧失败而跳过。
  const int p48b_previous_exit = (p48_previous_exit != 0 ? p48_previous_exit : (p48_passed ? 0 : 1));
  const bool p48b_passed = cts::test::runRuntimeEffectTests();
  // CTS_P48C1_TEST_ENTRY：保留旧结果并独立执行选择规则测试。
  const int p48c1_previous_exit = (p48b_previous_exit != 0 ? p48b_previous_exit : (p48b_passed ? 0 : 1));
  const bool p48c1_passed = cts::test::runChoiceTests();
  const bool resume_passed = cts::test::runChoiceResumeTests();
  const bool p5_passed = cts::test::runBattleSystemTests();
  const bool event_passed = cts::test::runBattleEventTests();
  const bool client_passed = cts::test::runBattleClientTests();
  return p48c1_previous_exit != 0 ? p48c1_previous_exit
      : (p48c1_passed && resume_passed && p5_passed && event_passed && client_passed ? 0 : 1);
}