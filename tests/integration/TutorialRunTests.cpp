/***************************************************************************
  文件名称：TutorialRunTests.cpp
  功    能：验证教程执行相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 AdventureSave、RunHistory、TutorialRunContext 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Common/AdventureSave.h"
#include "Common/RunHistory.h"
#include "Common/TutorialRunContext.h"
#include "Common/TutorialScenario.h"
#include "Content/Characters.h"
#include "Core/Contracts/StatusIds.h"

#include <Windows.h>

namespace {
namespace fs = std::filesystem;
using cocosthespire::GameSession;
using cocosthespire::NodeType;
using cocosthespire::TutorialRunContext;
using cocosthespire::TutorialStep;
using cocosthespire::kTutorialNode;
using cocosthespire::kTutorialSeed;
using cocosthespire::kTutorialRelicNode;
using cocosthespire::kTutorialPotionNode;
using cocosthespire::kTutorialFinalNode;
using cocosthespire::kTutorialRelicEvent;
using cocosthespire::kTutorialPotionEvent;
using cocosthespire::kTutorialEventOption;
using cocosthespire::kTutorialRelic;
using cocosthespire::kTutorialPotion;
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId kPlayer{1};
constexpr unsigned kSaveSeed = 42;

// 由 GameSession::StartNewRun(ironclad, 236)、EnterNode(0) 和 BeginBattle 实测得到。
// 这些值只用于回归断言，不参与地图、核心或奖励生成。
constexpr auto kStrike = CardId(CardPool::Ironclad, 1);
constexpr auto kDefend = CardId(CardPool::Ironclad, 2);
constexpr auto kBash = CardId(CardPool::Ironclad, 3);
constexpr std::array kStarter{kStrike, kStrike, kStrike, kStrike, kStrike,
                              kDefend, kDefend, kDefend, kDefend, kBash};
constexpr std::array kHand{kDefend, kStrike, kBash, kStrike, kStrike};
constexpr std::array kOffers{CardId(CardPool::Ironclad, 112),
                             CardId(CardPool::Ironclad, 109),
                             CardId(CardPool::Ironclad, 106)};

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
  函数名称：Fixture
  功    能：测试环境。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void Fixture(bool ok, const char* message) {
  if (!ok)
    throw std::runtime_error(
        "Tutorial fixture seed " + std::to_string(kTutorialSeed) + "/node " +
        std::to_string(kTutorialNode) +
        " changed; re-probe the real run before updating expectations: " +
        message);
}

/***************************************************************************
  类型名称：PrivateSaveDirectory
  功    能：保存私有存档目录相关的路径。
  说    明：包含 path 字段。
 ***************************************************************************/
class PrivateSaveDirectory {
 public:
  /***************************************************************************
    函数名称：PrivateSaveDirectory
    功    能：初始化 PrivateSaveDirectory 对象，接收基础值。
    输入参数：base：修正前的基础值。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  explicit PrivateSaveDirectory(const fs::path& base)
      : path(base /
             (L"tutorial-save-" + std::to_wstring(GetCurrentProcessId()) +
              L"-" + std::to_wstring(GetTickCount64()))) {
    Check(path.is_absolute() && fs::create_directory(path),
          "could not create private save directory");
    if (SetEnvironmentVariableW(L"CTS_SAVE_DIR", path.c_str()) == 0) {
      std::error_code ignored;
      fs::remove(path, ignored);
      throw std::runtime_error("could not set private CTS_SAVE_DIR");
    }
  }

  /***************************************************************************
    函数名称：~PrivateSaveDirectory
    功    能：结束 PrivateSaveDirectory 对象的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 fs::remove_all。
   ***************************************************************************/
  ~PrivateSaveDirectory() {
    std::error_code ignored;
    fs::remove_all(path, ignored);
  }

  const fs::path path;
};

/***************************************************************************
  函数名称：ReadBytes
  功    能：计算字符串中的读取字节。
  输入参数：path：目标文件路径。
  返 回 值：读取字节对应的文本。
  说    明：处理过程中调用 Check。
 ***************************************************************************/
std::string ReadBytes(const fs::path& path) {
  std::ifstream file(path, std::ios::binary);
  Check(static_cast<bool>(file), "could not read private save/history fixture");
  return {std::istreambuf_iterator<char>(file),
          std::istreambuf_iterator<char>()};
}

/***************************************************************************
  函数名称：Snapshot
  功    能：获取测试中的状态快照。
  输入参数：tutorial：教程上下文。
  返 回 值：当前发布状态的快照副本。
  说    明：处理过程中调用 tutorial.session->battle_client、Check。
 ***************************************************************************/
BattleSnapshot Snapshot(TutorialRunContext& tutorial) {
  const auto snapshot = tutorial.session->battle_client()->latestSnapshot();
  Check(snapshot.has_value(), "no authoritative battle snapshot");
  return *snapshot;
}

/***************************************************************************
  函数名称：Submit
  功    能：向被测接口提交操作。
  输入参数：tutorial：教程上下文；command：待提交的战斗操作；state：命令状态的当前状态，
            默认为 CommandState::Resolved；error：错误信息的输出位置，
            默认为 CommandError::None。
  返 回 值：本次产生的命令回执及可选状态帧。
  说    明：处理过程中调用 tutorial.session->battle_client、client.submit、Snapshot。
 ***************************************************************************/
BattleUpdate Submit(TutorialRunContext& tutorial, BattleCommand command,
                    CommandState state = CommandState::Resolved,
                    CommandError error = CommandError::None) {
  auto& client = *tutorial.session->battle_client();
  const auto id = client.submit(Snapshot(tutorial).stamp, std::move(command));
  auto updates = client.pollUpdates();
  Check(updates.size() == 1 && !updates.front().stopped,
        "solo command did not return one live update");
  const auto& results = updates.front().results;
  Check(results.size() == 1 && results.front().key.id == id &&
            results.front().key.player == kPlayer &&
            results.front().state == state && results.front().error == error,
        "unexpected authoritative command receipt");
  tutorial.controller.Observe(updates.front());
  return std::move(updates.front());
}

/***************************************************************************
  函数名称：HasEvent
  功    能：检查是否存在事件。
  输入参数：update：本次处理产生的战斗更新；matches：匹配。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：供教程执行相关用例使用。
 ***************************************************************************/
template <class Event, class Predicate>
bool HasEvent(const BattleUpdate& update, Predicate matches) {
  return update.frame &&
         std::any_of(update.frame->events.begin(), update.frame->events.end(),
                     [&](const BattleEvent& event) {
                       const auto* data = std::get_if<Event>(&event.data);
                       return data && matches(*data);
                     });
}

/***************************************************************************
  函数名称：FindCard
  功    能：计算卡牌实例编号中的查找牌。
  输入参数：snapshot：已发布的战斗状态快照；definition：卡牌定义编号。
  返 回 值：对应的卡牌实例编号。
  说    明：处理过程中调用 Fixture。
 ***************************************************************************/
CardInstanceId FindCard(const BattleSnapshot& snapshot,
                        CardDefinitionId definition) {
  const auto& hand = snapshot.players.at(0).hand;
  const auto it = std::find_if(hand.begin(), hand.end(), [&](const auto& card) {
    return card.definition == definition;
  });
  Fixture(it != hand.end(), "required starter card is missing");
  return it->id;
}

/***************************************************************************
  函数名称：CheckSaveDisabled
  功    能：验证存档禁用的行为。
  输入参数：session：当前会话；path：目标文件路径。
  返 回 值：无。
  说    明：处理过程中调用 Check、session.SaveGame、session.SaveRoomEntry。
 ***************************************************************************/
void CheckSaveDisabled(GameSession& session, const std::string& path) {
  Check(!session.SaveGame(path) && !session.SaveRoomEntry(path) &&
            !session.SaveCompletedRoom(path) && !session.SaveWonEvent(path) &&
            !session.LoadGame(path),
        "tutorial accepted an ordinary save/load operation");
}

/***************************************************************************
  函数名称：OpenTutorial
  功    能：计算教程执行上下文中的打开教程。
  输入参数：savePath：存档路径。
  返 回 值：教程执行上下文。
  说    明：处理过程中调用 GameSession::CreateTutorial、Check、GameSession::Get。
 ***************************************************************************/
TutorialRunContext OpenTutorial(const std::string& savePath) {
  TutorialRunContext tutorial;
  tutorial.session = GameSession::CreateTutorial(kTutorialSeed);
  Check(tutorial.session && tutorial.session.get() != &GameSession::Get() &&
            tutorial.session->IsTutorial() && tutorial.session->HasRun(),
        "tutorial is not an isolated session");
  auto& session = *tutorial.session;
  auto& controller = tutorial.controller;
  Check(controller.Step() == TutorialStep::Map &&
            !controller.IntentInspected() && controller.BlockAbsorbed() == 0 &&
            controller.HpLost() == 0,
        "fresh/retried controller retained previous progress");
  Fixture(session.seed() == kTutorialSeed &&
              session.character().definition_id ==
                  static_cast<unsigned>(kIroncladCharacter) &&
              session.current_node() == -1,
          "tutorial did not start on the Ironclad's real map");
  Fixture(
      session.deck().size() == kStarter.size() &&
          std::equal(kStarter.begin(), kStarter.end(), session.deck().begin(),
                     [](auto expected, const auto& card) {
                       return static_cast<unsigned>(expected) ==
                                  card.definition_id &&
                              !card.upgraded;
                     }),
      "initial deck is not five Strikes, four Defends and one Bash");
  Check(session.held_potions().empty() &&
            !session.run()->RevealPotion(kPlayer, PotionRewardSource::Starting),
        "a potion was preloaded or queued at tutorial startup");
  CheckSaveDisabled(session, savePath);

  Check(controller.TargetNode() == kTutorialNode, "wrong opening map target");
  const auto* node = session.map().Find(controller.TargetNode());
  Fixture(session.map().AvailableNodes(-1) == std::vector<int>{0, 11, 16} &&
              node && node->floor == 1 && node->column == 3 &&
              node->type == NodeType::kBattle && !node->next.empty(),
          "opening map or designated ordinary room differs");
  Check(!session.EnterNode(-1) && !session.EnterNode(11),
        "accepted an invalid or alternate map node");
  controller.EnterRoom(session);
  Check(controller.Step() == TutorialStep::Map,
        "invalid map entry advanced the tutorial");
  const auto room = session.EnterNode(controller.TargetNode());
  Check(room && room->type == RoomType::Monster &&
            session.current_node() == kTutorialNode,
        "the session did not enter the designated battle room");
  controller.EnterRoom(session);
  controller.Acknowledge();
  Check(controller.Step() == TutorialStep::Hand,
        "hand step advanced before the first real frame");
  CheckSaveDisabled(session, savePath);
  Check(session.BeginBattle(), "the real tutorial battle could not start");
  const auto updates = session.battle_client()->pollUpdates();
  Check(
      updates.size() == 1 && updates.front().frame && !updates.front().stopped,
      "the battle did not publish its opening frame");
  controller.Observe(updates.front());
  Check(controller.Step() == TutorialStep::Hand && controller.HandReady(),
        "the first hand must be ready but still require acknowledgement");

  const auto first = Snapshot(tutorial);
  Fixture(first.stamp.round == 1 && first.phase == BattlePhase::PlayerAction &&
              first.players.size() == 1 &&
              first.players.front().player == kPlayer &&
              first.enemies.size() == 1 &&
              session.current_enemy_lineup() ==
                  std::vector<EnemyDefinitionId>{EnemyDefinitionId{1101}},
          "first battle no longer opens against the lone Mine Hound (1101)");
  const auto& player = first.players.front();
  const auto& enemy = first.enemies.front();
  Fixture(
      player.energy == 3 && player.piles.draw == 5 &&
          player.piles.discard == 0 && player.hand.size() == kHand.size() &&
          std::equal(kHand.begin(), kHand.end(), player.hand.begin(),
                     [](auto expected, const auto& card) {
                       return card.definition == expected && !card.upgraded &&
                              card.energyCost == (expected == kBash ? 2 : 1);
                     }),
      "first hand, its exact costs, energy or piles differ");
  Check(player.combatant.hp == player.combatant.maxHp &&
            player.combatant.hp == session.hp(),
        "fresh/retried battle did not restore the starter's full HP");
  Check(player.potions.empty() && session.held_potions().empty(),
        "battle loaded a starting potion");
  Fixture(
      enemy.combatant.block == 0 && enemy.intent &&
          enemy.intent->moveId == 1011 &&
          enemy.intent->targets == std::vector<EntityId>{player.combatant.id} &&
          enemy.intent->previews.size() == 1 &&
          enemy.intent->previews.front().kind == IntentKind::Attack &&
          enemy.intent->previews.front().amount == 6 &&
          enemy.intent->previews.front().repetitions == 1,
      "first enemy intent is not the visible six-damage Bite");
  return tutorial;
}

/***************************************************************************
  函数名称：PlayAndCheckLesson
  功    能：出牌与检查教训。
  输入参数：tutorial：教程上下文；inspectFirst：是否检查首个。
  返 回 值：无。
  说    明：处理过程中调用 controller.Acknowledge、Check、controller.Step。
 ***************************************************************************/
void PlayAndCheckLesson(TutorialRunContext& tutorial, bool inspectFirst) {
  auto& controller = tutorial.controller;
  controller.Acknowledge();
  Check(controller.Step() == TutorialStep::Attack,
        "first hand acknowledgement did not unlock attack");
  const auto first = Snapshot(tutorial);
  const auto& player = first.players.front();
  const auto& enemy = first.enemies.front().combatant;
  const auto bash = FindCard(first, kBash);
  Submit(tutorial, CancelEndTurnCommand{}, CommandState::Rejected,
         CommandError::NotReady);
  Submit(tutorial, PlayCardCommand{bash, {player.combatant.id}},
         CommandState::Rejected, CommandError::InvalidTarget);
  controller.InspectStatus();
  Check(
      controller.Step() == TutorialStep::Attack && !controller.StatusReady() &&
          Snapshot(tutorial).enemies.front().combatant.hp == enemy.hp,
      "cancellation or invalid target advanced attack or status without real damage");

  const auto attack = Submit(tutorial, PlayCardCommand{bash, {enemy.id}});
  Check(
      controller.Step() == TutorialStep::Status && controller.StatusReady() &&
          Snapshot(tutorial).enemies.front().combatant.hp < enemy.hp &&
          HasEvent<DamageAppliedEvent>(
              attack,
              [&](const auto& damage) {
                return damage.source == player.combatant.id &&
                       damage.target == enemy.id && damage.hpLost > 0;
              }) &&
          HasEvent<StatusChangedEvent>(
              attack,
              [&](const auto& status) {
                return status.target == enemy.id &&
                       status.status == kVulnerableStatus && status.stacks > 0;
              }),
      "accepted Bash did not actually injure the enemy and expose Vulnerable");
  controller.Acknowledge();
  Check(controller.Step() == TutorialStep::Status,
        "generic confirmation bypassed status inspection");
  controller.InspectStatus();
  Check(controller.Step() == TutorialStep::Guard,
        "real Vulnerable inspection did not unlock guard");
  if (inspectFirst) {
    controller.InspectIntent();
    Check(controller.IntentInspected() &&
              controller.Step() == TutorialStep::Guard,
          "viewing the real enemy intent alone bypassed the guard requirement");
  }
  Submit(tutorial, PlayCardCommand{FindCard(first, kDefend), {}});
  const auto guarded = Snapshot(tutorial).players.front();
  if (!inspectFirst) {
    Check(!controller.IntentInspected() &&
              controller.Step() == TutorialStep::Guard,
          "playing Defend alone bypassed the enemy intent requirement");
    controller.InspectIntent();
  }
  Check(
      controller.Step() == TutorialStep::EndTurn &&
          guarded.combatant.block == 5 && guarded.energy == 0,
      "legal Defend plus real intent inspection did not unlock ending the turn");
  Submit(tutorial, PlayCardCommand{FindCard(first, kStrike), {enemy.id}},
         CommandState::Rejected, CommandError::InsufficientEnergy);
  Check(controller.Step() == TutorialStep::EndTurn &&
            Snapshot(tutorial).players.front().energy == guarded.energy,
        "an unaffordable attack progressed the lesson or changed energy");

  const auto turn = Submit(tutorial, EndTurnCommand{});
  const auto next = Snapshot(tutorial);
  Check(
      HasEvent<PhaseChangedEvent>(
          turn,
          [](const auto& phase) {
            return phase.round == 1 && phase.phase == BattlePhase::EnemyAction;
          }) &&
          HasEvent<DamageAppliedEvent>(turn,
                                       [&](const auto& damage) {
                                         return damage.source == enemy.id &&
                                                damage.target ==
                                                    player.combatant.id &&
                                                damage.blockAbsorbed == 5 &&
                                                damage.hpLost == 1;
                                       }) &&
          next.players.front().combatant.hp == player.combatant.hp - 1 &&
          controller.BlockAbsorbed() == 5 && controller.HpLost() == 1,
      "real enemy action did not account for both blocked damage and HP lost");
  Check(
      next.stamp.round == 2 && next.phase == BattlePhase::PlayerAction &&
          next.players.front().energy == player.energy &&
          next.players.front().hand.size() == kHand.size() &&
          HasEvent<CardDrawnEvent>(
              turn, [&](const auto& draw) { return draw.player == kPlayer; }) &&
          controller.Step() == TutorialStep::NewRound &&
          controller.NewRoundReady(),
      "the next player round did not really draw a hand and restore energy");
  controller.Acknowledge();
  Check(controller.Step() == TutorialStep::Victory,
        "second hand acknowledgement did not unlock the victory lesson");
}

/***************************************************************************
  函数名称：WinFight
  功    能：取得胜利战斗。
  输入参数：tutorial：教程上下文。
  返 回 值：本次产生的命令回执及可选状态帧。
  说    明：处理过程中调用 Check、session.FinishBattle、session.PendingCardRewardGroup。
 ***************************************************************************/
BattleUpdate WinFight(TutorialRunContext& tutorial) {
  auto& session = *tutorial.session;
  Check(!session.FinishBattle() && !session.PendingCardRewardGroup(),
        "nonterminal battle awarded a card");
  BattleUpdate last;
  for (int i = 0; i < 80; ++i) {
    const auto snapshot = Snapshot(tutorial);
    if (snapshot.outcome) break;
    const auto& player = snapshot.players.front();
    const auto& enemy = snapshot.enemies.front().combatant;
    // 无论首张奖励牌选什么，都可以使用初始攻击牌。
    auto best = player.hand.end();
    auto defend = player.hand.end();
    for (auto card = player.hand.begin(); card != player.hand.end(); ++card) {
      if (card->energyCost > player.energy) continue;
      if (card->definition == kBash ||
          (card->definition == kStrike && best == player.hand.end()))
        best = card;
      if (card->definition == kDefend) defend = card;
    }
    if (best != player.hand.end())
      last = Submit(tutorial, PlayCardCommand{best->id, {enemy.id}});
    else if (defend != player.hand.end())
      last = Submit(tutorial, PlayCardCommand{defend->id, {}});
    else
      last = Submit(tutorial, EndTurnCommand{});
  }
  Fixture(
      Snapshot(tutorial).outcome == BattleOutcome::Victory &&
          HasEvent<BattleEndedEvent>(
              last,
              [](auto end) { return end.outcome == BattleOutcome::Victory; }),
      "starter cards no longer produce an authoritative victory on this route");
  return last;
}

/***************************************************************************
  函数名称：FinishFightAndReward
  功    能：结束战斗与奖励。
  输入参数：tutorial：教程上下文；claim：是否领取；savePath：存档路径。
  返 回 值：无。
  说    明：处理过程中调用 controller.IsFinalBattle、WinFight、Check。
 ***************************************************************************/
void FinishFightAndReward(TutorialRunContext& tutorial, bool claim,
                          const std::string& savePath) {
  auto& session = *tutorial.session;
  auto& controller = tutorial.controller;
  const bool final = controller.IsFinalBattle();
  WinFight(tutorial);
  Check(controller.Step() == TutorialStep::Reward && session.FinishBattle(),
        "real victory did not unlock and settle the reward room");
  if (!final)
    Fixture(!session.run()->RevealPotion(kPlayer),
            "this seed should not roll a potion after the first battle");
  const auto group = session.PendingCardRewardGroup();
  Fixture(group == 0, "expected the first battle's normal card reward group");
  const auto offer = session.OpenCardRewards(*group);
  Fixture(offer && offer->choices.size() == kOffers.size(),
          "normal three-card reward unavailable");
  if (!final)
    Fixture(std::equal(kOffers.begin(), kOffers.end(), offer->choices.begin(),
                       [](auto expected, const auto& card) {
                         return card.definition == expected && !card.upgraded;
                       }),
            "the first battle's real card choices changed");
  Check(!session.ChooseCard(kOffers.size(), *group),
        "out-of-range reward was accepted");
  controller.LeaveReward();
  Check(controller.Step() == TutorialStep::Reward,
        "leaving before resolving cards completed the tutorial");
  const auto before = session.deck().size();
  const auto selected = claim ? std::optional<std::size_t>{0} : std::nullopt;
  Check(session.ChooseCard(selected, *group),
        "could not resolve the actual card reward");
  const auto after = session.deck().size();
  Check(after == before + (claim ? 1 : 0) &&
            (!claim ||
             session.deck().back().definition_id ==
                 static_cast<unsigned>(offer->choices.front().definition)) &&
            !session.PendingCardRewardGroup() &&
            !session.ChooseCard(selected, *group),
        "claim/skip had the wrong deck effect or could be applied twice");
  controller.CardRewardResolved(before, after);
  Check(controller.Step() == TutorialStep::Reward &&
            controller.RewardResolved() &&
            controller.DeckSizeBeforeReward() == before &&
            controller.DeckSizeAfterReward() == after,
        "controller did not retain the actual deck change in the reward step");
  if (final && session.run()->RevealPotion(kPlayer, PotionRewardSource::Battle))
    Check(session.run()->ResolvePotion(kPlayer, false),
          "could not skip final battle's ordinary potion reward");
  controller.LeaveReward();
  Check(controller.Step() ==
            (final ? TutorialStep::Complete : TutorialStep::EventMap),
        "leaving resolved rewards ended the route at the wrong step");
  CheckSaveDisabled(session, savePath);
}

/***************************************************************************
  函数名称：EnterEvent
  功    能：进入事件。
  输入参数：tutorial：教程上下文；node：当前章节的房间编号；eventId：事件编号；expected：预期结果。
  返 回 值：无。
  说    明：处理过程中调用 Check、controller.TargetNode、session.map。
 ***************************************************************************/
void EnterEvent(TutorialRunContext& tutorial, int node, EventId eventId,
                TutorialStep expected) {
  auto& session = *tutorial.session;
  auto& controller = tutorial.controller;
  Check(controller.TargetNode() == node, "wrong tutorial event target");
  const auto* mapNode = session.map().Find(node);
  Fixture(mapNode && mapNode->type == NodeType::kEvent,
          "prescribed event missing from the tutorial map");
  const auto room = session.EnterNode(node);
  Fixture(room && room->type == RoomType::Event && !room->encounter &&
              session.current_event() &&
              session.current_event()->id == eventId &&
              session.HasOpenRoomTransaction(),
          "fixed node did not reveal its legal event");
  controller.EnterRoom(session);
  Check(
      controller.Step() == expected && !controller.LeaveEvent(session) &&
          !session.SettleEvent(),
      "entering or leaving the event granted its reward without a real choice");
  Check(
      !session.Vote(1) && session.Vote(kTutorialEventOption) &&
          session.SettleEvent(),
      "wrong branch accepted or intended event branch did not settle through the real run");
  const auto* receipt = session.run()->Rooms().Receipt(node);
  Check(receipt && receipt->id == eventId &&
            receipt->option == kTutorialEventOption &&
            receipt->changes.size() == 1 && !session.SettleEvent(),
        "event receipt missing or applied twice");
}

/***************************************************************************
  函数名称：EnterFinalFight
  功    能：进入最终战斗。
  输入参数：tutorial：教程上下文。
  返 回 值：无。
  说    明：处理过程中调用 session.run、session.finished_battle、Snapshot。
 ***************************************************************************/
void EnterFinalFight(TutorialRunContext& tutorial) {
  auto& session = *tutorial.session;
  auto& controller = tutorial.controller;
  const auto* run = session.run();
  const auto firstBattle = session.finished_battle();
  const auto oldSnapshot = Snapshot(tutorial);
  const auto initialRelics = run->Resources().Assets(kPlayer)->relics.size();
  Check(session.held_potions().empty() &&
            !run->Resources().Assets(kPlayer)->relics.count(kTutorialRelic),
        "event loot existed before the events were settled");
  EnterEvent(tutorial, kTutorialRelicNode, kTutorialRelicEvent,
             TutorialStep::Event);
  const auto* relicReceipt = run->Rooms().Receipt(kTutorialRelicNode);
  const auto* assets = run->Resources().Assets(kPlayer);
  Check(relicReceipt->changes.front().eventRelic == kTutorialRelic &&
            assets->relics.count(kTutorialRelic) == 1 &&
            assets->relics.size() == initialRelics + 1 &&
            session.held_potions().empty() &&
            !session.EnterNode(kTutorialPotionNode),
        "relic was not really gained, or event exit was bypassed");
  Check(controller.LeaveEvent(session) &&
            controller.Step() == TutorialStep::PotionMap &&
            !session.HasOpenRoomTransaction(),
        "settled relic event did not reopen the map without saving");

  EnterEvent(tutorial, kTutorialPotionNode, kTutorialPotionEvent,
             TutorialStep::PotionEvent);
  const auto* potionReceipt = run->Rooms().Receipt(kTutorialPotionNode);
  Check(potionReceipt->changes.front().request == EventRequest::Potion &&
            session.HasEventPotionReward() && session.held_potions().empty() &&
            !controller.LeaveEvent(session),
        "a queued event reward was treated as a potion already received");
  Fixture(session.run()->RevealPotion(kPlayer, PotionRewardSource::Event) ==
              kTutorialPotion,
          "the event reward no longer rolls Mutagenic Oil");
  Check(
      !controller.LeaveEvent(session) &&
          !session.EnterNode(kTutorialFinalNode) &&
          session.run()->ResolvePotion(kPlayer, true) &&
          !session.HasEventPotionReward() &&
          session.held_potions() == std::vector<PotionId>{kTutorialPotion},
      "untaken potion advanced the route, or the real potion did not enter the inventory");
  Check(controller.LeaveEvent(session) &&
            controller.Step() == TutorialStep::FinalMap &&
            controller.TargetNode() == kTutorialFinalNode &&
            !session.HasOpenRoomTransaction(),
        "claimed potion did not unlock the connected final battle");

  const auto room = session.EnterNode(kTutorialFinalNode);
  Fixture(room && room->type == RoomType::Monster && room->encounter &&
              room->encounter->group == 2,
          "final node did not draw the expected W02 encounter");
  controller.EnterRoom(session);
  Check(controller.Step() == TutorialStep::PotionUse &&
            controller.IsFinalBattle() && !controller.RewardResolved(),
        "final battle did not start with fresh lesson progress");
  BattleUpdate stale;
  stale.frame = BattleFrame{oldSnapshot, {}};
  controller.Observe(stale);
  Check(session.BeginBattle(), "final battle did not start");
  const auto updates = session.battle_client()->pollUpdates();
  Check(updates.size() == 1 && updates.front().frame,
        "final battle did not publish its opening frame");
  controller.Observe(updates.front());
  const auto snapshot = Snapshot(tutorial);
  const auto& setup = *session.run()->StartedSetup();
  Fixture(
      firstBattle && snapshot.stamp.battle != firstBattle &&
          session.current_enemy_lineup() ==
              std::vector<EnemyDefinitionId>{EnemyDefinitionId{1102}} &&
          snapshot.players.front().potions ==
              std::vector<PotionDefinitionId>{
                  static_cast<PotionDefinitionId>(kTutorialPotion)},
      "second battle did not use a fresh battle ID, real W02 encounter and earned potion");
  Check(std::find(setup.players.front().relics.begin(),
                  setup.players.front().relics.end(),
                  kTutorialRelic) != setup.players.front().relics.end(),
        "event relic did not reach the final battle setup");
}

/***************************************************************************
  函数名称：UseTutorialPotion
  功    能：使用教程药水。
  输入参数：tutorial：教程上下文。
  返 回 值：无。
  说    明：处理过程中调用 Snapshot、controller.SkipHint、Submit。
 ***************************************************************************/
void UseTutorialPotion(TutorialRunContext& tutorial) {
  auto& controller = tutorial.controller;
  const auto first = Snapshot(tutorial);
  const auto& player = first.players.front();
  const auto potion = static_cast<PotionDefinitionId>(kTutorialPotion);
  controller.SkipHint();
  Submit(tutorial,
         UsePotionCommand{potion, {first.enemies.front().combatant.id}, 0},
         CommandState::Rejected, CommandError::InvalidTarget);
  Submit(tutorial, UsePotionCommand{potion, {}, 1}, CommandState::Rejected,
         CommandError::InvalidChoice);
  Check(
      controller.Step() == TutorialStep::PotionUse &&
          Snapshot(tutorial).players.front().potions == player.potions,
      "skipping or rejected potion use advanced the lesson or removed the potion");
  const auto update = Submit(tutorial, UsePotionCommand{potion, {}, 0});
  const auto gained = [&](StatusTypeId type) {
    return HasEvent<StatusChangedEvent>(update, [&](const auto& status) {
      return status.target == player.combatant.id && status.status == type &&
             status.stacks == 1;
    });
  };
  const auto after = Snapshot(tutorial).players.front();
  Check(
      controller.Step() == TutorialStep::FinalVictory &&
          after.potions.empty() && after.energy == player.energy &&
          gained(kStrengthStatus) && gained(kDexterityStatus),
      "accepted potion did not leave inventory, preserve energy and apply both real statuses");
  Submit(tutorial, UsePotionCommand{potion, {}, 0}, CommandState::Rejected,
         CommandError::InvalidChoice);
}

/***************************************************************************
  函数名称：LoseBattle
  功    能：失去战斗。
  输入参数：tutorial：教程上下文；savePath：存档路径。
  返 回 值：无。
  说    明：处理过程中调用 controller.SkipHint、Check、controller.Step。
 ***************************************************************************/
void LoseBattle(TutorialRunContext& tutorial, const std::string& savePath) {
  // 先验证跳过操作，再通过真实攻击耗尽首回合能量，确保被拒绝的防御无法完成查看意图后的格挡步骤。
  auto& controller = tutorial.controller;
  controller.SkipHint();
  Check(controller.Step() == TutorialStep::Attack,
        "could not skip the hand hint");
  const auto first = Snapshot(tutorial);
  const auto enemy = first.enemies.front().combatant.id;
  for (const auto& card : first.players.front().hand)
    if (card.definition == kStrike)
      Submit(tutorial, PlayCardCommand{card.id, {enemy}});
  controller.InspectStatus();
  Check(controller.Step() == TutorialStep::Status && !controller.StatusReady(),
        "a plain Strike let status inspection pass without Vulnerable");
  controller.SkipHint();
  controller.InspectIntent();
  Submit(tutorial, PlayCardCommand{FindCard(first, kDefend), {}},
         CommandState::Rejected, CommandError::InsufficientEnergy);
  Check(controller.Step() == TutorialStep::Guard &&
            Snapshot(tutorial).players.front().combatant.block == 0,
        "an unaffordable Defend satisfied the guard lesson");
  controller.SkipHint();
  Check(controller.Step() == TutorialStep::EndTurn,
        "could not skip a guard hint with no playable Defend");
  for (int round = 0; round < 30 && !Snapshot(tutorial).outcome; ++round)
    Submit(tutorial, EndTurnCommand{});
  Check(Snapshot(tutorial).outcome == BattleOutcome::Defeat &&
            tutorial.controller.Step() == TutorialStep::Failed &&
            tutorial.session->FinishBattle() && tutorial.session->IsDead() &&
            !tutorial.session->PendingCardRewardGroup(),
        "actual defeat did not fail the tutorial without reward");
  const auto tutorialReport = tutorial.session->run()->Statistics();
  Check(tutorialReport.assisted &&
            !cocosthespire::StoreRunHistory(tutorialReport),
        "a tutorial result could be archived in ordinary run history");
  CheckSaveDisabled(*tutorial.session, savePath);
}

/***************************************************************************
  函数名称：CheckIsolation
  功    能：验证隔离的行为。
  输入参数：directory：存档目录。
  返 回 值：无。
  说    明：处理过程中调用 cocosthespire::SaveFilePath、fs::u8path、Check。
 ***************************************************************************/
void CheckIsolation(const fs::path& directory) {
  const auto path = cocosthespire::SaveFilePath();
  const auto save = fs::u8path(path);
  Check(save.parent_path() == directory,
        "test refused to use a path outside private CTS_SAVE_DIR");
  const auto history = directory / "cts_run_history.dat";
  auto& ordinary = GameSession::Get();
  Check(!ordinary.HasRun() && fs::is_empty(directory),
        "expected no ordinary save/history at first launch");
  {
    auto tutorial = OpenTutorial(path);
    // 中途离开战斗时释放当前会话，与应用退出教程一致。
  }
  Check(!ordinary.HasRun() && fs::is_empty(directory),
        "tutorial exit created an ordinary session or files");

  ordinary.StartNewRun(GameSession::BuildCharacterData(
                           static_cast<unsigned>(kIroncladCharacter)),
                       kSaveSeed);
  Check(ordinary.HasRun() && !ordinary.IsTutorial() && ordinary.SaveGame(path),
        "could not create a valid private ordinary save");
  auto ordinaryFixture = GenerateStageMap(1, kTutorialSeed);
  Fixture(ordinaryFixture &&
              ordinaryFixture->nodes.at(kTutorialRelicNode).type ==
                  RoomType::Monster &&
              ordinaryFixture->nodes.at(kTutorialPotionNode).type ==
                  RoomType::Monster,
          "seed 236's original map no longer matches the tutorial overrides");
  Check(!ordinary.run()->EnterTutorialEvent(0, kTutorialRelicEvent) &&
            !ordinary.CompleteTutorialEvent(),
        "ordinary campaign accepted a tutorial-only event operation");
  auto result = ordinary.run()->Statistics();
  result.outcome = BattleOutcome::Victory;
  Check(cocosthespire::StoreRunHistory(result),
        "could not create a valid private ordinary history");
  const auto beforeSave = ReadBytes(save);
  const auto beforeHistory = ReadBytes(history);
  const auto CheckUnchanged = [&] {
    Check(ReadBytes(save) == beforeSave && ReadBytes(history) == beforeHistory,
          "tutorial changed the bytes of the private ordinary save/history");
    Check(ordinary.HasRun() && !ordinary.IsTutorial() &&
              ordinary.seed() == kSaveSeed &&
              ordinary.run()->Statistics().id == result.id &&
              ordinary.current_node() == -1 && !ordinary.HasActiveBattle(),
          "tutorial mutated the live ordinary singleton");
  };

  {
    auto tutorial = OpenTutorial(path);
  }
  CheckUnchanged();
  {
    auto tutorial = OpenTutorial(path);
    LoseBattle(tutorial, path);
  }
  CheckUnchanged();
  {
    auto retry = OpenTutorial(path);
    PlayAndCheckLesson(retry, true);
    FinishFightAndReward(retry, false, path);
    EnterFinalFight(retry);
    WinFight(retry);
    Check(
        retry.controller.Step() == TutorialStep::Failed &&
            retry.session->FinishBattle() &&
            retry.session->held_potions() ==
                std::vector<PotionId>{kTutorialPotion},
        "an actual final victory without using the potion counted as tutorial success");
  }
  CheckUnchanged();
  // 无论领取还是跳过奖励，重新开始都应复现开局和候选。
  for (bool claim : {true, false}) {
    {
      auto retry = OpenTutorial(path);
      PlayAndCheckLesson(retry, /*inspectFirst=*/claim);
      FinishFightAndReward(retry, claim, path);
      EnterFinalFight(retry);
      UseTutorialPotion(retry);
      FinishFightAndReward(retry, !claim, path);
      const auto statistics = retry.session->run()->Statistics();
      Check(
          retry.session->held_potions().empty() && statistics.assisted &&
              statistics.fights.size() == 2 &&
              std::all_of(
                  statistics.fights.begin(), statistics.fights.end(),
                  [](const auto& fight) { return fight.replayAttempt == 0; }) &&
              !cocosthespire::StoreRunHistory(statistics),
          "tutorial potion survived use or the tutorial wrote a replay/history entry");
    }
    CheckUnchanged();
  }
  Check(ordinary.LoadGame(path) && ordinary.seed() == kSaveSeed &&
            cocosthespire::LoadRunHistory().size() == 1,
        "ordinary Continue/history no longer works after tutorial attempts");
}
}  // namespace

/***************************************************************************
  函数名称：wmain
  功    能：获取入口信息。
  输入参数：argc：命令行参数个数；argv：命令行参数列表。
  返 回 值：入口。
  说    明：处理过程中调用 Check、CheckIsolation、error.what。
 ***************************************************************************/
int wmain(int argc, wchar_t** argv) {
  try {
    Check(argc == 2, "provide an absolute private test build directory");
    const PrivateSaveDirectory directory{argv[1]};
    CheckIsolation(directory.path);
    std::cout
        << "[PASS] tutorial route, authoritative status/event/relic/potion, two battles, rewards and isolation\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
