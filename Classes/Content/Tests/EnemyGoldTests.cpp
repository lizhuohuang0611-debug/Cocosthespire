#include <algorithm>
#include <iostream>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>

#include "Battle/Systems/EnemyGold.h"
#include "Content/AdventureRun.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId a{3}, b{7};
constexpr BattleId first{101}, retry{102};
constexpr EncounterGroup w08{EncounterPool::Weak, 2, 4};
constexpr auto defend = CardId(CardPool::Ironclad, 2);
constexpr auto heavy = CardId(CardPool::Ironclad, 202);
constexpr AdventureBalance loot{15, 15, 35, 35, 0};

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

StageMap Map() {
  StageMap map;
  map.stage = w08.stage;
  map.nodes.push_back({1, 1, RoomType::Monster, {}});
  return map;
}

std::uint64_t MapSeed() {
  for (std::uint64_t seed = 0; seed < 128; ++seed) {
    StageEncounters rooms(Map(), seed);
    const auto room = rooms.Enter(0);
    if (room && room->encounter && room->encounter->group == w08.group)
      return seed;
  }
  throw std::runtime_error("未生成窃金鼠测试遭遇");
}

AdventureSeat Seat(PlayerId owner, int gold, int hp = 80) {
  AncientResult start{ancient::C01,
                      {{defend, true},
                       {defend, true},
                       {defend, true},
                       {heavy, true},
                       {heavy, true}},
                      hp,
                      80};
  start.goldBonus = gold - *FindCharacterInfo(kIroncladCharacter)->startingGold;
  return {owner, kIroncladCharacter, start};
}

void Start(AdventureRun& run, BattleId id = first) {
  const auto result = run.StartBattle(id, 99);
  Check(!result.error && !result.update.stopped && result.update.frame,
        "窃金鼠开战失败");
  const auto& setup = *run.StartedSetup();
  const auto& players = run.Resources().Players();
  Check(setup.encounter == *ResolveEncounter(w08, players.size()) &&
            setup.players.size() == players.size(),
        "未按房间身份装配窃金鼠遭遇");
  for (std::size_t i = 0; i < players.size(); ++i) {
    Check(setup.players[i].player == players[i].player &&
              setup.players[i].gold == players[i].gold,
          "可信开战配置未保留原席位余额");
  }
}

bool Escaped(const EnemyView& enemy) {
  return enemy.combatant.hp == 0 &&
         std::any_of(enemy.combatant.statuses.begin(),
                     enemy.combatant.statuses.end(), [](const auto& status) {
                       return status.type == kEscapedViewStatus;
                     });
}

bool DiedIn(const BattleFrame& frame, EntityId target) {
  return std::any_of(
      frame.events.begin(), frame.events.end(), [=](const auto& entry) {
        const auto* death = std::get_if<EnemyDiedEvent>(&entry.data);
        return death && death->enemy == target;
      });
}

struct Fight {
  AdventureRun& run;
  std::map<PlayerId, ClientSequence> sequences;

  BattleFrame Send(PlayerId owner, BattleCommand cmd, bool replay = false) {
    const auto n = ++sequences[owner];
    const CommandEnvelope request{run.Snapshot().stamp, owner, CommandId{n}, n,
                                  std::move(cmd)};
    auto update = run.Submit(owner, request);
    Check(update.frame && !update.stopped && !update.results.empty() &&
              update.results.front().state == CommandState::Resolved,
          "正常战斗命令未结算");
    if (replay) {
      const auto again = run.Submit(owner, request);
      Check(!again.frame && !again.stopped && !again.results.empty() &&
                again.results.front().state == CommandState::Resolved,
            "同一回合命令重传产生了新结算");
    }
    return std::move(*update.frame);
  }

  BattleFrame Play(PlayerId owner, const CardView& card,
                   std::vector<EntityId> targets = {}) {
    return Send(owner, PlayCardCommand{card.id, std::move(targets)});
  }

  void Guard(PlayerId owner) {
    const auto snapshot = run.Snapshot();
    for (const auto& seat : snapshot.players) {
      if (seat.player != owner) continue;
      for (const auto& card : seat.hand) {
        if (card.definition != defend) continue;
        Play(owner, card);
        return;
      }
    }
    throw std::runtime_error("测试牌组没有防御");
  }

  BattleFrame EndRound() {
    BattleFrame frame;
    for (const auto& seat : run.Snapshot().players) {
      if (seat.combatant.hp > 0 && !seat.ready)
        frame = Send(seat.player, EndTurnCommand{}, true);
    }
    return frame;
  }

  void BlockBite() {
    const auto snapshot = run.Snapshot();
    const auto& thief = snapshot.enemies.front();
    std::vector<EntityId> living;
    for (const auto& seat : snapshot.players) {
      if (seat.combatant.hp > 0) living.push_back(seat.combatant.id);
    }
    Check(!living.empty() && thief.intent && thief.intent->targets == living,
          "撕咬未公布所有存活席位");
    for (const auto& seat : snapshot.players) {
      if (seat.combatant.hp > 0) Guard(seat.player);
    }
    const auto frame = EndRound();
    std::vector<EntityId> bitten;
    for (const auto& entry : frame.events) {
      const auto* damage = std::get_if<DamageAppliedEvent>(&entry.data);
      if (!damage || damage->source != thief.combatant.id) continue;
      bitten.push_back(damage->target);
      Check(damage->blockAbsorbed == 6 && damage->hpLost == 0,
            "窃金鼠撕咬未被该席位完全格挡");
    }
    Check(bitten == living, "窃金鼠未依次撕咬所有存活席位各一次");
  }

  std::optional<BattleFrame> Hit(EntityId target) {
    const auto snapshot = run.Snapshot();
    for (const auto& seat : snapshot.players) {
      if (seat.combatant.hp == 0 || seat.ready) continue;
      for (const auto& card : seat.hand) {
        if (card.definition == heavy && card.energyCost <= seat.energy) {
          return Play(seat.player, card, {target});
        }
      }
    }
    return std::nullopt;
  }

  void Win() {
    for (int turn = 0; turn < 20; ++turn) {
      const auto s = run.Snapshot();
      if (s.outcome == BattleOutcome::Victory) return;
      Check(!s.outcome, "测试牌组未能胜利");
      const auto target = std::find_if(
          s.enemies.begin(), s.enemies.end(),
          [](const auto& enemy) { return enemy.combatant.hp > 0; });
      Check(target != s.enemies.end(), "非终局缺少有效目标");
      if (!Hit(target->combatant.id)) EndRound();
    }
    throw std::runtime_error("窃金鼠测试超过行动预算");
  }
};

void CheckLedger() {
  EnemyGold gold;
  const EntityId thief{1}, other{2};
  gold.AddSeat(a, 20);
  gold.AddSeat(b, 4);
  Check(gold.Steal(thief, a, 100) == 15 && gold.Steal(thief, a, 15) == 5 &&
            gold.Steal(thief, b, 15) == 4 && gold.Steal(other, b, 15) == 0 &&
            gold.EscapedLoss(a) == 0 && gold.EscapedLoss(b) == 0,
        "局内未实际扣款或提前记逃走损失");
  gold.Refund(thief);
  gold.Refund(thief);
  Check(gold.Steal(other, a, 15) == 15 && gold.Steal(other, b, 15) == 4 &&
            gold.Steal(other, b, 15) == 0 &&
            gold.Steal(other, PlayerId{9}, 15) == 0,
        "退回串席、重复退款或新增金币");
  gold.Escape(other);
  gold.Escape(other);
  gold.Refund(other);
  Check(gold.EscapedLoss(a) == 15 && gold.EscapedLoss(b) == 4 &&
            gold.Steal(thief, a, 15) == 5,
        "逃走的净损失不正确或逃走后仍能返还");
}

void CheckLastEnemyEscapes() {
  BattleSystem core(BattleContent());
  auto seat = std::get<PlayerSetup>(NewPlayer(a, kIroncladCharacter));
  seat.gold = -1;
  BattleSetup setup{first, 99, {seat}, {FindMonster(205)->solo.id}};
  Check(core.start(setup).error == SetupError::InvalidStats,
        "信任的入场设置也须拒绝负金币");
  setup.players.front().gold = 20;
  const auto started = core.start(setup);
  Check(!started.error && started.update.frame, "独立窃金鼠未能开战");
  const auto thief =
      started.update.frame->snapshot.enemies.front().combatant.id;
  for (ClientSequence seq = 1; seq <= 3; ++seq) {
    Check(core.escapedGold(first, a) == 0, "未终局提前导出净损失");
    const auto update = core.submit(
        a, {core.snapshot().stamp, a, CommandId{seq}, seq, EndTurnCommand{}});
    Check(update.frame && !update.stopped && !DiedIn(*update.frame, thief),
          "逃走产生死亡事件或技术停止");
  }
  Check(core.snapshot().outcome == BattleOutcome::Victory &&
            core.escapedGold(first, a) == 20 &&
            core.escapedGold(retry, a) == 0 && core.escapedGold(first, b) == 0,
        "最后一名敌人逃走未正常锁胜，或净损失没有按场次和原席位隔离");
}

void CheckKillRefundsLiveBalance() {
  // 两个窃贼分开托管：花光余额后击杀甲，乙下一口只能偷到甲真实归还的金币。
  BattleSystem core(BattleContent());
  const auto thief = FindMonster(205)->solo.id;
  const PlayerSetup seat{a, kIroncladCharacter, 80, 80, {{heavy, true}}, {},
                         20};
  const auto started = core.start({first, 99, {seat}, {thief, thief}});
  Check(!started.error && started.update.frame, "双窃贼账本夹具未开战");
  ClientSequence seq = 0;
  const auto submit = [&](BattleCommand command) {
    ++seq;
    const auto update = core.submit(
        a, {core.snapshot().stamp, a, CommandId{seq}, seq, std::move(command)});
    Check(update.frame && !update.stopped, "双窃贼账本夹具动作失败");
    return *update.frame;
  };
  const auto round2 = submit(EndTurnCommand{}).snapshot;
  const auto firstThief = round2.enemies.front().combatant.id;
  Check(DiedIn(submit(PlayCardCommand{round2.players.front().hand.front().id,
                                      {firstThief}}),
               firstThief),
        "双窃贼夹具未击杀甲");
  submit(EndTurnCommand{});
  submit(EndTurnCommand{});
  Check(core.snapshot().outcome == BattleOutcome::Victory &&
            core.escapedGold(first, a) == 20,
        "真实击杀未将托管金额即时退回本人局内可用余额");
}

void CheckGuardReactsToKill() {
  AdventureRun run({Seat(a, 4)}, Map(), MapSeed(), {}, loot);
  Check(run.Enter(0).has_value(), "护巢鼠测试未入房");
  Start(run);
  Fight fight{run};
  fight.BlockBite();
  const auto round2 = run.Snapshot();
  const auto thief = round2.enemies.front().combatant.id;
  const auto& guard = round2.enemies.at(1);
  Check(guard.intent && guard.intent->moveId == 2063, "护巢鼠未预告掩护");
  const auto killed = fight.Hit(thief);
  Check(killed && DiedIn(*killed, thief) &&
            killed->snapshot.enemies.at(1).intent &&
            killed->snapshot.enemies.at(1).intent->moveId == 2064,
        "击杀窃金鼠未让当轮掩护原位替换为狂躁");
  const auto round3 = fight.EndRound().snapshot;
  const auto& statuses = round3.enemies.at(1).combatant.statuses;
  Check(std::any_of(statuses.begin(), statuses.end(),
                    [](const auto& status) {
                      return status.type == kStrengthStatus &&
                             status.stacks == 2;
                    }),
        "替换后的狂躁未真实加给护巢鼠 2 力量");
}

void CheckDuo(bool escape) {
  AdventureRun run({Seat(a, 99), Seat(b, 4)}, Map(), MapSeed(), {}, loot);
  Check(run.Enter(0).has_value(), "双人未入房");
  Start(run);
  Fight fight{run};
  Check(!run.Finish(), "未终局可结算");
  fight.BlockBite();
  fight.BlockBite();
  const auto round3 = run.Snapshot();
  const auto& rat = round3.enemies.front();
  Check(rat.intent && rat.intent->moveId == 2053 && rat.intent->targets.empty(),
        "逃跑不应选取玩家目标");
  const auto thief = rat.combatant.id;
  if (escape) {
    const auto frame = fight.EndRound();
    Check(Escaped(frame.snapshot.enemies.front()) && !DiedIn(frame, thief),
          "窃金鼠逃走未退场、无逃走标记或被误记为击杀");
    const auto& guard = frame.snapshot.enemies.at(2);
    Check(guard.intent && guard.intent->moveId == 2064 &&
              guard.intent->targets.empty(),
          "窃金鼠逃后护巢鼠未改为无玩家目标的狂躁");
  } else {
    // 双人窃金鼠可能有护巢鼠的盾，必须使用实际伤害击杀而非调试结算。
    bool died = false;
    for (int i = 0; i < 2 && !died; ++i) {
      const auto frame = fight.Hit(thief);
      Check(frame.has_value(), "第三轮无法攻击窃金鼠");
      died = DiedIn(*frame, thief);
    }
    Check(died && run.Snapshot().enemies.front().combatant.hp == 0,
          "窃金鼠未真实死亡");
  }
  fight.Win();
  const auto& players = run.Resources().Players();
  Check(players[0].gold == 99 && players[1].gold == 4,
        "局内托管提前修改了永久余额");
  const auto result = run.Finish();
  Check(result && result->outcome == BattleOutcome::Victory && !run.Finish() &&
            players[0].gold == (escape ? 84 : 114) &&
            players[1].gold == (escape ? 15 : 19),
        "双人失窃、击杀归还、全挡偷取或普通战利品错误");
}

void CheckCancelAndRestore() {
  AdventureRun run({Seat(a, 16)}, Map(), MapSeed(), {}, loot);
  Check(run.Enter(0).has_value(), "取消测试未入房");
  Start(run);
  Fight original{run};
  original.BlockBite();
  original.BlockBite();
  original.EndRound();
  const auto saved = run.Checkpoint();
  Check(saved && saved->resources.Players().front().gold == 16 &&
            run.Cancel(first) && !run.Finish() &&
            run.Resources().Players().front().gold == 16 &&
            !run.StartBattle(first, 99).update.frame,
        "逃走后取消改了永久余额、检查点或开场身份");
  AdventureRun restored(*saved);
  for (auto* attempt : {&run, &restored}) {
    Start(*attempt, retry);
    Fight fight{*attempt};
    fight.BlockBite();
    fight.BlockBite();
    fight.EndRound();
    fight.Win();
    Check(attempt->Finish() && !attempt->Finish() &&
              attempt->Resources().Players().front().gold == 15,
          "同一席位两次偷窃未按可用余额截断，或重开重复扣款");
  }
}

void CheckDebugAndLootOrder(int startGold, int added, int expected) {
  AdventureRun run({Seat(a, startGold)}, Map(), MapSeed(), {}, loot);
  Check(run.Enter(0).has_value(), "调试金币测试未入房");
  Start(run);
  Fight fight{run};
  fight.BlockBite();
  Check(run.DebugAddGold(added), "战斗中的本地调试金币未生效");
  fight.BlockBite();
  fight.EndRound();
  fight.Win();
  Check(run.Finish() && run.Resources().Players().front().gold == expected,
        "局内增量未入账或扣款未先于饱和奖励");
}

void CheckDefeat(bool escape) {
  AdventureRun run({Seat(a, 99, 20)}, Map(), MapSeed(), {}, loot);
  Check(run.Enter(0).has_value(), "失败结算测试未入房");
  Start(run);
  Fight fight{run};
  fight.EndRound();
  if (escape) fight.Guard(a);
  fight.EndRound();
  if (escape) fight.EndRound();
  const auto result = run.Finish();
  Check(result && result->outcome == BattleOutcome::Defeat && !run.Finish() &&
            run.Resources().Players().front().gold == (escape ? 69 : 99),
        "失败终局应只扣已逃的净损失、不发普通奖励");
}

void CheckBattleTest() {
  AdventureRun run({Seat(a, 99)}, Map(), 0, {}, loot, AdventureMode::BattleTest,
                   w08);
  Check(run.Enter(0).has_value(), "预定遭遇的战斗测试未入房");
  Start(run);
  Fight fight{run};
  fight.BlockBite();
  fight.BlockBite();
  fight.EndRound();
  fight.Win();
  const auto& player = run.Resources().Players().front();
  Check(!run.Finish() && !run.Checkpoint() && !run.DebugAddGold(1) &&
            player.gold == 99 && player.hp == 80,
        "战斗测试错误写回永久金币或生命");
}
}  // namespace

int main() {
  try {
    CheckLedger();
    CheckLastEnemyEscapes();
    CheckKillRefundsLiveBalance();
    CheckGuardReactsToKill();
    CheckDuo(false);
    CheckDuo(true);
    CheckCancelAndRestore();
    CheckDebugAndLootOrder(4, 20, 20);
    const int limit = std::numeric_limits<int>::max();
    CheckDebugAndLootOrder(limit - 1, 99, limit - 15);
    CheckDefeat(false);
    CheckDefeat(true);
    CheckBattleTest();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
