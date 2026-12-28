/***************************************************************************
  文件名称：DragonTests.cpp
  功    能：验证巨龙相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 DrawSystem、BattleContent、Dragon 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Systems/DrawSystem.h"
#include "Content/BattleContent.h"
#include "Content/Dragon.h"
#include "Content/EnemyEffects.h"
#include "Content/Events/EventBenefits.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/BattleSystem.h"
#include "Model/PlayerState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
/***************************************************************************
  类型名称：Move
  功    能：为移动定义类型别名。
  说    明：对应 DragonMove，用于测试中的移动。
 ***************************************************************************/
using Move = DragonMove;

constexpr PlayerId kFirst{7}, kSecond{2};
constexpr std::uint64_t kSeed = 17;
constexpr int kHp = 1000;  // 有意留能叠力量后，仍能看完完整循环。
constexpr DeckEntry kBreak{CardId(CardPool::Ironclad, 501), true};
constexpr auto kCoin = CardId(CardPool::Special, 3);
constexpr auto kMetal = CardId(CardPool::Special, 4);
constexpr auto kBurn = CardId(CardPool::Special, 5);
constexpr auto kKeep = CardId(CardPool::Colorless, 38);
constexpr auto kFill = CardId(CardPool::Colorless, 68);
constexpr auto kShackles = CardId(CardPool::Colorless, 1);

// 沿用 BattleSystem 的初始洗牌方式，将一张牌放到已知抽取位置。
/***************************************************************************
  函数名称：PlaceInDrawOrder
  功    能：放置中的抽牌顺序。
  输入参数：player：玩家入场配置，通过引用传入；seat：当前席位；position：目标位置；entry：当前记录。
  返 回 值：无。
  说    明：处理过程中调用 DrawSystem::SeedShuffleRandom、DrawSystem::ShuffleInitialDeck。
 ***************************************************************************/
void PlaceInDrawOrder(PlayerSetup& player, std::uint32_t seat,
                      std::size_t position, DeckEntry entry) {
  PlayerState indices;
  for (std::size_t i = 0; i < player.permanentDeck.size(); ++i) {
    indices.piles.draw.push_back(static_cast<CardInstanceId>(i));
  }
  DrawSystem::SeedShuffleRandom(indices, kSeed, seat);
  DrawSystem::ShuffleInitialDeck(indices);
  player.permanentDeck[static_cast<std::size_t>(
      indices.piles.draw[indices.piles.draw.size() - 1 - position])] = entry;
}

/***************************************************************************
  函数名称：CardsInPiles
  功    能：取得卡牌中的牌堆。
  输入参数：p：玩家视图参数。
  返 回 值：卡牌中的牌堆。
  说    明：供巨龙相关用例使用。
 ***************************************************************************/
std::size_t CardsInPiles(const PlayerView& p) {
  return p.hand.size() + p.piles.draw + p.piles.discard + p.piles.exhaust;
}

/***************************************************************************
  函数名称：HandCount
  功    能：取得手牌数量。
  输入参数：p：玩家视图参数；definition：卡牌定义编号。
  返 回 值：手牌数量。
  说    明：供巨龙相关用例使用。
 ***************************************************************************/
std::size_t HandCount(const PlayerView& p, CardDefinitionId definition) {
  return static_cast<std::size_t>(std::count_if(
      p.hand.begin(), p.hand.end(),
      [=](const auto& card) { return card.definition == definition; }));
}

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  类型名称：NoRandom
  功    能：组织无随机的均匀索引。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct NoRandom final : DecisionRandom {
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：未命名参数：32 位无符号整数。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t) override {
    throw std::runtime_error("巨龙不应消耗决策随机数");
  }
};

/***************************************************************************
  函数名称：DefinitionsAndReplanning
  功    能：定义与重新规划。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 DragonDefinition、Check、FindDragonPolicy。
 ***************************************************************************/
void DefinitionsAndReplanning() {
  const auto* solo = DragonDefinition(1);
  const auto* duo = DragonDefinition(2);
  Check(solo && duo && !DragonDefinition(0) && !DragonDefinition(3) &&
            solo->id != duo->id && solo->maxHp == 333 &&
            solo->secondPhaseHp == 333 && duo->maxHp == 333 &&
            duo->secondPhaseHp == 333 && solo->policy == duo->policy,
        "巨龙定义或生命值错误");
  const auto* policy = FindDragonPolicy(solo->policy);
  Check(policy && !FindBossPolicy(solo->policy) &&
            !FindDragonPolicy(StageBosses().front().solo.policy) &&
            BattleContent().findEnemy(solo->id) == solo &&
            BattleContent().findEnemy(duo->id) == duo &&
            BattleContent().findEnemyPolicy(duo->policy) == policy,
        "巨龙注册缺失或与阶段 Boss 冲突");

  NoRandom random;
  constexpr EntityId actor{9}, first{8}, second{4};
  EnemyDecisionView view{3,
                         actor,
                         DecisionReason::RoundPlanning,
                         std::nullopt,
                         {{first, 80, 80, 0, {}}, {second, 70, 70, 0, {}}},
                         {{actor, 332, 333, 0, {}}}};
  for (auto reason :
       {DecisionReason::BoardChanged, DecisionReason::BeforeAction}) {
    view.reason = reason;
    view.phase = 1;
    view.phaseOpeningPending = false;
    view.players[0].hp = 80;
    view.previous =
        EnemyIntent{static_cast<unsigned>(Move::G3), {first, second}, {}};
    const auto plan = policy->plan(view, random);
    Check(plan.moveId == view.previous->moveId &&
              plan.targetPolicy == EnemyTargetPolicy::Specified &&
              plan.preferredTargets == std::vector<EntityId>{first, second},
          "重选应保持招式及席位顺序");
    view.phase = 2;
    view.phaseOpeningPending = true;
    view.players[0].hp = 0;
    const auto opening = policy->plan(view, random);
    Check(opening.moveId == static_cast<unsigned>(Move::W1) &&
              opening.preferredTargets == std::vector<EntityId>{second},
          "转阶段应优先于旧意图并过滤死亡席位");
    view.previous = EnemyIntent{opening.moveId, {second}, {}};
    Check(policy->plan(view, random).moveId == opening.moveId,
          "重规划不能消费 W1");
    view.phaseOpeningPending = false;
    view.previous =
        EnemyIntent{static_cast<unsigned>(Move::W2), {first, second}, {}};
    const auto retarget = policy->plan(view, random);
    Check(retarget.moveId == view.previous->moveId &&
              retarget.preferredTargets == opening.preferredTargets,
          "同轮重选不能提前从 W2 推进到 W3");
  }
}

/***************************************************************************
  函数名称：Warrior
  功    能：获取战士信息。
  输入参数：player：玩家身份；card：牌组条目，默认为 kBreak；hp：当前生命值，默认为 kHp。
  返 回 值：玩家入场配置。
  说    明：供巨龙相关用例使用。
 ***************************************************************************/
PlayerSetup Warrior(PlayerId player, DeckEntry card = kBreak, int hp = kHp) {
  return {player, kIroncladCharacter, hp, kHp, std::vector<DeckEntry>(5, card),
          {}};
}

// 仅通过正式开战、出牌与结束回合驱动战斗，不写内部生命或阶段标志。
/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的核心、序列、状态帧。
  说    明：通过 Enemy、Status、Expect 提供相关操作。
 ***************************************************************************/
struct Fight {
  BattleSystem core{BattleContent()};
  std::map<PlayerId, ClientSequence> sequences;
  BattleFrame frame{};

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收玩家、缩放后。
    输入参数：players：参与本局的玩家列表；scaled：是否缩放后，默认为 false。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  explicit Fight(std::vector<PlayerSetup> players, bool scaled = false) {
    const auto* dragon = DragonDefinition(players.size());
    Check(dragon != nullptr, "缺少巨龙定义");
    BattleSetup setup{BattleId{41}, kSeed, std::move(players), {dragon->id}};
    if (scaled) setup.enemyScaling = EnemyScalingProfile::Dragon;
    auto start = core.start(setup);
    if (start.error || start.update.stopped || !start.update.frame) {
      throw std::runtime_error(
          "正式巨龙战开场失败，原因=" +
          std::to_string(start.error ? static_cast<int>(*start.error) : -1) +
          ", 停止=" +
          std::to_string(start.update.stopped
                             ? static_cast<int>(*start.update.stopped)
                             : -1));
    }
    frame = std::move(*start.update.frame);
    Check(frame.snapshot.enemies.size() == 1 && Enemy().phase == 1 &&
              Enemy().combatant.hp == (scaled ? 933 : dragon->maxHp) &&
              Status(kArtifactStatus) == (scaled ? 9 : 3),
          "初始阶段、生命条或人工制品错误");
    Expect(Move::G1);
  }

  /***************************************************************************
    函数名称：Enemy
    功    能：获取敌人信息。
    输入参数：无。
    返 回 值：敌人视图的引用。
    说    明：以 frame.snapshot.enemies.at(0) 为依据。
   ***************************************************************************/
  const EnemyView& Enemy() const { return frame.snapshot.enemies.at(0); }
  /***************************************************************************
    函数名称：Status
    功    能：获取状态信息。
    输入参数：status：状态效果。
    返 回 值：状态。
    说    明：处理过程中调用 enemy::Stacks、Enemy。
   ***************************************************************************/
  int Status(StatusTypeId status) const {
    return enemy::Stacks(Enemy().combatant, status);
  }
  /***************************************************************************
    函数名称：Expect
    功    能：预期。
    输入参数：move：移动。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Expect(Move move) const {
    if (!Enemy().intent ||
        Enemy().intent->moveId != static_cast<unsigned>(move)) {
      throw std::runtime_error(
          "第 " + std::to_string(frame.snapshot.stamp.round) +
          " 轮巨龙应预告 " + std::to_string(static_cast<unsigned>(move)) +
          "，实际 " +
          std::to_string(Enemy().intent ? Enemy().intent->moveId : 0));
    }
    std::vector<EntityId> targets;
    if (move != Move::G4 && move != Move::W3 && move != Move::W5) {
      for (const auto& p : frame.snapshot.players) {
        if (p.combatant.hp > 0) targets.push_back(p.combatant.id);
      }
    }
    Check(Enemy().intent->targets == targets, "巨龙招式目标错误");
    Check(Status(kDormantStatus) == (move == Move::G1 ? 1 : 0),
          "巨龙应仅在 G1 沉睡");
    if (move == Move::W1) {
      const auto& previews = Enemy().intent->previews;
      Check(std::none_of(
                previews.begin(), previews.end(),
                [](const auto& p) { return p.kind == IntentKind::Attack; }),
            "W1 是硬直动作，不应预告攻击");
    }
  }
  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：player：玩家身份；command：待提交的战斗操作；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Submit(PlayerId player, BattleCommand command,
              CommandState expected = CommandState::Resolved) {
    const auto seq = ++sequences[player];
    auto update =
        core.submit(player, {frame.snapshot.stamp, player, CommandId{seq}, seq,
                             std::move(command)});
    if (update.stopped || !update.frame || update.results.empty() ||
        update.results.front().state != expected) {
      throw std::runtime_error(
          "巨龙战命令未正常结算：轮 " +
          std::to_string(frame.snapshot.stamp.round) + "，序号 " +
          std::to_string(seq) + "，回执 " +
          std::to_string(update.results.empty()
                             ? -1
                             : static_cast<int>(update.results.front().error)));
    }
    frame = std::move(*update.frame);
  }
  /***************************************************************************
    函数名称：RejectTarget
    功    能：拒绝目标。
    输入参数：player：玩家身份；command：待提交的战斗操作。
    返 回 值：无。
    说    明：处理过程中调用 core.submit、Check。
   ***************************************************************************/
  void RejectTarget(PlayerId player, BattleCommand command) {
    const auto seq = ++sequences[player];
    const auto update =
        core.submit(player, {frame.snapshot.stamp, player, CommandId{seq}, seq,
                             std::move(command)});
    Check(!update.stopped && !update.frame && update.results.size() == 1 &&
              update.results.front().state == CommandState::Rejected &&
              update.results.front().error == CommandError::InvalidTarget,
          "受保护的巨龙不得成为目标，且拒绝不能发布资源变更");
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：seat：当前席位；definition：卡牌定义编号；targeted：是否标志参数，默认为 true。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Play(std::size_t seat, CardDefinitionId definition,
            bool targeted = true) {
    const auto& p = frame.snapshot.players.at(seat);
    const auto card =
        std::find_if(p.hand.begin(), p.hand.end(),
                     [=](const auto& c) { return c.definition == definition; });
    if (card == p.hand.end()) {
      throw std::runtime_error(
          "第 " + std::to_string(frame.snapshot.stamp.round) + " 轮席位 " +
          std::to_string(seat) + " 手牌中没有卡 " +
          std::to_string(static_cast<unsigned>(definition)));
    }
    Submit(p.player,
           PlayCardCommand{
               card->id, targeted ? std::vector<EntityId>{Enemy().combatant.id}
                                  : std::vector<EntityId>{}});
  }
  /***************************************************************************
    函数名称：PlayUpTo
    功    能：出牌升级转为。
    输入参数：seat：当前席位；count：本次处理的数量；definition：卡牌定义编号；
              targeted：是否标志参数，默认为 true。
    返 回 值：无。
    说    明：处理过程中调用 Status、HandCount、Play。
   ***************************************************************************/
  void PlayUpTo(std::size_t seat, int count, CardDefinitionId definition,
                bool targeted = true) {
    for (int n = 0; n < count && !frame.snapshot.outcome &&
                    (!targeted || !Status(kDragonTransitionGuardViewStatus)) &&
                    HandCount(frame.snapshot.players[seat], definition);
         ++n) {
      Play(seat, definition, targeted);
    }
  }
  /***************************************************************************
    函数名称：PlayThreeEach
    功    能：出牌三各。
    输入参数：definition：卡牌定义编号；targeted：是否标志参数，默认为 true。
    返 回 值：无。
    说    明：处理过程中调用 PlayUpTo。
   ***************************************************************************/
  void PlayThreeEach(CardDefinitionId definition, bool targeted = true) {
    for (std::size_t i = 0; i < frame.snapshot.players.size(); ++i)
      PlayUpTo(i, 3, definition, targeted);
  }
  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Submit、Check。
   ***************************************************************************/
  void Next() {
    const auto round = frame.snapshot.stamp.round;
    for (std::size_t i = 0; i < frame.snapshot.players.size(); ++i) {
      const auto& p = frame.snapshot.players[i];
      if (p.combatant.hp > 0) Submit(p.player, EndTurnCommand{});
    }
    Check(frame.snapshot.stamp.round == round + 1, "巨龙战未正常推进一轮");
  }
  /***************************************************************************
    函数名称：Count
    功    能：获取数量信息。
    输入参数：无。
    返 回 值：数量。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  template <typename Event>
  int Count() const {
    int count = 0;
    for (const auto& event : frame.events) {
      if (std::holds_alternative<Event>(event.data)) ++count;
    }
    return count;
  }
};

/***************************************************************************
  函数名称：RepeatAndRetarget
  功    能：重复与重新选目标。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、CardId、first.permanentDeck.resize。
 ***************************************************************************/
void RepeatAndRetarget() {
  auto first = Warrior(kFirst, {CardId(CardPool::Ironclad, 206), false}, 2);
  first.permanentDeck.resize(25, first.permanentDeck.front());
  auto second = Warrior(kSecond, {CardId(CardPool::Ironclad, 1), false});
  second.permanentDeck.resize(
      45, second.permanentDeck.front());  // 不抽回生成的金币，隔离余能测试。
  Fight f({first, second});
  for (int turn = 1; turn <= 4; ++turn) {
    f.Expect(Move::G1);
    if (turn == 2) {
      f.Play(1, CardId(CardPool::Ironclad, 1));
      Check(f.Enemy().combatant.block == 44 && f.Enemy().combatant.hp == 333,
            "完全格挡不算掉血");
    }
    const auto& players = f.frame.snapshot.players;
    const int greedBlock =
        2 * static_cast<int>(players[0].hand.size() + players[1].hand.size());
    f.Next();
    Check(f.Enemy().combatant.block == 30 + greedBlock,
          "G1 只加一次 30 格挡，新贪婪盾不应被清除");
    for (const auto& p : f.frame.snapshot.players) {
      const int initial = p.player == kFirst ? 25 : 45;
      Check(CardsInPiles(p) == static_cast<unsigned>(initial + 3 * turn),
            "G1 应逐席发三张金币");
    }
  }
  f.Expect(Move::G2);
  f.Play(0, CardId(CardPool::Ironclad,
                   206));  // 御血术付血退场，已预告的攻击应当移除第一席。
  Check(f.frame.snapshot.players[0].combatant.hp == 0 &&
            f.Enemy().combatant.maxHp == 333,
        "退场不应缩减巨龙生命");
  f.Expect(Move::G2);
  const int survivingHand =
      static_cast<int>(f.frame.snapshot.players[1].hand.size());
  f.Next();
  f.Expect(Move::G3);
  Check(f.frame.snapshot.players[1].combatant.hp == kHp - 15 - 52 &&
            f.Enemy().combatant.block == 2 * survivingHand,
        "重选后 G2 应只打存活席位一次，退场玩家不再贡献剩余能量与手牌");
  f.Next();
  Check(CardsInPiles(f.frame.snapshot.players[0]) == 0 &&
            CardsInPiles(f.frame.snapshot.players[1]) == 59,
        "G3 应只给存活席位增加两张金币");
}

/***************************************************************************
  函数名称：TwoLives
  功    能：双生命。
  输入参数：duo：是否双人。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、p.permanentDeck.assign、PlaceInDrawOrder。
 ***************************************************************************/
void TwoLives(bool duo) {
  std::vector<PlayerSetup> players{Warrior(kFirst)};
  const PotionDefinitionId fire{
      static_cast<std::uint32_t>(PotionId::FirePotion)};
  if (duo) {
    players.push_back(Warrior(kSecond));
    players.back().potionCapacity = 1;
    players.back().potions = {fire};
  }
  const int seats = static_cast<int>(players.size());
  // 大牌组把两次产出的金币留在弃牌堆，不干扰精确的攻击与过量伤害验证。
  for (auto& p : players) p.permanentDeck.assign(65, kBreak);
  PlaceInDrawOrder(players[0], 0, 20,
                   {kShackles, false});  // 第五轮致命攻击前。
  Fight f(std::move(players));
  const auto& s = f.frame.snapshot;
  const auto entity = f.Enemy().combatant.id;
  for (int i = 0; i < 3; ++i) {
    f.Play(0, kBreak.definition);
    Check(
        f.Status(kArtifactStatus) == 2 - i && f.Status(kVulnerableStatus) == 0,
        "每次普通减益应恰好消耗一层开场人工制品，并阻挡前三次减益");
  }
  if (duo) {
    for (int i = 0; i < 3; ++i) {
      f.Play(1, kBreak.definition);
      Check(f.Status(kVulnerableStatus) == 7 * (i + 1) &&
                f.Enemy().combatant.hp == 333 - 30 * (4 + i),
            "人工制品耗尽后易伤照常登记，但沉睡中不放大后续攻击");
    }
  }
  f.Expect(Move::G1);  // 本轮受损不撤销预告，下一轮退出 G1。
  f.Next();
  f.Expect(Move::G2);
  Check(f.Status(kVulnerableStatus) == (duo ? 20 : 0), "G1 中易伤仍应正常衰减");
  const auto coinsInDiscard = [&](PlayerId seat) {
    const auto discard = f.core.pileCards(seat, CardZone::Discard);
    return std::count_if(discard.begin(), discard.end(), [](const auto& card) {
      return card.definition == kCoin;
    });
  };
  for (const auto& p : s.players) {
    Check(p.piles.discard == 8 && coinsInDiscard(p.player) == 3,
          "G1 的三张金币应直接进入各自弃牌堆");
  }
  // 双人伤害足以提前转阶段；留出足够生命覆盖完整的 G2/G3/G4。
  f.PlayUpTo(0, duo ? 2 : 3, kBreak.definition);
  Check(f.Enemy().combatant.hp == (duo ? 101 : 157),
        "离开 G1 后易伤应恢复放大伤害");
  const int g2Strength = duo ? 8 : 0;
  f.Next();
  f.Expect(Move::G3);
  for (const auto& p : s.players) {
    Check(p.combatant.hp == kHp - 15 - g2Strength &&
              enemy::Stacks(p.combatant, kFrailStatus) == 1,
          "G2 应对每名玩家造成力量修正后的伤害和 1 层脆弱");
  }
  Check(
      std::count_if(
          f.Enemy().intent->previews.begin(), f.Enemy().intent->previews.end(),
          [](const auto& p) { return p.kind == IntentKind::Attack; }) == 3,
      "G3 应逐段预告");
  f.PlayUpTo(0, duo ? 1 : 2, kBreak.definition);
  const int g3Strength = g2Strength + (duo ? 10 : 2);
  f.Next();
  f.Expect(Move::G4);
  const int afterGreed = kHp - 15 - g2Strength - 3 * (8 + g3Strength);
  for (const auto& p : s.players) {
    int hits = 0, coins = 0;
    for (const auto& event : f.frame.events) {
      if (const auto* damage = std::get_if<DamageAppliedEvent>(&event.data);
          damage && damage->source == entity &&
          damage->target == p.combatant.id) {
        Check(damage->kind == DamageKind::Attack &&
                  damage->blockAbsorbed == 0 &&
                  damage->hpLost == 8 + g3Strength,
              "G3 每段都应独立结算 8 点基础伤害和力量");
        ++hits;
      }
      if (const auto* card = std::get_if<CardChangedEvent>(&event.data);
          card && card->player == p.player &&
          card->kind == CardChangeKind::Acquired &&
          card->card.definition == kCoin) {
        Check(hits == 3 && card->zone == CardZone::Discard,
              "G3 应在三段攻击后向弃牌堆发金币");
        ++coins;
      }
    }
    Check(hits == 3 && coins == 2 && p.combatant.hp == afterGreed &&
              coinsInDiscard(p.player) == 5,
          "G3 每个席位应精确受到三次攻击并获得两枚金币");
  }
  f.Next();
  f.Expect(Move::G2);
  const int strength = g3Strength + 6 * seats + 4;
  Check(f.Enemy().combatant.block == 20 + 10 * seats &&
            enemy::Stacks(f.Enemy().combatant, kStrengthStatus) == strength,
        "G4 应只加一次基础格挡和 4 永久力量，另外保留本轮贪婪盾");

  // 破击+ 对易伤目标每次打 45。此处特意留出不足 45 的血盾，确保致命一段有溢出。
  f.PlayUpTo(0, 2, kBreak.definition);
  f.Play(0, kShackles);
  Check(f.Status(kTemporaryStrengthStatus) == -9 &&
            f.Status(kStrengthStatus) == strength,
        "致命攻击前应同时存在临时力量与永久力量记录");
  const auto before = s.stamp;
  Check(f.Enemy().phase == 1 &&
            f.Enemy().combatant.hp + f.Enemy().combatant.block < 45,
        "未构造出第一条生命的过量伤害");
  f.Play(0, kBreak.definition);
  f.Expect(Move::W1);
  constexpr int hp = 333;
  Check(s.stamp.battle == before.battle && s.stamp.round == before.round &&
            !s.outcome && s.phase == BattlePhase::PlayerAction &&
            f.Enemy().phase == 2 && f.Enemy().combatant.id == entity &&
            f.Enemy().combatant.hp == hp && f.Enemy().combatant.maxHp == hp &&
            f.Enemy().combatant.block == 0 && f.Status(kStrengthStatus) == 0 &&
            f.Status(kTemporaryStrengthStatus) == 0 &&
            f.Status(kVulnerableStatus) == 0 &&
            f.Status(kArtifactStatus) == 0 &&
            f.Status(kDragonTransitionGuardViewStatus) == 1,
        "换阶段应原地满血、清除易伤和两类力量、不给人工制品补层并受到当轮保护");
  Check(f.Count<EnemyPhaseChangedEvent>() == 1 && !f.Count<EnemyDiedEvent>() &&
            !f.Count<BattleEndedEvent>(),
        "第一条生命耗尽只应转阶段，不应击杀或结束战斗");
  for (const auto& event : f.frame.events) {
    if (const auto* phase = std::get_if<EnemyPhaseChangedEvent>(&event.data)) {
      Check(phase->enemy == entity && phase->phase == 2 && phase->hp == hp &&
                phase->maxHp == hp,
            "转阶段事件必须指向原实体并记录满血的第二条生命");
    }
  }
  if (duo) {
    const auto guestEnergy = s.players[1].energy;
    const auto guestCard = s.players[1].hand.front().id;
    f.RejectTarget(kSecond, PlayCardCommand{guestCard, {entity}});
    f.RejectTarget(kSecond, UsePotionCommand{fire, {entity}, 0});
    Check(f.Enemy().combatant.hp == hp && s.players[1].energy == guestEnergy &&
              s.players[1].potions == std::vector<PotionDefinitionId>{fire} &&
              enemy::Stacks(f.Enemy().combatant, kVulnerableStatus) == 0,
          "受保护目标不得消耗队友的牌、能量或指定目标药水");
    f.Submit(kFirst, EndTurnCommand{});
    f.Expect(Move::W1);
    Check(s.stamp.round == before.round && !f.Count<DamageAppliedEvent>() &&
              !f.Count<CardChangedEvent>(),
          "只有一个席位准备时不能提前执行 W1");
    f.Submit(kFirst, CancelEndTurnCommand{});
    f.Expect(Move::W1);
  }
  for (const auto& p : s.players) {
    Check(p.combatant.hp == afterGreed &&
              !enemy::Stacks(p.combatant, kWeakStatus) &&
              !enemy::Stacks(p.combatant, kVulnerableStatus),
          "只预告 W1 时不得提前伤害或施加减益");
  }
  f.Next();
  f.Expect(Move::W2);
  Check(!f.Count<DamageAppliedEvent>() && !f.Count<EnemyPhaseChangedEvent>() &&
            enemy::Stacks(f.Enemy().combatant,
                          kDragonTransitionGuardViewStatus) == 0,
        "W1 不造成伤害，下一玩家轮应解除保护且只转阶段一次");
  for (const auto& p : s.players) {
    Check(p.combatant.hp == afterGreed &&
              enemy::Stacks(p.combatant, kWeakStatus) == 99 &&
              enemy::Stacks(p.combatant, kVulnerableStatus) == 99,
          "W1 应保持生命不变并施加虚弱和易伤各 99 层");
  }
  f.Play(0, kBreak.definition);
  Check(f.Enemy().combatant.hp == hp - 22 &&
            enemy::Stacks(f.Enemy().combatant, kVulnerableStatus) == 7,
        "保护解除后的攻击应正常扣血并施加易伤");
  const auto checkAttack = [&](int segments, int damagePerHit, int remainingHp,
                               int burns) {
    for (const auto& p : s.players) {
      int hits = 0, added = 0;
      for (const auto& event : f.frame.events) {
        if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
            hit && hit->source == entity && hit->target == p.combatant.id) {
          Check(hit->kind == DamageKind::Attack && hit->blockAbsorbed == 0 &&
                    hit->hpLost == damagePerHit,
                "愤怒阶段每段攻击须应用力量和易伤修正");
          ++hits;
        }
        if (const auto* card = std::get_if<CardChangedEvent>(&event.data);
            card && card->player == p.player &&
            card->kind == CardChangeKind::Acquired &&
            card->card.definition == kBurn) {
          Check(hits == segments && card->zone == CardZone::Hand,
                "灼伤应在所有攻击后加入手牌");
          ++added;
        }
      }
      Check(hits == segments && added == burns &&
                p.combatant.hp == remainingHp &&
                HandCount(p, kBurn) == static_cast<unsigned>(burns) &&
                p.hand.size() == static_cast<unsigned>(5 + burns),
            "愤怒阶段攻击段数、灼伤张数或实际生命损失错误");
    }
  };
  f.Next();
  f.Expect(Move::W3);
  const int afterW2 = afterGreed - 22;
  checkAttack(1, 22, afterW2, 1);
  f.Next();
  f.Expect(Move::W4);
  for (const auto& p : s.players)
    Check(p.combatant.hp == afterW2 - 2,
          "W2 的一张灼伤应在下轮结束造成 2 点伤害");
  Check(f.Enemy().combatant.block == 30 && f.Status(kStrengthStatus) == 3,
        "W3 应只加一次 30 格挡和 3 永久力量，二阶段余能不得加力");
  f.Next();
  f.Expect(Move::W5);
  const int afterW4 =
      afterW2 - 2 - 2 * 16;  // (8 + 3) * 1.5, separately per hit.
  checkAttack(2, 16, afterW4, 2);
  f.Next();
  f.Expect(Move::W2);
  for (const auto& p : s.players)
    Check(p.combatant.hp == afterW4 - 4,
          "W4 的两张灼伤应在下轮结束各造成 2 点伤害");
  Check(f.Enemy().combatant.block == 30 && f.Status(kStrengthStatus) == 6 &&
            f.Status(kArtifactStatus) == 0,
        "W5 应再加一次 30 格挡和 3 永久力量，然后回到 W2");
  for (int n = 0; n < 7 && !s.outcome; ++n) {
    f.PlayThreeEach(kBreak.definition);
    if (!s.outcome) f.Next();
  }
  Check(s.phase == BattlePhase::Victory &&
            s.outcome == BattleOutcome::Victory &&
            f.Enemy().combatant.id == entity && f.Enemy().combatant.hp == 0 &&
            !f.Enemy().intent && !f.Count<EnemyPhaseChangedEvent>() &&
            f.Count<EnemyDiedEvent>() == 1 && f.Count<BattleEndedEvent>() == 1,
        "第二条生命耗尽才应发生一次真正击杀和胜利");
}

/***************************************************************************
  函数名称：CoinConversionAndOverflow
  功    能：金币转换与溢出。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、warrior.permanentDeck.assign、EventBenefitRelic。
 ***************************************************************************/
void CoinConversionAndOverflow() {
  auto warrior = Warrior(kFirst);
  warrior.permanentDeck.assign(35, kBreak);
  PlayerSetup keeper{kSecond,
                     kIroncladCharacter,
                     kHp,
                     kHp,
                     std::vector<DeckEntry>(16, {kCoin, false}),
                     {}};
  keeper.permanentDeck.insert(keeper.permanentDeck.end(), 8, {kKeep, false});
  keeper.permanentDeck.insert(keeper.permanentDeck.end(), 6, {kFill, false});
  keeper.relics.push_back(*EventBenefitRelic(
      EventId::F05, 0, true));  // 开场净化+，不用模拟金币自行消耗。
  Fight f({warrior, keeper});
  const auto player = [&]() -> const PlayerView& {
    return f.frame.snapshot.players.at(1);
  };
  const auto firstHand = player().hand;
  const auto coin =
      std::find_if(firstHand.begin(), firstHand.end(),
                   [](const auto& c) { return c.definition == kCoin; });
  Check(coin != firstHand.end() &&
            firstHand.front().definition == CardId(CardPool::Colorless, 10),
        "缺少净化或金币");
  f.Submit(kSecond, PlayCardCommand{firstHand.front().id, {}},
           CommandState::WaitingForInput);
  Check(f.frame.snapshot.pendingChoice.has_value(), "净化未要求选牌");
  f.Submit(kSecond, ChooseCardsCommand{f.frame.snapshot.pendingChoice->request,
                                       {coin->id}});
  for (int round = 1; round <= 4; ++round) {
    f.PlayUpTo(0, round <= 2 ? 3 : round == 3 ? 1 : 2, kBreak.definition);
    f.Next();
  }
  f.Play(1, kKeep, false);
  const auto before = player();
  const auto draw = f.core.pileCards(kSecond, CardZone::Draw);
  const auto exhaust = f.core.pileCards(kSecond, CardZone::Exhaust);
  const auto hasCoin = [](const auto& cards) {
    return std::any_of(cards.begin(), cards.end(),
                       [](const auto& c) { return c.definition == kCoin; });
  };
  Check(hasCoin(before.hand) && draw.size() == 5 && hasCoin(draw) &&
            exhaust.size() == 2 && hasCoin(exhaust),
        "未在手牌、抽牌堆和消耗堆布置金币");
  f.PlayUpTo(0, 3, kBreak.definition);
  f.Expect(Move::W1);
  const auto discard = f.core.pileCards(kSecond, CardZone::Discard);
  Check(hasCoin(discard) &&
            hasCoin(f.core.pileCards(kSecond, CardZone::Draw)) &&
            HandCount(player(), kCoin) == HandCount(before, kCoin),
        "第一条生命耗尽不能提前转化金币");
  f.Next();
  f.Expect(Move::W2);
  const auto& hand = player().hand;
  Check(!f.Count<PileReshuffledEvent>() &&
            hand.size() == before.hand.size() + 5 &&
            player().piles.exhaust == 2 && player().piles.draw == 0 &&
            player().piles.discard == before.piles.discard &&
            !HandCount(player(), kCoin),
        "W1 应原位转化并保留消耗堆，不能挪牌或洗牌");
  for (std::size_t i = 0; i < before.hand.size(); ++i) {
    const auto& card = before.hand[i];
    Check(hand[i].id == card.id &&
              hand[i].definition ==
                  (card.definition == kCoin ? kMetal : card.definition),
          "手牌金币转化更改了牌实例或相对顺序");
  }
  const auto checkConverted = [](const auto& prior, auto first, auto last) {
    for (const auto& card : prior) {
      Check(std::any_of(first, last,
                        [&](const auto& after) {
                          return after.id == card.id &&
                                 after.definition == (card.definition == kCoin
                                                          ? kMetal
                                                          : card.definition);
                        }),
            "W1 改变了牌堆实例或漏掉金币转化");
    }
  };
  checkConverted(draw, hand.begin() + before.hand.size(), hand.end());
  const auto meltedDiscard = f.core.pileCards(kSecond, CardZone::Discard);
  checkConverted(discard, meltedDiscard.begin(), meltedDiscard.end());
  const auto afterExhaust = f.core.pileCards(kSecond, CardZone::Exhaust);
  Check(afterExhaust.size() == 2 &&
            std::any_of(afterExhaust.begin(), afterExhaust.end(),
                        [&](const auto& c) {
                          return c.id == coin->id && c.definition == kCoin;
                        }),
        "W1 不得转化已经消耗的金币");
  f.Play(1, kKeep, false);
  f.Play(1, kFill, false);  // 真实额外抽牌进入上限；保留效果不应阻止金属消耗。
  Check(
      f.Count<CardDrawnEvent>() == 3 && f.Status(kTemporaryStrengthStatus) == 0,
      "二阶段实际额外抽三张也不应增加临时力量");
  const auto full = player();
  const auto metals = HandCount(full, kMetal);
  Check(full.hand.size() == 10 && metals > 0, "未将包含熔化金属的手牌填满");
  f.Next();
  f.Expect(Move::W3);
  const auto exhaustAfterW2 = f.core.pileCards(kSecond, CardZone::Exhaust);
  for (const auto& card : full.hand) {
    if (card.definition != kMetal) continue;
    Check(std::any_of(exhaustAfterW2.begin(), exhaustAfterW2.end(),
                      [&](const auto& after) {
                        return after.id == card.id &&
                               after.definition == kMetal;
                      }),
          "转化后在手的熔化金属即使受保留效果也应消耗原实例");
  }
  Check(HandCount(player(), kBurn) == 1 && f.Status(kStrengthStatus) == 0,
        "虚无清理为 W2 灼伤腾出手牌空间，余能也不再加力");
}

/***************************************************************************
  函数名称：BurnOverflow
  功    能：灼伤溢出。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、warrior.permanentDeck.assign、keeper.permanentDeck.assign。
 ***************************************************************************/
void BurnOverflow() {
  auto warrior = Warrior(kFirst);
  warrior.permanentDeck.assign(65, kBreak);
  auto keeper = Warrior(kSecond);
  keeper.permanentDeck.assign(65, kBreak);
  const PotionDefinitionId retain{
      static_cast<std::uint32_t>(PotionId::StabilitySerum)};
  const PotionDefinitionId swift{
      static_cast<std::uint32_t>(PotionId::SwiftPotion)};
  keeper.potionCapacity = 3;
  keeper.potions = {retain, swift, swift};
  Fight f({warrior, keeper});
  for (int round = 0; round < 8 && f.Enemy().phase == 1; ++round) {
    f.PlayUpTo(0, 3, kBreak.definition);
    if (f.Enemy().phase == 1) f.PlayUpTo(1, 3, kBreak.definition);
    if (f.Enemy().phase == 1) f.Next();
  }
  f.Expect(Move::W1);
  f.Next();
  f.Expect(Move::W2);
  for (const auto potion : {retain, swift, swift})
    f.Submit(kSecond, UsePotionCommand{potion, {}, {}});
  const auto full = f.frame.snapshot.players[1];
  Check(full.hand.size() == 10 && !HandCount(full, kMetal),
        "溢出夹具需要不含虚无牌的满手");
  f.Next();
  f.Expect(Move::W3);
  const auto& after = f.frame.snapshot.players[1];
  const auto overflow = f.core.pileCards(kSecond, CardZone::Discard);
  Check(
      after.hand.size() == 10 && !HandCount(after, kBurn) &&
          after.piles.discard == full.piles.discard + 1 &&
          std::count_if(overflow.begin(), overflow.end(),
                        [](const auto& c) { return c.definition == kBurn; }) ==
              1 &&
          std::equal(full.hand.begin(), full.hand.end(), after.hand.begin(),
                     [](const auto& a, const auto& b) { return a.id == b.id; }),
      "W2 满手时弃牌堆应收到一张灼伤，手牌实例与顺序不变");
}

/***************************************************************************
  函数名称：GreedPower
  功    能：贪婪能力。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Warrior、Check。
 ***************************************************************************/
void GreedPower() {
  constexpr auto drawOne = CardId(CardPool::Colorless, 4);
  auto first = Warrior(kFirst);
  first.permanentDeck[0] = {kFill, false};
  auto second = Warrior(kSecond, {drawOne, false});
  second.permanentDeck.push_back({drawOne, false});
  Fight f({first, second});
  const auto temp = [&] {
    return enemy::Stacks(f.Enemy().combatant, kTemporaryStrengthStatus);
  };
  const auto power = [&] {
    return enemy::Stacks(f.Enemy().combatant, kStrengthStatus);
  };
  Check(temp() == 0 && power() == 0, "常规抽牌不能给贪婪增加力量");
  f.Play(0, kFill, false);
  Check(temp() == 0 && !f.Count<CardDrawnEvent>(),
        "请求额外抽牌但没有抽到牌，不得增加临时力量");
  f.Submit(kFirst, EndTurnCommand{});
  Check(temp() == 0 && power() == 0 && f.Enemy().combatant.block == 0,
        "仅准备不能提前结算余能和手牌");
  f.Play(1, drawOne, false);
  Check(temp() == 0 && f.Count<CardDrawnEvent>() == 1,
        "额外实抽不再增加临时力量");
  f.Submit(kFirst, CancelEndTurnCommand{});
  Check(temp() == 0 && power() == 0 &&
            f.frame.snapshot.players[0].energy == 2 &&
            f.Enemy().combatant.block == 0,
        "撤销准备不得提前结算余能或手牌格挡");
  f.Next();
  Check(
      temp() == 0 && power() == 10 && f.Enemy().combatant.block == 48,
      "提交时两席余能 2+3 各加双倍永久力量，手牌 4+5 各加双倍格挡并叠加 G1 的 30 格挡");

  constexpr auto cloak = CardId(CardPool::Silent, 113);
  constexpr auto shiv = CardId(CardPool::Special, 2);
  Fight generated({{kFirst,
                    kSilentCharacter,
                    kHp,
                    kHp,
                    std::vector<DeckEntry>(5, {cloak, true}),
                    {}}});
  generated.Play(0, cloak, false);
  Check(HandCount(generated.frame.snapshot.players[0], shiv) == 2 &&
            !generated.Count<CardDrawnEvent>() &&
            enemy::Stacks(generated.Enemy().combatant,
                          kTemporaryStrengthStatus) == 0,
        "直接生成到手牌的两张小刀不能按额外抽牌加力");
}

/***************************************************************************
  函数名称：PoisonOpening
  功    能：中毒开场。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、PlaceInDrawOrder、f.PlayUpTo。
 ***************************************************************************/
void PoisonOpening() {
  // 开场人工制品挡掉三次毒；G1 仅衰减，直到第五轮才恢复毒伤。
  constexpr auto poison = CardId(CardPool::Silent, 114);
  constexpr auto shine = CardId(CardPool::Colorless, 5);
  PlayerSetup hunter{kFirst,
                     kSilentCharacter,
                     kHp,
                     kHp,
                     std::vector<DeckEntry>(50, {poison, true}),
                     {}};
  PlaceInDrawOrder(hunter, 0, 20, {shine, false});
  Fight f({hunter});
  for (int round = 1; round <= 8; ++round) {
    f.PlayUpTo(0, round == 8 ? 2 : 3, poison);
    if (round == 5) {
      f.Expect(Move::G2);
      f.Play(0, shine);  // 开场的 G1 护盾吸收本次攻击。
      Check(f.Count<CardDrawnEvent>() == 1 &&
                f.Status(kTemporaryStrengthStatus) == 0 &&
                f.Status(kStrengthStatus) == 0 && f.Enemy().combatant.hp == 333,
            "额外抽牌不应提升力量，完全格挡的攻击不应扣血");
    }
    const int poisonStacks = f.Status(kPoisonStatus);
    const int hp = f.Enemy().combatant.hp;
    Check(f.Status(kPoisonDamagePreviewViewStatus) ==
              (round <= 4 ? 0 : std::min(hp, poisonStacks)),
          "沉睡时毒伤应暂停，醒来预览不得超过第一条生命的剩余 HP");
    if (round == 8)
      Check(f.Status(kStrengthStatus) == 4 && poisonStacks > hp,
            "毒伤换阶段前置条件错误");
    f.Next();
    if (round <= 4) {
      Check(f.Enemy().combatant.hp == 333 &&
                f.Status(kPoisonStatus) == std::max(0, poisonStacks - 1),
            "G1 期间毒层仍衰减但不应造成伤害");
    }
  }
  f.Expect(Move::W2);
  const auto& player = f.frame.snapshot.players[0].combatant;
  const auto entity = f.Enemy().combatant.id;
  bool transitioned = false;
  int openingDebuffs = 0;
  for (const auto& event : f.frame.events) {
    if (const auto* change = std::get_if<EnemyPhaseChangedEvent>(&event.data)) {
      transitioned =
          change->enemy == entity && change->phase == 2 && change->hp == 333;
    }
    if (const auto* damage = std::get_if<DamageAppliedEvent>(&event.data)) {
      Check(damage->target != player.id,
            "毒伤转阶段当次只执行 W1，不得攻击玩家");
    }
    if (const auto* status = std::get_if<StatusChangedEvent>(&event.data);
        status && status->target == player.id &&
        (status->status == kWeakStatus ||
         status->status == kVulnerableStatus)) {
      Check(transitioned && status->stacks == 99,
            "行动前毒伤应先转阶段，再实际结算 W1 减益");
      ++openingDebuffs;
    }
  }
  Check(transitioned && openingDebuffs == 2 &&
            f.Count<EnemyPhaseChangedEvent>() == 1 &&
            !f.Count<EnemyDiedEvent>() && f.Enemy().phase == 2 &&
            f.Enemy().combatant.hp == 333 && f.Enemy().combatant.block == 0 &&
            player.hp == kHp - 39 && f.Status(kTemporaryStrengthStatus) == 0 &&
            f.Status(kStrengthStatus) == 0 && f.Status(kArtifactStatus) == 0 &&
            enemy::Stacks(f.Enemy().combatant, kPoisonStatus) == 0 &&
            enemy::Stacks(f.Enemy().combatant,
                          kPoisonDamagePreviewViewStatus) == 0 &&
            enemy::Stacks(f.Enemy().combatant,
                          kDragonTransitionGuardViewStatus) == 0 &&
            enemy::Stacks(player, kWeakStatus) == 99 &&
            enemy::Stacks(player, kVulnerableStatus) == 99,
        "行动前毒伤换阶段必须当次执行 W1，而不是跳过或执行旧意图");
}
/***************************************************************************
  函数名称：ScaledDuoDragon
  功    能：缩放后双人巨龙。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Warrior、killer.permanentDeck.assign。
 ***************************************************************************/
void ScaledDuoDragon() {
  const auto strike = CardId(CardPool::Ironclad, 108);
  auto killer = Warrior(kFirst, {strike, true});
  // 完美打击统计所有牌区的打击牌。两次高伤害均走正常出牌和伤害流程，不直接改写敌人生命。
  killer.permanentDeck.assign(700, {strike, true});
  auto helper = Warrior(kSecond);
  helper.permanentDeck.clear();
  Fight f({std::move(killer), std::move(helper)}, true);
  Check(f.Enemy().combatant.maxHp == 933 &&
            f.Status(kDragonGreedViewStatus) == 28,
        "双人巨龙应按 2.8 倍开战并发布实际贪婪倍率");
  const auto& previews = f.Enemy().intent->previews;
  Check(std::any_of(previews.begin(), previews.end(),
                    [](const auto& preview) {
                      return preview.kind == IntentKind::Block &&
                             preview.amount == 84;
                    }),
        "双人 G1 应预告 84 格挡");
  f.Next();
  Check(f.Enemy().combatant.block == 112 && f.Status(kStrengthStatus) == 12,
        "G1 实发 84 格挡和 28 贪婪盾，剩余能量仍只提供 12 力量");
  f.Play(0, strike);
  f.Expect(Move::W1);
  Check(f.Enemy().phase == 2 && f.Enemy().combatant.hp == 933 &&
            f.Enemy().combatant.maxHp == 933 &&
            f.Status(kStrengthStatus) == 0 &&
            f.Status(kDragonTransitionGuardViewStatus) == 1,
        "第二条生命同样为 933，换阶段照常清力量并保护");
  f.Next();
  f.Expect(Move::W2);
  Check(std::any_of(f.Enemy().intent->previews.begin(),
                    f.Enemy().intent->previews.end(),
                    [](const auto& preview) {
                      return preview.kind == IntentKind::Attack &&
                             preview.amount == 15;
                    }),
        "双人倍率不应放大 W2 的基础攻击");
  f.Play(0, strike);
  Check(f.frame.snapshot.outcome == BattleOutcome::Victory,
        "双人缩放后的第二条生命可正常击败");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行巨龙相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    DefinitionsAndReplanning();
    RepeatAndRetarget();
    TwoLives(false);
    TwoLives(true);
    CoinConversionAndOverflow();
    BurnOverflow();
    GreedPower();
    PoisonOpening();
    ScaledDuoDragon();
    std::cout
        << "[PASS] 巨龙单双人双阶段、九招、沉睡、人工制品、金币转化、灼伤溢出与最终击杀\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
