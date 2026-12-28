/***************************************************************************
  文件名称：SilentIroncladCardsTests.cpp
  功    能：验证猎手战士卡牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 CardFight、PotionCatalog 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include "Content/Tests/CardFight.h"

#include <array>

#include "Content/Potions/PotionCatalog.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using namespace cts::content::card_test;

constexpr auto kThrash = I(307), kSleeve = S(228), kSpeedster = S(235),
               kInk = S(306);
constexpr auto kTracking = S(324), kSneaky = S(405), kWraith = S(502);
constexpr PlayerId kAlly{2};

/***************************************************************************
  函数名称：Losses
  功    能：获取损失信息。
  输入参数：frame：当前状态帧；target：实体编号；kind：本次操作的类别。
  返 回 值：数值列表。
  说    明：供猎手战士卡牌相关用例使用。
 ***************************************************************************/
std::vector<int> Losses(const BattleFrame& frame, EntityId target,
                        DamageKind kind) {
  std::vector<int> values;
  for (const auto& event : frame.events) {
    const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
    if (hit && hit->target == target && hit->kind == kind)
      values.push_back(hit->hpLost);
  }
  return values;
}

/***************************************************************************
  类型名称：TestRegistry
  功    能：组织测试注册表的查找药水。
  说    明：继承 Registry，实现 findPotion。
 ***************************************************************************/
struct TestRegistry : Registry {
  /***************************************************************************
    函数名称：findPotion
    功    能：按定义编号查找药水。
    输入参数：id：药水定义编号。
    返 回 值：指向对应药水的借用指针，未找到时返回 nullptr。
    说    明：以 FindPotionBattleDefinition(id) 为依据。
   ***************************************************************************/
  const PotionDefinition* findPotion(PotionDefinitionId id) const override {
    return FindPotionBattleDefinition(id);
  }
};

// 仅敌人意图、生命、启动牌序和启动库存是测试配置；牌效、抽牌、费用均走正式命令。
/***************************************************************************
  类型名称：Table
  功    能：保存表相关的注册表、战斗、状态帧。
  说    明：通过 Seat、Hero、Enemy 提供相关操作。
 ***************************************************************************/
struct Table {
  TestRegistry registry;
  BattleSystem battle{registry};
  BattleFrame frame;
  std::array<ClientSequence, 2> sequences{};

  /***************************************************************************
    函数名称：Table
    功    能：初始化 Table 对象，接收手牌、休息、队友。
    输入参数：hand：当前手牌；rest：休息，默认为 {}；ally：队友，默认为 {}；
              actions：待执行的行为序列，默认为 {}；enemyHp：敌人生命值，默认为 500；
              potions：药水，默认为 {}；enemies：敌人，默认为 2。
    返 回 值：无。
    说    明：处理过程中调用 OrderedDeck、battle.start、Check。
   ***************************************************************************/
  Table(const Deck& hand, const Deck& rest = {}, const Deck& ally = {},
        std::vector<EffectSpec> actions = {}, int enemyHp = 500,
        std::vector<PotionDefinitionId> potions = {}, std::size_t enemies = 2) {
    registry.hero.drawPerTurn = static_cast<std::uint32_t>(hand.size());
    registry.hero.baseEnergy = 15;
    registry.enemy.maxHp = enemyHp;
    registry.actions = std::move(actions);
    BattleSetup setup{
        BattleId{1},
        kSeed,
        {{kPlayer, registry.hero.id, 100, 100, OrderedDeck(hand, rest), {}}},
        std::vector<EnemyDefinitionId>(enemies, registry.enemy.id)};
    setup.players.front().potions = std::move(potions);
    setup.players.front().potionCapacity =
        static_cast<std::uint32_t>(setup.players.front().potions.size());
    if (!ally.empty())
      setup.players.push_back({kAlly, registry.hero.id, 100, 100, ally, {}});
    auto start = battle.start(setup);
    Check(!start.error && !start.update.stopped && start.update.frame,
          "正式开战失败");
    frame = std::move(*start.update.frame);
  }

  /***************************************************************************
    函数名称：Seat
    功    能：获取席位信息。
    输入参数：seat：当前席位，默认为 0。
    返 回 值：玩家视图的引用。
    说    明：以 frame.snapshot.players.at(seat) 为依据。
   ***************************************************************************/
  const PlayerView& Seat(std::size_t seat = 0) const {
    return frame.snapshot.players.at(seat);
  }
  /***************************************************************************
    函数名称：Hero
    功    能：获取角色信息。
    输入参数：seat：当前席位，默认为 0。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 Seat(seat).combatant 为依据。
   ***************************************************************************/
  const CombatantView& Hero(std::size_t seat = 0) const {
    return Seat(seat).combatant;
  }
  /***************************************************************************
    函数名称：Enemy
    功    能：获取敌人信息。
    输入参数：i：数量参数，默认为 0。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 frame.snapshot.enemies.at(i).combatant 为依据。
   ***************************************************************************/
  const CombatantView& Enemy(std::size_t i = 0) const {
    return frame.snapshot.enemies.at(i).combatant;
  }
  /***************************************************************************
    函数名称：Card
    功    能：获取牌信息。
    输入参数：id：卡牌定义编号；seat：当前席位，默认为 0。
    返 回 值：供界面读取的卡牌视图。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  CardView Card(CardDefinitionId id, std::size_t seat = 0) const {
    for (const auto& card : Seat(seat).hand)
      if (card.definition == id) return card;
    throw std::runtime_error("手牌缺少牌 " +
                             std::to_string(static_cast<unsigned>(id)));
  }
  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：command：待提交的战斗操作；seat：当前席位，默认为 0；expected：预期结果，
              默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 Seat、battle.submit、Check。
   ***************************************************************************/
  void Submit(BattleCommand command, std::size_t seat = 0,
              CommandState expected = CommandState::Resolved) {
    const auto actor = Seat(seat).player;
    const auto seq = ++sequences.at(seat);
    auto update = battle.submit(
        actor,
        {frame.snapshot.stamp, actor, CommandId{seq}, seq, std::move(command)});
    Check(!update.stopped && update.frame && !update.results.empty() &&
              update.results.front().state == expected,
          "正式命令未得到预期回执");
    frame = std::move(*update.frame);
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：definition：卡牌定义编号；target：效果作用的目标，默认为 -1；seat：当前席位，默认为 0；
              expected：预期结果，默认为 CommandState::Resolved。
    返 回 值：无。
    说    明：处理过程中调用 Enemy、Submit、Card。
   ***************************************************************************/
  void Play(CardDefinitionId definition, int target = -1, std::size_t seat = 0,
            CommandState expected = CommandState::Resolved) {
    std::vector<EntityId> targets;
    if (target >= 0)
      targets.push_back(Enemy(static_cast<std::size_t>(target)).id);
    Submit(PlayCardCommand{Card(definition, seat).id, std::move(targets)}, seat,
           expected);
  }
  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 Submit、Check。
   ***************************************************************************/
  void Next() {
    const auto round = frame.snapshot.stamp.round;
    const auto count = frame.snapshot.players.size();
    for (std::size_t i = 0; i < count; ++i) Submit(EndTurnCommand{}, i);
    Check(frame.snapshot.stamp.round == round + 1, "正式战斗未进入下一轮");
  }
};

/***************************************************************************
  函数名称：CheckThrash
  功    能：验证猛击的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、game.Card、game.Enemy。
 ***************************************************************************/
void CheckThrash(bool up) {
  const int base = up ? 6 : 4;
  Fight game({{kThrash, up}, {I(113), true}, {I(228)}, {I(2)}});
  const auto inst = game.Card(kThrash).id;
  const auto food = game.Card(I(113)).id;
  const auto enemy = game.Enemy().id;
  game.Play(I(228));
  game.Play(kThrash, 0);
  Check(Losses(game.frame, enemy, DamageKind::Attack) ==
                std::vector<int>{base, base} &&
            Has(game.battle.pileCards(kPlayer, CardZone::Exhaust), food) &&
            game.Hero().block == 3,
        "痛殴先两段命中，再触发实际消耗；技能不能被选中");
  bool exhausted = false;
  int before = 0;
  for (const auto& event : game.frame.events) {
    if (const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
        hit && hit->kind == DamageKind::Attack && !exhausted)
      ++before;
    if (const auto* move = std::get_if<CardMovedEvent>(&event.data);
        move && move->to == CardZone::Exhaust && move->card.id == food)
      exhausted = true;
  }
  Check(exhausted && before == 2, "实际消耗事件必须在两段之后");
  game.Next();
  Check(game.Card(kThrash).id == inst, "痛殴应保留原实例");
  game.Play(kThrash, 0);
  Check(Losses(game.frame, enemy, DamageKind::Attack) ==
            std::vector<int>{base + 7, base + 7},
        "只记升级攻击首段的静态值，不合计多段；没有候选也能打出");

  Fight copies({{kThrash, up}, {kThrash, up}});
  const auto ids = copies.Player().hand;
  copies.Play(kThrash, 0);
  Check(Has(copies.battle.pileCards(kPlayer, CardZone::Exhaust), ids[1].id),
        "只能消耗另一手牌实例，不得消耗本次结算实例");
  copies.Next();
  copies.Play(kThrash, 0);
  Check(Losses(copies.frame, copies.Enemy().id, DamageKind::Attack) ==
            std::vector<int>{2 * base, 2 * base},
        "同名攻击也按静态首段增加");

  Fight isolated({{kThrash, up}, {I(113), true}}, {{kThrash, up}});
  const auto grown = isolated.Card(kThrash).id;
  isolated.Play(kThrash, 0);
  isolated.Next();
  const auto fresh =
      std::find_if(isolated.Player().hand.begin(), isolated.Player().hand.end(),
                   [&](const auto& card) {
                     return card.definition == kThrash && card.id != grown;
                   });
  Check(fresh != isolated.Player().hand.end(), "应抽到第二张痛殴");
  isolated.Submit(PlayCardCommand{fresh->id, {isolated.Enemy().id}},
                  "打出未成长的痛殴");
  Check(Losses(isolated.frame, isolated.Enemy().id, DamageKind::Attack) ==
            std::vector<int>{base, base},
        "同名实例不能共享成长");
  isolated.Next();
  isolated.Play(kThrash, 0);
  Check(Losses(isolated.frame, isolated.Enemy().id, DamageKind::Attack) ==
            std::vector<int>{2 * base, 2 * base},
        "被消耗牌的已有成长不得转移");

  Fight dynamic({{kThrash, up}, {I(102)}});
  const auto dynamicId = dynamic.Card(I(102)).id;
  dynamic.Play(kThrash, 0);
  Check(Has(dynamic.battle.pileCards(kPlayer, CardZone::Exhaust), dynamicId),
        "纯动态攻击仍可消耗");
  dynamic.Next();
  dynamic.Play(kThrash, 0);
  Check(Losses(dynamic.frame, dynamic.Enemy().id, DamageKind::Attack) ==
            std::vector<int>{base, base},
        "纯动态攻击不贡献静态增长");
}

/***************************************************************************
  函数名称：CheckSleeve
  功    能：验证袖口的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、Check、game.Submit。
 ***************************************************************************/
void CheckSleeve(bool up) {
  Fight game({{kSleeve, up}, {kSleeve, up}});
  const auto played = game.Player().hand[0].id,
             untouched = game.Player().hand[1].id;
  for (int cost : {2, 1, 0, 0}) {
    const auto& hand = game.Player().hand;
    const auto find = [&](CardInstanceId id) {
      return std::find_if(hand.begin(), hand.end(),
                          [=](const auto& c) { return c.id == id; });
    };
    Check(find(played) != hand.end() && find(played)->energyCost == cost &&
              find(untouched) != hand.end() && find(untouched)->energyCost == 2,
          "袖里乾坤仅该实例逐次减费并保持 0 下限");
    game.Submit(PlayCardCommand{played, {}}, "打出确定的袖里乾坤实例");
    Check(game.Player().energy == 10 - cost &&
              game.Player().hand.size() == (up ? 5 : 4),
          "应按当前费用支付，并生成正确数量的小刀");
    for (int i = 0; i != (up ? 4 : 3); ++i) game.Play(kBlade, 0);
    game.Next();
  }
}

/***************************************************************************
  函数名称：CheckSpeedster
  功    能：验证速行者的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 FindCardInfo、Check、info->CanPlayForm。
 ***************************************************************************/
void CheckSpeedster(bool up) {
  const auto* info = FindCardInfo(kSpeedster);
  Check(info && info->CanPlayForm(up) &&
            (up ? info->playable->upgraded->innate
                : info->playable->base.innate) == up,
        "速行者仅升级固有");
  Fight innate({{I(2)}}, {{kSpeedster, up}});
  Check(innate.Player().hand.front().definition == (up ? kSpeedster : I(2)),
        "验证初始固有排序");

  Fight game({{kSpeedster, up}, {S(111)}, {S(113)}}, {{I(2)}, {I(2)}}, 10, 2);
  game.Play(kSpeedster);
  game.Play(S(113));
  Check(game.Damage() == 0 && game.Damage(1) == 0, "造入手牌不是实抽");
  game.Play(S(111));
  for (int i = 0; i < 2; ++i)
    Check(Losses(game.frame, game.Enemy(i).id, DamageKind::NonAttack) ==
              std::vector<int>{2, 2},
          "玩家行动时每实际抽一张触发一次非攻击群伤");
  game.Next();
  Check(game.Damage() == 4 && game.Damage(1) == 4, "下一轮准备/补牌不生效");

  Deck full{{kSpeedster, up}, {S(111)}, {S(113), true}};
  full.resize(10, {I(2)});
  Fight limited(full, {{I(2)}, {I(1)}}, 10, 2);
  limited.Play(kSpeedster);
  limited.Play(S(113));
  limited.Play(S(111));
  Check(limited.Player().hand.size() == 10 && limited.Damage() == 2 &&
            limited.Damage(1) == 2,
        "抽两张但只有一格手牌时只造成一次群伤");
  std::vector<CardInstanceId> overflow;
  std::size_t drawn = 0;
  for (const auto& event : limited.frame.events) {
    if (const auto* move = std::get_if<CardMovedEvent>(&event.data);
        move && move->player == kPlayer && move->from == CardZone::Draw &&
        move->to == CardZone::Discard) {
      overflow.push_back(move->card.id);
      Check(move->card.definition == I(1), "只将第二张堆顶牌分流到弃牌堆");
    }
    if (std::holds_alternative<CardDrawnEvent>(event.data)) ++drawn;
    Check(!std::holds_alternative<PileReshuffledEvent>(event.data),
          "溢出不应触发洗牌");
  }
  Check(drawn == 1 && overflow.size() == 1 &&
            Has(limited.battle.pileCards(kPlayer, CardZone::Discard),
                overflow.front()) &&
            limited.battle.pileCards(kPlayer, CardZone::Draw).empty(),
        "公开战斗帧应只记录一次实抽及一次实际溢出移牌");

  Table team({{kSpeedster, up}, {I(2)}, {I(2)}}, {},
             {{S(111)}, {I(2)}, {I(2)}});
  team.Play(kSpeedster);
  team.Play(I(2), -1, 1);
  team.Play(S(111), -1, 1);
  Check(team.Enemy().hp == 500, "队友的实际抽牌不能触发速行者");
}

/***************************************************************************
  函数名称：CheckInk
  功    能：验证墨水的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、game.Play、game.Player。
 ***************************************************************************/
void CheckInk(bool up) {
  Fight game({{kInk, up}, {S(320)}, {kBlade}, {S(310)}}, {}, 10, 2);
  game.Play(kInk);
  const auto& hand = game.Player().hand;
  const auto inky = std::count_if(hand.begin(), hand.end(), [](const auto& c) {
    return c.definition == kBlade && c.inky && !c.upgraded;
  });
  Check(inky == (up ? 3 : 2) && !game.Card(kBlade).inky,
        "墨影仅赋予此效果生成的普通小刀");
  game.Play(kBlade, 0);
  Check(game.Damage() == 4 && !Stacks(game.Enemy(), kWeakStatus),
        "普通小刀不得继承墨影");
  game.Play(S(320));
  game.Play(kBlade);
  for (int i = 0; i < 2; ++i) {
    const auto target = game.Enemy(i).id;
    auto hit = game.frame.events.end(), weak = game.frame.events.end();
    for (auto it = game.frame.events.begin(); it != game.frame.events.end();
         ++it) {
      if (const auto* damage = std::get_if<DamageAppliedEvent>(&it->data);
          damage && damage->target == target &&
          damage->kind == DamageKind::Attack)
        hit = it;
      if (const auto* status = std::get_if<StatusChangedEvent>(&it->data);
          status && status->target == target && status->status == kWeakStatus)
        weak = it;
    }
    Check(hit < weak && weak != game.frame.events.end() &&
              Stacks(game.Enemy(i), kWeakStatus) == 1,
          "墨影应在刀扇命中的每个敌人各自受击后施加 1 虚弱");
  }
  game.Play(S(310), 0);
  Check(Stacks(game.Enemy(), kWeakStatus) == 2 &&
            Stacks(game.Enemy(1), kWeakStatus) == 2,
        "消耗区自动打出仍保留墨影，但普通小刀不施加虚弱");

  Fight copies({{kInk, up}, {I(231)}, {I(1)}, {I(1)}});
  copies.Play(I(231));
  copies.Play(kInk);
  copies.Play(I(1), 0);
  copies.Play(I(1), 0);
  const auto source = copies.Card(kBlade).id;
  copies.Play(kBlade, 0);
  const auto knives = std::count_if(
      copies.Player().hand.begin(), copies.Player().hand.end(),
      [&](const auto& card) {
        return card.definition == kBlade && card.inky && card.id != source;
      });
  Check(knives == (up ? 3 : 2) &&
            Has(copies.battle.pileCards(kPlayer, CardZone::Exhaust), source),
        "复制墨影小刀保留修饰，但必须生成独立实例");
}

/***************************************************************************
  函数名称：CheckTracking
  功    能：验证跟踪的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、I、table.Play。
 ***************************************************************************/
void CheckTracking(bool up) {
  Table table({{kTracking, up}, {S(109)}, {I(1)}, {I(1)}}, {}, {{I(1)}});
  table.Play(S(109), 0);
  const auto energy = table.Seat().energy;
  table.Play(kTracking);
  Check(energy - table.Seat().energy == (up ? 1 : 2), "跟踪升级只改费用");
  table.Play(I(1), 0, 1);
  Check(Losses(table.frame, table.Enemy().id, DamageKind::Attack) ==
            std::vector<int>{6},
        "跟踪不能增强队友伤害");
  table.Play(I(1), 1);
  Check(Losses(table.frame, table.Enemy(1).id, DamageKind::Attack) ==
            std::vector<int>{6},
        "非虚弱目标不受跟踪影响");
  table.Play(I(1), 0);
  Check(Losses(table.frame, table.Enemy().id, DamageKind::Attack) ==
            std::vector<int>{9},
        "只有拥有者对虚弱敌人的攻击伤害提高 50% ");
}

/***************************************************************************
  函数名称：CheckSneaky
  功    能：验证潜行的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、shields.Play。
 ***************************************************************************/
void CheckSneaky(bool up) {
  const int block = up ? 2 : 1;
  const PrimitiveEffectSpec armor{TargetBinding::Actor, GainBlockSpec{40}};
  const PrimitiveEffectSpec attack{TargetBinding::IntentTargets,
                                   DealDamageSpec{3}};
  Table shields({{kSneaky, up}, {I(1)}, {I(2)}, {I(2)}}, {}, {{S(101)}},
                {armor, attack});
  shields.Play(kSneaky);
  Check(shields.Seat().energy == 13 && shields.Hero().block == 0,
        "手动打出鬼祟应支付 2 能量且不立即加盾");
  shields.Next();
  Check(shields.Hero().block == 0, "敌方攻击不能触发鬼祟");
  shields.Play(I(1), 0);
  Check(shields.Hero().block == 0, "本人的攻击不能触发鬼祟");
  shields.Play(S(101), -1, 1);
  Check(shields.Hero().block == 4 * block && shields.Hero(1).block == 0 &&
            shields.Enemy().hp == 500 && shields.Enemy(1).hp == 500,
        "队友两段群攻全挡：每段每敌给拥有者独立加盾");

  Table sly({{kSneaky, up}, {S(4)}}, {}, {{I(1), true}}, {}, 8);
  const auto sneaky = sly.Card(kSneaky).id;
  sly.Play(S(4), -1, 0, CommandState::WaitingForInput);
  const auto& choice = sly.frame.snapshot.pendingChoice.value();
  sly.Submit(ChooseCardsCommand{choice.request, {sneaky}});
  Check(sly.Seat().energy == 14 &&
            !Has(sly.battle.pileCards(kPlayer, CardZone::Discard), sneaky),
        "主动弃置奇巧能力应免费打出并退场");
  sly.Play(I(1), 0, 1);
  Check(sly.Enemy().hp == 0 && sly.Hero().block == 8 + block,
        "击杀段也应向拥有者给盾");
}

/***************************************************************************
  函数名称：CheckWraith
  功    能：验证幽灵的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、game.Play、Check。
 ***************************************************************************/
void CheckWraith(bool up) {
  const int layers = up ? 3 : 2;
  const auto potion =
      PotionDefinitionId{static_cast<std::uint32_t>(PotionId::GhostInAJar)};
  const PrimitiveEffectSpec attack{TargetBinding::IntentTargets,
                                   DealDamageSpec{8}};
  Table game({{kWraith, up}, {I(216)}, {I(2)}}, {}, {}, {attack, attack}, 500,
             {potion}, 1);
  game.Play(kWraith);
  Check(game.Seat().energy == 12 &&
            Stacks(game.Hero(), kCardIntangibleStatus) == layers &&
            !Stacks(game.Hero(), kIntangibleStatus) &&
            !Stacks(game.Hero(), kDexterityStatus),
        "幽魂形态应安装独立的卡牌无实体，打出当轮不立即失敏");
  game.Play(I(216));
  Check(Losses(game.frame, game.Hero().id, DamageKind::HpCost) ==
            std::vector<int>{3},
        "幽魂形态不裁剪付血");
  game.Play(I(2));
  game.Next();
  Check(Losses(game.frame, game.Hero().id, DamageKind::Attack) ==
                std::vector<int>{1, 1} &&
            Stacks(game.Hero(), kCardIntangibleStatus) == layers - 1 &&
            Stacks(game.Hero(), kDexterityStatus) == -1,
        "逐段限伤，轮初各减一层、失一点敏捷");
  game.Submit(UsePotionCommand{potion, {}});
  game.Play(I(216));
  Check(Losses(game.frame, game.Hero().id, DamageKind::HpCost) ==
            std::vector<int>{1},
        "罐装幽灵仍能限制付血，与卡牌状态可同时存在");
  for (int elapsed = 2; elapsed <= layers + 1; ++elapsed) {
    game.Next();
    Check(!Stacks(game.Hero(), kIntangibleStatus) &&
              Stacks(game.Hero(), kCardIntangibleStatus) ==
                  std::max(0, layers - elapsed) &&
              Stacks(game.Hero(), kDexterityStatus) == -elapsed &&
              Losses(game.frame, game.Hero().id, DamageKind::Attack) ==
                  (elapsed <= layers ? std::vector<int>{1, 1}
                                     : std::vector<int>{8, 8}),
          "卡牌无实体独立耗尽；失敏持续整场且不受药水影响");
  }

  const PrimitiveEffectSpec poison{TargetBinding::IntentTargets,
                                   ApplyStatusSpec{kPoisonStatus, 5}};
  Fight toxic({{kWraith, up}}, {}, 3, 1, {poison});
  toxic.Play(kWraith);
  toxic.Next();
  Check(Losses(toxic.frame, toxic.Hero().id, DamageKind::Poison) ==
                std::vector<int>{1} &&
            Stacks(toxic.Hero(), kPoisonStatus) == 4,
        "中毒是绕盾伤害：限伤但正常消减毒层");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行猎手战士卡牌相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    for (bool up : {false, true}) {
      CheckThrash(up);
      CheckSleeve(up);
      CheckSpeedster(up);
      CheckInk(up);
      CheckTracking(up);
      CheckSneaky(up);
      CheckWraith(up);
    }
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
