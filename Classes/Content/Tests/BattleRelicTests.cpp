#include <iostream>
#include <map>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "Battle/Systems/RuntimeEffectSystem.h"
#include "Content/BattleContent.h"
#include "Content/Monsters.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/BattleRelics.h"
#include "Content/Relics/RelicCatalog.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId kFirst{1}, kSecond{2};
constexpr DeckEntry kStrike{CardId(CardPool::Ironclad, 1), false};
constexpr DeckEntry kStrikePlus{kStrike.definition, true};
constexpr DeckEntry kDefend{CardId(CardPool::Ironclad, 2), false};

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

PlayerSetup Warrior(PlayerId id, std::vector<RelicDefinitionId> relics, DeckEntry card = kStrike) {
  return {id, kIroncladCharacter, 80, 80, std::vector<DeckEntry>(12, card), std::move(relics)};
}

struct Fight {
  BattleSystem core{BattleContent()};
  std::map<PlayerId, ClientSequence> sequences;
  BattleSnapshot state{};

  explicit Fight(std::vector<PlayerSetup> players) {
    const auto* boss = BossDefinition(StageBoss::Taotie, players.size());
    Check(boss != nullptr, "缺少饕餮定义");
    const auto start = core.start({BattleId{1}, 42, std::move(players), {boss->id}});
    Check(!start.error && !start.update.stopped && start.update.frame, "遗物装配或开战失败");
    state = start.update.frame->snapshot;
    Check(state.stamp.round == 1, "首轮编号错误");
  }

  void Submit(PlayerId player, BattleCommand command) {
    const auto seq = ++sequences[player];
    const auto update = core.submit(player, {state.stamp, player, CommandId{seq}, seq, std::move(command)});
    Check(!update.stopped && update.frame && update.results.size() == 1 &&
          update.results.front().state == CommandState::Resolved, "战斗命令未正常结算");
    state = update.frame->snapshot;
  }

  void Next() {
    const auto round = state.stamp.round;
    Submit(kFirst, EndTurnCommand{});
    if (state.players.size() == 2) Submit(kSecond, EndTurnCommand{});
    Check(state.stamp.round == round + 1, "回合推进错误");
  }
};

int Strength(const PlayerView& player) {
  for (const auto& status : player.combatant.statuses) {
    if (status.type == kStrengthStatus) return status.stacks;
  }
  return 0;
}

void RegistryAndOpening() {
  const auto& registry = BattleContent();
  Check(!FindBattleRelic(kSnakeRing) && registry.findRelic(kSnakeRing) &&
        !FindBattleRelic(CommonRelic(3)) && !FindRelicRule(ContentRuleId{1001}) &&
        registry.findRule(ContentRuleId{1001}), "不得接管初始遗物、未实现遗物或卡牌规则");

  Fight f({Warrior(kFirst, {}), Warrior(kSecond, {CommonRelic(2), CommonRelic(15)}, kStrikePlus)});
  const auto& s = f.state;
  Check(s.players[0].hand.size() == 5 && s.players[1].hand.size() == 7 &&
        Strength(s.players[0]) == 0 && Strength(s.players[1]) == 1, "背包或金刚杵影响了错误席位");
  const auto enemy = s.enemies.front().combatant;
  Check(s.players[1].hand.front().upgraded, "额外抽牌丢失升级标记");
  f.Submit(kSecond, PlayCardCommand{s.players[1].hand.front().id, {enemy.id}});
  Check(enemy.hp - s.enemies.front().combatant.hp == 10, "打击+ 应造成 9 + 1 点伤害");
  f.Next();
  Check(s.players[1].hand.size() == 5 && Strength(s.players[1]) == 1, "开战效果不应每轮重触发");

  auto hunter = std::get<PlayerSetup>(NewPlayer(kFirst, kSilentCharacter));
  hunter.relics.push_back(CommonRelic(2));
  Fight stacked({hunter});
  Check(stacked.state.players[0].hand.size() == 9, "准备背包应与蛇之戒指独立叠加");
}

void EnemyStatusHooks() {
  const auto banner = BossRelicId(StageBoss::Minotaur, 2);
  auto hunter = std::get<PlayerSetup>(NewPlayer(kSecond, kSilentCharacter));
  hunter.relics.push_back(kTwistedFunnel);
  auto hero = Warrior(kFirst, {CommonRelic(21), CommonRelic(27), banner});
  BattleSystem core{BattleContent()};
  auto lineup = ResolveEncounter({EncounterPool::Weak, 1, 3}, 2).value();
  const auto start = core.start({BattleId{19}, 418, {hero, hunter}, lineup});
  Check(!start.error && start.update.frame && !start.update.stopped, "群体状态遗物开战失败");
  const auto& s = start.update.frame->snapshot;
  Check(s.enemies.size() == 2 && Strength(s.players[0]) == 4 && Strength(s.players[1]) == 0 &&
        s.players[0].combatant.statuses.size() == 1 && s.players[1].combatant.statuses.empty(),
        "战旗只给持有者 4 力量，不能误伤队友或施加旧版易伤");
  for (const auto& enemy : s.enemies) {
    std::map<StatusTypeId, int> actual;
    for (const auto& status : enemy.combatant.statuses) actual[status.type] = status.stacks;
    Check(actual == std::map<StatusTypeId, int>{{kStrengthStatus, 2}, {kPoisonStatus, 4},
          {kVulnerableStatus, 1}, {kWeakStatus, 1}}, "敌人状态缺失或按玩家人数重复应用");
  }
  const auto denied = [&](PrimitiveEffect effect, HookPoint hook) {
    auto result = RuntimeEffectSystem::Resolve({PrimitiveEffectSpec{TargetBinding::AllLivingEnemies, effect}},
        EntityId{1}, {}, &BattleContent(), hook);
    return std::holds_alternative<ActionFault>(result);
  };
  Check(denied(DealDamageSpec{1}, HookPoint::BattleStarted) &&
        denied(ApplyStatusSpec{kPoisonStatus, 2}, HookPoint::TurnEnding) &&
        denied(ApplyStatusSpec{StatusTypeId{99}, 1}, HookPoint::BattleStarted),
        "开战施加群体状态不应放开其他钩子或非法状态");
}

void EmptyDraw() {
  auto player = Warrior(kFirst, {RareRelic(1)});
  player.permanentDeck = {{CardId(CardPool::Colorless, 12), false}};
  Fight empty({player});
  empty.Submit(kFirst, PlayCardCommand{empty.state.players[0].hand.front().id, {}});
  Check(empty.state.players[0].hand.empty(), "空堆不得递归抽取或重复触发");
  player.permanentDeck = {kDefend};
  Fight recycle({player});
  recycle.Submit(kFirst, PlayCardCommand{recycle.state.players[0].hand.front().id, {}});
  Check(recycle.state.players[0].hand.size() == 1 && recycle.state.players[0].energy == 2,
        "不休陀螺应等出牌归堆后再抽一次");
  Fight full({Warrior(kFirst, {RareRelic(1)}, kDefend)});
  full.Submit(kFirst, PlayCardCommand{full.state.players[0].hand.front().id, {}});
  Check(full.state.players[0].hand.size() == 4, "仍有手牌不能触发陀螺");
}

void RoundBlock() {
  struct Case { RelicDefinitionId id; unsigned round; int amount; };
  for (const auto item : {Case{CommonRelic(1), 1, 10}, Case{UncommonRelic(2), 2, 14},
                          Case{RareRelic(13), 3, 18}}) {
    Fight f({Warrior(kFirst, {}), Warrior(kSecond, {item.id})});
    for (unsigned round = 1; round <= 4; ++round) {
      if (round > 1) f.Next();
      Check(f.state.players[0].combatant.block == 0 &&
            f.state.players[1].combatant.block == (round == item.round ? item.amount : 0),
            "锚、船夹板或舵盘的回合、清盾顺序、席位或数值错误");
    }
  }
}

void TurnEnding() {
  // 饕餮首轮对每人造成 8 点伤害。先装奥利哈钢，仍应先按清手前剩余的 4 张牌给盾。
  Fight f({Warrior(kFirst, {CommonRelic(9), RareRelic(10)}, kStrikePlus), Warrior(kSecond, {})});
  const auto& s = f.state;
  f.Submit(kFirst, PlayCardCommand{s.players[0].hand.front().id, {s.enemies.front().combatant.id}});
  f.Submit(kFirst, EndTurnCommand{});
  Check(s.players[0].ready && s.players[0].combatant.block == 0 && s.players[0].hand.size() == 4,
        "仅一方就绪时不能触发回合结束遗物");
  f.Submit(kSecond, EndTurnCommand{});
  Check(s.players[0].combatant.hp == 76 && s.players[1].combatant.hp == 72,
        "斗篷扣应先给本人 4 盾，随后奥利哈钢不再生效");
  f.Next();
  Check(s.players[0].combatant.hp == 73, "第二轮斗篷扣应按新手牌给 5 盾，抵挡两段共 8 点伤害");

  auto empty = Warrior(kSecond, {RareRelic(10), CommonRelic(9)});
  empty.permanentDeck.clear();
  Fight g({Warrior(kFirst, {CommonRelic(9)}, kDefend), empty});
  g.Submit(kFirst, PlayCardCommand{g.state.players[0].hand.front().id, {}});
  g.Next();
  Check(g.state.players[0].combatant.hp == 77 && g.state.players[1].combatant.hp == 78,
        "已有 5 盾时不追加，空手无盾的队友应独立获得 6 盾");
  g.Next();
  Check(g.state.players[0].combatant.hp == 75 && g.state.players[1].combatant.hp == 76,
        "奥利哈钢每轮独立检查格挡，与是否空手无关");
}
}  // namespace

int main() {
  try {
    RegistryAndOpening();
    EnemyStatusHooks();
    EmptyDraw();
    RoundBlock();
    TurnEnding();
    std::cout << "Battle relic tests passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
