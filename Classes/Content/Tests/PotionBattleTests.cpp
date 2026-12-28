/***************************************************************************
  文件名称：PotionBattleTests.cpp
  功    能：验证药水战斗相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 BattleContent、CardCatalog、Monsters 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/CardCatalog.h"
#include "Content/Monsters.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：PotionRef
  功    能：取得药水引用。
  输入参数：id：药水编号。
  返 回 值：药水定义编号。
  说    明：供药水战斗相关用例使用。
 ***************************************************************************/
PotionDefinitionId PotionRef(PotionId id) {
  return PotionDefinitionId{static_cast<std::uint32_t>(id)};
}

/***************************************************************************
  函数名称：StatusStacks
  功    能：取得状态层数。
  输入参数：combatant：参战实体；type：状态类型编号。
  返 回 值：状态层数。
  说    明：供药水战斗相关用例使用。
 ***************************************************************************/
int StatusStacks(const CombatantView& combatant, StatusTypeId type) {
  for (const auto& status : combatant.statuses) {
    if (status.type == type) return status.stacks;
  }
  return 0;
}

/***************************************************************************
  类型名称：Battle
  功    能：保存战斗相关的核心、玩家、下一项编号。
  说    明：通过 Start、Submit、Self 提供相关操作。
 ***************************************************************************/
struct Battle {
  BattleSystem core{BattleContent()};
  PlayerId player{1};
  CommandId next_id{1};
  ClientSequence next_sequence = 1;
  ClientSequence ally_sequence = 1;

  /***************************************************************************
    函数名称：Start
    功    能：启动当前测试场景。
    输入参数：deck：玩家永久牌组，默认为 {}；hp：当前生命值，默认为 80；max_hp：生命上限，默认为 80；
              potions：药水，默认为 {}；bark：是否标志参数，默认为 false；
              with_ally：是否带有队友，默认为 false；character：角色定义编号，
              默认为 kIroncladCharacter；encounterKey：遭遇键，
              默认为 {EncounterPool::Weak, 1, 1}；tail：是否尾巴，
              默认为 false。
    返 回 值：无。
    说    明：处理过程中调用 PotionRef、CardId、FindMonsterEncounter。
   ***************************************************************************/
  void Start(std::vector<DeckEntry> deck = {}, int hp = 80, int max_hp = 80,
             std::vector<PotionId> potions = {}, bool bark = false,
             bool with_ally = false,
             CharacterDefinitionId character = kIroncladCharacter,
             EncounterGroup encounterKey = {EncounterPool::Weak, 1, 1},
             bool tail = false) {
    std::vector<PlayerSetup> players{
        {player, character, hp, max_hp, std::move(deck), {}}};
    if (!potions.empty()) players.front().potionCapacity = 6;
    players.front().sacredBark = bark;
    players.front().lizardTail = tail;
    for (const auto potion : potions)
      players.front().potions.push_back(PotionRef(potion));
    if (with_ally)
      players.push_back({PlayerId{2},
                         kIroncladCharacter,
                         hp,
                         max_hp,
                         {{CardId(CardPool::Ironclad, 2)}},
                         {}});
    const auto* encounter = FindMonsterEncounter(encounterKey);
    Check(encounter != nullptr, "测试遭遇缺失");
    const auto lineup = ResolveEncounter(encounter->key, players.size());
    Check(lineup.has_value(), "测试遭遇解析失败");
    const auto start = core.start({BattleId{1}, 42, players, *lineup});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "测试开战失败");
  }

  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：command：待提交的战斗操作；from_ally：是否来源队友，默认为 false。
    返 回 值：本次产生的命令回执及可选状态帧。
    说    明：处理过程中调用 core.snapshot、core.submit。
   ***************************************************************************/
  BattleUpdate Submit(BattleCommand command, bool from_ally = false) {
    const auto stamp = core.snapshot().stamp;
    const CommandId id = next_id;
    next_id = CommandId{static_cast<std::uint64_t>(next_id) + 1};
    const auto actor = from_ally ? PlayerId{2} : player;
    auto& sequence = from_ally ? ally_sequence : next_sequence;
    const CommandEnvelope envelope{stamp, actor, id, sequence,
                                   std::move(command)};
    auto update = core.submit(actor, envelope);
    for (const auto& result : update.results) {
      if (result.key.id == id) {
        sequence = std::max(sequence, result.nextExpectedSequence);
      }
    }
    return update;
  }

  /***************************************************************************
    函数名称：Self
    功    能：获取自身信息。
    输入参数：无。
    返 回 值：玩家视图。
    说    明：以 core.snapshot().players.front() 为依据。
   ***************************************************************************/
  PlayerView Self() const { return core.snapshot().players.front(); }
  /***************************************************************************
    函数名称：Enemy
    功    能：获取敌人信息。
    输入参数：无。
    返 回 值：敌人视图。
    说    明：以 core.snapshot().enemies.front() 为依据。
   ***************************************************************************/
  EnemyView Enemy() const { return core.snapshot().enemies.front(); }

  /***************************************************************************
    函数名称：Use
    功    能：使用测试输入。
    输入参数：potion：药水；slot：目标槽位的索引，默认为 0。
    返 回 值：本次产生的命令回执及可选状态帧。
    说    明：处理过程中调用 Submit、PotionRef。
   ***************************************************************************/
  BattleUpdate Use(PotionId potion, std::uint32_t slot = 0) {
    return Submit(UsePotionCommand{PotionRef(potion), {}, slot});
  }
};

/***************************************************************************
  函数名称：HasHandCard
  功    能：检查是否存在手牌视图。
  输入参数：battle：战斗场次标识；id：卡牌实例编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 battle.Self。
 ***************************************************************************/
bool HasHandCard(const Battle& battle, CardInstanceId id) {
  const auto hand = battle.Self().hand;
  return std::any_of(hand.begin(), hand.end(),
                     [=](const auto& card) { return card.id == id; });
}

/***************************************************************************
  函数名称：HandCard
  功    能：根据实例和定义生成一张手牌的公开视图。
  输入参数：battle：战斗场次标识；definition：卡牌定义编号。
  返 回 值：包含当前卡面和实例信息的 CardView。
  说    明：通过实例索引定位卡牌，引用不一致时抛出 logic_error。
 ***************************************************************************/
CardView HandCard(const Battle& battle, CardDefinitionId definition) {
  const auto hand = battle.Self().hand;
  const auto card = std::find_if(hand.begin(), hand.end(), [=](const auto& c) {
    return c.definition == definition;
  });
  Check(card != hand.end(), "测试手牌缺少目标牌");
  return *card;
}

/***************************************************************************
  函数名称：CountEvents
  功    能：取得数量事件。
  输入参数：update：本次处理产生的战斗更新。
  返 回 值：自动。
  说    明：处理过程中调用 Check。
 ***************************************************************************/
template <class Event>
auto CountEvents(const BattleUpdate& update) {
  Check(update.frame.has_value(), "测试命令没有战斗帧");
  return std::count_if(update.frame->events.begin(), update.frame->events.end(),
                       [](const auto& event) {
                         return std::holds_alternative<Event>(event.data);
                       });
}

/***************************************************************************
  函数名称：Definitions
  功    能：定义。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、FindPotionBattleDefinition、PotionRef。
 ***************************************************************************/
void Definitions() {
  for (auto id : {PotionId::BloodPotion, PotionId::Ashwater,
                  PotionId::SoldiersStew, PotionId::PoisonPotion,
                  PotionId::CunningPotion, PotionId::GhostInAJar}) {
    Check(FindPotionBattleDefinition(PotionRef(id)) != nullptr,
          "角色药水缺少战斗内定义");
  }
  for (auto id :
       {PotionId::DewTonic, PotionId::SpringTonic, PotionId::SunriseTonic}) {
    Check(FindPotionBattleDefinition(PotionRef(id)) == nullptr,
          "旧饮品不应可战斗内使用");
  }
}

/***************************************************************************
  函数名称：BloodPotion
  功    能：鲜血药水。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 battle.Start、battle.Submit、PotionRef。
 ***************************************************************************/
void BloodPotion() {
  Battle battle;
  battle.Start({}, 40, 80);
  const auto update =
      battle.Submit({UsePotionCommand{PotionRef(PotionId::BloodPotion), {}}});
  Check(update.results.front().state == CommandState::Resolved,
        "鲜血药水未受理");
  Check(battle.Self().combatant.hp == 56, "鲜血药水应按最大生命 20% 恢复");
}

/***************************************************************************
  函数名称：PoisonPotion
  功    能：中毒药水。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 battle.Start、battle.Enemy、battle.Submit。
 ***************************************************************************/
void PoisonPotion() {
  Battle battle;
  battle.Start();
  const auto target = battle.Enemy().combatant.id;
  const auto update = battle.Submit(
      {UsePotionCommand{PotionRef(PotionId::PoisonPotion), {target}}});
  Check(update.results.front().state == CommandState::Resolved, "毒药水未受理");
  Check(StatusStacks(battle.Enemy().combatant, kPoisonStatus) == 6,
        "毒药水应施加 6 层中毒");
}

/***************************************************************************
  函数名称：CunningPotion
  功    能：狡猾药水。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 battle.Start、battle.Submit、PotionRef。
 ***************************************************************************/
void CunningPotion() {
  Battle battle;
  battle.Start();
  const auto update =
      battle.Submit({UsePotionCommand{PotionRef(PotionId::CunningPotion), {}}});
  Check(update.results.front().state == CommandState::Resolved,
        "狡诈药水未受理");
  const auto hand = battle.Self().hand;
  Check(hand.size() == 3, "狡诈药水应加入 3 张牌");
  for (const auto& card : hand) {
    Check(card.definition == CardId(CardPool::Special, 2) && card.upgraded &&
              card.energyCost == 0,
          "狡诈药水应加入小刀+");
  }
}

/***************************************************************************
  函数名称：GhostInAJar
  功    能：幽灵中的A罐。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 battle.Start、battle.Submit、PotionRef。
 ***************************************************************************/
void GhostInAJar() {
  Battle battle;
  battle.Start();
  const auto used =
      battle.Submit({UsePotionCommand{PotionRef(PotionId::GhostInAJar), {}}});
  Check(used.results.front().state == CommandState::Resolved, "罐装幽灵未受理");
  Check(StatusStacks(battle.Self().combatant, kIntangibleStatus) == 1,
        "罐装幽灵应获得 1 层无实体");

  const auto ended = battle.Submit({EndTurnCommand{}});
  Check(ended.results.front().state == CommandState::Resolved, "结束回合失败");
  const auto snapshot = battle.core.snapshot();
  Check(snapshot.stamp.round == 2, "未进入下一回合");
  Check(snapshot.players.front().combatant.hp == 79,
        "无实体应把敌方攻击生命损失压到 1 点");
  Check(
      StatusStacks(snapshot.players.front().combatant, kIntangibleStatus) == 0,
      "无实体应在下一个玩家回合开始时衰减");
}

/***************************************************************************
  函数名称：SoldiersStew
  功    能：士兵炖汤。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 battle.Start、CardId、battle.Submit。
 ***************************************************************************/
void SoldiersStew() {
  Battle battle;
  battle.Start({{CardId(CardPool::Ironclad, 1), false}});
  const auto used =
      battle.Submit({UsePotionCommand{PotionRef(PotionId::SoldiersStew), {}}});
  Check(used.results.front().state == CommandState::Resolved, "士兵炖汤未受理");
  Check(StatusStacks(battle.Self().combatant, kReplayStrikeStatus) == 1,
        "士兵炖汤应获得 1 层重放");

  const auto hand = battle.Self().hand;
  const auto strike =
      std::find_if(hand.begin(), hand.end(), [](const CardView& card) {
        return card.definition == CardId(CardPool::Ironclad, 1);
      });
  Check(strike != hand.end(), "测试手牌缺少打击");
  const auto enemy = battle.Enemy();
  const int before = enemy.combatant.hp;
  const auto played =
      battle.Submit({PlayCardCommand{strike->id, {enemy.combatant.id}}});
  Check(played.results.front().state == CommandState::Resolved,
        "重放打击出牌失败");
  Check(battle.Enemy().combatant.hp == before - 12,
        "重放应让打击执行两次且只支付一次费用");
  Check(battle.Self().energy == 2, "重放不应重复扣费");
}

/***************************************************************************
  函数名称：StewStacksWithCardReplay
  功    能：炖汤层数带有牌回放。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、battle.Start、Check。
 ***************************************************************************/
void StewStacksWithCardReplay() {
  Battle battle;
  constexpr auto combo = CardId(CardPool::Ironclad, 314);
  constexpr auto strike = CardId(CardPool::Ironclad, 1);
  battle.Start({{combo}, {strike}});
  const auto find = [&](CardDefinitionId definition) {
    const auto hand = battle.Self().hand;
    const auto it = std::find_if(
        hand.begin(), hand.end(),
        [=](const CardView& card) { return card.definition == definition; });
    Check(it != hand.end(), "测试手牌缺少重放组合");
    return it->id;
  };
  Check(battle.Submit(UsePotionCommand{PotionRef(PotionId::SoldiersStew), {}})
                .results.front()
                .state == CommandState::Resolved,
        "士兵炖汤未受理");
  Check(battle.Submit(PlayCardCommand{find(combo), {}}).results.front().state ==
            CommandState::Resolved,
        "连环拳未受理");
  const auto enemy = battle.Enemy().combatant;
  const auto play = battle.Submit(PlayCardCommand{find(strike), {enemy.id}});
  Check(play.frame && play.results.front().state == CommandState::Resolved &&
            battle.Enemy().combatant.hp == enemy.hp - 18 &&
            battle.Self().energy == 1 && battle.Self().piles.discard == 2,
        "药水与卡牌重放应相加，但仅扣费和归堆一次");
  const auto& events = play.frame->events;
  Check(std::count_if(events.begin(), events.end(),
                      [](const auto& event) {
                        return std::holds_alternative<CardPlayedEvent>(
                            event.data);
                      }) == 3,
        "每次重放必须发布实际出牌事件，不能只复制伤害效果");
}

/***************************************************************************
  函数名称：Ashwater
  功    能：Ashwater。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 battle.Start、CardId、battle.Self。
 ***************************************************************************/
void Ashwater() {
  Battle battle;
  battle.Start({{CardId(CardPool::Ironclad, 1), false},
                {CardId(CardPool::Ironclad, 2), false}});
  const auto hand = battle.Self().hand;
  Check(hand.size() == 2, "测试手牌数量错误");
  const auto used =
      battle.Submit({UsePotionCommand{PotionRef(PotionId::Ashwater), {}}});
  Check(used.results.front().state == CommandState::WaitingForInput,
        "灰水应等待选牌");
  const auto snapshot = battle.core.snapshot();
  Check(snapshot.pendingChoice.has_value(), "灰水缺少选牌请求");
  const auto request = snapshot.pendingChoice->request;
  const auto chosen =
      battle.Submit({ChooseCardsCommand{request, {hand.front().id}}});
  Check(chosen.results.front().state == CommandState::Resolved,
        "灰水选牌回应失败");
  const auto after = battle.core.snapshot();
  Check(after.players.front().hand.size() == 1 &&
            after.players.front().piles.exhaust == 1,
        "灰水应消耗所选的手牌");
  const auto next = battle.Submit(EndTurnCommand{});
  Check(next.frame && next.results.front().state == CommandState::Resolved &&
            next.frame->snapshot.stamp.round == after.stamp.round + 1,
        "灰水恢复后必须释放用药续接，不能阻止下一轮");
}

/***************************************************************************
  函数名称：ForgeUpgradesOnlyCurrentHandForThisBattle
  功    能：锻造升级仅当前手牌对应当前战斗。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、battle.Start、battle.Self。
 ***************************************************************************/
void ForgeUpgradesOnlyCurrentHandForThisBattle() {
  Battle battle;
  constexpr auto strike = CardId(CardPool::Ironclad, 1);
  battle.Start(std::vector<DeckEntry>(15, {strike}), 80, 80,
               {PotionId::BlessingOfTheForge});
  const auto opening = battle.Self().hand;
  Check(battle.Use(PotionId::BlessingOfTheForge).results.front().state ==
            CommandState::Resolved,
        "锻造祝福未受理");
  const auto upgraded = battle.Self().hand;
  Check(upgraded.size() == opening.size() &&
            std::equal(opening.begin(), opening.end(), upgraded.begin(),
                       [](const auto& before, const auto& after) {
                         return before.id == after.id && after.upgraded;
                       }),
        "锻造祝福应原位升级所有当前手牌");
  for (int turn = 2; turn <= 4; ++turn) {
    Check(battle.Submit(EndTurnCommand{}).results.front().state ==
              CommandState::Resolved,
          "锻造祝福测试结束回合失败");
    for (const auto& card : battle.Self().hand) {
      const bool was_in_opening =
          std::any_of(opening.begin(), opening.end(),
                      [&](const auto& old) { return old.id == card.id; });
      Check(card.upgraded == was_in_opening,
            "升级应跨轮保留，但不能影响其他同名实例");
    }
  }
}

/***************************************************************************
  函数名称：DuplicationStacksAndExpires
  功    能：重复层数与到期。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、battle.Start、battle.Use。
 ***************************************************************************/
void DuplicationStacksAndExpires() {
  Battle battle;
  constexpr auto defend = CardId(CardPool::Ironclad, 2);
  constexpr auto strike = CardId(CardPool::Ironclad, 1);
  battle.Start({{defend}, {defend}, {strike}}, 80, 80,
               {PotionId::DuplicationPotion, PotionId::DuplicationPotion,
                PotionId::DuplicationPotion});
  for (int i = 0; i < 2; ++i) {
    const auto used = battle.Use(PotionId::DuplicationPotion);
    Check(used.results.front().state == CommandState::Resolved &&
              CountEvents<CardPlayedEvent>(used) == 0,
          "复制药水本身不能计作出牌");
  }
  const auto bad_play =
      battle.Submit(PlayCardCommand{HandCard(battle, strike).id, {}});
  Check(bad_play.results.front().state == CommandState::Rejected,
        "缺少目标的打击应被拒绝");
  const auto copied =
      battle.Submit(PlayCardCommand{HandCard(battle, defend).id, {}});
  Check(CountEvents<CardPlayedEvent>(copied) == 3 &&
            battle.Self().energy == 2 && battle.Self().piles.discard == 1 &&
            battle.Self().combatant.block == 15,
        "复制药水应叠加在下一张真实出牌且只付费、归堆一次");
  const auto ordinary =
      battle.Submit(PlayCardCommand{HandCard(battle, defend).id, {}});
  Check(CountEvents<CardPlayedEvent>(ordinary) == 1,
        "复制资格不应作用于第二张牌");
  Check(battle.Use(PotionId::DuplicationPotion).results.front().state ==
            CommandState::Resolved,
        "未使用的复制效果未安装");
  battle.Submit(EndTurnCommand{});
  const auto expired =
      battle.Submit(PlayCardCommand{HandCard(battle, defend).id, {}});
  Check(CountEvents<CardPlayedEvent>(expired) == 1,
        "未使用的复制效果应在本回合结束时到期");
}

/***************************************************************************
  函数名称：ClarityDrawsOnExactlyThreeFutureTurns
  功    能：清晰抽牌处理恰好三后续回合。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、battle.Start、battle.Use。
 ***************************************************************************/
void ClarityDrawsOnExactlyThreeFutureTurns() {
  for (const bool bark : {false, true}) {
    Battle battle;
    constexpr auto defend = CardId(CardPool::Ironclad, 2);
    battle.Start(std::vector<DeckEntry>(32, {defend}), 120, 120,
                 {PotionId::ClarityExtract}, bark);
    const int extra = bark ? 2 : 1;
    const auto used = battle.Use(PotionId::ClarityExtract);
    Check(used.results.front().state == CommandState::Resolved &&
              CountEvents<CardDrawnEvent>(used) == extra,
          "明晰提取物需要立刻额外抽牌");
    for (int turn = 2; turn <= 5; ++turn) {
      const auto ended = battle.Submit(EndTurnCommand{});
      Check(CountEvents<CardDrawnEvent>(ended) == 5 + (turn <= 4 ? extra : 0),
            "明晰提取物应在后续恰好三个本人回合额外抽牌，树皮不延长轮数");
    }
  }
}

/***************************************************************************
  函数名称：MadnessFiltersAndRevalidatesActualInstances
  功    能：疯狂筛选条件与重新校验实际实例。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、no_candidate.Start、no_candidate.Use。
 ***************************************************************************/
void MadnessFiltersAndRevalidatesActualInstances() {
  constexpr auto strike = CardId(CardPool::Ironclad, 1);
  constexpr auto x_cost = CardId(CardPool::Ironclad, 214);
  constexpr auto burn = CardId(CardPool::Special, 5);
  Battle no_candidate;
  no_candidate.Start({{x_cost}, {burn}}, 80, 80, {PotionId::MadnessPotion});
  const auto rejected = no_candidate.Use(PotionId::MadnessPotion);
  Check(rejected.results.front().state == CommandState::Rejected &&
            !no_candidate.core.snapshot().pendingChoice &&
            no_candidate.Self().potions.size() == 1,
        "没有合法候选时不能打开选择、不能扣药");

  for (const bool bark : {false, true}) {
    Battle battle;
    battle.Start({{strike}, {strike}, {x_cost}, {burn}}, 100, 100,
                 {PotionId::MadnessPotion}, bark);
    const auto used = battle.Use(PotionId::MadnessPotion);
    const auto choice = battle.core.snapshot().pendingChoice;
    Check(used.results.front().state == CommandState::WaitingForInput &&
              choice && choice->rule.minCount == 1 &&
              choice->rule.maxCount == (bark ? 2 : 1) &&
              choice->cardOptions.size() == 2 && battle.Self().potions.empty(),
          "癫狂之触只请求合法实例，树皮只加选择上限");
    const auto first = choice->cardOptions.front().id;
    const auto second = choice->cardOptions.back().id;
    for (const auto id :
         {HandCard(battle, x_cost).id, HandCard(battle, burn).id}) {
      const auto invalid =
          battle.Submit(ChooseCardsCommand{choice->request, {id}});
      const auto pending = battle.core.snapshot().pendingChoice;
      Check(invalid.results.front().state == CommandState::Rejected &&
                pending && pending->request == choice->request,
            "X 费和不可打出牌不能通过非法回应绕过候选筛选");
    }
    if (bark) {
      const auto duplicate =
          battle.Submit(ChooseCardsCommand{choice->request, {first, first}});
      Check(duplicate.results.front().state == CommandState::Rejected &&
                battle.core.snapshot().pendingChoice,
            "树皮不能重复选择同一张牌");
    }
    const auto chosen = bark ? std::vector<CardInstanceId>{first, second}
                             : std::vector<CardInstanceId>{first};
    const auto accepted =
        battle.Submit(ChooseCardsCommand{choice->request, chosen});
    Check(accepted.results.front().state == CommandState::Resolved &&
              !battle.core.snapshot().pendingChoice,
          "癫狂之触合法回应应恢复原链");
    battle.Submit(EndTurnCommand{});
    for (const auto& card : battle.Self().hand) {
      if (card.id == first || card.id == second)
        Check(card.energyCost == (card.id == first || bark ? 0 : 1),
              "零费只作用于所选实例且跨轮有效");
    }
    const auto enemy = battle.Enemy().combatant.id;
    const auto play = battle.Submit(PlayCardCommand{first, {enemy}});
    Check(play.results.front().state == CommandState::Resolved &&
              battle.Self().energy == 3,
          "选中的零费牌真实出牌时不能扣费");
  }
}

/***************************************************************************
  函数名称：SolidificationUsesCurrentBlock
  功    能：固化使用当前格挡。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、battle.Start、Check。
 ***************************************************************************/
void SolidificationUsesCurrentBlock() {
  for (const bool bark : {false, true}) {
    Battle battle;
    constexpr auto defend = CardId(CardPool::Ironclad, 2);
    battle.Start(
        {{defend}}, 80, 80,
        {PotionId::SolidificationPotion, PotionId::SolidificationPotion}, bark);
    Check(battle.Use(PotionId::SolidificationPotion).results.front().state ==
                  CommandState::Resolved &&
              battle.Self().combatant.block == 0,
          "固化药水不能从零凭空产生格挡");
    battle.Submit(PlayCardCommand{HandCard(battle, defend).id, {}});
    const auto used = battle.Use(PotionId::SolidificationPotion);
    Check(used.results.front().state == CommandState::Resolved &&
              battle.Self().combatant.block == (bark ? 25 : 15),
          "固化药水应把当前格挡变为三倍；树皮变为五倍而非六倍");
  }

  Battle duo;
  duo.Start({}, 80, 80, {PotionId::SolidificationPotion}, false, true);
  const auto partner = duo.core.snapshot().players.at(1);
  Check(duo.Submit(PlayCardCommand{partner.hand.front().id, {}}, true)
                .results.front()
                .state == CommandState::Resolved,
        "队友应能在援助之前获得格挡");
  Check(duo.Submit(EndTurnCommand{}, true).results.front().state ==
            CommandState::Resolved,
        "队友应能在援助之前准备完毕");
  const auto aid = duo.Submit(UsePotionCommand{
      PotionRef(PotionId::SolidificationPotion), {partner.combatant.id}, 0});
  const auto helped = duo.core.snapshot().players.at(1);
  Check(aid.results.front().state == CommandState::Resolved && helped.ready &&
            helped.combatant.block == 15 && duo.Self().combatant.block == 0 &&
            duo.Self().potions.empty(),
        "固化援助只改变已准备队友的格挡，只消耗使用者的药水");
}

/***************************************************************************
  函数名称：SerumRetainsWithoutPreventingHandDamage
  功    能：血清保留缺少阻止手牌伤害。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、battle.Start、HandCard。
 ***************************************************************************/
void SerumRetainsWithoutPreventingHandDamage() {
  for (const bool bark : {false, true}) {
    Battle battle;
    constexpr auto burn = CardId(CardPool::Special, 5);
    battle.Start({{burn}}, 150, 150, {PotionId::StabilitySerum}, bark);
    const auto card = HandCard(battle, burn).id;
    const auto owner = battle.Self().combatant.id;
    Check(battle.Use(PotionId::StabilitySerum).results.front().state ==
              CommandState::Resolved,
          "稳定血清未受理");
    const int rounds = bark ? 4 : 2;
    for (int turn = 1; turn <= rounds + 1; ++turn) {
      const auto ended = battle.Submit(EndTurnCommand{});
      Check(
          ended.frame && ended.results.front().state == CommandState::Resolved,
          "稳定血清测试结束回合失败");
      const auto& events = ended.frame->events;
      const bool discarded =
          std::any_of(events.begin(), events.end(), [=](const auto& event) {
            const auto* moved = std::get_if<CardMovedEvent>(&event.data);
            return moved && moved->card.id == card &&
                   moved->from == CardZone::Hand &&
                   moved->to == CardZone::Discard;
          });
      const bool hurt =
          std::any_of(events.begin(), events.end(), [=](const auto& event) {
            const auto* damage = std::get_if<DamageAppliedEvent>(&event.data);
            return damage && damage->target == owner &&
                   damage->kind == DamageKind::NonAttack && damage->hpLost == 2;
          });
      Check(discarded == (turn > rounds) && hurt && HasHandCard(battle, card),
            "血清应保留确切回合数，且不能取消状态牌本回合伤害");
    }
  }
}

/***************************************************************************
  函数名称：RitualAndFruitJuice
  功    能：仪式与果实果汁。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 battle.Start、battle.Use、Check。
 ***************************************************************************/
void RitualAndFruitJuice() {
  for (const bool bark : {false, true}) {
    Battle battle;
    battle.Start({}, 80, 100, {PotionId::FruitJuice, PotionId::RitualPotion},
                 bark);
    const int gain = bark ? 10 : 5;
    const auto fruit = battle.Use(PotionId::FruitJuice);
    Check(fruit.results.front().state == CommandState::Resolved &&
              CountEvents<HpHealedEvent>(fruit) == 1 &&
              battle.Self().combatant.hp == 80 + gain &&
              battle.Self().combatant.maxHp == 100 + gain,
          "果汁必须同时增加当前和最大生命，维持原缺血量");
    const int layers = bark ? 2 : 1;
    const auto ritual = battle.Use(PotionId::RitualPotion);
    Check(ritual.results.front().state == CommandState::Resolved &&
              StatusStacks(battle.Self().combatant, kRitualStatus) == layers &&
              StatusStacks(battle.Self().combatant, kStrengthStatus) == 0,
          "仪式应立即显示层数，力量延至回合结束");
    for (int turn = 1; turn <= 2; ++turn) {
      battle.Submit(EndTurnCommand{});
      Check(StatusStacks(battle.Self().combatant, kRitualStatus) == layers &&
                StatusStacks(battle.Self().combatant, kStrengthStatus) ==
                    layers * turn,
            "仪式每回合结束按层数增长力量，不衰减");
    }
  }
}

/***************************************************************************
  函数名称：BasicAndRolePotions
  功    能：基础与角色药水。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、resources.Start、checkUse。
 ***************************************************************************/
void BasicAndRolePotions() {
  /***************************************************************************
    类型名称：Id
    功    能：为编号定义类型别名。
    说    明：对应 PotionId，用于测试中的编号。
   ***************************************************************************/
  using Id = PotionId;
  const auto defend = CardId(CardPool::Ironclad, 2);
  const auto checkUse = [](const BattleUpdate& u) {
    Check(!u.stopped && u.frame && !u.results.empty() &&
              u.results.front().state == CommandState::Resolved,
          "正式用药应完成且发布真实快照");
  };
  Battle resources;
  resources.Start(
      std::vector<DeckEntry>(12, {defend}), 30, 80,
      {Id::BlockPotion, Id::EnergyPotion, Id::SwiftPotion, Id::RecoveryPotion,
       Id::RegenerationPotion, Id::IronHeartPotion});
  checkUse(resources.Use(Id::BlockPotion));
  Check(resources.Self().combatant.block == 12, "格挡药水");
  checkUse(resources.Use(Id::EnergyPotion));
  Check(resources.Self().energy == 5, "能量药水");
  checkUse(resources.Use(Id::SwiftPotion));
  Check(resources.Self().hand.size() == 8, "迅捷药水实际抽3");
  checkUse(resources.Use(Id::RecoveryPotion));
  Check(resources.Self().energy == 6 && resources.Self().hand.size() == 10,
        "痊愈同时回能及抽牌");
  checkUse(resources.Use(Id::RegenerationPotion));
  checkUse(resources.Use(Id::IronHeartPotion));
  Check(StatusStacks(resources.Self().combatant, kRegenerationStatus) == 5 &&
            StatusStacks(resources.Self().combatant, kPlatingStatus) == 7,
        "再生与覆甲初始层数");
  checkUse(resources.Submit(EndTurnCommand{}));
  Check(
      resources.Self().combatant.hp == 35 &&
          StatusStacks(resources.Self().combatant, kRegenerationStatus) == 4 &&
          StatusStacks(resources.Self().combatant, kPlatingStatus) == 6,
      "再生、覆甲须真实生效及衰减");

  Battle stats;
  stats.Start({}, 80, 80,
              {Id::StrengthPotion, Id::DexterityPotion, Id::SteroidPotion,
               Id::SpeedPotion, Id::MutagenicOil});
  for (const auto id : {Id::StrengthPotion, Id::DexterityPotion,
                        Id::SteroidPotion, Id::SpeedPotion, Id::MutagenicOil})
    checkUse(stats.Use(id));
  Check(
      StatusStacks(stats.Self().combatant, kStrengthStatus) == 3 &&
          StatusStacks(stats.Self().combatant, kDexterityStatus) == 3 &&
          StatusStacks(stats.Self().combatant, kTemporaryStrengthStatus) == 5 &&
          StatusStacks(stats.Self().combatant, kTemporaryDexterityStatus) == 5,
      "力量、敏捷、临时属性及异鱼之油的数值");
  checkUse(stats.Submit(EndTurnCommand{}));
  Check(!StatusStacks(stats.Self().combatant, kTemporaryStrengthStatus) &&
            !StatusStacks(stats.Self().combatant, kTemporaryDexterityStatus),
        "临时属性不得带入下轮");

  Battle damage;
  damage.Start({}, 80, 80,
               {Id::ExplosivePotion, Id::FirePotion, Id::WeakPotion,
                Id::FearPotion, Id::SoulbindPotion},
               false, false, kIroncladCharacter, {EncounterPool::Weak, 1, 3});
  const auto hp = damage.core.snapshot().enemies;
  const auto exploded = damage.Use(Id::ExplosivePotion);
  checkUse(exploded);
  Check(CountEvents<DamageAppliedEvent>(exploded) == 2 &&
            damage.Enemy().combatant.hp == hp[0].combatant.hp - 10 &&
            damage.core.snapshot().enemies[1].combatant.hp ==
                hp[1].combatant.hp - 10,
        "爆炸药水逐敌结算；酸囊虫不再有开场盾");
  Battle shielded;
  shielded.Start({}, 80, 80, {Id::ExplosivePotion}, false, false,
                 kIroncladCharacter, {EncounterPool::Weak, 3, 3});
  const auto beforeShield = shielded.core.snapshot().enemies.at(1).combatant;
  const auto blockedBlast = shielded.Use(Id::ExplosivePotion);
  checkUse(blockedBlast);
  const auto afterShield = shielded.core.snapshot().enemies.at(1).combatant;
  Check(beforeShield.block == 8 && afterShield.block == 0 &&
            afterShield.hp == beforeShield.hp - 2 &&
            CountEvents<DamageAppliedEvent>(blockedBlast) == 2,
        "爆炸药水仍可被重装角斗士的开场盾吸收");
  for (auto p : {Id::WeakPotion, Id::FearPotion})
    checkUse(damage.Submit(
        UsePotionCommand{PotionRef(p), {damage.Enemy().combatant.id}, 1}));
  checkUse(damage.Use(Id::SoulbindPotion, 1));
  Check(StatusStacks(damage.Enemy().combatant, kWeakStatus) == 4 &&
            StatusStacks(damage.Enemy().combatant, kVulnerableStatus) == 4 &&
            StatusStacks(damage.core.snapshot().enemies[1].combatant,
                         kWeakStatus) == 1,
        "虚弱、恐惧、缚魂的实际层数");
  const auto fire = damage.Submit(UsePotionCommand{
      PotionRef(Id::FirePotion), {damage.Enemy().combatant.id}, 0});
  checkUse(fire);
  Check(damage.Enemy().combatant.hp == 0 &&
            CountEvents<CardPlayedEvent>(fire) == 0,
        "火焰药水不是出牌");

  Battle ronin;
  ronin.Start(std::vector<DeckEntry>(12, {CardId(CardPool::Ronin, 2)}), 80, 80,
              {Id::FocusTincture, Id::BottleOfWine}, true, false,
              kRoninCharacter);
  checkUse(ronin.Use(Id::FocusTincture));
  checkUse(ronin.Use(Id::BottleOfWine));
  Check(StatusStacks(ronin.Self().combatant, kFocusStatus) == 6 &&
            StatusStacks(ronin.Self().combatant, kVulnerableStatus) == 1 &&
            ronin.Self().energy == 7 && ronin.Self().hand.size() == 9,
        "专注酊剂与一瓶酒树皮例外");

  Battle chaos;
  chaos.Start(std::vector<DeckEntry>(12, {CardId(CardPool::Ironclad, 1)}), 80,
              80, {Id::DistilledChaos});
  const auto distilled = chaos.Use(Id::DistilledChaos);
  checkUse(distilled);
  Check(CountEvents<CardPlayedEvent>(distilled) == 3 &&
            chaos.Self().energy == 3 && chaos.Enemy().combatant.hp == 20,
        "蒸馏混沌自动打出三张而不扣能");
}

/***************************************************************************
  函数名称：PotionGeneratingCards
  功    能：药水生成卡牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、random.Start、random.Submit。
 ***************************************************************************/
void PotionGeneratingCards() {
  /***************************************************************************
    类型名称：Id
    功    能：为编号定义类型别名。
    说    明：对应 PotionId，用于测试中的编号。
   ***************************************************************************/
  using Id = PotionId;
  const auto brew = CardId(CardPool::Colorless, 55);
  Battle random;
  random.Start({{brew}}, 80, 80, {Id::BlockPotion});
  const auto brewed =
      random.Submit(PlayCardCommand{HandCard(random, brew).id, {}});
  Check(brewed.frame && !brewed.stopped && random.Self().potions.size() == 2 &&
            random.Self().potions[0] == PotionRef(Id::BlockPotion) &&
            random.Self().potions[1] != PotionRef(Id::BottleOfWine) &&
            random.Self().piles.exhaust == 1,
        "炼制药水须实际生成一瓶非特殊药水并消耗牌本身");
  Battle full;
  full.Start({{brew}}, 80, 80, std::vector<PotionId>(6, Id::BlockPotion));
  const auto before = full.Self().potions;
  const auto blocked =
      full.Submit(PlayCardCommand{HandCard(full, brew).id, {}});
  Check(blocked.frame && !blocked.stopped &&
            !blocked.frame->snapshot.pendingChoice &&
            full.Self().potions == before && full.Self().piles.exhaust == 1,
        "满栏生成空过，不能跳过牌自身消耗或阻塞续接");
  const auto wine = CardId(CardPool::Ronin, 307);
  Battle vintage;
  vintage.Start({{wine, true}}, 80, 80, {Id::FocusTincture}, false, false,
                kRoninCharacter);
  const auto generated =
      vintage.Submit(PlayCardCommand{HandCard(vintage, wine).id, {}});
  Check(generated.frame && !generated.stopped &&
            vintage.Self().potions.size() == 2 &&
            vintage.Self().potions[1] == PotionRef(Id::BottleOfWine) &&
            vintage.Self().energy == 2,
        "佳酿+应按真实费用与特殊来源生成一瓶酒");
}

/***************************************************************************
  函数名称：InventoryAndRevival
  功    能：库存与复活。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 refill.Start、refill.Self、refill.Use。
 ***************************************************************************/
void InventoryAndRevival() {
  /***************************************************************************
    类型名称：Id
    功    能：为编号定义类型别名。
    说    明：对应 PotionId，用于测试中的编号。
   ***************************************************************************/
  using Id = PotionId;
  Battle refill;
  refill.Start({}, 80, 80,
               {Id::ChaosPotion, Id::BlockPotion, Id::BlockPotion,
                Id::BloodPotion, Id::EnergyPotion, Id::FirePotion});
  const auto original = refill.Self().potions;
  refill.Use(Id::ChaosPotion);
  const auto filled = refill.Self().potions;
  Check(filled.size() == 6 &&
            std::equal(original.begin() + 1, original.end(), filled.begin()),
        "满栏混沌喝掉本瓶后只生成一瓶，不覆盖现有药水");
  Battle passive;
  passive.Start({}, 3, 20, {Id::RevivalPotion, Id::RevivalPotion}, false, false,
                kIroncladCharacter, {EncounterPool::Weak, 1, 1}, true);
  const auto rejected = passive.Use(Id::RevivalPotion);
  Check(!rejected.results.empty() &&
            rejected.results.front().state == CommandState::Rejected &&
            passive.Self().potions.size() == 2,
        "复生药不允许主动消耗");
  for (int i = 0; i < 2; ++i) {
    const auto u = passive.Submit(EndTurnCommand{});
    Check(
        passive.Self().combatant.hp == 5 &&
            passive.Self().potions.size() == static_cast<std::size_t>(1 - i) &&
            CountEvents<PlayerRevivedEvent>(u) == 1 &&
            CountEvents<PlayerDiedEvent>(u) == 0,
        "连续致死每笔只消耗一瓶，不发死亡事件");
  }
  const auto fallback = passive.Submit(EndTurnCommand{});
  Check(passive.Self().combatant.hp == 10 && passive.Self().potions.empty() &&
            CountEvents<PlayerRevivedEvent>(fallback) == 1,
        "只有复生药全部用完后，才消费一次蜥蜴尾巴");
  Battle bark;
  bark.Start({}, 3, 20, {Id::RevivalPotion}, true);
  const auto strengthened = bark.Submit(EndTurnCommand{});
  Check(bark.Self().combatant.hp == 10 && bark.Self().potions.empty() &&
            CountEvents<PlayerRevivedEvent>(strengthened) == 1,
        "神圣树皮使复生药恢复50%生命");
  const auto bloodCost = CardId(CardPool::Ironclad, 206);
  Battle cost;
  cost.Start({{bloodCost}}, 2, 20, {Id::RevivalPotion});
  const auto choice = HandCard(cost, bloodCost);
  const auto u =
      cost.Submit(PlayCardCommand{choice.id, {cost.Enemy().combatant.id}});
  Check(u.frame && !u.stopped && cost.Self().combatant.hp == 5 &&
            cost.Enemy().combatant.hp < 38 && cost.Self().potions.empty(),
        "致死付血复活应继续正常牌面效果");
}

}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行药水战斗相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    Definitions();
    BasicAndRolePotions();
    InventoryAndRevival();
    PotionGeneratingCards();
    BloodPotion();
    PoisonPotion();
    CunningPotion();
    GhostInAJar();
    SoldiersStew();
    StewStacksWithCardReplay();
    Ashwater();
    ForgeUpgradesOnlyCurrentHandForThisBattle();
    DuplicationStacksAndExpires();
    ClarityDrawsOnExactlyThreeFutureTurns();
    MadnessFiltersAndRevalidatesActualInstances();
    SolidificationUsesCurrentBlock();
    SerumRetainsWithoutPreventingHandDamage();
    RitualAndFruitJuice();
    std::cout << "[PASS] 全部35种药水的正式效果、槽位、生成与复生\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
