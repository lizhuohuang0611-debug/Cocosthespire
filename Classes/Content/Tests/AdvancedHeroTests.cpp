/***************************************************************************
  文件名称：AdvancedHeroTests.cpp
  功    能：验证高级角色相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 CardFight 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include "CardFight.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using namespace cts::content::card_test;

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、FindCardInfo。
 ***************************************************************************/
void CheckCatalog(bool up) {
  for (auto id :
       {I(114), I(116), I(211), I(212), I(214), I(215), I(219), I(222),
        I(225), I(228), I(230), I(302), I(306), I(309), I(314), I(318),
        I(319), I(320), I(321), I(323), I(324), S(106), S(116), S(204),
        S(207), S(208), S(210), S(213), S(218), S(219), S(226), S(231),
        S(232), S(233), S(307), S(308), S(309), S(311), S(313), S(314),
        S(315), S(318), S(319), S(322), S(325)}) {
    const auto* info = FindCardInfo(id);
    Check(info && info->CanPlayForm(up),
          "目录缺少形态：" + std::to_string(static_cast<unsigned>(id)));
    const auto& form = up ? *info->playable->upgraded : info->playable->base;
    const auto cost = up ? info->upgradedCost : info->baseCost;
    const bool x = id == I(214) || id == I(309) || id == S(210) || id == S(311);
    const bool innate = up && (id == S(232) || id == S(318));
    const bool exhaust = id == I(302) || id == S(219) || id == S(311);
    const auto text = DescribeCard(id, up);
    const auto prompt = DescribeCardChoice(id, up);
    const auto label = std::string(info->name) + (up ? "+：" : "：") + text;
    Check(!form.effects.empty() && form.energyCost >= 0 && form.xCost == x &&
              (x ? cost == kXCost && form.energyCost == 0
                 : cost == form.energyCost),
          label);
    Check(!text.empty() && form.innate == innate &&
              form.exhaustOnPlay == exhaust &&
              (text.find("固有。") != std::string::npos) == innate &&
              (text.find("本牌消耗。") != std::string::npos) == exhaust &&
              (!x || text.find('X') != std::string::npos),
          label);
    Check((!prompt.empty()) == (id == I(114) && !up) &&
              text.find(prompt) != std::string::npos &&
              DescribeCardChoice(id, up, 1).empty(),
          label);
  }
}

/***************************************************************************
  函数名称：CheckUpgradeAndExhaust
  功    能：验证升级与消耗的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、arm.Card、arm.Play。
 ***************************************************************************/
void CheckUpgradeAndExhaust(bool up) {
  Fight arm({{I(114), up}, {I(1)}, {I(2)}});
  const auto strike = arm.Card(I(1)).id;
  arm.Play(I(114), -1, !up);
  if (!up) arm.Choose(strike);
  Check(arm.Hero().block == 5 && arm.Card(I(1)).id == strike &&
            arm.Card(I(1)).upgraded && arm.Card(I(2)).upgraded == up &&
            arm.Player().hand.size() == 2,
        "武装升级范围或实例错误");
  arm.Play(I(1), 0);
  Check(arm.Damage() == 9, "原地升级后未使用新卡面");

  Fight havoc({{I(116), up}}, {{I(1)}, {I(2)}});
  havoc.Play(I(116));
  Check(
      havoc.Damage() == 6 && havoc.Player().energy == (up ? 10 : 9) &&
          havoc.Player().piles.discard == 1 &&
          havoc.Player().piles.exhaust == 1 &&
          havoc.battle.pileCards(kPlayer, CardZone::Exhaust).at(0).definition ==
              I(1),
      "破灭应免费打出并消耗堆顶牌，而非消耗自己");

  Fight drum({{I(219), up}}, {{I(1)}, {I(2)}});
  drum.Play(I(219));
  Check(drum.Player().hand.size() == 2 && drum.Player().energy == 9,
        "正常打出战鼓不应回能");
  Fight game({{I(228), up}, {I(320), up}, {I(219), up}, {I(217)}, {kBlade}},
             Deck(8, {I(2)}));
  game.Play(I(228));
  game.Play(I(320));
  Check(game.Hero().block == 0 && game.Player().hand.size() == 3,
        "能力退场不算消耗");
  const auto id = game.Card(I(219)).id;
  game.Play(I(217), -1, true);
  game.Choose(id);
  Check(Has(game.battle.pileCards(kPlayer, CardZone::Exhaust), id) &&
            game.Player().energy == (up ? 10 : 8) &&
            game.Player().hand.size() == 4 && game.Hero().block == (up ? 4 : 3),
        "消耗战鼓应回能，无惧疼痛与黑暗之拥各触发一次");
  game.Play(kBlade, 0);
  Check(game.Player().hand.size() == 4 && game.Player().piles.exhaust == 2 &&
            game.Hero().block == (up ? 8 : 6),
        "主动打出消耗牌也应触发能力");
}

/***************************************************************************
  函数名称：CheckHistoryAndFree
  功    能：验证历史与免费的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、Deck。
 ***************************************************************************/
void CheckHistoryAndFree(bool up) {
  Fight game({{I(225), up}, {I(113)}, {S(204), up}, {I(211), up}, {S(207), up}},
             Deck(5, {I(1)}), 10, 2);
  game.Play(I(225));
  Check(game.Card(S(207)).energyCost == 2 && game.Card(I(211)).energyCost == 3,
        "技能减费分类错误");
  game.Play(I(113), 0);
  Check(game.Hero().block == (up ? 5 : 3) && game.Card(I(211)).energyCost == 2,
        "双重打击只计入一张攻击牌");
  game.Play(S(204), 0);
  Check(game.Hits() == 1 && game.Damage() == (up ? 18 : 16) &&
            game.Card(I(211)).energyCost == 1,
        "终结技不计自身，减费用实际打出的攻击牌数");
  game.Play(I(211));
  game.Play(S(207), 0);
  Check(game.Player().energy == 5 && game.Hero().block == (up ? 20 : 12) &&
            game.Damage(1) == (up ? 15 : 12) && game.Damage() == (up ? 52 : 43),
        "踩踏、精密瞄准实际扣费或群攻范围错误");
  game.Next();
  game.Play(I(1), 0);
  Check(game.Hero().block == 0, "狂怒不能跨回合生效");
  Fight first({{S(204), up}});
  first.Play(S(204), 0);
  Check(first.Damage() == 0, "终结技在本回合首次攻击时不应命中");

  Fight hurt({{I(115)}, {I(216)}}, {{I(306), up}, {I(2)}});
  hurt.Play(I(115));
  hurt.Play(I(216));
  hurt.Next();
  hurt.Play(I(306), 0);
  Check(hurt.Hits() == 3 && hurt.Damage() == (up ? 21 : 15),
        "扯碎应按本场失血次数而非点数加段");

  for (bool attack : {false, true}) {
    const auto source = attack ? I(212) : S(208);
    const auto free = attack ? I(1) : I(2);
    const auto other = attack ? I(2) : I(1);
    Fight next({{source, up}, {other}}, {{free}, {free}});
    next.Play(source, 0);
    Check(next.Damage() == (up ? 20 : 14), "免费资格来源牌伤害错误");
    next.Play(other, attack ? -1 : 0);
    Check(next.Player().energy == 7, "异类牌不得占用免费资格");
    next.Next();
    const auto card = next.Card(free);
    Check(card.energyCost == 0, "免费资格未跨回合保留");
    next.Submit(PlayCardCommand{card.id, {next.Hero().id}}, "非法目标",
                CommandState::Rejected);
    next.Play(free, attack ? 0 : -1);
    Check(next.Player().energy == 10 && next.Card(free).energyCost == 1,
          "免费资格只在首次合法使用时消费");
  }
}

/***************************************************************************
  函数名称：CheckX
  功    能：验证X值的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、sweep.Play、Check。
 ***************************************************************************/
void CheckX(bool up) {
  for (int x : {0, 3}) {
    Fight sweep({{I(214), up}}, {}, x, 2);
    sweep.Play(I(214));
    Check(!sweep.Player().energy && sweep.Hits() == 2 * x &&
              sweep.Damage() == x * (up ? 8 : 5) &&
              sweep.Damage(1) == sweep.Damage(),
          "旋风斩应按支付前X逐段群攻");
    Fight single({{S(210), up}}, {}, x, 2);
    single.Play(S(210), 1);
    Check(!single.Player().energy && single.Hits() == x && !single.Damage() &&
              single.Damage(1) == x * (up ? 11 : 8),
          "串刺仅应攻击指定敌人X次");
    const int amount = x + (up ? 1 : 0);
    Fight weaken({{S(311), up}}, {}, x, 2);
    weaken.Play(S(311), 1);
    Check(!weaken.Player().energy && weaken.Player().piles.exhaust == 1 &&
              Stacks(weaken.Enemy(1), kStrengthStatus) == -amount &&
              Stacks(weaken.Enemy(1), kWeakStatus) == amount &&
              weaken.Enemy().statuses.empty(),
          "萎靡减力、虚弱或零能量加成错误");
    Fight cascade({{I(309), up}}, Deck(5, {I(1)}), x);
    cascade.Play(I(309));
    Check(!cascade.Player().energy && cascade.Damage() == 6 * amount &&
              cascade.Player().piles.discard ==
                  static_cast<unsigned>(amount + 1) &&
              !cascade.Player().piles.exhaust,
          "倾泻应锁定X并依次免费出牌，升级零能量仍打一张");
  }
}

/***************************************************************************
  函数名称：CheckReplayAndDraw
  功    能：验证回放与抽牌的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、repeat.Play。
 ***************************************************************************/
void CheckReplayAndDraw(bool up) {
  for (bool attack : {false, true}) {
    const auto source = attack ? I(314) : S(308);
    const auto card = attack ? I(1) : I(2);
    const auto other = attack ? I(2) : I(1);
    Fight repeat({{source, up}, {other}, {card}, {card}, {card}});
    repeat.Play(source);
    repeat.Play(other, attack ? -1 : 0);
    for (int i = 0; i < 3; ++i) repeat.Play(card, attack ? 0 : -1);
    const int plays = up ? 5 : 4;
    Check(repeat.Damage() == 6 * (attack ? plays : 1) &&
              repeat.Hero().block == 5 * (attack ? 1 : plays) &&
              repeat.Player().energy == 5 && repeat.Player().piles.discard == 5,
          "重放应只消耗指定类型的次数，不扣第二次费用或产生副本");
    Fight expire({{source, up}}, {{card}});
    expire.Play(source);
    expire.Next();
    expire.Play(card, attack ? 0 : -1);
    Check(attack ? expire.Damage() == 6 : expire.Hero().block == 5,
          "重放不应跨轮");
  }

  Fight focus({{S(309), up}, {I(215), up}, {I(219)}}, Deck(12, {I(1)}), 10, 2);
  focus.Play(S(309));
  Check(focus.Enemy().statuses.empty(), "腐蚀波不能追溯首轮抽牌");
  focus.Play(I(215));
  const int poison = up ? 12 : 6;
  Check(Stacks(focus.Enemy(), kPoisonStatus) == poison &&
            Stacks(focus.Enemy(1), kPoisonStatus) == poison,
        "战斗专注应在禁抽前抽牌，每次实抽都向全敌施毒");
  focus.Play(I(219));
  Check(focus.Player().hand.size() == (up ? 4u : 3u), "禁抽期间不得抽牌");
  focus.Next();
  Check(focus.Player().hand.size() == 3 &&
            Stacks(focus.Enemy(), kPoisonStatus) == poison - 1,
        "禁抽与腐蚀波均应在新回合前失效");

  Fight bullet({{S(307), up}, {I(219)}, {I(202)}});
  bullet.Play(S(307));
  Check(!bullet.Card(I(202)).energyCost && !bullet.Card(I(219)).energyCost,
        "子弹时间没有改写手牌报价");
  bullet.Play(I(219));
  Check(bullet.Player().energy == (up ? 8 : 7) &&
            bullet.Player().hand.size() == 1,
        "子弹时间应阻止抽回已进入弃牌堆的牌");
  bullet.Next();
  Check(bullet.Card(I(202)).energyCost == 3 &&
            bullet.Card(I(219)).energyCost == 1,
        "子弹时间的零费不能保留到下回合");

  Fight retain({{S(218), up}, {I(1)}}, Deck(10, {I(2)}));
  const auto old = retain.Card(I(1)).id;
  retain.Play(S(218));
  const auto hand = retain.Player().hand;
  retain.Next();
  Check(hand.size() == (up ? 4u : 3u) &&
            retain.Player().hand.size() == hand.size() + 1,
        "独门技术的抽牌或保留张数错误");
  for (const auto& card : hand) {
    Check(Has(retain.Player().hand, card.id) == (card.id != old),
          "独门技术只保留本次实抽实例");
  }
  retain.Next();
  Check(retain.Player().hand.size() == 2, "独门技术不能永久保留");
}

/***************************************************************************
  函数名称：CheckPowersAndNextTurn
  功    能：验证能力与下一项回合的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、stats.Play。
 ***************************************************************************/
void CheckPowersAndNextTurn(bool up) {
  Fight stats({{I(230), up}, {S(231), up}, {I(1)}, {I(2)}});
  stats.Play(I(230));
  stats.Play(S(231));
  stats.Play(I(1), 0);
  stats.Play(I(2));
  Check(stats.Damage() == (up ? 9 : 8) && stats.Hero().block == (up ? 8 : 7),
        "力量或敏捷未修正牌面");
  stats.Next();
  Check(stats.Player().hand.size() == 2 && !stats.Player().piles.exhaust,
        "能力牌不能被洗回或算作消耗");

  Fight powers(
      {{I(318), up}, {I(319), up}, {I(321), up}, {I(324), up}, {I(2)}});
  powers.Play(I(318));
  powers.Play(I(319));
  powers.Play(I(321));
  powers.Play(I(324));
  powers.Play(I(2));
  Check(powers.Hero().hp == 100 && powers.Hero().block == 5 &&
            Stacks(powers.Hero(), kStrengthStatus) == 0 &&
            powers.Player().energy == (up ? 1 : 0),
        "轮初能力不应在安装时触发");
  Check(
      Stacks(powers.Hero(), PlayerAbilityId(PlayerAbility::KeepBlock)) == 1 &&
          Stacks(powers.Hero(),
                 PlayerAbilityId(PlayerAbility::OpeningHpLoss)) == 1 &&
          Stacks(powers.Hero(), PlayerAbilityId(PlayerAbility::OpeningBlock)) ==
              (up ? 10 : 7) &&
          Stacks(powers.Hero(),
                 PlayerAbilityId(PlayerAbility::OpeningStrength)) ==
              (up ? 4 : 3) &&
          Stacks(powers.Hero(),
                 PlayerAbilityId(PlayerAbility::OpeningEnergy)) == (up ? 2 : 1),
      "轮初能力安装后应立即可见，实际收益仍在下一次轮初结算");
  for (int turn = 1; turn <= 2; ++turn) {
    powers.Next();
    Check(powers.Hero().hp == 100 - turn &&
              powers.Hero().block == 5 + turn * (up ? 10 : 7) &&
              Stacks(powers.Hero(), kStrengthStatus) == turn * (up ? 4 : 3) &&
              powers.Player().energy == (up ? 12 : 11),
          "壁垒保留、披风扣血给盾、力量或能量轮初结算错误");
  }
  Fight fatal({{I(319), up}}, {}, 3, 1, {}, 500, 1);
  fatal.Play(I(319));
  fatal.Next();
  Check(fatal.frame.snapshot.outcome == BattleOutcome::Defeat &&
            !fatal.Hero().block,
        "绯红披风致死后不得继续加格挡");

  Fight once({{S(106), up}, {S(116), up}, {S(226), up}}, Deck(10, {I(1)}));
  once.Play(S(106), 0);
  once.Play(S(116));
  once.Play(S(226));
  Check(once.Damage() == (up ? 20 : 15) && once.Player().hand.empty() &&
            once.Player().energy == 7 && once.Hero().block == (up ? 6 : 4),
        "延迟抽牌或回能不应提前到账");
  once.Next();
  Check(once.Player().hand.size() == 5 &&
            once.Player().energy == (up ? 12 : 11) &&
            once.Hero().block == (up ? 6 : 4),
        "下回合额外抽牌、格挡或能量错误");
  once.Next();
  Check(once.Player().hand.size() == 3 && once.Player().energy == 10 &&
            !once.Hero().block,
        "延迟一次的效果不应持续生效");

  Fight played({{S(318), up}, {S(322), up}, {I(1)}, {I(2)}}, {}, 10, 2);
  played.Play(S(318));
  Check(!played.Hero().block, "余像不应触发自身");
  played.Play(S(322));
  Check(played.Hero().block == 1 && !played.Damage() && !played.Damage(1),
        "群蛇形态不应触发自身");
  played.Play(I(1), 0);
  played.Play(I(2));
  Check(played.Hero().block == 8 &&
            played.Damage() + played.Damage(1) == (up ? 18 : 14),
        "出牌订阅应逐张给盾、随机伤害只命中一个敌人");

  // 势不可当按实际获盾事件触发，而非点数；非攻击伤害不吃力量。
  const auto emergency = CardId(CardPool::Colorless, 9);
  Fight armor({{I(323), up}, {I(230)}, {I(226)}, {I(2)}, {I(2)}}, {}, 10, 2);
  armor.Play(I(323));
  Check(armor.Player().energy == 8 && !armor.Damage() && !armor.Damage(1),
        "势不可当安装或费用错误");
  armor.Play(I(230));
  armor.Play(I(226));
  Check(armor.Hero().block == 10 && armor.Hits() == 0 &&
            armor.Damage() + armor.Damage(1) == (up ? 16 : 12),
        "重振精神实际获得两次格挡，应触发两次随机非攻击伤害");
  Fight blocked({{I(323), up}, {emergency}, {I(2)}});
  blocked.Play(I(323));
  blocked.Play(emergency);
  blocked.Play(I(2));
  Check(blocked.Hero().block == 30 && blocked.Damage() == (up ? 8 : 6),
        "被应急按钮阻止的格挡不应触发势不可当");

  Fight blades({{S(232), up}, {S(233), up}}, Deck(7, {I(1)}), 10, 2);
  blades.Play(S(232));
  blades.Play(S(233));
  Check(blades.Player().hand.empty() && blades.Enemy().statuses.empty(),
        "造牌和毒雾应等待下轮");
  blades.Next();
  const int poison = up ? 3 : 2;
  Check(blades.Player().hand.size() == 3 && !blades.Card(kBlade).upgraded &&
            Stacks(blades.Enemy(), kPoisonStatus) == poison &&
            Stacks(blades.Enemy(1), kPoisonStatus) == poison,
        "无尽刀刃应生成普通小刀，毒雾应向全体施毒");
  blades.Play(kBlade, 0);
  blades.Next();
  Check(blades.Player().hand.size() == 3 &&
            Stacks(blades.Enemy(), kPoisonStatus) == 2 * poison - 1,
        "无尽刀刃和毒雾应在后续轮次继续生效");
  for (const auto id : {S(232), S(318)}) {
    Fight innate({{I(1)}}, {{id, up}});
    Check(innate.Player().hand.front().definition == (up ? id : I(1)),
          "只有升级版固有牌应优先入手");
  }
}

/***************************************************************************
  函数名称：CheckDamageAndPoison
  功    能：验证伤害与中毒的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、shield.Play、Check。
 ***************************************************************************/
void CheckDamageAndPoison(bool up) {
  const PrimitiveEffectSpec attack{TargetBinding::IntentTargets,
                                   DealDamageSpec{3}};
  Fight shield({{I(222), up}}, {}, 3, 2, {attack, attack});
  shield.Play(I(222));
  Check(shield.Hero().block == (up ? 16 : 12), "火焰屏障格挡错误");
  shield.Next();
  const int reflect = up ? 12 : 8;
  Check(shield.Hero().hp == 100 && shield.Damage() == reflect &&
            shield.Damage(1) == reflect,
        "火焰屏障应对每段攻击的实际来源反伤，即使攻击被挡住");
  shield.Next();
  Check(shield.Damage() == reflect && shield.Hero().hp == 88,
        "火焰屏障不得跨轮反击");

  Fight blur({{S(213), up}, {I(2)}}, {}, 3, 1, {attack});
  blur.Play(S(213));
  blur.Play(I(2));
  blur.Next();
  Check(blur.Hero().block == (up ? 10 : 7),
        "残影应保留实际剩余格挡而非重发格挡");
  blur.Next();
  Check(!blur.Hero().block, "残影仅跳过一次清盾");

  const PrimitiveEffectSpec armor{TargetBinding::Actor, GainBlockSpec{4}};
  const PrimitiveEffectSpec artifact{TargetBinding::Actor,
                                     ApplyStatusSpec{kArtifactStatus, 2}};
  Fight expose({{I(1)}}, {{S(219), up}}, 3, 2, {armor, artifact});
  expose.Next();
  expose.Play(S(219), 1);
  Check(!expose.Enemy(1).block && !Stacks(expose.Enemy(1), kArtifactStatus) &&
            Stacks(expose.Enemy(1), kVulnerableStatus) == (up ? 3 : 2) &&
            expose.Player().piles.exhaust == 1 && expose.Enemy().block == 4 &&
            Stacks(expose.Enemy(), kArtifactStatus) == 2,
        "暴露须先破盾、移除目标全部人工制品再上易伤，不能影响其他敌人");

  Fight venom({{S(319), up}, {I(2)}}, {{S(101)}, {I(113)}}, 5, 2, {armor});
  venom.Play(S(319));
  venom.Next();
  venom.Play(S(101));
  venom.Play(I(113), 1);
  Check(Stacks(venom.Enemy(), kPoisonStatus) == (up ? 2 : 1) &&
            Stacks(venom.Enemy(1), kPoisonStatus) == (up ? 6 : 3),
        "涂毒须逐段判断实际穿盾和命中对象");

  Fight burst({{S(114)}, {S(313), up}}, {}, 5, 2);
  burst.Play(S(114), 1);
  burst.Play(S(313));
  const int poison = up ? 12 : 9;
  Check(burst.Damage() == poison && burst.Damage(1) == poison + 5 &&
            Stacks(burst.Enemy(), kPoisonStatus) == poison - 1 &&
            Stacks(burst.Enemy(1), kPoisonStatus) == poison + 4,
        "毒性爆发须先施毒，再结算各敌人的完整层数");

  Fight phase({{S(319), up}, {I(1)}}, {}, 10, 1, {}, 6, 100, 30);
  phase.Play(S(319));
  phase.Play(I(1), 0);
  Check(!phase.frame.snapshot.outcome && phase.Enemy().hp == 30 &&
            Stacks(phase.Enemy(), kPoisonStatus) == (up ? 2 : 1),
        "涂毒不能漏掉使敌人转阶段的实际穿盾攻击");

  Fight kill({{I(302), up}}, {}, 3, 1, {}, up ? 12 : 10);
  kill.Play(I(302), 0);
  Check(kill.frame.snapshot.outcome == BattleOutcome::Victory &&
            kill.battle.killReward(kPlayer).maxHp == (up ? 4 : 3),
        "狂宴斩杀末敌未登记永久最大生命奖励");
  Fight miss({{I(302), up}, {I(1)}}, {}, 3, 1, {}, 15);
  miss.Play(I(302), 0);
  miss.Play(I(1), 0);
  Check(miss.frame.snapshot.outcome == BattleOutcome::Victory &&
            !miss.battle.killReward(kPlayer).maxHp,
        "后续攻击击杀不得冒领狂宴奖励");

  // 群蛇形态的补刀发生在狂宴归堆之前，但不是狂宴本身的攻击。
  Fight incidental({{S(322), up}, {I(302), up}}, {}, 10, 1, {}, up ? 13 : 11);
  incidental.Play(S(322));
  incidental.Play(I(302), 0);
  Check(incidental.frame.snapshot.outcome == BattleOutcome::Victory &&
            !incidental.battle.killReward(kPlayer).maxHp,
        "出牌触发的附带伤害不得冒领狂宴斩杀");
}

/***************************************************************************
  函数名称：CheckShadows
  功    能：验证暗影的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、Deck。
 ***************************************************************************/
void CheckShadows(bool up) {
  Fight block({{I(2)}, {S(314), up}, {I(2)}}, Deck(3, {I(2)}));
  block.Play(I(2));
  block.Play(S(314));
  Check(block.Hero().block == 5, "融入暗影不翻倍已有格挡");
  block.Play(I(2));
  Check(block.Hero().block == 15 && block.Player().energy == (up ? 8 : 7),
        "融入暗影费用或新格挡错误");
  block.Next();
  block.Play(I(2));
  Check(block.Hero().block == 5, "格挡翻倍应在本回合结束后失效");

  Fight step({{S(325), up}, {S(315), up}, {I(2)}}, Deck(10, {I(1)}));
  step.Play(S(325));
  const auto retained = step.Card(S(315)).id;
  step.Next();
  Check(step.Player().hand.size() == 5 && Has(step.Player().hand, retained),
        "计划妥当应保留原手牌实例");
  step.Play(S(315));
  Check(step.Player().hand.empty() && step.Player().piles.discard == 5 &&
            step.Player().energy == (up ? 10 : 9),
        "计划妥当不能阻止暗影步主动弃置所有手牌");
  step.Next();
  step.Play(I(1), 0);
  Check(step.Damage() == 12, "暗影步应在下轮翻倍攻击伤害");
  step.Next();
  step.Play(I(1), 0);
  Check(step.Damage() == 18 && step.Player().hand.size() == 4,
        "暗影步不应永久生效，计划妥当应持续留手");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行高级角色相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    for (bool upgraded : {false, true}) {
      CheckCatalog(upgraded);
      CheckUpgradeAndExhaust(upgraded);
      CheckHistoryAndFree(upgraded);
      CheckX(upgraded);
      CheckReplayAndDraw(upgraded);
      CheckPowersAndNextTurn(upgraded);
      CheckDamageAndPoison(upgraded);
      CheckShadows(upgraded);
    }
    std::cout << "[PASS] 45 advanced hero cards, base and upgraded\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
  }
}
