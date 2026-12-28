/***************************************************************************
  文件名称：AdventureContentTests.cpp
  功    能：验证冒险内容相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 AdventureContent、CardRewards、PotionCatalog 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <utility>

#include "Content/AdventureContent.h"
#include "Content/CardRewards.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr PlayerId kFirst{1}, kSecond{2};
constexpr BattleId kBattle{1}, kNext{2};
constexpr EncounterGroup kOpening{EncounterPool::Weak, 1, 1};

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
  功    能：保存首个选择相关的calls。
  说    明：继承 DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct FirstPick final : DecisionRandom {
  unsigned calls = 0;
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：以 0 为依据。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count > 0, "不应从空池抽牌");
    ++calls;
    return 0;
  }
};

/***************************************************************************
  函数名称：Warrior
  功    能：获取战士信息。
  输入参数：无。
  返 回 值：玩家入场配置。
  说    明：处理过程中调用 NewPlayer。
 ***************************************************************************/
PlayerSetup Warrior() {
  return std::get<PlayerSetup>(NewPlayer(kFirst, kIroncladCharacter));
}
/***************************************************************************
  函数名称：Hunter
  功    能：获取猎手信息。
  输入参数：无。
  返 回 值：玩家入场配置。
  说    明：处理过程中调用 NewPlayer。
 ***************************************************************************/
PlayerSetup Hunter() {
  return std::get<PlayerSetup>(NewPlayer(kSecond, kSilentCharacter));
}
/***************************************************************************
  函数名称：Ronin
  功    能：获取浪人信息。
  输入参数：id：玩家身份，默认为 kFirst。
  返 回 值：玩家入场配置。
  说    明：处理过程中调用 NewPlayer。
 ***************************************************************************/
PlayerSetup Ronin(PlayerId id = kFirst) {
  return std::get<PlayerSetup>(NewPlayer(id, kRoninCharacter));
}

/***************************************************************************
  函数名称：BossReady
  功    能：取得首领准备状态。
  输入参数：hero：角色节点。
  返 回 值：玩家入场配置。
  说    明：处理过程中调用 hero.permanentDeck.assign、CardId。
 ***************************************************************************/
PlayerSetup BossReady(PlayerSetup hero) {
  // 保留角色、生命、遗物和牌组张数；多血量首领仍以正式卡牌稳定击败。
  hero.permanentDeck.assign(hero.permanentDeck.size(),
                            {CardId(CardPool::Colorless, 53), true});
  return hero;
}

/***************************************************************************
  函数名称：CheckSetup
  功    能：验证入场配置的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Check、Hunter。
 ***************************************************************************/
void CheckSetup() {
  auto hero = Warrior();
  Check(hero.permanentDeck.size() == 10 && hero.hp == 80 && hero.relics.empty(),
        "战后遗物不能作为战斗钩子传入");
  const auto hunter = Hunter();
  Check(hunter.permanentDeck.size() == 12 && hunter.hp == 70 &&
            hunter.relics == std::vector<RelicDefinitionId>{kSnakeRing},
        "猎手缺少完整初始牌组或蛇戒");
  const auto ronin = Ronin();
  const auto starters = StarterDeck(CardPool::Ronin);
  Check(ronin.hp == 75 && ronin.maxHp == 75 &&
            ronin.relics == std::vector<RelicDefinitionId>{kMindsEye} &&
            ronin.permanentDeck.size() == 10 &&
            std::equal(ronin.permanentDeck.begin(), ronin.permanentDeck.end(),
                       starters.begin(), starters.end(),
                       [](const auto& actual, const auto& expected) {
                         return actual.definition == expected.definition &&
                                !actual.upgraded;
                       }),
        "浪人初始生命、心眼或完整初始牌组错误");
  Check(
      std::get<PlayerSetupIssue>(NewPlayer(kFirst, CharacterDefinitionId{})) ==
          PlayerSetupIssue::CharacterUnavailable,
      "不能创建未知角色");
  hero.relics = {kMindsEye};
  Check(std::get<PlayerSetupIssue>(PreparePlayer(hero)) ==
            PlayerSetupIssue::RelicUnavailable,
        "心眼只属于浪人");
  hero.hp = 39;
  hero.relics = {kBurningBlood};
  hero.permanentDeck = {{CardId(CardPool::Ironclad, 1), true}};
  auto adjusted = std::get<PlayerSetup>(PreparePlayer(hero));
  Check(adjusted.hp == 39 && adjusted.permanentDeck.size() == 1 &&
            adjusted.permanentDeck.front().upgraded && adjusted.relics.empty(),
        "覆盖了既有开局调整");
  hero.relics = {BossRelicId(StageBoss::Minotaur, 2)};
  Check(std::holds_alternative<PlayerSetup>(PreparePlayer(hero)),
        "新版战旗未发布");
  hero.relics = {BossRelicId(StageBoss::Minotaur, 1)};
  Check(std::get<PlayerSetupIssue>(PreparePlayer(hero)) ==
            PlayerSetupIssue::RelicUnavailable,
        "未实现的断角不应发布");
  hero.relics = {RelicDefinitionId{6201}};
  Check(std::get<PlayerSetupIssue>(PreparePlayer(hero)) ==
            PlayerSetupIssue::RelicUnavailable,
        "战士不能携带猎手商店专属遗物");
  hero.relics.clear();
  hero.permanentDeck = {{CardId(CardPool::Colorless, 20), true}};
  Check(std::holds_alternative<PlayerSetup>(PreparePlayer(hero)),
        "已发布的致盲+应可装配");
  hero.permanentDeck = {{CardId(CardPool::Ironclad, 502), false},
                        {CardId(CardPool::Ironclad, 502), true}};
  Check(std::holds_alternative<PlayerSetup>(PreparePlayer(hero)),
        "腐化两种形态应可装配");
  const auto temptation = CardId(CardPool::Special, 6);
  const auto* temporary = BattleContent().findCard(temptation);
  hero.permanentDeck.push_back({temptation, false});
  Check(temporary && temporary->base.battleOnly &&
            !temporary->base.unplayable &&
            std::get<PlayerSetupIssue>(PreparePlayer(hero)) ==
                PlayerSetupIssue::CardUnavailable,
        "可打出的战斗专属诱惑不能装入正式永久牌组");
  // 发布不等于可主动打出；T21 只能换定义升阶，不能使用升级布尔值。
  hero.permanentDeck = {{CardId(CardPool::Ronin, 222), true},
                        {CardId(CardPool::Special, 5), false},
                        {CardId(CardPool::Special, 7), false}};
  Check(std::holds_alternative<PlayerSetup>(PreparePlayer(hero)),
        "禁打但已发布的形态应可装配");
  const std::vector<DeckEntry> unavailable{
      {CardDefinitionId{}, false},
      {CardId(CardPool::Event, 11), true},
      {CardId(CardPool::Colorless, 19), false},
      {CardId(CardPool::Special, 7), true},
      {CardId(CardPool::Special, 5), true},
      {CardId(CardPool::Special, 6), true}};
  for (const auto& card : unavailable) {
    hero.permanentDeck = {card};
    Check(std::get<PlayerSetupIssue>(PreparePlayer(hero)) ==
              PlayerSetupIssue::CardUnavailable,
          "不能跳过未发布的卡牌形态");
  }
  hero.hp = 0;
  Check(std::get<PlayerSetupIssue>(PreparePlayer(hero)) ==
            PlayerSetupIssue::InvalidHp,
        "不能用非法生命开战");
}

/***************************************************************************
  类型名称：Run
  功    能：保存执行相关的游戏、核心、内容。
  说    明：通过 Start、Submit、PlayToEnd 提供相关操作。
 ***************************************************************************/
struct Run {
  GameState game;
  BattleSystem core{BattleContent()};
  AdventureContent content{game, core};
  std::map<PlayerId, ClientSequence> sequences;

  /***************************************************************************
    函数名称：Run
    功    能：初始化 Run 对象，接收玩家。
    输入参数：players：参与本局的玩家列表。
    返 回 值：无。
    说    明：由 Run 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit Run(std::vector<PlayerSetup> players)
      : game(BattleContent(), std::move(players)) {}

  /***************************************************************************
    函数名称：Start
    功    能：启动当前测试场景。
    输入参数：room：房间标识；id：本次战斗的场次编号，默认为 kBattle；seed：用于复现随机序列的种子，
              默认为 42。
    返 回 值：当前发布状态的快照副本。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  BattleSnapshot Start(BattleEncounter room, BattleId id = kBattle,
                       std::uint64_t seed = 42) {
    const auto result = content.Start(id, seed, room);
    if (result.error || result.update.stopped || !result.update.frame) {
      throw std::runtime_error(
          "开战未返回首帧，原因=" +
          std::to_string(result.error ? static_cast<int>(*result.error) : -1) +
          ", 停止=" +
          std::to_string(result.update.stopped
                             ? static_cast<int>(*result.update.stopped)
                             : -1));
    }
    sequences.clear();
    return result.update.frame->snapshot;
  }

  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：player：玩家身份；command：待提交的战斗操作。
    返 回 值：本次产生的命令回执及可选状态帧。
    说    明：处理过程中调用 core.submit、core.snapshot、Check。
   ***************************************************************************/
  BattleUpdate Submit(PlayerId player, BattleCommand command) {
    const auto sequence = ++sequences[player];
    const auto update =
        core.submit(player, {core.snapshot().stamp, player, CommandId{sequence},
                             sequence, std::move(command)});
    Check(!update.stopped && !update.results.empty() && update.frame &&
              update.results.front().error == CommandError::None,
          "战斗命令未正常受理");
    return update;
  }

  // 完整初始牌组只出付得起的攻击牌，其他时间结束回合；不改内部状态。
  /***************************************************************************
    函数名称：PlayToEnd
    功    能：出牌转为结束。
    输入参数：attack：是否当前攻击。
    返 回 值：当前发布状态的快照副本。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  BattleSnapshot PlayToEnd(bool attack) {
    for (int step = 0; step < 250; ++step) {
      const auto s = core.snapshot();
      if (s.outcome) return s;
      const auto seat = std::find_if(
          s.players.begin(), s.players.end(),
          [](const auto& p) { return p.combatant.hp > 0 && !p.ready; });
      const auto enemy =
          std::find_if(s.enemies.begin(), s.enemies.end(),
                       [](const auto& e) { return e.combatant.hp > 0; });
      Check(seat != s.players.end() && enemy != s.enemies.end(),
            "无可行动席位或敌人");
      BattleCommand next = EndTurnCommand{};
      if (attack) {
        for (const auto& card : seat->hand) {
          const auto* definition = BattleContent().findCard(card.definition);
          Check(definition && (!card.upgraded || definition->upgraded) &&
                    card.energyCost >= 0,
                "手牌形态未发布或实际报价非法");
          const auto& form =
              card.upgraded ? *definition->upgraded : definition->base;
          if (form.cardClass != CardClass::Attack || form.unplayable ||
              card.energyCost > seat->energy ||
              (form.playCondition == PlayCondition::OwnDrawEmpty &&
               seat->piles.draw))
            continue;
          std::vector<EntityId> targets;
          if (form.playTargets.domain == TargetDomain::LivingEnemies)
            targets.push_back(enemy->combatant.id);
          else
            Check(form.playTargets.domain == TargetDomain::None,
                  "该攻击需要额外的目标选择");
          next = PlayCardCommand{card.id, std::move(targets)};
          break;
        }
      }
      Submit(seat->player, std::move(next));
    }
    throw std::runtime_error("未按预期结束战斗");
  }
};

/***************************************************************************
  函数名称：MobHpMultiplier
  功    能：取得普通敌人生命值倍率。
  输入参数：stage：当前章节；duo：是否双人。
  返 回 值：普通敌人生命值倍率。
  说    明：供冒险内容相关用例使用。
 ***************************************************************************/
int MobHpMultiplier(int stage, bool duo) {
  return !duo ? 10 : stage == 1 ? 22 : 24;
}

/***************************************************************************
  函数名称：ExpectedScaled
  功    能：取得预期缩放后。
  输入参数：solo：单人；multiplier：以十分之一为单位的倍率分子。
  返 回 值：预期缩放后。
  说    明：供冒险内容相关用例使用。
 ***************************************************************************/
int ExpectedScaled(int solo, int multiplier) {
  return (solo * multiplier + 9) / 10;
}

/***************************************************************************
  函数名称：MobProfile
  功    能：取得普通敌人档位。
  输入参数：stage：当前章节。
  返 回 值：敌人缩放档位。
  说    明：供冒险内容相关用例使用。
 ***************************************************************************/
EnemyScalingProfile MobProfile(int stage) {
  return stage == 1   ? EnemyScalingProfile::Stage1
         : stage == 2 ? EnemyScalingProfile::Stage2
                      : EnemyScalingProfile::Stage3Mobs;
}

/***************************************************************************
  函数名称：CheckEncounters
  功    能：验证遭遇的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Hunter、MonsterEncounters。
 ***************************************************************************/
void CheckEncounters() {
  std::map<BattleId, std::vector<int>> soloHpByBattle;
  for (bool duo : {false, true}) {
    std::vector<PlayerSetup> players{Warrior()};
    if (duo) players.push_back(Hunter());
    // 确保两个席位都能承受各阵容的首轮攻击，沿用正式牌组和遗物。
    for (auto& player : players) player.hp = player.maxHp = 200;
    Run run(players);
    std::uint64_t total = 0;
    const auto verify = [&](BattleEncounter room, const EnemyLineup& lineup) {
      const auto id = BattleId{++total};
      const auto s = run.Start(room, id);
      Check(s.stamp.round == 1 && s.enemies.size() == lineup.size() &&
                s.players.size() == players.size() &&
                s.players[0].hand.size() == 5 &&
                (!duo || s.players[1].hand.size() == 7),
            "首轮阵容或手牌错误");
      const auto* boss = std::get_if<StageBoss>(&room);
      const bool ores = boss && *boss == StageBoss::Taotie;
      const bool cherubs = boss && *boss == StageBoss::Angel;
      const int stage = boss ? (static_cast<int>(*boss) + 1) / 2
                             : std::get<EncounterGroup>(room).stage;
      const int multiplier =
          boss && stage == 3 && duo ? 26 : MobHpMultiplier(stage, duo);
      auto& soloHp = soloHpByBattle[id];
      int openingDamage = 0;
      for (std::size_t i = 0; i < lineup.size(); ++i) {
        const auto& enemy = s.enemies[i];
        const auto* def = BattleContent().findEnemy(lineup[i]);
        const bool dormant = ores && i > 0;
        Check(def != nullptr, "首轮敌人定义缺失");
        const int maxHp = enemy.combatant.maxHp;
        if (!duo) {
          const bool validHp =
              def->monster == MonsterMechanic::BatSwarm
                  ? maxHp >= 13 && maxHp <= 15
              : def->monster == MonsterMechanic::InfectionMinion
                  ? maxHp >= 21 && maxHp <= 23
                  : maxHp == def->maxHp;
          Check(validHp, "单人首轮敌人生命错误");
          soloHp.push_back(maxHp);
        }
        Check(maxHp == ExpectedScaled(soloHp.at(i), multiplier) &&
                  enemy.combatant.hp == (dormant ? 0 : maxHp) &&
                  enemy.intent.has_value() != dormant &&
                  enemy.combatant.block ==
                      ExpectedScaled(def->openingBlock, multiplier),
              "首轮意图、待召唤矿石或敌人生命与格挡倍率错误");
      }
      if (boss) {
        /***************************************************************************
          类型名称：Opening
          功    能：保存开场相关的单人、移动。
          说    明：包含 solo、move 字段。
         ***************************************************************************/
        struct Opening {
          int solo, damage, segments;
          unsigned move;
        };
        constexpr Opening openings[] = {{140, 10, 1, 101}, {135, 5, 2, 201},
                                        {210, 16, 1, 301}, {195, 16, 1, 401},
                                        {285, 18, 1, 501}, {270, 16, 1, 601}};
        const auto expected = openings[static_cast<unsigned>(*boss) - 1];
        const auto& leader = s.enemies.front();
        openingDamage = expected.damage * expected.segments + (cherubs ? 8 : 0);
        Check(s.enemies.size() == (ores || cherubs ? 3u : 1u) &&
                  leader.combatant.hp ==
                      ExpectedScaled(expected.solo, multiplier) &&
                  leader.intent->moveId == expected.move,
              "阶段 Boss 开场阵容、生命或首招不符");
        unsigned segments = 0;
        for (const auto& preview : leader.intent->previews) {
          if (preview.kind != IntentKind::Attack) continue;
          Check(preview.amount == expected.damage,
                "阶段 Boss 首招单段伤害错误");
          segments += preview.repetitions;
        }
        Check(segments == static_cast<unsigned>(expected.segments),
              "阶段 Boss 首招段数错误");
        if (cherubs) {
          Check(
              s.enemies[1].combatant.hp == ExpectedScaled(48, multiplier) &&
                  s.enemies[2].combatant.hp == ExpectedScaled(48, multiplier) &&
                  s.enemies[1].intent->moveId == 611 &&
                  s.enemies[2].intent->moveId == 621,
              "小天使甲乙生命、顺序或首招错误");
        }
      }
      BattleUpdate end;
      for (const auto& seat : players)
        end = run.Submit(seat.player, EndTurnCommand{});
      const auto second = run.core.snapshot();
      Check(second.stamp.round == 2, "敌人行动未结束");
      if (duo) {
        const auto draws = std::count_if(
            end.frame->events.begin(), end.frame->events.end(),
            [](const auto& event) {
              const auto* drawn = std::get_if<CardDrawnEvent>(&event.data);
              return drawn && drawn->player == kSecond;
            });
        Check(draws == 5,
              "蛇戒不应在第二轮额外抽牌；敌人塞入手牌的灼伤不算抽牌");
      }
      if (boss) {
        for (std::size_t i = 0; i < players.size(); ++i) {
          Check(second.players[i].combatant.hp == players[i].hp - openingDamage,
                "阶段 Boss 首轮攻击及小天使压制应分别命中每名玩家");
        }
      }
      if (ores) {
        for (std::size_t i = 1; i <= 2; ++i) {
          Check(second.enemies[i].combatant.id == s.enemies[i].combatant.id &&
                    second.enemies[i].combatant.hp ==
                        ExpectedScaled(12, multiplier) &&
                    !second.enemies[i].intent,
                "掘地后应激活原站位的两块矿石，不为矿石安排行动");
        }
      }
      Check(!run.content.Finish() && !run.content.Cancel(BattleId{999}) &&
                run.content.Cancel(id),
            "非终局误结算或无法取消房间");
    };
    for (const auto& group : MonsterEncounters()) {
      verify(group.key, ResolveEncounter(group.key, players.size()).value());
    }
    for (const auto& boss : StageBosses())
      verify(boss.boss, BossLineup(boss.boss, players.size()));
    Check(total == 39, "遗漏普通怪、精英或阶段 Boss");
  }
}

/***************************************************************************
  函数名称：CheckSurvivor
  功    能：验证生存者的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckSurvivor() {
  Run run({Hunter()});
  const auto survivor = CardId(CardPool::Silent, 4);
  for (std::uint64_t seed = 1; seed <= 32; ++seed) {
    const auto s = run.Start(kOpening, BattleId{seed}, seed);
    const auto& hand = s.players.front().hand;
    const auto card = std::find_if(hand.begin(), hand.end(), [=](auto c) {
      return c.definition == survivor;
    });
    if (card == hand.end()) {
      Check(run.content.Cancel(s.stamp.battle), "取消重试失败");
      continue;
    }
    const auto played = run.Submit(kSecond, PlayCardCommand{card->id, {}});
    const auto& pending = played.frame->snapshot.pendingChoice;
    Check(played.results.front().state == CommandState::WaitingForInput &&
              pending && pending->owner == kSecond &&
              pending->options.size() == 6,
          "生存者应等待选择一张其他手牌");
    const auto discard = std::get<CardInstanceId>(pending->options.front());
    const auto reply =
        run.Submit(kSecond, ChooseCardsCommand{pending->request, {discard}});
    const auto& seat = reply.frame->snapshot.players.front();
    Check(!reply.frame->snapshot.pendingChoice && reply.results.size() == 2 &&
              reply.results.back().state == CommandState::Resolved &&
              seat.combatant.block == 8 && seat.hand.size() == 5 &&
              seat.energy == 2 && seat.piles.discard == 2 &&
              run.game.players().front().permanentDeck.size() == 12,
          "选牌恢复扣费、格挡或写回错误");
    return;
  }
  throw std::runtime_error("完整初始牌组没有抽到生存者");
}

/***************************************************************************
  函数名称：CheckRoninPrep
  功    能：验证浪人准备的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Ronin、run.Start。
 ***************************************************************************/
void CheckRoninPrep() {
  const auto prep = CardId(CardPool::Ronin, 4);
  for (bool upgraded : {false, true}) {
    auto player = Ronin();
    for (auto& entry : player.permanentDeck)
      if (entry.definition == prep) entry.upgraded = upgraded;
    Run run({player});
    bool exercised = false;
    for (std::uint64_t seed = 1; seed <= 32; ++seed) {
      const auto s = run.Start(StageBoss::Taotie, BattleId{seed}, seed);
      const auto& seat = s.players.front();
      Check(seat.energy == 3 && seat.hand.size() == 5 && seat.piles.draw == 5 &&
                seat.combatant.hp == 75,
            "浪人完整牌组首轮资源错误");
      const auto card =
          std::find_if(seat.hand.begin(), seat.hand.end(),
                       [prep](const auto& c) { return c.definition == prep; });
      if (card == seat.hand.end()) {
        Check(run.content.Cancel(s.stamp.battle), "取消重试浪人开局失败");
        continue;
      }
      const auto play = run.Submit(kFirst, PlayCardCommand{card->id, {}});
      const auto& waiting = play.frame->snapshot;
      const auto& choice = waiting.pendingChoice;
      Check(play.results.front().state == CommandState::WaitingForInput &&
                choice && choice->owner == kFirst &&
                choice->rule.domain == TargetDomain::OwnHand &&
                choice->options.size() == 4 &&
                waiting.players[0].combatant.block == (upgraded ? 10 : 7),
            "预备应先给盾再等待本人选择");
      const auto selected = std::get<CardInstanceId>(choice->options.front());
      const auto reply =
          run.Submit(kFirst, ChooseCardsCommand{choice->request, {selected}});
      const auto& done = reply.frame->snapshot.players.front();
      Check(!reply.frame->snapshot.pendingChoice && reply.results.size() == 2 &&
                reply.results.back().state == CommandState::Resolved &&
                done.energy == 2 && done.hand.size() == 3 &&
                done.piles.draw == 6 && done.piles.discard == 1,
            "预备恢复后应只扣一次能量，选中牌进入抽牌堆而非弃牌堆");
      const auto turn = run.Submit(kFirst, EndTurnCommand{});
      const auto& next = turn.frame->snapshot.players.front();
      Check(next.combatant.hp == (upgraded ? 75 : 72) &&
                next.hand.size() == (upgraded ? 6u : 5u) &&
                next.hand.front().id == selected &&
                run.game.players().front().permanentDeck.size() == 10,
            "预备应使指定实例最先抽回；未挡住的 3 点伤害会阻止心眼额外抽牌");
      exercised = true;
      break;
    }
    Check(exercised, "完整浪人牌组未找到预备");
  }
}

/***************************************************************************
  函数名称：Stacks
  功    能：查询指定状态的层数。
  输入参数：entity：参与本次结算的实体；id：状态类型编号。
  返 回 值：该状态的层数。
  说    明：供冒险内容相关用例使用。
 ***************************************************************************/
int Stacks(const CombatantView& entity, StatusTypeId id) {
  for (const auto& status : entity.statuses)
    if (status.type == id) return status.stacks;
  return 0;
}

/***************************************************************************
  函数名称：CheckRoninCombat
  功    能：验证浪人战斗的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckRoninCombat() {
  // 小牌组保证首轮技能链到手；实战只经命令结算，不给内部状态或敌人手工加层。
  auto attacker = Ronin();
  auto defender = Ronin(kSecond);
  const auto card = [](unsigned n) { return CardId(CardPool::Ronin, n); };
  const auto blind = CardId(CardPool::Colorless, 20);
  const auto guard = CardId(CardPool::Colorless, 4);
  attacker.permanentDeck = {
      {card(3), false}, {card(104), false}, {card(1), false}, {blind, false}};
  const auto weakPotion = static_cast<PotionDefinitionId>(PotionId::WeakPotion);
  attacker.potions = {weakPotion, weakPotion};
  attacker.potionCapacity = 2;
  defender.hp = 73;
  defender.permanentDeck = {{card(3), true},
                            {card(2), true},
                            {card(215), false},
                            {card(215), true},
                            {guard, false}};
  Run run({attacker, defender});
  const auto start = run.Start(StageBoss::Taotie);
  const auto target = start.enemies.front().combatant.id;
  const auto playCard = [&](std::size_t index, CardDefinitionId definition,
                            std::vector<EntityId> targets) {
    const auto snapshot = run.core.snapshot();
    const auto& player = snapshot.players[index];
    for (const auto& held : player.hand) {
      if (held.definition == definition)
        return run.Submit(player.player, PlayCardCommand{held.id, targets});
    }
    throw std::runtime_error("浪人实战测试缺牌");
  };
  const auto play = [&](std::size_t index, unsigned n,
                        std::vector<EntityId> targets = {}) {
    return playCard(index, card(n), std::move(targets));
  };
  // 三次正式减益消耗双人饕餮开场的三层人工制品，不让虚弱改变攻击测试。
  Check(Stacks(start.enemies.front().combatant, kArtifactStatus) == 3,
        "双人饕餮开场人工制品不符");
  run.Submit(kFirst, UsePotionCommand{weakPotion, {target}, 0});
  run.Submit(kFirst, UsePotionCommand{weakPotion, {target}, 0});
  playCard(0, blind, {target});
  play(0, 3);
  const auto thrust = play(0, 104, {target});
  const auto& torn = thrust.frame->snapshot.enemies.front().combatant;
  Check(
      Stacks(thrust.frame->snapshot.players[0].combatant, kFocusStatus) == 2 &&
          Stacks(torn, kRendStatus) == 1 &&
          start.enemies[0].combatant.hp - torn.hp == 8 + 2,
      "突刺先按两层普通专注加伤，再施加撕裂");
  const auto hit = play(0, 1, {target});
  Check(torn.hp - hit.frame->snapshot.enemies[0].combatant.hp == 10 &&
            hit.frame->snapshot.players[0].energy == 0,
        "两层专注对撕裂目标的打击应造成 6+4 伤害");

  play(1, 3);
  for (const auto amount : {2, 0}) {
    const auto drink = play(1, 215);
    int events = 0;
    for (const auto& event : drink.frame->events) {
      if (const auto* heal = std::get_if<HpHealedEvent>(&event.data)) {
        Check(heal->player == kSecond && heal->amount == amount,
              "治疗事件必须记录本人的实际增量");
        ++events;
      }
    }
    Check(drink.frame->snapshot.players[1].combatant.hp == 75 &&
              events == (amount ? 1 : 0),
          "治疗应封顶，满血不应再发布事件");
  }
  play(1, 2);
  playCard(1, guard, {});  // 8 + 4 格挡完整挡住新版掘地的 10 点攻击。
  run.Submit(kFirst, EndTurnCommand{});
  const auto turn = run.Submit(kSecond, EndTurnCommand{});
  const auto& seats = turn.frame->snapshot.players;
  Check(
      Stacks(turn.frame->snapshot.enemies.front().combatant, kRendStatus) == 0,
      "敌人行动结束后应扣除一层撕裂");
  Check(seats[0].combatant.hp == 65 &&
            Stacks(seats[0].combatant, kFocusStatus) == 0 &&
            seats[1].combatant.hp == 65 &&
            Stacks(seats[1].combatant, kFocusStatus) == 2,
        "本人敌方攻击失血才清专注；队友完全格挡后受毒伤仍保留专注");
}

/***************************************************************************
  函数名称：CheckDarkShackles
  功    能：验证黑暗枷锁的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、CardId、Check。
 ***************************************************************************/
void CheckDarkShackles() {
  for (bool upgraded : {false, true}) {
    auto hero = Warrior();
    const auto shackles = CardId(CardPool::Colorless, 1);
    const auto trip = CardId(CardPool::Colorless, 28);
    hero.permanentDeck = {
        {shackles, upgraded}, {trip, false}, {trip, false}, {trip, false}};
    Check(std::holds_alternative<PlayerSetup>(PreparePlayer(hero)),
          "黑暗镣铐两种形态均应可装配");
    Run run({hero});
    const auto start = run.Start(StageBoss::Angel);
    const auto& hand = start.players.front().hand;
    const auto boss = start.enemies.front().combatant.id;
    const auto card =
        std::find_if(hand.begin(), hand.end(),
                     [=](const auto& c) { return c.definition == shackles; });
    Check(card != hand.end() && card->upgraded == upgraded,
          "黑暗镣铐入战形态错误");
    for (const auto& held : hand) {
      if (held.definition == trip)
        run.Submit(kFirst, PlayCardCommand{held.id, {boss}});
    }
    const auto play = run.Submit(kFirst, PlayCardCommand{card->id, {boss}});
    const auto& played = play.frame->snapshot;
    const int reduction = upgraded ? 15 : 9;
    Check(played.players.front().energy == 3 &&
              played.players.front().piles.exhaust == 1 &&
              Stacks(played.enemies.front().combatant,
                     kTemporaryStrengthStatus) == -reduction,
          "黑暗镣铐应零费消耗并使目标临时失去 9/15 点力量");
    const auto turn = run.Submit(kFirst, EndTurnCommand{});
    const auto& next = turn.frame->snapshot;
    Check(
        next.stamp.round == 2 &&
            next.players.front().combatant.hp ==
                hero.hp - (16 - reduction) - 8 &&
            Stacks(next.enemies.front().combatant, kTemporaryStrengthStatus) ==
                0,
        "黑暗镣铐只削减本体俯视的 16 点伤害，不影响随从的 8 点压制，之后失效");
  }
}

/***************************************************************************
  函数名称：CheckMerchantCards
  功    能：验证商人卡牌的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Warrior、run.Start。
 ***************************************************************************/
void CheckMerchantCards() {
  for (const bool wave : {true, false}) {
    DeckEntry entry{CardId(CardPool::Event, wave ? 11 : 21), false};
    for (int tier = 0; tier < 3; ++tier) {
      auto hero = Warrior();
      hero.permanentDeck = {entry};
      Run run({hero});
      // 验证易伤层数，不让新版饕餮的开场人工制品吞掉此测试的唯一减益。
      const auto start = run.Start(kOpening);
      const auto& enemy = start.enemies[0].combatant;
      const auto& hand = start.players[0].hand;
      Check(hand.size() == 1 && !hand[0].upgraded &&
                hand[0].definition ==
                    CardId(CardPool::Event, (wave ? 11 : 21) + tier),
            "T21 应按定义升阶而非使用升级标志");
      const auto play =
          run.Submit(kFirst, PlayCardCommand{hand.front().id, {enemy.id}});
      const auto& s = play.frame->snapshot;
      constexpr int waves[] = {7, 10, 14};
      Check(enemy.hp - s.enemies[0].combatant.hp ==
                    (wave ? waves[tier] : 10 + tier * 4) &&
                s.players[0].combatant.block == (wave ? waves[tier] : 0) &&
                s.players[0].energy == (wave ? 2 : 1) &&
                Stacks(s.enemies[0].combatant, kVulnerableStatus) ==
                    (wave ? 0 : tier + 2),
            "T21 三阶实战伤害、格挡、易伤或费用不符");
      const auto next = NextCardUpgrade(entry);
      Check(next.has_value() == (tier < 2), "T21 不应跳阶或超出三阶");
      if (next) entry = *next;
    }
  }
}

/***************************************************************************
  函数名称：CheckBossAndNextBattle
  功    能：验证首领与下一项战斗的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BossReady、Warrior、Check。
 ***************************************************************************/
void CheckBossAndNextBattle() {
  Run run({BossReady(Warrior())});
  FirstPick random;
  Check(run.content.Start(kBattle, 42, StageBoss{}).error ==
            SetupError::InvalidEncounter,
        "未知 Boss 未拒绝");
  run.Start(StageBoss::Taotie);
  Check(!run.content.OpenCards(kBattle, kFirst, random), "不能提前发奖");
  const auto end = run.PlayToEnd(true);
  Check(end.outcome == BattleOutcome::Victory && !run.content.Cancel(kBattle),
        "应真实击败饕餮");
  const auto result = run.content.Finish();
  Check(result && result->outcome == BattleOutcome::Victory &&
            !run.content.Finish() &&
            result->burningBloodHealing.at(kFirst) == 6 &&
            run.game.players()[0].hp == end.players[0].combatant.hp,
        "终局重复提交、战后治疗计算错误或伪造生命写回");
  const auto* offer = run.content.OpenCards(kBattle, kFirst, random);
  Check(offer && !offer->HasShortfall() && offer->choices.size() == 3 &&
            offer->choices[0].definition != offer->choices[1].definition &&
            offer->choices[1].definition != offer->choices[2].definition &&
            offer->choices[0].definition != offer->choices[2].definition,
        "战士应能正常展示三张不同的稀有奖励");
  for (const auto& entry : offer->choices) {
    const auto* info = FindCardInfo(entry.definition);
    Check(!entry.upgraded && info->rarity == Rarity::Rare &&
              info->CanPlayForm(false),
          "阶段奖励不合法");
  }
  const auto picked = offer->choices[0];
  Check(run.content.OpenCards(kBattle, kFirst, random) == offer &&
            !run.content.ChooseCard(kBattle, kSecond, 0) &&
            !run.content.ChooseCard(kNext, kFirst, 0) &&
            !run.content.ChooseCard(kBattle, kFirst, 3) && !offer->resolved &&
            random.calls == 3 &&
            run.content.Start(kNext, 42, kOpening).error.has_value(),
        "无效回应或重开不能消费奖励");
  Check(run.content.ChooseCard(kBattle, kFirst, 0) && offer->resolved &&
            offer->selected == 0 && !run.content.ChooseCard(kBattle, kFirst, 1),
        "写回或领取次数错误");
  const auto next = run.Start(kOpening, kNext);
  const auto player = run.game.players().front();
  Check(player.permanentDeck.size() == 11 &&
            player.permanentDeck.back().definition == picked.definition &&
            next.players[0].hand.size() + next.players[0].piles.draw == 11 &&
            next.players[0].combatant.hp == end.players[0].combatant.hp &&
            !run.content.OpenCards(kBattle, kFirst, random),
        "下一战丢牌、重置生命或复用旧奖励");
}

/***************************************************************************
  函数名称：CheckSeatRewards
  功    能：验证席位奖励的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Hunter、run.Start。
 ***************************************************************************/
void CheckSeatRewards() {
  FirstPick random;
  Run run({Warrior(), Hunter()});
  run.Start(kOpening);
  Check(run.PlayToEnd(true).outcome == BattleOutcome::Victory &&
            run.content.Finish(),
        "双人普通战未结算");
  const auto* a =
      run.content.OpenCards(kBattle, kFirst, random, {Rarity::Uncommon, true});
  const auto* b = run.content.OpenCards(kBattle, kSecond, random);
  Check(
      a && b && a->choices.size() == 3 && b->choices.size() == 3 &&
          a->choices[0].upgraded &&
          FindCardInfo(a->choices[0].definition)->pool == CardPool::Ironclad &&
          FindCardInfo(b->choices[0].definition)->pool == CardPool::Silent,
      "双人奖励池或形态错误");
  Check(run.content.ChooseCard(kBattle, kFirst, 0) && !b->resolved &&
            run.content.Start(kNext, 42, kOpening).error.has_value() &&
            run.content.ChooseCard(kBattle, kSecond, std::nullopt) &&
            !run.content.ChooseCard(kBattle, kSecond, 0),
        "另一席位未确认时不能覆盖战后选择");
  const auto next = run.Start(kOpening, kNext);
  Check(next.players[0].piles.draw == 6 && next.players[1].piles.draw == 5 &&
            run.game.players()[0].permanentDeck.back().upgraded,
        "领取与跳过后的永久牌组不符");
}

/***************************************************************************
  函数名称：CheckShortfall
  功    能：验证缺额的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Hunter、run.Start。
 ***************************************************************************/
void CheckShortfall() {
  Run run({Warrior(), Hunter()});
  FirstPick rng;
  run.Start(kOpening);
  Check(run.PlayToEnd(true).outcome == BattleOutcome::Victory &&
            run.content.Finish(),
        "稀有奖励战斗未胜利");
  Check(!run.content.ChooseCard(kBattle, kSecond, std::nullopt),
        "检查候选前不能直接跳过");
  const auto pool =
      PlayableRewardCards(CardPool::Silent, true, Rarity::Rare, false);
  const auto count = pool.size();
  // 正式请求至多四张；直接向同一采样器请求超过整池的数量，稳定命中缺额路径。
  AdventureCardOffer shortage{pool, count + 1};
  Check(!SampleDistinct(pool, shortage.required, rng) && !rng.calls &&
            shortage.HasShortfall(),
        "超额请求不能重抽、补重复牌或消耗随机数");
  shortage.required = count;
  Check(!shortage.HasShortfall(), "恰好足额不能报告缺额");
  const auto* offered =
      run.content.OpenCards(kBattle, kSecond, rng, {Rarity::Rare});
  if (count < 3) {
    Check(!offered && rng.calls == 0 &&
              !run.content.ChooseCard(kBattle, kSecond, 0),
          "严格模式缺额不能少发、跨池或消耗随机数");
  } else {
    Check(offered && offered->choices.size() == 3 && rng.calls == 3,
          "稀有池充足时应完整发放");
  }
  Check(run.content.ChooseCard(kBattle, kSecond, std::nullopt) &&
            !run.content.ChooseCard(kBattle, kSecond, std::nullopt),
        "奖励只能由本人显式跳过一次");
  Check(run.content.Start(kNext, 42, kOpening).error &&
            run.content.OpenCards(kBattle, kFirst, rng, {Rarity::Rare}) &&
            run.content.ChooseCard(kBattle, kFirst, 1),
        "猎手缺额不应影响战士领奖");
  run.Start(kOpening, kNext);
  Check(run.game.players()[1].permanentDeck.size() == 12,
        "跳过奖励改变了猎手牌组");
}

/***************************************************************************
  函数名称：ChosenEvent
  功    能：取得已选事件。
  输入参数：id：事件编号；players：参与本局的玩家列表；stage：当前章节，默认为 1。
  返 回 值：事件与房间进度。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
EventRun ChosenEvent(EventId id, const std::vector<EventPlayer>& players,
                     int stage = 1) {
  StageMap map;
  map.stage = stage;
  for (int floor = 1; floor <= 6; ++floor) {
    map.nodes.push_back({1,
                         floor,
                         floor == 6 ? RoomType::Event : RoomType::Shop,
                         {static_cast<MapNodeId>(floor)}});
  }
  map.nodes.push_back({1, 7, RoomType::Campfire, {}});
  std::set<EventId> seen;
  for (const auto& entry : EventCatalog())
    if (entry.id != id) seen.insert(entry.id);
  for (int seed = 0; seed < 32; ++seed) {
    EventRun events(map, seed, seen);
    for (MapNodeId i = 0; i <= 5; ++i)
      Check(bool(events.Enter(i, players)), "进入测试房间失败");
    if (!events.Current()) continue;
    for (const auto& p : players)
      Check(events.Choose(p.player, 0, players), "事件分支选择失败");
    return events;
  }
  throw std::runtime_error("未找到事件测试种子");
}

/***************************************************************************
  函数名称：CheckSpecifiedRetry
  功    能：验证指定重试的行为。
  输入参数：run：所属的执行；events：当前事件房间的流程状态；group：当前处理的组号；
            canceled：战斗场次参数；retry：重试。
  返 回 值：无。
  说    明：处理过程中调用 run.game.players、ResolveEncounter、MobHpMultiplier。
 ***************************************************************************/
void CheckSpecifiedRetry(Run& run, EventRun& events, EncounterGroup group,
                         BattleId canceled, BattleId retry) {
  const auto seats = run.game.players();
  const auto expected = ResolveEncounter(group, seats.size());
  std::optional<BattleSetup> started;
  std::vector<int> originalHp;
  const int multiplier = MobHpMultiplier(group.stage, seats.size() > 1);
  const auto start = [&](BattleId id) {
    const auto result = run.content.StartEvent(events, id, 7, &started);
    Check(result.update.frame && !result.error && !result.update.stopped &&
              started && started->battle == id && started->seed == 7 &&
              started->players.size() == seats.size() &&
              started->enemyScaling == MobProfile(group.stage) && expected &&
              !expected->empty() && started->encounter == *expected,
          "指定战斗开场配置与对应人数的有序阵容不符");
    const auto& s = result.update.frame->snapshot;
    Check(s.stamp.battle == id && s.stamp.round == 1 &&
              s.enemies.size() == expected->size() &&
              events.Current()->battle == id &&
              events.Rooms().NormalBattles() == 0 &&
              events.Rooms().Visited(5)->outcome ==
                  QuestionOutcome::SpecifiedBattle &&
              !events.Rooms().Visited(5)->encounter,
          "指定战斗首帧或问号记录错误");
    for (std::size_t i = 0; i < expected->size(); ++i) {
      const auto* monster = MonsterForDefinition(expected->at(i));
      Check(monster != nullptr, "指定战斗敌人定义缺失");
      const auto& unit = s.enemies[i].combatant;
      const int soloHp = monster->solo.maxHp;
      const bool rolled = monster->ability == MonsterMechanic::BatSwarm ||
                          monster->ability == MonsterMechanic::InfectionMinion;
      const bool validHp =
          unit.maxHp == ExpectedScaled(soloHp, multiplier) ||
          (rolled && (unit.maxHp == ExpectedScaled(soloHp - 1, multiplier) ||
                      unit.maxHp == ExpectedScaled(soloHp - 2, multiplier)));
      Check(validHp && unit.hp == unit.maxHp &&
                unit.block ==
                    ExpectedScaled(monster->opening.block, multiplier) &&
                s.enemies[i].intent,
            "指定战斗敌人顺序、首轮生命、格挡或意图错误");
      if (id == canceled)
        originalHp.push_back(unit.maxHp);
      else
        Check(unit.maxHp == originalHp.at(i), "指定战斗重试改变敌人生命掷值");
    }
    for (std::size_t i = 0; i < seats.size(); ++i) {
      const auto& p = started->players[i];
      Check(p.player == seats[i].player && p.character == seats[i].character &&
                p.hp == seats[i].hp && p.relics == seats[i].relics &&
                s.players.at(i).combatant.hp == p.hp,
            "指定战斗丢失席位、生命或战斗遗物");
    }
  };
  start(canceled);
  Check(
      run.content.CancelEvent(events, canceled) &&
          events.Current()->phase == EventPhase::Chosen &&
          !run.content.StartEvent(events, canceled, 7, &started).update.frame &&
          !started && !events.Current()->battle,
      "指定战取消后复用旧场次或失败仍输出旧配置");
  start(retry);
}

/***************************************************************************
  函数名称：CheckSpecifiedBattles
  功    能：验证指定战斗的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、Hunter、seat.permanentDeck.assign。
 ***************************************************************************/
void CheckSpecifiedBattles() {
  constexpr EventId local[] = {EventId::Y02, EventId::Z02, EventId::D02};
  for (bool duo : {false, true}) {
    std::vector<PlayerSetup> seats{Warrior()};
    if (duo) seats.push_back(Hunter());
    std::vector<EventPlayer> players;
    for (auto& seat : seats) {
      // 固定攻击牌，三图都经真实首胜进入加赛选择，不依赖初始牌组的抽牌顺序。
      seat.permanentDeck.assign(
          10, DeckEntry{CardId(CardPool::Colorless, 53), true});
      players.push_back({seat.player, seat.hp, seat.maxHp, 99,
                         FindCharacterInfo(seat.character)->pool,
                         seat.permanentDeck});
      players.back().hasUncommonRelic = true;
    }
    for (int stage = 1; stage <= 3; ++stage) {
      // 专属遗物战只在目录模式验证阵容；正式冒险仍须通过实装门禁。
      Run challenge(seats);
      auto event = ChosenEvent(local[stage - 1], players, stage);
      CheckSpecifiedRetry(challenge, event, {EncounterPool::Weak, stage, 3},
                          kBattle, kNext);

      Run arena(seats);
      auto match = ChosenEvent(EventId::T23, players, stage);
      CheckSpecifiedRetry(arena, match, {EncounterPool::Weak, stage, 1},
                          kBattle, kNext);
      const auto end = arena.PlayToEnd(true);
      Check(end.outcome == BattleOutcome::Victory && arena.content.Finish() &&
                arena.content.CloseEvent(match) &&
                match.Current()->phase == EventPhase::Rematch,
            "擂台首胜未进入加赛选择");
      auto survivors = players;
      for (std::size_t i = 0; i < survivors.size(); ++i)
        survivors[i].hp = end.players[i].combatant.hp;
      for (const auto& p : survivors)
        Check(match.Choose(p.player, 1, survivors), "无法共同选择加赛");
      CheckSpecifiedRetry(arena, match,
                          {EncounterPool::Strong, stage, stage == 2 ? 4 : 1},
                          BattleId{3}, BattleId{4});
    }
  }
}

/***************************************************************************
  函数名称：CheckEventBattles
  功    能：验证事件战斗的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、ChosenEvent、Check。
 ***************************************************************************/
void CheckEventBattles() {
  const auto hero = Warrior();
  EventPlayer player{
      kFirst, hero.hp, hero.maxHp, 99, CardPool::Ironclad, hero.permanentDeck};
  player.hasUncommonRelic = true;
  FirstPick rng;
  Run normal({hero});
  auto escort = ChosenEvent(EventId::T06, {player});
  Check(normal.content.StartEvent(escort, kBattle, 7).update.frame &&
            escort.Rooms().NormalBattles() == 1 &&
            !normal.content.Cancel(kBattle) &&
            normal.content.CancelEvent(escort, kBattle),
        "事件战斗启动或中断错误");
  const auto firstGroup = escort.Rooms().Visited(5)->encounter.value();
  Check(!normal.content.StartEvent(escort, kBattle, 7).update.frame &&
            normal.content.StartEvent(escort, kNext, 7).update.frame &&
            escort.Rooms().NormalBattles() == 1 &&
            escort.Rooms().Visited(5)->encounter->group == firstGroup.group,
        "取消后复用旧编号或重新消耗普通池");
  Check(normal.PlayToEnd(true).outcome == BattleOutcome::Victory &&
            normal.content.Finish() && !normal.content.CloseEvent(escort) &&
            !escort.Settle({player}) &&
            normal.content.OpenCards(kNext, kFirst, rng) &&
            normal.content.ChooseCard(kNext, kFirst, 0) &&
            normal.content.CloseEvent(escort) &&
            !normal.content.CloseEvent(escort),
        "先完成普通奖励再结算护送");
  const auto payout = escort.Settle({player});
  Check(
      payout && payout->changes[0].goldDelta == 20 && !escort.Settle({player}),
      "护送额外奖励重复或丢失");

  Run arena({hero});
  auto events = ChosenEvent(EventId::T23, {player});
  Check(arena.content.StartEvent(events, kBattle, 7).update.frame &&
            arena.PlayToEnd(true).outcome == BattleOutcome::Victory &&
            arena.content.Finish() &&
            !arena.content.OpenCards(kBattle, kFirst, rng) &&
            arena.content.CloseEvent(events) &&
            events.Current()->phase == EventPhase::Rematch &&
            !events.Settle({player}),
        "擂台首胜提前发奖");
  player.hp = arena.game.players().front().hp;
  Check(events.Choose(kFirst, 1, {player}), "无法选择加赛");
  std::optional<BattleSetup> started;
  const auto second = arena.content.StartEvent(events, kNext, 7, &started);
  const auto overseer = ResolveEncounter({EncounterPool::Strong, 1, 1}, 1);
  Check(
      second.update.frame && started && overseer &&
          started->encounter == *overseer &&
          second.update.frame->snapshot.players[0].combatant.hp == player.hp &&
          second.update.frame->snapshot.enemies.size() == 1 &&
          second.update.frame->snapshot.enemies[0].combatant.hp == 56 &&
          events.Rooms().NormalBattles() == 0,
      "加赛应为单个 56 生命的 S01 重锤监工，不重置生命或消耗普通战斗保护");
  arena.sequences.clear();
  Check(arena.PlayToEnd(true).outcome == BattleOutcome::Victory &&
            arena.content.Finish() && arena.content.CloseEvent(events),
        "加赛胜利结算失败");
  const auto prize = events.Settle({player});
  Check(prize && prize->changes[0].request == EventRequest::UncommonRelic &&
            !prize->changes[0].goldDelta && !events.Settle({player}),
        "加赛不应兼得金币和遗物");

  Run loser({hero});
  auto lost = ChosenEvent(EventId::Y02, {player});
  Check(loser.content.StartEvent(lost, kBattle, 7).update.frame &&
            loser.PlayToEnd(false).outcome == BattleOutcome::Defeat &&
            loser.content.Finish() && loser.content.CloseEvent(lost) &&
            !lost.Settle({player}) &&
            lost.Current()->phase == EventPhase::Defeat,
        "指定战斗失败不能领奖");
}

/***************************************************************************
  函数名称：CheckFailurePaths
  功    能：验证失败路径的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Warrior、loss.Start、Check。
 ***************************************************************************/
void CheckFailurePaths() {
  FirstPick random;
  Run loss({Warrior()});
  loss.Start(StageBoss::Taotie);
  Check(loss.PlayToEnd(false).outcome == BattleOutcome::Defeat,
        "只结束回合应当战败");
  const auto result = loss.content.Finish();
  Check(result && result->outcome == BattleOutcome::Defeat &&
            result->burningBloodHealing.empty() &&
            !loss.content.OpenCards(kBattle, kFirst, random) &&
            !loss.content.Finish(),
        "失败发奖或重复结算");

  // 先占用一个场次 ID，让核心拒绝已在 GameState 中登记的入场，验证自动解锁。
  Run retry({Warrior()});
  const auto boss = StageBosses().front().solo.id;
  std::optional<BattleSetup> started =
      BattleSetup{kBattle, 42, {Warrior()}, {boss}};
  Check(retry.core.start(*started).update.frame.has_value(), "准备场次失败");
  retry.core.abort(kBattle, BattleStopReason::RoomAborted);
  Check(retry.content.Start(kBattle, 42, kOpening, &started).error && !started,
        "核心拒绝旧场次时不应输出新配置或保留旧配置");
  Check(retry.content.Start(kNext, 42, kOpening, &started).update.frame &&
            started && started->battle == kNext &&
            started->encounter == ResolveEncounter(kOpening, 1).value(),
        "核心拒绝后无法取得新场次的实际配置");

  // 可信永久牌组已满：核心拒绝追加后原候选保持可见，允许改为跳过。
  auto full = Warrior();
  full.permanentDeck.assign(4096,
                            DeckEntry{CardId(CardPool::Ironclad, 1), false});
  Run limit({std::move(full)});
  limit.Start(kOpening);
  Check(limit.PlayToEnd(true).outcome == BattleOutcome::Victory &&
            limit.content.Finish(),
        "满牌组战斗失败");
  const auto* offer = limit.content.OpenCards(kBattle, kFirst, random);
  Check(offer && !limit.content.ChooseCard(kBattle, kFirst, 0) &&
            !offer->resolved &&
            limit.content.ChooseCard(kBattle, kFirst, std::nullopt) &&
            offer->resolved && !offer->selected &&
            limit.game.players()[0].permanentDeck.size() == 4096,
        "拒绝写回后奖励被锁死");

  Run limited({Hunter()});
  limited.Start(kOpening);
  Check(limited.PlayToEnd(true).outcome == BattleOutcome::Victory &&
            limited.content.Finish(),
        "猎手单人战斗失败");
  const auto pool =
      PlayableRewardCards(CardPool::Silent, false, Rarity::Rare, false);
  const auto before = random.calls;
  const auto* offerRare = limited.content.OpenCards(
      kBattle, kSecond, random,
      {Rarity::Rare, false, RewardMode::AllowShortfallForTesting});
  Check(offerRare && offerRare->required == 3 &&
            offerRare->HasShortfall() == (pool.size() < 3) &&
            offerRare->choices.size() ==
                std::min(pool.size(), offerRare->required) &&
            random.calls == before + offerRare->choices.size() &&
            std::equal(offerRare->choices.begin(), offerRare->choices.end(),
                       pool.begin(),
                       [](const auto& a, const auto& b) {
                         return a.definition == b.definition && !a.upgraded;
                       }) &&
            !limited.content.ChooseCard(kBattle, kSecond,
                                        offerRare->choices.size()) &&
            limited.content.ChooseCard(kBattle, kSecond, std::nullopt),
        "宽松模式只从实装猎手稀有牌中抽取，不得跨池、越界或额外耗随机数");
}

/***************************************************************************
  函数名称：CheckHunterBossReward
  功    能：验证猎手首领奖励的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 PlayableRewardCards、Check、BossReady。
 ***************************************************************************/
void CheckHunterBossReward() {
  const auto pool =
      PlayableRewardCards(CardPool::Silent, false, Rarity::Rare, false);
  Check(pool.size() >= 4, "猎手正式稀有池不足四张");
  // 故意传普通升级牌，验证阶段首领强制改成未升级稀有牌。
  for (const std::size_t required : {3u, 4u, 2u}) {
    Run run({BossReady(Hunter())});
    run.Start(StageBoss::Taotie);
    Check(run.PlayToEnd(true).outcome == BattleOutcome::Victory &&
              run.content.Finish(),
          "猎手阶段首领战斗失败");
    RewardOptions options{Rarity::Common, true};
    options.brokenCrown = required == 2;
    options.questionCard = required != 3;
    FirstPick picks;
    const auto* offer = run.content.OpenCards(kBattle, kSecond, picks, options);
    Check(
        offer && offer->required == required && !offer->HasShortfall() &&
            offer->choices.size() == required &&
            run.content.OpenCards(kBattle, kSecond, picks, options) == offer &&
            picks.calls == required,
        "猎手默认三张、问号四张、金冠加问号两张应足额且重开不重抽");
    std::set<CardDefinitionId> seen;
    for (std::size_t i = 0; i < required; ++i) {
      const auto& entry = offer->choices[i];
      Check(!entry.upgraded && entry.definition == pool[i].definition &&
                seen.insert(entry.definition).second,
            "应从正式猎手稀有池依次发放不同的未升级牌");
    }
    Check(!run.content.ChooseCard(kBattle, kSecond, required) &&
              run.content.ChooseCard(kBattle, kSecond, 0) &&
              !run.content.ChooseCard(kBattle, kSecond, 0),
          "猎手稀有牌越界或重复领取");
    const auto next = run.Start(kOpening, kNext);
    const auto deck = run.game.players().front().permanentDeck;
    Check(deck.size() == 13 &&
              deck.back().definition == pool.front().definition &&
              !deck.back().upgraded &&
              next.players.front().hand.size() +
                      next.players.front().piles.draw ==
                  13,
          "猎手新稀有牌未带入下一战");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行冒险内容相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckSetup();
    CheckEncounters();
    CheckSurvivor();
    CheckRoninPrep();
    CheckRoninCombat();
    CheckDarkShackles();
    CheckMerchantCards();
    CheckBossAndNextBattle();
    CheckHunterBossReward();
    CheckSeatRewards();
    CheckShortfall();
    CheckEventBattles();
    CheckSpecifiedBattles();
    CheckFailurePaths();
    std::cout
        << "[PASS] P5B 正式建角、单/双人各 39 组遭遇、选牌恢复、终局和跨战斗奖励\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
