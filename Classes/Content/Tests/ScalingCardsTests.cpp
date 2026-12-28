/***************************************************************************
  文件名称：ScalingCardsTests.cpp
  功    能：验证缩放卡牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 CardFight、CardCostSystem、BattleState 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include "Content/Tests/CardFight.h"

#include <array>

#include "Battle/Systems/CardCostSystem.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::content::card_test;
using namespace cts::battle;
using namespace cts::content;
constexpr PlayerId kAlly{2};
constexpr auto kRampage = I(209), kMidnight = I(404), kCorruption = I(502);
constexpr auto kEcho = S(203), kAccuracy = S(230), kPhantom = S(234);

/***************************************************************************
  函数名称：InHand
  功    能：取得中的手牌。
  输入参数：seat：当前席位；id：卡牌定义编号。
  返 回 值：供界面读取的卡牌视图。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
CardView InHand(const PlayerView& seat, CardDefinitionId id) {
  for (const auto& card : seat.hand)
    if (card.definition == id) return card;
  throw std::runtime_error("手牌中未找到预期定义");
}

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 FindCardInfo、Check、info->CanPlayForm。
 ***************************************************************************/
void CheckCatalog(bool up) {
  /***************************************************************************
    类型名称：Expected
    功    能：保存预期相关的编号、费用、类别。
    说    明：包含 id、cost、kind、domain、text 字段。
   ***************************************************************************/
  struct Expected {
    CardDefinitionId id;
    int cost;
    CardClass kind;
    TargetDomain domain;
    std::string text;
  };
  const std::array<Expected, 6> expected{{
      {kRampage, 1, CardClass::Attack, TargetDomain::LivingEnemies,
       up ? "伤害增加10点" : "伤害增加5点"},
      {kMidnight, 12, CardClass::Attack, TargetDomain::LivingEnemies,
       up ? "72点伤害" : "60点伤害"},
      {kCorruption, up ? 2 : 3, CardClass::Power, TargetDomain::None,
       "非X费技能牌变为0费"},
      {kEcho, 1, CardClass::Attack, TargetDomain::None,
       up ? "13点伤害" : "10点伤害"},
      {kAccuracy, 1, CardClass::Power, TargetDomain::None,
       up ? "6点伤害" : "4点伤害"},
      {kPhantom, 1, CardClass::Power, TargetDomain::None,
       up ? "12点伤害" : "9点伤害"},
  }};
  for (const auto& item : expected) {
    const auto* info = FindCardInfo(item.id);
    Check(info && info->CanPlayForm(up), "目录缺少正式形态");
    const auto& form = up ? *info->playable->upgraded : info->playable->base;
    const auto text = DescribeCard(item.id, up);
    Check(
        form.energyCost == item.cost && !form.xCost && !form.exhaustOnPlay &&
            !form.unplayable && form.cardClass == item.kind &&
            form.playTargets.domain == item.domain &&
            form.playTargets.minCount == (item.domain != TargetDomain::None) &&
            form.playTargets.maxCount == form.playTargets.minCount &&
            form.reduction == (item.id == kMidnight
                                   ? CostReduction::TeamExhausted
                                   : CostReduction::None) &&
            info->multiplayerOnly == (item.id == kMidnight) &&
            form.effects.size() == 1 &&
            text.find(item.text) != std::string::npos &&
            DescribeCardChoice(item.id, up).empty(),
        std::string(info->name) + "：形态或文本不匹配：" + text);
  }
  Check(DescribeCard(kMidnight, up).find("全队每消耗") != std::string::npos &&
            DescribeCard(kPhantom, up).find("第一张") != std::string::npos &&
            DescribeCard(kPhantom, up).find("保留") != std::string::npos &&
            DescribeCard(kEcho, up).find("食尸鬼假死，就重复1次群攻。") !=
                std::string::npos &&
            DescribeCard(kCorruption, up).find("将其消耗") != std::string::npos,
        "正式卡面必须包含限制及附带机制");
}

/***************************************************************************
  函数名称：CheckRampage
  功    能：验证狂暴的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 game.Player、game.Enemy、game.Submit。
 ***************************************************************************/
void CheckRampage(bool up) {
  Fight game({{kRampage, up}, {kRampage, up}});
  const auto first = game.Player().hand[0].id;
  const auto second = game.Player().hand[1].id;
  const auto enemy = game.Enemy().id;
  game.Submit(PlayCardCommand{first, {}}, "暴走漏选目标",
              CommandState::Rejected);
  game.Submit(PlayCardCommand{first, {enemy}}, "首次暴走");
  Check(game.Hits() == 1 && game.Damage() == 10 && game.Player().energy == 9,
        "非法尝试不能增长；首次暴走只命中一次");
  game.Submit(PlayCardCommand{second, {enemy}}, "另一副本的首次暴走");
  Check(game.Damage() == 20, "不同副本不能互相增长");
  game.Next();
  Check(Has(game.Player().hand, first) && Has(game.Player().hand, second),
        "洗回原实例");
  const int growth = up ? 10 : 5;
  game.Submit(PlayCardCommand{first, {enemy}}, "洗回后再次暴走");
  Check(game.Damage() == 30 + growth && game.Player().energy == 9,
        "增长须随实例跨轮，费用不变");
  game.Next();
  game.Submit(PlayCardCommand{first, {enemy}}, "第三次暴走");
  game.Submit(PlayCardCommand{second, {enemy}}, "第二副本仍独立增长");
  Check(game.Damage() == 50 + 4 * growth, "每次只增加一次该实例的伤害");
}

// 双席均走正式命令和快照，不直接写历史计数。初始两副牌均抽满，无洗牌顺序依赖。
/***************************************************************************
  类型名称：TeamFight
  功    能：保存队伍战斗相关的注册表、战斗、状态帧。
  说    明：通过 Seat、Card、Submit 提供相关操作。
 ***************************************************************************/
struct TeamFight {
  Registry registry;
  BattleSystem battle{registry};
  BattleFrame frame;
  std::array<ClientSequence, 2> sequences{};

  /***************************************************************************
    函数名称：TeamFight
    功    能：初始化 TeamFight 对象，接收牌组、队友、能量。
    输入参数：deck：玩家永久牌组；ally：队友；energy：能量，默认为 11；draw：抽牌，默认为 10。
    返 回 值：无。
    说    明：处理过程中调用 battle.start、Check。
   ***************************************************************************/
  TeamFight(const Deck& deck, const Deck& ally, int energy = 11,
            std::size_t draw = 10) {
    registry.hero.baseEnergy = energy;
    registry.hero.drawPerTurn = static_cast<std::uint32_t>(draw);
    auto start = battle.start({BattleId{1},
                               kSeed,
                               {{kPlayer, registry.hero.id, 100, 100, deck, {}},
                                {kAlly, registry.hero.id, 100, 100, ally, {}}},
                               {registry.enemy.id}});
    Check(!start.error && !start.update.stopped && start.update.frame,
          "双席战斗装配失败");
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
    函数名称：Card
    功    能：获取牌信息。
    输入参数：id：卡牌定义编号；seat：当前席位，默认为 0。
    返 回 值：供界面读取的卡牌视图。
    说    明：处理过程中调用 InHand、Seat。
   ***************************************************************************/
  CardView Card(CardDefinitionId id, std::size_t seat = 0) const {
    return InHand(Seat(seat), id);
  }
  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：seat：当前席位；command：待提交的战斗操作；error：错误信息的输出位置，
              默认为 CommandError::None。
    返 回 值：无。
    说    明：处理过程中调用 Seat、battle.submit、Check。
   ***************************************************************************/
  void Submit(std::size_t seat, BattleCommand command,
              CommandError error = CommandError::None) {
    const auto actor = Seat(seat).player;
    const auto sequence = ++sequences.at(seat);
    auto result =
        battle.submit(actor, {frame.snapshot.stamp, actor, CommandId{sequence},
                              sequence, std::move(command)});
    Check(!result.stopped && !result.results.empty() &&
              result.results[0].error == error,
          "双席命令回执错误");
    if (error != CommandError::None) {
      Check(result.results[0].state == CommandState::Rejected && !result.frame,
            "拒绝须无损");
    } else {
      Check(result.results[0].state == CommandState::Resolved && result.frame,
            "双席命令缺少帧");
      frame = std::move(*result.frame);
    }
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：seat：当前席位；id：卡牌定义编号；attack：是否当前攻击，默认为 false；
              error：错误信息的输出位置，默认为 CommandError::None。
    返 回 值：无。
    说    明：处理过程中调用 Submit、Card。
   ***************************************************************************/
  void Play(std::size_t seat, CardDefinitionId id, bool attack = false,
            CommandError error = CommandError::None) {
    std::vector<EntityId> targets;
    if (attack) targets.push_back(frame.snapshot.enemies.at(0).combatant.id);
    Submit(seat, PlayCardCommand{Card(id, seat).id, std::move(targets)}, error);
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
    Submit(0, EndTurnCommand{});
    Submit(1, EndTurnCommand{});
    Check(frame.snapshot.stamp.round == round + 1, "双席未进入下一回合");
  }
};

/***************************************************************************
  函数名称：CheckMidnight
  功    能：验证午夜的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、Check、game.Card。
 ***************************************************************************/
void CheckMidnight(bool up) {
  TeamFight game({{kMidnight, up}, {I(2)}, {kBlade}}, {{I(2)}, {kBlade}});
  Check(game.Card(kMidnight).energyCost == 12, "零消耗时午夜应报12费");
  game.Play(0, kMidnight, true, CommandError::InsufficientEnergy);
  game.Play(0, I(2));
  game.Play(1, I(2));
  Check(game.Card(kMidnight).energyCost == 12 && game.Seat().energy == 10,
        "正常出牌进入弃牌堆不是消耗");
  game.Play(1, kBlade, true);
  Check(game.Card(kMidnight).energyCost == 11, "队友真实消耗也要降费");
  game.Play(0, kBlade, true);
  Check(game.Card(kMidnight).energyCost == 10, "本人真实消耗也要降费");
  game.Next();
  Check(game.Card(kMidnight).energyCost == 10, "全队消耗不随轮次清零");
  game.Play(0, kMidnight, true);
  Check(
      game.Seat().energy == 1 && game.frame.snapshot.enemies[0].combatant.hp ==
                                     500 - 8 - (up ? 72 : 60),
      "午夜必须按实时报价支付并使用对应伤害");
  const auto paid = std::find_if(
      game.frame.events.begin(), game.frame.events.end(),
      [](const auto& event) {
        const auto* play = std::get_if<CardPlayedEvent>(&event.data);
        return play && play->card.definition == kMidnight &&
               play->card.energyCost == 10;
      });
  Check(paid != game.frame.events.end(), "出牌事件保留支付费用");

  const auto enlightenment = CardId(CardPool::Colorless, 22);
  TeamFight capped({{kMidnight, up}, {enlightenment, true}},
                   {{kBlade}, {kBlade}});
  capped.Play(1, kBlade, true);
  capped.Play(0, enlightenment);
  Check(capped.Card(kMidnight).energyCost == 1,
        "封顶前的消耗不能从封顶价再减一次");
  capped.Next();
  Check(capped.Card(kMidnight).energyCost == 1, "本场封顶须保留全队消耗基线");
  capped.Play(1, kBlade, true);
  Check(capped.Card(kMidnight).energyCost == 0, "封顶后新发生的消耗应继续降费");

  TeamFight floor({{kMidnight, up}}, Deck(13, {kBlade}));
  for (int i = 0; i < 10; ++i) floor.Play(1, kBlade, true);
  floor.Next();
  for (int i = 0; i < 3; ++i) floor.Play(1, kBlade, true);
  Check(floor.Card(kMidnight).energyCost == 0, "午夜费用最低为0");
  floor.Play(0, kMidnight, true);
  Check(floor.Seat().energy == 11, "零费午夜不得扣费");
}

/***************************************************************************
  函数名称：CheckCorruption
  功    能：验证腐化的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、I、S。
 ***************************************************************************/
void CheckCorruption(bool up) {
  const auto unplayable = CardId(CardPool::Ronin, 222);
  const int cost = up ? 2 : 3;
  Fight game({{kCorruption, up}, {I(2)}, {I(1)}, {S(311)}, {I(228)}},
             {{I(2), true}}, cost + 3);
  const auto block = game.Card(I(2)).id, x = game.Card(S(311)).id;
  Check(game.Card(I(2)).energyCost == 1 &&
            game.Card(kCorruption).energyCost == cost,
        "安装前费用不应被修改");
  game.Play(kCorruption);
  Check(game.Player().energy == 3 && game.Card(I(2)).energyCost == 0 &&
            game.Card(I(1)).energyCost == 1 &&
            game.Card(I(228)).energyCost == 1 &&
            game.Card(S(311)).energyCost == 3 && !game.Player().piles.exhaust,
        "腐化只免除非X费技能费用，能力牌安装本身不算消耗");
  game.Play(I(228));
  game.Play(S(311), 0);
  Check(!game.Player().energy && Stacks(game.Enemy(), kWeakStatus) == 2 &&
            Has(game.battle.pileCards(kPlayer, CardZone::Exhaust), x),
        "X仍等于支付前能量并正常支付");
  game.Play(I(2));
  Check(game.Hero().block == 11 && !game.Player().energy &&
            game.Player().piles.exhaust == 2 &&
            Has(game.battle.pileCards(kPlayer, CardZone::Exhaust), block),
        "腐化技能确实结算和消耗，且真正消耗会触发无惧疼痛");
  game.Next();
  const auto next = game.Card(I(2));
  Check(next.id != block && next.upgraded && next.energyCost == 0,
        "后续抽入的技能仍受腐化");
  game.Play(I(2));
  Check(game.Player().energy == cost + 3 &&
            Has(game.battle.pileCards(kPlayer, CardZone::Exhaust), next.id),
        "腐化应跨回合留存并使新技能消耗");

  TeamFight team({{kCorruption, up}, {I(2)}, {unplayable}}, {{I(2)}});
  team.Play(0, kCorruption);
  team.Play(0, unplayable, false, CommandError::InvalidChoice);
  Check(team.Card(I(2)).energyCost == 0 && team.Card(I(2), 1).energyCost == 1,
        "腐化不能修改队友的牌");
  team.Play(1, I(2));
  Check(team.Seat(1).piles.discard == 1 && !team.Seat(1).piles.exhaust,
        "队友也不应被强制消耗");
}

/***************************************************************************
  函数名称：CheckEcho
  功    能：验证回响的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、game.Play、game.Submit。
 ***************************************************************************/
void CheckEcho(bool up) {
  Fight game({{kEcho, up},
              {I(202), true},
              {I(202), true},
              {I(1), true},
              {I(1), true},
              {I(206), true},
              {I(206), true}},
             {}, 20, 4, {}, 55);
  // 1、3 在首轮各被击杀；0 在第二轮被击杀，2 应总共受四段。
  for (int target : {1, 3}) {
    game.Play(I(202), target);
    game.Play(I(1), target);
  }
  game.Play(I(206), 0);
  game.Play(I(206), 0);
  game.Submit(PlayCardCommand{game.Card(kEcho).id, {game.Enemy(2).id}},
              "群攻不能选单体", CommandState::Rejected);
  game.Play(kEcho);
  std::vector<EntityId> order;
  for (const auto& event : game.frame.events) {
    const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
    if (hit && hit->kind == DamageKind::Attack) order.push_back(hit->target);
  }
  const auto a = game.Enemy(0).id, b = game.Enemy(1).id, c = game.Enemy(2).id,
             d = game.Enemy(3).id;
  Check(order == std::vector<EntityId>{a, b, c, d, a, c, c, c} &&
            game.Enemy(2).hp == 55 - 4 * (up ? 13 : 10) &&
            !game.frame.snapshot.outcome && game.Player().energy == 9,
        "每个新击杀加一次完整群攻，且不重复累计旧击杀或再次付费");

  const int slash = up ? 13 : 10;
  Fight ghouls({{I(1), true}, {I(1), true}, {kEcho, up}}, {}, 3, 2, {},
               2 * slash + 1, 100, 0, MonsterMechanic::FeignDeath);
  ghouls.Play(I(1), 0);
  ghouls.Play(I(1), 0);
  ghouls.Play(kEcho);
  Check(ghouls.Hits() == 3 && ghouls.Enemy(1).hp == 1 &&
            ghouls.Enemy().hp == 0 &&
            Stacks(ghouls.Enemy(), kFeigningViewStatus) == 1 &&
            Stacks(ghouls.Enemy(), kUndyingViewStatus) == 1 &&
            std::none_of(ghouls.frame.events.begin(), ghouls.frame.events.end(),
                         [](const auto& event) {
                           return std::holds_alternative<EnemyDiedEvent>(
                               event.data);
                         }),
        "亲手把食尸鬼打入假死须追加一次群攻，但不能算作通用击杀");

  Fight alreadyFeigning({{I(202), true}, {kEcho, up}}, {}, 4, 2, {},
                        2 * slash + 1, 100, 0, MonsterMechanic::FeignDeath);
  alreadyFeigning.Play(I(202), 0);
  alreadyFeigning.Play(kEcho);
  Check(alreadyFeigning.Hits() == 1 && alreadyFeigning.Enemy(1).hp == slash + 1,
        "并非此牌直接打入的食尸鬼假死不能触发回响");

  Fight phase({{kEcho, up}}, {}, 3, 2, {}, slash, 100, 30);
  phase.Play(kEcho);
  Check(phase.frame.snapshot.enemies.at(0).phase == 2 &&
            phase.Enemy().hp == 30 &&
            phase.frame.snapshot.enemies.at(1).phase == 2 &&
            phase.Enemy(1).hp == 30 && phase.Hits() == 2 &&
            !phase.frame.snapshot.outcome,
        "转阶段不能触发回响");
  Fight survive({{kEcho, up}}, {}, 3, 2);
  survive.Play(kEcho);
  Check(survive.Hits() == 2 && survive.Damage(0) == (up ? 13 : 10) &&
            survive.Damage(0) == survive.Damage(1),
        "无击杀时仅扫一次");
}

/***************************************************************************
  函数名称：CheckBlades
  功    能：验证刀刃的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、Deck。
 ***************************************************************************/
void CheckBlades(bool up) {
  const int bonus = up ? 6 : 4, first = up ? 12 : 9;
  Fight game({{kBlade},
              {kAccuracy, up},
              {kAccuracy, up},
              {kPhantom, up},
              {kBlade, true},
              {kBlade},
              {I(1)},
              {S(113)}},
             Deck(8, {I(2)}));
  game.Play(kBlade, 0);
  Check(game.Damage() == 4, "无能力时小刀按基础数值结算");
  game.Play(kAccuracy);
  game.Play(kAccuracy);
  game.Play(kPhantom);
  game.Play(kBlade, 0);
  Check(game.Damage() == 4 + 6 + 2 * bonus,
        "精准可叠加；同轮后装幻影不能重给首刀增伤");
  game.Play(I(1), 0);
  Check(
      game.Damage() == 16 + 2 * bonus && !Stacks(game.Hero(), kStrengthStatus),
      "精准不是力量、不提高其他攻击");
  const auto original = game.Card(kBlade).id;
  game.Play(S(113));
  CardInstanceId generated{};
  for (const auto& card : game.Player().hand) {
    if (card.definition == kBlade && card.id != original) generated = card.id;
  }
  Check(generated != CardInstanceId{}, "斗篷与匕首应生成新小刀");
  game.Next();
  Check(Has(game.Player().hand, original) && Has(game.Player().hand, generated),
        "幻影应保留已有及安装后生成的小刀");
  const auto target = game.Enemy().id;
  game.Submit(PlayCardCommand{generated, {game.Hero().id}}, "小刀错误目标",
              CommandState::Rejected);
  game.Submit(PlayCardCommand{generated, {target}}, "新一轮首次小刀");
  Check(game.Damage() == 20 + 4 * bonus + first,
        "首刀加成每轮重置，非法命令不消耗资格");
  game.Submit(PlayCardCommand{original, {target}}, "新一轮第二张小刀");
  Check(game.Damage() == 24 + 6 * bonus + first &&
            game.Player().piles.exhaust == 4,
        "后续小刀仍受精准但不再吃首刀，且归宿仍是消耗");

  Fight noPhantom({{kAccuracy, up}, {kBlade}}, Deck(2, {I(2)}));
  const auto unretained = noPhantom.Card(kBlade).id;
  noPhantom.Play(kAccuracy);
  noPhantom.Next();
  Check(!Has(noPhantom.Player().hand, unretained) &&
            Has(noPhantom.battle.pileCards(kPlayer, CardZone::Discard),
                unretained),
        "精准本身不提供小刀保留");

  TeamFight ally({{kAccuracy, up}, {kPhantom, up}, {kBlade}}, {{kBlade}});
  ally.Play(0, kAccuracy);
  ally.Play(0, kPhantom);
  ally.Play(1, kBlade, true);
  Check(ally.frame.snapshot.enemies[0].combatant.hp == 496,
        "小刀增益不能作用于队友");
  ally.Play(0, kBlade, true);
  Check(ally.frame.snapshot.enemies[0].combatant.hp == 492 - bonus - first,
        "队友出刀不能消耗本人的首次加成");
}

/***************************************************************************
  函数名称：CheckShivInteractions
  功    能：验证小刀交互的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、trap.Card、trap.Play。
 ***************************************************************************/
void CheckShivInteractions(bool up) {
  const int bonus = up ? 6 : 4, first = up ? 12 : 9;
  Fight trap({{kBlade},
              {kAccuracy, up},
              {kPhantom, up},
              {S(310), up},
              {kMidnight, up}});
  const auto blade = trap.Card(kBlade).id;
  trap.Play(kBlade, 0);
  trap.Play(kAccuracy);
  trap.Play(kPhantom);
  const int damage = (up ? 6 : 4) + bonus;
  trap.Play(S(310), 0);
  const auto exhaust = trap.battle.pileCards(kPlayer, CardZone::Exhaust);
  Check(trap.Damage() == 4 + damage && exhaust.size() == 1 &&
            exhaust[0].id == blade && exhaust[0].upgraded == up &&
            trap.Card(kMidnight).energyCost == 10,
        "刀刃陷阱同轮重打同一小刀，不重给首刀；重新消耗要计入午夜");
  trap.Next();
  trap.Play(S(310), 0);
  Check(trap.Damage() == 4 + 2 * damage + first &&
            trap.Card(kMidnight).energyCost == 9,
        "次轮首次自动打出的小刀应得到首刀增伤");

  Fight fan({{kPhantom, up}, {kAccuracy, up}, {S(320), up}}, {}, 10, 2);
  fan.Play(kPhantom);
  fan.Play(kAccuracy);
  fan.Play(S(320));
  Check(fan.Player().hand.size() == (up ? 5u : 4u), "刀扇立即生成对应数量小刀");
  fan.Submit(PlayCardCommand{fan.Card(kBlade).id, {fan.Enemy(0).id}},
             "刀扇后不得指定目标", CommandState::Rejected);
  fan.Play(kBlade);
  Check(fan.Hits() == 2 && fan.Damage(0) == 4 + bonus + first &&
            fan.Damage(0) == fan.Damage(1),
        "刀扇首刀整张获取一次加成，所有目标共享基础伤害");
  fan.Play(kBlade);
  Check(fan.Hits() == 2 && fan.Damage(0) == 8 + 2 * bonus + first &&
            fan.Damage(0) == fan.Damage(1),
        "刀扇次刀同样群攻，但不再享受首刀加成");
}

/***************************************************************************
  函数名称：CheckInstanceModifiers
  功    能：验证实例修正的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 I、S、Check。
 ***************************************************************************/
void CheckInstanceModifiers() {
  BattleState state;
  state.phase = BattlePhase::PlayerAction;
  auto& player = state.players.emplace_back();
  player.player = kPlayer;
  player.entity = EntityId{1};
  player.hp = player.maxHp = 10;
  player.energy = 3;
  const CardInstanceId affected{1}, native{2};
  state.cardInstances = {{affected, I(2), kPlayer}, {native, S(120), kPlayer}};
  state.cardInstances[1].sly = true;
  player.piles.hand = {affected, native};
  player.lastSelection =
      CardSelectionRecord{CardZone::Hand, std::nullopt, {affected}};
  player.lastDrawn = {affected, affected};
  Registry registry;
  /***************************************************************************
    类型名称：Cost
    功    能：为费用定义类型别名。
    说    明：对应 CardCostSystem，用于测试中的费用。
   ***************************************************************************/
  using Cost = CardCostSystem;
  const ModifyCardsSpec sly{CardSet::LastSelection, CardChange::Sly,
                            ChangeDuration::Turn};
  Check(!Cost::Valid({CardSet::Hand, CardChange::Sly, ChangeDuration::Turn}) &&
            !Cost::Valid({CardSet::LastSelection, CardChange::Sly,
                          ChangeDuration::Battle}) &&
            !Cost::Valid({CardSet::LastSelection, CardChange::Sly,
                          ChangeDuration::Turn, 1}) &&
            Cost::Modify(state, player.entity, sly, registry),
        "临时奇巧只允许最近实际选择、本轮、零参数");
  Check(state.cardInstances[0].slyTurn && !state.cardInstances[0].sly &&
            !state.cardInstances[1].slyTurn,
        "临时奇巧只作用选中实例，不写本场标记");
  Check(
      Cost::Modify(
          state, player.entity,
          {CardSet::LastDrawn, CardChange::CostReduce, ChangeDuration::Turn, 1},
          registry) &&
          state.cardInstances[0].costChanges.size() == 1 &&
          player.lastDrawn == std::vector<CardInstanceId>{affected, affected} &&
          player.lastDrawnBeforeMutation &&
          player.lastDrawnBeforeMutation->size() == 2,
      "同一抽牌链可重复抽到同实例，修饰只加一次但冻结历史仍保留两次");
  CardInstance generated{};
  generated.costChanges.push_back({CardChange::CostFree, ChangeDuration::Turn});
  const auto& x = FindCardInfo(I(214))->playable->base;
  Check(Cost::Quote(player, generated, x) == 0 &&
            Cost::Quote(player, state.cardInstances[0], x) == 3,
        "X费仅认可生成实例显式的本轮免费，不接受普通减费");
  Cost::EndRound(state, kAlly);
  Check(state.cardInstances[0].slyTurn, "队友轮末不清除本人的临时标记");
  Cost::EndRound(state, kPlayer);
  Check(!state.cardInstances[0].slyTurn && state.cardInstances[1].sly,
        "清理只移除本轮奇巧，保留本场奇巧");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行缩放卡牌相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    for (bool upgraded : {false, true}) {
      CheckCatalog(upgraded);
      CheckRampage(upgraded);
      CheckMidnight(upgraded);
      CheckCorruption(upgraded);
      CheckEcho(upgraded);
      CheckBlades(upgraded);
      CheckShivInteractions(upgraded);
    }
    CheckInstanceModifiers();
    std::cout << "[PASS] six scaling cards, base and upgraded\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
