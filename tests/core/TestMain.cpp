/***************************************************************************
  文件名称：TestMain.cpp
  功    能：汇总测试用例和进程退出状态。
  调用关系：由 CTest 启动测试程序，main 调用各测试入口。
  说    明：以进程退出码报告测试结果。
 ***************************************************************************/

#include "Core/CoreSmoke.h"
#include "TestSupport.h"

namespace cts::test {

/***************************************************************************
  函数名称：runModelTests
  功    能：执行模型测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runModelTests();
/***************************************************************************
  函数名称：runActionQueueTests
  功    能：执行行为队列测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runActionQueueTests();
/***************************************************************************
  函数名称：runActionExecutorTests
  功    能：执行行为执行器测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runActionExecutorTests();
/***************************************************************************
  函数名称：runDamageTests
  功    能：执行伤害测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runDamageTests();
/***************************************************************************
  函数名称：runCardFoundationTests
  功    能：执行牌基础测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runCardFoundationTests();
/***************************************************************************
  函数名称：runPlayCardTests
  功    能：执行出牌牌测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runPlayCardTests();
/***************************************************************************
  函数名称：runDrawTests
  功    能：执行抽牌测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runDrawTests();

/***************************************************************************
  函数名称：runDrawPlayTests
  功    能：执行抽牌出牌测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runDrawPlayTests();

}  // namespace cts::test

/***************************************************************************
  函数名称：runTurnTests / runTurnPlayTests
  功    能：声明 P3 回合与真实出牌集成测试入口。
  输入参数：无。
  返 回 值：每组全部通过时为 true。
  说    明：与此前测试并列执行，不因前组失败而跳过。
 ***************************************************************************/
namespace cts::test {
/***************************************************************************
  函数名称：runTurnTests
  功    能：执行回合测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runTurnTests();
/***************************************************************************
  函数名称：runTurnPlayTests
  功    能：执行回合出牌测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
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
/***************************************************************************
  函数名称：runStatusTests
  功    能：执行状态测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runStatusTests();
/***************************************************************************
  函数名称：runStatusTurnTests
  功    能：执行状态回合测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runStatusTurnTests();
}  // namespace cts::test

/***************************************************************************
  函数名称：runContentPlanningTests
  功    能：声明内容装配与敌人计划测试。
  输入参数：无。
  返 回 值：全部通过为 true。
  说    明：保留旧测试。
 ***************************************************************************/
namespace cts::test {
/***************************************************************************
  函数名称：runContentPlanningTests
  功    能：执行内容规划测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runContentPlanningTests();
}

namespace cts::test {
/***************************************************************************
  函数名称：runRuntimeEffectTests
  功    能：执行运行时效果测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runRuntimeEffectTests();
}

/***************************************************************************
  函数名称：runChoiceTests
  功    能：声明选择规则测试入口。
  输入参数：无。
  返 回 值：全部通过时 true。
  说    明：与旧测试并列执行。
 ***************************************************************************/
namespace cts::test {
/***************************************************************************
  函数名称：runChoiceTests
  功    能：执行选择测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runChoiceTests();
}

namespace cts::test {
/***************************************************************************
  函数名称：runChoiceResumeTests
  功    能：执行选择恢复测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runChoiceResumeTests();
}

namespace cts::test {
/***************************************************************************
  函数名称：runBattleSystemTests
  功    能：执行战斗系统测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runBattleSystemTests();
}

namespace cts::test {
/***************************************************************************
  函数名称：runBattleEventTests
  功    能：执行战斗事件测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runBattleEventTests();
/***************************************************************************
  函数名称：runBattleClientTests
  功    能：执行战斗客户端测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：由测试入口调用，汇总本组检查结果。
 ***************************************************************************/
bool runBattleClientTests();
}  // namespace cts::test

/***************************************************************************
  函数名称：main
  功    能：执行测试主相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  // P0.1：验证静态库是否正确链接。
  const bool smoke_passed = cts::test::check(
      cts::battle::coreBuildProbe() == 42, "Core library linked successfully");

  // P0.2：验证战斗数据模型。
  const bool model_passed = cts::test::runModelTests();

  // P0.3：验证行为队列和执行器。
  const bool queue_passed = cts::test::runActionQueueTests();

  const bool executor_passed = cts::test::runActionExecutorTests();

  // P0.4：验证伤害规则和实际行为执行。
  const bool damage_passed = cts::test::runDamageTests();

  const bool card_foundation_passed = cts::test::runCardFoundationTests();

  // 验证完整出牌流程、死亡处理及终局控制。
  const bool play_card_passed = cts::test::runPlayCardTests();

  const bool draw_passed = cts::test::runDrawTests();
  const bool draw_play_passed = cts::test::runDrawPlayTests();

  // 每组测试独立运行，最后统一判断。
  // 避免逻辑与运算的短路特性导致部分测试未执行。
  // CTS_P3_TEST_ENTRY：保留原有退出码，同时独立执行新增测试。
  const int p3_previous_exit =
      (smoke_passed && model_passed && queue_passed && executor_passed &&
               damage_passed && card_foundation_passed && play_card_passed &&
               draw_passed && draw_play_passed
           ? 0
           : 1);
  const bool p3_turn_passed = cts::test::runTurnTests();
  const bool p3_turn_play_passed = cts::test::runTurnPlayTests();
  // CTS_P4_TEST_ENTRY：保留旧退出码并独立执行新测试。
  const int p4_previous_exit =
      (p3_previous_exit != 0 ? p3_previous_exit
                             : (p3_turn_passed && p3_turn_play_passed ? 0 : 1));
  const bool p4_status_passed = cts::test::runStatusTests();
  const bool p4_turn_passed = cts::test::runStatusTurnTests();
  // CTS_P48_TEST_ENTRY：独立运行本阶段测试。
  const int p48_previous_exit =
      (p4_previous_exit != 0 ? p4_previous_exit
                             : (p4_status_passed && p4_turn_passed ? 0 : 1));
  const bool p48_passed = cts::test::runContentPlanningTests();
  // CTS_P48B_TEST_ENTRY：独立执行新测试，不因旧失败而跳过。
  const int p48b_previous_exit =
      (p48_previous_exit != 0 ? p48_previous_exit : (p48_passed ? 0 : 1));
  const bool p48b_passed = cts::test::runRuntimeEffectTests();
  // CTS_P48C1_TEST_ENTRY：保留旧结果并独立执行选择规则测试。
  const int p48c1_previous_exit =
      (p48b_previous_exit != 0 ? p48b_previous_exit : (p48b_passed ? 0 : 1));
  const bool p48c1_passed = cts::test::runChoiceTests();
  const bool resume_passed = cts::test::runChoiceResumeTests();
  const bool p5_passed = cts::test::runBattleSystemTests();
  const bool event_passed = cts::test::runBattleEventTests();
  const bool client_passed = cts::test::runBattleClientTests();
  return p48c1_previous_exit != 0
             ? p48c1_previous_exit
             : (p48c1_passed && resume_passed && p5_passed && event_passed &&
                        client_passed
                    ? 0
                    : 1);
}