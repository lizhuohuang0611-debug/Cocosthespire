/***************************************************************************
  文件名称：DamageTests.cpp
  功    能：验证伤害相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 DamageResolver、ActionContext、ActionExecutor 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
// 文件职责：验证伤害规则及真实 DamageAction 与执行器的协作。
// 调用关系：TestMain.cpp 调用 runDamageTests()；前半部分直接调用
// DamageResolver 检查计算结果，后半部分通过 ActionExecutor 执行行为。
// 本文件只属于 cts_core_tests，不会被编译进正式游戏的 Core 静态库。

#include "Battle/Systems/DamageResolver.h"

#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Actions/ActionContext.h"
#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Actions/GameAction.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {

using battle::ActionContext;
using battle::ActionExecutor;
using battle::ActionFault;
using battle::ActionFaultCode;
using battle::BattleState;
using battle::DamageAction;
using battle::DamageKind;
using battle::DamageRequest;
using battle::DamageResolution;
using battle::DamageResolver;
using battle::DamageResult;
using battle::EnemyState;
using battle::EntityId;
using battle::ExecutorState;
using battle::GameAction;
using battle::PlayerId;
using battle::PlayerState;
using battle::ResumeInput;
using battle::StepCompleted;
using battle::StepResult;

// 固定测试 ID，方便阅读后面的攻击关系。
constexpr EntityId kPlayerOne{101};
constexpr EntityId kPlayerTwo{102};
constexpr EntityId kEnemyOne{201};
constexpr EntityId kEnemyTwo{202};

// 每个测试使用一场全新的战斗，避免上一个测试修改的数据干扰结果。
// 暂时手动创建实体；未来 BattleSystem::start() 将负责正式开战。
/***************************************************************************
  函数名称：MakeBattle
  功    能：计算战斗状态中的构造战斗。
  输入参数：无。
  返 回 值：战斗状态。
  说    明：供伤害相关用例使用。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.phase = battle::BattlePhase::PlayerAction;
  state.stamp.battle = battle::BattleId{1};
  state.stamp.round = 1;

  PlayerState first;
  first.player = PlayerId{1};
  first.entity = kPlayerOne;
  first.hp = 50;
  first.maxHp = 50;
  first.energy = 3;
  state.players.push_back(first);

  PlayerState second = first;
  second.player = PlayerId{2};
  second.entity = kPlayerTwo;
  second.hp = 40;
  second.maxHp = 40;
  state.players.push_back(second);

  EnemyState enemy;
  enemy.entity = kEnemyOne;
  enemy.hp = 40;
  enemy.maxHp = 40;
  state.enemies.push_back(enemy);
  enemy.entity = kEnemyTwo;
  state.enemies.push_back(enemy);
  return state;
}

// 同时检查伤害结算结果的四个字段。get_if 在类型不匹配时返回空指针，
// 因此测试失败只会返回 false，而不会抛出 variant 的类型访问异常。
/***************************************************************************
  函数名称：Matches
  功    能：匹配。
  输入参数：resolution：结算；block_absorbed：格挡吸收；hp_lost：生命值丢失；
            target_died：是否目标死亡，默认为 false；skipped：是否跳过，默认为 false。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：供伤害相关用例使用。
 ***************************************************************************/
bool Matches(const DamageResolution& resolution, int block_absorbed,
             int hp_lost, bool target_died = false, bool skipped = false) {
  const auto* result = std::get_if<DamageResult>(&resolution);
  return result && result->block_absorbed == block_absorbed &&
         result->hp_lost == hp_lost && result->target_died == target_died &&
         result->skipped == skipped;
}

/***************************************************************************
  函数名称：IsFault
  功    能：判断是否故障。
  输入参数：resolution：结算；code：用于区分错误或状态的编号。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 fault && fault->code == code 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool IsFault(const DamageResolution& resolution, ActionFaultCode code) {
  const auto* fault = std::get_if<ActionFault>(&resolution);
  return fault && fault->code == code;
}

// 测试专用根行为。模仿未来卡牌产生一组后续效果的过程：
// 这里只登记行为，真正执行顺序和生命周期仍由 P0.3 执行器控制。
/***************************************************************************
  类型名称：DamageSequenceAction
  功    能：封装伤害序号所需的参数和推进步骤。
  说    明：执行器通过 advance 推进该行为，成员保存requests。
 ***************************************************************************/
class DamageSequenceAction final : public GameAction {
 public:
  /***************************************************************************
    函数名称：DamageSequenceAction
    功    能：初始化 DamageSequenceAction 对象，接收requests。
    输入参数：requests：伤害请求列表参数。
    返 回 值：无。
    说    明：由 DamageSequenceAction 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit DamageSequenceAction(std::vector<DamageRequest> requests)
      : requests_(std::move(requests)) {}

  /***************************************************************************
    函数名称：advance
    功    能：推进伤害序号的当前步骤。
    输入参数：context：当前行为访问状态及登记后续效果的上下文；未命名的恢复输入：本步不读取选择结果。
    返 回 值：当前步骤的完成、等待、取消或故障结果。
    说    明：处理过程中调用 context.scheduleFollowUp。
   ***************************************************************************/
  StepResult advance(ActionContext& context, const ResumeInput&) override {
    for (const auto& request : requests_) {
      context.scheduleFollowUp(std::make_unique<DamageAction>(
          request.source, request.target, request.amount, request.kind));
    }
    return StepCompleted{};
  }

 private:
  std::vector<DamageRequest> requests_;
};

}  // namespace

// 逐项运行检查，即使前一项失败也继续执行剩余测试。
/***************************************************************************
  函数名称：runDamageTests
  功    能：执行伤害测试用例。
  输入参数：无。
  返 回 值：全部检查通过时为 true，否则为 false。
  说    明：处理过程中调用 MakeBattle、DamageResolver::Resolve、check。
 ***************************************************************************/
bool runDamageTests() {
  bool passed = true;

  // 一、直接调用规则层：排除队列和多态的影响，单独验证伤害公式。
  {
    auto state = MakeBattle();
    auto result = DamageResolver::Resolve(state, {kPlayerOne, kEnemyOne, 6});
    passed = check(Matches(result, 0, 6) && state.enemies[0].hp == 34 &&
                       state.players[0].hp == 50 && state.enemies[1].hp == 40,
                   "Damage: attack changes only the target") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].block = 10;
    auto result = DamageResolver::Resolve(state, {kPlayerOne, kEnemyOne, 6});
    passed = check(Matches(result, 6, 0) && state.enemies[0].hp == 40 &&
                       state.enemies[0].block == 4,
                   "Damage: block absorbs full attack") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].block = 3;
    auto result = DamageResolver::Resolve(state, {kPlayerOne, kEnemyOne, 6});
    passed = check(Matches(result, 3, 3) && state.enemies[0].hp == 37 &&
                       state.enemies[0].block == 0,
                   "Damage: remaining attack reduces HP") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.players[1].block = 3;
    auto result = DamageResolver::Resolve(state, {kEnemyOne, kPlayerTwo, 6});
    passed = check(Matches(result, 3, 3) && state.players[1].hp == 37 &&
                       state.players[1].block == 0 && state.players[0].hp == 50,
                   "Damage: enemy can attack a specific player") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].hp = 2;
    state.enemies[0].block = 1;
    auto result = DamageResolver::Resolve(
        state, {kPlayerOne, kEnemyOne, std::numeric_limits<int>::max()});
    passed = check(Matches(result, 1, 2, true) && state.enemies[0].hp == 0 &&
                       !state.enemies[0].isAlive(),
                   "Damage: overkill clamps HP loss and detects death") &&
             passed;
    result = DamageResolver::Resolve(state, {kPlayerTwo, kEnemyOne, 9});
    passed =
        check(Matches(result, 0, 0, false, true) && state.enemies[0].hp == 0,
              "Damage: dead target is skipped without a new death") &&
        passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].block = 10;
    auto result = DamageResolver::Resolve(
        state, {std::nullopt, kPlayerOne, 6, DamageKind::Poison});
    passed = check(Matches(result, 0, 6) && state.players[0].hp == 44 &&
                       state.players[0].block == 10,
                   "Damage: poison bypasses block") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].block = 10;
    auto result = DamageResolver::Resolve(
        state, {kPlayerOne, kPlayerOne, 6, DamageKind::HpCost});
    passed = check(Matches(result, 0, 6) && state.players[0].hp == 44 &&
                       state.players[0].block == 10,
                   "Damage: HP cost bypasses block") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].block = 7;
    auto result = DamageResolver::Resolve(state, {kPlayerOne, kEnemyOne, 0});
    passed = check(Matches(result, 0, 0) && state.enemies[0].hp == 40 &&
                       state.enemies[0].block == 7,
                   "Damage: zero amount changes nothing") &&
             passed;
    result = DamageResolver::Resolve(state, {kPlayerOne, kEnemyOne, -1});
    passed = check(IsFault(result, ActionFaultCode::InvalidEffect) &&
                       state.enemies[0].hp == 40 && state.enemies[0].block == 7,
                   "Damage: negative amount is an internal effect fault") &&
             passed;
    result = DamageResolver::Resolve(
        state, {kPlayerOne, kEnemyOne, 1, static_cast<DamageKind>(99)});
    passed = check(IsFault(result, ActionFaultCode::InvalidEffect) &&
                       state.enemies[0].hp == 40 && state.enemies[0].block == 7,
                   "Damage: unsupported damage kind changes nothing") &&
             passed;
  }
  {
    auto state = MakeBattle();
    auto result =
        DamageResolver::Resolve(state, {kPlayerOne, EntityId{999}, 6});
    passed = check(IsFault(result, ActionFaultCode::StateInvariant) &&
                       state.enemies[0].hp == 40,
                   "Damage: unknown internal target is a state fault") &&
             passed;
    state.enemies[0].block = -1;
    result = DamageResolver::Resolve(state, {kPlayerOne, kEnemyOne, 6});
    passed =
        check(IsFault(result, ActionFaultCode::StateInvariant) &&
                  state.enemies[0].hp == 40 && state.enemies[0].block == -1,
              "Damage: invalid state is not silently repaired") &&
        passed;
  }

  // 二、通过行为层验证实际调用链，不能用直接修改 HP 代替执行行为。
  {
    auto state = MakeBattle();
    ActionExecutor executor(state);
    auto action = std::make_unique<DamageAction>(kPlayerOne, kEnemyOne, 6);
    executor.begin(std::move(action));
    passed = check(!action && state.enemies[0].hp == 40,
                   "DamageAction: enqueue does not apply damage") &&
             passed;
    passed = check(executor.runUntilBlocked() == ExecutorState::Idle &&
                       state.enemies[0].hp == 34 && !executor.lastFault(),
                   "DamageAction: executor applies real damage") &&
             passed;
    passed = check(executor.runUntilBlocked() == ExecutorState::Idle &&
                       state.enemies[0].hp == 34,
                   "DamageAction: completed action is not repeated") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].block = 5;
    ActionExecutor executor(state);
    // 第一击消耗 5 格挡、扣 1 HP；第二击读取更新后的格挡，扣 6 HP。
    // 两名玩家攻击共享敌人，但不改变任何人的能量。
    executor.begin(
        std::make_unique<DamageSequenceAction>(std::vector<DamageRequest>{
            {kPlayerOne, kEnemyOne, 6}, {kPlayerTwo, kEnemyOne, 6}}));
    passed =
        check(executor.runUntilBlocked() == ExecutorState::Idle &&
                  state.enemies[0].hp == 33 && state.enemies[0].block == 0 &&
                  state.players[0].energy == 3 && state.players[1].energy == 3,
              "DamageAction: follow-ups read updated shared state") &&
        passed;
  }
  {
    auto state = MakeBattle();
    state.enemies[0].hp = 2;
    ActionExecutor executor(state);
    // 第二击指向已死亡敌人，应正常跳过。另一名敌人仍存活，
    // 这里没有触发全灭，不依赖尚未实现的终局处理。
    executor.begin(std::make_unique<DamageSequenceAction>(
        std::vector<DamageRequest>{{kPlayerOne, kEnemyOne, 6},
                                   {kPlayerOne, kEnemyOne, 6},
                                   {kPlayerTwo, kEnemyTwo, 6}}));
    passed = check(executor.runUntilBlocked() == ExecutorState::Idle &&
                       state.enemies[0].hp == 0 && state.enemies[1].hp == 34,
                   "DamageAction: dead target skips only that attack") &&
             passed;
  }
  {
    auto state = MakeBattle();
    ActionExecutor executor(state);
    // 第二步无效，第三步不能执行；第一步已经生效，不自动回滚。
    executor.begin(std::make_unique<DamageSequenceAction>(
        std::vector<DamageRequest>{{kPlayerOne, kEnemyOne, 6},
                                   {kPlayerOne, EntityId{999}, 6},
                                   {kPlayerTwo, kEnemyOne, 6}}));
    passed =
        check(executor.runUntilBlocked() == ExecutorState::Stopped &&
                  executor.lastFault() == ActionFaultCode::StateInvariant &&
                  state.enemies[0].hp == 34,
              "DamageAction: internal fault stops remaining chain") &&
        passed;
  }
  return passed;
}

}  // namespace cts::test
