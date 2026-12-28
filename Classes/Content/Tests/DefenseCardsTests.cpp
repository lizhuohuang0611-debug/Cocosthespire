/***************************************************************************
  文件名称：DefenseCardsTests.cpp
  功    能：验证防御卡牌相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 StatusSystem、CardFight、BattleContent 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <array>
#include <limits>

#include "Battle/Systems/StatusSystem.h"
#include "CardFight.h"
#include "Content/BattleContent.h"
#include "Content/Relics/BossRewards.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
using card_test::Check;
using card_test::Deck;
using card_test::I;
using card_test::kSeed;
using card_test::OrderedDeck;
using card_test::S;
using card_test::Stacks;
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
  函数名称：C
  功    能：将局部编号转换为无色牌卡池中的定义编号。
  输入参数：n：卡池内的局部编号。
  返 回 值：对应的卡牌定义编号。
  说    明：使用 CardId 拼接卡池和局部编号。
 ***************************************************************************/
constexpr CardDefinitionId C(std::uint16_t n) {
  return CardId(CardPool::Colorless, n);
}

// 保留共享测试牌序及内容，仅将敌人意图改为同时命中双方。
/***************************************************************************
  类型名称：Registry
  功    能：组织注册表的查找遗物、查找规则。
  说    明：继承 card_test::Registry，实现 findRelic、findRule、plan。
 ***************************************************************************/
struct Registry : card_test::Registry {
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
  /***************************************************************************
    函数名称：plan
    功    能：根据当前战斗信息生成敌人行动计划。
    输入参数：view：待补充的公开视图；未命名参数：由核心提供的随机源。
    返 回 值：包含招式和目标的敌方计划。
    说    明：使用策略接收到的只读信息和随机源，核心负责验证计划。
   ***************************************************************************/
  EnemyPlan plan(const EnemyDecisionView& view,
                 DecisionRandom&) const override {
    EnemyPlan plan{1, EnemyTargetPolicy::Specified, {}, actions};
    for (const auto& player : view.players)
      if (player.hp > 0) plan.preferredTargets.push_back(player.id);
    return plan;
  }
};

// 两席分别按真实命令序号出牌，一起结束回合。
/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的注册表、战斗、状态帧。
  说    明：通过 Player、Hero、Enemy 提供相关操作。
 ***************************************************************************/
struct Fight {
  Registry registry;
  BattleSystem battle{registry};
  BattleFrame frame{};
  std::array<ClientSequence, 2> sequences{};

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收手牌、休息、队友。
    输入参数：hand：当前手牌；rest：休息，默认为 {}；ally：队友，默认为 {}；enemies：敌人，
              默认为 1；actions：待执行的行为序列，默认为 {}；enemyHp：敌人生命值，
              默认为 500；relics：遗物，默认为 {}。
    返 回 值：无。
    说    明：处理过程中调用 BossRelicId、OrderedDeck、battle.start。
   ***************************************************************************/
  Fight(const Deck& hand, const Deck& rest = {}, const Deck& ally = {},
        std::size_t enemies = 1, std::vector<EffectSpec> actions = {},
        int enemyHp = 500, std::vector<RelicDefinitionId> relics = {}) {
    registry.hero.baseEnergy = 16;
    registry.hero.drawPerTurn = static_cast<std::uint32_t>(hand.size());
    const auto eye = BossRelicId(StageBoss::Medusa, 1);
    const auto extra = std::count(relics.begin(), relics.end(), eye);
    registry.actions = std::move(actions);
    registry.enemy.maxHp = enemyHp;
    BattleSetup setup{
        BattleId{1},
        kSeed,
        {{PlayerId{1}, registry.hero.id, 100, 100, OrderedDeck(hand, rest),
          std::move(relics)}},
        std::vector<EnemyDefinitionId>(enemies, registry.enemy.id)};
    if (!ally.empty())
      setup.players.push_back(
          {PlayerId{2}, registry.hero.id, 100, 100, ally, {}});
    auto start = battle.start(setup);
    Check(!start.error && !start.update.stopped && start.update.frame,
          "战斗装配失败：" +
              std::string(FindCardInfo(hand.front().definition)->name));
    frame = std::move(*start.update.frame);
    Check(Player().hand.size() == hand.size() + extra &&
              (ally.empty() || Player(1).hand.size() == ally.size()),
          "初始手牌数量错误");
  }
  /***************************************************************************
    函数名称：Player
    功    能：计算玩家视图中的玩家。
    输入参数：seat：当前席位，默认为 0。
    返 回 值：玩家视图的引用。
    说    明：以 frame.snapshot.players.at(seat) 为依据。
   ***************************************************************************/
  const PlayerView& Player(std::size_t seat = 0) const {
    return frame.snapshot.players.at(seat);
  }
  /***************************************************************************
    函数名称：Hero
    功    能：获取角色信息。
    输入参数：seat：当前席位，默认为 0。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 Player(seat).combatant 为依据。
   ***************************************************************************/
  const CombatantView& Hero(std::size_t seat = 0) const {
    return Player(seat).combatant;
  }
  /***************************************************************************
    函数名称：Enemy
    功    能：获取敌人信息。
    输入参数：index：目标索引，默认为 0。
    返 回 值：参战实体的公开属性的引用。
    说    明：以 frame.snapshot.enemies.at(index).combatant 为依据。
   ***************************************************************************/
  const CombatantView& Enemy(std::size_t index = 0) const {
    return frame.snapshot.enemies.at(index).combatant;
  }
  /***************************************************************************
    函数名称：Damage
    功    能：获取伤害信息。
    输入参数：index：目标索引，默认为 0。
    返 回 值：伤害。
    说    明：以 Enemy(index).maxHp - Enemy(index).hp 为依据。
   ***************************************************************************/
  int Damage(std::size_t index = 0) const {
    return Enemy(index).maxHp - Enemy(index).hp;
  }
  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：seat：当前席位；cmd：战斗命令参数；label：用于定位测试用例的提示文本。
    返 回 值：无。
    说    明：处理过程中调用 Player、battle.submit、Check。
   ***************************************************************************/
  void Submit(std::size_t seat, BattleCommand cmd, const std::string& label) {
    const auto owner = Player(seat).player;
    const auto seq = ++sequences.at(seat);
    auto update = battle.submit(owner, {frame.snapshot.stamp, owner,
                                        CommandId{seq}, seq, std::move(cmd)});
    Check(!update.stopped && update.frame && !update.results.empty() &&
              update.results.front().state == CommandState::Resolved,
          label + "：命令未成功结算");
    frame = std::move(*update.frame);
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：id：卡牌定义编号；target：效果作用的目标，默认为 -1；seat：当前席位，默认为 0。
    返 回 值：无。
    说    明：处理过程中调用 Player、FindCardInfo、Check。
   ***************************************************************************/
  void Play(CardDefinitionId id, int target = -1, std::size_t seat = 0) {
    const auto& hand = Player(seat).hand;
    const auto card =
        std::find_if(hand.begin(), hand.end(),
                     [id](const auto& c) { return c.definition == id; });
    const auto name = std::string(FindCardInfo(id)->name);
    Check(card != hand.end(), "手牌缺少：" + name);
    PlayCardCommand cmd{card->id, {}};
    if (target >= 0)
      cmd.targets.push_back(Enemy(static_cast<std::size_t>(target)).id);
    Submit(seat, cmd, name);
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
    for (std::size_t seat = 0; seat < frame.snapshot.players.size(); ++seat)
      Submit(seat, EndTurnCommand{}, "结束回合");
    Check(frame.snapshot.stamp.round == round + 1, "未进入下一轮");
  }
  /***************************************************************************
    函数名称：PoisonHits
    功    能：取得中毒命中。
    输入参数：target：实体编号。
    返 回 值：数值列表。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  std::vector<int> PoisonHits(EntityId target) const {
    std::vector<int> hits;
    for (const auto& event : frame.events) {
      const auto* hit = std::get_if<DamageAppliedEvent>(&event.data);
      if (hit && hit->kind == DamageKind::Poison && hit->target == target)
        hits.push_back(hit->hpLost);
    }
    return hits;
  }
};

/***************************************************************************
  函数名称：CheckCatalog
  功    能：验证目录的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 expect、I、S。
 ***************************************************************************/
void CheckCatalog(bool up) {
  const auto expect = [up](CardDefinitionId id, int cost,
                           const std::string& keyword) {
    const auto* info = FindCardInfo(id);
    Check(info && info->CanPlayForm(up), "目录缺失防护牌形态");
    const auto& form = up ? *info->playable->upgraded : info->playable->base;
    const auto text = DescribeCard(id, up);
    const bool multiplayer = id == I(405) || id == S(404);
    Check(!form.xCost && form.energyCost == cost && !form.effects.empty() &&
              info->multiplayerOnly == multiplayer &&
              (!multiplayer || !info->IsCharacterReward(false)) &&
              (form.playTargets.domain == TargetDomain::LivingEnemies) ==
                  (id == S(404)) &&
              text.find(keyword) != std::string::npos,
          std::string(info->name) + "：" + text);
  };
  expect(I(218), 1, up ? "7点格挡" : "4点格挡");
  expect(I(227), 1, up ? "50%" : "25%");
  expect(I(234), 1, up ? "6层覆甲" : "4层覆甲");
  expect(I(235), 1, up ? "抽2张牌" : "抽1张牌");
  expect(I(325), up ? 1 : 2, "首次");
  expect(I(405), up ? 0 : 1, "队友");
  expect(S(404), up ? 1 : 2, "其他玩家");
  expect(R(112), 1, up ? "3点敏捷" : "2点敏捷");
  expect(C(33), 0, up ? "7点伤害" : "5点伤害");
  expect(C(61), 3, up ? "12层覆甲" : "9层覆甲");
}

/***************************************************************************
  函数名称：CheckAttackModifiers
  功    能：验证攻击修正的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、colossus.Play、Check。
 ***************************************************************************/
void CheckAttackModifiers(bool up) {
  const PrimitiveEffectSpec attack{TargetBinding::IntentTargets,
                                   DealDamageSpec{13}};
  Fight colossus({{I(218), up}, {I(213), true}}, {}, {}, 2, {attack});
  colossus.Play(I(218));
  const int shield = up ? 7 : 4;
  Check(colossus.Hero().block == shield, "巨像格挡错误");
  colossus.Play(I(213), 0);
  colossus.Next();
  Check(colossus.Hero().hp == 100 + shield - 4 - 13,
        "巨像应实时检查攻击来源的易伤，先减伤再扣盾");
  colossus.Next();
  Check(colossus.Hero().hp == 100 + shield - 17 - 9 - 13,
        "巨像不得延续到易伤的第二轮");

  const PrimitiveEffectSpec weak{TargetBinding::IntentTargets,
                                 ApplyStatusSpec{kWeakStatus, 1}};
  Fight cruelty({{I(227), up}, {I(119)}}, {{I(1), true}, {I(1), true}}, {}, 2,
                {weak});
  cruelty.Play(I(227));
  cruelty.Play(I(119), 1);
  cruelty.Next();
  cruelty.Play(I(1), 0);
  cruelty.Play(I(1), 1);
  Check(cruelty.Damage() == 6 && cruelty.Damage(1) == (up ? 13 : 11) &&
            Stacks(cruelty.Enemy(1), kVulnerableStatus) == 2,
        "残酷应加到易伤倍率，虚弱与易伤仅在最后取整");
}

/***************************************************************************
  函数名称：CheckDuo
  功    能：验证双人的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、S、C。
 ***************************************************************************/
void CheckDuo(bool up) {
  const PrimitiveEffectSpec attack{TargetBinding::IntentTargets,
                                   DealDamageSpec{9}};
  Fight duo({{I(405), up}, {S(404), up}, {I(1)}, {I(216)}}, {},
            {{I(1)}, {I(1)}, {C(33), up}, {S(114)}}, 2, {attack});
  duo.Play(I(405));
  duo.Play(S(404), 1);
  duo.Play(I(1), 1);
  Check(duo.Damage(1) == 6 && duo.Player().energy == (up ? 14 : 12),
        "夹击不能放大自己的攻击");
  duo.Play(I(1), 1, 1);
  duo.Play(I(1), 0, 1);
  duo.Play(C(33), -1, 1);
  duo.Play(S(114), 1, 1);
  const int total = 6 + 12 + (up ? 7 : 5);
  Check(duo.Damage() == 6 && duo.Damage(1) == total,
        "夹击只放大队友对指定目标的攻击，不放大减益伤害");
  duo.Play(I(216));
  duo.Next();
  Check(duo.Hero().hp == 97 - 26 && duo.Hero(1).hp == 100 - 8 &&
            duo.Damage(1) == total + 5,
        "肉盾应分别修正敌人的每段攻击，不能修改付血或毒伤");
  duo.Play(I(1), 1, 1);
  Check(duo.Damage(1) == total + 5 + 6, "夹击标记未在新轮清除");
  duo.Next();
  Check(duo.Hero().hp == 97 - 52 && duo.Hero(1).hp == 100 - 16,
        "肉盾应跨轮持续");
}

/***************************************************************************
  函数名称：CheckBlock
  功    能：验证格挡的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 I、C、S。
 ***************************************************************************/
void CheckBlock(bool up) {
  Fight armor(
      {{I(234), up}, {C(61), up}, {I(318)}, {I(323)}, {I(325), up}, {S(231)}});
  armor.Play(I(234));
  Check(Stacks(armor.Hero(), kPlatingStatus) == (up ? 6 : 4),
        "岩石铠甲覆甲层数错误");
  for (auto id : {C(61), I(318), I(323), I(325), S(231)}) armor.Play(id);
  const int layers = up ? 18 : 13;
  Check(Stacks(armor.Hero(), kPlatingStatus) == layers && !armor.Hero().block &&
            !armor.Player().piles.discard && !armor.Player().piles.exhaust,
        "覆甲应合并且不提前给盾，能力牌应离场");
  int block = 0;
  for (int left = layers; left >= 0; --left) {
    armor.Next();
    block += left;
    const int remaining = std::max(0, left - 1);
    Check(armor.Hero().block == block &&
              Stacks(armor.Hero(), kPlatingStatus) == remaining &&
              armor.Damage() == 6 * (layers - remaining),
          "覆甲应按原层数给非卡牌盾、触发势不可当后减层，减至0停止");
  }

  Fight first({{I(325), up}, {I(319)}, {R(103)}, {I(2)}, {I(2)}},
              {{S(314)}, {I(2)}, {I(2)}, {I(1)}, {I(1)}});
  first.Play(I(325));
  first.Play(I(319));
  first.Play(R(103), 0);
  first.Play(I(2));
  first.Play(I(2));
  Check(first.Hero().block == 15,
        "0点格挡不应消耗坚定不移，每轮只翻倍首次正格挡");
  first.Next();
  Check(first.Hero().block == 7, "绯红披风不属于卡牌直接格挡");
  first.Play(S(314));
  first.Play(I(2));
  first.Play(I(2));
  Check(first.Hero().block == 7 + 20 + 10,
        "坚定不移应每轮重置，并与融入暗影分别相乘");
}

/***************************************************************************
  函数名称：CheckBreath
  功    能：验证吐息的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 R、S、I。
 ***************************************************************************/
void CheckBreath(bool up) {
  Fight f({{R(112), up}, {S(231)}, {S(110)}, {I(2)}},
          {{I(2)}, {I(2)}, {I(2)}, {I(106)}, {I(2)}, {I(2)}});
  f.Play(S(231));
  f.Play(S(110));
  f.Play(R(112));
  const int bonus = up ? 3 : 2;
  Check(f.Player().hand.size() == 3 &&
            Stacks(f.Hero(), kDexterityStatus) == 2 &&
            Stacks(f.Hero(), kTemporaryDexterityStatus) == 2,
        "调节气息应实抽2张且不改写其他敏捷");
  f.Play(I(2));
  Check(f.Hero().block == 9 + bonus, "三种敏捷应独立叠加");
  f.Next();
  f.Play(I(2));
  Check(f.Hero().block == 7 + bonus, "调节气息未跨轮保留或临时敏捷未到期");
  f.Play(I(106), 0);
  f.Play(I(2));
  Check(f.Hero().block == 21 + bonus && Stacks(f.Hero(), kDexterityStatus) == 2,
        "应在攻击牌自身给盾前失去调节气息，不扣永久敏捷");
}

/***************************************************************************
  函数名称：CheckDebuffs
  功    能：验证负面状态的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 C、I、S。
 ***************************************************************************/
void CheckDebuffs(bool up) {
  const int damage = up ? 7 : 5;
  const std::size_t drawn = up ? 2 : 1;
  Fight f({{C(33), up},
           {I(235), up},
           {I(213), true},
           {S(114)},
           {R(104)},
           {R(110)},
           {I(205)},
           {I(119)}},
          Deck(6, {I(2)}), {{I(119)}}, 2);
  f.Play(C(33));
  f.Play(I(235));
  f.Play(I(119), 1, 1);
  Check(!f.Damage(1) && f.Player().hand.size() == 6,
        "队友施加的易伤不能触发本人的能力");
  f.Play(I(213), 0);
  Check(f.Damage() == 13 + 2 * damage && f.Player().hand.size() == 5 + drawn,
        "虚弱、易伤各触发一次残虐天性，凶恶只按施加次数抽牌");
  f.Play(S(114), 0);
  f.Play(R(104), 0);
  f.Play(R(110), 0);
  Check(f.Damage() == 13 + 12 + 9 + 5 * damage &&
            f.Player().hand.size() == 2 + drawn,
        "中毒、撕裂、负临时力量均应触发减益伤害，不应触发易伤抽牌");
  f.Play(I(205), 0);
  f.Play(I(119), 0);
  Check(f.Damage() == 13 + 12 + 9 + 14 + 6 * damage &&
            f.Player().hand.size() == 2 * drawn && !f.Damage(1),
        "力量增益不算减益；追加易伤应再触发，附带伤害不能受力量、易伤放大");

  const PrimitiveEffectSpec artifact{TargetBinding::Actor,
                                     ApplyStatusSpec{kArtifactStatus, 1}};
  Fight ward({{I(235), up}, {C(33), up}}, {{I(119)}, {I(119)}, {I(2)}, {I(2)}},
             {}, 1, {artifact});
  ward.Play(I(235));
  ward.Play(C(33));
  ward.Next();
  ward.Play(I(119), 0);
  Check(!ward.Damage() && ward.Player().hand.size() == 1 &&
            ward.Enemy().statuses.empty(),
        "人工制品抵消易伤时不得触发能力");
  ward.Play(I(119), 0);
  Check(ward.Damage() == damage && ward.Player().hand.size() == drawn,
        "人工制品耗尽后应恢复触发");

  Fight dead({{C(33), up}, {I(235), up}, {I(213)}}, Deck(3, {I(2)}), {}, 2, {},
             13);
  dead.Play(C(33));
  dead.Play(I(235));
  dead.Play(I(213), 0);
  Check(!dead.Enemy().hp && !dead.Damage(1) && dead.Player().hand.empty(),
        "死亡目标的后续减益应跳过");
}

/***************************************************************************
  函数名称：CheckPoison
  功    能：验证中毒的行为。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 S、f.Play、f.Enemy。
 ***************************************************************************/
void CheckPoison(bool up) {
  const PrimitiveEffectSpec poison{TargetBinding::IntentTargets,
                                   ApplyStatusSpec{kPoisonStatus, 2}};
  Fight f({{S(229), up}, {S(313)}}, {}, {{S(229)}}, 1, {poison});
  f.Play(S(229));
  f.Play(S(229), -1, 1);
  f.Play(S(313));
  const auto enemy = f.Enemy().id;
  Check(f.PoisonHits(enemy) == (up ? std::vector<int>{9, 8, 7, 6}
                                   : std::vector<int>{9, 8, 7}) &&
            Stacks(f.Enemy(), kPoisonStatus) == (up ? 5 : 6) &&
            Stacks(f.Enemy(), kPoisonDamagePreviewViewStatus) == (up ? 14 : 15),
        "主动结毒与下一次预览须合计双方触媒并逐次扣层");
  f.Next();
  Check(f.PoisonHits(enemy) == (up ? std::vector<int>{5, 4, 3, 2}
                                   : std::vector<int>{6, 5, 4}) &&
            f.Hero().hp == 98 && f.Hero(1).hp == 98 &&
            Stacks(f.Hero(), kPoisonDamagePreviewViewStatus) == 1 &&
            Stacks(f.Hero(1), kPoisonDamagePreviewViewStatus) == 1,
        "触媒只追加敌人毒伤，不得倍增玩家的结算或预览");
  f.Next();
  Check(f.Damage() == 45 && !Stacks(f.Enemy(), kPoisonStatus) &&
            f.PoisonHits(enemy).size() == (up ? 1u : 3u),
        "敌人毒层耗尽时应停止后续触媒");
  Fight fatal({{S(229), up}, {S(114)}}, {}, {}, 2, {}, 6);
  fatal.Play(S(229));
  fatal.Play(S(114), 1);
  fatal.Next();
  Check(!fatal.Enemy(1).hp && fatal.PoisonHits(fatal.Enemy(1).id).size() == 2 &&
            !fatal.Damage(),
        "毒伤致死后不得再次结算或转移到其他敌人");
}

/***************************************************************************
  函数名称：CheckPetrify
  功    能：验证石化的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Deck、I。
 ***************************************************************************/
void CheckPetrify() {
  constexpr auto temptation = CardId(CardPool::Special, 6);
  Fight f(Deck(3, {I(2)}),
          {{I(2)}, {I(2)}, {I(2)}, {I(219)}, {I(2)}, {I(2)}, {I(2)}},
          Deck(3, {I(1)}), 1, {}, 500, {BossRelicId(StageBoss::Medusa, 1)});
  f.Play(temptation);
  Check(f.Player().hand.size() == 6 && Stacks(f.Hero(), kPetrifyStatus) == 1 &&
            f.Player().piles.exhaust == 1,
        "蛇瞳生成的诱惑应抽3张、石化并消耗");
  f.Next();
  Check(f.Player().hand.size() == 2 && f.Player(1).hand.size() == 3,
        "石化只减本人正常补牌");
  f.Play(I(219));
  Check(f.Player().hand.size() == 3, "石化不应减少额外抽牌");
  f.Next();
  Check(f.Player().hand.size() == 2 && Stacks(f.Hero(), kPetrifyStatus) == 1,
        "石化不应自然消退");
}

/***************************************************************************
  函数名称：CheckLimits
  功    能：验证限制的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StatusSystem::Apply、Check、StatusSystem::AttackAmount。
 ***************************************************************************/
void CheckLimits() {
  BattleState state;
  auto& player = state.players.emplace_back();
  auto& enemy = state.enemies.emplace_back();
  player.entity = EntityId{1};
  enemy.entity = EntityId{2};
  player.hp = enemy.hp = 100;
  player.attackBoostRound = state.stamp.round = 1;
  const auto max = std::numeric_limits<std::int32_t>::max();
  player.crueltyPercent = max;
  StatusSystem::Apply(state, player.entity, enemy.entity, kVulnerableStatus, 1);
  StatusSystem::Apply(state, player.entity, player.entity, kStrengthStatus,
                      max);
  Check(!StatusSystem::AttackAmount(state, player.entity, enemy.entity, max),
        "残酷叠加溢出不能绕回合法伤害");
  for (auto id :
       {kPlatingStatus, kPetrifyStatus, kFanStatus, kRandomAimStatus}) {
    Check(!StatusSystem::CanApply(id, -1) && StatusSystem::CanApply(id, 1),
          "新增状态仅接受非负施加量");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行防御卡牌相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    for (bool up : {false, true}) {
      CheckCatalog(up);
      CheckAttackModifiers(up);
      CheckDuo(up);
      CheckBlock(up);
      CheckBreath(up);
      CheckDebuffs(up);
      CheckPoison(up);
    }
    CheckPetrify();
    CheckLimits();
    std::cout
        << "[PASS] defense cards, debuffs, plating, petrify and poison ticks\n";
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "[FAIL] " << e.what() << '\n';
    return 1;
  }
}
