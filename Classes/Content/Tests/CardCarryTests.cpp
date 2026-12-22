#include <algorithm>
#include <iostream>
#include <stdexcept>

#include "Content/AdventureSave.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
constexpr PlayerId warrior{42}, ronin{7};  // 装配顺序与存档 map 顺序相反。
constexpr auto feed = CardId(CardPool::Ironclad, 302);
constexpr auto momentum = CardId(CardPool::Ronin, 301);

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

std::uint64_t RouteSeed() {
  for (std::uint64_t seed = 0; seed < 256; ++seed) {
    EncounterPools pool(1, seed);
    if (pool.DrawRoom(RoomType::Monster, 1)->encounter->group == 4 &&
        pool.DrawRoom(RoomType::Monster, 2)->encounter->group == 1) return seed;
  }
  throw std::runtime_error("未找到蝙蝠、猎犬连续遭遇");
}

struct FirstPick final : DecisionRandom {
  std::uint32_t uniformIndex(std::uint32_t) override { return 0; }
};

struct Fight {
  AdventureRun& run;
  BattleSnapshot state;
  ClientSequence seq[2]{};

  Fight(AdventureRun& adventure, BattleId id, int energy = 0, unsigned draw = 0) : run(adventure) {
    const auto start = run.StartBattle(id, 19);
    Check(!start.error && !start.update.stopped && start.update.frame, "开战失败");
    state = start.update.frame->snapshot;
    Check(state.players[0].energy == 3 && state.players[0].hand.size() == 5 &&
          state.players[1].energy == 3 + energy && state.players[1].hand.size() == 5 + draw,
          "首轮能量或额外抽牌错误、串席或重复发放");
  }

  void Send(int seat, BattleCommand command) {
    const auto player = state.players.at(seat).player;
    const auto n = ++seq[seat];
    const CommandEnvelope envelope{state.stamp, player, CommandId{n}, n, command};
    const auto update = run.Submit(player, envelope);
    Check(!update.stopped && update.frame && update.results.at(0).state == CommandState::Resolved,
          "核心未完成战斗命令");
    state = update.frame->snapshot;
    if (state.outcome) Check(!run.Submit(player, envelope).frame, "末击重传再次推进战斗");
  }

  void Hit(int seat, std::size_t target) {
    const auto& hand = state.players.at(seat).hand;
    const auto card = std::find_if(hand.begin(), hand.end(), [seat](const auto& c) {
      return c.definition == (seat ? momentum : feed);
    });
    Check(card != hand.end() && card->energyCost == (seat ? 2 : 1), "斩杀牌或费用错误");
    Send(seat, PlayCardCommand{card->id, {state.enemies.at(target).combatant.id}});
  }

  void NextRound() {
    Send(0, EndTurnCommand{});
    Send(1, EndTurnCommand{});
  }

  void Finish() {
    Check(state.outcome == BattleOutcome::Victory && run.Finish() && !run.Finish() && !run.Checkpoint(),
          "终局未生效、重复结算或可回滚");
    FirstPick rng;
    for (auto seat : {warrior, ronin}) {
      const auto id = state.stamp.battle;
      Check(run.OpenCards(id, seat, rng) && run.ChooseCard(id, seat, seat == warrior ?
            std::optional<std::size_t>{0} : std::nullopt) && !run.ChooseCard(id, seat, 0), "战后选牌异常");
    }
  }
};

void CheckCarry(bool up, bool roninLast) {
  StageMap route;
  route.stage = 1;
  route.nodes = {{1, 1, RoomType::Monster, {1}}, {1, 2, RoomType::Monster, {2}},
                 {1, 3, RoomType::Monster, {}}};
  AncientResult a{ancient::C01, std::vector<DeckEntry>(16, {feed, up}), 60, 80};
  AncientResult b{ancient::C01, std::vector<DeckEntry>(16, {momentum, up}), 75, 75};
  AdventureRun run({{warrior, kIroncladCharacter, a}, {ronin, kRoninCharacter, b}}, route, RouteSeed());
  Check(run.Enter(0).has_value(), "首战房间不可达");
  // 双人蝙蝠按站位抽生命；逐段削血后各斩杀一只，再取消重打。
  for (const auto id : {BattleId{1}, BattleId{2}}) {
    Fight fight(run, id);
    const int hp = fight.state.enemies[1].combatant.hp;
    const int hit = up ? 12 : 10;
    fight.Hit(0, 1);
    Check(fight.state.enemies[1].combatant.hp == hp - hit, "狂宴伤害错误");
    int attacks = 1;
    while (fight.state.enemies[1].combatant.hp > 0 && attacks < 3) {
      fight.Hit(0, 1);
      ++attacks;
    }
    if (fight.state.enemies[2].combatant.hp > (up ? 25 : 20)) {
      if (attacks == 3) fight.NextRound();
      fight.Hit(0, 2);
      if (!up && attacks != 3) ++attacks;
    }
    fight.Hit(1, 2);
    Check(!fight.state.enemies[1].combatant.hp && !fight.state.enemies[2].combatant.hp &&
          fight.state.players[0].piles.exhaust >= 2 && fight.state.players[1].piles.exhaust == 1 &&
          !run.Finish(), "未按实际斩杀消耗，或战斗中提前结算");
    if (id == BattleId{1}) {
      Check(run.Cancel(id) && !run.Finish() && run.Resources().Players()[0].maxHp == 80 &&
            !run.Resources().Assets(ronin)->nextBattleEnergy, "取消写回了斩杀收益");
      continue;
    }
    fight.NextRound();
    if (roninLast) {
      if (fight.state.enemies[0].combatant.hp > (up ? 25 : 20) && fight.state.enemies[0].combatant.block == 0)
        fight.Hit(0, 0);
      if (fight.state.enemies[0].combatant.hp + fight.state.enemies[0].combatant.block > (up ? 25 : 20))
        fight.Hit(0, 0);
      fight.Hit(1, 0);
    } else {
      for (int i = 0; i < 3 && !fight.state.outcome; ++i) fight.Hit(0, 0);
      if (!fight.state.outcome) {
        fight.NextRound();
        for (int i = 0; i < 3 && !fight.state.outcome; ++i) fight.Hit(0, 0);
      }
    }
    fight.Finish();
  }
  const int growth = up ? 4 : 3;
  const int maxHp = 80 + (roninLast ? 1 : 2) * growth;
  const int energy = roninLast ? 2 : 1;
  const unsigned draw = energy * (up ? 2 : 1);
  Check(run.Resources().Players()[0].maxHp == maxHp && run.Resources().Players()[1].maxHp == 75 &&
        run.Resources().Players()[0].deck.size() == 17 && run.Snapshot().players[0].combatant.maxHp == 80,
        "狂宴次数、选牌后上限、席位或终局快照错误");
  const auto data = EncodeAdventure(run.Checkpoint().value());
  const auto version = data.size() - 6 * sizeof(std::uint32_t) - 2;  // 版本及两席的能量、抽牌。
  const auto legacy = DecodeAdventure(data.substr(0, version));
  auto unknown = data;
  unknown[version] = 2;
  Check(legacy && !legacy->resources.Assets(ronin)->nextBattleEnergy &&
        !legacy->resources.Assets(ronin)->nextBattleDraw && !DecodeAdventure(unknown) &&
        !DecodeAdventure(data.substr(0, data.size() - 1)), "旧档默认值错误或接受了损坏的扩展");
  AdventureRun loaded(DecodeAdventure(data).value());
  Check(loaded.Enter(1).has_value(), "读档后无法推进");
  Fight opening(loaded, BattleId{3}, energy, draw);
  const auto entrance = loaded.Checkpoint().value();
  Check(opening.state.players[0].combatant.maxHp == maxHp && loaded.Cancel(BattleId{3}) &&
        !loaded.StartBattle(BattleId{3}, 19).update.frame &&
        EncodeAdventure(loaded.Checkpoint().value()) == EncodeAdventure(entrance),
        "取消消耗了开局收益、丢失永久生命或复用了旧场次");
  AdventureRun resumed(entrance);
  Fight retry(resumed, BattleId{4}, energy, draw);
  // 势如破竹只打伤猎犬，后续由狂宴击杀，不能把旧开局收益传到第三战。
  const int before = retry.state.enemies[0].combatant.hp;
  retry.Hit(1, 0);
  Check(retry.state.enemies[0].combatant.hp == before - (up ? 25 : 20), "势如破竹伤害错误");
  for (int i = 0; i < 3; ++i) retry.Hit(0, 0);
  retry.NextRound();
  Check(retry.state.players[1].energy == 3 && retry.state.players[1].hand.size() == 6,
        "第二轮除未受伤的心眼外不应重复开局收益");
  retry.Hit(0, 0);
  if (!up) retry.Hit(0, 0);
  retry.Finish();
  Check(resumed.Enter(2).has_value(), "第三战不可达");
  Fight third(resumed, BattleId{5});
  Check(third.state.players[0].combatant.maxHp == maxHp + growth, "连续两战的永久生命没有累积");
}
}  // namespace

int main() {
  try {
    for (bool up : {false, true}) for (bool roninLast : {false, true}) CheckCarry(up, roninLast);
    std::cout << "[PASS] 狂宴与势如破竹：双人真斩杀、重试、选牌和跨战存档\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
