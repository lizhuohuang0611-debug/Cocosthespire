/***************************************************************************
  文件名称：RoninCardRuntimeTests.cpp
  功    能：验证浪人牌运行时相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 CardFight、ActionExecutor、DamageAction 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include "CardFight.h"

#include <chrono>
#include <thread>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Actions/DamageAction.h"
#include "Battle/Systems/RoninCardRuntime.h"
#include "Battle/Systems/StatusSystem.h"
#include "Content/BattleContent.h"
#include "Content/Potions/PotionCatalog.h"
#include "Model/BattleState.h"
#include "Network/BattleCoreAdapter.h"
#include "Network/HostAdventure.h"
#include "Network/OnlineBattleClient.h"
#include "Network/ProtocolConversions.h"
#include "Network/TcpSocket.h"
#include "Protocol/Codec.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using namespace cts::content::card_test;
namespace network = cts::network;
namespace protocol = cts::protocol;
/***************************************************************************
  函数名称：R
  功    能：将局部编号转换为浪人卡池中的定义编号。
  输入参数：n：卡池内的局部编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId R(std::uint16_t n) {
  return CardId(CardPool::Ronin, n);
}
constexpr PlayerId kGuest{2};
constexpr auto kRevival =
    static_cast<PotionDefinitionId>(PotionId::RevivalPotion);

/***************************************************************************
  函数名称：EnemyHit
  功    能：取得敌人命中。
  输入参数：amount：本次数值变化量。
  返 回 值：待执行的效果规格。
  说    明：供浪人牌运行时相关用例使用。
 ***************************************************************************/
EffectSpec EnemyHit(int amount) {
  return PrimitiveEffectSpec{TargetBinding::IntentTargets,
                             DealDamageSpec{amount}};
}

/***************************************************************************
  类型名称：RoninRegistry
  功    能：组织浪人注册表的查找遗物、查找规则。
  说    明：继承 Registry，实现 findRelic、findRule。
 ***************************************************************************/
struct RoninRegistry : Registry {
  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：id：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：以 BattleContent().findRelic(id) 为依据。
   ***************************************************************************/
  const RelicDefinition* findRelic(RelicDefinitionId id) const override {
    return BattleContent().findRelic(id);
  }
  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：id：待定位的内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：以 BattleContent().findRule(id) 为依据。
   ***************************************************************************/
  const IContentRule* findRule(ContentRuleId id) const override {
    return BattleContent().findRule(id);
  }
};

/***************************************************************************
  函数名称：CheckAttack
  功    能：验证攻击的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 R、fight.Play、Check。
 ***************************************************************************/
void CheckAttack(bool up) {
  Fight fight({{R(3)}, {R(104)}, {R(101), up}, {R(101), up}, {R(1)}}, {}, 10,
              2);
  fight.Play(R(3));
  fight.Play(R(104), 0);
  fight.Play(R(101), 0);
  fight.Play(R(101), 1);
  Check(fight.Damage(0) == 10 + (up ? 26 : 21) &&
            fight.Damage(1) == (up ? 18 : 15),
        "袈裟斩只乘专注，且专注乘数与撕裂相乘");
  fight.Play(R(1), 1);
  Check(fight.Damage(1) == 8 + (up ? 18 : 15),
        "袈裟斩不能修改其他攻击的专注贡献");
}

/***************************************************************************
  函数名称：ExpectAbility
  功    能：预期能力。
  输入参数：hero：角色节点；ability：能力；amount：本次数值变化量；remaining：尚未处理的数量，
            默认为 std::nullopt；progress：进度，默认为 0。
  返 回 值：无。
  说    明：处理过程中调用 PlayerAbilityId、Check、StatusName。
 ***************************************************************************/
void ExpectAbility(const CombatantView& hero, PlayerAbility ability, int amount,
                   std::optional<std::uint32_t> remaining = std::nullopt,
                   std::uint32_t progress = 0) {
  const auto id = PlayerAbilityId(ability, progress);
  const auto it =
      std::find_if(hero.statuses.begin(), hero.statuses.end(),
                   [=](const auto& status) { return status.type == id; });
  Check(amount == 0 ? it == hero.statuses.end()
                    : it != hero.statuses.end() && it->stacks == amount &&
                          it->remainingTurns == remaining,
        "公开能力的数值或持续时间错误：" + StatusName(id));
}

/***************************************************************************
  函数名称：CheckSkillAndPowerProjection
  功    能：验证技能与能力投影的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 I、C、R。
 ***************************************************************************/
void CheckSkillAndPowerProjection() {
  const auto C = [](auto n) { return CardId(CardPool::Colorless, n); };
  Fight fight({{I(215)}, {C(9)}, {C(17)}, {C(67)}, {R(3)}}, Deck(10, {R(2)}),
              20);
  const auto hasAbility = [](const auto& status) {
    return IsPlayerAbilityStatus(status.type);
  };
  Check(std::none_of(fight.Hero().statuses.begin(), fight.Hero().statuses.end(),
                     hasAbility),
        "手牌中的技能/能力不应提前出现在状态栏");
  fight.Play(C(9));
  fight.Play(C(17));
  fight.Play(C(67));
  fight.Play(I(215));
  ExpectAbility(fight.Hero(), PlayerAbility::NoCardBlock, 1, 2);
  ExpectAbility(fight.Hero(), PlayerAbility::EndBomb, 40, 3);
  ExpectAbility(fight.Hero(), PlayerAbility::GrowingDamage, 5);
  ExpectAbility(fight.Hero(), PlayerAbility::NoDraw, 1, 1);
  fight.Next();
  ExpectAbility(fight.Hero(), PlayerAbility::NoDraw, 0);
  ExpectAbility(fight.Hero(), PlayerAbility::NoCardBlock, 1, 1);
  ExpectAbility(fight.Hero(), PlayerAbility::EndBomb, 40, 2);
  ExpectAbility(fight.Hero(), PlayerAbility::GrowingDamage, 10);
  fight.Next();
  ExpectAbility(fight.Hero(), PlayerAbility::NoCardBlock, 0);
  ExpectAbility(fight.Hero(), PlayerAbility::EndBomb, 40, 1);
  fight.Next();
  ExpectAbility(fight.Hero(), PlayerAbility::EndBomb, 0);
  ExpectAbility(fight.Hero(), PlayerAbility::GrowingDamage, 20);

  Fight charges({{I(314), true}, {I(1)}, {I(1)}}, Deck(6, {I(1)}), 20);
  charges.Play(I(314));
  ExpectAbility(charges.Hero(), PlayerAbility::ReplayAttack, 2, 1);
  charges.Play(I(1), 0);
  ExpectAbility(charges.Hero(), PlayerAbility::ReplayAttack, 1, 1);
  charges.Play(I(1), 0);
  ExpectAbility(charges.Hero(), PlayerAbility::ReplayAttack, 0);

  Fight counted({{C(16)}, {R(3)}, {R(3)}}, Deck(6, {R(2)}), 20);
  counted.Play(C(16));
  ExpectAbility(counted.Hero(), PlayerAbility::EveryFifthDamage, 10,
                std::nullopt, 5);
  counted.Play(R(3));
  ExpectAbility(counted.Hero(), PlayerAbility::EveryFifthDamage, 10,
                std::nullopt, 4);
  Check(DescribeStatus(PlayerAbilityId(PlayerAbility::EveryFifthDamage, 4), 10,
                       std::nullopt)
                .find("距下次触发还需4次出牌") != std::string::npos,
        "触发计数没有进入说明");
  counted.Next();
  ExpectAbility(counted.Hero(), PlayerAbility::EveryFifthDamage, 10,
                std::nullopt, 5);
}

/***************************************************************************
  函数名称：CheckTop
  功    能：验证堆顶的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 R、Deck、fight.Card。
 ***************************************************************************/
void CheckTop(bool up) {
  Fight fight({{R(115), up}, {R(1)}, {R(2)}}, Deck(7, {R(2)}), 3);
  const auto selected = fight.Card(R(1)).id;
  const auto played = fight.Card(R(115)).id;
  fight.Play(R(115), -1, true);
  ExpectAbility(fight.Hero(), PlayerAbility::OpeningEnergy, 0);
  Check(fight.Player().energy == 3 &&
            !Has(fight.frame.snapshot.pendingChoice->cardOptions, played),
        "调节步伐不立即回能，也不能选正在结算的牌");
  fight.Choose(selected);
  ExpectAbility(fight.Hero(), PlayerAbility::OpeningEnergy, up ? 2 : 1, 2);
  Check(fight.Player().energy == 3 &&
            Has(fight.battle.pileCards(kPlayer, CardZone::Draw), selected),
        "调节步伐须置顶选中的实际手牌实例");
  fight.Next();
  ExpectAbility(fight.Hero(), PlayerAbility::OpeningEnergy, 0);
  Check(fight.Player().energy == (up ? 5 : 4) &&
            fight.Player().hand.front().id == selected,
        "下轮恢复基础能量后回能、正常补牌先抽选择的实例");
  fight.Next();
  Check(fight.Player().energy == 3, "只在下一轮回能一次");
  Fight empty({{R(115), up}}, Deck(2, {R(2)}), 3);
  empty.Play(R(115));
  empty.Next();
  Check(empty.Player().energy == (up ? 5 : 4), "无手牌可置顶也应登记回能");
}

/***************************************************************************
  函数名称：CheckFlow
  功    能：验证流程的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 R、Deck、EnemyHit。
 ***************************************************************************/
void CheckFlow(bool up) {
  Fight game({{R(308), up}, {R(3)}, {R(3)}, {R(3)}}, Deck(10, {R(2)}), 10, 1,
             {EnemyHit(7), EnemyHit(1)});
  game.Play(R(308));
  for (int i = 0; i < 3; ++i) game.Play(R(3));
  Check(game.Player().energy == 5, "心流两个形态都应耗两能量");
  game.Next();
  Check(game.Hero().hp == 92 && Stacks(game.Hero(), kFocusStatus) == 0,
        "两段实损分别扣专注，不减少生命损失");

  Fight partial({{R(308), up}, {R(3)}, {R(3)}, {R(3)}, {R(2)}}, {}, 10, 1,
                {EnemyHit(4), EnemyHit(7)});
  partial.Play(R(308));
  for (int i = 0; i < 3; ++i) partial.Play(R(3));
  partial.Play(R(2));
  partial.Next();
  Check(partial.Hero().hp == 94 &&
            Stacks(partial.Hero(), kFocusStatus) == (up ? 3 : 2),
        "被完全挡住的第一段不得扣专注；穿盾第二段只扣 4/3 层");

  Fight protectedHit({{R(308), up}, {R(3)}, {R(211)}}, {}, 10, 1,
                     {EnemyHit(3)});
  protectedHit.Play(R(308));
  protectedHit.Play(R(3));
  protectedHit.Play(R(211));
  ExpectAbility(protectedHit.Hero(), PlayerAbility::RoninFlow, up ? 3 : 4);
  ExpectAbility(protectedHit.Hero(), PlayerAbility::FocusGuard, 1, 1);
  protectedHit.Next();
  ExpectAbility(protectedHit.Hero(), PlayerAbility::RoninFlow, up ? 3 : 4);
  ExpectAbility(protectedHit.Hero(), PlayerAbility::FocusGuard, 0);
  Check(protectedHit.Hero().hp == 97 &&
            Stacks(protectedHit.Hero(), kFocusStatus) == 2,
        "不动心优先于心流");
}

/***************************************************************************
  函数名称：CheckGuardPerAction
  功    能：验证保护每行为的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 EnemyHit、battle.start、R。
 ***************************************************************************/
void CheckGuardPerAction() {
  RoninRegistry registry;
  registry.hero.drawPerTurn = 2;
  registry.actions = {EnemyHit(1), EnemyHit(1)};
  BattleSystem battle(registry);
  auto start = battle.start(
      {BattleId{1},
       kSeed,
       {{kPlayer, registry.hero.id, 100, 100, {{R(117)}, {R(117), true}}, {}},
        {kGuest, registry.hero.id, 100, 100, {{R(117), true}, {R(2)}}, {}}},
       {registry.enemy.id, registry.enemy.id},
       true});
  Check(!start.error && start.update.frame, "双席多段格挡测试无法开战");
  auto frame = std::move(*start.update.frame);
  ClientSequence sequences[] = {0, 0};
  const auto send = [&](std::size_t slot, BattleCommand command) {
    const auto owner = slot == 0 ? kPlayer : kGuest;
    const auto seq = ++sequences[slot];
    auto update = battle.submit(
        owner,
        {frame.snapshot.stamp, owner, CommandId{seq}, seq, std::move(command)});
    Check(!update.stopped && update.frame && !update.results.empty() &&
              update.results.front().state == CommandState::Resolved,
          "双席多段格挡命令失败");
    frame = std::move(*update.frame);
  };
  const auto play = [&](std::size_t slot, bool up) {
    const auto& hand = frame.snapshot.players[slot].hand;
    const auto card =
        std::find_if(hand.begin(), hand.end(), [up](const auto& c) {
          return c.definition == R(117) && c.upgraded == up;
        });
    Check(card != hand.end(), "双席测试缺少斗笠格挡");
    send(slot, PlayCardCommand{card->id, {}});
  };
  play(0, false);
  play(0, true);
  play(1, true);
  send(0, EndTurnCommand{});
  send(1, EndTurnCommand{});

  for (const auto& enemy : frame.snapshot.enemies) {
    std::vector<int> rends;
    std::vector<EntityId> targets;
    for (const auto& event : frame.events) {
      if (const auto* change = std::get_if<StatusChangedEvent>(&event.data);
          change && change->target == enemy.combatant.id &&
          change->status == kRendStatus)
        rends.push_back(change->stacks);
      if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
          hit && hit->source == enemy.combatant.id) {
        Check(hit->hpLost == 0 && hit->blockAbsorbed == 1,
              "每段敌攻都应被完全挡住");
        targets.push_back(hit->target);
      }
    }
    const auto a = frame.snapshot.players[0].combatant.id;
    const auto b = frame.snapshot.players[1].combatant.id;
    Check(targets == std::vector<EntityId>{a, b, a, b},
          "各段仍按原顺序命中共享目标");
    Check(rends == std::vector<int>{2, 5, 8, 7},
          "每次敌方行动的各席各效果独立触发一次，全挡多段不重复施加撕裂");
  }
}

/***************************************************************************
  函数名称：CheckDeferredHit
  功    能：验证延迟命中的行为。
  输入参数：originallyProtected：是否标志参数；originallyFlow：是否originally流程；
            originalLimit：原始上限，默认为 std::nullopt。
  返 回 值：无。
  说    明：处理过程中调用 BattleContent、run、Check。
 ***************************************************************************/
void CheckDeferredHit(
    bool originallyProtected, bool originallyFlow,
    std::optional<StatusTypeId> originalLimit = std::nullopt) {
  BattleState state;
  state.stamp.round = 1;
  state.phase = BattlePhase::EnemyAction;
  state.content = &BattleContent();
  auto& hero = state.players.emplace_back();
  hero.player = kPlayer;
  hero.entity = EntityId{1};
  hero.hp = 5;
  hero.maxHp = 100;
  hero.block = 2;
  hero.potions = {kRevival};
  hero.ronin.delayEnemyAttacks = true;
  hero.ronin.flowLoss = originallyFlow ? 4 : 0;
  hero.protectFocusRound = originallyProtected ? 1 : 0;
  hero.triggers.push_back({{CardTiming::Attacked, CardResponse::Block, 3}});
  auto& enemy = state.enemies.emplace_back();
  enemy.entity = EntityId{10};
  enemy.hp = enemy.maxHp = 100;
  const auto set = [&](StatusTypeId type, int stacks) {
    Check(StatusSystem::Apply(state, hero.entity, hero.entity, type, stacks) ==
              StatusResult::Changed,
          "建立测试状况失败");
  };
  const auto focus = [&]() {
    return StatusSystem::Stacks(state, hero.entity, kFocusStatus);
  };
  set(kFocusStatus, 6);
  if (originalLimit) set(*originalLimit, 1);
  ActionExecutor exec(state);
  const auto run = [&](std::unique_ptr<GameAction> action) {
    exec.begin(std::move(action));
    Check(exec.runUntilBlocked() == ExecutorState::Idle,
          "延迟实损真实伤害链失败");
  };
  run(std::make_unique<DamageAction>(enemy.entity, hero.entity, 22));
  Check(hero.hp == 5 && hero.block == 3 && focus() == 6 &&
            hero.potions.size() == 1 &&
            hero.roundHistory.enemyAttackHpLost == 0 &&
            hero.triggers.front().occurrences == 1,
        "原始命中只耗原盾并触发一次受击，不扣血、不复生、不动专注");

  state.stamp.round = 2;
  state.phase = BattlePhase::EndTurnSettlement;
  hero.previousRoundHistory = hero.roundHistory;
  hero.roundHistory = {};
  hero.protectFocusRound = originallyProtected ? 0 : 2;
  hero.ronin.flowLoss = 3;
  hero.block = 99;
  if (originalLimit)
    StatusSystem::Remove(state, hero.entity, *originalLimit, std::nullopt);
  else
    set(kIntangibleStatus, 1);
  // 本结算阶段新产生的攻击延至下一轮。
  run(std::make_unique<DamageAction>(enemy.entity, hero.entity, 100));
  hero.block = 99;
  run(RoninCardRuntime::BeforeTurnCleanup(kPlayer));
  Check(hero.hp == (originalLimit ? 4 : 25) && hero.block == 99 &&
            hero.triggers.front().occurrences == 2 &&
            hero.potions.size() == (originalLimit ? 1u : 0u),
        "原时点限伤有效，结算不重算新盾/无实体或受击，并走复生");
  Check(focus() == (originallyProtected ? 6
                    : originallyFlow    ? 2
                                        : 0),
        "延迟专注惩罚只读原受击时是否被保护及原心流的点数");
  const int loss = originalLimit ? 1 : 5;
  Check(hero.previousRoundHistory.enemyAttackHpLost == 0 &&
            hero.roundHistory.enemyAttackHpLost == loss &&
            hero.battleHistory.enemyAttackHpLost == loss &&
            hero.roundHistory.hpLossCount == 1,
        "心眼和一般失血都归属实际结算轮");
  run(RoninCardRuntime::BeforeTurnCleanup(kPlayer));
  Check(hero.hp == (originalLimit ? 4 : 25) &&
            hero.ronin.deferredHits.size() == 1 &&
            hero.ronin.deferredHits.front().hitRound == 2,
        "已到期的命中只结算一次，本轮的新命中继续等待");
}

/***************************************************************************
  函数名称：CheckDeferredDefeat
  功    能：验证延迟战败的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 R、Deck、EnemyHit。
 ***************************************************************************/
void CheckDeferredDefeat() {
  Fight fight({{R(310)}}, Deck(3, {R(1)}), 3, 1, {EnemyHit(8)}, 500, 5);
  fight.Play(R(310));
  fight.Next();
  Check(fight.frame.snapshot.phase == BattlePhase::PlayerAction &&
            fight.frame.snapshot.stamp.round == 2 && fight.Hero().hp == 5 &&
            fight.Player().hand.size() == 1,
        "即使延迟命中致死，第二轮也照常补牌并允许操作");
  fight.Next();
  Check(fight.frame.snapshot.phase == BattlePhase::Defeat &&
            fight.frame.snapshot.stamp.round == 2 && fight.Hero().hp == 0 &&
            fight.Player().hand.empty() &&
            std::none_of(fight.frame.events.begin(), fight.frame.events.end(),
                         [](const auto& event) {
                           if (const auto* move =
                                   std::get_if<CardMovedEvent>(&event.data))
                             return move->from == CardZone::Hand &&
                                    move->to == CardZone::Discard;
                           if (const auto* phase =
                                   std::get_if<PhaseChangedEvent>(&event.data))
                             return phase->phase == BattlePhase::EnemyAction;
                           return false;
                         }),
        "无复生的致死延迟命中须在第二轮清手和敌人行动之前终结战斗");
}

/***************************************************************************
  函数名称：CheckFeintWithoutAttack
  功    能：验证佯攻缺少攻击的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 R、Deck、fight.Play。
 ***************************************************************************/
void CheckFeintWithoutAttack(bool up) {
  Fight fight({{R(227), up}, {R(2)}}, Deck(3, {R(2)}));
  fight.Play(R(227));
  fight.Next();
  Check(fight.frame.snapshot.phase == BattlePhase::PlayerAction &&
            !fight.frame.snapshot.pendingChoice &&
            fight.Player().hand.size() == 2 &&
            fight.Player().hand.front().definition == R(2),
        "没有合法攻击牌时跳过真假难辨，不暂停本轮也不变更技能");
}

/***************************************************************************
  函数名称：CheckOnline
  功    能：验证联机的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckOnline(bool up) {
  RoninRegistry registry;
  registry.hero.drawPerTurn = 4;
  registry.actions = {EnemyHit(7)};
  const PlayerSetup ronin{
      kPlayer,
      registry.hero.id,
      50,
      100,
      OrderedDeck({{R(310), up}, {R(227), up}, {R(2)}, {R(3)}}, {{R(1), !up},
                                                                 {R(2)},
                                                                 {R(1), up},
                                                                 {R(2)},
                                                                 {R(1)},
                                                                 {R(1)},
                                                                 {R(2)},
                                                                 {R(1)},
                                                                 {R(2)}}),
      {kMindsEye}};
  const PlayerSetup ally{kGuest, registry.hero.id, 100,
                         100,    Deck(14, {R(2)}), {kMindsEye}};
  network::HostAdventure adventure(registry, protocol::RunId{1}, {ronin, ally});
  const protocol::RoomId room{700};
  auto listener = network::TcpSocket::Listen("127.0.0.1", 0, 8, nullptr);
  Check(listener.IsValid(), "真实帧夹具无法监听");
  network::HostSession host(
      std::move(listener), room, "Host",
      std::make_unique<network::BattleCoreAdapter>(registry));
  network::HostBattleClient a(host);
  network::GuestBattleClient b("127.0.0.1", host.Port(), room, "Guest");
  Check(b.Valid() && b.StartJoin(), "真实访客无法发起加入");
  std::vector<BattleUpdate> hostUpdates, guestUpdates;
  const auto pump = [&](const auto& done) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    do {
      a.Poll();
      b.Poll();
      const auto drain = [](IBattleClient& client, auto& updates) {
        for (auto& update : client.pollUpdates()) {
          Check(!update.stopped, "真实帧技术停止");
          updates.push_back(std::move(update));
        }
      };
      drain(a, hostUpdates);
      drain(b, guestUpdates);
      if (done()) return;
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    } while (std::chrono::steady_clock::now() < end);
    throw std::runtime_error("等待真实联机帧超时：" + host.LastError() + " / " +
                             b.LastError());
  };
  const auto findFrame = [](const auto& updates) -> const BattleFrame* {
    for (const auto& update : updates)
      if (update.frame) return &*update.frame;
    return nullptr;
  };
  const auto readFrame = [&]() {
    pump([&] { return findFrame(hostUpdates) && findFrame(guestUpdates); });
    const auto& localFrame = *findFrame(hostUpdates);
    const auto& remoteFrame = *findFrame(guestUpdates);
    auto publicFrame = network::ToProtocol(localFrame);
    const auto hideCards = [](auto& choice) {
      choice.options.clear();
      choice.cardOptions.clear();
    };
    if (publicFrame.snapshot.pendingChoice)
      hideCards(*publicFrame.snapshot.pendingChoice);
    for (auto& event : publicFrame.events) {
      if (auto* choice =
              std::get_if<protocol::ChoiceRequestedEvent>(&event.data))
        hideCards(choice->choice);
    }
    Check(protocol::EncodeMessage(
              protocol::BattleFrameMessage{std::move(publicFrame)}) ==
              protocol::EncodeMessage(protocol::BattleFrameMessage{
                  network::ToProtocol(remoteFrame)}),
          "公开同步帧不一致或向访客暴露了房主的选牌候选");
    return localFrame;
  };
  pump([&] { return host.GuestJoined() && b.JoinAccepted(); });
  Check(a.SetLocalReady(true) && b.SendReady(true), "双方联机准备失败");
  pump([&] {
    const auto roomState = host.CurrentRoom();
    return roomState.players.size() == 2 && roomState.players[0].ready &&
           roomState.players[1].ready;
  });
  Check(adventure.StartRoomBattle(host, protocol::BattleId{1},
                                  protocol::AdventureRoomId{1}, kSeed,
                                  {network::ToProtocol(registry.enemy.id)}),
        "无法从真实联网冒险入口开战");
  auto frame = readFrame();
  const auto submit = [&](IBattleClient& actor, BattleCommand command,
                          CommandState expected) {
    hostUpdates.clear();
    guestUpdates.clear();
    const auto id = actor.submit(frame.snapshot.stamp, std::move(command));
    Check(id != CommandId{}, "联机命令没有 ID");
    const auto& own = &actor == &a ? hostUpdates : guestUpdates;
    pump([&] {
      return std::any_of(own.begin(), own.end(), [&](const auto& update) {
        return std::any_of(update.results.begin(), update.results.end(),
                           [&](const auto& result) {
                             if (result.key.id != id) return false;
                             Check(result.state == expected,
                                   "真实命令回执状态错误");
                             return true;
                           });
      });
    });
    if (expected != CommandState::Rejected)
      frame = readFrame();
    else
      Check(!findFrame(hostUpdates) && !findFrame(guestUpdates),
            "非法响应不能发布帧");
  };
  const auto play = [&](CardDefinitionId definition) {
    const auto& hand = frame.snapshot.players[0].hand;
    const auto it = std::find_if(hand.begin(), hand.end(), [=](const auto& c) {
      return c.definition == definition;
    });
    Check(it != hand.end(), "联机测试开场缺牌");
    submit(a, PlayCardCommand{it->id, {}}, CommandState::Resolved);
  };
  play(R(310));
  play(R(227));
  ExpectAbility(frame.snapshot.players[0].combatant, PlayerAbility::RoninDelay,
                1);
  ExpectAbility(frame.snapshot.players[0].combatant,
                up ? PlayerAbility::RoninFeintPlus : PlayerAbility::RoninFeint,
                1);
  ExpectAbility(frame.snapshot.players[1].combatant, PlayerAbility::RoninDelay,
                0);
  Check(frame.snapshot.players[0].energy == (up ? 7 : 6),
        "真假难辨和无我形态费用错误");
  play(R(2));
  submit(b, EndTurnCommand{}, CommandState::Resolved);
  submit(a, EndTurnCommand{}, CommandState::WaitingForInput);
  const auto wait = frame.snapshot;
  ExpectAbility(wait.players[0].combatant, PlayerAbility::DeferredHits, 1, 1);
  Check(wait.phase == BattlePhase::NextRound && wait.stamp.round == 2 &&
            wait.pendingChoice && wait.pendingChoice->owner == kPlayer &&
            wait.pendingChoice->cardOptions.size() == 2 &&
            wait.players[0].hand.size() == 4 &&
            wait.players[0].combatant.hp == 50,
        "第二轮正常补牌和手选攻击须发生在延迟失血之前");
  const auto target = wait.players[0].combatant.id;
  const auto original = std::find_if(
      frame.events.begin(), frame.events.end(), [&](const auto& event) {
        const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
        return hit && hit->target == target && hit->blockAbsorbed == 5 &&
               hit->hpLost == 0;
      });
  const auto positive = std::find_if(
      frame.events.begin(), frame.events.end(), [&](const auto& event) {
        const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
        return hit && hit->target == target && hit->hpLost == 2 &&
               hit->blockAbsorbed == 0 &&
               hit->source == wait.enemies[0].combatant.id &&
               hit->kind == DamageKind::Attack;
      });
  const auto firstDraw = std::find_if(
      frame.events.begin(), frame.events.end(), [](const auto& event) {
        const auto* drawn = std::get_if<CardDrawnEvent>(&event.data);
        return drawn && drawn->player == kPlayer;
      });
  const auto immediate = std::find_if(
      frame.events.begin(), frame.events.end(), [&](const auto& event) {
        const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
        return hit && hit->kind == DamageKind::Attack &&
               hit->target == wait.players[1].combatant.id && hit->hpLost == 7;
      });
  Check(original != frame.events.end() && positive == frame.events.end() &&
            firstDraw != frame.events.end() && original < firstDraw &&
            immediate < firstDraw && wait.players[1].combatant.hp == 93,
        "本人首轮命中耗旧盾并延迟实损，另一席当场实际失血");
  for (const auto& card : wait.pendingChoice->cardOptions)
    Check(card.definition == R(1) && Has(wait.players[0].hand, card.id),
          "只列出本人手牌里的真实攻击实例");
  const auto option =
      std::find_if(wait.pendingChoice->cardOptions.begin(),
                   wait.pendingChoice->cardOptions.end(),
                   [up](const auto& card) { return card.upgraded != up; });
  Check(option != wait.pendingChoice->cardOptions.end(),
        "必须验证变牌形态独立于原实例是否升级");
  const auto selected = option->id;
  submit(b, ChooseCardsCommand{wait.pendingChoice->request, {selected}},
         CommandState::Rejected);
  submit(a, ChooseCardsCommand{wait.pendingChoice->request, {selected}},
         CommandState::Resolved);
  Check(!frame.snapshot.pendingChoice &&
            frame.snapshot.phase == BattlePhase::PlayerAction &&
            frame.snapshot.players[0].hand.size() ==
                wait.players[0].hand.size() + 1 &&
            frame.snapshot.players[1].hand.size() == 4,
        "合法选牌恢复回合链；第二轮只有未受实损的延迟席获得心眼额外抽牌");
  for (std::size_t i = 0; i < wait.players[0].hand.size(); ++i) {
    const auto& before = wait.players[0].hand[i];
    const auto& after = frame.snapshot.players[0].hand[i];
    Check(before.id == after.id &&
              (before.id == selected
                   ? after.definition == R(601) && after.upgraded == up
                   : before.definition == after.definition &&
                         before.upgraded == after.upgraded),
          "只原位变更所选实例，保留 ID、牌区顺序及其他形态");
  }

  submit(a, EndTurnCommand{}, CommandState::Resolved);
  Check(frame.snapshot.stamp.round == 2 &&
            frame.snapshot.players[0].combatant.hp == 50,
        "只有一席就绪时不得提前结算延迟伤害");
  submit(b, EndTurnCommand{}, CommandState::WaitingForInput);
  Check(frame.snapshot.stamp.round == 3 &&
            frame.snapshot.players[0].combatant.hp == 48,
        "第二轮结束应只结算第一轮的两点穿盾伤害");
  const auto find = [&](auto predicate) {
    return std::find_if(frame.events.begin(), frame.events.end(), predicate);
  };
  const auto settled = find([&](const auto& event) {
    const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
    return hit && hit->target == target && hit->hpLost == 2 &&
           hit->blockAbsorbed == 0 &&
           hit->source == wait.enemies[0].combatant.id &&
           hit->kind == DamageKind::Attack;
  });
  const auto discard = find([](const auto& event) {
    const auto* move = std::get_if<CardMovedEvent>(&event.data);
    return move && move->player == kPlayer && move->from == CardZone::Hand &&
           move->to == CardZone::Discard;
  });
  const auto nextHit = find([&](const auto& event) {
    const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
    return hit && hit->target == target && hit->hpLost == 0 &&
           hit->kind == DamageKind::Attack;
  });
  Check(settled != frame.events.end() && discard != frame.events.end() &&
            nextHit != frame.events.end() && settled < discard &&
            discard < nextHit,
        "实损须出现在本席清手和下一次敌攻之前");
  const auto nextChoice = *frame.snapshot.pendingChoice;
  submit(a,
         ChooseCardsCommand{nextChoice.request,
                            {nextChoice.cardOptions.front().id}},
         CommandState::Resolved);
  Check(frame.snapshot.players[0].hand.size() == 4 &&
            frame.snapshot.players[1].hand.size() == 4 &&
            frame.snapshot.players[0].combatant.hp == 48 &&
            frame.snapshot.players[1].combatant.hp == 86,
        "两席按各自的实际失血暂停心眼，合法续接不重复结算已命中的席位");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行浪人牌运行时相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    for (const bool up : {false, true}) {
      CheckAttack(up);
      CheckTop(up);
      CheckFlow(up);
      CheckFeintWithoutAttack(up);
      CheckOnline(up);
    }
    CheckSkillAndPowerProjection();
    CheckGuardPerAction();
    CheckDeferredHit(true, true);
    CheckDeferredHit(false, true);
    CheckDeferredHit(false, false, kIntangibleStatus);
    CheckDeferredHit(false, false, kCardIntangibleStatus);
    CheckDeferredDefeat();
    std::cout
        << "[PASS] 浪人五张牌、原时点伤害和专注规则、复生与 TCP 真实选牌帧\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
