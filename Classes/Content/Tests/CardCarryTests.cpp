/***************************************************************************
  文件名称：CardCarryTests.cpp
  功    能：验证牌携带相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 AdventureSave、StatusIds 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <functional>
#include <iostream>
#include <map>
#include <stdexcept>

#include "Content/AdventureSave.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
constexpr PlayerId warrior{42}, ronin{7};  // 装配顺序与存档 map 顺序相反。
constexpr auto feed = CardId(CardPool::Ironclad, 302);
constexpr auto momentum = CardId(CardPool::Ronin, 301);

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
  函数名称：RouteSeed
  功    能：取得路线种子。
  输入参数：无。
  返 回 值：路线种子。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
std::uint64_t RouteSeed() {
  for (std::uint64_t seed = 0; seed < 256; ++seed) {
    EncounterPools pool(1, seed);
    if (pool.DrawRoom(RoomType::Monster, 1)->encounter->group == 4 &&
        pool.DrawRoom(RoomType::Monster, 2)->encounter->group == 1)
      return seed;
  }
  throw std::runtime_error("未找到蝙蝠、猎犬连续遭遇");
}

/***************************************************************************
  类型名称：FirstPick
  功    能：保存首个选择相关的calls。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct FirstPick final : DecisionRandom {
  std::size_t calls = 0;
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：未命名参数：32 位无符号整数。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：以 0 为依据。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t) override {
    ++calls;
    return 0;
  }
};

/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的状态。
  说    明：通过 Send、Hit、NextRound 提供相关操作。
 ***************************************************************************/
struct Fight {
  AdventureRun& run;
  BattleSnapshot state;
  ClientSequence seq[2]{};

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收冒险、编号、能量。
    输入参数：adventure：冒险；id：本次战斗的场次编号；energy：能量，默认为 0；draw：抽牌，默认为 0。
    返 回 值：无。
    说    明：处理过程中调用 run.StartBattle、Check。
   ***************************************************************************/
  Fight(AdventureRun& adventure, BattleId id, int energy = 0, unsigned draw = 0)
      : run(adventure) {
    const auto start = run.StartBattle(id, 19);
    Check(!start.error && !start.update.stopped && start.update.frame,
          "开战失败");
    state = start.update.frame->snapshot;
    Check(state.players[0].energy == 3 && state.players[0].hand.size() == 5 &&
              state.players[1].energy == 3 + energy &&
              state.players[1].hand.size() == 5 + draw,
          "首轮能量或额外抽牌错误、串席或重复发放");
  }

  /***************************************************************************
    函数名称：Send
    功    能：发送测试消息。
    输入参数：seat：当前席位；command：待提交的战斗操作。
    返 回 值：无。
    说    明：处理过程中调用 run.Submit、Check。
   ***************************************************************************/
  void Send(int seat, BattleCommand command) {
    const auto player = state.players.at(seat).player;
    const auto n = ++seq[seat];
    const CommandEnvelope envelope{state.stamp, player, CommandId{n}, n,
                                   command};
    const auto update = run.Submit(player, envelope);
    Check(!update.stopped && update.frame &&
              update.results.at(0).state == CommandState::Resolved,
          "核心未完成战斗命令");
    state = update.frame->snapshot;
    if (state.outcome)
      Check(!run.Submit(player, envelope).frame, "末击重传再次推进战斗");
  }

  /***************************************************************************
    函数名称：Hit
    功    能：命中。
    输入参数：seat：当前席位；target：目标条目的下标。
    返 回 值：无。
    说    明：处理过程中调用 Check、Send。
   ***************************************************************************/
  void Hit(int seat, std::size_t target) {
    const auto& hand = state.players.at(seat).hand;
    const auto card =
        std::find_if(hand.begin(), hand.end(), [seat](const auto& c) {
          return c.definition == (seat ? momentum : feed);
        });
    Check(card != hand.end() && card->energyCost == (seat ? 2 : 1),
          "斩杀牌或费用错误");
    Send(seat,
         PlayCardCommand{card->id, {state.enemies.at(target).combatant.id}});
  }

  /***************************************************************************
    函数名称：NextRound
    功    能：下一项轮次。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Send。
   ***************************************************************************/
  void NextRound() {
    Send(0, EndTurnCommand{});
    Send(1, EndTurnCommand{});
  }

  // 按公开快照计算缩放后的生命和格挡，每次攻击都实际出牌。
  /***************************************************************************
    函数名称：WeakenWithFeed
    功    能：削弱带有供给。
    输入参数：target：目标条目的下标；threshold：阈值。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void WeakenWithFeed(std::size_t target, int threshold) {
    for (int attacks = 0; attacks < 20; ++attacks) {
      const auto& unit = state.enemies.at(target).combatant;
      if (!unit.hp || unit.hp + unit.block <= threshold) return;
      if (!state.players[0].energy) NextRound();
      Hit(0, target);
    }
    throw std::runtime_error("狂宴未在预算内削弱目标");
  }

  /***************************************************************************
    函数名称：Finish
    功    能：结束当前测试场景并处理结果。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Check、run.Finish、run.Checkpoint。
   ***************************************************************************/
  void Finish() {
    Check(state.outcome == BattleOutcome::Victory && run.Finish() &&
              !run.Finish() && !run.Checkpoint(),
          "终局未生效、重复结算或可回滚");
    FirstPick rng;
    for (auto seat : {warrior, ronin}) {
      const auto id = state.stamp.battle;
      Check(run.OpenCards(id, seat, rng) &&
                run.ChooseCard(id, seat,
                               seat == warrior ? std::optional<std::size_t>{0}
                                               : std::nullopt) &&
                !run.ChooseCard(id, seat, 0),
            "战后选牌异常");
    }
  }
};

/***************************************************************************
  函数名称：CheckCarry
  功    能：验证携带的行为。
  输入参数：up：是否使用升级形态；roninLast：是否浪人上一次。
  返 回 值：无。
  说    明：处理过程中调用 RouteSeed、Check、run.Enter。
 ***************************************************************************/
void CheckCarry(bool up, bool roninLast) {
  StageMap route;
  route.stage = 1;
  route.nodes = {{1, 1, RoomType::Monster, {1}},
                 {1, 2, RoomType::Monster, {2}},
                 {1, 3, RoomType::Monster, {}}};
  AncientResult a{ancient::C01, std::vector<DeckEntry>(16, {feed, up}), 60, 80};
  AncientResult b{ancient::C01, std::vector<DeckEntry>(16, {momentum, up}), 75,
                  75};
  AdventureRun run(
      {{warrior, kIroncladCharacter, a}, {ronin, kRoninCharacter, b}}, route,
      RouteSeed());
  Check(run.Enter(0).has_value(), "首战房间不可达");
  // 逐段削血后各斩杀一只蝙蝠，再取消重打。
  for (const auto id : {BattleId{1}, BattleId{2}}) {
    Fight fight(run, id);
    const int hp = fight.state.enemies[1].combatant.hp;
    const int hit = up ? 12 : 10;
    fight.Hit(0, 1);
    Check(fight.state.enemies[1].combatant.hp == hp - hit, "狂宴伤害错误");
    fight.WeakenWithFeed(1, 0);
    fight.WeakenWithFeed(2, up ? 25 : 20);
    fight.Hit(1, 2);
    Check(!fight.state.enemies[1].combatant.hp &&
              !fight.state.enemies[2].combatant.hp &&
              fight.state.players[0].piles.exhaust >= 2 &&
              fight.state.players[1].piles.exhaust == 1 && !run.Finish(),
          "未按实际斩杀消耗，或战斗中提前结算");
    if (id == BattleId{1}) {
      Check(run.Cancel(id) && !run.Finish() &&
                run.Resources().Players()[0].maxHp == 80 &&
                !run.Resources().Assets(ronin)->nextBattleEnergy,
            "取消写回了斩杀收益");
      continue;
    }
    fight.NextRound();
    if (roninLast) {
      fight.WeakenWithFeed(0, up ? 25 : 20);
      fight.Hit(1, 0);
    } else {
      fight.WeakenWithFeed(0, 0);
    }
    fight.Finish();
  }
  const int growth = up ? 4 : 3;
  const int maxHp = 80 + (roninLast ? 1 : 2) * growth;
  const int energy = roninLast ? 2 : 1;
  const unsigned draw = energy * (up ? 2 : 1);
  Check(run.Resources().Players()[0].maxHp == maxHp &&
            run.Resources().Players()[1].maxHp == 75 &&
            run.Resources().Players()[0].deck.size() == 17 &&
            run.Snapshot().players[0].combatant.maxHp == 80,
        "狂宴次数、选牌后上限、席位或终局快照错误");
  auto checkpoint = run.Checkpoint().value();
  const auto data = EncodeAdventure(checkpoint);
  // 从没有统计扩展的同一检查点构造旧档，不能用新档尾端推算旧扩展的位置。
  checkpoint.statistics.reset();
  const auto beforeStatistics = EncodeAdventure(checkpoint);
  const auto version = beforeStatistics.size() - 6 * sizeof(std::uint32_t) - 2;
  const auto legacy = DecodeAdventure(beforeStatistics.substr(0, version));
  auto unknown = beforeStatistics;
  unknown[version] = 2;
  Check(legacy && !legacy->statistics &&
            !legacy->resources.Assets(ronin)->nextBattleEnergy &&
            !legacy->resources.Assets(ronin)->nextBattleDraw &&
            !DecodeAdventure(unknown) &&
            !DecodeAdventure(
                beforeStatistics.substr(0, beforeStatistics.size() - 1)) &&
            !DecodeAdventure(data.substr(0, data.size() - 1)),
        "旧档默认值错误或接受了损坏的扩展");
  AdventureRun loaded(DecodeAdventure(data).value());
  Check(loaded.Enter(1).has_value(), "读档后无法推进");
  Fight opening(loaded, BattleId{3}, energy, draw);
  const auto entrance = loaded.Checkpoint().value();
  Check(opening.state.players[0].combatant.maxHp == maxHp &&
            loaded.Cancel(BattleId{3}) &&
            !loaded.StartBattle(BattleId{3}, 19).update.frame &&
            EncodeAdventure(loaded.Checkpoint().value()) ==
                EncodeAdventure(entrance),
        "取消消耗了开局收益、丢失永久生命或复用了旧场次");
  AdventureRun resumed(entrance);
  Fight retry(resumed, BattleId{4}, energy, draw);
  // 势如破竹只打伤猎犬，后续由狂宴击杀，不能把旧开局收益传到第三战。
  const int before = retry.state.enemies[0].combatant.hp;
  retry.Hit(1, 0);
  Check(retry.state.enemies[0].combatant.hp == before - (up ? 25 : 20),
        "势如破竹伤害错误");
  for (int i = 0; i < 3; ++i) retry.Hit(0, 0);
  const int roninHp = retry.state.players[1].combatant.hp;
  retry.NextRound();
  Check(retry.state.stamp.round == 2 &&
            retry.state.players[1].combatant.hp < roninHp &&
            retry.state.players[1].energy == 3 &&
            retry.state.players[1].hand.size() == 5,
        "猎犬命中双人后，受伤浪人应只抽五张牌且不重复获得开局能量或额外抽牌");
  retry.WeakenWithFeed(0, 0);
  retry.Finish();
  Check(resumed.Enter(2).has_value(), "第三战不可达");
  Fight third(resumed, BattleId{5});
  Check(third.state.players[0].combatant.maxHp == maxHp + growth,
        "连续两战的永久生命没有累积");
}
constexpr PlayerId hunter{19};
constexpr auto hunt = CardId(CardPool::Silent, 304);
constexpr auto heavyHit = CardId(CardPool::Colorless, 53);

/***************************************************************************
  类型名称：HuntFight
  功    能：保存狩猎战斗相关的状态、提交、序列。
  说    明：通过 Send、Hit、WinWithHunts 提供相关操作。
 ***************************************************************************/
struct HuntFight {
  BattleSnapshot state;
  std::function<BattleUpdate(PlayerId, const CommandEnvelope&)> submit;
  std::map<PlayerId, ClientSequence> sequences;

  /***************************************************************************
    函数名称：Send
    功    能：发送测试消息。
    输入参数：player：玩家身份；command：待提交的战斗操作。
    返 回 值：无。
    说    明：处理过程中调用 submit、Check。
   ***************************************************************************/
  void Send(PlayerId player, BattleCommand command) {
    const auto sequence = ++sequences[player];
    const CommandEnvelope envelope{state.stamp, player, CommandId{sequence},
                                   sequence, std::move(command)};
    const auto update = submit(player, envelope);
    Check(update.frame && !update.stopped &&
              update.results.front().state == CommandState::Resolved,
          "狩猎测试的战斗命令没有真实结算");
    state = update.frame->snapshot;
    if (state.outcome)
      Check(!submit(player, envelope).frame, "狩猎末击重传不应重复结算");
  }

  /***************************************************************************
    函数名称：Hit
    功    能：命中。
    输入参数：seat：当前席位；definition：卡牌定义编号；enemy：当前敌人。
    返 回 值：无。
    说    明：处理过程中调用 Check、Send。
   ***************************************************************************/
  void Hit(std::size_t seat, CardDefinitionId definition, std::size_t enemy) {
    const auto& owner = state.players.at(seat);
    const auto card =
        std::find_if(owner.hand.begin(), owner.hand.end(),
                     [=](const auto& c) { return c.definition == definition; });
    Check(card != owner.hand.end() &&
              (definition != hunt || card->energyCost == 1),
          "缺少测试手牌或狩猎不是 1 费");
    Send(owner.player,
         PlayCardCommand{card->id, {state.enemies.at(enemy).combatant.id}});
  }

  /***************************************************************************
    函数名称：WinWithHunts
    功    能：胜利带有狩猎。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Check、Hit、Send。
   ***************************************************************************/
  void WinWithHunts() {
    for (int i = 0; i < 180 && !state.outcome; ++i) {
      const auto target = std::find_if(
          state.enemies.begin(), state.enemies.end(),
          [](const auto& enemy) { return enemy.combatant.hp > 0; });
      Check(target != state.enemies.end(), "狩猎测试未结束却没有存活的敌人");
      const auto& p = state.players.front();
      const bool guarded = std::any_of(
          target->combatant.statuses.begin(), target->combatant.statuses.end(),
          [](const auto& status) {
            return status.type == kDragonTransitionGuardViewStatus &&
                   status.stacks > 0;
          });
      if (!guarded && p.energy > 0 &&
          std::any_of(p.hand.begin(), p.hand.end(), [](const auto& card) {
            return card.definition == hunt && card.energyCost <= 1;
          })) {
        Hit(0, hunt, static_cast<std::size_t>(target - state.enemies.begin()));
      } else {
        Send(p.player, EndTurnCommand{});
      }
    }
    Check(state.outcome == BattleOutcome::Victory, "狩猎未能以真实击杀胜利");
  }
};

/***************************************************************************
  函数名称：CheckHuntGroups
  功    能：验证狩猎分组的行为。
  输入参数：upgraded：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、UncommonRelic、RouteSeed。
 ***************************************************************************/
void CheckHuntGroups(bool upgraded) {
  StageMap route;
  route.stage = 1;
  route.nodes = {{1, 1, RoomType::Monster, {1}}, {1, 2, RoomType::Monster, {}}};
  // 巨石+ 的 24 点伤害可让 29–33 生命的双人蝙蝠进入任一形态的狩猎斩杀线。
  constexpr auto rock = CardId(CardPool::Special, 1);
  AncientResult a{ancient::C01, std::vector<DeckEntry>(5, {rock, true}), 80,
                  80};
  AncientResult b{upgraded ? ancient::A02 : ancient::C06,
                  std::vector<DeckEntry>(5, {hunt, upgraded}), 70, 70};
  if (upgraded)
    b.gainedRelic = UncommonRelic(8);  // 后续组不得覆盖攻击蛋升级的副本。
  AdventureRun run(
      {{warrior, kIroncladCharacter, a}, {hunter, kSilentCharacter, b}}, route,
      RouteSeed());
  Check(run.Enter(0).has_value(), "狩猎的蝙蝠房不可达");
  const auto play = [&](BattleId id, std::size_t kills) {
    const auto start = run.StartBattle(id, 19);
    Check(start.update.frame && !start.error &&
              start.update.frame->snapshot.enemies.size() == 3,
          "狩猎测试需三只正式蝙蝠");
    HuntFight fight{start.update.frame->snapshot, [&](auto p, const auto& cmd) {
                      return run.Submit(p, cmd);
                    }};
    for (std::size_t target = 0; target < kills; ++target) {
      fight.Hit(0, rock, target);
      const auto hp = fight.state.enemies[target].combatant.hp;
      Check(hp > 0 && hp <= (upgraded ? 15 : 10),
            "试验前的目标生命不在狩猎斩杀线内");
      fight.Hit(1, hunt, target);
      Check(fight.state.enemies[target].combatant.hp == 0, "狩猎未实际击杀");
      if (!fight.state.outcome)
        Check(fight.state.players[1].piles.exhaust == target + 1, "狩猎未消耗");
    }
    if (kills < 3) {
      const auto hp = fight.state.enemies[kills].combatant.hp;
      fight.Hit(1, hunt, kills);
      Check(fight.state.enemies[kills].combatant.hp ==
                    hp - (upgraded ? 15 : 10) &&
                fight.state.players[1].piles.exhaust == 2,
            "狩猎基础/升级伤害或消耗不符");
    }
    return fight.state.outcome;
  };
  const BattleId canceled{21}, won{22};
  FirstPick rng;
  Check(!play(canceled, 1) && !run.Finish() && run.Cancel(canceled) &&
            !run.PendingCardRewardGroup(hunter) &&
            !run.OpenCards(canceled, hunter, 1, rng) &&
            !run.ChooseCard(canceled, hunter, 1, std::nullopt),
        "取消兑现了未获胜的狩猎斩杀");
  Check(play(won, 3) == BattleOutcome::Victory && run.Finish() &&
            !run.Finish() && !run.Checkpoint(),
        "狩猎胜利必须准确结算一次，奖励未完不得存档");
  Check(run.PendingCardRewardGroup(warrior) == 0 &&
            run.PendingCardRewardGroup(hunter) == 0 &&
            !run.OpenCards(won, warrior, 1, rng) &&
            !run.OpenCards(won, hunter, 1, rng) &&
            !run.ChooseCard(won, hunter, 0),
        "提前领取或串席");
  Check(run.OpenCards(won, warrior, rng) &&
            run.ChooseCard(won, warrior, std::nullopt) &&
            !run.PendingCardRewardGroup(warrior),
        "没有斩杀的队友仍走旧单组路径");
  Check(run.OpenCards(won, hunter, rng) &&
            run.ChooseCard(won, hunter, std::nullopt) &&
            run.Resources().Assets(hunter)->upgradeNextReward == !upgraded &&
            run.PendingCardRewardGroup(hunter) == 1 &&
            !run.ChooseCard(won, hunter, std::nullopt) && !run.Cancel(won) &&
            !run.Enter(1),
        "主组跳过后只能处理狩猎追加组；不可取消或提前离开");
  for (std::size_t group = 1; group <= 3; ++group) {
    const auto before = rng.calls;
    const auto offer = run.OpenCards(won, hunter, group, rng);
    const auto reopen = run.OpenCards(won, hunter, group, rng);
    Check(offer && reopen && rng.calls == before + 3 &&
              offer->choices.size() == 3 && reopen->choices.size() == 3 &&
              offer->choices.front().definition ==
                  reopen->choices.front().definition &&
              !offer->choices.front().upgraded &&
              !run.ChooseCard(won, hunter, group, 3) &&
              !run.ChooseCard(canceled, hunter, group, 0),
          "狩猎组重开重抽、升级串组或非法提交");
    const auto take = group == 2 ? std::nullopt : std::optional<std::size_t>{0};
    Check(run.ChooseCard(won, hunter, group, take) &&
              !run.ChooseCard(won, hunter, group, take),
          "狩猎奖励必须可分别领取或跳过且只核销一次");
  }
  const auto& deck = run.Resources().Players()[1].deck;
  Check(deck.size() == 7 && deck[5].upgraded == upgraded &&
            deck[6].upgraded == upgraded &&
            run.Resources().Assets(hunter)->upgradeNextReward == !upgraded &&
            !run.PendingCardRewardGroup(hunter) && run.Checkpoint() &&
            run.Enter(1),
        "狩猎组漏结算、覆盖前次入牌升级或修改主组的批注本");
}

/***************************************************************************
  函数名称：CheckHuntPoisonFinish
  功    能：验证狩猎中毒结束的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、BattleContent、content.Start。
 ***************************************************************************/
void CheckHuntPoisonFinish() {
  const PlayerSetup seat{
      hunter,
      kSilentCharacter,
      70,
      70,
      {{hunt, true}, {heavyHit, true}, {CardId(CardPool::Silent, 114), true}},
      {}};
  GameState game(BattleContent(), {seat});
  BattleSystem core(BattleContent());
  AdventureContent content(game, core);
  const BattleId id{31};
  const auto start =
      content.Start(id, 19, EncounterGroup{EncounterPool::Weak, 1, 1});
  Check(start.update.frame.has_value(), "毒伤收尾测试未开战");
  HuntFight fight{start.update.frame->snapshot,
                  [&](auto p, const auto& cmd) { return core.submit(p, cmd); }};
  fight.Hit(0, heavyHit, 0);
  const auto hp = fight.state.enemies[0].combatant.hp;
  fight.Hit(0, hunt, 0);
  Check(fight.state.enemies[0].combatant.hp == hp - 15 &&
            !fight.state.outcome && fight.state.players[0].piles.exhaust == 1,
        "升级狩猎须造成 15 点伤害并消耗");
  fight.Hit(0, CardId(CardPool::Silent, 114), 0);
  fight.Send(hunter, EndTurnCommand{});
  FirstPick rng;
  Check(fight.state.outcome == BattleOutcome::Victory &&
            core.killReward(hunter).extraCardGroups == 0 && content.Finish() &&
            content.OpenCards(id, hunter, rng) &&
            !content.OpenCards(id, hunter, 1, rng),
        "轮末毒杀不应冒领狩猎奖励，普通选牌仍存在");
}

/***************************************************************************
  函数名称：CheckHuntDefeat
  功    能：验证狩猎战败的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BattleContent、content.Start、Check。
 ***************************************************************************/
void CheckHuntDefeat() {
  const PlayerSetup seat{hunter, kSilentCharacter, 1, 70, {{hunt, true}}, {}};
  GameState game(BattleContent(), {seat});
  BattleSystem core(BattleContent());
  AdventureContent content(game, core);
  const BattleId id{32};
  const auto start =
      content.Start(id, 19, EncounterGroup{EncounterPool::Weak, 1, 4});
  Check(start.update.frame.has_value(), "狩猎战败测试未开战");
  HuntFight fight{start.update.frame->snapshot,
                  [&](auto p, const auto& cmd) { return core.submit(p, cmd); }};
  fight.Hit(0, hunt, 0);
  Check(fight.state.enemies.front().combatant.hp == 0,
        "战败前须实际斩杀一只蝙蝠");
  for (int i = 0; i < 4 && !fight.state.outcome; ++i)
    fight.Send(hunter, EndTurnCommand{});
  FirstPick rng;
  Check(fight.state.outcome == BattleOutcome::Defeat &&
            core.killReward(hunter).extraCardGroups == 0 && content.Finish() &&
            !content.OpenCards(id, hunter, rng) &&
            !content.OpenCards(id, hunter, 1, rng),
        "战败不得兑现此前登记的狩猎斩杀");
}

/***************************************************************************
  函数名称：HuntEvent
  功    能：取得狩猎事件。
  输入参数：event：当前事件；player：玩家冒险数据。
  返 回 值：事件与房间进度。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
EventRun HuntEvent(EventId event, const EventPlayer& player) {
  StageMap map;
  map.stage = 1;
  for (MapNodeId i = 0; i < 5; ++i) {
    map.nodes.push_back({1, static_cast<int>(i + 1), RoomType::Shop, {i + 1}});
  }
  map.nodes.push_back({1, 6, RoomType::Event, {}});
  std::set<EventId> seen;
  for (const auto& row : EventCatalog())
    if (row.id != event) seen.insert(row.id);
  for (int seed = 0; seed < 32; ++seed) {
    EventRun rooms(map, seed, seen);
    for (MapNodeId i = 0; i <= 5; ++i)
      Check(rooms.Enter(i, {player}).has_value(), "事件路由不可达");
    if (!rooms.Current()) continue;
    Check(rooms.Choose(hunter, 0, {player}), "狩猎事件无法选择战斗选项");
    return rooms;
  }
  throw std::runtime_error("狩猎事件未找到固定种子");
}

/***************************************************************************
  函数名称：CheckHuntEventAndFinal
  功    能：验证狩猎事件与最终的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BattleContent、HuntEvent、content.StartEvent。
 ***************************************************************************/
void CheckHuntEventAndFinal() {
  const PlayerSetup seat{hunter,
                         kSilentCharacter,
                         1500,
                         1500,
                         std::vector<DeckEntry>(120, {hunt, true}),
                         {}};
  EventPlayer player{hunter, seat.hp,          seat.maxHp,
                     99,     CardPool::Silent, seat.permanentDeck};
  player.hasUncommonRelic = true;
  const BattleId id{41};
  FirstPick rng;
  for (const auto event : {EventId::T06, EventId::T23}) {
    GameState game(BattleContent(), {seat});
    BattleSystem core(BattleContent());
    AdventureContent content(game, core);
    auto rooms = HuntEvent(event, player);
    const auto start = content.StartEvent(rooms, id, 19);
    Check(start.update.frame.has_value(), "狩猎事件战开场失败");
    HuntFight fight{start.update.frame->snapshot, [&](auto p, const auto& cmd) {
                      return core.submit(p, cmd);
                    }};
    fight.WinWithHunts();
    const auto extra = core.killReward(hunter).extraCardGroups;
    Check(extra > 0 && content.Finish(), "事件战缺少真实狩猎末击或结算");
    if (event == EventId::T23) {
      Check(!content.OpenCards(id, hunter, rng) &&
                !content.OpenCards(id, hunter, 1, rng) &&
                !game.chooseCardReward(id, hunter, {}, std::nullopt) &&
                content.CloseEvent(rooms) &&
                rooms.Current()->phase == EventPhase::Rematch,
            "指定战斗不应在正式事件阶段前发战利品");
    } else {
      Check(content.OpenCards(id, hunter, rng) &&
                content.ChooseCard(id, hunter, std::nullopt) &&
                !content.CloseEvent(rooms) && !rooms.Settle({player}),
            "普通事件战主组处理后不可提前结算事件");
      for (std::size_t group = 1; group <= static_cast<std::size_t>(extra);
           ++group) {
        Check(content.OpenCards(id, hunter, group, rng) &&
                  content.ChooseCard(id, hunter, group, std::nullopt),
              "普通事件战狩猎追加组应可独立跳过");
      }
      Check(content.CloseEvent(rooms) && rooms.Settle({player}) &&
                !rooms.Settle({player}),
            "普通事件战的正式事件收益应在全部选牌后且只发一次");
    }
  }

  for (const bool final : {false, true}) {
    GameState game(BattleContent(), {seat});
    BattleSystem core(BattleContent());
    AdventureContent content(game, core);
    const auto start =
        content.Start(id, 19,
                      final ? BattleEncounter{DragonEncounter{}}
                            : BattleEncounter{StageBoss::Minotaur});
    Check(start.update.frame.has_value(), "狩猎首领测试开场失败");
    HuntFight fight{start.update.frame->snapshot, [&](auto p, const auto& cmd) {
                      return core.submit(p, cmd);
                    }};
    fight.WinWithHunts();
    Check(core.killReward(hunter).extraCardGroups == 1 && content.Finish(),
          "首领真实斩杀必须记一次；巨龙换阶段不算斩杀");
    if (final) {
      Check(fight.state.enemies.front().phase == 2 &&
                !content.PendingCardRewardGroup(hunter) &&
                !content.OpenCards(id, hunter, rng) &&
                !content.OpenCards(id, hunter, 1, rng) &&
                !game.chooseCardReward(id, hunter, 1, {}, std::nullopt),
            "巨龙终胜不发选牌");
    } else {
      const auto* offer = content.OpenCards(id, hunter, 1, rng);
      Check(offer && offer->choices.size() == 3 &&
                std::all_of(offer->choices.begin(), offer->choices.end(),
                            [](const auto& card) {
                              return !card.upgraded &&
                                     FindCardInfo(card.definition)->rarity ==
                                         Rarity::Rare;
                            }),
            "非最终阶段首领允许独立的狩猎追加选牌，沿用未升级稀有组");
    }
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行牌携带相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    for (bool up : {false, true})
      for (bool roninLast : {false, true}) CheckCarry(up, roninLast);
    for (bool up : {false, true}) CheckHuntGroups(up);
    CheckHuntPoisonFinish();
    CheckHuntDefeat();
    CheckHuntEventAndFinal();
    std::cout
        << "[PASS] 狂宴、势如破竹和狩猎：双人真斩杀、重试、选牌和跨战存档\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
