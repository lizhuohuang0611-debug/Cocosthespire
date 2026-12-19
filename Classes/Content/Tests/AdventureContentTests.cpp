#include <algorithm>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

#include "Content/AdventureContent.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId kFirst{1}, kSecond{2};
constexpr BattleId kBattle{1}, kNext{2};
constexpr EncounterGroup kOpening{EncounterPool::Weak, 1, 1};

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

struct FirstPick final : DecisionRandom {
  unsigned calls = 0;
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count > 0, "不应从空池抽牌");
    ++calls;
    return 0;
  }
};

PlayerSetup Warrior() { return std::get<PlayerSetup>(NewPlayer(kFirst, kIroncladCharacter)); }
PlayerSetup Hunter() { return std::get<PlayerSetup>(NewPlayer(kSecond, kSilentCharacter)); }

void CheckSetup() {
  auto hero = Warrior();
  Check(hero.permanentDeck.size() == 10 && hero.hp == 80 && hero.relics.empty(),
        "战后遗物不能作为战斗钩子传入");
  const auto hunter = Hunter();
  Check(hunter.permanentDeck.size() == 12 && hunter.hp == 70 &&
        hunter.relics == std::vector<RelicDefinitionId>{kSnakeRing}, "猎手缺少完整初始牌组或蛇戒");
  Check(std::get<PlayerSetupIssue>(NewPlayer(kFirst, kRoninCharacter)) ==
        PlayerSetupIssue::CharacterUnavailable, "不能借用战士数值初始化浪人");
  hero.hp = 39;
  hero.relics = {kBurningBlood};
  hero.permanentDeck = {{CardId(CardPool::Ironclad, 1), true}};
  auto adjusted = std::get<PlayerSetup>(PreparePlayer(hero));
  Check(adjusted.hp == 39 && adjusted.permanentDeck.size() == 1 &&
        adjusted.permanentDeck.front().upgraded && adjusted.relics.empty(), "覆盖了既有开局调整");
  hero.relics = {BossRelicId(StageBoss::Minotaur, 2)};
  Check(std::holds_alternative<PlayerSetup>(PreparePlayer(hero)), "新版战旗未发布");
  hero.relics = {BossRelicId(StageBoss::Minotaur, 1)};
  Check(std::get<PlayerSetupIssue>(PreparePlayer(hero)) == PlayerSetupIssue::RelicUnavailable,
        "未实现的断角不应发布");
  hero.relics = {RelicDefinitionId{6201}};
  Check(std::get<PlayerSetupIssue>(PreparePlayer(hero)) == PlayerSetupIssue::RelicUnavailable,
        "战士不能携带猎手商店专属遗物");
  hero.relics.clear();
  hero.permanentDeck = {{CardId(CardPool::Colorless, 20), true}};
  Check(std::holds_alternative<PlayerSetup>(PreparePlayer(hero)), "已发布的致盲+应可装配");
  for (auto card : {DeckEntry{CardId(CardPool::Colorless, 1), true},
                    DeckEntry{CardId(CardPool::Ironclad, 101), false}}) {
    hero.permanentDeck = {card};
    Check(std::get<PlayerSetupIssue>(PreparePlayer(hero)) == PlayerSetupIssue::CardUnavailable,
          "不能跳过未发布的卡牌形态");
  }
  hero.hp = 0;
  Check(std::get<PlayerSetupIssue>(PreparePlayer(hero)) == PlayerSetupIssue::InvalidHp,
        "不能用非法生命开战");
}

struct Run {
  GameState game;
  BattleSystem core{BattleContent()};
  AdventureContent content{game, core};
  std::map<PlayerId, ClientSequence> sequences;

  explicit Run(std::vector<PlayerSetup> players) : game(BattleContent(), std::move(players)) {}

  BattleSnapshot Start(BattleEncounter room, BattleId id = kBattle, std::uint64_t seed = 42) {
    const auto result = content.Start(id, seed, room);
    Check(!result.error && !result.update.stopped && result.update.frame.has_value(), "开战未返回首帧");
    sequences.clear();
    return result.update.frame->snapshot;
  }

  BattleUpdate Submit(PlayerId player, BattleCommand command) {
    const auto sequence = ++sequences[player];
    const auto update = core.submit(player,
        {core.snapshot().stamp, player, CommandId{sequence}, sequence, std::move(command)});
    Check(!update.stopped && !update.results.empty() && update.frame &&
          update.results.front().error == CommandError::None, "战斗命令未正常受理");
    return update;
  }

  // 完整初始牌组只出付得起的攻击牌，其他时间结束回合；不改内部状态。
  BattleSnapshot PlayToEnd(bool attack) {
    for (int step = 0; step < 250; ++step) {
      const auto s = core.snapshot();
      if (s.outcome) return s;
      const auto seat = std::find_if(s.players.begin(), s.players.end(), [](const auto& p) {
        return p.combatant.hp > 0 && !p.ready;
      });
      const auto enemy = std::find_if(s.enemies.begin(), s.enemies.end(), [](const auto& e) {
        return e.combatant.hp > 0;
      });
      Check(seat != s.players.end() && enemy != s.enemies.end(), "无可行动席位或敌人");
      BattleCommand next = EndTurnCommand{};
      if (attack) {
        for (const auto& card : seat->hand) {
          if (card.energyCost <= seat->energy && FindCardInfo(card.definition)->kind == CardKind::Attack) {
            next = PlayCardCommand{card.id, {enemy->combatant.id}};
            break;
          }
        }
      }
      Submit(seat->player, std::move(next));
    }
    throw std::runtime_error("未按预期结束战斗");
  }
};

void CheckEncounters() {
  for (bool duo : {false, true}) {
    std::vector<PlayerSetup> players{Warrior()};
    if (duo) players.push_back(Hunter());
    Run run(players);
    std::uint64_t total = 0;
    const auto verify = [&](BattleEncounter room, const EnemyLineup& lineup) {
      const auto id = BattleId{++total};
      const auto s = run.Start(room, id);
      Check(s.stamp.round == 1 && s.enemies.size() == lineup.size() && s.players.size() == players.size() &&
            s.players[0].hand.size() == 5 && (!duo || s.players[1].hand.size() == 7), "首轮阵容或手牌错误");
      for (std::size_t i = 0; i < lineup.size(); ++i) {
        const auto& enemy = s.enemies[i];
        Check(enemy.intent && enemy.combatant.hp == BattleContent().findEnemy(lineup[i])->maxHp,
              "首轮意图缺失或敌人生命倍率重复");
      }
      for (const auto& seat : players) run.Submit(seat.player, EndTurnCommand{});
      const auto second = run.core.snapshot();
      Check(second.stamp.round == 2 && (!duo || second.players[1].hand.size() == 5),
            "敌人行动未结束或蛇戒重复抽牌");
      Check(!run.content.Finish() && !run.content.Cancel(BattleId{999}) && run.content.Cancel(id),
            "非终局误结算或无法取消房间");
    };
    for (const auto& group : MonsterEncounters()) {
      verify(group.key, ResolveEncounter(group.key, players.size()).value());
    }
    for (const auto& boss : StageBosses()) verify(boss.boss, {duo ? boss.duo.id : boss.solo.id});
    Check(total == 39, "遗漏普通怪、精英或阶段 Boss");
  }
}

void CheckSurvivor() {
  Run run({Hunter()});
  const auto survivor = CardId(CardPool::Silent, 4);
  for (std::uint64_t seed = 1; seed <= 32; ++seed) {
    const auto s = run.Start(kOpening, BattleId{seed}, seed);
    const auto& hand = s.players.front().hand;
    const auto card = std::find_if(hand.begin(), hand.end(), [=](auto c) { return c.definition == survivor; });
    if (card == hand.end()) {
      Check(run.content.Cancel(s.stamp.battle), "取消重试失败");
      continue;
    }
    const auto played = run.Submit(kSecond, PlayCardCommand{card->id, {}});
    const auto& pending = played.frame->snapshot.pendingChoice;
    Check(played.results.front().state == CommandState::WaitingForInput && pending &&
          pending->owner == kSecond && pending->options.size() == 6, "生存者应等待选择一张其他手牌");
    const auto discard = std::get<CardInstanceId>(pending->options.front());
    const auto reply = run.Submit(kSecond, ChooseCardsCommand{pending->request, {discard}});
    const auto& seat = reply.frame->snapshot.players.front();
    Check(!reply.frame->snapshot.pendingChoice && reply.results.size() == 2 &&
          reply.results.back().state == CommandState::Resolved && seat.combatant.block == 8 &&
          seat.hand.size() == 5 && seat.energy == 2 && seat.piles.discard == 2 &&
          run.game.players().front().permanentDeck.size() == 12, "选牌恢复扣费、格挡或写回错误");
    return;
  }
  throw std::runtime_error("完整初始牌组没有抽到生存者");
}

void CheckBossAndNextBattle() {
  Run run({Warrior()});
  FirstPick random;
  Check(run.content.Start(kBattle, 42, StageBoss{}).error == SetupError::InvalidEncounter,
        "未知 Boss 未拒绝");
  run.Start(StageBoss::Taotie);
  Check(!run.content.OpenCards(kBattle, kFirst, random), "不能提前发奖");
  const auto end = run.PlayToEnd(true);
  Check(end.outcome == BattleOutcome::Victory && !run.content.Cancel(kBattle), "应真实击败饕餮");
  const auto result = run.content.Finish();
  Check(result && result->outcome == BattleOutcome::Victory && !run.content.Finish() &&
        result->burningBloodHealing.at(kFirst) == 6 && run.game.players()[0].hp == end.players[0].combatant.hp,
        "终局重复提交、战后治疗计算错误或伪造生命写回");
  const auto* offer = run.content.OpenCards(kBattle, kFirst, random);
  Check(offer && !offer->HasShortfall() && offer->choices.size() == 3 &&
        offer->choices[0].definition != offer->choices[1].definition &&
        offer->choices[1].definition != offer->choices[2].definition &&
        offer->choices[0].definition != offer->choices[2].definition,
        "战士应能正常展示三张不同的稀有奖励");
  for (const auto& entry : offer->choices) {
    const auto* info = FindCardInfo(entry.definition);
    Check(!entry.upgraded && info->rarity == Rarity::Rare && info->CanPlayForm(false), "阶段奖励不合法");
  }
  const auto picked = offer->choices[0];
  Check(run.content.OpenCards(kBattle, kFirst, random) == offer &&
        !run.content.ChooseCard(kBattle, kSecond, 0) && !run.content.ChooseCard(kNext, kFirst, 0) &&
        !run.content.ChooseCard(kBattle, kFirst, 3) && !offer->resolved && random.calls == 3 &&
        run.content.Start(kNext, 42, kOpening).error.has_value(), "无效回应或重开不能消费奖励");
  Check(run.content.ChooseCard(kBattle, kFirst, 0) && offer->resolved && offer->selected == 0 &&
        !run.content.ChooseCard(kBattle, kFirst, 1), "写回或领取次数错误");
  const auto next = run.Start(kOpening, kNext);
  const auto player = run.game.players().front();
  Check(player.permanentDeck.size() == 11 && player.permanentDeck.back().definition == picked.definition &&
        next.players[0].hand.size() + next.players[0].piles.draw == 11 &&
        next.players[0].combatant.hp == end.players[0].combatant.hp &&
        !run.content.OpenCards(kBattle, kFirst, random), "下一战丢牌、重置生命或复用旧奖励");
}

void CheckSeatRewards() {
  FirstPick random;
  Run run({Warrior(), Hunter()});
  run.Start(kOpening);
  Check(run.PlayToEnd(true).outcome == BattleOutcome::Victory && run.content.Finish(), "双人普通战未结算");
  const auto* a = run.content.OpenCards(kBattle, kFirst, random, {Rarity::Uncommon, true});
  const auto* b = run.content.OpenCards(kBattle, kSecond, random);
  Check(a && b && a->choices.size() == 3 && b->choices.size() == 3 && a->choices[0].upgraded &&
        FindCardInfo(a->choices[0].definition)->pool == CardPool::Ironclad &&
        FindCardInfo(b->choices[0].definition)->pool == CardPool::Silent, "双人奖励池或形态错误");
  Check(run.content.ChooseCard(kBattle, kFirst, 0) && !b->resolved &&
        run.content.Start(kNext, 42, kOpening).error.has_value() &&
        run.content.ChooseCard(kBattle, kSecond, std::nullopt) && !run.content.ChooseCard(kBattle, kSecond, 0),
        "另一席位未确认时不能覆盖战后选择");
  const auto next = run.Start(kOpening, kNext);
  Check(next.players[0].piles.draw == 6 && next.players[1].piles.draw == 5 &&
        run.game.players()[0].permanentDeck.back().upgraded, "领取与跳过后的永久牌组不符");
}

void CheckShortfall() {
  Run run({Warrior(), Hunter()});
  FirstPick rng;
  run.Start(kOpening);
  Check(run.PlayToEnd(true).outcome == BattleOutcome::Victory && run.content.Finish(), "稀有奖励战斗未胜利");
  Check(!run.content.ChooseCard(kBattle, kSecond, std::nullopt) &&
        !run.content.OpenCards(kBattle, kSecond, rng, {Rarity::Rare}) && rng.calls == 0 &&
        !run.content.ChooseCard(kBattle, kSecond, 0) &&
        run.content.ChooseCard(kBattle, kSecond, std::nullopt) &&
        !run.content.ChooseCard(kBattle, kSecond, std::nullopt), "缺额只能由本人显式跳过一次");
  Check(run.content.Start(kNext, 42, kOpening).error &&
        run.content.OpenCards(kBattle, kFirst, rng, {Rarity::Rare}) &&
        run.content.ChooseCard(kBattle, kFirst, 1), "猎手缺额不应影响战士领奖");
  run.Start(kOpening, kNext);
  Check(run.game.players()[1].permanentDeck.size() == 12, "跳过奖励改变了猎手牌组");
}

EventRun ChosenEvent(EventId id, const std::vector<EventPlayer>& players) {
  StageMap map;
  map.stage = 1;
  for (int floor = 1; floor <= 6; ++floor) {
    map.nodes.push_back({1, floor, floor == 6 ? RoomType::Event : RoomType::Shop,
                         {static_cast<MapNodeId>(floor)}});
  }
  map.nodes.push_back({1, 7, RoomType::Campfire, {}});
  std::set<EventId> seen;
  for (const auto& entry : EventCatalog()) if (entry.id != id) seen.insert(entry.id);
  for (int seed = 0; seed < 32; ++seed) {
    EventRun events(map, seed, seen);
    for (MapNodeId i = 0; i <= 5; ++i) Check(bool(events.Enter(i, players)), "进入测试房间失败");
    if (!events.Current()) continue;
    for (const auto& p : players) Check(events.Choose(p.player, 0, players), "事件分支选择失败");
    return events;
  }
  throw std::runtime_error("未找到事件测试种子");
}

void CheckEventBattles() {
  const auto hero = Warrior();
  EventPlayer player{kFirst, hero.hp, hero.maxHp, 99, CardPool::Ironclad, hero.permanentDeck};
  player.hasUncommonRelic = true;
  FirstPick rng;
  Run normal({hero});
  auto escort = ChosenEvent(EventId::T06, {player});
  Check(normal.content.StartEvent(escort, kBattle, 7).update.frame &&
        escort.Rooms().NormalBattles() == 1 && !normal.content.Cancel(kBattle) &&
        normal.content.CancelEvent(escort, kBattle), "事件战斗启动或中断错误");
  const auto firstGroup = escort.Rooms().Visited(5)->encounter.value();
  Check(!normal.content.StartEvent(escort, kBattle, 7).update.frame &&
        normal.content.StartEvent(escort, kNext, 7).update.frame &&
        escort.Rooms().NormalBattles() == 1 && escort.Rooms().Visited(5)->encounter->group == firstGroup.group,
        "取消后复用旧编号或重新消耗普通池");
  Check(normal.PlayToEnd(true).outcome == BattleOutcome::Victory && normal.content.Finish() &&
        !normal.content.CloseEvent(escort) && !escort.Settle({player}) &&
        normal.content.OpenCards(kNext, kFirst, rng) && normal.content.ChooseCard(kNext, kFirst, 0) &&
        normal.content.CloseEvent(escort) && !normal.content.CloseEvent(escort), "先完成普通奖励再结算护送");
  const auto payout = escort.Settle({player});
  Check(payout && payout->changes[0].goldDelta == 20 && !escort.Settle({player}), "护送额外奖励重复或丢失");

  Run arena({hero});
  auto events = ChosenEvent(EventId::T23, {player});
  Check(arena.content.StartEvent(events, kBattle, 7).update.frame &&
        arena.PlayToEnd(true).outcome == BattleOutcome::Victory && arena.content.Finish() &&
        !arena.content.OpenCards(kBattle, kFirst, rng) && arena.content.CloseEvent(events) &&
        events.Current()->phase == EventPhase::Rematch && !events.Settle({player}), "擂台首胜提前发奖");
  player.hp = arena.game.players().front().hp;
  Check(events.Choose(kFirst, 1, {player}), "无法选择加赛");
  const auto second = arena.content.StartEvent(events, kNext, 7);
  Check(second.update.frame && second.update.frame->snapshot.players[0].combatant.hp == player.hp &&
        second.update.frame->snapshot.enemies.size() == 2 && events.Rooms().NormalBattles() == 0,
        "指定加赛重置生命或消耗普通战斗保护");
  arena.sequences.clear();
  Check(arena.PlayToEnd(true).outcome == BattleOutcome::Victory && arena.content.Finish() &&
        arena.content.CloseEvent(events), "加赛胜利结算失败");
  const auto prize = events.Settle({player});
  Check(prize && prize->changes[0].request == EventRequest::UncommonRelic &&
        !prize->changes[0].goldDelta && !events.Settle({player}), "加赛不应兼得金币和遗物");

  Run loser({hero});
  auto lost = ChosenEvent(EventId::Y02, {player});
  Check(loser.content.StartEvent(lost, kBattle, 7).update.frame &&
        loser.PlayToEnd(false).outcome == BattleOutcome::Defeat && loser.content.Finish() &&
        loser.content.CloseEvent(lost) && !lost.Settle({player}) &&
        lost.Current()->phase == EventPhase::Defeat, "指定战斗失败不能领奖");
}

void CheckFailurePaths() {
  FirstPick random;
  Run loss({Warrior()});
  loss.Start(StageBoss::Taotie);
  Check(loss.PlayToEnd(false).outcome == BattleOutcome::Defeat, "只结束回合应当战败");
  const auto result = loss.content.Finish();
  Check(result && result->outcome == BattleOutcome::Defeat && result->burningBloodHealing.empty() &&
        !loss.content.OpenCards(kBattle, kFirst, random) && !loss.content.Finish(), "失败发奖或重复结算");

  // 先占用一个场次 ID，让核心拒绝已在 GameState 中登记的入场，验证自动解锁。
  Run retry({Warrior()});
  const auto boss = StageBosses().front().solo.id;
  Check(retry.core.start({kBattle, 42, {Warrior()}, {boss}}).update.frame.has_value(), "准备场次失败");
  retry.core.abort(kBattle, BattleStopReason::RoomAborted);
  Check(retry.content.Start(kBattle, 42, kOpening).error.has_value(), "不允许复用战斗 ID");
  retry.Start(kOpening, kNext);

  // 可信永久牌组已满：核心拒绝追加后原候选保持可见，允许改为跳过。
  auto full = Warrior();
  full.permanentDeck.assign(4096, DeckEntry{CardId(CardPool::Ironclad, 1), false});
  Run limit({std::move(full)});
  limit.Start(kOpening);
  Check(limit.PlayToEnd(true).outcome == BattleOutcome::Victory && limit.content.Finish(), "满牌组战斗失败");
  const auto* offer = limit.content.OpenCards(kBattle, kFirst, random);
  Check(offer && !limit.content.ChooseCard(kBattle, kFirst, 0) && !offer->resolved &&
        limit.content.ChooseCard(kBattle, kFirst, std::nullopt) && offer->resolved && !offer->selected &&
        limit.game.players()[0].permanentDeck.size() == 4096, "拒绝写回后奖励被锁死");

  Run empty({Hunter()});
  empty.Start(kOpening);
  Check(empty.PlayToEnd(true).outcome == BattleOutcome::Victory && empty.content.Finish(), "猎手单人战斗失败");
  const auto before = random.calls;
  const auto* none = empty.content.OpenCards(kBattle, kSecond, random,
      {Rarity::Rare, false, RewardMode::AllowShortfallForTesting});
  Check(none && none->HasShortfall() && none->choices.empty() && random.calls == before &&
        !empty.content.ChooseCard(kBattle, kSecond, 0) && empty.content.ChooseCard(kBattle, kSecond, std::nullopt),
        "空池只能明确跳过，不可消耗随机数");
}
}  // namespace

int main() {
  try {
    CheckSetup();
    CheckEncounters();
    CheckSurvivor();
    CheckBossAndNextBattle();
    CheckSeatRewards();
    CheckShortfall();
    CheckEventBattles();
    CheckFailurePaths();
    std::cout << "[PASS] P5B 正式建角、单/双人各 39 组遭遇、选牌恢复、终局和跨战斗奖励\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
