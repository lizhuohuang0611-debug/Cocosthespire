/***************************************************************************
  文件名称：StarterExpansionTests.cpp
  功    能：验证初始Expansion相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，
            主要使用 ActionExecutor、ContentAssembly、DrawSystem 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "Battle/Actions/ActionExecutor.h"
#include "Battle/Systems/ContentAssembly.h"
#include "Battle/Systems/DrawSystem.h"
#include "Battle/Systems/StatusSystem.h"
#include "Battle/Systems/TurnManager.h"
#include "Content/BattleContent.h"
#include "Content/Cards/Definitions.h"
#include "Content/Monsters.h"
#include "Core/Contracts/BattleSystem.h"
#include "Model/BattleState.h"

namespace {
using namespace cts::battle;
using namespace cts::content;
/***************************************************************************
  类型名称：Pile
  功    能：为牌堆定义类型别名。
  说    明：对应 std::vector<CardInstanceId>，用于测试中的牌堆。
 ***************************************************************************/
using Pile = std::vector<CardInstanceId>;
/***************************************************************************
  类型名称：Definitions
  功    能：为定义定义类型别名。
  说    明：对应 std::vector<CardDefinitionId>，用于测试中的定义。
 ***************************************************************************/
using Definitions = std::vector<CardDefinitionId>;
constexpr auto S = CardPool::Silent, I = CardPool::Ironclad;
constexpr auto R = CardPool::Ronin, C = CardPool::Colorless;
constexpr auto attack = CardId(C, 27), skill = CardId(C, 24);
constexpr auto shiv = CardId(CardPool::Special, 2),
               rock = CardId(CardPool::Special, 1);
constexpr PlayerId self{1}, ally{2};
constexpr EntityId actor{10}, enemy{20}, other{21};
constexpr CardInstanceId source{1}, first{2}, second{3}, third{4};
constexpr auto waiting = PlayCardResult::WaitingForChoice,
               resolved = PlayCardResult::Resolved;

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；why：文本参数。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, const char* why) {
  if (!ok) throw std::runtime_error(why);
}

// 用正式注册表、装配器和回合入口。仅固定测试牌序和敌方血量，不替换出牌或规则。
/***************************************************************************
  类型名称：Fight
  功    能：保存战斗相关的状态、执行器、回合。
  说    明：通过 Me、Partner、Piles 提供相关操作。
 ***************************************************************************/
struct Fight {
  BattleState state;
  ActionExecutor executor{state};
  std::optional<TurnManager> turns;
  /***************************************************************************
    函数名称：Me
    功    能：获取Me信息。
    输入参数：无。
    返 回 值：玩家状态的引用。
    说    明：以 state.players.front() 为依据。
   ***************************************************************************/
  PlayerState& Me() { return state.players.front(); }
  /***************************************************************************
    函数名称：Partner
    功    能：获取队友信息。
    输入参数：无。
    返 回 值：玩家状态的引用。
    说    明：以 state.players.at(1) 为依据。
   ***************************************************************************/
  PlayerState& Partner() { return state.players.at(1); }
  /***************************************************************************
    函数名称：Piles
    功    能：获取牌堆信息。
    输入参数：无。
    返 回 值：牌牌堆的引用。
    说    明：以 Me().piles 为依据。
   ***************************************************************************/
  CardPiles& Piles() { return Me().piles; }
  /***************************************************************************
    函数名称：Damage
    功    能：获取伤害信息。
    输入参数：index：目标索引，默认为 0。
    返 回 值：伤害。
    说    明：以 500 - state.enemies.at(index).hp 为依据。
   ***************************************************************************/
  int Damage(std::size_t index = 0) const {
    return 500 - state.enemies.at(index).hp;
  }
  /***************************************************************************
    函数名称：Instance
    功    能：查找指定席位的卡牌实例。
    输入参数：id：卡牌实例编号。
    返 回 值：卡牌实例的引用。
    说    明：处理过程中调用 Require。
   ***************************************************************************/
  const CardInstance& Instance(CardInstanceId id) const {
    const auto it =
        std::find_if(state.cardInstances.begin(), state.cardInstances.end(),
                     [id](const auto& c) { return c.id == id; });
    Require(it != state.cardInstances.end(), "牌区引用了不存在的实例");
    return *it;
  }
  /***************************************************************************
    函数名称：ExpectCard
    功    能：预期牌。
    输入参数：id：卡牌实例编号；type：卡牌定义编号；up：是否使用升级形态；owner：玩家身份，默认为 self。
    返 回 值：无。
    说    明：处理过程中调用 Instance、Require。
   ***************************************************************************/
  void ExpectCard(CardInstanceId id, CardDefinitionId type, bool up,
                  PlayerId owner = self) const {
    const auto& card = Instance(id);
    Require(
        card.definition == type && card.upgraded == up && card.owner == owner,
        "卡牌定义、升级形态或归属错误");
  }
  /***************************************************************************
    函数名称：Fight
    功    能：初始化 Fight 对象，接收类型、升级、手牌。
    输入参数：type：卡牌定义编号；up：是否使用升级形态；hand：当前手牌，默认为 {}；draw：抽牌，默认为 {}；
              duo：是否双人，默认为 true。
    返 回 值：无。
    说    明：处理过程中调用 state.players.resize、DrawSystem::SeedShuffleRandom、add。
   ***************************************************************************/
  Fight(CardDefinitionId type, bool up, Definitions hand = {},
        Definitions draw = {}, bool duo = true) {
    state.players.resize(duo ? 2 : 1);
    std::vector<SeatContentBinding> seats;
    for (std::size_t i = 0; i < state.players.size(); ++i) {
      auto& p = state.players[i];
      p.player = i ? ally : self;
      p.entity = i ? EntityId{11} : actor;
      p.hp = p.maxHp = 80;
      DrawSystem::SeedShuffleRandom(p, 236, static_cast<std::uint32_t>(i));
      seats.push_back({p.player, kIroncladCharacter, {}});
    }
    auto add = [&](Pile& pile, CardDefinitionId id, PlayerId owner = self,
                   bool upgraded = false) {
      const CardInstanceId instance{state.nextCardInstanceId++};
      state.cardInstances.push_back({instance, id, owner, upgraded});
      pile.push_back(instance);
    };
    add(Piles().hand, type, self, up);
    for (auto id : hand) add(Piles().hand, id);
    for (auto id : draw) add(Piles().draw, id);
    if (duo) add(Partner().piles.hand, skill, ally);
    std::vector<EnemyContentBinding> enemies;
    for (auto id : {enemy, other}) {
      auto& e = state.enemies.emplace_back();
      e.entity = id;
      e.hp = e.maxHp = 500;
      enemies.push_back({id, Monsters().front().solo.id});
    }
    auto config =
        ContentAssembly::Build(state, BattleContent(), seats, enemies, 236);
    Require(config.has_value(), "已发布形态无法装配");
    for (auto& seat : config->seats) seat.drawPerTurn = 0;
    turns.emplace(executor, std::move(*config));
    Require(turns->StartFirstRound() == TurnResult::Advanced, "开场失败");
  }
  /***************************************************************************
    函数名称：Play
    功    能：在测试战斗中打出指定卡牌。
    输入参数：targets：按选择顺序提供的目标集合，默认为 {}；expected：预期结果，默认为 resolved；
              id：卡牌实例编号，默认为 source。
    返 回 值：无。
    说    明：异常分支抛出 std::runtime_error。
   ***************************************************************************/
  void Play(std::vector<EntityId> targets = {},
            PlayCardResult expected = resolved, CardInstanceId id = source) {
    if (turns->TryPlay(self, id, targets) != expected || executor.lastFault()) {
      throw std::runtime_error(
          std::string(FindCardInfo(Instance(id).definition)->name) +
          "：出牌结果不符");
    }
  }
  /***************************************************************************
    函数名称：Pick
    功    能：选择。
    输入参数：values：按选择顺序提交的选项；expected：预期结果，默认为 resolved。
    返 回 值：无。
    说    明：处理过程中调用 executor.pendingChoice、turns->ResumePlay、Require。
   ***************************************************************************/
  void Pick(const std::vector<ChoiceOption>& values,
            PlayCardResult expected = resolved) {
    const auto request = executor.pendingChoice().value();
    const auto reply =
        turns->ResumePlay(request.battle, request.request, self, values);
    Require(
        reply.reply == ChoiceReplyResult::Accepted && reply.play == expected,
        "合法选择未按原链继续");
  }
};

/***************************************************************************
  函数名称：DeferredPools
  功    能：延迟候选池。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 cards::Ironclad、cards::Colorless、CardId。
 ***************************************************************************/
void DeferredPools() {
  std::vector<CardInfo> entries;
  cards::Ironclad({I, entries});
  cards::Colorless({C, entries});
  const Definitions dependent{CardId(I, 226), CardId(I, 315), CardId(I, 316),
                              CardId(C, 14), CardId(C, 15)};
  const auto check = [&](bool published) {
    for (auto id : dependent) {
      const auto card =
          std::find_if(entries.begin(), entries.end(),
                       [id](const auto& c) { return c.id == id; });
      Require(card != entries.end() && card->CanPlayForm(false) == published &&
                  card->CanPlayForm(true) == published,
              "筛选或造牌池须装配完成后才可发布双形态");
    }
  };
  check(false);
  cards::SpecialCards({CardPool::Special, entries});
  std::reverse(entries.begin(), entries.end());
  cards::FinalizePools(entries);
  check(true);
}

/***************************************************************************
  函数名称：Opening
  功    能：开场。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、StarterDeck、battle.start。
 ***************************************************************************/
void Opening(bool up) {
  const Definitions innates{CardId(S, 201), CardId(S, 301), CardId(S, 501),
                            CardId(R, 218), CardId(C, 3),   CardId(C, 8)};
  PlayerSetup hero{self, kSilentCharacter, 70,
                   70,   StarterDeck(S),   {kSnakeRing}};
  for (auto id : innates) hero.permanentDeck.push_back({id, up});
  BattleSystem battle(BattleContent());
  const auto start =
      battle.start({BattleId{17}, 236, {hero}, {Monsters().front().solo.id}});
  Require(start.update.frame && !start.update.stopped, "固有首轮装配失败");
  const auto& player = start.update.frame->snapshot.players.front();
  Require(player.hand.size() == 7 && player.piles.draw == 11,
          "固有不能额外抽牌或覆盖蛇戒");
  for (auto id : innates) {
    Require(std::any_of(player.hand.begin(), player.hand.end(),
                        [&](const auto& c) {
                          return c.definition == id && c.upgraded == up;
                        }),
            "固有牌未进入首手");
  }
  for (auto no : {201, 301, 501}) {
    Fight f(CardId(S, no), up);
    f.Play({enemy});
    const int damage = no == 201   ? (up ? 15 : 11)
                       : no == 301 ? (up ? 13 : 10)
                                   : (up ? 17 : 11);
    Require(
        f.Damage() == damage && !f.Damage(1) &&
            (no == 501 ? f.Piles().discard : f.Piles().exhaust) == Pile{source},
        "猎手固有攻击伤害、目标或归堆错误");
    Require(StatusSystem::Stacks(f.state, enemy, kVulnerableStatus) ==
                    (no == 301 ? (up ? 2 : 1) : 0) &&
                StatusSystem::Stacks(f.state, enemy, kWeakStatus) ==
                    (no == 501 ? (up ? 5 : 3) : 0),
            "刺杀和压制的后置状态错误");
  }
  Fight preview(CardId(R, 218), up);
  preview.Me().energy = 0;
  preview.Play({enemy});
  Require(
      StatusSystem::Stacks(preview.state, enemy, kWeakStatus) == (up ? 3 : 2) &&
          StatusSystem::Stacks(preview.state, other, kWeakStatus) == 0,
      "预演必须只影响指定目标");
  Require(preview.Me().energy == 0 && preview.Piles().hand.empty() &&
              preview.Piles().discard.empty() &&
              preview.Piles().exhaust == Pile{source} &&
              preview.Me().roundHistory.cardsExhausted == 1,
          "预演须为零费且打出后消耗");
  Fight sweep(CardId(C, 3), up);
  sweep.Play();
  Require(sweep.Damage() == (up ? 15 : 11) &&
              sweep.Damage(1) == sweep.Damage() &&
              sweep.Piles().exhaust == Pile{source},
          "闪亮登场的群伤或消耗错误");
  for (unsigned n : {0u, 4u}) {
    Fight mind(CardId(C, 8), up, {attack}, Definitions(n, skill));
    mind.Play({enemy});
    Require(mind.Damage() == n && mind.Piles().draw.size() == n &&
                mind.Me().energy == (up ? 3 : 2),
            "心灵震慑须按本人当前抽牌堆计数");
  }
}

/***************************************************************************
  函数名称：Finale
  功    能：终局。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、f.Piles、f.Me。
 ***************************************************************************/
void Finale(bool up) {
  Fight f(CardId(S, 302), up, {CardId(C, 4)}, {attack});
  const auto hand = f.Piles().hand;
  const auto rng = f.Me().effectRandom;
  f.Play({enemy}, PlayCardResult::InvalidTarget);
  f.Play({}, PlayCardResult::ConditionNotMet);
  Require(f.Piles().hand == hand && f.Me().energy == 3 &&
              !f.Me().battleHistory.cardsPlayed && !f.Damage() &&
              f.Me().effectRandom == rng,
          "华丽收场拒绝出牌必须无损");
  f.Play({}, resolved, first);  // 妙计抽走最后一张；此时弃牌堆非空。
  f.Play();
  Require(f.Damage() == (up ? 75 : 60) && f.Damage() == f.Damage(1) &&
              f.Piles().discard == Pile{first, source} &&
              f.Piles().draw.empty() && f.Partner().hp == 80,
          "华丽收场未按实际空堆条件群攻");
}

/***************************************************************************
  函数名称：Knives
  功    能：刀。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、lead.Play、Require。
 ***************************************************************************/
void Knives(bool up) {
  Fight lead(CardId(S, 104), up);
  lead.Play({enemy});
  Require(lead.Damage() == (up ? 6 : 3) && lead.Piles().hand.size() == 2,
          "先制打击伤害或数量错误");
  for (auto id : lead.Piles().hand) lead.ExpectCard(id, shiv, false);
  lead.Play({enemy}, resolved, lead.Piles().hand.front());
  Require(lead.Damage() == (up ? 10 : 7) && lead.Piles().exhaust.size() == 1,
          "本场新造小刀不可打出");
  Fight cloak(CardId(S, 113), up);
  cloak.Play();
  Require(cloak.Me().block == 6 && cloak.Piles().hand.size() == (up ? 2 : 1),
          "斗篷与匕首错误");
  for (auto id : cloak.Piles().hand) cloak.ExpectCard(id, shiv, false);
  Fight dance(CardId(S, 112), up, Definitions(9, skill));
  dance.Play();
  Require(dance.Piles().hand.size() == 10 &&
              dance.Piles().discard.size() == (up ? 3 : 2) &&
              dance.Piles().exhaust == Pile{source} &&
              !dance.Me().roundHistory.extraDrawn &&
              !dance.Me().roundHistory.cardsDiscarded,
          "刀刃之舞满手分流或计数错误");
  dance.ExpectCard(dance.Piles().hand.back(), shiv, false);
  for (auto id : dance.Piles().discard) dance.ExpectCard(id, shiv, false);
  for (unsigned count : {0u, 1u, 3u}) {
    Fight hidden(CardId(S, 222), up, Definitions(count, attack));
    hidden.Play({}, count ? waiting : resolved);
    if (count) hidden.Pick({first}, count > 1 ? waiting : resolved);
    if (count > 1) {
      Require(hidden.Piles().hand == Pile{second, third},
              "隐秘匕首不可在弃完前生成小刀");
      hidden.Pick({third});
    }
    Require(hidden.Me().roundHistory.cardsDiscarded == std::min(2u, count) &&
                hidden.Piles().hand.size() == (count > 1 ? 3 : 2),
            "隐秘匕首不足两张时仍须尽量弃牌");
    const auto& hand = hidden.Piles().hand;
    hidden.ExpectCard(hand.back(), shiv, up);
    hidden.ExpectCard(hand[hand.size() - 2], shiv, up);
  }
  Fight all(CardId(S, 401), up, Definitions(9, skill));
  all.Play();
  Require(all.Me().energy == (up ? 2 : 1) && all.Piles().hand.size() == 10 &&
              all.Piles().discard.size() == 2 &&
              all.Partner().piles.hand.size() == 3 &&
              all.Partner().piles.discard.empty(),
          "刀刃交响曲须对每席单独分流");
  all.ExpectCard(all.Piles().discard.front(), shiv, false);
  for (auto index : {1, 2})
    all.ExpectCard(all.Partner().piles.hand[index], shiv, false, ally);
}

/***************************************************************************
  函数名称：Discards
  功    能：弃牌。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、Definitions、f.Me。
 ***************************************************************************/
void Discards(bool up) {
  for (auto no : {216, 316}) {
    for (auto n : {0u, 3u}) {
      Fight f(CardId(S, no), up, Definitions(n, skill), Definitions(5, attack));
      f.Me().roundHistory.cardsDiscarded = 4;
      f.Play();
      const bool gamble = no == 216;
      Require(f.Piles().hand.size() == n &&
                  f.Me().roundHistory.cardsDiscarded == 4 + n &&
                  f.Me().roundHistory.extraDrawn == (gamble ? n : 0u) &&
                  f.Piles().discard.size() == n + (gamble ? 0u : 1u) &&
                  f.Piles().exhaust.size() == (gamble ? 1u : 0u),
              "计算下注和钢铁风暴只按本组实弃数触发");
      for (auto id : f.Piles().hand)
        f.ExpectCard(id, gamble ? attack : shiv, !gamble && up);
    }
  }
  for (auto n : {0u, 1u, 2u}) {
    Fight f(CardId(R, 119), up, {skill, attack});
    f.Me().roundHistory.cardsDiscarded = 2;
    f.Play({}, waiting);
    const auto choice = f.executor.pendingChoice().value();
    Require(
        f.turns->ResumePlay(choice.battle, choice.request, self, {first, first})
                    .reply == ChoiceReplyResult::DuplicateOption &&
            !f.Me().block,
        "纳刀重复响应不能产生格挡");
    std::vector<ChoiceOption> selected{second, first};
    selected.resize(n);
    f.Pick(selected);
    Require(f.Me().block == n * (up ? 7 : 5) &&
                f.Piles().hand.size() == 2 - n &&
                f.Me().roundHistory.cardsDiscarded == 2 + n,
            "纳刀按本次选弃零至两张给盾");
  }
  for (auto type : {CardId(S, 216), CardId(R, 113)}) {
    Fight retain(type, up, {}, {}, false);
    Require(
        retain.turns->EndTurn(self) == TurnResult::Advanced &&
            (up ? retain.Piles().hand : retain.Piles().discard) == Pile{source},
        "计算下注和见切仅升级版应跨回合保留");
  }
}

/***************************************************************************
  函数名称：Copies
  功    能：副本。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、f.Play、f.Piles。
 ***************************************************************************/
void Copies(bool up) {
  for (auto type : {CardId(I, 101), CardId(I, 401), CardId(R, 120)}) {
    Fight f(type, up);
    const bool shared = type == CardId(I, 401), block = type == CardId(R, 120);
    f.Play(block ? std::vector<EntityId>{} : std::vector<EntityId>{enemy});
    const auto copy = f.Piles().discard.front();
    Require(f.Piles().discard == Pile{copy, source} && copy != source &&
                f.Partner().piles.discard.size() == (shared ? 1u : 0u) &&
                !f.Me().roundHistory.cardsDiscarded &&
                f.Me().block == (block ? (up ? 6 : 4) : 0) &&
                f.Damage() == (block    ? 0
                               : shared ? (up ? 13 : 9)
                                        : (up ? 8 : 6)),
            "愤怒、疾速或群情激愤的数值、归堆和副本数错误");
    f.ExpectCard(copy, type, up);
    if (shared) f.ExpectCard(f.Partner().piles.discard.front(), type, up, ally);
  }
}

/***************************************************************************
  函数名称：Exhausts
  功    能：消耗。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 f.Me、f.Partner、f.Play。
 ***************************************************************************/
void Exhausts(bool up) {
  for (auto no : {104, 120}) {
    for (auto n : {0u, 1u, 3u}) {
      Fight f(CardId(I, no), up, Definitions(n, skill));
      const auto random = f.Me().effectRandom,
                 partnerRandom = f.Partner().effectRandom;
      const bool pick = no == 120 && up && n;
      f.Play(no == 104 ? std::vector<EntityId>{enemy} : std::vector<EntityId>{},
             pick ? waiting : resolved);
      if (pick) {
        f.Pick({first});
        Require(f.Piles().exhaust == Pile{first}, "坚毅升级未消耗指定手牌");
      }
      Require(f.Damage() == (no == 104 ? (up ? 24 : 18) : 0) &&
                  f.Me().block == (no == 120 ? (up ? 9 : 7) : 0) &&
                  f.Piles().exhaust.size() == (n ? 1 : 0) &&
                  f.Piles().discard == Pile{source} &&
                  (f.Me().effectRandom != random) == (!pick && n > 1) &&
                  f.Partner().effectRandom == partnerRandom,
              "随机消耗应仅在本人有多个候选时推进效果流");
    }
  }
  Fight wind(CardId(I, 226), up, {skill, attack, CardId(CardPool::Special, 3)});
  wind.Me().roundHistory.cardsExhausted = 8;
  wind.Play();
  Require(wind.Piles().hand == Pile{second} &&
              wind.Piles().exhaust == Pile{first, third} &&
              wind.Me().block == (up ? 14 : 10),
          "重振精神应包括特殊技能且只按实耗给盾");
  Fight none(CardId(I, 226), up, {attack});
  StatusSystem::Apply(none.state, actor, actor, kDexterityStatus, 3);
  none.Play();
  Require(!none.Me().block && none.Piles().exhaust.empty(),
          "零消耗不可发零值格挡触发敏捷");
  for (auto n : {0u, 3u}) {
    Fight fire(CardId(I, 303), up, Definitions(n, skill));
    StatusSystem::Apply(fire.state, actor, actor, kStrengthStatus, 2);
    fire.Play({enemy});
    Require(fire.Damage() == n * (up ? 12 : 9) &&
                fire.Piles().exhaust.size() == n + 1 &&
                fire.Piles().exhaust.back() == source,
            "恶魔之焰按实际手牌消耗逐段命中，不计自身");
  }
}

/***************************************************************************
  函数名称：TransformAndGenerate
  功    能：变换与生成。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、change.Play、Require。
 ***************************************************************************/
void TransformAndGenerate(bool up) {
  Fight change(CardId(I, 315), up, {attack, skill, shiv});
  const auto size = change.state.cardInstances.size();
  change.Play();
  Require(change.Piles().hand == Pile{first, second, third} &&
              change.state.cardInstances.size() == size &&
              !change.Me().roundHistory.cardsExhausted,
          "原始力量必须原位变化且不消耗");
  change.ExpectCard(first, rock, up);
  change.ExpectCard(second, skill, false);
  change.ExpectCard(third, rock, up);
  change.Play({enemy}, resolved, first);
  Require(change.Damage() == (up ? 24 : 20), "原位巨石必须可打出");
  const auto* def = BattleContent().findCard(CardId(I, 316));
  const auto& form = up ? *def->upgraded : def->base;
  const auto& spec = std::get<CustomEffectSpec>(form.effects.back());
  for (bool duo : {false, true}) {
    // 比较完整候选集合，避免只抽几次漏掉越池、升级形态缺失或自引用问题。
    EffectReadView view{};
    view.players.resize(duo ? 2 : 1);
    view.lastSelection = CardSelectionReadResult{
        CardZone::Hand, CardZone::Exhaust, {CardView{}}};
    const auto effects =
        BattleContent().findRule(spec.rule)->evaluate(view, spec.arguments);
    const auto& generated = std::get<GenerateCardsSpec>(effects.at(0).effect);
    Definitions expected, actual;
    for (const auto& info : CardCatalog()) {
      if (info.pool == I && info.IsCharacterReward(duo) &&
          info.CanPlayForm(up) && info.id != CardId(I, 302) &&
          info.id != CardId(I, 312))
        expected.push_back(info.id);
    }
    for (const auto& entry : generated.pool) {
      Require(entry.upgraded == up, "添柴候选形态错误");
      actual.push_back(entry.definition);
    }
    Require(
        actual == expected &&
            std::binary_search(actual.begin(), actual.end(), CardId(I, 316)),
        "添柴应含自身和所有可生成的战士常规牌，排除狂宴和时候未到");
    for (auto n : {0u, 4u}) {
      Fight f(CardId(I, 316), up, Definitions(n, attack), {}, duo);
      const auto random = f.Me().effectRandom;
      f.Play();
      Require(f.Piles().hand.size() == n && f.Piles().exhaust.size() == n &&
                  f.Me().roundHistory.cardsExhausted == n &&
                  !f.Me().roundHistory.extraDrawn &&
                  (f.Me().effectRandom != random) == (n > 0),
              "添柴的实耗、造牌或随机流错误");
      for (auto id : f.Piles().hand) {
        const auto& card = f.Instance(id);
        Require(card.owner == self && card.upgraded == up &&
                    std::find(expected.begin(), expected.end(),
                              card.definition) != expected.end(),
                "添柴生成了越池或错误形态的实例");
      }
    }
  }
}

/***************************************************************************
  函数名称：Ronin
  功    能：登记浪人的卡牌条目。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、StatusSystem::Apply、f.state.events.Enable。
 ***************************************************************************/
void Ronin(bool up) {
  for (bool rend : {false, true}) {
    Fight f(CardId(R, 207), up, {}, {attack, skill});
    f.state.enemies.front().hp = 2 * (up ? 4 : 3);
    StatusSystem::Apply(f.state, actor, rend ? enemy : other, kRendStatus, 1);
    f.state.events.Enable(BattleContent());
    f.Play({enemy});
    int hits = 0, draws = 0;
    for (const auto& event : f.state.events.BuildBatch(f.state.stamp)) {
      if (std::holds_alternative<DamageAppliedEvent>(event.data)) ++hits;
      if (std::holds_alternative<CardDrawnEvent>(event.data)) {
        Require(hits == 2, "落井下石应锁定攻击前撕裂，但不可提前抽牌");
        ++draws;
      }
    }
    Require(hits == 2 && !f.state.enemies.front().hp &&
                draws == (rend ? (up ? 2 : 1) : 0),
            "落井下石击杀非末敌只检查原目标的攻击前撕裂");
  }
  for (auto top : {skill, attack, CardDefinitionId{}}) {
    const bool empty = top == CardDefinitionId{};
    Fight f(CardId(R, 113), up, empty ? Definitions{} : Definitions{top},
            {attack});
    f.Play({}, empty ? resolved : waiting);
    if (!empty) f.Pick({first});
    const auto debuff = top == attack ? (up ? -4 : -3) : 0;
    Require(f.Me().energy == (top == skill ? 3 : 2) &&
                f.Piles().draw.size() == (empty ? 1 : 2) &&
                f.Piles().draw.back() == first &&
                StatusSystem::Stacks(f.state, enemy,
                                     kTemporaryStrengthStatus) == debuff &&
                StatusSystem::Stacks(f.state, other,
                                     kTemporaryStrengthStatus) == debuff,
            "见切必须使用本次实际置顶结果，不能看旧堆顶");
  }
  for (bool left : {false, true}) {
    Fight f(CardId(R, 203), up, {CardId(R, 203)});
    if (!left) std::swap(f.Piles().hand[0], f.Piles().hand[1]);
    f.Play({enemy});
    Require(f.Damage() == (up ? 8 : 6) * (left ? 3 : 1) &&
                !f.Me().resolvingHandIndex,
            "顺势打击三倍伤害取决于本实例离手位置");
  }
}

/***************************************************************************
  函数名称：Search
  功    能：搜索。
  输入参数：up：是否使用升级形态。
  返 回 值：无。
  说    明：处理过程中调用 CardId、f.Play、f.executor.pendingChoice。
 ***************************************************************************/
void Search(bool up) {
  for (auto no : {14, 15}) {
    const auto yes = no == 14 ? skill : attack;
    const auto noMatch = no == 14 ? attack : skill;
    Fight f(CardId(C, no), up, {}, {yes, noMatch, yes});
    f.Play({}, waiting);
    const auto choice = f.executor.pendingChoice().value();
    Require(choice.rule.domain == TargetDomain::OwnDraw &&
                choice.options == std::vector<ChoiceOption>{first, third},
            "检索未按类型筛选或丢失同名实例");
    Require(f.turns->ResumePlay(choice.battle, choice.request, self, {second})
                        .reply == ChoiceReplyResult::InvalidOption &&
                f.Piles().draw.size() == 3 && f.Piles().hand.empty(),
            "不能选择白名单外的实例");
    f.Pick({third});
    Require(f.Piles().hand == Pile{third} &&
                f.Piles().draw == Pile{first, second} &&
                !f.Me().roundHistory.extraDrawn &&
                (up ? f.Piles().discard : f.Piles().exhaust) == Pile{source},
            "检索不得按抽牌计数，升级移除消耗");
    Fight empty(CardId(C, no), up, {}, {noMatch});
    empty.Play();
    Require(empty.Piles().hand.empty() && empty.Piles().draw == Pile{first},
            "空候选不能放宽筛选");
  }
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行初始Expansion相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    DeferredPools();
    for (bool up : {false, true}) {
      Opening(up);
      Finale(up);
      Knives(up);
      Discards(up);
      Copies(up);
      Exhausts(up);
      TransformAndGenerate(up);
      Ronin(up);
      Search(up);
    }
    std::cout << "[PASS] 固有、条件出牌、选择、按组移牌与战斗内造牌\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
