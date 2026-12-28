/***************************************************************************
  文件名称：AdventureRunTests.cpp
  功    能：验证冒险会话相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 AdventureRun、AdventureSave、Dragon 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

#include "Content/AdventureRun.h"
#include "Content/AdventureSave.h"
#include "Content/Dragon.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
constexpr PlayerId a{1}, b{2};
constexpr BattleId first{101}, next{102};
const AdventureSeat warrior{a, kIroncladCharacter};
const AdventureSeat hunter{b, kSilentCharacter};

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
  类型名称：FirstPick
  功    能：组织首个选择的均匀索引。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct FirstPick final : DecisionRandom {
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：以 0 为依据。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count > 0, "奖励候选为空");
    return 0;
  }
};

/***************************************************************************
  函数名称：Route
  功    能：获取路线信息。
  输入参数：stage：当前章节；types：允许的类型。
  返 回 值：本章地图及房间连接关系。
  说    明：供冒险会话相关用例使用。
 ***************************************************************************/
StageMap Route(int stage, std::initializer_list<RoomType> types) {
  StageMap map;
  map.stage = stage;
  map.boss = stage == 1 ? StageBoss::Taotie : StageBoss::Giant;
  for (const auto type : types) {
    const auto index = map.nodes.size();
    if (index) map.nodes.back().next.push_back(index);
    map.nodes.push_back({1, static_cast<int>(index + 1), type, {}});
  }
  return map;
}

/***************************************************************************
  函数名称：Except
  功    能：获取除外信息。
  输入参数：id：事件编号。
  返 回 值：集合事件编号。
  说    明：处理过程中调用 EventCatalog。
 ***************************************************************************/
std::set<EventId> Except(EventId id) {
  std::set<EventId> seen;
  for (const auto& entry : EventCatalog())
    if (entry.id != id) seen.insert(entry.id);
  return seen;
}

/***************************************************************************
  函数名称：EventSeed
  功    能：取得事件种子。
  输入参数：map：当前章节地图。
  返 回 值：事件种子。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
std::uint64_t EventSeed(const StageMap& map) {
  for (std::uint64_t seed = 0; seed < 64; ++seed) {
    StageEncounters rooms(map, seed);
    if (rooms.Enter(0) && rooms.Enter(1)->type == RoomType::Event) return seed;
  }
  throw std::runtime_error("找不到正文测试种子");
}

/***************************************************************************
  函数名称：Play
  功    能：在测试战斗中打出指定卡牌。
  输入参数：run：所属的冒险会话；attack：是否当前攻击，默认为 true；
            firstSeatSequence：首个席位序号，默认为 0。
  返 回 值：当前发布状态的快照副本。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
BattleSnapshot Play(AdventureRun& run, bool attack = true,
                    ClientSequence firstSeatSequence = 0) {
  std::map<PlayerId, ClientSequence> seq{{a, firstSeatSequence}};
  for (int step = 0; step < 300; ++step) {
    const auto s = run.Snapshot();
    if (s.outcome) return s;
    const auto seat = std::find_if(
        s.players.begin(), s.players.end(),
        [](const auto& p) { return p.combatant.hp > 0 && !p.ready; });
    const auto enemy =
        std::find_if(s.enemies.begin(), s.enemies.end(),
                     [](const auto& e) { return e.combatant.hp > 0; });
    Check(seat != s.players.end() && enemy != s.enemies.end(),
          "缺少行动席位或目标");
    BattleCommand cmd = EndTurnCommand{};
    if (attack) {
      for (const auto& card : seat->hand) {
        const auto* info = FindCardInfo(card.definition);
        if (info->kind == CardKind::Attack && card.energyCost <= seat->energy &&
            (info->rarity == Rarity::Basic ||
             card.definition == CardId(CardPool::Ironclad, 113))) {
          cmd = PlayCardCommand{card.id, {enemy->combatant.id}};
          break;
        }
      }
    }
    const auto n = ++seq[seat->player];
    const auto update =
        run.Submit(seat->player, {s.stamp, seat->player, CommandId{n}, n, cmd});
    Check(update.frame && !update.stopped &&
              update.results.front().state == CommandState::Resolved,
          "正式核心拒绝正常行动");
  }
  throw std::runtime_error("超出战斗轮次预算");
}

/***************************************************************************
  函数名称：CheckStage
  功    能：验证章节的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Route、Check。
 ***************************************************************************/
void CheckStage() {
  // 验证战斗的写回，不把普通初始构筑能否战胜新版 Boss 作为结算前提。
  AncientResult start{
      ancient::C01,
      std::vector<DeckEntry>(10, {CardId(CardPool::Ironclad, 113), true}), 80,
      80};
  AdventureRun run({{a, kIroncladCharacter, start}}, Route(1, {RoomType::Boss}),
                   4);
  Check(!run.StartBattle(first, 42).update.frame && run.Enter(0) &&
            run.StartBattle(first, 42).update.frame,
        "未进房开战或正式入场错误");
  const auto end = Play(run);
  Check(
      end.outcome == BattleOutcome::Victory && end.players[0].combatant.hp < 74,
      "需要真实损血胜利");
  const auto win = run.Finish();
  const auto& p = run.Resources().Players()[0];
  Check(
      win && win->burningBloodHealing.at(a) == 6 && !run.Finish() &&
          p.hp == 80 && p.gold == 149 &&
          run.Snapshot().players[0].combatant.hp == end.players[0].combatant.hp,
      "回满、金币或快照错误");
  FirstPick rng;
  const auto second = Route(2, {RoomType::Monster});
  Check(!run.AdvanceStage(second) && run.OpenCards(first, a, rng) &&
            run.ChooseCard(first, a, 0) && !run.ChooseCard(first, a, 0) &&
            !run.StartBattle(next, 42).update.frame &&
            !run.AdvanceStage(second),
        "未选择首领遗物不可换图");
  const auto bossRelic = run.OpenBossRelics(a).value().relics[2];
  Check(run.ChooseBossRelic(a, StageBoss::Taotie, bossRelic) &&
            !run.AdvanceStage(Route(3, {RoomType::Monster})) &&
            run.AdvanceStage(second),
        "阶段门禁错误");
  Check(run.Enter(0) && !run.StartBattle(first, 42).update.frame,
        "切换 GameState 后重用了战斗编号");
  const auto opening = run.StartBattle(next, 42);
  Check(opening.update.frame &&
            opening.update.frame->snapshot.players[0].combatant.hp == 80 &&
            opening.update.frame->snapshot.players[0].piles.draw == 6,
        "回满生命或奖励牌未带入新阶段");
}

/***************************************************************************
  函数名称：CheckResourcesAndReentry
  功    能：验证资源与再次进入的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、EventSeed、Except。
 ***************************************************************************/
void CheckResourcesAndReentry() {
  const auto route = Route(1, {RoomType::Shop, RoomType::Event,
                               RoomType::Campfire, RoomType::Monster});
  AdventureRun run({warrior}, route, EventSeed(route), Except(EventId::T13));
  Check(run.Enter(0) && run.Enter(1) && run.Vote(a, 0) &&
            !run.SettleEvent({{a, {20}}}) &&
            run.Resources().Players()[0].gold == 99 &&
            run.SettleEvent({{a, {4}}}) && !run.SettleEvent() &&
            run.Resources().Players()[0].gold == 54,
        "事件错误扣款或重复处理");
  Check(run.Enter(2) && !run.Enter(3) && run.Camp(a, CampAction::Upgrade, 0) &&
            !run.Camp(a, CampAction::Rest) && run.Enter(3),
        "未完成火堆就能前进或允许重复操作");
  const auto start = run.StartBattle(first, 19);
  Check(start.update.frame &&
            start.update.frame->snapshot.players[0].piles.draw == 4 &&
            run.Resources().Players()[0].deck.front().upgraded &&
            !run.Cancel(next) && run.Cancel(first) && !run.Cancel(first) &&
            !run.StartBattle(first, 19).update.frame &&
            run.StartBattle(next, 19).update.frame &&
            run.Resources().Players()[0].gold == 54,
        "删牌、升级、取消重试未保持局外记录");
}

/***************************************************************************
  函数名称：CheckEventChoices
  功    能：验证事件选择的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、EventSeed、Except。
 ***************************************************************************/
void CheckEventChoices() {
  const auto route =
      Route(1, {RoomType::Shop, RoomType::Event, RoomType::Monster});
  AdventureRun run({warrior, hunter}, route, EventSeed(route),
                   Except(EventId::T07));
  Check(run.Enter(0) && run.Enter(1) && run.Vote(a, 1) && run.Vote(b, 1) &&
            run.SettleEvent(),
        "双人书摊事件未结算");
  for (const auto player : {a, b}) {
    Check(!run.Enter(2) && run.ChooseEventCard(EventId::T07, player, 0, 0) &&
              !run.ChooseEventCard(EventId::T07, player, 0, 0) &&
              run.ChooseEventCard(EventId::T07, player, 1, std::nullopt),
          "赠牌选择重复或串位");
  }
  Check(run.Enter(2) && run.StartBattle(first, 42).update.frame,
        "赠牌后未能开战");
  const auto s = run.Snapshot();
  Check(s.players[0].piles.draw == 6 && s.players[1].hand.size() == 7 &&
            s.players[1].piles.draw == 6,
        "事件选牌或蛇戒未带入混合双人开局");
  const auto& setup = run.StartedSetup();
  Check(setup && setup->enemyScaling == EnemyScalingProfile::Stage1 &&
            setup->encounter.size() == s.enemies.size(),
        "双人普通战未携带第一阶段配置");
  for (std::size_t i = 0; i < s.enemies.size(); ++i) {
    const auto* monster = MonsterForDefinition(setup->encounter[i]);
    Check(monster != nullptr, "双人开局怪物定义缺失");
    const auto scaled = [](int solo) { return (solo * 22 + 9) / 10; };
    const auto& unit = s.enemies[i].combatant;
    const int soloHp = monster->solo.maxHp;
    const bool rolled = monster->ability == MonsterMechanic::BatSwarm;
    Check(unit.hp == unit.maxHp &&
              unit.block == scaled(monster->opening.block) &&
              (unit.maxHp == scaled(soloHp) ||
               (rolled && (unit.maxHp == scaled(soloHp - 1) ||
                           unit.maxHp == scaled(soloHp - 2)))),
          "双人普通战未从单人值缩放首轮生命与格挡");
  }
}

/***************************************************************************
  函数名称：StartEventWithRetry
  功    能：开始事件带有重试。
  输入参数：run：所属的冒险会话；canceled：战斗场次参数；retry：重试；seed：用于复现随机序列的种子；
            specified：指定，默认为 std::nullopt。
  返 回 值：无。
  说    明：处理过程中调用 run.Resources、run.Rooms、start。
 ***************************************************************************/
void StartEventWithRetry(
    AdventureRun& run, BattleId canceled, BattleId retry, std::uint64_t seed,
    std::optional<EncounterGroup> specified = std::nullopt) {
  const auto before = run.Resources().Players().front();
  const auto node = *run.Rooms().Rooms().Current();
  const auto start = [&](BattleId id) {
    const auto result = run.StartBattle(id, seed);
    const auto& setup = run.StartedSetup();
    Check(result.update.frame && !result.error && !result.update.stopped &&
              setup && setup->battle == id && setup->seed == seed &&
              setup->players.size() == 1 &&
              run.Rooms().Current()->battle == id &&
              run.Rooms().Current()->phase == EventPhase::Battle,
          "事件开场、配置与当前场次不一致");
    const auto room = run.Rooms().Rooms().Visited(node).value();
    Check(room.outcome == (specified ? QuestionOutcome::SpecifiedBattle
                                     : QuestionOutcome::NormalBattle) &&
              room.encounter.has_value() != specified.has_value() &&
              run.Rooms().Rooms().NormalBattles() == (specified ? 0 : 1),
          "事件房间的组记录或普通保护次数错误");
    const auto group = specified ? *specified : *room.encounter;
    const auto profile = group.stage == 1   ? EnemyScalingProfile::Stage1
                         : group.stage == 2 ? EnemyScalingProfile::Stage2
                                            : EnemyScalingProfile::Stage3Mobs;
    const auto expected = ResolveEncounter(group, 1);
    const auto& s = result.update.frame->snapshot;
    Check(expected && !expected->empty() && setup->encounter == *expected &&
              s.stamp.battle == id && setup->enemyScaling == profile &&
              s.enemies.size() == expected->size(),
          "事件首帧未记录实际有序阵容或对应阶段配置");
    std::vector<int> openingHp;
    for (std::size_t i = 0; i < expected->size(); ++i) {
      const auto* enemy = BattleContent().findEnemy(expected->at(i));
      const auto& unit = s.enemies[i].combatant;
      Check(enemy && unit.hp == unit.maxHp &&
                (enemy->monster == MonsterMechanic::BatSwarm
                     ? unit.maxHp >= 13 && unit.maxHp <= 15
                 : enemy->monster == MonsterMechanic::InfectionMinion
                     ? unit.maxHp >= 21 && unit.maxHp <= 23
                     : unit.maxHp == enemy->maxHp),
            "事件开场配置与首帧敌人不符");
      openingHp.push_back(unit.maxHp);
    }
    const auto& seat = setup->players.front();
    Check(seat.player == a && seat.character == kIroncladCharacter &&
              seat.hp == before.hp && seat.maxHp == before.maxHp &&
              seat.relics.empty() && s.players.at(0).combatant.hp == seat.hp &&
              std::equal(seat.permanentDeck.begin(), seat.permanentDeck.end(),
                         before.deck.begin(), before.deck.end(),
                         [](const auto& x, const auto& y) {
                           return x.definition == y.definition &&
                                  x.upgraded == y.upgraded;
                         }),
          "事件开战未带入可信席位、生命和永久牌组");
    const auto entry = run.Checkpoint();
    Check(entry && entry->retrySeed == seed &&
              entry->usedBattles.count(canceled) &&
              entry->usedBattles.count(id) &&
              entry->rooms.Current()->phase == EventPhase::Chosen &&
              !run.Rooms().Receipt(node),
          "事件入场检查点丢失种子、场次或提前结算");
    return std::make_pair(setup->encounter, openingHp);
  };
  const auto original = start(canceled);
  Check(run.Cancel(canceled) && !run.StartedSetup() &&
            !run.Rooms().Current()->battle &&
            run.Rooms().Current()->phase == EventPhase::Chosen &&
            !run.StartBattle(canceled, seed).update.frame &&
            !run.StartBattle(retry, seed + 1).update.frame &&
            !run.StartedSetup() &&
            run.Resources().Players()[0].gold == before.gold &&
            run.Resources().Players()[0].hp == before.hp,
        "事件取消后残留配置、复用旧编号、更换种子或修改资源");
  Check(start(retry) == original, "事件重试改变了实际阵容或敌人首轮生命");
}

/***************************************************************************
  函数名称：CheckEventFight
  功    能：验证事件战斗的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、StarterDeck、EventSeed。
 ***************************************************************************/
void CheckEventFight() {
  const auto route =
      Route(1, {RoomType::Shop, RoomType::Event, RoomType::Monster});
  AncientResult initial{ancient::B04, StarterDeck(CardPool::Ironclad), 65, 80};
  AdventureRun run({{a, kIroncladCharacter, initial}}, route, EventSeed(route),
                   Except(EventId::T06));
  Check(run.Enter(0) && run.Enter(1) &&
            !run.StartBattle(first, 42).update.frame && !run.StartedSetup() &&
            !run.Rooms().Rooms().Visited(1)->encounter &&
            run.Rooms().Rooms().NormalBattles() == 0 && run.Vote(a, 0),
        "护送未选择时提前抽组或记录开场");
  StartEventWithRetry(run, first, next, 42);
  const auto end = Play(run);
  FirstPick rng;
  Check(end.outcome == BattleOutcome::Victory && run.Finish() && !run.Finish(),
        "护送战重复结算");
  const int before = run.Resources().Players()[0].gold;
  Check(before >= 114 && before <= 124 && !run.SettleEvent() &&
            run.OpenCards(next, a, rng) && run.ChooseCard(next, a, 0) &&
            !run.StartedSetup() && !run.Enter(2) && run.SettleEvent() &&
            !run.SettleEvent() &&
            run.Resources().Players()[0].gold == before + 20 &&
            run.Rooms().Receipt(1) &&
            run.Rooms().Receipt(1)->changes.at(0).goldDelta == 20,
        "护送正常战利品和额外奖励未分开结算");
  const auto expected = end.players[0].combatant.hp + 6;
  Check(run.Resources().Players()[0].hp == expected && run.Enter(2) &&
            run.StartBattle(BattleId{103}, 10).update.frame &&
            run.Snapshot().players[0].combatant.hp == expected &&
            run.Snapshot().players[0].piles.draw == 6,
        "战后治疗被奖励提交覆盖或未带入下一战");
}

/***************************************************************************
  函数名称：CheckRelicRooms
  功    能：验证遗物房间的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、StarterDeck、Check。
 ***************************************************************************/
void CheckRelicRooms() {
  const auto path =
      Route(1, {RoomType::Chest, RoomType::Shop, RoomType::Chest});
  AncientResult keys{ancient::C03, StarterDeck(CardPool::Ironclad), 80, 80};
  AncientResult box{ancient::C04, StarterDeck(CardPool::Silent), 70, 70};
  AdventureRun run({{a, kIroncladCharacter, keys}, {b, kSilentCharacter, box}},
                   path, 45);
  Check(!run.OpenRelics(a) && run.Enter(0) && !run.OpenRelics(PlayerId{3}),
        "未进房或旁观者获取了奖励");
  const auto left = run.OpenRelics(a).value();
  const auto right = run.OpenRelics(b).value();
  Check(left.slots.size() == 2 && left.slots[0].id != left.slots[1].id &&
            right.slots.size() == 1 && run.Enter(0) &&
            run.OpenRelics(a)->slots[1].id == left.slots[1].id &&
            run.Resources().Players()[1].gold == 134,
        "宝箱重开重抽、重复发钱或双人串位");
  Check(!run.ChooseRelic(a, 2, 0, 1) && !run.ChooseRelic(a, 1, 0, 2) &&
            run.ChooseRelic(a, 1, 0, 1) && !run.ChooseRelic(a, 1, 0, 0) &&
            run.OpenRelics(a)->closed &&
            run.Resources().Assets(a)->relics.count(left.slots[1].id) &&
            !run.Resources().Assets(a)->relics.count(left.slots[0].id) &&
            run.ChooseRelic(b, 1, 0, std::nullopt) &&
            !run.ChooseRelic(b, 1, 0, 0),
        "宝箱不得多拿或重复领取");
  Check(run.Enter(1) && !run.ChooseRelic(a, 1, 0, 0), "旧房间交易未拒绝");
  const auto shop = run.OpenRelics(a).value();
  for (const auto& slot : shop.slots) {
    Check(slot.id != left.slots[0].id && slot.id != left.slots[1].id,
          "放弃的宝箱物品返回商店");
  }
  Check(!run.ChooseRelic(b, 1, 1, 0) &&
            run.Resources().Players()[1].gold == 134 &&
            !run.OpenRelics(b)->slots[0].taken,
        "余额不足仍扣款或售罄");
  Check(run.Enter(2) && run.Resources().Players()[1].gold == 169,
        "第二个宝箱未独立触发");
  const auto nextOffer = run.OpenRelics(a).value();
  for (const auto& slot : nextOffer.slots) {
    for (const auto& old : shop.slots)
      Check(slot.id != old.id, "未购买的货架重新入池");
  }
}

/***************************************************************************
  函数名称：CheckShopPurchases
  功    能：验证商店购买的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StarterDeck、RareRelic、CardId。
 ***************************************************************************/
void CheckShopPurchases() {
  // 古钱币提供 300 金币；没有这个拾取效果就不够在同店购买两件商品。
  AncientResult start{ancient::A02, StarterDeck(CardPool::Ironclad), 38, 80};
  start.gainedRelic = start.shownRelic = RareRelic(19);
  const auto bellIndex = start.deck.size();
  start.deck.push_back({CardId(CardPool::Special, 7), false});
  const auto copyIndex = start.deck.size();
  start.deck.push_back({CardId(CardPool::Ironclad, 3), true});
  const auto path = Route(1, {RoomType::Shop, RoomType::Shop});
  std::set<RelicDefinitionId> tested;
  for (unsigned seed = 0; seed < 64 && tested.size() < 4; ++seed) {
    AdventureRun run({{a, kIroncladCharacter, start}}, path, seed);
    Check(run.Enter(0) && run.Resources().Players()[0].gold == 399,
          "开局拾取未生效");
    const auto shelf = run.OpenRelics(a).value();
    const auto& item = shelf.slots.at(2);
    if (!tested.insert(item.id).second) continue;
    Check(run.RemovalPrice(a) == 75, "购买会员卡前删牌价格应为原价");
    Check(item.price >= 158 && item.price <= 192 && !item.taken &&
              !run.ChooseRelic(a, 1, 0, 2, 20) &&
              run.Resources().Players()[0].gold == 399,
          "非法购买未原子拒绝");
    const bool mirror = item.id == ShopRelic(4);
    Check(!run.RemoveAtShop(a, 1, 0, bellIndex) &&
              (!mirror || !run.ChooseRelic(a, 1, 0, 2, bellIndex)),
          "商店不可删除或复制铃铛的诅咒");
    const auto target =
        mirror ? std::optional<std::size_t>{copyIndex} : std::nullopt;
    if (mirror) {
      Check(!run.ChooseRelic(a, 1, 0, 2) &&
                run.Resources().Players().front().gold == 399 &&
                run.Resources().Players().front().deck.size() ==
                    start.deck.size() &&
                !run.Resources().Assets(a)->relics.count(item.id) &&
                !run.OpenRelics(a)->slots[2].taken,
            "镜子未选复制目标时不得扣钱、发牌或售出");
    }
    Check(run.ChooseRelic(a, 1, 0, 2, target) &&
              !run.ChooseRelic(a, 1, 0, 2, target) &&
              run.Resources().Players()[0].gold == 399 - item.price &&
              run.OpenRelics(a)->slots[2].taken &&
              run.OpenRelics(a)->slots[0].price == shelf.slots[0].price,
          "购买应只扣款一次且不刷新原价");
    const auto& p = run.Resources().Players().front();
    if (mirror) {
      Check(p.deck.size() == start.deck.size() + 1 &&
                p.deck[copyIndex].definition ==
                    start.deck[copyIndex].definition &&
                p.deck[copyIndex].upgraded &&
                p.deck.back().definition == p.deck[copyIndex].definition &&
                p.deck.back().upgraded &&
                run.Resources().Assets(a)->relics.count(item.id),
            "镜子应按原牌组下标复制升级牌，且不替换原牌");
    } else if (item.id == ShopRelic(7)) {
      Check(p.hp == 87 && p.maxHp == 87, "华夫饼未先提高上限再回满");
    } else if (item.id == ShopRelic(1)) {
      Check(run.Resources().Assets(a)->drops.size() == 5,
            "大锅应锁定五瓶药水，且尚未直接覆盖库存");
    } else {
      Check(item.id == ShopRelic(9) && run.RemovalPrice(a) == 38 &&
                run.ChooseRelic(a, 1, 0, 0) &&
                p.gold == 399 - item.price - (shelf.slots[0].price + 1) / 2,
            "商会会员卡应立即对本店剩余商品生效");
    }
    Check(run.Enter(1) && run.OpenRelics(a)->slots[2].id != item.id,
          "下家商店重复专属货架");
  }
  Check(tested.size() == 4, "未覆盖所有已接入商店专属遗物");
}

/***************************************************************************
  函数名称：CheckEliteRelic
  功    能：验证精英遗物的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、CommonRelic、Route。
 ***************************************************************************/
void CheckEliteRelic() {
  // 奖励顺序测试仍走正式精英战；使用合法的攻击构筑验证胜利后的流程。
  AncientResult start{
      ancient::A02,
      std::vector<DeckEntry>(10, {CardId(CardPool::Ironclad, 113), true}), 80,
      80};
  start.gainedRelic = start.shownRelic = CommonRelic(1);
  AdventureRun run({{a, kIroncladCharacter, start}},
                   Route(1, {RoomType::Elite, RoomType::Shop}), 12);
  Check(run.Enter(0) && !run.OpenRelics(a) && !run.ChooseRelic(a, 1, 0, 0),
        "精英战开始前不能领取");
  const auto opening = run.StartBattle(first, 42);
  Check(opening.update.frame &&
            opening.update.frame->snapshot.players[0].combatant.block == 10 &&
            !run.OpenRelics(a),
        "A02 的锚没有通过战斗注册表生效");
  FirstPick rng;
  Check(Play(run).outcome == BattleOutcome::Victory, "正式精英战没有获胜");
  Check(run.Finish() && run.OpenRelics(a) && run.OpenCards(first, a, rng) &&
            run.ChooseCard(first, a, std::nullopt),
        "精英战奖励顺序错误");
  const auto offer = run.OpenRelics(a).value();
  Check(offer.slots.size() == 1 && offer.slots[0].id != CommonRelic(1) &&
            run.ChooseRelic(a, 1, 0, 0) && !run.ChooseRelic(a, 1, 0, 0) &&
            run.Resources().Assets(a)->relics.count(offer.slots.front().id) &&
            run.Enter(1),
        "精英奖励未正确发放");
}

/***************************************************************************
  函数名称：CheckArenaRelic
  功    能：验证竞技场遗物的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckArenaRelic() {
  const auto path =
      Route(1, {RoomType::Campfire, RoomType::Campfire, RoomType::Campfire,
                RoomType::Campfire, RoomType::Campfire, RoomType::Event});
  for (unsigned seed = 0; seed < 32; ++seed) {
    AdventureRun run({warrior}, path, seed, Except(EventId::T23));
    for (int i = 0; i < 5; ++i) {
      Check(run.Enter(i) && run.Camp(a, CampAction::Rest), "擂台前路线错误");
    }
    if (!run.Enter(5) || !run.Rooms().Current()) continue;
    Check(run.Vote(a, 0), "擂台首场无法选择");
    StartEventWithRetry(run, first, next, 7,
                        EncounterGroup{EncounterPool::Weak, 1, 1});
    FirstPick rng;
    const auto end = Play(run);
    Check(end.outcome == BattleOutcome::Victory && run.Finish() &&
              !run.StartedSetup() &&
              run.Rooms().Current()->phase == EventPhase::Rematch &&
              !run.OpenCards(next, a, rng) && !run.SettleEvent() &&
              !run.Rooms().Receipt(5) &&
              run.Resources().Players()[0].gold == 99 &&
              run.Resources().Players()[0].hp ==
                  std::min(80, end.players[0].combatant.hp + 6),
          "擂台首胜应只写回战后生命，等待加赛选择");
    Check(run.Vote(a, 1) && run.Rooms().Current()->rematch, "擂台无法选择加赛");
    StartEventWithRetry(run, BattleId{103}, BattleId{104}, 7,
                        EncounterGroup{EncounterPool::Strong, 1, 1});
    Check(Play(run).outcome == BattleOutcome::Victory && run.Finish() &&
              !run.StartedSetup() && !run.OpenCards(BattleId{104}, a, rng) &&
              run.Resources().Assets(a)->drops.empty() && run.SettleEvent() &&
              !run.SettleEvent() && !run.OpenRelics(a) &&
              run.Rooms().Receipt(5) &&
              run.Rooms().Receipt(5)->changes.at(0).request ==
                  EventRequest::UncommonRelic,
          "擂台加赛未正确兑现、误发普通战利品或能重复领奖");
    const auto& assets = *run.Resources().Assets(a);
    const auto& reward = assets.relicOffers.at({1, 5});
    const auto id = reward.slots.at(0).id;
    Check(reward.closed && assets.pending.empty() && assets.pool.Seen(id) &&
              assets.relics.count(id) &&
              FindRelicInfo(id)->rarity == Rarity::Uncommon &&
              run.Resources().Players()[0].gold == 99,
          "擂台应从本人罕见池实际发放一次，不再记录未兑现请求");
    return;
  }
  throw std::runtime_error("未命中地下擂台");
}

/***************************************************************************
  函数名称：CheckEventRelicFights
  功    能：验证事件遗物战斗的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、CardId、EventSeed。
 ***************************************************************************/
void CheckEventRelicFights() {
  constexpr EventId ids[]{EventId::Y02, EventId::Z02, EventId::D02};
  constexpr RelicDefinitionId relics[]{RelicDefinitionId{4002},
                                       RelicDefinitionId{4005},
                                       RelicDefinitionId{4008}};
  for (int stage = 1; stage <= 3; ++stage) {
    const auto route =
        Route(stage, {RoomType::Campfire, RoomType::Event, RoomType::Monster});
    AncientResult deck{
        ancient::C01,
        std::vector<DeckEntry>(12, {CardId(CardPool::Ironclad, 113), true}),
        200, 200};
    AdventureRun run({{a, kIroncladCharacter, deck}}, route, EventSeed(route),
                     Except(ids[stage - 1]));
    Check(run.Enter(0) && run.Camp(a, CampAction::Rest) && run.Enter(1) &&
              run.Vote(a, 0),
          "正式冒险应开放全部三场专属遗物战");
    StartEventWithRetry(run, first, next, 7,
                        EncounterGroup{EncounterPool::Weak, stage, 3});
    FirstPick rng;
    Check(Play(run).outcome == BattleOutcome::Victory && run.Finish() &&
              !run.OpenCards(next, a, rng) && run.SettleEvent() &&
              !run.SettleEvent() &&
              run.Resources().Assets(a)->relics.count(relics[stage - 1]),
          "指定战只可领取一次事件遗物，不发普通选牌");
    const auto save = run.Checkpoint();
    Check(save.has_value(), "领奖后必须可存档");
    auto restored = DecodeAdventure(EncodeAdventure(*save));
    Check(restored.has_value(), "应能恢复已经领取遗物的事件房间");
    AdventureRun loaded(std::move(*restored));
    Check(!loaded.SettleEvent() &&
              loaded.Resources().Assets(a)->relics.count(relics[stage - 1]) &&
              loaded.Enter(2) &&
              loaded.StartBattle(BattleId{333}, 9).update.frame &&
              std::count(loaded.StartedSetup()->players[0].relics.begin(),
                         loaded.StartedSetup()->players[0].relics.end(),
                         relics[stage - 1]) == 1,
          "重载不得重发，且下一战应装配已领事件遗物");
  }
}

/***************************************************************************
  函数名称：CheckDeferredHealing
  功    能：验证延迟治疗的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、EventSeed、Except。
 ***************************************************************************/
void CheckDeferredHealing() {
  const auto end = Route(1, {RoomType::Campfire, RoomType::Event});
  AdventureRun terminal({warrior}, end, EventSeed(end), Except(EventId::T12));
  Check(terminal.Enter(0) && terminal.Camp(a, CampAction::Rest) &&
            terminal.Enter(1) && !terminal.Vote(a, 1) && terminal.Vote(a, 0) &&
            terminal.SettleEvent(),
        "无后继战斗时寄存柜不应接受下战治疗");
  const auto path = Route(1, {RoomType::Chest, RoomType::Event,
                              RoomType::Monster, RoomType::Monster});
  AncientResult start{
      ancient::C01,
      std::vector<DeckEntry>(12, {CardId(CardPool::Ironclad, 113), true}), 80,
      200};
  AdventureRun run({{a, kIroncladCharacter, start}}, path, EventSeed(path),
                   Except(EventId::T12));
  Check(run.Enter(0) && run.ChooseRelic(a, 1, 0, std::nullopt) &&
            run.Enter(1) && run.Vote(a, 1) && run.SettleEvent() &&
            run.Enter(2) && run.StartBattle(first, 7).update.frame &&
            run.Cancel(first) &&
            run.Resources().Assets(a)->pending.size() == 1 &&
            run.StartBattle(next, 7).update.frame,
        "寄存柜应支持取消后按原收益重试");
  const auto outcome = Play(run);
  const auto settled = run.Finish();
  Check(outcome.outcome == BattleOutcome::Victory && settled &&
            run.Resources().Assets(a)->pending.empty(),
        "寄存柜只在真实终局消费收益");
  const auto burning = settled->burningBloodHealing.find(a);
  Check(run.Resources().Players()[0].hp ==
                outcome.players[0].combatant.hp + 16 +
                    (burning == settled->burningBloodHealing.end()
                         ? 0
                         : burning->second) &&
            !run.Finish(),
        "寄存柜通过正式结算治疗16生命且不得重复");
}

/***************************************************************************
  函数名称：CheckCurseEvent
  功    能：验证诅咒事件的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckCurseEvent() {
  const auto curse = CardId(CardPool::Special, 8);
  const auto bellCurse = CardId(CardPool::Special, 7);
  const auto key = GeneralBossRelicId(3);
  const auto second = Route(2, {RoomType::Chest, RoomType::Event});
  AncientResult start{
      ancient::C01,
      std::vector<DeckEntry>(12, {CardId(CardPool::Ironclad, 113), true}), 200,
      200};
  const auto bellIndex = start.deck.size();
  start.deck.push_back({bellCurse, false});
  Check(BattleContent().findRelic(key) != nullptr, "诅咒钥匙缺少正式战斗定义");
  for (std::uint64_t seed = 0; seed < 512; ++seed) {
    StageEncounters revealed(second, seed);
    if (!revealed.Enter(0) || revealed.Enter(1)->type != RoomType::Event)
      continue;
    AdventureRun run({{a, kIroncladCharacter, start}},
                     Route(1, {RoomType::Boss}), seed, Except(EventId::T18));
    Check(run.Enter(0) && run.StartBattle(first, 42).update.frame &&
              Play(run).outcome == BattleOutcome::Victory && run.Finish(),
          "诅咒钥匙测试首领战失败");
    FirstPick rng;
    Check(
        run.OpenCards(first, a, rng) && run.ChooseCard(first, a, std::nullopt),
        "首领奖励无法跳过");
    const auto offer = run.OpenBossRelics(a);
    Check(offer.has_value(), "应能展示首领遗物");
    if (std::find(offer->relics.begin(), offer->relics.end(), key) ==
        offer->relics.end())
      continue;
    Check(run.ChooseBossRelic(a, StageBoss::Taotie, key) &&
              run.AdvanceStage(second) && run.Enter(0),
          "应能带着诅咒钥匙进入下一图宝箱");
    const auto countCurse = [](const AdventureRun& run) {
      const auto& deck = run.Resources().Players().front().deck;
      return std::count_if(deck.begin(), deck.end(), [](const auto& c) {
        return c.definition == CardId(CardPool::Special, 8);
      });
    };
    const auto chest = run.OpenRelics(a);
    Check(chest && !countCurse(run) && run.ChooseRelic(a, 2, 0, 0) &&
              countCurse(run) == 1 && !run.ChooseRelic(a, 2, 0, 0) &&
              run.Enter(0) && countCurse(run) == 1,
          "诅咒钥匙应只在成功开启一个宝箱时给予一次诅咒");
    Check(run.Enter(1) && run.Rooms().Current() &&
              run.Rooms().Current()->id == EventId::T18 && run.Vote(a, 0),
          "拥有可删诅咒时消字墨应进入正式候选");
    const auto& deck = run.Resources().Players().front().deck;
    const auto it =
        std::find_if(deck.begin(), deck.end(),
                     [curse](const auto& c) { return c.definition == curse; });
    Check(it != deck.end() && !run.SettleEvent({{a, {bellIndex}}}) &&
              run.SettleEvent(
                  {{a, {static_cast<std::size_t>(it - deck.begin())}}}) &&
              !run.SettleEvent() &&
              run.Resources().Players()[0].deck[bellIndex].definition ==
                  bellCurse &&
              countCurse(run) == 0,
          "消字墨应删除实得的残留诅咒，但拒绝铃铛诅咒且不重复结算");
    return;
  }
  throw std::runtime_error("未找到可领取诅咒钥匙的固定种子");
}

/***************************************************************************
  函数名称：CheckCallingBell
  功    能：验证呼唤铃铛的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckCallingBell() {
  constexpr auto bell = GeneralBossRelicId(11);
  constexpr auto curse = CardId(CardPool::Special, 7);
  constexpr auto lingering = CardId(CardPool::Special, 8);
  AncientResult start{ancient::A02, StarterDeck(CardPool::Ironclad), 80, 80};
  start.shownRelic = CommonRelic(28);
  start.gainedRelic = CommonRelic(28);
  const auto bossRoom = Route(1, {RoomType::Boss});
  for (std::uint64_t seed = 0; seed < 128; ++seed) {
    AdventureRun run({{a, kIroncladCharacter, start}, hunter}, bossRoom, seed);
    Check(run.Enter(0) && run.StartBattle(first, 42).update.frame &&
              run.DebugWin(first).frame && run.Finish(),
          "召唤铃铛测试首领战未结算");
    FirstPick rng;
    for (const auto player : {a, b}) {
      Check(run.OpenCards(first, player, rng) &&
                run.ChooseCard(first, player, std::nullopt),
            "应能跳过首领选牌");
    }
    const auto unopened = run.Checkpoint().value();
    const auto offer = run.OpenBossRelics(a);
    Check(offer.has_value(), "必须有首领遗物三栏");
    if (offer->relics[0] != bell) continue;
    const auto before = run.Checkpoint().value();
    const auto& p = before.resources.Players()[0];
    const auto& assets = *before.resources.Assets(a);
    const auto& peer = *before.resources.Assets(b);
    Check(run.OpenBossRelics(a)->relics == offer->relics &&
              !assets.relics.count(bell) &&
              p.deck.size() == start.deck.size() &&
              !run.ChooseBossRelic(a, StageBoss::Taotie, bell, {0}),
          "展示和非法选择不应授予铃铛、诅咒或额外遗物");

    // 只编辑测试用的检查点副本，构造已见池耗尽等无法稳定跑出的边界。
    const auto emptyTier = [](AdventureCheckpoint& cp, Rarity rarity) {
      auto& owned = *const_cast<SeatAssets*>(cp.resources.Assets(a));
      for (const auto& relic : RelicCatalog()) {
        if (relic.source == RelicSource::Regular && relic.rarity == rarity)
          owned.pool.MarkShown(relic.id);
      }
    };
    for (const auto rarity : {Rarity::Common, Rarity::Uncommon, Rarity::Rare}) {
      auto exhausted = unopened;
      emptyTier(exhausted, rarity);
      AdventureRun noOffer(std::move(exhausted));
      Check(noOffer.OpenBossRelics(a).value().relics[0] != bell,
            "任一固定品质无合法候选时不得展示铃铛");
    }
    auto emptyRare = before;
    emptyTier(emptyRare, Rarity::Rare);
    const auto discardCheckpoint = EncodeAdventure(emptyRare);
    AdventureRun fail(std::move(emptyRare));
    Check(!fail.ChooseBossRelic(a, StageBoss::Taotie, bell) &&
              EncodeAdventure(fail.Checkpoint().value()) == discardCheckpoint,
          "稀有池在提交时不足，应回滚诅咒和前两档拾取、不消耗首领选择");
    auto fixed = before;
    auto& fixedAssets = *const_cast<SeatAssets*>(fixed.resources.Assets(a));
    for (const auto& relic : RelicCatalog()) {
      if (relic.source == RelicSource::Regular && relic.id != CommonRelic(29) &&
          relic.id != UncommonRelic(14) && relic.id != UncommonRelic(26) &&
          relic.id != RareRelic(19))
        fixedAssets.pool.MarkShown(relic.id);
    }
    for (const bool goldRestricted : {true, false}) {
      auto restricted = fixed;
      auto& seat = const_cast<EventPlayer&>(restricted.resources.Players()[0]);
      if (goldRestricted)
        seat.canGainGold = false;
      else
        seat.canGainPotion = false;
      AdventureRun noGrant(std::move(restricted));
      Check(!noGrant.ChooseBossRelic(a, StageBoss::Taotie, bell),
            "仍须遵守正常金币和药水遗物限制");
    }
    AdventureRun ordered(std::move(fixed));
    Check(ordered.ChooseBossRelic(a, StageBoss::Taotie, bell) &&
              ordered.Resources().Players()[0].gold == p.gold + 300 &&
              ordered.Resources().Assets(a)->relics.count(CommonRelic(29)),
          "先入组的诅咒不应触发同批稍后拿到的陶瓷鱼，古钱币仍应兑现拾取金币");
    auto mutual = before;
    auto& almostFull = const_cast<EventPlayer&>(mutual.resources.Players()[0]);
    almostFull.deck.resize(4095, {CardId(CardPool::Ironclad, 1), false});
    auto& mutualAssets = *const_cast<SeatAssets*>(mutual.resources.Assets(a));
    for (const auto& relic : RelicCatalog()) {
      if (relic.source == RelicSource::Regular && relic.id != CommonRelic(2) &&
          relic.id != CommonRelic(29) && relic.id != UncommonRelic(26) &&
          relic.id != RareRelic(19))
        mutualAssets.pool.MarkShown(relic.id);
    }
    AdventureRun paired(std::move(mutual));
    Check(paired.ChooseBossRelic(a, StageBoss::Taotie, bell) &&
              paired.Resources().Players()[0].deck.size() == 4096 &&
              !paired.Resources().Players()[0].canAddCard &&
              paired.Resources().Assets(a)->relics.count(CommonRelic(2)) &&
              paired.Resources().Assets(a)->relics.count(UncommonRelic(26)) &&
              !paired.Resources().Assets(a)->relics.count(CommonRelic(29)),
          "罕见仅剩招财异鱼时，应选择不与之冲突的普通遗物");
    auto blocked = unopened;
    auto& full = const_cast<EventPlayer&>(blocked.resources.Players()[0]);
    full.deck.resize(4096, {CardId(CardPool::Ironclad, 1), false});
    full.canAddCard = false;
    AdventureRun noRoom(std::move(blocked));
    Check(noRoom.OpenBossRelics(a).value().relics[0] != bell,
          "永久牌组满栏时不得展示铃铛");

    auto restored = DecodeAdventure(EncodeAdventure(before));
    Check(restored.has_value(), "可领取铃铛的快照应能重载");
    AdventureRun replay(std::move(*restored));
    Check(run.ChooseBossRelic(a, StageBoss::Taotie, bell) &&
              replay.ChooseBossRelic(a, StageBoss::Taotie, bell) &&
              !run.ChooseBossRelic(a, StageBoss::Taotie, bell),
          "铃铛只能领取一次");
    const auto& after = run.Resources().Players()[0];
    const auto& gained = *run.Resources().Assets(a);
    Check(after.deck.size() == p.deck.size() + 1 &&
              after.deck.back().definition == curse &&
              !after.deck.back().upgraded &&
              gained.placeholders == assets.placeholders &&
              gained.acquisitionOrder.size() ==
                  assets.acquisitionOrder.size() + 4 &&
              gained.acquisitionOrder[assets.acquisitionOrder.size()] == bell &&
              run.Resources().Assets(b)->acquisitionOrder ==
                  peer.acquisitionOrder &&
              run.Resources().Players()[1].deck.size() ==
                  before.resources.Players()[1].deck.size(),
          "被选席才应收到铃铛、诅咒和三件非占位遗物");
    auto legal = assets.pool;
    auto held = assets.relics;
    held.insert(bell);
    std::size_t index = assets.acquisitionOrder.size() + 1;
    for (const auto rarity : {Rarity::Common, Rarity::Uncommon, Rarity::Rare}) {
      const auto id = gained.acquisitionOrder[index++];
      const auto candidates = legal.Candidates({p.character, after.deck, held},
                                               RelicSource::Regular);
      Check(gained.pool.Seen(id) && gained.relics.count(id) &&
                std::any_of(candidates.begin(), candidates.end(),
                            [id, rarity](const auto& r) {
                              return r.id == id && r.rarity == rarity;
                            }),
            "各档应独立取本人已实现、合法、未见未持有的常规遗物");
      legal.MarkShown(id);
      held.insert(id);
    }
    Check(EncodeAdventure(run.Checkpoint().value()) ==
              EncodeAdventure(replay.Checkpoint().value()),
          "重载待领铃铛必须按同一席位、房间、品质重现实际发放");
    Check(!EligibleEvent(EventId::T18, 2, 5, {after}) &&
              !CanRemoveEventCard({curse}) && CanRemoveEventCard({lingering}),
          "消字墨不得把铃铛诅咒当成可删除目标");
    return;
  }
  throw std::runtime_error("未找到可领取召唤铃铛的种子");
}

/***************************************************************************
  函数名称：CheckPersonalTrades
  功    能：验证个人交易的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、StarterDeck、EventSeed。
 ***************************************************************************/
void CheckPersonalTrades() {
  const auto route =
      Route(1, {RoomType::Campfire, RoomType::Event, RoomType::Shop});
  AncientResult cash{ancient::C01, StarterDeck(CardPool::Ironclad), 80, 80};
  cash.goldBonus = 150;
  AdventureRun run({{a, kIroncladCharacter, cash}, hunter}, route,
                   EventSeed(route), Except(EventId::T24));
  Check(run.Enter(0) && run.Camp(a, CampAction::Rest) &&
            run.Camp(b, CampAction::Rest) && run.Enter(1) &&
            run.Rooms().Current() && run.Rooms().Current()->id == EventId::T24,
        "未进入双人遗物摊");
  const auto& players = run.Resources().Players();
  Check(run.Vote(a, 1) && !run.Vote(b, 1) && !run.SettleEvent() &&
            !run.Enter(2) && players[0].gold == 249 && players[1].gold == 99,
        "余额不足或队友未选时提前交易");
  Check(run.Vote(b, 0) && run.SettleEvent() && !run.SettleEvent(),
        "双人不同选择未结算或重复扣款");
  Check(players[0].gold == 139 && players[1].gold == 34 && !run.OpenRelics(a) &&
            run.Rooms().Rooms().QuestionBattleChance() == 30,
        "私人价格、抽池或问号概率错误");
  for (auto seat : {a, b}) {
    const auto& assets = *run.Resources().Assets(seat);
    const auto& offer = assets.relicOffers.at({1, 1});
    const auto& item = offer.slots.front();
    Check(offer.closed && offer.slots.size() == 1 && item.taken &&
              !item.price &&
              FindRelicInfo(item.id)->rarity ==
                  (seat == a ? Rarity::Uncommon : Rarity::Common) &&
              assets.relics.count(item.id) && assets.pool.Seen(item.id) &&
              !assets.spentInShop && assets.pending.empty(),
          "个人交易遗物未实际发放或被算作商店消费");
  }
  Check(run.Enter(2) && run.RemovalPrice(a) == 75,
        "交易后不能推进或改变了商店删牌价");

  AncientResult anchor{ancient::A02, StarterDeck(CardPool::Ironclad), 80, 80};
  anchor.shownRelic = anchor.gainedRelic = CommonRelic(1);
  const auto path =
      Route(1, {RoomType::Shop, RoomType::Event, RoomType::Monster});
  AdventureRun swap({{a, kIroncladCharacter, anchor}, hunter}, path,
                    EventSeed(path), Except(EventId::T27));
  Check(swap.Enter(0) && swap.Enter(1) && !swap.Vote(b, 0) && swap.Vote(b, 1) &&
            swap.Vote(a, 0) && swap.SettleEvent({}, {{a, CommonRelic(1)}}) &&
            swap.Enter(2),
        "队友离开不应阻止本人换物");
  const auto start = swap.StartBattle(first, 42);
  Check(start.update.frame &&
            start.update.frame->snapshot.players[0].combatant.block == 0 &&
            !swap.Resources().Assets(a)->relics.count(CommonRelic(1)),
        "交出的锚不应继续提供首回合格挡");
}

/***************************************************************************
  函数名称：CheckShopRemovalAndSavings
  功    能：验证商店移除与节省的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、StarterDeck、CommonRelic。
 ***************************************************************************/
void CheckShopRemovalAndSavings() {
  const auto route = Route(1, {RoomType::Shop, RoomType::Shop, RoomType::Shop});
  AncientResult discount{ancient::C05, StarterDeck(CardPool::Ironclad), 80, 80};
  AncientResult piggy{ancient::A02, StarterDeck(CardPool::Silent), 70, 70};
  piggy.shownRelic = piggy.gainedRelic = CommonRelic(36);
  AdventureRun run(
      {{a, kIroncladCharacter, discount}, {b, kSilentCharacter, piggy}}, route,
      2);
  Check(!run.RemovalPrice(a) && run.Enter(0) && run.Enter(0) &&
            run.RemovalPrice(a) == 25 && run.RemovalPrice(b) == 75 &&
            run.Resources().Players()[1].gold == 111,
        "开局价格或进层重复");
  Check(!run.RemoveAtShop(a, 1, 0, 50) && !run.RemoveAtShop(a, 1, 1, 0) &&
            run.RemoveAtShop(a, 1, 0, 0) && !run.RemovalPrice(a) &&
            !run.RemoveAtShop(a, 1, 0, 1) &&
            run.Resources().Players()[0].gold == 74 &&
            run.Resources().Players()[0].deck.size() == 9,
        "越界或重复删牌未拒绝");
  Check(run.Enter(1) && run.RemovalPrice(a) == 50 &&
            run.Resources().Players()[1].gold == 123 &&
            run.RemoveAtShop(b, 1, 1, 0) && run.Enter(2) &&
            run.Resources().Players()[1].gold == 48 &&
            run.RemovalPrice(b) == 100 && !run.RemoveAtShop(b, 1, 2, 0),
        "首次消费未停止储蓄或跨店计价串位");
}

/***************************************************************************
  函数名称：CheckCardAcquisition
  功    能：验证牌获取的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、CommonRelic、UncommonRelic。
 ***************************************************************************/
void CheckCardAcquisition() {
  FirstPick random;
  const auto route = Route(1, {RoomType::Monster, RoomType::Monster});
  for (auto relic : {CommonRelic(29), UncommonRelic(26), UncommonRelic(8),
                     UncommonRelic(12)}) {
    AncientResult start{ancient::A02, StarterDeck(CardPool::Ironclad), 80, 80};
    start.gainedRelic = start.shownRelic = relic;
    AdventureRun run({{a, kIroncladCharacter, start}}, route, 42);
    Check(run.Enter(0) && run.StartBattle(first, 42).update.frame &&
              Play(run).outcome == BattleOutcome::Victory && run.Finish(),
          "普通战未获胜");
    const auto offer = run.OpenCards(first, a, random).value();
    const int before = run.Resources().Players()[0].gold;
    Check(offer.choices.size() == (relic == UncommonRelic(12) ? 4u : 3u) &&
              !offer.choices.front().upgraded && before >= 114 &&
              before <= 124 && run.ChooseCard(first, a, 0) &&
              !run.ChooseCard(first, a, 0),
          "奖励预览或重复领取错误");
    const auto& player = run.Resources().Players()[0];
    const int bonus = relic == CommonRelic(29)     ? 9
                      : relic == UncommonRelic(26) ? 15
                                                   : 0;
    Check(player.gold == before + bonus &&
              player.deck.back().upgraded == (relic == UncommonRelic(8)) &&
              player.deck.size() == 11 && !player.deck.front().upgraded,
          "入组触发不应修改已有卡牌或重复发钱");
  }
  AncientResult notes{ancient::C06, StarterDeck(CardPool::Ironclad), 80, 80};
  AdventureRun run({{a, kIroncladCharacter, notes}}, route, 42);
  for (auto id : {first, next}) {
    Check(run.Enter(id == first ? 0 : 1) &&
              run.StartBattle(id, 42).update.frame &&
              Play(run).outcome == BattleOutcome::Victory && run.Finish(),
          "批注本两战联调失败");
    const auto cards = run.OpenCards(id, a, random).value();
    for (const auto& card : cards.choices)
      Check(card.upgraded == (id == next), "批注本升级时机不符");
    Check(run.ChooseCard(
              id, a,
              id == first ? std::nullopt : std::optional<std::size_t>{0}) &&
              run.Resources().Assets(a)->upgradeNextReward == (id == first),
          "批注本标记未跨战保留或领取后未清除");
  }
}

/***************************************************************************
  函数名称：CheckMerchant
  功    能：验证商人的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、EventSeed、Except。
 ***************************************************************************/
void CheckMerchant() {
  const auto path =
      Route(1, {RoomType::Shop, RoomType::Event, RoomType::Campfire,
                RoomType::Campfire, RoomType::Campfire, RoomType::Monster});
  for (unsigned option : {0u, 1u}) {
    AdventureRun run({warrior}, path, EventSeed(path), Except(EventId::T21));
    Check(run.Enter(0) && run.Enter(1) && run.Vote(a, option) &&
              run.SettleEvent() && !run.SettleEvent(),
          "卡牌商人没有正确完成一次交易");
    const auto base = option == 0 ? 11 : 21;
    for (int tier = 0; tier < 3; ++tier) {
      const auto& p = run.Resources().Players()[0];
      Check(
          p.gold == (option == 0 ? 49 : 74) && p.deck.size() == 11 &&
              !p.deck.back().upgraded &&
              p.deck.back().definition == CardId(CardPool::Event, base + tier),
          "交易价格或阶段保存错误");
      Check(run.Enter(2 + tier) &&
                run.Camp(a, CampAction::Upgrade, 10) == (tier != 2),
            "商人卡火堆升级次数错误");
    }
    Check(run.Camp(a, CampAction::Rest) && run.Enter(5) &&
              run.StartBattle(first, 123).update.frame,
          "三阶卡不能进入真实战斗");
  }
}

/***************************************************************************
  函数名称：CheckPotionSupply
  功    能：验证药水补给的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Route、run.Resources。
 ***************************************************************************/
void CheckPotionSupply() {
  AncientResult kit{
      ancient::C08,
      std::vector<DeckEntry>(10, {CardId(CardPool::Ironclad, 113), true}), 80,
      80};
  kit.extraPotionSlots = 1;
  AdventureRun run({{a, kIroncladCharacter, kit}}, Route(1, {RoomType::Boss}),
                   4);
  const auto* assets = run.Resources().Assets(a);
  Check(assets && assets->potions.capacity() == 4 &&
            assets->mapPotions.size() == 1 &&
            !run.OfferPotion(a, PotionId::PoisonPotion) &&
            run.OfferPotion(a, PotionId::BloodPotion) &&
            run.ResolvePotion(a, true) && !run.ResolvePotion(a, true) &&
            run.Enter(0) && run.Enter(0) &&
            run.Resources().Assets(a)->mapPotions.empty(),
        "首图补给、重载或领取校验错误");
  Check(run.StartBattle(first, 42).update.frame &&
            !run.OfferPotion(a, PotionId::BloodPotion) &&
            Play(run).outcome == BattleOutcome::Victory && run.Finish(),
        "携带药水战斗失败");
  FirstPick random;
  Check(run.OpenCards(first, a, random) &&
            run.ChooseCard(first, a, std::nullopt) &&
            run.ChooseBossRelic(a, StageBoss::Taotie,
                                run.OpenBossRelics(a).value().relics[2]) &&
            run.AdvanceStage(Route(2, {RoomType::Monster})) &&
            run.Resources().Assets(a)->potions.held().size() == 1 &&
            run.Resources().Assets(a)->mapPotions.size() == 1 &&
            run.OfferPotion(a, PotionId::BloodPotion) &&
            run.ResolvePotion(a, false) &&
            !run.OfferPotion(a, PotionId::BloodPotion),
        "跨图库存与新补给未分开");
}

/***************************************************************************
  函数名称：CheckPotionPermanentSettlement
  功    能：验证药水永久结算的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Route、Check。
 ***************************************************************************/
void CheckPotionPermanentSettlement() {
  AncientResult start{
      ancient::C01,
      std::vector<DeckEntry>(10, {CardId(CardPool::Ironclad, 113), true}), 60,
      80};
  start.potionRequest = Rarity::Rare;
  AdventureRun run({{a, kIroncladCharacter, start}},
                   Route(1, {RoomType::Monster}), 7);
  const auto juice = static_cast<PotionDefinitionId>(PotionId::FruitJuice);
  Check(run.OfferPotion(a, PotionId::FruitJuice) &&
            run.ResolvePotion(a, true) && run.Enter(0) &&
            run.StartBattle(first, 13).update.frame,
        "可玩果汁应可进入正式库存和战斗");
  const auto drink = [&](BattleId id) {
    const CommandEnvelope command{run.Snapshot().stamp, a, CommandId{1}, 1,
                                  UsePotionCommand{juice, {}, 0}};
    const auto update = run.Submit(a, command);
    const auto rerun = run.Submit(a, command);
    Check(update.frame && update.frame->snapshot.stamp.battle == id &&
              update.results.front().state == CommandState::Resolved &&
              !rerun.frame &&
              rerun.results.front().state == CommandState::Resolved &&
              run.Snapshot().players[0].potions.empty() &&
              run.Snapshot().players[0].combatant.maxHp == 85 &&
              run.Resources().Players()[0].maxHp == 80 &&
              run.Resources().Assets(a)->potions.held().size() == 1,
          "果汁要在战斗中加上限并消费权威槽位，重传不重复，局外尚未写回");
  };
  drink(first);
  Check(run.Cancel(first) && run.StartBattle(next, 13).update.frame,
        "取消后用新场次重试");
  drink(next);
  Check(Play(run, true, 1).outcome == BattleOutcome::Victory && run.Finish() &&
            !run.Finish() && run.Resources().Players()[0].maxHp == 85 &&
            run.Resources().Assets(a)->potions.held().empty(),
        "实际终局应只提交一次果汁成长和消费");
}

/***************************************************************************
  函数名称：CheckSameOpeningHand
  功    能：验证相同开场手牌的行为。
  输入参数：previous：上一；retried：战斗快照参数。
  返 回 值：无。
  说    明：处理过程中调用 Check。
 ***************************************************************************/
void CheckSameOpeningHand(const BattleSnapshot& previous,
                          const BattleSnapshot& retried) {
  const auto& before = previous.players[0].hand;
  const auto& after = retried.players[0].hand;
  Check(after.size() == before.size() &&
            std::equal(after.begin(), after.end(), before.begin(),
                       [](const auto& a, const auto& b) {
                         return a.definition == b.definition &&
                                a.upgraded == b.upgraded;
                       }),
        "固定种子重试改变了首手");
}

/***************************************************************************
  函数名称：CheckMonsterTestMode
  功    能：验证怪物测试模式的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Check、MonsterEncounters、Route。
 ***************************************************************************/
void CheckMonsterTestMode() {
  Check(MonsterEncounters().size() == 33, "普通与精英遭遇目录数量错误");
  for (const auto& entry : MonsterEncounters()) {
    const auto& key = entry.key;
    const auto type =
        key.pool == EncounterPool::Elite ? RoomType::Elite : RoomType::Monster;
    const auto route = Route(key.stage, {type});
    const auto lineup = ResolveEncounter(key, 1);
    auto start = [&](AdventureRun& run, std::uint64_t seed) {
      const auto room = run.Enter(0);
      Check(room && room->type == type && room->encounter &&
                FindMonsterEncounter(*room->encounter) == &entry &&
                run.Rooms().Rooms().NormalBattles() == 0,
            "指定遭遇未记录在房间内，或消耗了随机遭遇池");
      Check(lineup && run.StartBattle(first, seed).update.frame &&
                run.StartedSetup() &&
                run.StartedSetup()->encounter == *lineup && !run.Checkpoint(),
            "试炼没有启动指定的正式阵容");
    };
    AdventureRun test({warrior}, route, 0, {}, {}, AdventureMode::BattleTest,
                      key);
    start(test, 0);
    const auto previous = test.Snapshot();
    Check(test.Cancel(first) && !test.Checkpoint(), "退出试炼不应产生检查点");
    AdventureRun retry({warrior}, route, 0, {}, {}, AdventureMode::BattleTest,
                       key);
    start(retry, 0);
    CheckSameOpeningHand(previous, retry.Snapshot());
    constexpr auto otherSeed = std::numeric_limits<std::uint64_t>::max();
    AdventureRun varied({warrior}, route, otherSeed, {}, {},
                        AdventureMode::BattleTest, key);
    start(varied, otherSeed);
  }

  const EncounterGroup valid{EncounterPool::Weak, 1, 1};
  auto rejected = [&](StageMap map, std::optional<EncounterGroup> group) {
    AdventureRun invalid({warrior}, std::move(map), 0, {}, {},
                         AdventureMode::BattleTest, group);
    Check(!invalid.Enter(0) && !invalid.Rooms().Rooms().Current() &&
              !invalid.StartBattle(first, 0).update.frame,
          "非法试炼选择不应进入房间或回退到随机遭遇");
  };
  rejected(Route(1, {RoomType::Monster}), std::nullopt);
  rejected(Route(1, {RoomType::Monster}),
           EncounterGroup{EncounterPool::Weak, 1, 99});
  rejected(Route(2, {RoomType::Monster}), valid);
  rejected(Route(1, {RoomType::Elite}), valid);
  rejected(Route(1, {RoomType::Monster, RoomType::Monster}), valid);
  rejected(Route(1, {RoomType::Event}), std::nullopt);
  bool campaignRejected = false;
  try {
    AdventureRun campaign({warrior}, Route(1, {RoomType::Monster}), 0, {}, {},
                          AdventureMode::Campaign, valid);
  } catch (const std::invalid_argument&) {
    campaignRejected = true;
  }
  Check(campaignRejected, "正式冒险不得传入预定试炼遭遇");

  AncientResult build{
      ancient::C01,
      std::vector<DeckEntry>(10, {CardId(CardPool::Ironclad, 113), true}), 80,
      80};
  AdventureRun win({{a, kIroncladCharacter, build}},
                   Route(1, {RoomType::Monster}), 0, {}, {},
                   AdventureMode::BattleTest, valid);
  FirstPick random;
  Check(win.Enter(0) && win.StartBattle(first, 0).update.frame &&
            Play(win).outcome == BattleOutcome::Victory && !win.Finish() &&
            !win.Checkpoint() && !win.OpenCards(first, a, random) &&
            win.Resources().Players()[0].gold == 99,
        "试炼胜利不得结算正式战利品、奖励卡或存档");
}

/***************************************************************************
  函数名称：CheckBossTestMode
  功    能：验证首领测试模式的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StageBosses、Route、Check。
 ***************************************************************************/
void CheckBossTestMode() {
  for (const auto& boss : StageBosses()) {
    auto route = Route(boss.stage, {RoomType::Boss});
    route.boss = boss.boss;
    AdventureRun test({warrior}, route, 0, {}, {}, AdventureMode::BattleTest);
    Check(!test.Checkpoint() && test.Enter(0) &&
              test.StartBattle(first, 0).update.frame && test.StartedSetup() &&
              test.StartedSetup()->encounter == BossLineup(boss.boss, 1) &&
              !test.Checkpoint(),
          "试炼应使用正式首领阵容、绕过奖励历史，且不能生成正式检查点");
    const auto previous = test.Snapshot();
    Check(test.Cancel(first) && !test.StartBattle(first, 0).update.frame &&
              test.StartBattle(next, 0).update.frame,
          "试炼应允许用同一种子和新场次重试");
    CheckSameOpeningHand(previous, test.Snapshot());
  }
  AdventureRun test({warrior}, Route(4, {RoomType::Dragon}), 0, {}, {},
                    AdventureMode::BattleTest);
  Check(test.Enter(0) && test.StartBattle(first, 0).update.frame &&
            test.StartedSetup() &&
            test.StartedSetup()->encounter ==
                EnemyLineup{DragonDefinition(1)->id} &&
            Play(test, false).outcome == BattleOutcome::Defeat &&
            !test.Finish() && !test.Checkpoint() &&
            test.Resources().Players()[0].hp == 80 &&
            test.Resources().Players()[0].gold == 99,
        "试炼终局不应写回生命或正式奖励");
}

/***************************************************************************
  函数名称：CheckLoss
  功    能：验证损失的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Route、Check、run.Enter。
 ***************************************************************************/
void CheckLoss() {
  AdventureRun run({warrior}, Route(1, {RoomType::Boss}), 42);
  Check(run.Enter(0) && run.StartBattle(first, 42).update.frame &&
            Play(run, false).outcome == BattleOutcome::Defeat,
        "预期不行动战败");
  const auto lost = run.Finish();
  Check(lost && lost->outcome == BattleOutcome::Defeat &&
            run.Resources().Players()[0].gold == 99 &&
            run.Resources().Players()[0].hp == 0 &&
            !run.StartBattle(next, 42).update.frame && !run.Finish(),
        "战败后不应回满、发奖或重开");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行冒险会话相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckStage();
    CheckResourcesAndReentry();
    CheckEventChoices();
    CheckEventFight();
    CheckRelicRooms();
    CheckShopPurchases();
    CheckEliteRelic();
    CheckArenaRelic();
    CheckEventRelicFights();
    CheckCurseEvent();
    CheckCallingBell();
    CheckDeferredHealing();
    CheckPersonalTrades();
    CheckShopRemovalAndSavings();
    CheckCardAcquisition();
    CheckMerchant();
    CheckPotionSupply();
    CheckPotionPermanentSettlement();
    CheckMonsterTestMode();
    CheckBossTestMode();
    CheckLoss();
    std::cout
        << "[PASS] P5B 连续入场、跨图回满、事件奖励、混合双人及取消重试\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
