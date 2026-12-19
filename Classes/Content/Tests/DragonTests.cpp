#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/Dragon.h"
#include "Content/EnemyEffects.h"
#include "Core/Contracts/BattleSystem.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using Move = DragonMove;

constexpr PlayerId kFirst{7}, kSecond{2};
constexpr int kHp = 400;  // 保证能看完两个阶段的完整循环。
constexpr DeckEntry kBreak{CardId(CardPool::Ironclad, 501), true};

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

struct NoRandom final : DecisionRandom {
  std::uint32_t uniformIndex(std::uint32_t) override {
    throw std::runtime_error("巨龙不应消耗决策随机数");
  }
};

void DefinitionsAndReplanning() {
  const auto* solo = DragonDefinition(1);
  const auto* duo = DragonDefinition(2);
  Check(solo && duo && !DragonDefinition(0) && !DragonDefinition(3) && solo->id != duo->id &&
        solo->maxHp == 300 && solo->secondPhaseHp == 300 && duo->maxHp == 500 &&
        duo->secondPhaseHp == 500 && solo->policy == duo->policy, "巨龙定义或生命值错误");
  const auto* policy = FindDragonPolicy(solo->policy);
  Check(policy && !FindBossPolicy(solo->policy) && !FindDragonPolicy(StageBosses().front().solo.policy) &&
        BattleContent().findEnemy(solo->id) == solo && BattleContent().findEnemy(duo->id) == duo &&
        BattleContent().findEnemyPolicy(duo->policy) == policy, "巨龙注册缺失或与阶段 Boss 冲突");

  NoRandom random;
  constexpr EntityId actor{9}, first{8}, second{4};
  EnemyDecisionView view{3, actor, DecisionReason::RoundPlanning, std::nullopt,
                         {{first, 80, 80, 0, {}}, {second, 70, 70, 0, {}}},
                         {{actor, 499, 500, 0, {}}}};
  for (auto reason : {DecisionReason::BoardChanged, DecisionReason::BeforeAction}) {
    view.reason = reason;
    view.phase = 1;
    view.phaseOpeningPending = false;
    view.players[0].hp = 80;
    view.previous = EnemyIntent{static_cast<unsigned>(Move::G3), {first, second}, {}};
    const auto plan = policy->plan(view, random);
    Check(plan.moveId == view.previous->moveId && plan.targetPolicy == EnemyTargetPolicy::Specified &&
          plan.preferredTargets == std::vector<EntityId>{first, second}, "重选应保持招式及席位顺序");
    view.phase = 2;
    view.phaseOpeningPending = true;
    view.players[0].hp = 0;
    const auto opening = policy->plan(view, random);
    Check(opening.moveId == static_cast<unsigned>(Move::W1) &&
          opening.preferredTargets == std::vector<EntityId>{second}, "转阶段应优先于旧意图并过滤死亡席位");
    view.previous = EnemyIntent{opening.moveId, {second}, {}};
    Check(policy->plan(view, random).moveId == opening.moveId, "重规划不能消费 W1");
    view.phaseOpeningPending = false;
    view.previous = EnemyIntent{static_cast<unsigned>(Move::W2), {first, second}, {}};
    const auto retarget = policy->plan(view, random);
    Check(retarget.moveId == view.previous->moveId && retarget.preferredTargets == opening.preferredTargets,
          "同轮重选不能提前从 W2 推进到 W3");
  }
}

PlayerSetup Warrior(PlayerId player, DeckEntry card = kBreak, int hp = kHp) {
  return {player, kIroncladCharacter, hp, kHp, std::vector<DeckEntry>(5, card), {}};
}

// 仅通过正式开战、出牌与结束回合驱动战斗，不写内部生命或阶段标志。
struct Fight {
  BattleSystem core{BattleContent()};
  std::map<PlayerId, ClientSequence> sequences;
  BattleFrame frame{};

  explicit Fight(std::vector<PlayerSetup> players) {
    const auto* dragon = DragonDefinition(players.size());
    Check(dragon != nullptr, "缺少巨龙定义");
    auto start = core.start({BattleId{41}, 17, std::move(players), {dragon->id}});
    Check(!start.error && !start.update.stopped && start.update.frame, "正式巨龙战开场失败");
    frame = std::move(*start.update.frame);
    Check(frame.snapshot.enemies.size() == 1 && Enemy().phase == 1 &&
          Enemy().combatant.hp == dragon->maxHp, "初始阶段或生命条错误");
    Expect(Move::G1);
  }

  const EnemyView& Enemy() const { return frame.snapshot.enemies.at(0); }
  void Expect(Move move) const {
    if (!Enemy().intent || Enemy().intent->moveId != static_cast<unsigned>(move)) {
      throw std::runtime_error("第 " + std::to_string(frame.snapshot.stamp.round) + " 轮巨龙应预告 " +
          std::to_string(static_cast<unsigned>(move)) + "，实际 " +
          std::to_string(Enemy().intent ? Enemy().intent->moveId : 0));
    }
    std::vector<EntityId> targets;
    if (move != Move::G1 && move != Move::G4 && move != Move::W3) {
      for (const auto& p : frame.snapshot.players) {
        if (p.combatant.hp > 0) targets.push_back(p.combatant.id);
      }
    }
    Check(Enemy().intent->targets == targets, "巨龙招式目标错误");
  }
  void Submit(PlayerId player, BattleCommand command) {
    const auto seq = ++sequences[player];
    auto update = core.submit(player, {frame.snapshot.stamp, player, CommandId{seq}, seq, std::move(command)});
    Check(!update.stopped && update.frame && update.results.size() == 1 &&
          update.results.front().state == CommandState::Resolved, "巨龙战命令未正常结算");
    frame = std::move(*update.frame);
  }
  void Play(std::size_t seat) {
    const auto& p = frame.snapshot.players.at(seat);
    Submit(p.player, PlayCardCommand{p.hand.at(0).id, {Enemy().combatant.id}});
  }
  void PlayThreeEach() {
    for (std::size_t i = 0; i < frame.snapshot.players.size(); ++i) {
      for (int n = 0; n < 3 && !frame.snapshot.outcome; ++n) Play(i);
    }
  }
  void Next() {
    const auto round = frame.snapshot.stamp.round;
    for (std::size_t i = 0; i < frame.snapshot.players.size(); ++i) {
      const auto& p = frame.snapshot.players[i];
      if (p.combatant.hp > 0) Submit(p.player, EndTurnCommand{});
    }
    Check(frame.snapshot.stamp.round == round + 1, "巨龙战未正常推进一轮");
  }
  template <typename Event>
  int Count() const {
    int count = 0;
    for (const auto& event : frame.events) {
      if (std::holds_alternative<Event>(event.data)) ++count;
    }
    return count;
  }
};

void RepeatAndRetarget() {
  Fight f({Warrior(kFirst, {CardId(CardPool::Ironclad, 206), false}, 2),
           Warrior(kSecond, {CardId(CardPool::Ironclad, 1), false})});
  for (int turn = 1; turn <= 4; ++turn) {
    f.Expect(Move::G1);
    if (turn == 2) {
      f.Play(1);
      Check(f.Enemy().combatant.block == 24 && f.Enemy().combatant.hp == 500, "完全格挡不算掉血");
    }
    f.Next();
    Check(f.Enemy().combatant.block == 30, "G1 每轮应只获得一次 30 格挡");
  }
  f.Expect(Move::G2);
  f.Play(0);  // 御血术付血退场，已预告的攻击应当移除第一席。
  Check(f.frame.snapshot.players[0].combatant.hp == 0 && f.Enemy().combatant.maxHp == 500,
        "退场不应缩减巨龙生命");
  f.Expect(Move::G2);
  f.Next();
  f.Expect(Move::G3);
  Check(f.frame.snapshot.players[1].combatant.hp == kHp - 15, "重选后 G2 应只打存活席位一次");
}

void TwoLives(bool duo) {
  std::vector<PlayerSetup> players{Warrior(kFirst)};
  if (duo) players.push_back(Warrior(kSecond));
  Fight f(std::move(players));
  const auto& s = f.frame.snapshot;
  const auto entity = f.Enemy().combatant.id;
  f.PlayThreeEach();
  f.Expect(Move::G1);  // 本轮受损不撤销预告，下一轮退出 G1。
  f.Next();
  f.Expect(Move::G2);
  f.PlayThreeEach();
  f.Next();
  f.Expect(Move::G3);
  for (const auto& p : s.players) {
    Check(p.combatant.hp == kHp - 15 && enemy::Stacks(p.combatant, kFrailStatus) == 1,
          "G2 应对每名玩家造成 15 点伤害和 1 层脆弱");
  }
  Check(f.Enemy().intent->previews.size() == 3, "G3 应逐段预告");
  f.Next();
  f.Expect(Move::G4);
  for (const auto& p : s.players) Check(p.combatant.hp == kHp - 39, "G3 应造成 8 × 3 点伤害");
  f.Next();
  f.Expect(Move::G2);
  Check(f.Enemy().combatant.block == 20 && enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == 4,
        "G4 应只加一次格挡和永久力量");

  // 破击+ 对易伤目标每次打 45。此处特意留出不足 45 的血盾，确保致命一段有溢出。
  if (!duo) { f.Play(0); f.Play(0); }
  const auto before = s.stamp;
  Check(f.Enemy().phase == 1 && f.Enemy().combatant.hp + f.Enemy().combatant.block < 45,
        "未构造出第一条生命的过量伤害");
  f.Play(0);
  f.Expect(Move::W1);
  const int hp = duo ? 500 : 300;
  Check(s.stamp.battle == before.battle && s.stamp.round == before.round && !s.outcome &&
        s.phase == BattlePhase::PlayerAction && f.Enemy().phase == 2 && f.Enemy().combatant.id == entity &&
        f.Enemy().combatant.hp == hp && f.Enemy().combatant.maxHp == hp && f.Enemy().combatant.block == 0 &&
        enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == 4, "换阶段重开战斗、溢出扣血或丢失力量");
  Check(f.Count<EnemyPhaseChangedEvent>() == 1 && !f.Count<EnemyDiedEvent>() && !f.Count<BattleEndedEvent>(),
        "第一条生命耗尽只应转阶段，不应击杀或结束战斗");
  f.Next();
  f.Expect(Move::W2);
  for (const auto& p : s.players) {
    Check(p.combatant.hp == kHp - 39 - 44 && enemy::Stacks(p.combatant, kWeakStatus) == 99 &&
          enemy::Stacks(p.combatant, kVulnerableStatus) == 99, "W1 必须先攻击再施加两项减益");
  }
  f.Next();
  f.Expect(Move::W3);
  for (const auto& p : s.players) {
    Check(p.combatant.hp == kHp - 39 - 44 - 2 * 28, "W2 每段均应受力量和易伤修正，分别取整");
  }
  f.Next();
  f.Expect(Move::W2);
  Check(f.Enemy().combatant.block == 30 && enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == 7,
        "W3 应只加一次 30 格挡和 3 永久力量");
  for (int n = 0; n < 6 && !s.outcome; ++n) {
    f.PlayThreeEach();
    if (!s.outcome) f.Next();
  }
  Check(s.phase == BattlePhase::Victory && s.outcome == BattleOutcome::Victory &&
        f.Enemy().combatant.id == entity && f.Enemy().combatant.hp == 0 && !f.Enemy().intent &&
        !f.Count<EnemyPhaseChangedEvent>() && f.Count<EnemyDiedEvent>() == 1 && f.Count<BattleEndedEvent>() == 1,
        "第二条生命耗尽才应发生一次真正击杀和胜利");
}

void PoisonOpening() {
  // 每轮三张致命毒药+，行动前毒伤依次为 21、41、61、81、101，第五次转阶段。
  const PlayerSetup hunter{kFirst, kSilentCharacter, kHp, kHp,
                           std::vector<DeckEntry>(5, {CardId(CardPool::Silent, 114), true}), {}};
  Fight f({hunter});
  for (int n = 0; n < 5; ++n) {
    f.PlayThreeEach();
    f.Next();
  }
  f.Expect(Move::W2);
  const auto& player = f.frame.snapshot.players[0].combatant;
  Check(f.Count<EnemyPhaseChangedEvent>() == 1 && !f.Count<EnemyDiedEvent>() &&
        f.Enemy().phase == 2 && f.Enemy().combatant.hp == 300 && player.hp == kHp - 39 - 44 &&
        enemy::Stacks(player, kWeakStatus) == 99 && enemy::Stacks(player, kVulnerableStatus) == 99,
        "行动前毒伤换阶段必须当次执行 W1，而不是跳过或执行旧意图");
}
}  // namespace

int main() {
  try {
    DefinitionsAndReplanning();
    RepeatAndRetarget();
    TwoLives(false);
    TwoLives(true);
    PoisonOpening();
    std::cout << "[PASS] 巨龙单双人双阶段、七招、目标重选、溢出与毒伤转阶段、最终击杀\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
