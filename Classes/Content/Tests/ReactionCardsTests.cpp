/***************************************************************************
  文件名称：ReactionCardsTests.cpp
  功    能：验证反应卡牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 CardFight 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include "CardFight.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using namespace cts::content::card_test;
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

/***************************************************************************
  函数名称：CheckLoss
  功    能：验证损失的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、Deck、game.Play。
 ***************************************************************************/
void CheckLoss(bool up) {
  const PrimitiveEffectSpec attack{TargetBinding::IntentTargets,
                                   DealDamageSpec{3}};
  Fight game({{I(229), up}, {I(232), up}, {I(103)}}, Deck(6, {I(2)}), 10, 2,
             {attack});
  game.Play(I(229));
  game.Play(I(232));
  game.Play(I(103));
  const int fire = up ? 9 : 6, strength = up ? 2 : 1;
  const int damage = 9 + strength + fire;
  Check(game.Damage() == damage && game.Damage(1) == damage &&
            game.Hero().hp == 99 &&
            Stacks(game.Hero(), kStrengthStatus) == strength,
        "支付生命只触发一次，力量应作用于随后攻击");
  game.Next();
  Check(game.Hero().hp == 92 && game.Damage() == damage + fire &&
            game.Damage(1) == damage + fire &&
            Stacks(game.Hero(), kStrengthStatus) == 2 * strength,
        "狱火与撕裂仅在本人回合响应实际失血");
}

/***************************************************************************
  函数名称：CheckThird
  功    能：验证第三的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、game.Play。
 ***************************************************************************/
void CheckThird(bool up) {
  Fight game(
      {{I(231), up}, {I(1)}, {I(1)}, {S(3), true}, {I(1)}, {I(1)}, {I(1)}});
  game.Play(I(231));
  game.Play(I(1), 0);
  game.Play(I(1), 0);
  const auto source = game.Card(S(3)).id;
  game.Play(S(3), 0);
  const auto copy = game.Card(S(3));
  Check(copy.upgraded && copy.id != source && game.Player().hand.size() == 4 &&
            Has(game.battle.pileCards(kPlayer, CardZone::Discard), source),
        "杂耍应复制本轮第三张攻击的实际形态");
  for (int i = 0; i < 3; ++i) game.Play(I(1), 0);
  Check(game.Player().hand.size() == 1 && game.Card(S(3)).id == copy.id,
        "杂耍不能在第六次攻击重复触发");
}

/***************************************************************************
  函数名称：CheckTargets
  功    能：验证目标集合的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、I、Deck。
 ***************************************************************************/
void CheckTargets(bool up) {
  Fight squeeze({{S(211), up}, {I(2)}, {I(1)}}, Deck(6, {I(2)}), 10, 2);
  squeeze.Play(S(211), 1);
  squeeze.Play(I(2));
  squeeze.Play(I(1), 0);
  const int amount = (up ? 10 : 8) + 2 * (up ? 3 : 2);
  Check(squeeze.Damage(1) == amount && squeeze.Damage() == 6,
        "紧勒只使绑定目标在后续出牌时失去生命");
  squeeze.Next();
  squeeze.Play(I(2));
  Check(squeeze.Damage(1) == amount, "紧勒不应跨轮触发");

  const PrimitiveEffectSpec enemyAttack{TargetBinding::IntentTargets,
                                        DealDamageSpec{20}};
  Fight stand({{R(213), up}, {R(105)}, {I(1)}, {I(2)}}, Deck(4, {I(1)}), 10, 2,
              {enemyAttack});
  stand.Play(R(213), 1);
  Check(Stacks(stand.Hero(), kVulnerableStatus) == 1 &&
            Stacks(stand.Enemy(1), kWeakStatus) == 1,
        "相持初始状态归属错误");
  stand.Play(I(1), 0);
  stand.Play(R(105), 1, true);
  stand.Choose(stand.Card(I(2)).id);
  Check(Stacks(stand.Enemy(1), kTemporaryStrengthStatus) == (up ? -10 : -8) &&
            Stacks(stand.Enemy(1), kStrengthStatus) == 0 &&
            Stacks(stand.Enemy(), kTemporaryStrengthStatus) == 0,
        "相持只对指定敌人逐段扣临时力量，不改永久力量");
  stand.Next();
  const int firstRoundHp = 100 - 20 - (20 - (up ? 10 : 8)) * 3 / 4;
  Check(stand.Hero().hp == firstRoundHp &&
            Stacks(stand.Enemy(1), kTemporaryStrengthStatus) == 0,
        "相持应削弱当轮敌方攻击，并在目标行动结束后清除");
  stand.Play(I(1), 1);
  Check(Stacks(stand.Enemy(1), kTemporaryStrengthStatus) == 0,
        "相持不应在下一轮继续触发");
  stand.Next();
  Check(stand.Hero().hp == firstRoundHp - 40,
        "下一轮敌方攻击不应受旧的临时减力影响");

  Fight random({{R(309), up}, {I(1)}}, Deck(4, {I(2)}), 3, 2);
  random.Play(R(309));
  random.Submit(PlayCardCommand{random.Card(I(1)).id, {random.Hero().id}},
                "非法指定本人", CommandState::Rejected);
  random.Play(I(1));
  Check(random.Damage() + random.Damage(1) == 6,
        "目中无人应仅随机命中一名合法敌人");
  random.Next();
  Check(random.Player().energy == 4, "目中无人下一回合额外回能");
}

/***************************************************************************
  函数名称：CheckPoisonAndChoice
  功    能：验证中毒与选择的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、Deck、I。
 ***************************************************************************/
void CheckPoisonAndChoice(bool up) {
  Fight poison({{S(229), up}, {S(114)}}, Deck(5, {I(2)}));
  poison.Play(S(229));
  poison.Play(S(114), 0);
  poison.Next();
  Check(poison.Damage() == (up ? 12 : 9) &&
            Stacks(poison.Enemy(), kPoisonStatus) == (up ? 2 : 3),
        "触媒按减层后的中毒量逐次结算");
  Fight tools({{S(323), up}}, {{I(2)}, {S(227)}, {I(1)}});
  tools.Play(S(323));
  tools.Submit(EndTurnCommand{}, "轮初必备工具", CommandState::WaitingForInput);
  Check(
      tools.Player().hand.size() == 2 && tools.frame.snapshot.stamp.round == 2,
      "必备工具应在正常抽后额外抽牌");
  tools.Choose(tools.Card(S(227)).id);
  Check(tools.frame.snapshot.phase == BattlePhase::PlayerAction &&
            tools.Player().energy == 11 && tools.Player().hand.size() == 1,
        "轮初弃置战术大师应自动免费执行并恢复玩家阶段");
}

/***************************************************************************
  函数名称：CheckAlly
  功    能：验证队友的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 core.start、S、I。
 ***************************************************************************/
void CheckAlly(bool up) {
  Registry registry;
  registry.hero.drawPerTurn = 2;
  BattleSystem core(registry);
  const PlayerId ally{2};
  auto result = core.start(
      {BattleId{2},
       kSeed,
       {{kPlayer, registry.hero.id, 100, 100, {{S(402), up}, {I(1)}}, {}},
        {ally, registry.hero.id, 100, 100, {{I(1)}, {I(1)}}, {}}},
       {registry.enemy.id, registry.enemy.id}});
  Check(result.update.frame.has_value(), "调制双人开战失败");
  auto state = result.update.frame->snapshot;
  const auto play = [&](int seat, CardDefinitionId id, EntityId target,
                        unsigned seq) {
    const auto& actor = state.players.at(seat);
    const auto it =
        std::find_if(actor.hand.begin(), actor.hand.end(),
                     [=](const auto& c) { return c.definition == id; });
    Check(it != actor.hand.end(), "未找到双人手牌");
    const auto update =
        core.submit(actor.player, {state.stamp, actor.player, CommandId{seq},
                                   seq, PlayCardCommand{it->id, {target}}});
    Check(update.frame.has_value() && !update.stopped, "双人施毒未结算");
    state = update.frame->snapshot;
  };
  play(0, S(402), state.players[1].combatant.id, 1);
  play(0, I(1), state.enemies[0].combatant.id, 2);
  play(1, I(1), state.enemies[1].combatant.id, 1);
  Check(!Stacks(state.enemies[0].combatant, kPoisonStatus) &&
            Stacks(state.enemies[1].combatant, kPoisonStatus) == (up ? 4 : 3),
        "调制只监听队友并作用于实际伤害目标");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行反应卡牌相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    for (bool up : {false, true}) {
      CheckLoss(up);
      CheckThird(up);
      CheckTargets(up);
      CheckPoisonAndChoice(up);
      CheckAlly(up);
    }
    std::cout
        << "[PASS] 实际失血、第三张攻击、绑定目标、结毒、轮初选弃与双人施毒\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
