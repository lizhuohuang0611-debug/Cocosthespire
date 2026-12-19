/***************************************************************************
  文件名称：ChoiceTests.cpp
  功    能：验证选择候选、请求生命周期、非法回应及选牌批量移动。
  调用关系：TestMain 调用 runChoiceTests。
  说    明：只测试规则层，不把模拟的等待当成正式执行器挂起测试。
 ***************************************************************************/
#include <vector>

#include "Battle/Systems/ChoiceSystem.h"
#include "Model/BattleState.h"
#include "TestSupport.h"

namespace cts::test {
namespace {
using battle::BattleId;
using battle::BattlePhase;
using battle::BattleState;
using battle::CardDefinitionId;
using battle::CardInstanceId;
using battle::CardZone;
using battle::ChoiceMoveResult;
using battle::ChoiceOpenResult;
using battle::ChoiceOption;
using battle::ChoiceReplyResult;
using battle::ChoiceRequestId;
using battle::ChoiceSession;
using battle::EnemyState;
using battle::EntityId;
using battle::MoveSelectedHandCards;
using battle::PlayerId;
using battle::PlayerState;
using battle::TargetDomain;
using battle::TargetRule;

constexpr BattleId kBattle{1};
constexpr PlayerId kA{1};
constexpr PlayerId kB{2};
constexpr EntityId kActor{101};
constexpr EntityId kPartner{102};
constexpr EntityId kEnemy{201};
constexpr EntityId kDeadEnemy{202};
constexpr CardInstanceId kFirst{101};  // 数值与实体 ID 相同，类型不同。
constexpr CardInstanceId kSecond{12};
constexpr CardInstanceId kResolving{13};
constexpr CardInstanceId kExhaust{14};
constexpr CardInstanceId kPartnerCard{21};
constexpr TargetRule kTwoOrOne{TargetDomain::OwnHand, 1, 2};

/***************************************************************************
  函数名称：MakeBattle
  功    能：构造两个玩家、一个活敌人和一个死亡敌人。
  输入参数：无。
  返 回 值：包含各自手牌、结算区和消耗堆的测试状态。
  说    明：刻意保留正在结算的牌，验证它不会成为选牌候选。
 ***************************************************************************/
BattleState MakeBattle() {
  BattleState state;
  state.stamp.battle = kBattle;
  state.stamp.round = 2;
  state.phase = BattlePhase::PlayerAction;
  PlayerState a;
  a.player = kA;
  a.entity = kActor;
  a.hp = a.maxHp = 40;
  a.energy = 2;
  a.piles.hand = {kFirst, kSecond};
  a.piles.resolving = {kResolving};
  a.piles.exhaust = {kExhaust};
  PlayerState b;
  b.player = kB;
  b.entity = kPartner;
  b.hp = b.maxHp = 40;
  b.piles.hand = {kPartnerCard};
  state.players = {a, b};
  EnemyState enemy;
  enemy.entity = kEnemy;
  enemy.hp = enemy.maxHp = 30;
  EnemyState dead = enemy;
  dead.entity = kDeadEnemy;
  dead.hp = 0;
  state.enemies = {enemy, dead};
  for (auto id : {kFirst, kSecond, kResolving, kExhaust}) {
    state.cardInstances.push_back({id, CardDefinitionId{1}, kA, false});
  }
  state.cardInstances.push_back({kPartnerCard, CardDefinitionId{1}, kB, false});
  return state;
}
}  // namespace

/***************************************************************************
  函数名称：runChoiceTests
  功    能：执行独立的选择规则和会话测试。
  输入参数：无。
  返 回 值：全部通过为 true。
  说    明：每个场景重新构造状态；不依赖 UI 或网络。
 ***************************************************************************/
bool runChoiceTests() {
  bool passed = true;
  {
    auto state = MakeBattle();
    ChoiceSession session(kBattle);
    const auto open = session.Open(state, kA, kTwoOrOne);
    const auto pending = session.pending();
    const auto id = ChoiceRequestId{1};
    passed = check(open == ChoiceOpenResult::Opened && pending &&
                       pending->request == id && pending->owner == kA &&
                       pending->options ==
                           std::vector<ChoiceOption>{kFirst, kSecond},
                   "Choice: own hand only in deterministic order") && passed;
    passed = check(session.Open(state, kB, kTwoOrOne) ==
                       ChoiceOpenResult::Busy,
                   "Choice: second pending request cannot replace first") &&
             passed;
    passed = check(session.Submit(state, kBattle, id, kB, {kFirst}).result ==
                       ChoiceReplyResult::WrongOwner,
                   "Choice: partner cannot answer") && passed;
    passed = check(session.Submit(state, BattleId{2}, id, kA, {kFirst}).result ==
                       ChoiceReplyResult::WrongBattle,
                   "Choice: different battle rejected") && passed;
    passed = check(session.Submit(state, kBattle, ChoiceRequestId{99}, kA,
                                  {kFirst}).result ==
                       ChoiceReplyResult::WrongRequest,
                   "Choice: wrong request rejected") && passed;
    passed = check(session.Submit(state, kBattle, id, kA, {}).result ==
                       ChoiceReplyResult::InvalidCount,
                   "Choice: too few choices rejected") && passed;
    passed = check(session.Submit(state, kBattle, id, kA,
                                  {kFirst, kSecond, kPartnerCard}).result ==
                       ChoiceReplyResult::InvalidCount,
                   "Choice: too many choices rejected") && passed;
    passed = check(session.Submit(state, kBattle, id, kA,
                                  {kFirst, kFirst}).result ==
                       ChoiceReplyResult::DuplicateOption,
                   "Choice: duplicate option rejected") && passed;
    passed = check(session.Submit(state, kBattle, id, kA, {kActor}).result ==
                       ChoiceReplyResult::InvalidOption,
                   "Choice: same numeric ID wrong type rejected") && passed;
    passed = check(session.Submit(state, kBattle, id, kA,
                                  {kResolving}).result ==
                       ChoiceReplyResult::InvalidOption &&
                       session.Submit(state, kBattle, id, kA, {kExhaust}).result ==
                           ChoiceReplyResult::InvalidOption &&
                       session.Submit(state, kBattle, id, kA,
                                      {kPartnerCard}).result ==
                           ChoiceReplyResult::InvalidOption,
                   "Choice: resolving exhaust and partner cards rejected") &&
             passed;
    passed = check(session.pending() && session.pending()->request == id &&
                       state.players[0].energy == 2 &&
                       state.players[0].piles.hand.size() == 2,
                   "Choice: all rejections preserve wait and state") && passed;
    const auto reply = session.Submit(state, kBattle, id, kA,
                                      {kSecond, kFirst});
    passed = check(reply.result == ChoiceReplyResult::Accepted &&
                       reply.selection && !session.pending() &&
                       reply.selection->values ==
                           std::vector<ChoiceOption>{kSecond, kFirst},
                   "Choice: legal response consumed once in declared order") &&
             passed;
    passed = check(session.Submit(state, kBattle, id, kA, {kFirst}).result ==
                       ChoiceReplyResult::NoPending,
                   "Choice: replay after consumption rejected") && passed;
    if (reply.selection) {
      const auto invalid = MoveSelectedHandCards(state, *reply.selection,
                                                 CardZone::Resolving);
      passed = check(invalid == ChoiceMoveResult::InvalidSelection &&
                         state.players[0].piles.hand.size() == 2,
                     "Choice move: illegal destination no mutation") && passed;
      auto bad = *reply.selection;
      bad.values = {kSecond, kPartnerCard};
      passed = check(MoveSelectedHandCards(state, bad, CardZone::Discard) ==
                         ChoiceMoveResult::InvalidSelection &&
                         state.players[0].piles.hand.size() == 2 &&
                         state.players[0].piles.discard.empty(),
                     "Choice move: invalid second card no partial move") &&
               passed;
      const auto random = state.players[0].shuffleRandom;
      passed = check(MoveSelectedHandCards(state, *reply.selection,
                                           CardZone::Discard) ==
                         ChoiceMoveResult::Moved &&
                         state.players[0].piles.hand.empty() &&
                         state.players[0].piles.discard ==
                             std::vector<CardInstanceId>{kSecond, kFirst} &&
                         state.players[0].piles.resolving ==
                             std::vector<CardInstanceId>{kResolving} &&
                         state.players[1].piles.hand ==
                             std::vector<CardInstanceId>{kPartnerCard} &&
                         state.players[0].shuffleRandom == random &&
                         state.cardInstances.size() == 5,
                     "Choice move: ordered discard conserves cards and RNG") &&
               passed;
    } else {
      passed = check(false, "Choice move: setup failed") && passed;
    }
    passed = check(session.Open(state, kB, kTwoOrOne) ==
                       ChoiceOpenResult::Opened &&
                       session.pending()->request == ChoiceRequestId{2} &&
                       session.Submit(state, kBattle, id, kA, {kFirst}).result ==
                           ChoiceReplyResult::WrongRequest,
                   "Choice: next request has fresh ID") && passed;
    session.Abort();
    passed = check(!session.pending() &&
                       session.Open(state, kA, kTwoOrOne) ==
                           ChoiceOpenResult::Closed &&
                       session.Submit(state, kBattle, ChoiceRequestId{2}, kB,
                                      {kPartnerCard}).result ==
                           ChoiceReplyResult::Closed,
                   "Choice: abort permanently closes session") && passed;
  }
  {
    auto state = MakeBattle();
    ChoiceSession session(kBattle);
    passed = check(session.Open(state, kA, {TargetDomain::OwnHand, 3, 3}) ==
                       ChoiceOpenResult::Unavailable && !session.pending(),
                   "Choice: insufficient candidates no impossible wait") &&
             passed;
    passed = check(session.Open(state, kA, {TargetDomain::None, 0, 0}) ==
                       ChoiceOpenResult::Empty && !session.pending() &&
                       session.Open(state, kA, {TargetDomain::OwnHand, 2, 1}) ==
                           ChoiceOpenResult::InvalidRule,
                   "Choice: empty and malformed rules distinguished") && passed;
    passed = check(session.Open(state, kA, {TargetDomain::OwnHand, 0, 1}) ==
                       ChoiceOpenResult::Opened &&
                       session.Submit(state, kBattle, ChoiceRequestId{1}, kA,
                                      {}).result == ChoiceReplyResult::Accepted,
                   "Choice: optional empty response accepted") && passed;
  }
  {
    auto state = MakeBattle();
    ChoiceSession session(kBattle);
    passed = check(session.Open(state, kA, {TargetDomain::LivingEnemies, 1, 1}) ==
                       ChoiceOpenResult::Opened &&
                       session.pending()->options ==
                           std::vector<ChoiceOption>{kEnemy},
                   "Choice: dead enemy excluded") && passed;
    state.enemies[0].hp = 0;
    passed = check(session.Submit(state, kBattle, ChoiceRequestId{1}, kA,
                                  {kEnemy}).result ==
                       ChoiceReplyResult::StaleOptions && session.pending(),
                   "Choice: live state rechecked without consuming wait") &&
             passed;
  }
  {
    auto state = MakeBattle();
    state.players[1].hp = 0;
    ChoiceSession session(kBattle);
    passed = check(session.Open(state, kA, {TargetDomain::LivingPlayers, 1, 2}) ==
                       ChoiceOpenResult::Opened &&
                       session.pending()->options ==
                           std::vector<ChoiceOption>{kActor},
                   "Choice: dead player excluded") && passed;
    state.phase = BattlePhase::VictorySettlement;
    passed = check(session.Submit(state, kBattle, ChoiceRequestId{1}, kA,
                                  {kActor}).result == ChoiceReplyResult::Closed,
                   "Choice: terminal state cannot accept response") && passed;
  }
  {
    auto state = MakeBattle();
    state.players[1].piles.draw.push_back(kFirst);
    ChoiceSession session(kBattle);
    passed = check(session.Open(state, kA, kTwoOrOne) ==
                       ChoiceOpenResult::InternalFault && !session.pending(),
                   "Choice: duplicate cross-seat membership rejected") && passed;
  }
  {
    auto state = MakeBattle();
    ChoiceSession session(kBattle);
    const auto open = session.Open(state, kA, kTwoOrOne);
    const auto reply = session.Submit(state, kBattle, ChoiceRequestId{1}, kA,
                                      {kFirst});
    passed = check(open == ChoiceOpenResult::Opened && reply.selection &&
                       MoveSelectedHandCards(state, *reply.selection,
                                              CardZone::Exhaust) ==
                           ChoiceMoveResult::Moved &&
                       state.players[0].piles.exhaust ==
                           std::vector<CardInstanceId>{kExhaust, kFirst} &&
                       state.players[0].piles.hand ==
                           std::vector<CardInstanceId>{kSecond},
                   "Choice move: explicit exhaust preserves other zones") &&
             passed;
    passed = check(reply.selection &&
                       MoveSelectedHandCards(state, *reply.selection,
                                              CardZone::Exhaust) ==
                           ChoiceMoveResult::InvalidSelection,
                   "Choice move: moved card cannot be moved twice") && passed;
  }
  {
    auto state = MakeBattle();
    ChoiceSession session(kBattle);
    const auto open = session.Open(state, kA, {TargetDomain::Self, 1, 1});
    auto snapshot = session.pending();
    passed = check(open == ChoiceOpenResult::Opened && snapshot &&
                       snapshot->options == std::vector<ChoiceOption>{kActor},
                   "Choice: Self contains only actor") && passed;
    if (snapshot) {
      snapshot->options.clear();
    }
    passed = check(session.pending() && session.pending()->options.size() == 1,
                   "Choice: pending snapshot is independent") && passed;
    state.stamp.battle = BattleId{2};
    passed = check(session.Submit(state, kBattle, ChoiceRequestId{1}, kA,
                                  {kActor}).result ==
                       ChoiceReplyResult::WrongBattle && session.pending(),
                   "Choice: authoritative battle mismatch rejected") && passed;
  }
  {
    auto state = MakeBattle();
    state.players[0].hp = 0;
    ChoiceSession session(kBattle);
    passed = check(session.Open(state, kA, kTwoOrOne) ==
                       ChoiceOpenResult::Unavailable && !session.pending() &&
                       session.Open(state, PlayerId{999}, kTwoOrOne) ==
                           ChoiceOpenResult::InternalFault,
                   "Choice: dead or unknown owner cannot open wait") && passed;
  }
  return passed;
}

}  // namespace cts::test
