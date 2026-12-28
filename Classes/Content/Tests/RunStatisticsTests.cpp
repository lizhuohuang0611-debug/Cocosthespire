/***************************************************************************
  文件名称：RunStatisticsTests.cpp
  功    能：验证整局冒险统计相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 AdventureRun、AdventureSave 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <stdexcept>

#include "Content/AdventureRun.h"
#include "Content/AdventureSave.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId kWarrior{73}, kHunter{19};
constexpr BattleId kFirst{101}, kRetry{102}, kNext{103};
constexpr std::uint64_t kBattleSeed = 42;
const auto kStrike = CardId(CardPool::Ironclad, 113);
const auto kReplay = CardId(CardPool::Ironclad, 314);
const auto kBloodletting = CardId(CardPool::Ironclad, 216);
const auto kPoison = CardId(CardPool::Silent, 114);
const auto kBlock = CardId(CardPool::Silent, 115);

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
  函数名称：Route
  功    能：获取路线信息。
  输入参数：stage：当前章节；types：允许的类型。
  返 回 值：本章地图及房间连接关系。
  说    明：供整局冒险统计相关用例使用。
 ***************************************************************************/
StageMap Route(int stage, std::initializer_list<RoomType> types) {
  StageMap map;
  map.stage = stage;
  if (stage == 1) map.boss = StageBoss::Taotie;
  for (const auto type : types) {
    const auto index = map.nodes.size();
    if (index) map.nodes.back().next.push_back(index);
    map.nodes.push_back({1, static_cast<int>(index + 1), type, {}});
  }
  return map;
}

/***************************************************************************
  函数名称：Warrior
  功    能：获取战士信息。
  输入参数：deck：玩家永久牌组；hp：当前生命值，默认为 80；maxHp：生命上限，默认为 80。
  返 回 值：冒险席位。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
AdventureSeat Warrior(std::vector<DeckEntry> deck, int hp = 80,
                      int maxHp = 80) {
  return {kWarrior, kIroncladCharacter,
          AncientResult{ancient::C01, std::move(deck), hp, maxHp}};
}

/***************************************************************************
  函数名称：Enemy
  功    能：获取敌人信息。
  输入参数：snapshot：已发布的战斗状态快照。
  返 回 值：对应的战斗实体编号。
  说    明：处理过程中调用 Check。
 ***************************************************************************/
EntityId Enemy(const BattleSnapshot& snapshot) {
  const auto enemy =
      std::max_element(snapshot.enemies.begin(), snapshot.enemies.end(),
                       [](const auto& a, const auto& b) {
                         return a.combatant.hp < b.combatant.hp;
                       });
  Check(enemy != snapshot.enemies.end() && enemy->combatant.hp > 0,
        "no living enemy");
  return enemy->combatant.id;
}

/***************************************************************************
  函数名称：Play
  功    能：在测试战斗中打出指定卡牌。
  输入参数：run：所属的冒险会话；player：玩家身份；n：客户端序号参数；face：牌面；
            targets：按选择顺序提供的目标集合，默认为 {}。
  返 回 值：命令及其序号。
  说    明：处理过程中调用 run.Snapshot、Check。
 ***************************************************************************/
CommandEnvelope Play(const AdventureRun& run, PlayerId player, ClientSequence n,
                     DeckEntry face, std::vector<EntityId> targets = {}) {
  const auto s = run.Snapshot();
  const auto seat =
      std::find_if(s.players.begin(), s.players.end(),
                   [&](const auto& p) { return p.player == player; });
  Check(seat != s.players.end(), "fixture seat missing");
  const auto card =
      std::find_if(seat->hand.begin(), seat->hand.end(), [&](const auto& c) {
        return c.definition == face.definition && c.upgraded == face.upgraded;
      });
  Check(card != seat->hand.end(), "fixture card missing");
  return {s.stamp, player, CommandId{n}, n,
          PlayCardCommand{card->id, std::move(targets)}};
}

/***************************************************************************
  函数名称：Submit
  功    能：向被测接口提交操作。
  输入参数：run：所属的冒险会话；command：待提交的战斗操作。
  返 回 值：战斗帧。
  说    明：处理过程中调用 run.Submit、Check。
 ***************************************************************************/
BattleFrame Submit(AdventureRun& run, const CommandEnvelope& command) {
  auto update = run.Submit(command.claimedPlayer, command);
  Check(update.frame && !update.stopped && !update.results.empty() &&
            update.results.front().state == CommandState::Resolved,
        "fixture command did not resolve");
  return std::move(*update.frame);
}

/***************************************************************************
  函数名称：EndTurn
  功    能：计算战斗帧中的结束回合。
  输入参数：run：所属的冒险会话；player：玩家身份；n：客户端序号参数。
  返 回 值：战斗帧。
  说    明：处理过程中调用 Submit、run.Snapshot。
 ***************************************************************************/
BattleFrame EndTurn(AdventureRun& run, PlayerId player, ClientSequence n) {
  return Submit(
      run, {run.Snapshot().stamp, player, CommandId{n}, n, EndTurnCommand{}});
}

/***************************************************************************
  函数名称：Plays
  功    能：计算64 位无符号整数中的出牌。
  输入参数：seat：当前席位；face：牌面。
  返 回 值：出牌。
  说    明：供整局冒险统计相关用例使用。
 ***************************************************************************/
std::uint64_t Plays(const SeatStatistics& seat, DeckEntry face) {
  for (const auto& usage : seat.cards) {
    if (usage.card.definition == face.definition &&
        usage.card.upgraded == face.upgraded)
      return usage.plays;
  }
  return 0;
}

/***************************************************************************
  函数名称：CheckLiveEventsAndRollback
  功    能：验证存活事件与回滚的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Route、run.Statistics。
 ***************************************************************************/
void CheckLiveEventsAndRollback() {
  auto warrior = Warrior({{kReplay, true},
                          {kStrike, false},
                          {kStrike, true},
                          {kBloodletting, false}},
                         75);
  warrior.ancient->potionRequest = Rarity::Common;
  const AdventureSeat hunter{
      kHunter, kSilentCharacter,
      AncientResult{ancient::C01, {{kPoison, true}, {kBlock, true}}, 70, 70}};
  auto map = Route(1, {RoomType::Boss});
  map.boss =
      StageBoss::Medusa;  // 联机开场有 22 点格挡，没有阻止中毒的人工制品。
  AdventureRun run({warrior, hunter}, map, 4, {}, {}, AdventureMode::Campaign,
                   std::nullopt, true);
  const auto initial = run.Statistics();
  Check(initial.id.size() == 32 && initial.startedAt != 0 &&
            initial.seed == 4 && !initial.partial && !initial.assisted &&
            !initial.outcome && !initial.active && initial.fights.empty() &&
            initial.seats.size() == 2 && initial.seats[0].player == kWarrior &&
            initial.seats[1].player == kHunter &&
            initial.seats[1].character == kSilentCharacter,
        "fresh statistics identity or seat order is wrong");
  Check(run.OfferPotion(kWarrior, PotionId::BloodPotion) &&
            run.ResolvePotion(kWarrior, true) && run.Enter(0) &&
            run.StartBattle(kFirst, kBattleSeed).update.frame,
        "could not start coop boss");
  const auto opening = run.Statistics();
  Check(opening.active && opening.active->id == kFirst &&
            opening.active->rounds == 1 &&
            opening.active->room == RoomType::Boss &&
            opening.active->stage == 1 && opening.active->floor == 1 &&
            !run.Finish(),
        "start frame did not create a live first round");
  const auto enemy = Enemy(run.Snapshot());
  const auto playerEntity = run.Snapshot().players[0].combatant.id;
  const auto hunterEntity = run.Snapshot().players[1].combatant.id;
  Check(playerEntity != EntityId{static_cast<std::uint64_t>(kWarrior)} &&
            hunterEntity != EntityId{static_cast<std::uint64_t>(kHunter)},
        "fixture must separate entity and seat IDs");
  Submit(run, Play(run, kWarrior, 1, {kReplay, true}));
  const auto original = Play(run, kWarrior, 2, {kStrike, false}, {enemy});
  const auto hit = Submit(run, original);
  const auto duplicate = run.Submit(kWarrior, original);
  Check(!duplicate.frame &&
            duplicate.results.front().state == CommandState::Resolved,
        "command retransmission should only return the cached receipt");
  Submit(run, Play(run, kWarrior, 3, {kStrike, true}, {enemy}));
  Submit(run, Play(run, kWarrior, 4, {kBloodletting, false}));
  const auto potion = static_cast<PotionDefinitionId>(PotionId::BloodPotion);
  Submit(run, {run.Snapshot().stamp, kWarrior, CommandId{5}, 5,
               UsePotionCommand{potion, {}, 0}});
  Submit(run, Play(run, kHunter, 1, {kPoison, true}, {enemy}));
  Submit(run, Play(run, kHunter, 2, {kBlock, true}));
  EndTurn(run, kWarrior, 6);
  const auto enemyTurn = EndTurn(run, kHunter, 3);
  const auto live = run.Statistics();
  Check(live.active && live.fights.empty() && !live.outcome &&
            live.active->rounds == 2,
        "live attempt must not have been committed");
  Check(live.seats[0].totals.plays == 6 && live.active->seats[0].plays == 6 &&
            Plays(live.seats[0], {kStrike, false}) == 2 &&
            Plays(live.seats[0], {kStrike, true}) == 2 &&
            live.seats[1].totals.plays == 2 &&
            Plays(live.seats[1], {kPoison, true}) == 1,
        "plays must count each actual replay and separate forms and seats");
  const auto& warriorTotal = live.seats[0].totals;
  const auto& hunterTotal = live.seats[1].totals;
  Check(warriorTotal.damage == 26 && warriorTotal.enemyBlock == 22 &&
            warriorTotal.healing == 8 && warriorTotal.taken >= 3 &&
            hunterTotal.damage == 0 && hunterTotal.enemyBlock == 0,
        "damage, enemy block, self damage, or actual healing is wrong");
  Check(std::count_if(hit.events.begin(), hit.events.end(),
                      [](const auto& e) {
                        return std::holds_alternative<CardPlayedEvent>(e.data);
                      }) == 2,
        "fixture did not exercise a real replay");
  std::uint64_t poisonLost = 0, blocked = 0, hurt = 0;
  for (const auto& event : enemyTurn.events) {
    const auto* damage = std::get_if<DamageAppliedEvent>(&event.data);
    if (!damage) continue;
    if (damage->target == enemy && damage->kind == DamageKind::Poison &&
        !damage->source) {
      poisonLost += damage->hpLost;
    }
    if (damage->target == hunterEntity) {
      blocked += damage->blockAbsorbed;
      hurt += damage->hpLost;
    }
  }
  Check(poisonLost > 0 && live.unattributed == poisonLost &&
            live.active->unattributed == poisonLost && blocked > 0 &&
            hunterTotal.block == blocked && hunterTotal.taken == hurt,
        "unowned poison and actual absorbed player block are wrong");
  auto entrance = run.Checkpoint();
  Check(entrance && entrance->statistics &&
            entrance->statistics->id == initial.id &&
            !entrance->statistics->active &&
            entrance->statistics->fights.empty() &&
            entrance->statistics->seats[0].totals.plays == 0 &&
            entrance->statistics->seats[0].cards.empty() &&
            entrance->statistics->unattributed == 0,
        "entrance checkpoint leaked live statistics");
  AdventureRun restored(*entrance);
  Check(
      restored.Statistics().id == initial.id &&
          !restored.Statistics().partial &&
          !restored.StartBattle(kFirst, kBattleSeed).update.frame &&
          restored.StartBattle(kRetry, kBattleSeed).update.frame &&
          restored.Statistics().active->id == kRetry &&
          restored.Statistics().seats[0].totals.plays == 0,
      "restoring an entrance must retain run identity but start a clean battle");
  Check(run.Cancel(kFirst) && !run.Statistics().active &&
            run.Statistics().seats[0].totals.plays == 0 &&
            run.Statistics().seats[1].cards.empty() &&
            run.Statistics().unattributed == 0 &&
            run.StartBattle(kRetry, kBattleSeed).update.frame &&
            run.Statistics().active->id == kRetry,
        "cancel/restart kept a previous attempt");
  entrance->statistics.reset();
  AdventureRun legacy(std::move(*entrance));
  Check(
      legacy.Statistics().partial && legacy.Statistics().id != initial.id &&
          legacy.Statistics().seats[0].deck.size() ==
              initial.seats[0].deck.size(),
      "legacy restore must create a fresh partial identity with current decks");
}

/***************************************************************************
  函数名称：CheckAttackAssists
  功    能：验证攻击协助的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Route、Warrior。
 ***************************************************************************/
void CheckAttackAssists() {
  const auto blaze = CardId(CardPool::Ironclad, 402);
  const auto blind = CardId(CardPool::Colorless, 20);
  const auto shackles = CardId(CardPool::Colorless, 1);
  const auto expectAssists = [](const BattleFrame& frame, int count,
                                int prevented, int bonus) {
    int observed = 0;
    for (const auto& event : frame.events) {
      const auto* aid = std::get_if<AllyAttackAssistEvent>(&event.data);
      if (!aid) continue;
      Check(
          aid->player == kHunter && aid->prevented == prevented &&
              aid->bonus == bonus,
          "assist must credit the status source's seat with the exact attack delta");
      ++observed;
    }
    Check(observed == count,
          "assist event count did not match aided attack segments");
  };
  for (const auto debuff : {blind, shackles}) {
    auto map = Route(1, {RoomType::Boss});
    map.boss = StageBoss::
        Medusa;  // 22 opening block in co-op; two 5-damage segments per seat.
    const bool usePotion = debuff == shackles;
    const int bonusPerHit = usePotion ? 2 : 5;
    AdventureSeat ally{
        kHunter, kIroncladCharacter,
        AncientResult{ancient::C01, {{blaze, false}, {debuff, false}}, 80, 80}};
    if (usePotion) ally.ancient->potionRequest = Rarity::Common;
    AdventureRun run({Warrior({{kStrike, false}}), ally}, map, 4, {}, {},
                     AdventureMode::Campaign, std::nullopt, true);
    if (usePotion) {
      Check(run.OfferPotion(kHunter, PotionId::StrengthPotion) &&
                run.ResolvePotion(kHunter, true),
            "could not stock a shipped ally-strength potion");
    }
    Check(run.Enter(0) && run.StartBattle(kFirst, kBattleSeed).update.frame,
          "could not start assist fixture");
    const auto opening = run.Snapshot();
    const auto enemy = Enemy(opening);
    const auto attacker = opening.players[0].combatant.id;
    const auto potion =
        static_cast<PotionDefinitionId>(PotionId::StrengthPotion);
    const auto buff =
        usePotion ? CommandEnvelope{opening.stamp, kHunter, CommandId{1}, 1,
                                    UsePotionCommand{potion, {attacker}, 0}}
                  : Play(run, kHunter, 1, {blaze, false}, {attacker});
    expectAssists(Submit(run, buff), 0, 0, 0);
    const auto strike = Play(run, kWarrior, 1, {kStrike, false}, {enemy});
    const auto hits = Submit(run, strike);
    expectAssists(hits, 2, 0, bonusPerHit);
    Check(!run.Submit(kWarrior, strike).frame,
          "retransmitted attack published another frame");
    expectAssists(Submit(run, Play(run, kHunter, 2, {debuff, false}, {enemy})),
                  0, 0, 0);
    expectAssists(EndTurn(run, kWarrior, 2), 0, 0, 0);
    const int preventedPerHit = debuff == blind ? 2 : 5;
    const auto turn = EndTurn(run, kHunter, 3);
    expectAssists(turn, 2, preventedPerHit,
                  0);  // 施加减益者保护自己时不计协助。
    const auto live = run.Statistics();
    Check(
        live.active && live.seats[0].totals.allyBonus == 0 &&
            live.seats[0].totals.allyPrevented == 0 &&
            live.seats[0].totals.enemyBlock == 10 + 2 * bonusPerHit &&
            live.seats[0].totals.damage == 0 &&
            live.seats[0].totals.taken == 2 * (5 - preventedPerHit) &&
            live.seats[1].totals.allyBonus == 2 * bonusPerHit &&
            live.seats[1].totals.allyPrevented == 2 * preventedPerHit &&
            live.active->seats[1].allyBonus == 2 * bonusPerHit &&
            live.active->seats[1].allyPrevented == 2 * preventedPerHit,
        "fight and recap must report pre-block assist separately from actual damage");
    const auto entrance = run.Checkpoint();
    Check(entrance && entrance->statistics &&
              entrance->statistics->seats[1].totals.allyPrevented == 0 &&
              entrance->statistics->seats[1].totals.allyBonus == 0,
          "live assist leaked into entrance checkpoint");
    if (debuff == shackles) {
      Check(run.Cancel(kFirst) && !run.Statistics().active &&
                run.Statistics().seats[1].totals.allyBonus == 0 &&
                run.Statistics().seats[1].totals.allyPrevented == 0,
            "canceled assist was kept");
      continue;
    }
    ClientSequence warriorSeq = 3, allySeq = 4;
    for (int round = 0; round < 25 && !run.Snapshot().outcome; ++round) {
      if (run.Snapshot().players[0].combatant.hp > 0)
        EndTurn(run, kWarrior, warriorSeq++);
      if (!run.Snapshot().outcome && run.Snapshot().players[1].combatant.hp > 0)
        EndTurn(run, kHunter, allySeq++);
    }
    Check(run.Snapshot().outcome == BattleOutcome::Defeat && run.Finish(),
          "could not settle real assist fight");
    const auto saved = run.Checkpoint();
    Check(saved.has_value(), "settled assist fight missing checkpoint");
    const auto decoded = DecodeAdventure(EncodeAdventure(*saved));
    Check(decoded.has_value(),
          "could not decode the in-memory assist checkpoint");
    const auto restored = AdventureRun(*decoded).Statistics();
    Check(!restored.active && !restored.allyPartial &&
              restored.fights.size() == 1 &&
              restored.seats[1].totals.allyBonus == 10 &&
              restored.seats[1].totals.allyPrevented == 6 &&
              restored.fights[0].seats[1].allyBonus == 10 &&
              restored.fights[0].seats[1].allyPrevented == 6,
          "settled assists must survive replay-free save and restore");
  }
}

/***************************************************************************
  函数名称：PlaySoloToEnd
  功    能：出牌单人转为结束。
  输入参数：run：所属的冒险会话；attack：是否当前攻击；attackCard：攻击牌，默认为 kStrike。
  返 回 值：当前发布状态的快照副本。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
BattleSnapshot PlaySoloToEnd(AdventureRun& run, bool attack,
                             CardDefinitionId attackCard = kStrike) {
  for (ClientSequence n = 1; n <= 300; ++n) {
    const auto s = run.Snapshot();
    if (s.outcome) return s;
    const auto& player = s.players.front();
    const auto card = std::find_if(
        player.hand.begin(), player.hand.end(), [&](const auto& c) {
          return c.definition == attackCard && c.energyCost <= player.energy;
        });
    if (attack && card != player.hand.end()) {
      Submit(run, {s.stamp, kWarrior, CommandId{n}, n,
                   PlayCardCommand{card->id, {Enemy(s)}}});
    } else {
      EndTurn(run, kWarrior, n);
    }
  }
  throw std::runtime_error("battle did not terminate");
}

/***************************************************************************
  类型名称：FirstPick
  功    能：组织首个选择的均匀索引。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct FirstPick : DecisionRandom {
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：以 0 为依据。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count != 0, "empty reward choice");
    return 0;
  }
};

/***************************************************************************
  函数名称：CheckSettlementAndDeck
  功    能：验证结算与牌组的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Route、Check。
 ***************************************************************************/
void CheckSettlementAndDeck() {
  const auto hero = Warrior(std::vector<DeckEntry>(10, {kStrike, true}));
  AdventureRun run({hero}, Route(1, {RoomType::Monster, RoomType::Monster}), 7);
  FirstPick random;
  std::uint64_t priorPlays = 0;
  for (const auto [floor, id] : {std::pair{1, kFirst}, std::pair{2, kNext}}) {
    Check(run.Enter(floor - 1) &&
              run.StartBattle(id, kBattleSeed).update.frame &&
              PlaySoloToEnd(run, true).outcome == BattleOutcome::Victory,
          "expected a real monster victory");
    const auto terminal = run.Statistics();
    const auto active = terminal.active;
    Check(active && active->id == id && active->floor == floor &&
              active->room == RoomType::Monster &&
              active->outcome == BattleOutcome::Victory &&
              terminal.fights.size() == floor - 1 &&
              active->seats[0].plays > 0 &&
              terminal.seats[0].totals.plays ==
                  priorPlays + active->seats[0].plays &&
              Plays(terminal.seats[0], {kStrike, true}) ==
                  terminal.seats[0].totals.plays &&
              !terminal.outcome,
          "a terminal frame is still provisional before Finish");
    Check(run.Finish() && !run.Finish() && !run.Checkpoint(),
          "only the first Finish should settle a battle");
    const auto committed = run.Statistics();
    Check(
        !committed.active && !committed.outcome &&
            committed.fights.size() == floor &&
            committed.fights.back().outcome == BattleOutcome::Victory &&
            committed.seats[0].totals.plays == terminal.seats[0].totals.plays &&
            committed.seats[0].totals.damage ==
                terminal.seats[0].totals.damage &&
            committed.seats[0].deck.size() == 9 + floor,
        "Finish must commit without duplicating the live counters");
    const auto reward = run.OpenCards(id, kWarrior, random);
    Check(reward && !reward->choices.empty() && run.ChooseCard(id, kWarrior, 0),
          "failed to take post-fight card");
    const auto ready = run.Statistics();
    Check(
        ready.seats[0].deck.size() == 10 + floor &&
            ready.seats[0].deck.back().definition ==
                reward->choices[0].definition &&
            ready.seats[0].deck.back().upgraded == reward->choices[0].upgraded,
        "statistics must project the actual new permanent deck");
    priorPlays = ready.seats[0].totals.plays;
  }
  AdventureRun restored(run.Checkpoint().value());
  auto stable = restored.Statistics();
  Check(stable.id == run.Statistics().id && !stable.partial && !stable.active &&
            stable.fights.size() == 2 &&
            stable.seats[0].totals.plays == priorPlays &&
            stable.seats[0].deck.size() == 12,
        "stable committed stats and current deck must survive restore");
  stable.seats[0].deck.clear();
  Check(restored.Statistics().seats[0].deck.size() == 12,
        "Statistics must return an independent copy");
}

/***************************************************************************
  类型名称：CapturedAttempt
  功    能：保存已捕获尝试相关的begins、上一次待处理、上一次胜负。
  说    明：包含 begins、lastPending、lastOutcome 字段。
 ***************************************************************************/
struct CapturedAttempt {
  int begins = 0, frames = 0, completed = 0, abandoned = 0, aborted = 0;
  bool lastPending = false;
  std::optional<BattleOutcome> lastOutcome;
};

/***************************************************************************
  类型名称：ProbeCapture
  功    能：组织探针捕获的开始、观察。
  说    明：继承 ReplayCapture，实现 Begin、Observe、Complete。
 ***************************************************************************/
class ProbeCapture final : public ReplayCapture {
 public:
  /***************************************************************************
    函数名称：ProbeCapture
    功    能：初始化 ProbeCapture 对象，接收结果。
    输入参数：result：上一步的处理结果，通过引用传入。
    返 回 值：无。
    说    明：由 ProbeCapture 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit ProbeCapture(CapturedAttempt& result) : result_(result) {}
  /***************************************************************************
    函数名称：Begin
    功    能：初始化当前测试场景。
    输入参数：未命名参数：字符串对象；未命名参数：战斗统计对象；未命名参数：入场配置对象。
    返 回 值：无。
    说    明：覆写基类的 Begin 接口。
   ***************************************************************************/
  void Begin(const std::string&, const FightStatistics&,
             const BattleSetup&) noexcept override {
    ++result_.begins;
  }
  /***************************************************************************
    函数名称：Observe
    功    能：记录测试接收到的战斗更新。
    输入参数：frame：当前状态帧；未命名参数：命令及其序号。
    返 回 值：无。
    说    明：覆写基类的 Observe 接口。
   ***************************************************************************/
  void Observe(const BattleFrame& frame,
               const CommandEnvelope*) noexcept override {
    ++result_.frames;
    result_.lastPending = frame.snapshot.pendingChoice.has_value();
    result_.lastOutcome = frame.snapshot.outcome;
  }
  /***************************************************************************
    函数名称：Complete
    功    能：结束测试记录并返回结果。
    输入参数：未命名参数：胜负结果。
    返 回 值：完成。
    说    明：以 77 为依据。
   ***************************************************************************/
  std::uint64_t Complete(BattleOutcome) noexcept override {
    ++result_.completed;
    return 77;
  }
  /***************************************************************************
    函数名称：CompleteAbandoned
    功    能：取得完成已放弃。
    输入参数：无。
    返 回 值：完成已放弃。
    说    明：以 88 为依据。
   ***************************************************************************/
  std::uint64_t CompleteAbandoned() noexcept override {
    ++result_.abandoned;
    return 88;
  }
  /***************************************************************************
    函数名称：Abort
    功    能：中止当前测试记录。
    输入参数：无。
    返 回 值：无。
    说    明：覆写基类的 Abort 接口。
   ***************************************************************************/
  void Abort() noexcept override { ++result_.aborted; }

 private:
  CapturedAttempt& result_;
};

/***************************************************************************
  函数名称：CheckAbandonment
  功    能：验证Abandonment的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Warrior、Route。
 ***************************************************************************/
void CheckAbandonment() {
  const auto grit = CardId(CardPool::Ironclad, 120);
  const auto hero = Warrior(
      {{kStrike, true}, {kBloodletting, false}, {grit, true}, {grit, true}},
      75);
  const auto map = Route(1, {RoomType::Monster, RoomType::Monster});
  CapturedAttempt capture;
  AdventureRun run({hero}, map, 4);
  run.SetReplayCapture(std::make_unique<ProbeCapture>(capture));
  Check(run.CanAbandon() && run.Enter(0) &&
            run.StartBattle(kFirst, kBattleSeed).update.frame,
        "solo campaign should be eligible even after starting a battle");
  const auto entrance = run.Checkpoint();
  Check(entrance && entrance->statistics,
        "active campaign missing entrance checkpoint");
  Submit(run, Play(run, kWarrior, 1, {kStrike, true}, {Enemy(run.Snapshot())}));
  Submit(run, Play(run, kWarrior, 2, {kBloodletting, false}));
  const auto waiting =
      run.Submit(kWarrior, Play(run, kWarrior, 3, {grit, true}));
  Check(waiting.frame && waiting.frame->snapshot.pendingChoice &&
            !waiting.results.empty() &&
            waiting.results.front().state == CommandState::WaitingForInput,
        "fixture did not reach a real card choice");
  const auto& choice = *waiting.frame->snapshot.pendingChoice;
  const CommandEnvelope reply{
      waiting.frame->snapshot.stamp, kWarrior, CommandId{4}, 4,
      ChooseCardsCommand{choice.request,
                         {std::get<CardInstanceId>(choice.options.front())}}};
  const auto live = run.Statistics();
  const auto before = run.Resources().Players().front();
  Check(live.active && live.active->seats[0].plays >= 2 &&
            live.active->seats[0].taken > 0 &&
            run.Snapshot().players[0].combatant.hp < before.hp,
        "fixture did not create live statistics and HP loss");
  Check(
      run.Abandon() && !run.CanAbandon() && !run.Abandon() && !run.Won() &&
          !run.Checkpoint() && !run.CurrentRoomNeedsResume() &&
          !run.Snapshot().pendingChoice && !run.Snapshot().outcome,
      "abandonment must be irreversible, close the choice, and not invent an outcome");
  const auto archived = run.Statistics();
  const auto& after = run.Resources().Players().front();
  Check(IsTerminalRun(archived) && archived.abandoned && !archived.outcome &&
            !archived.active && archived.fights.size() == 1 &&
            archived.fights[0].abandoned && !archived.fights[0].outcome &&
            archived.fights[0].replayAttempt == 88 &&
            archived.fights[0].rounds == live.active->rounds &&
            archived.fights[0].seats[0].taken == live.active->seats[0].taken &&
            archived.seats[0].totals.plays == live.seats[0].totals.plays &&
            Plays(archived.seats[0], {kStrike, true}) == 1 &&
            after.hp == before.hp && after.gold == before.gold &&
            archived.seats[0].deck.size() == before.deck.size(),
        "abandonment must commit real contributions only");
  Check(capture.begins == 1 && capture.frames == 4 && capture.lastPending &&
            !capture.lastOutcome && capture.abandoned == 1 &&
            capture.completed == 0 && capture.aborted == 0,
        "only the real gameplay frames may reach the abandoned recording");
  Check(!run.Submit(kWarrior, reply).frame && !run.Enter(0) && !run.Enter(1) &&
            run.StartBattle(kNext, kBattleSeed).error && !run.Finish() &&
            !run.DebugAddGold(1) && !run.UsePotionOutsideBattle(kWarrior, 0),
        "an abandoned campaign must not accept later actions");

  auto tampered = *entrance;
  const auto checkpoint = EncodeAdventure(tampered);
  const auto originalStats = EncodeRunStatistics(*tampered.statistics);
  const auto abandonedStats = EncodeRunStatistics(archived);
  const auto offset = checkpoint.rfind(originalStats);
  Check(!originalStats.empty() && !abandonedStats.empty() &&
            offset != std::string::npos && offset >= 4,
        "fixture lacks embedded statistics");
  auto injected = checkpoint.substr(0, offset - 4);
  for (int i = 0; i < 4; ++i)
    injected.push_back(
        static_cast<char>((abandonedStats.size() >> (i * 8)) & 0xff));
  injected += abandonedStats;
  tampered.statistics = archived;
  Check(EncodeAdventure(tampered).empty() && !DecodeAdventure(injected),
        "abandoned history is not a valid adventure checkpoint");
  bool rejected = false;
  try {
    AdventureRun resumed(std::move(tampered));
  } catch (const std::invalid_argument&) {
    rejected = true;
  }
  Check(rejected,
        "direct checkpoint construction must reject abandoned history");

  AdventureRun tutorial({hero}, map, 4, {}, {}, AdventureMode::Tutorial);
  AdventureRun practice({hero}, map, 4, {}, {}, AdventureMode::BattleTest);
  const AdventureSeat ally{kHunter, kSilentCharacter};
  AdventureRun duo({hero, ally}, map, 4);
  Check(!tutorial.CanAbandon() && !tutorial.Abandon() &&
            !practice.CanAbandon() && !practice.Abandon() &&
            !duo.CanAbandon() && !duo.Abandon(),
        "tutorial, battle test and online seats cannot abandon");

  AdventureRun onMap({hero}, map, 4);
  Check(onMap.Abandon() && onMap.Statistics().fights.empty() &&
            !onMap.Statistics().outcome,
        "map abandonment must not create a fight");
}

/***************************************************************************
  函数名称：CheckAbandonmentAfterVictory
  功    能：验证Abandonment之后胜利的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Route、run.SetReplayCapture。
 ***************************************************************************/
void CheckAbandonmentAfterVictory() {
  const auto hero = Warrior(std::vector<DeckEntry>(10, {kStrike, true}));
  const auto map = Route(1, {RoomType::Monster});
  for (const bool settled : {false, true}) {
    CapturedAttempt capture;
    AdventureRun run({hero}, map, 7);
    run.SetReplayCapture(std::make_unique<ProbeCapture>(capture));
    Check(run.Enter(0) && run.StartBattle(kFirst, kBattleSeed).update.frame &&
              PlaySoloToEnd(run, true).outcome == BattleOutcome::Victory,
          "fixture needs a real fight victory");
    if (settled)
      Check(run.Finish() && run.PendingCardRewardGroup(kWarrior),
            "reward should remain unclaimed");
    const auto before = run.Resources().Players().front();
    Check(run.CanAbandon() && run.Abandon(),
          "non-final victory still allows abandonment");
    const auto history = run.Statistics();
    const auto& after = run.Resources().Players().front();
    Check(
        history.abandoned && history.fights.size() == 1 &&
            !history.fights[0].abandoned &&
            history.fights[0].outcome == BattleOutcome::Victory &&
            history.fights[0].replayAttempt == 77 &&
            after.gold == before.gold && after.hp == before.hp &&
            after.deck.size() == before.deck.size() &&
            !run.PendingCardRewardGroup(kWarrior) &&
            !run.ResolvePotion(kWarrior, true) && capture.completed == 1 &&
            capture.abandoned == 0,
        "abandoning after a real victory preserves committed state but must not grant remaining rewards");
  }
}

/***************************************************************************
  函数名称：CheckOutcomesAndAssistance
  功    能：验证结果与协助的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、Check、loss.Enter。
 ***************************************************************************/
void CheckOutcomesAndAssistance() {
  const AdventureSeat hero{kWarrior, kIroncladCharacter};
  const auto bossMap = Route(1, {RoomType::Boss});
  AdventureRun loss({hero}, bossMap, 4);
  Check(loss.Enter(0) && loss.StartBattle(kFirst, kBattleSeed).update.frame &&
            PlaySoloToEnd(loss, false).outcome == BattleOutcome::Defeat &&
            !loss.Statistics().outcome && !loss.CanAbandon() &&
            !loss.Abandon() && loss.Finish() && !loss.CanAbandon(),
        "expected a real committed defeat");
  const auto defeated = loss.Statistics();
  Check(defeated.outcome == BattleOutcome::Defeat && !defeated.assisted &&
            !defeated.active && defeated.fights.size() == 1 &&
            defeated.fights[0].outcome == BattleOutcome::Defeat &&
            defeated.seats[0].totals.downs == 1 &&
            defeated.seats[0].totals.taken == 80,
        "defeat must retain actual loss and down events");

  const auto dragonMap = Route(4, {RoomType::Dragon});
  const auto perfectStrike = CardId(CardPool::Ironclad, 108);
  AdventureRun dragon(
      {Warrior(std::vector<DeckEntry>(30, {perfectStrike, true}), 2000, 2000)},
      dragonMap, 4);
  Check(dragon.Enter(0) && dragon.StartBattle(kFirst, kBattleSeed).update.frame,
        "failed to start dragon battle");
  Check(PlaySoloToEnd(dragon, true, perfectStrike).outcome ==
            BattleOutcome::Victory,
        "expected to defeat both real dragon phases");
  Check(!dragon.Statistics().outcome && !dragon.CanAbandon() &&
            !dragon.Abandon() && dragon.Finish() && dragon.Won() &&
            !dragon.CanAbandon(),
        "expected committed dragon victory");
  const auto won = dragon.Statistics();
  Check(won.outcome == BattleOutcome::Victory && !won.assisted && !won.active &&
            won.fights.size() == 1 && won.fights[0].room == RoomType::Dragon,
        "final dragon victory must mark the formal run won");

  AdventureRun assisted({hero}, bossMap, 4);
  Check(assisted.Enter(0) &&
            assisted.StartBattle(kFirst, kBattleSeed).update.frame &&
            !assisted.DebugWin(kRetry).frame &&
            !assisted.Statistics().assisted && assisted.DebugAddGold(1) &&
            assisted.Statistics().assisted &&
            assisted.Checkpoint()->statistics->assisted &&
            assisted.Cancel(kFirst) && assisted.Statistics().assisted,
        "debug gold must mark the run assisted even on rollback");
  AdventureRun debugWin({hero}, bossMap, 4);
  Check(debugWin.Enter(0) &&
            debugWin.StartBattle(kFirst, kBattleSeed).update.frame &&
            debugWin.DebugWin(kFirst).frame && debugWin.Finish(),
        "debug win did not settle");
  const auto debug = debugWin.Statistics();
  Check(debug.assisted && debug.fights.size() == 1 &&
            debug.seats[0].totals.damage == 0,
        "debug victory must be flagged and must not infer fake damage");
  AdventureRun practice({hero}, dragonMap, 4, {}, {},
                        AdventureMode::BattleTest);
  Check(practice.Enter(0) &&
            practice.StartBattle(kFirst, kBattleSeed).update.frame &&
            practice.DebugWin(kFirst).frame && !practice.Finish() &&
            !practice.Checkpoint() && practice.Statistics().assisted &&
            !practice.Statistics().outcome &&
            practice.Statistics().fights.empty(),
        "battle tests must not yield formal history");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行整局冒险统计相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckLiveEventsAndRollback();
    CheckAttackAssists();
    CheckSettlementAndDeck();
    CheckAbandonment();
    CheckAbandonmentAfterVictory();
    CheckOutcomesAndAssistance();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
