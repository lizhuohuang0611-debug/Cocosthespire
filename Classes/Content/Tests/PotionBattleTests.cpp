#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Content/BattleContent.h"
#include "Content/CardCatalog.h"
#include "Content/Monsters.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/StatusIds.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

void Check(bool ok, const std::string& message) {
  if (!ok) throw std::runtime_error(message);
}

PotionDefinitionId PotionRef(PotionId id) {
  return PotionDefinitionId{static_cast<std::uint32_t>(id)};
}

int StatusStacks(const CombatantView& combatant, StatusTypeId type) {
  for (const auto& status : combatant.statuses) {
    if (status.type == type) return status.stacks;
  }
  return 0;
}

struct Battle {
  BattleSystem core{BattleContent()};
  PlayerId player{1};
  CommandId next_id{1};
  ClientSequence next_sequence = 1;

  void Start(std::vector<DeckEntry> deck = {}, int hp = 80, int max_hp = 80) {
    std::vector<PlayerSetup> players{
        {player, kIroncladCharacter, hp, max_hp, std::move(deck), {}}};
    const auto* encounter = FindMonsterEncounter({EncounterPool::Weak, 1, 1});
    Check(encounter != nullptr, "测试遭遇缺失");
    const auto lineup = ResolveEncounter(encounter->key, 1);
    Check(lineup.has_value(), "测试遭遇解析失败");
    const auto start = core.start({BattleId{1}, 42, players, *lineup});
    Check(!start.error && !start.update.stopped && start.update.frame, "测试开战失败");
  }

  BattleUpdate Submit(BattleCommand command) {
    const auto stamp = core.snapshot().stamp;
    const CommandId id = next_id;
    next_id = CommandId{static_cast<std::uint64_t>(next_id) + 1};
    const CommandEnvelope envelope{stamp, player, id, next_sequence, std::move(command)};
    auto update = core.submit(player, envelope);
    for (const auto& result : update.results) {
      if (result.key.id == id) {
        next_sequence = std::max(next_sequence, result.nextExpectedSequence);
      }
    }
    return update;
  }

  PlayerView Self() const {
    return core.snapshot().players.front();
  }
  EnemyView Enemy() const {
    return core.snapshot().enemies.front();
  }
};

void Definitions() {
  for (auto id : {PotionId::BloodPotion, PotionId::Ashwater, PotionId::SoldiersStew,
                  PotionId::PoisonPotion, PotionId::CunningPotion, PotionId::GhostInAJar}) {
    Check(FindPotionBattleDefinition(PotionRef(id)) != nullptr, "角色药水缺少战斗内定义");
  }
  for (auto id : {PotionId::DewTonic, PotionId::SpringTonic, PotionId::SunriseTonic,
                  PotionId::FocusTincture, PotionId::DuplicationPotion}) {
    Check(FindPotionBattleDefinition(PotionRef(id)) == nullptr, "局外或未接入药水不应可战斗内使用");
  }
}

void BloodPotion() {
  Battle battle;
  battle.Start({}, 40, 80);
  const auto update = battle.Submit({UsePotionCommand{PotionRef(PotionId::BloodPotion), {}}});
  Check(update.results.front().state == CommandState::Resolved, "鲜血药水未受理");
  Check(battle.Self().combatant.hp == 56, "鲜血药水应按最大生命 20% 恢复");
}

void PoisonPotion() {
  Battle battle;
  battle.Start();
  const auto target = battle.Enemy().combatant.id;
  const auto update = battle.Submit({UsePotionCommand{PotionRef(PotionId::PoisonPotion), {target}}});
  Check(update.results.front().state == CommandState::Resolved, "毒药水未受理");
  Check(StatusStacks(battle.Enemy().combatant, kPoisonStatus) == 6, "毒药水应施加 6 层中毒");
}

void CunningPotion() {
  Battle battle;
  battle.Start();
  const auto update = battle.Submit({UsePotionCommand{PotionRef(PotionId::CunningPotion), {}}});
  Check(update.results.front().state == CommandState::Resolved, "狡诈药水未受理");
  const auto hand = battle.Self().hand;
  Check(hand.size() == 3, "狡诈药水应加入 3 张牌");
  for (const auto& card : hand) {
    Check(card.definition == CardId(CardPool::Special, 2) && card.upgraded && card.energyCost == 0,
          "狡诈药水应加入小刀+");
  }
}

void GhostInAJar() {
  Battle battle;
  battle.Start();
  const auto used = battle.Submit({UsePotionCommand{PotionRef(PotionId::GhostInAJar), {}}});
  Check(used.results.front().state == CommandState::Resolved, "罐装幽灵未受理");
  Check(StatusStacks(battle.Self().combatant, kIntangibleStatus) == 1, "罐装幽灵应获得 1 层无实体");

  const auto ended = battle.Submit({EndTurnCommand{}});
  Check(ended.results.front().state == CommandState::Resolved, "结束回合失败");
  const auto snapshot = battle.core.snapshot();
  Check(snapshot.stamp.round == 2, "未进入下一回合");
  Check(snapshot.players.front().combatant.hp == 79, "无实体应把敌方攻击生命损失压到 1 点");
  Check(StatusStacks(snapshot.players.front().combatant, kIntangibleStatus) == 0,
        "无实体应在下一个玩家回合开始时衰减");
}

void SoldiersStew() {
  Battle battle;
  battle.Start({{CardId(CardPool::Ironclad, 1), false}});
  const auto used = battle.Submit({UsePotionCommand{PotionRef(PotionId::SoldiersStew), {}}});
  Check(used.results.front().state == CommandState::Resolved, "士兵炖汤未受理");
  Check(StatusStacks(battle.Self().combatant, kReplayStrikeStatus) == 1, "士兵炖汤应获得 1 层重放");

  const auto hand = battle.Self().hand;
  const auto strike = std::find_if(hand.begin(), hand.end(), [](const CardView& card) {
    return card.definition == CardId(CardPool::Ironclad, 1);
  });
  Check(strike != hand.end(), "测试手牌缺少打击");
  const auto enemy = battle.Enemy();
  const int before = enemy.combatant.hp;
  const auto played = battle.Submit({PlayCardCommand{strike->id, {enemy.combatant.id}}});
  Check(played.results.front().state == CommandState::Resolved, "重放打击出牌失败");
  Check(battle.Enemy().combatant.hp == before - 12, "重放应让打击执行两次且只支付一次费用");
  Check(battle.Self().energy == 2, "重放不应重复扣费");
}

void StewStacksWithCardReplay() {
  Battle battle;
  constexpr auto combo = CardId(CardPool::Ironclad, 314);
  constexpr auto strike = CardId(CardPool::Ironclad, 1);
  battle.Start({{combo}, {strike}});
  const auto find = [&](CardDefinitionId definition) {
    const auto hand = battle.Self().hand;
    const auto it = std::find_if(hand.begin(), hand.end(),
        [=](const CardView& card) { return card.definition == definition; });
    Check(it != hand.end(), "测试手牌缺少重放组合");
    return it->id;
  };
  Check(battle.Submit(UsePotionCommand{PotionRef(PotionId::SoldiersStew), {}})
            .results.front().state == CommandState::Resolved, "士兵炖汤未受理");
  Check(battle.Submit(PlayCardCommand{find(combo), {}})
            .results.front().state == CommandState::Resolved, "连环拳未受理");
  const auto enemy = battle.Enemy().combatant;
  const auto play = battle.Submit(PlayCardCommand{find(strike), {enemy.id}});
  Check(play.frame && play.results.front().state == CommandState::Resolved &&
        battle.Enemy().combatant.hp == enemy.hp - 18 && battle.Self().energy == 1 &&
        battle.Self().piles.discard == 2, "药水与卡牌重放应相加，但仅扣费和归堆一次");
  const auto& events = play.frame->events;
  Check(std::count_if(events.begin(), events.end(), [](const auto& event) {
    return std::holds_alternative<CardPlayedEvent>(event.data);
  }) == 3, "每次重放必须发布实际出牌事件，不能只复制伤害效果");
}

void Ashwater() {
  Battle battle;
  battle.Start({{CardId(CardPool::Ironclad, 1), false}, {CardId(CardPool::Ironclad, 2), false}});
  const auto hand = battle.Self().hand;
  Check(hand.size() == 2, "测试手牌数量错误");
  const auto used = battle.Submit({UsePotionCommand{PotionRef(PotionId::Ashwater), {}}});
  Check(used.results.front().state == CommandState::WaitingForInput, "灰水应等待选牌");
  const auto snapshot = battle.core.snapshot();
  Check(snapshot.pendingChoice.has_value(), "灰水缺少选牌请求");
  const auto request = snapshot.pendingChoice->request;
  const auto chosen = battle.Submit({ChooseCardsCommand{request, {hand.front().id}}});
  Check(chosen.results.front().state == CommandState::Resolved, "灰水选牌回应失败");
  const auto after = battle.core.snapshot();
  Check(after.players.front().hand.size() == 1 && after.players.front().piles.exhaust == 1,
        "灰水应消耗所选的手牌");
  const auto next = battle.Submit(EndTurnCommand{});
  Check(next.frame && next.results.front().state == CommandState::Resolved &&
        next.frame->snapshot.stamp.round == after.stamp.round + 1,
        "灰水恢复后必须释放用药续接，不能阻止下一轮");
}

}  // namespace

int main() {
  try {
    Definitions();
    BloodPotion();
    PoisonPotion();
    CunningPotion();
    GhostInAJar();
    SoldiersStew();
    StewStacksWithCardReplay();
    Ashwater();
    std::cout << "[PASS] 六瓶角色药水的战斗内效果、重放、无实体与灰水选牌\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
