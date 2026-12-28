/***************************************************************************
  文件名称：BattleRelicTests.cpp
  功    能：验证战斗遗物相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 RuntimeEffectSystem、BattleContent、Monsters 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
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
  函数名称：Warrior
  功    能：获取战士信息。
  输入参数：id：玩家身份；relics：遗物；card：牌组条目，默认为 kStrike。
  返 回 值：玩家入场配置。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
PlayerSetup Warrior(PlayerId id, std::vector<RelicDefinitionId> relics,
                    DeckEntry card = kStrike) {
  return {id,
          kIroncladCharacter,
          80,
          80,
          std::vector<DeckEntry>(12, card),
          std::move(relics)};
}

/***************************************************************************
  类型名称：Fight
  功    能：提供测试场景中的战斗上下文。
  说    明：将本场战斗与命令进度或当前状态关联，便于核对操作结果。
 ***************************************************************************/
struct Fight {
  BattleSystem core{BattleContent()};
  std::map<PlayerId, ClientSequence> sequences;
  BattleSnapshot state{};

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收玩家、遭遇。
    输入参数：players：参与本局的玩家列表；encounter：遭遇配置，默认为 StageBoss::Taotie。
    返 回 值：无。
    说    明：处理过程中调用 BossDefinition、Check、core.start。
   ***************************************************************************/
  explicit Fight(std::vector<PlayerSetup> players,
                 StageBoss encounter = StageBoss::Taotie) {
    const auto* boss = BossDefinition(encounter, players.size());
    Check(boss != nullptr, "缺少阶段首领定义");
    const auto start =
        core.start({BattleId{1}, 42, std::move(players), {boss->id}});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "遗物装配或开战失败");
    state = start.update.frame->snapshot;
    Check(state.stamp.round == 1, "首轮编号错误");
  }

  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：player：玩家身份；command：待提交的战斗操作。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Submit(PlayerId player, BattleCommand command) {
    const auto seq = ++sequences[player];
    const auto update = core.submit(
        player, {state.stamp, player, CommandId{seq}, seq, std::move(command)});
    if (update.stopped || !update.frame || update.results.size() != 1 ||
        update.results.front().state != CommandState::Resolved) {
      throw std::runtime_error(
          "战斗命令未正常结算：轮次=" + std::to_string(state.stamp.round) +
          " 玩家=" + std::to_string(static_cast<unsigned>(player)) +
          " 序号=" + std::to_string(seq) + " 错误=" +
          std::to_string(update.results.empty()
                             ? -1
                             : static_cast<int>(update.results[0].error)) +
          " 结束=" + std::to_string(update.stopped.has_value()));
    }
    state = update.frame->snapshot;
  }

  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Submit、Check。
   ***************************************************************************/
  void Next() {
    const auto round = state.stamp.round;
    // 单人场次也可能只绑定第二席位；以本次快照为准，不能假定玩家编号从 1 开始。
    Submit(state.players.at(0).player, EndTurnCommand{});
    if (state.players.size() == 2)
      Submit(state.players.at(1).player, EndTurnCommand{});
    Check(state.stamp.round == round + 1, "回合推进错误");
  }
};

/***************************************************************************
  函数名称：Strength
  功    能：获取力量信息。
  输入参数：player：玩家席位标识。
  返 回 值：力量。
  说    明：供战斗遗物相关用例使用。
 ***************************************************************************/
int Strength(const PlayerView& player) {
  for (const auto& status : player.combatant.statuses) {
    if (status.type == kStrengthStatus) return status.stacks;
  }
  return 0;
}

/***************************************************************************
  函数名称：RegistryAndOpening
  功    能：注册表与开场。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BattleContent、Check、FindBattleRelic。
 ***************************************************************************/
void RegistryAndOpening() {
  const auto& registry = BattleContent();
  Check(!FindBattleRelic(kSnakeRing) && registry.findRelic(kSnakeRing) &&
            !FindBattleRelic(CommonRelic(3)) &&
            !FindRelicRule(ContentRuleId{1001}) &&
            registry.findRule(ContentRuleId{1001}),
        "不得接管初始遗物、未实现遗物或卡牌规则");

  Fight f({Warrior(kFirst, {}),
           Warrior(kSecond, {CommonRelic(2), CommonRelic(15)}, kStrikePlus)});
  const auto& s = f.state;
  Check(s.players[0].hand.size() == 5 && s.players[1].hand.size() == 7 &&
            Strength(s.players[0]) == 0 && Strength(s.players[1]) == 1,
        "背包或金刚杵影响了错误席位");
  const auto enemy = s.enemies.front().combatant;
  Check(s.players[1].hand.front().upgraded, "额外抽牌丢失升级标记");
  f.Submit(kSecond, PlayCardCommand{s.players[1].hand.front().id, {enemy.id}});
  Check(enemy.hp - s.enemies.front().combatant.hp == 10,
        "打击+ 应造成 9 + 1 点伤害");
  f.Next();
  Check(s.players[1].hand.size() == 5 && Strength(s.players[1]) == 1,
        "开战效果不应每轮重触发");

  auto hunter = std::get<PlayerSetup>(NewPlayer(kFirst, kSilentCharacter));
  hunter.relics.push_back(CommonRelic(2));
  Fight stacked({hunter});
  Check(stacked.state.players[0].hand.size() == 9,
        "准备背包应与蛇之戒指独立叠加");
}

/***************************************************************************
  函数名称：EnemyStatusHooks
  功    能：敌人状态钩子。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BossRelicId、NewPlayer、GeneralBossRelicId。
 ***************************************************************************/
void EnemyStatusHooks() {
  const auto banner = BossRelicId(StageBoss::Minotaur, 2);
  auto hunter = std::get<PlayerSetup>(NewPlayer(kSecond, kSilentCharacter));
  hunter.relics.push_back(kTwistedFunnel);
  hunter.relics.push_back(GeneralBossRelicId(6));
  auto hero = Warrior(kFirst, {CommonRelic(21), CommonRelic(27), banner});
  BattleSystem core{BattleContent()};
  auto lineup = ResolveEncounter({EncounterPool::Weak, 1, 3}, 2).value();
  const auto start = core.start({BattleId{19}, 418, {hero, hunter}, lineup});
  Check(!start.error && start.update.frame && !start.update.stopped,
        "群体状态遗物开战失败");
  const auto& s = start.update.frame->snapshot;
  Check(s.enemies.size() == 2 && Strength(s.players[0]) == 4 &&
            Strength(s.players[1]) == 0 &&
            s.players[0].combatant.statuses.size() == 1 &&
            s.players[1].combatant.statuses.empty(),
        "战旗只给持有者 4 力量，不能误伤队友或施加旧版易伤");
  for (const auto& enemy : s.enemies) {
    std::map<StatusTypeId, int> actual;
    for (const auto& status : enemy.combatant.statuses)
      actual[status.type] = status.stacks;
    Check(
        actual ==
            std::map<StatusTypeId, int>{{kStrengthStatus, 3},
                                        {kPoisonStatus, 4},
                                        {kVulnerableStatus, 1},
                                        {kWeakStatus, 1},
                                        {kPoisonDamagePreviewViewStatus, 4}},
        "每名敌人应分别获得战旗 2 力量与贤者之石 1 力量，且正确预览漏斗的 4 点毒伤");
  }
  const auto denied = [&](PrimitiveEffect effect, HookPoint hook) {
    auto result = RuntimeEffectSystem::Resolve(
        {PrimitiveEffectSpec{TargetBinding::AllLivingEnemies, effect}},
        EntityId{1}, {}, &BattleContent(), hook);
    return std::holds_alternative<ActionFault>(result);
  };
  Check(denied(DealDamageSpec{1}, HookPoint::BattleStarted) &&
            denied(ApplyStatusSpec{kPoisonStatus, 2}, HookPoint::TurnEnding) &&
            denied(ApplyStatusSpec{StatusTypeId{99}, 1},
                   HookPoint::BattleStarted),
        "开战施加群体状态不应放开其他钩子或非法状态");
}

/***************************************************************************
  函数名称：EmptyDraw
  功    能：空抽牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、RareRelic、CardId。
 ***************************************************************************/
void EmptyDraw() {
  auto player = Warrior(kFirst, {RareRelic(1)});
  player.permanentDeck = {{CardId(CardPool::Colorless, 12), false}};
  Fight empty({player});
  empty.Submit(kFirst,
               PlayCardCommand{empty.state.players[0].hand.front().id, {}});
  Check(empty.state.players[0].hand.empty(), "空堆不得递归抽取或重复触发");
  player.permanentDeck = {kDefend};
  Fight recycle({player});
  recycle.Submit(kFirst,
                 PlayCardCommand{recycle.state.players[0].hand.front().id, {}});
  Check(recycle.state.players[0].hand.size() == 1 &&
            recycle.state.players[0].energy == 2,
        "不休陀螺应等出牌归堆后再抽一次");
  Fight full({Warrior(kFirst, {RareRelic(1)}, kDefend)});
  full.Submit(kFirst,
              PlayCardCommand{full.state.players[0].hand.front().id, {}});
  Check(full.state.players[0].hand.size() == 4, "仍有手牌不能触发陀螺");
}

/***************************************************************************
  函数名称：RoundBlock
  功    能：轮次格挡。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CommonRelic、UncommonRelic、RareRelic。
 ***************************************************************************/
void RoundBlock() {
  /***************************************************************************
    类型名称：Case
    功    能：描述一组待核对的规则输入。
    说    明：使用对应编号及参数定位预期的触发时机或收益。
   ***************************************************************************/
  struct Case {
    RelicDefinitionId id;
    unsigned round;
    int amount;
  };
  for (const auto item :
       {Case{CommonRelic(1), 1, 10}, Case{UncommonRelic(2), 2, 14},
        Case{RareRelic(13), 3, 18}}) {
    Fight f({Warrior(kFirst, {}), Warrior(kSecond, {item.id})});
    for (unsigned round = 1; round <= 4; ++round) {
      if (round > 1) f.Next();
      Check(f.state.players[0].combatant.block == 0 &&
                f.state.players[1].combatant.block ==
                    (round == item.round ? item.amount : 0),
            "锚、船夹板或舵盘的回合、清盾顺序、席位或数值错误");
    }
  }
}

/***************************************************************************
  函数名称：BossEnergyAndDraw
  功    能：首领能量与抽牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、BossRelicId、Check。
 ***************************************************************************/
void BossEnergyAndDraw() {
  Fight robe({Warrior(kFirst, {}),
              Warrior(kSecond, {BossRelicId(StageBoss::Angel, 3)})});
  for (int energy : {5, 5, 3}) {
    Check(robe.state.players[0].energy == 3 &&
              robe.state.players[1].energy == energy,
          "洁白圣衣只能在本人前两轮各加 2 能量");
    robe.Next();
  }
  for (const auto number : {1, 2, 4, 5, 6, 8, 18}) {
    Fight bonus(
        {Warrior(kFirst, {GeneralBossRelicId(number)}), Warrior(kSecond, {})});
    for (unsigned round = 1; round <= 3; ++round) {
      if (round > 1) bonus.Next();
      Check(bonus.state.players[0].energy == 4 &&
                bonus.state.players[1].energy == 3 &&
                bonus.state.players[0].hand.size() == 5,
            "通用首领遗物只能每轮为本人加 1 能量");
    }
  }

  const auto philosopher = GeneralBossRelicId(6);
  Fight duo({Warrior(kFirst, {philosopher}), Warrior(kSecond, {philosopher})});
  duo.Next();
  const auto& enemy = duo.state.enemies.front().combatant;
  Check(duo.state.players[0].combatant.hp == 68 &&
            duo.state.players[1].combatant.hp == 68 &&
            duo.state.players[0].energy == 4 &&
            duo.state.players[1].energy == 4 &&
            std::any_of(enemy.statuses.begin(), enemy.statuses.end(),
                        [](const auto& status) {
                          return status.type == kStrengthStatus &&
                                 status.stacks == 2;
                        }),
        "两枚贤者之石只在开战时各加一次敌方力量，每轮各自回能");

  const auto heart = BossRelicId(StageBoss::Medusa, 2);
  auto hunter = std::get<PlayerSetup>(NewPlayer(kSecond, kSilentCharacter));
  hunter.relics.push_back(heart);
  Fight stone({Warrior(kFirst, {}), hunter});
  const auto& seats = stone.state.players;
  Check(seats[0].hand.size() == 5 && seats[0].energy == 3 &&
            seats[1].hand.size() == 6 && seats[1].energy == 4 &&
            seats[1].combatant.statuses.empty(),
        "石化心脏首轮只减 1 张正常牌，蛇戒仍额外抽 2 张且不施加状态");
  stone.Next();
  Check(seats[1].hand.size() == 5 && seats[1].energy == 4,
        "石化心脏不应持续扣牌");
  hunter.relics.push_back(BossRelicId(StageBoss::Giant, 2));
  Fight stacked({hunter});
  Check(stacked.state.players[0].hand.size() == 5,
        "首轮两次减抽应与蛇戒额外抽牌叠加");
  stacked.Next();
  Check(stacked.state.players[0].hand.size() == 7 &&
            stacked.state.players[0].energy == 4,
        "第二轮钟舌加抽和心脏回能应同时生效");
}

/***************************************************************************
  函数名称：MindsEye
  功    能：心智眼睛。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 NewPlayer、first.permanentDeck.assign、CardId。
 ***************************************************************************/
void MindsEye() {
  auto first = std::get<PlayerSetup>(NewPlayer(kFirst, kRoninCharacter));
  auto second = std::get<PlayerSetup>(NewPlayer(kSecond, kRoninCharacter));
  first.permanentDeck.assign(10, DeckEntry{CardId(CardPool::Ironclad, 115),
                                           false});  // 血墙：付 2 血，16 盾。
  second.permanentDeck.assign(10, DeckEntry{CardId(CardPool::Ronin, 2), true});
  Fight duel({first, second});
  const auto& seats = duel.state.players;
  Check(seats[0].hand.size() == 5 && seats[1].hand.size() == 5,
        "心眼首轮不触发");
  duel.Submit(kFirst, PlayCardCommand{seats[0].hand.front().id, {}});
  duel.Next();
  Check(seats[0].combatant.hp == 73 && seats[0].hand.size() == 6 &&
            seats[1].combatant.hp == 65 && seats[1].hand.size() == 5,
        "心眼只检查本人敌方攻击造成的实际失血，不计付血或队友受击");
  duel.Submit(kSecond, PlayCardCommand{seats[1].hand.front().id, {}});
  duel.Next();
  Check(seats[0].combatant.hp == 65 && seats[0].hand.size() == 5 &&
            seats[1].combatant.hp == 65 && seats[1].hand.size() == 6,
        "心眼应只查上一轮，两段全挡仍加抽");
  duel.Submit(kFirst, PlayCardCommand{seats[0].hand.front().id, {}});
  duel.Submit(kSecond, PlayCardCommand{seats[1].hand.front().id, {}});
  duel.Submit(kSecond, PlayCardCommand{seats[1].hand.front().id, {}});
  duel.Next();
  Check(seats[0].hand.size() == 6 && seats[1].hand.size() == 6,
        "分别挡住咀嚼的三段后双方都触发心眼");
}

/***************************************************************************
  函数名称：RampartThreshold
  功    能：壁垒阈值。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BossRelicId、Warrior、UncommonRelic。
 ***************************************************************************/
void RampartThreshold() {
  const auto rampart = BossRelicId(StageBoss::Giant, 1);
  auto low = Warrior(kFirst, {UncommonRelic(2), rampart});
  auto high = Warrior(kSecond, {rampart});
  low.permanentDeck = {{CardId(CardPool::Colorless, 24), false},
                       {kDefend.definition, true}};
  high.permanentDeck.assign(2, DeckEntry{kDefend.definition, true});
  Fight fight({low, high});
  const auto& seats = fight.state.players;
  for (unsigned i = 0; i < 2; ++i) {
    Check(seats[i].energy == 3, "壁垒残片首轮不能回能");
    for (int n = 0; n < 2; ++n) {
      fight.Submit(seats[i].player,
                   PlayCardCommand{seats[i].hand.front().id, {}});
    }
  }
  Check(seats[0].combatant.block == 14 && seats[1].combatant.block == 16,
        "旧盾边界准备错误");
  // 饕餮打 10，余盾分别为 4/6；首席第二轮另有船夹板新给的 14 盾。
  fight.Next();
  Check(seats[0].energy == 3 && seats[0].combatant.block == 14 &&
            seats[1].energy == 4 && seats[1].combatant.block == 0,
        "壁垒残片须只读清除前的余盾，不能保留旧盾或算入新盾");
  fight.Next();
  Check(seats[0].energy == 4 && seats[0].combatant.block == 0 &&
            seats[1].energy == 3,
        "吞食后余盾 6 只加 1 点，上一轮回能不能残留");
}

/***************************************************************************
  函数名称：GiantPillow
  功    能：巨人枕头。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BossRelicId、CardId、Warrior。
 ***************************************************************************/
void GiantPillow() {
  const auto pillow = BossRelicId(StageBoss::Giant, 3);
  const DeckEntry freeHit{CardId(CardPool::Colorless, 27), false};
  Fight fight(
      {Warrior(kFirst, {pillow}, freeHit), Warrior(kSecond, {pillow}, freeHit)},
      StageBoss::Mirror);
  const auto& seats = fight.state.players;
  const auto target = fight.state.enemies[0].combatant.id;
  for (unsigned i = 0; i < 2; ++i) {
    for (unsigned n = 0; n < 4 + i; ++n) {
      fight.Submit(seats[i].player,
                   PlayCardCommand{seats[i].hand.front().id, {target}});
    }
  }
  fight.Submit(kFirst, EndTurnCommand{});
  Check(seats[0].combatant.block == 0, "仅一人就绪时不能提前给枕石格挡");
  fight.Submit(kFirst, CancelEndTurnCommand{});
  fight.Next();
  Check(seats[0].combatant.hp == 74 && seats[1].combatant.hp == 64,
        "镜中人观察 16：第四张仍应给本人 10 盾，第五张则不给");
  fight.Next();
  Check(seats[0].combatant.hp == 60 && seats[1].combatant.hp == 50,
        "新一轮出牌计数归零，双方未出牌均应获得枕石格挡");
}

/***************************************************************************
  函数名称：TurnEnding
  功    能：回合结束。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、CommonRelic、RareRelic。
 ***************************************************************************/
void TurnEnding() {
  // 饕餮首轮对每人造成 10 点伤害。先装奥利哈钢，仍应先按清手前剩余的 4 张牌给盾。
  Fight f({Warrior(kFirst, {CommonRelic(9), RareRelic(10)}, kStrikePlus),
           Warrior(kSecond, {})});
  const auto& s = f.state;
  f.Submit(kFirst, PlayCardCommand{s.players[0].hand.front().id,
                                   {s.enemies.front().combatant.id}});
  f.Submit(kFirst, EndTurnCommand{});
  Check(s.players[0].ready && s.players[0].combatant.block == 0 &&
            s.players[0].hand.size() == 4,
        "仅一方就绪时不能触发回合结束遗物");
  f.Submit(kSecond, EndTurnCommand{});
  Check(s.players[0].combatant.hp == 74 && s.players[1].combatant.hp == 70,
        "斗篷扣应先给本人 4 盾，随后奥利哈钢不再生效");
  f.Next();
  Check(s.players[0].combatant.hp == 71,
        "第二轮斗篷扣应按新手牌给 5 盾，抵挡吞食的 8 点伤害");

  auto empty = Warrior(kSecond, {RareRelic(10), CommonRelic(9)});
  empty.permanentDeck.clear();
  Fight g({Warrior(kFirst, {CommonRelic(9)}, kDefend), empty});
  g.Submit(kFirst, PlayCardCommand{g.state.players[0].hand.front().id, {}});
  g.Next();
  Check(g.state.players[0].combatant.hp == 75 &&
            g.state.players[1].combatant.hp == 76,
        "已有 5 盾时不追加，空手无盾的队友应独立获得 6 盾");
  g.Next();
  Check(g.state.players[0].combatant.hp == 73 &&
            g.state.players[1].combatant.hp == 74,
        "奥利哈钢每轮独立检查格挡，与是否空手无关");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行战斗遗物相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    RegistryAndOpening();
    EnemyStatusHooks();
    EmptyDraw();
    RoundBlock();
    BossEnergyAndDraw();
    MindsEye();
    RampartThreshold();
    GiantPillow();
    TurnEnding();
    std::cout << "Battle relic tests passed\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
