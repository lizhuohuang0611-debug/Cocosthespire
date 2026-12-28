/***************************************************************************
  文件名称：StageBossTests.cpp
  功    能：验证章节首领相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 AdventureContent、BattleContent、EventBenefits 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Content/AdventureContent.h"
#include "Content/BattleContent.h"
#include "Content/Events/EventBenefits.h"
#include "Content/Potions/PotionCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId kA{40}, kB{10};
/***************************************************************************
  函数名称：Ironclad
  功    能：获取战士信息。
  输入参数：n：卡池内的局部编号。
  返 回 值：自动。
  说    明：处理过程中调用 CardId。
 ***************************************************************************/
constexpr auto Ironclad(std::uint16_t n) {
  return CardId(CardPool::Ironclad, n);
}
constexpr auto kStrike = Ironclad(1);
constexpr auto kDefend = Ironclad(2);
constexpr auto kBreakthrough = Ironclad(103);
constexpr auto kBarricade = Ironclad(318);
constexpr auto kTemptation = CardId(CardPool::Special, 6);

/***************************************************************************
  函数名称：Check
  功    能：核对测试条件并报告失败信息。
  输入参数：value：是否待编码的布尔值；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Check(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}

// 只附加用于精确阈值的牌。不伪造敌人策略、命令、伤害、状态或生命值。
/***************************************************************************
  函数名称：Hit
  功    能：获取命中信息。
  输入参数：damage：本次伤害。
  返 回 值：自动。
  说    明：供章节首领相关用例使用。
 ***************************************************************************/
constexpr auto Hit(int damage) {
  return CardDefinitionId{900000u + static_cast<unsigned>(damage)};
}
/***************************************************************************
  函数名称：Block
  功    能：获取格挡信息。
  输入参数：amount：本次数值变化量。
  返 回 值：自动。
  说    明：供章节首领相关用例使用。
 ***************************************************************************/
constexpr auto Block(int amount) {
  return CardDefinitionId{901000u + static_cast<unsigned>(amount)};
}
constexpr CardDefinitionId kDirectTen{902000}, kArea15{902001}, kWeaken{902002},
    kAutoPlay{902003};
constexpr CardDefinitionId kNapDebuffs{902004}, kFocusAndFrail{902005};

/***************************************************************************
  函数名称：FixtureCard
  功    能：取得测试环境牌。
  输入参数：id：卡牌定义编号；kind：本次操作的类别；targets：按选择顺序提供的目标集合；
            effects：按声明顺序排列的效果。
  返 回 值：包含费用、目标规则和效果的卡牌定义。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
CardDefinition FixtureCard(CardDefinitionId id, CardClass kind,
                           TargetRule targets,
                           std::vector<EffectSpec> effects) {
  CardForm form;
  form.cardClass = kind;
  form.playTargets = targets;
  form.effects = std::move(effects);
  return {id, "Fixture", std::move(form), std::nullopt};
}

/***************************************************************************
  类型名称：ThresholdRegistry
  功    能：组织阈值注册表的查找牌、查找角色。
  说    明：继承 ContentRegistry，实现 findCard、findCharacter、findRelic。
 ***************************************************************************/
struct ThresholdRegistry : ContentRegistry {
  const ContentRegistry& real = BattleContent();
  /***************************************************************************
    函数名称：findCard
    功    能：按定义编号查找牌。
    输入参数：id：卡牌定义编号。
    返 回 值：指向对应牌的借用指针，未找到时返回 nullptr。
    说    明：处理过程中调用 real.findCard。
   ***************************************************************************/
  const CardDefinition* findCard(CardDefinitionId id) const override {
    static const auto cards = [] {
      constexpr TargetRule enemy{TargetDomain::LivingEnemies, 1, 1};
      std::vector<CardDefinition> result;
      for (int damage : {1, 2, 10, 20, 33, 48, 58, 60, 82, 94, 266, 500}) {
        result.push_back(
            FixtureCard(Hit(damage), CardClass::Attack, enemy,
                        {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                             DealDamageSpec{damage}}}));
      }
      for (int amount : {18, 20, 21, 24}) {
        result.push_back(
            FixtureCard(Block(amount), CardClass::Skill, {},
                        {PrimitiveEffectSpec{TargetBinding::Actor,
                                             GainBlockSpec{amount}}}));
      }
      result.push_back(
          FixtureCard(kDirectTen, CardClass::Skill, enemy,
                      {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                           DirectDamageSpec{10}}}));
      result.push_back(
          FixtureCard(kArea15, CardClass::Attack, {},
                      {PrimitiveEffectSpec{TargetBinding::AllLivingEnemies,
                                           DealDamageSpec{15}}}));
      result.push_back(FixtureCard(
          kWeaken, CardClass::Skill, enemy,
          {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                               ApplyStatusSpec{kWeakStatus, 5}},
           PrimitiveEffectSpec{TargetBinding::CommandTargets,
                               ApplyStatusSpec{kVulnerableStatus, 5}}}));
      result.push_back(FixtureCard(
          kNapDebuffs, CardClass::Skill, enemy,
          {PrimitiveEffectSpec{TargetBinding::CommandTargets,
                               ApplyStatusSpec{kWeakStatus, 5}},
           PrimitiveEffectSpec{TargetBinding::CommandTargets,
                               ApplyStatusSpec{kVulnerableStatus, 5}},
           PrimitiveEffectSpec{TargetBinding::CommandTargets,
                               ApplyStatusSpec{kRendStatus, 5}},
           PrimitiveEffectSpec{TargetBinding::CommandTargets,
                               ApplyStatusSpec{kShatterStatus, 1}}}));
      result.push_back(
          FixtureCard(kFocusAndFrail, CardClass::Skill, enemy,
                      {PrimitiveEffectSpec{TargetBinding::Actor,
                                           ApplyStatusSpec{kFocusStatus, 2}},
                       PrimitiveEffectSpec{TargetBinding::CommandTargets,
                                           ApplyStatusSpec{kFrailStatus, 5}}}));
      auto autoPlay =
          FixtureCard(kAutoPlay, CardClass::Skill, {},
                      {PrimitiveEffectSpec{TargetBinding::Actor,
                                           AutoPlaySpec{1, false, true}}});
      autoPlay.base.innate = true;
      result.push_back(std::move(autoPlay));
      return result;
    }();
    for (const auto& card : cards)
      if (card.id == id) return &card;
    return real.findCard(id);
  }
  /***************************************************************************
    函数名称：findCharacter
    功    能：按定义编号查找角色。
    输入参数：id：待定位的角色定义编号。
    返 回 值：指向对应角色的借用指针，未找到时返回 nullptr。
    说    明：以 real.findCharacter(id) 为依据。
   ***************************************************************************/
  const CharacterDefinition* findCharacter(
      CharacterDefinitionId id) const override {
    return real.findCharacter(id);
  }
  /***************************************************************************
    函数名称：findRelic
    功    能：按定义编号查找遗物。
    输入参数：id：遗物定义编号。
    返 回 值：指向对应遗物的借用指针，未找到时返回 nullptr。
    说    明：以 real.findRelic(id) 为依据。
   ***************************************************************************/
  const RelicDefinition* findRelic(RelicDefinitionId id) const override {
    return real.findRelic(id);
  }
  /***************************************************************************
    函数名称：findEnemy
    功    能：按定义编号查找敌人。
    输入参数：id：待定位的敌人定义编号。
    返 回 值：指向对应敌人的借用指针，未找到时返回 nullptr。
    说    明：指针借用 enemies 中的元素，容器重新分配后须重新查找。
   ***************************************************************************/
  const EnemyDefinition* findEnemy(EnemyDefinitionId id) const override {
    return real.findEnemy(id);
  }
  /***************************************************************************
    函数名称：findEnemyPolicy
    功    能：按定义编号查找敌人策略。
    输入参数：id：待定位的敌人策略编号。
    返 回 值：指向对应敌人策略的借用指针，未找到时返回 nullptr。
    说    明：以 real.findEnemyPolicy(id) 为依据。
   ***************************************************************************/
  const IEnemyPolicy* findEnemyPolicy(EnemyPolicyId id) const override {
    return real.findEnemyPolicy(id);
  }
  /***************************************************************************
    函数名称：findRule
    功    能：按定义编号查找规则。
    输入参数：id：待定位的内容规则编号。
    返 回 值：指向对应规则的借用指针，未找到时返回 nullptr。
    说    明：以 real.findRule(id) 为依据。
   ***************************************************************************/
  const IContentRule* findRule(ContentRuleId id) const override {
    return real.findRule(id);
  }
  /***************************************************************************
    函数名称：findPotion
    功    能：按定义编号查找药水。
    输入参数：id：药水定义编号。
    返 回 值：指向对应药水的借用指针，未找到时返回 nullptr。
    说    明：以 real.findPotion(id) 为依据。
   ***************************************************************************/
  const PotionDefinition* findPotion(PotionDefinitionId id) const override {
    return real.findPotion(id);
  }
};
const ThresholdRegistry kThresholds;

/***************************************************************************
  函数名称：Hero
  功    能：获取角色信息。
  输入参数：player：玩家身份，默认为 kA；deck：玩家永久牌组，默认为 {}；hero：角色节点，
            默认为 kIroncladCharacter；relics：遗物，默认为 {}；hp：当前生命值，
            默认为 400。
  返 回 值：玩家入场配置。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
PlayerSetup Hero(PlayerId player = kA, std::vector<DeckEntry> deck = {},
                 CharacterDefinitionId hero = kIroncladCharacter,
                 std::vector<RelicDefinitionId> relics = {}, int hp = 400) {
  return {player, hero, hp, hp, std::move(deck), std::move(relics)};
}

/***************************************************************************
  函数名称：Stacks
  功    能：查询指定状态的层数。
  输入参数：combatant：参战实体；status：状态效果。
  返 回 值：该状态的层数。
  说    明：供章节首领相关用例使用。
 ***************************************************************************/
int Stacks(const CombatantView& combatant, StatusTypeId status) {
  for (const auto& item : combatant.statuses)
    if (item.type == status) return item.stacks;
  return 0;
}

/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的核心、状态帧。
  说    明：通过 game、adventure、Enemy 提供相关操作。
 ***************************************************************************/
struct Fight {
  BattleSystem core;
  BattleFrame frame;
  ClientSequence seq[2]{};

  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收首领、席位、注册表。
    输入参数：boss：当前首领；seats：各席位的角色和初始资源，默认为 {Hero()}；
              registry：供查找定义和规则的内容注册表，默认为 BattleContent()；
              seed：用于复现随机序列的种子，默认为 7。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  explicit Fight(StageBoss boss, std::vector<PlayerSetup> seats = {Hero()},
                 const ContentRegistry& registry = BattleContent(),
                 std::uint64_t seed = 7)
      : core(registry) {
    GameState game(registry, std::move(seats));
    AdventureContent adventure(game, core);
    std::optional<BattleSetup> started;
    auto result = adventure.Start(BattleId{1}, seed, boss, &started);
    if (result.error || result.update.stopped || !result.update.frame ||
        !started ||
        started->encounter != BossLineup(boss, started->players.size())) {
      const auto error = result.error ? static_cast<int>(*result.error) : -1;
      throw std::runtime_error("Boss " +
                               std::to_string(static_cast<unsigned>(boss)) +
                               " 正式冒险开战失败，" + std::to_string(error) +
                               (result.update.stopped ? "（技术停止）" : ""));
    }
    frame = std::move(*result.update.frame);
  }

  /***************************************************************************
    函数名称：Enemy
    功    能：获取敌人信息。
    输入参数：slot：目标槽位的索引，默认为 0。
    返 回 值：敌人视图的引用。
    说    明：以 frame.snapshot.enemies.at(slot) 为依据。
   ***************************************************************************/
  const EnemyView& Enemy(std::size_t slot = 0) const {
    return frame.snapshot.enemies.at(slot);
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
    函数名称：Id
    功    能：获取编号信息。
    输入参数：slot：目标槽位的索引，默认为 0。
    返 回 值：对应的战斗实体编号。
    说    明：以 Enemy(slot).combatant.id 为依据。
   ***************************************************************************/
  EntityId Id(std::size_t slot = 0) const { return Enemy(slot).combatant.id; }
  /***************************************************************************
    函数名称：Hp
    功    能：取得生命值。
    输入参数：seat：当前席位，默认为 0。
    返 回 值：生命值。
    说    明：以 Player(seat).combatant.hp 为依据。
   ***************************************************************************/
  int Hp(std::size_t seat = 0) const { return Player(seat).combatant.hp; }
  /***************************************************************************
    函数名称：EnemyHp
    功    能：取得敌人生命值。
    输入参数：slot：目标槽位的索引，默认为 0。
    返 回 值：敌人生命值。
    说    明：以 Enemy(slot).combatant.hp 为依据。
   ***************************************************************************/
  int EnemyHp(std::size_t slot = 0) const { return Enemy(slot).combatant.hp; }
  /***************************************************************************
    函数名称：Shield
    功    能：获取护盾信息。
    输入参数：slot：目标槽位的索引，默认为 0。
    返 回 值：护盾。
    说    明：以 Enemy(slot).combatant.block 为依据。
   ***************************************************************************/
  int Shield(std::size_t slot = 0) const { return Enemy(slot).combatant.block; }
  /***************************************************************************
    函数名称：Status
    功    能：获取状态信息。
    输入参数：status：状态效果；slot：目标槽位的索引，默认为 0。
    返 回 值：状态。
    说    明：处理过程中调用 Stacks、Enemy。
   ***************************************************************************/
  int Status(StatusTypeId status, std::size_t slot = 0) const {
    return Stacks(Enemy(slot).combatant, status);
  }
  /***************************************************************************
    函数名称：Move
    功    能：移动测试对象。
    输入参数：expected：预期结果；slot：目标槽位的索引，默认为 0。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Move(std::uint32_t expected, std::size_t slot = 0) const {
    const auto& intent = Enemy(slot).intent;
    if (!intent || intent->moveId != expected) {
      throw std::runtime_error(
          "第 " + std::to_string(frame.snapshot.stamp.round) + " 轮站位 " +
          std::to_string(slot) + " 预期招式 " + std::to_string(expected) +
          " 实际 " + std::to_string(intent ? intent->moveId : 0));
    }
  }
  /***************************************************************************
    函数名称：Previews
    功    能：预览。
    输入参数：kind：本次操作的类别；amount：本次数值变化量；status：状态效果，
              默认为 std::nullopt。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Enemy。
   ***************************************************************************/
  bool Previews(IntentKind kind, int amount,
                std::optional<StatusTypeId> status = std::nullopt) const {
    const auto& previews = Enemy().intent->previews;
    return std::any_of(
        previews.begin(), previews.end(), [&](const auto& preview) {
          return preview.kind == kind && preview.amount == amount &&
                 preview.status == status;
        });
  }
  /***************************************************************************
    函数名称：Segments
    功    能：获取分段信息。
    输入参数：无。
    返 回 值：分段。
    说    明：处理过程中调用 Enemy。
   ***************************************************************************/
  int Segments() const {
    int count = 0;
    for (const auto& preview : Enemy().intent->previews) {
      if (preview.kind == IntentKind::Attack) count += preview.repetitions;
    }
    return count;
  }
  /***************************************************************************
    函数名称：Events
    功    能：获取事件信息。
    输入参数：accept：接收。
    返 回 值：事件。
    说    明：处理过程中调用 accept。
   ***************************************************************************/
  template <class Event, class Predicate>
  int Events(Predicate accept) const {
    int count = 0;
    for (const auto& event : frame.events) {
      if (const auto* typed = std::get_if<Event>(&event.data);
          typed && accept(*typed))
        ++count;
    }
    return count;
  }
  /***************************************************************************
    函数名称：Drawn
    功    能：已抽到的牌。
    输入参数：seat：当前席位，默认为 0。
    返 回 值：已抽到的牌。
    说    明：由 Fight 提供，使用当前实例的状态。
   ***************************************************************************/
  int Drawn(std::size_t seat = 0) const {
    return Events<CardDrawnEvent>(
        [&](const auto& e) { return e.player == Player(seat).player; });
  }
  /***************************************************************************
    函数名称：Send
    功    能：发送测试消息。
    输入参数：seat：当前席位；command：待提交的战斗操作；expected：预期结果，
              默认为 CommandError::None。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Send(std::size_t seat, BattleCommand command,
            CommandError expected = CommandError::None) {
    const auto player = Player(seat).player;
    const auto n = ++seq[seat];
    auto result = core.submit(player, {frame.snapshot.stamp, player,
                                       CommandId{n}, n, std::move(command)});
    if (result.stopped || result.results.size() != 1 ||
        result.results[0].error != expected ||
        result.results[0].state != (expected == CommandError::None
                                        ? CommandState::Resolved
                                        : CommandState::Rejected)) {
      const auto error = result.results.empty()
                             ? -1
                             : static_cast<int>(result.results[0].error);
      throw std::runtime_error(
          "第 " + std::to_string(frame.snapshot.stamp.round) + " 轮命令失败，" +
          std::to_string(error) + (result.stopped ? "（技术停止）" : ""));
    }
    if (result.frame) frame = std::move(*result.frame);
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：def：定义；targets：按选择顺序提供的目标集合，默认为 {}；seat：当前席位，默认为 0；
              expected：预期结果，默认为 CommandError::None。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Play(CardDefinitionId def, std::vector<EntityId> targets = {},
            std::size_t seat = 0, CommandError expected = CommandError::None) {
    const auto& hand = Player(seat).hand;
    const auto card =
        std::find_if(hand.begin(), hand.end(),
                     [&](const auto& c) { return c.definition == def; });
    if (card == hand.end())
      throw std::runtime_error("手牌缺少 " +
                               std::to_string(static_cast<unsigned>(def)));
    Send(seat, PlayCardCommand{card->id, std::move(targets)}, expected);
  }
  /***************************************************************************
    函数名称：Potion
    功    能：药水。
    输入参数：potion：药水；targets：按选择顺序提供的目标集合，默认为 {}；seat：当前席位，默认为 0。
    返 回 值：无。
    说    明：处理过程中调用 Send。
   ***************************************************************************/
  void Potion(PotionId potion, std::vector<EntityId> targets = {},
              std::size_t seat = 0) {
    Send(seat, UsePotionCommand{static_cast<PotionDefinitionId>(potion),
                                std::move(targets)});
  }
  /***************************************************************************
    函数名称：Next
    功    能：推进测试中的下一步。
    输入参数：无。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Next() {
    const auto round = frame.snapshot.stamp.round;
    for (std::size_t i = 0; i < frame.snapshot.players.size(); ++i) {
      if (Hp(i) > 0 && !Player(i).ready) Send(i, EndTurnCommand{});
      if (frame.snapshot.outcome || frame.snapshot.stamp.round > round) return;
    }
    throw std::runtime_error("回合未推进");
  }
};

/***************************************************************************
  函数名称：CatalogAndOpening
  功    能：目录与开场。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BattleContent、StageBosses、Check。
 ***************************************************************************/
void CatalogAndOpening() {
  constexpr std::array solo{140, 135, 210, 195, 285, 270};
  constexpr std::array legacyDuo{252, 243, 378, 351, 513, 486};
  constexpr std::array multipliers{22, 22, 24, 24, 26, 26};
  constexpr std::array openingBlock{0, 10, 0, 12, 0, 0};
  constexpr std::array artifact{1, 0, 0, 2, 2, 3};
  std::set<EnemyDefinitionId> ids;
  const auto& registry = BattleContent();
  for (const auto& boss : StageBosses()) {
    const auto index = static_cast<unsigned>(boss.boss) - 1;
    Check(boss.stage == index / 2 + 1 && !boss.hint.empty(),
          "地图阶段或提示有误");
    std::optional<StageMap> selected;
    for (unsigned seed = 1; seed <= 64 && !selected; ++seed) {
      auto map = GenerateStageMap(boss.stage, seed);
      if (map && map->boss == boss.boss) selected = std::move(map);
    }
    Check(selected && !selected->mainPaths.empty(), "地图未抽取到该 Boss");
    StageEncounters rooms(*selected, 7);
    for (const auto node : selected->mainPaths.front())
      Check(rooms.Enter(node).has_value(), "无法进入 Boss 路线");
    for (bool two : {false, true}) {
      const auto& def = two ? boss.duo : boss.solo;
      Check(def.id == EnemyDefinitionId{(two ? 201u : 101u) + index} &&
                ids.insert(def.id).second &&
                registry.findEnemy(def.id) == &def &&
                registry.findEnemyPolicy(def.policy) &&
                def.maxHp == (two ? legacyDuo : solo).at(index) &&
                BossEnemyName(def.id) == boss.name,
            "身份、旧版生命或注册表不符");
      Fight f(boss.boss,
              two ? std::vector{Hero(), Hero(kB)} : std::vector{Hero()});
      const auto scaled = [&](int base) {
        return (base * (two ? multipliers.at(index) : 10) + 9) / 10;
      };
      f.Move((index + 1) * 100 + 1);
      Check(f.EnemyHp() == scaled(solo.at(index)) &&
                f.Shield() == scaled(openingBlock.at(index)) &&
                f.Status(kArtifactStatus) == scaled(artifact.at(index)),
            "单/双人初始生命、格挡或人工制品不符");
      if (two)
        Check(
            f.Enemy().intent->targets ==
                std::vector{f.Player().combatant.id, f.Player(1).combatant.id},
            "首招未按开局席位顺序瞄准两人");
      const auto lineup = BossLineup(boss.boss, two ? 2 : 1);
      Check(CurrentEnemies(rooms, two ? 2 : 1) == lineup,
            "地图解析与正式入场阵容不一致");
      if (boss.boss == StageBoss::Taotie || boss.boss == StageBoss::Angel) {
        Check(lineup.size() == 3, "三槽阵容未解析");
        for (std::size_t i = 1; i < 3; ++i) {
          const auto* add = registry.findEnemy(lineup[i]);
          const bool ore = boss.boss == StageBoss::Taotie;
          const int hp = ore ? 12 : two ? 87 : 48;
          Check(add && add->maxHp == hp &&
                    registry.findEnemyPolicy(add->policy) &&
                    !BossEnemyName(add->id).empty(),
                "随从定义或旧版生命错误");
          Check(f.Enemy(i).combatant.maxHp == scaled(ore ? 12 : 48) &&
                    f.EnemyHp(i) == (ore ? 0 : scaled(48)),
                "随从正式入场生命或待召唤状态错误");
        }
      } else {
        Check(lineup.size() == 1, "单体首领多带了随从");
      }
    }
  }
  Check(BossLineup(StageBoss::Angel, 3).empty() &&
            !registry.findEnemy(EnemyDefinitionId{}) &&
            BossEnemyName(EnemyDefinitionId{}).empty() && !FindBossMove(606) &&
            !registry.findEnemyPolicy(EnemyPolicyId{}),
        "无效内容不应发布");
  const auto* ronin = registry.findCharacter(kRoninCharacter);
  Check(ronin && ronin->starterDeck.size() == 10 && ronin->baseMaxHp == 75 &&
            ronin->baseEnergy == 3 && ronin->drawPerTurn == 5 &&
            registry.findRelic(kMindsEye),
        "正式浪人角色或心眼未注册");
  Check(!registry.findRelic(kBurningBlood) &&
            BurningBloodHealing(72, 80) == 6 &&
            BurningBloodHealing(79, 80) == 1,
        "燃烧之血不应注册战斗钩子，战后治疗应封顶");

  const auto* warrior = registry.findCharacter(kIroncladCharacter);
  const auto* hunter = registry.findCharacter(kSilentCharacter);
  Fight f(StageBoss::Taotie,
          {Hero(kA, warrior->starterDeck, kIroncladCharacter, {}, 80),
           Hero(kB, hunter->starterDeck, kSilentCharacter, {kSnakeRing}, 70)});
  Check(f.Drawn() == 5 && f.Drawn(1) == 7 && f.Player().energy == 3,
        "真实初始牌组无法开战，或蛇戒影响了别的席位");
  f.Play(kStrike, {f.Id()});
  Check(f.EnemyHp() == 308 - 6, "正式牌定义未接通实际伤害");
  f.Next();
  Check(f.Hp() == 70 && f.Hp(1) == 60 && f.Drawn(1) == 5,
        "全席首招或蛇戒开场回归");

  const auto bell = BossRelicId(StageBoss::Giant, 2);
  Fight bellFight(StageBoss::Taotie,
                  {Hero(kA, std::vector<DeckEntry>(16, {kStrike}),
                        kIroncladCharacter, {bell}),
                   Hero(kB, std::vector<DeckEntry>(16, {kStrike}),
                        kSilentCharacter, {kSnakeRing})});
  Check(bellFight.Drawn() == 4 && bellFight.Drawn(1) == 7,
        "迟鸣钟舌首轮减抽或蛇戒串席");
  bellFight.Next();
  Check(bellFight.Drawn() == 7 && bellFight.Drawn(1) == 5,
        "迟鸣钟舌后续额外抽牌错误");
}

/***************************************************************************
  函数名称：Taotie
  功    能：饕餮。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Hero、Hit、Check。
 ***************************************************************************/
void Taotie() {
  for (int killed = 0; killed < 4; ++killed) {
    Fight f(StageBoss::Taotie, {Hero(kA, {{kBreakthrough, true}, {Hit(20)}})},
            kThresholds);
    if (f.frame.snapshot.enemies.size() == 3) {
      Check(f.EnemyHp(1) == 0 && f.EnemyHp(2) == 0 && !f.Enemy(1).intent &&
                !f.Enemy(2).intent,
            "初始矿石不是不可用预留站位");
      f.Play(Hit(20), {f.Id(1)}, 0, CommandError::InvalidTarget);
    }
    f.Play(Hit(20), {f.Id()});
    f.Next();
    f.Move(102);
    Check(f.Hp() == 390 && f.EnemyHp(1) == 12 && f.EnemyHp(2) == 12 &&
              !f.Enemy(1).intent && !f.Enemy(2).intent,
          "掘地应攻击、召唤两块满血无意图矿石");
    const auto red = f.Id(1), black = f.Id(2);
    if (killed == 3)
      f.Play(kBreakthrough);
    else if (killed)
      f.Play(Hit(20), {killed == 1 ? red : black});
    f.Move(102);
    const bool redAlive = !(killed & 1), blackAlive = !(killed & 2);
    Check(f.Previews(IntentKind::Status, 3, kStrengthStatus) == redAlive &&
              f.Previews(IntentKind::Status, 5, kRegenerationStatus) ==
                  blackAlive &&
              f.Previews(IntentKind::Special, 10) == (killed == 3) &&
              f.Segments() == 1,
          "吞食预告未按矿石状态即时刷新，或取消了攻击");
    const auto before = f.Hp(), body = f.EnemyHp();
    f.Next();
    f.Move(103);
    Check(
        before - f.Hp() == 8 && f.EnemyHp(1) == 0 && f.EnemyHp(2) == 0 &&
            f.Status(kStrengthStatus) == (redAlive ? 3 : 0) &&
            f.Status(kRegenerationStatus) == (blackAlive ? 4 : 0) &&
            f.EnemyHp() == body + (blackAlive ? 5 : 0) - (killed == 3 ? 10 : 0),
        "吞食攻击、矿石移除或四种吞食结果有误");
    const auto hp = f.Hp();
    f.Next();
    f.Move(104);
    Check(hp - f.Hp() == (redAlive ? 24 : 15), "咀嚼未逐段应用力量");
    f.Next();
    f.Move(101);
    Check(Stacks(f.Player().combatant, kFrailStatus) == 1,
          "猛撞应施加脆弱而非易伤");
    f.Next();
    Check(f.Id(1) == red && f.Id(2) == black && f.EnemyHp(1) == 12 &&
              f.EnemyHp(2) == 12,
          "下一次掘地应重新启用原矿石站位");
  }
}

/***************************************************************************
  函数名称：Medusa
  功    能：美杜莎。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BattleContent、FindCardInfo、Check。
 ***************************************************************************/
void Medusa() {
  const auto* card = BattleContent().findCard(kTemptation);
  const auto* info = FindCardInfo(kTemptation);
  Check(info && info->name == "诱惑" && info->kind == CardKind::Status &&
            card && !card->upgraded &&
            card->base.cardClass == CardClass::Other &&
            !card->base.unplayable && card->base.retain &&
            !card->base.ethereal && card->base.exhaustOnPlay &&
            card->base.energyCost == 0 && card->base.battleOnly,
        "美杜莎与蛇瞳应共用零费可打出、自带保留的诱惑状态牌");
  const auto prepared = PreparePlayer(Hero(kA, {{kTemptation}}));
  const auto* issue = std::get_if<PlayerSetupIssue>(&prepared);
  Check(issue && *issue == PlayerSetupIssue::CardUnavailable,
        "诱惑不能进入角色永久牌组");
  for (bool played : {false, true}) {
    // 固定种子试验；需要两个均在第二轮抽到的样本，而不是假定总插在牌堆顶。
    bool covered = false;
    for (unsigned seed = 1; seed <= 64 && !covered; ++seed) {
      Fight f(StageBoss::Medusa,
              {Hero(kA, std::vector<DeckEntry>(16, {kStrike}))},
              BattleContent(), seed);
      f.Next();
      f.Move(202);
      Check(f.Hp() == 390 && !Stacks(f.Player().combatant, kPoisonStatus) &&
                !Stacks(f.Player().combatant, kPetrifyStatus) &&
                f.Drawn() == 5 && f.Player().piles.draw == 8,
            "蛇吻攻击或塞牌触发了错误的毒、石化或抽牌");
      std::vector<CardInstanceId> temptations;
      for (const auto& c : f.Player().hand)
        if (c.definition == kTemptation) temptations.push_back(c.id);
      if (temptations.size() != 2) continue;
      covered = true;
      if (played) {
        f.Play(kTemptation);
        Check(f.Drawn() == 3 &&
                  Stacks(f.Player().combatant, kPetrifyStatus) == 1 &&
                  f.Player().piles.exhaust == 1,
              "只在打出诱惑时额外抽三张、石化并消耗");
      }
      f.Next();
      f.Move(203);
      const auto retained = std::count_if(
          f.Player().hand.begin(), f.Player().hand.end(),
          [&](const auto& card) {
            return std::find(temptations.begin(), temptations.end(), card.id) !=
                   temptations.end();
          });
      Check(retained == (played ? 1 : 2) && f.Drawn() == (played ? 4 : 5) &&
                f.Hp() == 382,
            "未打的诱惑必须原实例保留；凝视单段 8，石化只扣正常抽牌");
    }
    Check(covered, "固定种子未覆盖同轮获得两张诱惑");
  }
  const std::vector<DeckEntry> fillers(16, {kStrike});
  Fight two(StageBoss::Medusa, {Hero(kA, fillers), Hero(kB, fillers)});
  two.Next();
  for (std::size_t seat = 0; seat < 2; ++seat) {
    Check(two.Hp(seat) == 390 && two.Player(seat).piles.draw == 8 &&
              two.Drawn(seat) == 5,
          "双人蛇吻必须为两席分别塞两张再进行各自正常抽牌");
  }
  Fight cleanse(StageBoss::Medusa, {Hero(kA, {{kWeaken}, {kWeaken}})},
                kThresholds);
  cleanse.Play(kWeaken, {cleanse.Id()});
  Check(!cleanse.Status(kArtifactStatus) && cleanse.Status(kWeakStatus) == 5 &&
            cleanse.Status(kVulnerableStatus) == 5,
        "美杜莎没有开场人工制品，应直接受到两种减益");
  cleanse.Potion(PotionId::PoisonPotion, {cleanse.Id()});
  for (int i = 0; i < 3; ++i) cleanse.Next();
  cleanse.Move(204);
  Check(cleanse.Status(kWeakStatus) && cleanse.Status(kVulnerableStatus),
        "蜕皮前应确有两种减益");
  const auto hp = cleanse.Hp();
  cleanse.Next();
  cleanse.Move(201);
  Check(cleanse.Hp() == hp && cleanse.Shield() == 14 &&
            cleanse.Status(kStrengthStatus) == 2 &&
            !cleanse.Status(kWeakStatus) &&
            !cleanse.Status(kVulnerableStatus) &&
            cleanse.Status(kPoisonStatus) == 2,
        "蜕皮只清除虚弱与易伤，保留中毒，且不再攻击");
}

/***************************************************************************
  函数名称：Giant
  功    能：巨人。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Hero、Hit、Check。
 ***************************************************************************/
void Giant() {
  for (bool early : {false, true}) {
    Fight f(StageBoss::Giant, {Hero(kA, {{Hit(60)}, {Hit(1)}})}, kThresholds);
    Check(f.Status(kBarricadeStatus) == 1, "巨人缺少永久壁垒");
    f.Next();
    f.Move(302);
    Check(f.Shield() == 60 && f.Status(kSleepingStatus) == 1 &&
              f.Status(kArtifactStatus) == 0 && f.Hp() == 384,
          "横扫立刻提供 60 格挡并进入不加人工制品的打盹");
    f.Play(Hit(60), {f.Id()});
    f.Move(302);
    Check(f.Shield() == 0 && f.EnemyHp() == 210, "只破盾不叫醒");
    if (early) {
      f.Play(Hit(1), {f.Id()});
      f.Move(303);
      f.Next();
      f.Move(304);
      Check(f.Hp() == 384 && f.Shield() == 0 && !f.Status(kStrengthStatus),
            "惊醒应空过且取消未执行的打盹");
    } else {
      for (int n = 1; n <= 3; ++n) {
        f.Next();
        f.Move(n < 3 ? 302 : 303);
        Check(f.Shield() == 10 * n && f.Status(kStrengthStatus) == 3 * n &&
                  f.Status(kArtifactStatus) == 0,
              "仅按实际打盹次数成长，壁垒保留格挡、不重复发人工制品");
      }
      f.Next();
      f.Move(304);
      Check(f.Hp() == 384 && f.Shield() == 30, "自然醒只空过一次且不强化");
    }
    f.Next();
    f.Move(305);
    Check(f.Hp() == 384 - (early ? 28 : 37), "砸地未应用实际打盹所获力量");
    f.Next();
    f.Move(301);
    f.Next();
    f.Move(302);
    Check(f.Status(kArtifactStatus) == 0 && f.Status(kSleepingStatus) == 1,
          "新一轮横扫应重新进入打盹，不加人工制品");
  }
  Fight untouched(StageBoss::Giant);
  for (int round = 0; round < 4; ++round) untouched.Next();
  untouched.Move(303);
  Check(untouched.Shield() == 90 && untouched.Status(kStrengthStatus) == 9 &&
            untouched.Status(kArtifactStatus) == 0,
        "不干预时应实际执行三次打盹并保留全部格挡");

  for (bool early : {false, true}) {
    Fight nap(StageBoss::Giant,
              {Hero(kA, {{kNapDebuffs},
                         {kFocusAndFrail},
                         {Hit(58)},
                         {Hit(10)},
                         {Hit(10)}})},
              kThresholds);
    const auto giant = nap.Id();
    const auto debuffs = [&](int timed, int poison, int shatter) {
      return nap.Status(kWeakStatus) == timed &&
             nap.Status(kVulnerableStatus) == timed &&
             nap.Status(kRendStatus) == timed &&
             nap.Status(kPoisonStatus) == poison &&
             nap.Status(kShatterStatus) == shatter &&
             !nap.Status(kArtifactStatus);
    };
    Check(nap.Previews(IntentKind::Special, 0, kSleepingStatus),
          "横扫应预告进入打盹");
    nap.Play(kNapDebuffs, {giant});
    nap.Potion(PotionId::PoisonPotion, {giant});
    Check(debuffs(5, 6, 1), "清醒时没有开场人工制品，应正常受到减益");
    nap.Next();
    nap.Move(302);
    const auto hp = nap.EnemyHp();
    Check(hp == 204 && nap.Hp() == 388 && nap.Shield() == 60 &&
              nap.Status(kSleepingStatus) == 1 && debuffs(4, 5, 1),
          "横扫前毒伤与虚弱应正常生效，入睡须保留减益剩余层数");

    nap.Play(kNapDebuffs, {giant});
    nap.Potion(PotionId::PoisonPotion, {giant});
    nap.Play(kFocusAndFrail, {giant});
    Check(debuffs(9, 11, 2) && nap.Status(kFrailStatus) == 5,
          "打盹期间可新增脆弱并叠加已有减益");
    nap.Play(Hit(58), {giant});  // 58 基础 + 2 专注；易伤、撕裂、破碎均不生效。
    nap.Move(302);
    Check(nap.EnemyHp() == hp && !nap.Shield() &&
              nap.Status(kSleepingStatus) == 1,
          "仅打空格挡不能唤醒，打盹中的减益不得放大攻击");

    int poison = 11;
    if (early) {
      nap.Play(Hit(10), {giant});
      nap.Move(303);
      Check(nap.EnemyHp() == hp - 12 && !nap.Status(kSleepingStatus) &&
                debuffs(9, poison, 2),
            "唤醒的一击仍只结算原伤害与专注，实际失血即时惊醒且不清除减益");
    } else {
      for (int n = 1; n <= 3; ++n) {
        nap.Next();
        --poison;
        nap.Move(n < 3 ? 302 : 303);
        const auto poisonHits =
            nap.Events<DamageAppliedEvent>([&](const auto& e) {
              return e.target == giant && e.kind == DamageKind::Poison;
            });
        Check(nap.EnemyHp() == hp && nap.Shield() == 10 * n &&
                  nap.Status(kSleepingStatus) == (n < 3 ? 1 : 0) &&
                  !poisonHits && debuffs(9 - n, poison, 2) &&
                  nap.Status(kFrailStatus) == 5 - n,
              "三次打盹均无毒伤且逐次正常衰减，最后一次打盹后自然醒");
      }
    }

    const auto awakeHp = nap.EnemyHp();
    nap.Play(Hit(10), {giant});  // (10 + 2×2) × 1.5 × 2 = 42。
    Check(nap.EnemyHp() == awakeHp - (early ? 42 : 12) && !nap.Shield(),
          "两种醒法均须立即恢复易伤、撕裂及破碎的增伤，实际扣除格挡和生命");
    const auto beforePoison = nap.EnemyHp();
    const auto playerHp = nap.Hp();
    const int timed = early ? 9 : 6;
    nap.Next();
    nap.Move(304);
    Check(nap.EnemyHp() == beforePoison - poison &&
              debuffs(timed - 1, poison - 1, 2) && nap.Hp() == playerHp,
          "惊醒空过，但醒后首个行动须恢复全部剩余毒伤");
    nap.Next();
    Check(nap.Hp() == playerHp - (early ? 21 : 27), "醒后砸地应受剩余虚弱影响");
  }
}

/***************************************************************************
  函数名称：Mirror
  功    能：镜像。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 noCards.Potion、noCards.Move、noCards.Next。
 ***************************************************************************/
void Mirror() {
  Fight noCards(StageBoss::Mirror);
  noCards.Potion(PotionId::BloodPotion);
  noCards.Move(401);
  noCards.Next();
  noCards.Move(402);
  noCards.Next();
  noCards.Move(404);
  Check(noCards.Hp() == 360, "未出牌或单喝药水应走三段攻击模仿");

  Fight shared(StageBoss::Mirror,
               {Hero(kA, {{kStrike}, {kStrike}}), Hero(kB, {{kDefend}})});
  shared.Play(kStrike, {shared.Id()});
  Check(shared.Previews(IntentKind::Special, 402),
        "观察轮攻击牌预告未默认三段攻击模仿");
  shared.Play(kDefend, {}, 1);
  shared.Potion(PotionId::BloodPotion);
  shared.Move(401);
  Check(shared.Previews(IntentKind::Special, 403) && shared.Segments() == 1,
        "观察实时展示技能模仿，但本招仍是单段攻击");
  shared.Next();
  shared.Move(403);
  shared.Play(kStrike, {shared.Id()});
  shared.Move(403);
  shared.Next();
  shared.Move(404);
  Check(shared.Shield() == 44 &&
            Stacks(shared.Player().combatant, kVulnerableStatus) == 1 &&
            Stacks(shared.Player(1).combatant, kVulnerableStatus) == 1,
        "同一轮模仿锁招，技能分支自身格挡只结算一次");
  shared.Next();
  shared.Move(401);
  Check(shared.Status(kStrengthStatus) == 2, "镜碎结算后自身力量加二");
  shared.Next();
  shared.Move(402);  // 上一轮观察记录不得串到下一次观察。

  Fight power(StageBoss::Mirror, {Hero(kA, {{kBarricade}})});
  power.Play(kBarricade);
  Check(power.Previews(IntentKind::Special, 405), "观察轮能力牌预告未更新");
  power.Next();
  power.Move(405);
  power.Next();
  power.Move(404);
  Check(power.Status(kStrengthStatus) == 3 && power.Hp() == 384,
        "能力模仿只加三力量、不攻击");

  std::vector<DeckEntry> autoDeck(5, {kBarricade});
  autoDeck.push_back({kAutoPlay});
  Fight autoPlay(StageBoss::Mirror, {Hero(kA, autoDeck)}, kThresholds);
  autoPlay.Play(kAutoPlay);
  Check(autoPlay.Events<CardPlayedEvent>([](const auto&) { return true; }) == 2,
        "测试技能须实际自动打出一张能力牌");
  autoPlay.Move(401);
  autoPlay.Next();
  autoPlay.Move(405);
}

/***************************************************************************
  函数名称：Minotaur
  功    能：牛头怪。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Hero、deck、f.Next。
 ***************************************************************************/
void Minotaur() {
  for (int block : {0, 20, 21}) {
    const auto deck = [](int amount) {
      return amount ? std::vector<DeckEntry>{{Block(amount)}}
                    : std::vector<DeckEntry>{};
    };
    Fight f(StageBoss::Minotaur,
            {Hero(kA, deck(block ? 21 : 0)), Hero(kB, deck(block))},
            kThresholds);
    f.Next();
    f.Move(502);
    Check(f.Status(kRageStatus) == 1 && f.Hp() == 382 && f.Hp(1) == 382,
          "横斩全席结算后积一怒");
    if (block) {
      f.Play(Block(21));
      f.Play(Block(block), {}, 1);
    }
    f.Next();
    f.Move(block == 21 ? 504 : 503);
    Check(f.Status(kRageStatus) == (block == 21 ? 3 : 2) &&
              f.Hp() == 382 - (block ? 0 : 21) && f.Hp(1) == 382 - (21 - block),
          "多段及跨席只需任何一段实际失血，整招就只加一怒");
  }
  Fight full(StageBoss::Minotaur,
             {Hero(kA, {{Block(18)}, {Hit(10)}, {kDirectTen}})}, kThresholds);
  full.Play(Block(18));
  full.Next();
  full.Move(502);
  Check(full.Status(kRageStatus) == 2, "横斩完全格挡必须加两怒，但不中途换招");
  full.Next();
  full.Move(504);
  Check(full.Status(kRageStatus) == 3, "全挡横斩应缩短后续循环");
  full.Next();
  full.Move(505);
  Check(!full.Status(kRageStatus) && full.Status(kStrengthStatus) == 2 &&
            full.Status(kStaggeredStatus),
        "冲撞后才清怒并进入僵直，力量永久增加");
  const auto hp = full.EnemyHp();
  full.Play(Hit(10), {full.Id()});
  full.Play(kDirectTen, {full.Id()});
  Check(hp - full.EnemyHp() == 25 && full.Status(kArtifactStatus) == 2,
        "僵直仅放大攻击且不消耗人工制品");
  full.Next();
  full.Move(501);
  Check(!full.Status(kStaggeredStatus) && full.Status(kStrengthStatus) == 2,
        "僵直空过后应解除增伤、保留力量");

  constexpr auto kBloodStrike = Ironclad(206);
  Fight reselect(
      StageBoss::Minotaur,
      {Hero(kA, {{kBloodStrike}}, kIroncladCharacter, {}, 2), Hero(kB)});
  reselect.Play(kBloodStrike, {reselect.Id()});
  reselect.Move(501);
  Check(!reselect.Hp() && reselect.EnemyHp() == 741 &&
            reselect.Enemy().intent->targets ==
                std::vector{reselect.Player(1).combatant.id},
        "首席自损退场应实时缩减目标，不推进招式或缩血");
  reselect.Next();
  reselect.Move(502);
  Check(reselect.Hp(1) == 382 && reselect.Status(kRageStatus) == 1,
        "退场席位不应重复累积伤害或怒气");
}

/***************************************************************************
  函数名称：Angel
  功    能：天使。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Hero、Hit、guards.Move。
 ***************************************************************************/
void Angel() {
  Fight guards(StageBoss::Angel, {Hero(kA, {{kArea15}, {Hit(33)}})},
               kThresholds);
  guards.Move(611, 1);
  guards.Move(621, 2);
  Check(guards.EnemyHp(1) == 48 && guards.EnemyHp(2) == 48 &&
            guards.Status(kCrownStatus) == 3,
        "小天使均应开场可打且本体有三冠");
  guards.Next();
  guards.Move(612, 1);
  guards.Move(622, 2);
  Check(guards.Shield() == 28 && guards.Shield(1) == 16 && !guards.Shield(2) &&
            guards.Hp() == 376 &&
            Stacks(guards.Player().combatant, kFrailStatus) == 1,
        "首轮甲守护、乙压制顺序或减益错误");
  guards.Play(kArea15);
  Check(guards.Shield() == 13 && guards.Shield(1) == 1 &&
            guards.EnemyHp(2) == 33 && guards.Status(kCrownStatus) == 3,
        "扣盾或随从掉血均不应计入破冠");
  guards.Play(Hit(33), {guards.Id()});
  Check(guards.EnemyHp() == 250 && guards.Status(kCrownStatus) == 2,
        "扣盾后恰好失血 20 未破冠");
  guards.Next();
  guards.Move(603);
  Check(guards.Shield() == 16 && guards.Shield(1) == 0 &&
            guards.Shield(2) == 16 &&
            Stacks(guards.Player().combatant, kWeakStatus) == 1 &&
            guards.Segments() == 4,
        "第二轮乙守护、甲干扰及审判初始段数错误");

  Fight crowns(StageBoss::Angel,
               {Hero(kA, {{Hit(10)}, {Hit(94)}, {Hit(82)}, {Hit(2)}}),
                Hero(kB, {{Hit(10)}})},
               kThresholds);
  crowns.Play(Hit(10), {crowns.Id()});
  Check(crowns.Status(kCrownStatus) == 3, "未满二十不得破冠");
  crowns.Play(Hit(10), {crowns.Id()}, 1);
  Check(crowns.Status(kCrownStatus) == 2, "双人共享破冠计数");
  crowns.Next();
  Check(crowns.Shield() == 32 + 42 && crowns.Shield(1) == 42 &&
            crowns.Shield(2) == 0 && crowns.Hp() == 376 && crowns.Hp(1) == 376,
        "双人守护按段缩放且只结算一次，压制攻击全席");
  crowns.Play(Hit(94), {crowns.Id()});  // 扣掉两段缩放后的格挡，实际失血 20。
  crowns.Next();
  crowns.Move(603);
  Check(crowns.Segments() == 3, "两轮分别破冠后应预告三段");
  crowns.Play(Hit(82), {crowns.Id()});  // 虚弱后 61，扣 42 盾后实际失血 19。
  Check(crowns.Segments() == 3, "审判当轮累计失血 19 不破冠");
  crowns.Play(Hit(2), {crowns.Id()});  // 虚弱取整为 1，恰好破冠。
  crowns.Move(603);
  Check(crowns.Status(kCrownStatus) == 0 && crowns.Segments() == 2,
        "同轮破冠未即时刷新审判");
  const auto hp = crowns.Hp();
  crowns.Next();
  crowns.Move(604);
  Check(hp - crowns.Hp() == 28, "二段审判加乙攻击总伤害错误");
  crowns.Next();
  crowns.Move(601);
  Check(crowns.Status(kCrownStatus) == 3 &&
            crowns.Status(kArtifactStatus) == 8 + 6 &&
            crowns.Status(kStrengthStatus) == 2,
        "加冕应回满三冠，提升力量并加入缩放后的人工制品");
  crowns.Next();
  crowns.Next();
  crowns.Move(603);
  const auto beforeStrengthenedJudgment = crowns.Hp();
  Check(crowns.Segments() == 5, "再加冕后的审判应回到五段");
  crowns.Next();
  Check(beforeStrengthenedJudgment - crowns.Hp() == 68,
        "审判五段各加两力量；乙的伤害不能继承");

  Fight cap(StageBoss::Angel, {Hero(kA, {{Hit(60)}, {Hit(60)}})}, kThresholds);
  cap.Play(Hit(60), {cap.Id()});
  cap.Play(Hit(60), {cap.Id()});
  Check(cap.EnemyHp() == 150 && cap.Status(kCrownStatus) == 2,
        "同轮巨大失血只能破一冠，但伤害不封顶");

  const auto artifact = EventBenefitRelic(EventId::Z06, 1, false).value();
  Fight defended(StageBoss::Angel,
                 {Hero(kA, {{Block(24)}}, kIroncladCharacter, {artifact}),
                  Hero(kB, {{Block(24)}})},
                 kThresholds);
  // 用足量护盾挡住俯视和压制；只有开场带人工制品的席位免受脆弱。
  defended.Play(Block(24));
  defended.Play(Block(24), {}, 1);
  defended.Next();
  Check(defended.Hp() == 400 && defended.Hp(1) == 400 &&
            !Stacks(defended.Player().combatant, kFrailStatus) &&
            Stacks(defended.Player(1).combatant, kFrailStatus) == 1,
        "全挡不免疫随从减益；人工制品仅抵消本席");

  Fight deceased(StageBoss::Angel, {Hero(kA, {{Hit(48)}, {Hit(500)}})},
                 kThresholds);
  deceased.Play(Hit(48), {deceased.Id(1)});
  deceased.Next();
  Check(deceased.Shield() == 12 && deceased.Shield(1) == 0 &&
            deceased.Hp() == 376,
        "甲在首轮前死亡后不应守护，乙不能补位");
  deceased.Next();
  Check(deceased.Shield() == 16 && deceased.Shield(2) == 16 &&
            deceased.Hp() == 358,
        "乙按原奇偶序独立轮换");
  deceased.Play(Hit(500), {deceased.Id()});
  Check(deceased.frame.snapshot.outcome == BattleOutcome::Victory &&
            !deceased.EnemyHp(2) &&
            deceased.Events<BattleEndedEvent>(
                [](const auto&) { return true; }) == 1,
        "本体死亡必须清除随从并只锁一次胜利");

  Fight poison(StageBoss::Angel, {Hero(kA, {{Hit(266)}})}, kThresholds);
  poison.Play(Hit(266), {poison.Id()});
  for (int i = 0; i < 4; ++i)
    poison.Potion(PotionId::PoisonPotion, {poison.Id()});
  poison.Next();
  Check(poison.Hp() == 400 &&
            poison.frame.snapshot.outcome == BattleOutcome::Victory &&
            poison.Events<DamageAppliedEvent>([&](const auto& e) {
              return e.target == poison.Player().combatant.id;
            }) == 0,
        "行动起点毒杀应取消本体和随从未执行的行动");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行章节首领相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  const char* scenario = "";
  try {
    /***************************************************************************
      类型名称：Test
      功    能：为测试定义类型别名。
      说    明：对应 std::pair<const char*, void (*)()>，用于测试中的测试。
     ***************************************************************************/
    using Test = std::pair<const char*, void (*)()>;
    for (const auto& [name, run] :
         std::array<Test, 7>{{{"注册与开场", CatalogAndOpening},
                              {"饕餮", Taotie},
                              {"美杜莎", Medusa},
                              {"巨人", Giant},
                              {"镜中人", Mirror},
                              {"米诺陶洛斯", Minotaur},
                              {"堕落天使", Angel}}}) {
      scenario = name;
      run();
    }
    std::cout << "[PASS] 六位阶段 Boss、随从、单双人正式战斗及状态时序\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << scenario << ": " << error.what() << '\n';
    return 1;
  }
}
