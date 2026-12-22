#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <tuple>
#include <variant>

#include "Content/AdventureRun.h"
#include "Content/Dragon.h"
#include "Content/EnemyEffects.h"

namespace {
using namespace cts::battle;
using namespace cts::content;

constexpr std::uint64_t kSeed = 236;
constexpr PlayerId kPlayer{1};
constexpr auto kBreak = CardId(CardPool::Ironclad, 501);
constexpr auto kSwift = CardId(CardPool::Colorless, 27);
constexpr auto kCoin = CardId(CardPool::Special, 3);
constexpr auto kTemptation = CardId(CardPool::Special, 6);

void Check(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

// 仅验证整局流程，不是初始牌组平衡测试。通过已确认的开局记录提供强构筑及额外生命，
// 使用正式的破击+（先伤害再施加易伤）、迅捷打击+，以及 Boss 塞入的可打出牌。
AdventureSeat TestWarrior() {
  AncientResult start{ancient::A03, {{kBreak, true}, {kBreak, true}, {kBreak, true},
                                    {kBreak, true}, {kSwift, true}}, 200, 200};
  return {kPlayer, kIroncladCharacter, start};
}

struct FirstPick final : DecisionRandom {
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count > 0, "奖励池为空");
    return 0;
  }
};

// 第二条路线的先古、奖励品质与候选共享独立固定流；不重抽，也不指定候选内容。
struct RunRandom final : DecisionRandom {
  map_detail::Random stream{651, 1, 0x43415244u};
  std::uint32_t uniformIndex(std::uint32_t count) override {
    Check(count > 0, "奖励池为空");
    return static_cast<std::uint32_t>(stream.Below(static_cast<int>(count)));
  }
};

AdventureSeat StarterWarrior(RunRandom& random) {
  auto offer = AncientOffer::DrawPlayable(CardPool::Ironclad, false, random).value();
  const auto& hero = FindCharacterInfo(kIroncladCharacter)->definition.value();
  // 剪刀按原始牌组下标删两张防御，生命上限代价由 Confirm 扣除。
  auto start = offer.Confirm({ancient::B03, {5, 6}}, hero.baseMaxHp, hero.baseMaxHp, random);
  Check(start && start->deck.size() + 2 == hero.starterDeck.size() &&
        start->hp == start->maxHp && start->maxHp == hero.baseMaxHp - 15, "正式先古剪刀开局失败");
  return {kPlayer, kIroncladCharacter, start};
}

int PotionPriority(PotionId id) {
  switch (id) {
    case PotionId::BloodPotion: case PotionId::FruitJuice: case PotionId::RevivalPotion:
    case PotionId::GhostInAJar: case PotionId::RitualPotion: return 3;
    case PotionId::BlockPotion: case PotionId::RegenerationPotion: case PotionId::IronHeartPotion:
    case PotionId::FirePotion: case PotionId::ExplosivePotion: case PotionId::StrengthPotion:
    case PotionId::RecoveryPotion: case PotionId::ClarityExtract: case PotionId::DistilledChaos:
    case PotionId::DuplicationPotion: case PotionId::EnergyPotion: case PotionId::CunningPotion:
    case PotionId::SwiftPotion: case PotionId::ChaosPotion: return 2;
    case PotionId::WeakPotion: case PotionId::FearPotion: case PotionId::SoulbindPotion:
    case PotionId::SteroidPotion: case PotionId::BlessingOfTheForge: case PotionId::SoldiersStew:
    case PotionId::DexterityPotion: case PotionId::MutagenicOil: return 1;
    default: return 0;
  }
}

void TakeReward(AdventureRun& run, BattleId id, RoomType type, RunRandom& random) {
  // 非首领奖励品质由上层决定：本例普通与罕见按 2:1 抽取，首领沿用正式稀有牌规则。
  RewardOptions options;
  if (type != RoomType::Boss && random.uniformIndex(3) == 0) options.rarity = Rarity::Uncommon;
  const auto offer = run.OpenCards(id, kPlayer, random, options).value();
  // 仅在指定楼层领取展示的目标牌，其余跳过。前期靠过牌、易伤和欺凌，
  // 后期由地狱狂徒自动打出剑柄打击，绯红披风的失血累积扯碎的攻击段数。
  static constexpr auto iron = CardPool::Ironclad;
  static const std::map<BattleId, CardDefinitionId> picks{
      {BattleId{1}, CardId(iron, 117)}, {BattleId{2}, CardId(iron, 109)}, {BattleId{3}, CardId(iron, 203)},
      {BattleId{6}, CardId(iron, 119)}, {BattleId{11}, CardId(iron, 319)}, {BattleId{12}, CardId(iron, 203)},
      {BattleId{14}, CardId(iron, 223)}, {BattleId{17}, CardId(iron, 215)}, {BattleId{20}, CardId(iron, 223)},
      {BattleId{22}, CardId(iron, 322)}, {BattleId{25}, CardId(iron, 222)}, {BattleId{26}, CardId(iron, 117)},
      {BattleId{31}, CardId(iron, 213)}, {BattleId{33}, CardId(iron, 306)}};
  std::optional<std::size_t> slot;
  if (const auto pick = picks.find(id); pick != picks.end()) {
    for (std::size_t i = 0; i < offer.choices.size(); ++i) {
      if (offer.choices[i].definition == pick->second) slot = i;
    }
    Check(slot.has_value(), "固定路线目标牌不在正式奖励中");
  }
  Check(run.ChooseCard(id, kPlayer, slot), "正式战后选牌失败");

  const auto& potions = run.Resources().Assets(kPlayer)->potions;
  while (const auto drop = run.RevealPotion(kPlayer)) {
    const auto& held = potions.held();
    std::optional<std::size_t> replace;
    if (potions.full()) {
      const auto weakest = std::min_element(held.begin(), held.end(), [](auto a, auto b) {
        return PotionPriority(a) < PotionPriority(b);
      });
      if (weakest != held.end() && PotionPriority(*drop) > PotionPriority(*weakest))
        replace = static_cast<std::size_t>(weakest - held.begin());
    }
    Check(run.ResolvePotion(kPlayer, !potions.full() || replace.has_value(), replace),
          "战后药水领取、替换或跳过失败");
  }
  const auto& player = run.Resources().Players().at(0);
  for (std::size_t i = 0; i < potions.held().size();) {
    const auto id = potions.held()[i];
    if (id == PotionId::FruitJuice || (id == PotionId::BloodPotion && player.maxHp - player.hp >= player.maxHp / 5)) {
      Check(run.UsePotionOutsideBattle(kPlayer, i), "战后恢复补给使用失败");
    } else {
      ++i;
    }
  }
}

int IncomingDamage(const EnemyView& enemy) {
  int attack = 0;
  if (enemy.combatant.hp > 0 && enemy.intent) {
    for (const auto& preview : enemy.intent->previews) {
      if (preview.kind == IntentKind::Attack) attack += preview.amount * preview.repetitions;
    }
  }
  return attack;
}

// 继续集火已叠易伤的敌人；否则先消除本轮攻击最高的威胁，同伤害先收掉血盾少的。
auto TargetPriority(const EnemyView& enemy) {
  const auto& unit = enemy.combatant;
  return std::make_tuple(unit.hp > 0, enemy::Stacks(unit, kVulnerableStatus),
                         IncomingDamage(enemy), -unit.hp - unit.block);
}

std::optional<UsePotionCommand> StarterPotion(const BattleSnapshot& state, const BattleCommand& next,
                                               bool majorBattle) {
  const auto& player = state.players.front();
  const auto& hero = player.combatant;
  const auto target = std::max_element(state.enemies.begin(), state.enemies.end(), [](const auto& a, const auto& b) {
    return TargetPriority(a) < TargetPriority(b);
  });
  int incoming = 0, living = 0;
  for (const auto& enemy : state.enemies) {
    incoming += IncomingDamage(enemy);
    if (enemy.combatant.hp > 0) ++living;
  }
  const int exposed = std::max(0, incoming - hero.block);
  const bool endTurn = std::holds_alternative<EndTurnCommand>(next);
  const bool danger = exposed >= 12 || exposed >= hero.hp - 5;
  const bool spend = majorBattle || danger || hero.hp <= 24;
  const int targetHp = target->combatant.hp + target->combatant.block;
  const bool canDraw = player.hand.size() < 8 && player.piles.draw + player.piles.discard > 0;
  const bool canSpend = std::any_of(player.hand.begin(), player.hand.end(), [&](const auto& card) {
    return card.energyCost > player.energy && card.energyCost <= player.energy + 2;
  });
  for (std::size_t i = 0; i < player.potions.size(); ++i) {
    const auto id = static_cast<PotionId>(player.potions[i]);
    bool use = false, aim = false;
    switch (id) {
      case PotionId::BloodPotion: use = hero.maxHp - hero.hp >= hero.maxHp / 5; break;
      case PotionId::FruitJuice: use = true; break;
      case PotionId::BlockPotion:
        use = endTurn && (exposed >= hero.hp - 5 || (majorBattle && hero.hp < hero.maxHp / 2 && danger));
        break;
      case PotionId::GhostInAJar: use = endTurn && exposed >= 15; break;
      case PotionId::IronHeartPotion: use = majorBattle && state.stamp.round == 1; break;
      case PotionId::RegenerationPotion: use = spend && hero.maxHp - hero.hp >= 10; break;
      case PotionId::FirePotion: use = targetHp <= 20 || (spend && targetHp > 35); aim = true; break;
      case PotionId::ExplosivePotion: use = living >= 2 || targetHp <= 10 || spend; break;
      case PotionId::StrengthPotion: case PotionId::DexterityPotion: case PotionId::MutagenicOil:
      case PotionId::RitualPotion: case PotionId::SoldiersStew:
        use = spend && targetHp >= 20 && state.stamp.round <= 2; break;
      case PotionId::SteroidPotion: use = spend && player.energy >= 2 && !endTurn; break;
      case PotionId::SpeedPotion:
        if (const auto* planned = std::get_if<PlayCardCommand>(&next)) {
          use = exposed >= hero.hp - 10 && std::any_of(player.hand.begin(), player.hand.end(), [&](const auto& c) {
            return c.id == planned->card && (c.definition == CardId(CardPool::Ironclad, 117) ||
                c.definition == CardId(CardPool::Ironclad, 222) || c.definition == CardId(CardPool::Ironclad, 2));
          });
        }
        break;
      case PotionId::EnergyPotion: use = spend && endTurn && canSpend; break;
      case PotionId::SwiftPotion: use = spend && endTurn && player.energy > 0 && canDraw; break;
      case PotionId::RecoveryPotion: use = spend && endTurn && (canSpend || canDraw); break;
      case PotionId::ClarityExtract: use = spend && state.stamp.round <= 2 && canDraw; break;
      case PotionId::DistilledChaos: use = spend && endTurn && targetHp >= 18 && canDraw; break;
      case PotionId::DuplicationPotion: use = spend && targetHp >= 25 && !endTurn; break;
      case PotionId::CunningPotion: use = spend && targetHp >= 12 && player.hand.size() <= 7; break;
      case PotionId::WeakPotion: use = endTurn && danger && IncomingDamage(*target) >= 10; aim = true; break;
      case PotionId::FearPotion: use = spend && targetHp >= 20 && !enemy::Stacks(target->combatant, kVulnerableStatus);
        aim = true; break;
      case PotionId::SoulbindPotion: use = spend && (living >= 2 || (danger && targetHp >= 20)); break;
      case PotionId::BlessingOfTheForge: use = spend && state.stamp.round == 1; break;
      default: break;
    }
    if (use) return UsePotionCommand{player.potions[i], aim ? std::vector<EntityId>{target->combatant.id}
                                                          : std::vector<EntityId>{},
                                     static_cast<std::uint32_t>(i)};
  }
  return std::nullopt;
}

BattleCommand NextCommand(const BattleSnapshot& state, bool starter, bool dragon) {
  const auto& player = state.players.at(0);
  auto enemy = std::find_if(state.enemies.begin(), state.enemies.end(), [](const auto& e) {
    return e.combatant.hp > 0;
  });
  Check(player.player == kPlayer && player.combatant.hp > 0 && !player.ready &&
        enemy != state.enemies.end(), "缺少可行动的战士或存活目标");
  // 美杜莎的诱惑先填手，但免费打出能换回三张牌并移除自身。
  const auto temptation = std::find_if(player.hand.begin(), player.hand.end(), [](const auto& card) {
    return card.definition == kTemptation;
  });
  if (temptation != player.hand.end() && player.hand.size() <= 8) return PlayCardCommand{temptation->id, {}};

  if (dragon && player.energy < 2) {
    // 金币只有打出后用于出牌才有益：余能会给一阶段巨龙加力；转阶段时仍可先消费。
    const auto coin = std::find_if(player.hand.begin(), player.hand.end(), [](const auto& card) {
      return card.definition == kCoin;
    });
    const bool canSpend = std::any_of(player.hand.begin(), player.hand.end(), [&](const auto& card) {
      return card.energyCost > player.energy && card.energyCost <= player.energy + 2;
    });
    if (coin != player.hand.end() && canSpend) return PlayCardCommand{coin->id, {}};
  }
  if (starter) {
    enemy = std::max_element(enemy, state.enemies.end(), [](const auto& a, const auto& b) {
      return TargetPriority(a) < TargetPriority(b);
    });
    // 先回能、挂能力和易伤；与我一战！先加力量，扯碎再打多段伤害。
    // 有易伤时先打欺凌和剑柄打击，否则先用上勾拳或痛击补易伤。
    constexpr std::array<std::uint16_t, 14> setup{223, 322, 319, 119, 205, 306, 213, 3, 203, 109, 222, 117, 1, 2};
    constexpr std::array<std::uint16_t, 14> combo{223, 322, 319, 119, 205, 306, 203, 109, 213, 3, 222, 117, 1, 2};
    constexpr std::array<std::uint16_t, 14> finish{223, 322, 319, 119, 205, 306, 203, 109, 1, 213, 3, 222, 117, 2};
    const auto vulnerable = enemy::Stacks(enemy->combatant, kVulnerableStatus);
    const bool closeToLethal = vulnerable && enemy->combatant.hp + enemy->combatant.block <= 18;
    auto order = closeToLethal ? finish : vulnerable ? combo : setup;
    if (dragon && enemy->intent) {
      const auto move = static_cast<DragonMove>(enemy->intent->moveId);
      if (move == DragonMove::G3 || move == DragonMove::W1 || move == DragonMove::W2) {
        // 先挡多段攻击或 W1 的重击；耸肩无视也为攻击链补牌。
        const auto block = std::find(order.begin(), order.end(), 117);
        std::rotate(order.begin(), block, block + 1);
      }
    }
    const auto excessHit = IncomingDamage(*enemy) - player.combatant.block;
    const bool giant = enemy->intent && enemy->intent->moveId >= 301 && enemy->intent->moveId <= 305;
    if (giant && state.stamp.round == 2) {
      // 巨人打盹时先过牌、补易伤，再用多段攻击破盾。
      const auto promote = [&](int number, std::size_t pos) {
        const auto first = order.begin() + pos;
        const auto it = std::find(first, order.end(), number);
        if (it != order.end()) std::rotate(first, it, it + 1);
      };
      promote(117, 4);
      promote(3, 5);
    }
    if ((giant && excessHit >= 7) || (dragon && excessHit >= 24)) {
      for (const auto number : {222, 117, 2}) {
        const auto guard = std::find_if(player.hand.begin(), player.hand.end(), [&](const auto& card) {
          return card.definition == CardId(CardPool::Ironclad, number) && card.energyCost <= player.energy;
        });
        if (guard != player.hand.end()) return PlayCardCommand{guard->id, {}};
      }
    }
    for (const auto number : order) {
      for (const auto& card : player.hand) {
        if (card.definition != CardId(CardPool::Ironclad, number) || card.energyCost > player.energy) continue;
        const auto& definition = FindCardInfo(card.definition)->playable.value();
        const auto& form = card.upgraded ? definition.upgraded.value() : definition.base;
        if (form.playTargets.domain == TargetDomain::None) return PlayCardCommand{card.id, {}};
        return PlayCardCommand{card.id, {enemy->combatant.id}};
      }
    }
    // 战斗专注会关闭本轮后续抽牌，所以优先打出可用的其他牌。
    for (const auto& card : player.hand) {
      if (card.definition == CardId(CardPool::Ironclad, 215) && card.energyCost <= player.energy) {
        return PlayCardCommand{card.id, {}};
      }
    }
    return EndTurnCommand{};
  }
  for (const auto id : {kBreak, kSwift}) {
    for (const auto& card : player.hand) {
      if (card.definition == id && card.energyCost <= player.energy) {
        return PlayCardCommand{card.id, {enemy->combatant.id}};
      }
    }
  }
  return EndTurnCommand{};
}

void WinBattle(AdventureRun& run, RoomType type, std::uint64_t floor, RunRandom* starter) {
  const BattleId id{floor};
  auto seed = kSeed + floor;
  if (starter) {
    // 只固定开战洗牌，不改地图、先古与奖励流；之前受伤仍带进下一战。
    if (floor >= 23 && floor <= 33) seed += 37;
    switch (floor) {
      case 15: seed = 256; break;  // 瘟疫医生
      case 17: seed = 240; break;
      case 20: seed = 264; break;
      case 22: seed = 732; break;  // 沉睡巨人
      case 25: seed = 309; break;
      case 31: seed = 305; break;  // 神殿裁判官（沿用原洗牌）
      case 33: seed = 309; break;  // 米诺陶洛斯
      case 35: seed = 323; break;  // 巨龙：多段攻击在换阶段同帧继续命中。
    }
  }
  const auto start = run.StartBattle(id, seed);
  if (start.error || start.update.stopped || !start.update.frame) {
    throw std::runtime_error("开战失败，原因=" +
        std::to_string(start.error ? static_cast<int>(*start.error) : -1) + ", 停止=" +
        std::to_string(start.update.stopped ? static_cast<int>(*start.update.stopped) : -1));
  }
  const auto& opening = start.update.frame->snapshot;
  const auto* dragon = type == RoomType::Dragon ? DragonDefinition(1) : nullptr;
  if (type == RoomType::Dragon) {
    const auto& enemy = opening.enemies.at(0);
    Check(dragon && dragon->secondPhaseHp && opening.enemies.size() == 1 && enemy.phase == 1 &&
          enemy.combatant.hp == dragon->maxHp && enemy.intent &&
          enemy.intent->moveId == static_cast<unsigned>(DragonMove::G1), "未进入真实巨龙第一阶段");
  }

  int transitions = 0, endings = 0;
  bool phaseFollowUpDamage = false;
  ClientSequence sequence = 0;
  auto state = opening;
  while (!state.outcome) {
    Check(++sequence <= 200, "战斗超出命令预算");
    auto command = NextCommand(state, starter != nullptr, dragon != nullptr);
    if (starter) {
      const auto potion = StarterPotion(state, command,
          type == RoomType::Elite || type == RoomType::Boss || type == RoomType::Dragon);
      if (potion) command = *potion;
    }
    const auto update = run.Submit(kPlayer, {state.stamp, kPlayer, CommandId{sequence}, sequence, command});
    Check(update.frame && !update.stopped && !update.results.empty() &&
          update.results.front().state == CommandState::Resolved, "战斗命令未正常结算");
    state = update.frame->snapshot;
    // 转阶段事件必须给足第二条生命。帧末快照还要逐段扣除同一命令中随后命中的伤害，
    // 不把第一条生命的过量伤害或玩家受到的伤害带进第二阶段。
    std::optional<int> phaseHp;
    for (const auto& event : update.frame->events) {
      if (const auto* change = std::get_if<EnemyPhaseChangedEvent>(&event.data)) {
        const auto& enemy = state.enemies.at(0);
        Check(dragon && change->enemy == opening.enemies[0].combatant.id && change->phase == 2 &&
              change->hp == dragon->secondPhaseHp && change->maxHp == change->hp &&
              enemy.combatant.id == change->enemy && enemy.combatant.maxHp == change->hp &&
              enemy.phase == 2 && !state.outcome && !run.Won(),
              "巨龙第一条生命耗尽时未原地换阶段或提前通关");
        phaseHp = change->hp;
        ++transitions;
      }
      const auto* damage = std::get_if<DamageAppliedEvent>(&event.data);
      if (phaseHp && damage && damage->target == opening.enemies[0].combatant.id) {
        Check(damage->hpLost >= 0 && damage->hpLost <= *phaseHp, "巨龙第二阶段实伤越界");
        *phaseHp -= damage->hpLost;
        phaseFollowUpDamage |= damage->hpLost > 0;
      }
      if (std::holds_alternative<BattleEndedEvent>(event.data)) ++endings;
    }
    if (phaseHp) Check(state.enemies.at(0).combatant.hp == *phaseHp, "换阶段后续伤害与快照不符");
  }
  if (state.outcome != BattleOutcome::Victory) {
    throw std::runtime_error("路线战败，第 " + std::to_string(state.stamp.round) + " 轮，敌方首位剩余生命=" +
                             std::to_string(state.enemies.at(0).combatant.hp));
  }
  Check(state.stamp.battle == id && state.outcome == BattleOutcome::Victory && endings == 1 &&
        transitions == (dragon ? 1 : 0) && !run.Won(), "战斗胜利、换阶段或终局次数错误");
  if (dragon) {
    Check(!starter || phaseFollowUpDamage, "正式路线没有在巨龙换阶段同帧造成后续实伤");
    const auto& enemy = state.enemies.at(0);
    Check(enemy.combatant.id == opening.enemies[0].combatant.id && enemy.phase == 2 &&
          enemy.combatant.hp == 0, "终局未击杀同一巨龙的第二条生命");
  }
  const auto result = run.Finish();
  Check(result && result->outcome == BattleOutcome::Victory && run.Won() == (dragon != nullptr),
        "胜利未结算或通关时机错误");
  if (dragon) {
    FirstPick noReward;
    Check(!run.OpenCards(id, kPlayer, noReward) && !run.OpenBossRelics(kPlayer) &&
          !run.ChooseCard(id, kPlayer, std::nullopt), "巨龙胜利后不应再出现阶段奖励");
    const auto save = run.Checkpoint();
    Check(save && AdventureRun(*save).Won(), "重载终胜记录不能重新进入巨龙战");
    return;
  }

  if (starter) return TakeReward(run, id, type, *starter);
  FirstPick random;
  Check(run.OpenCards(id, kPlayer, random) && run.ChooseCard(id, kPlayer, std::nullopt),
        "战后未能展示并跳过选牌");
}

void StarterCamp(AdventureRun& run, std::uint64_t floor) {
  if (floor == 21 || floor == 32) {
    Check(run.Camp(kPlayer, CampAction::Rest), "阶段首领前休息失败");
    return;
  }
  const auto& deck = run.Resources().Players().at(0).deck;
  const auto target = CardId(CardPool::Ironclad, floor == 34 ? 119 : floor == 4 ? 2 : 1);
  const auto it = std::find_if(deck.begin(), deck.end(), [target](const auto& card) {
    return card.definition == target && !card.upgraded;
  });
  Check(it != deck.end() && run.Camp(kPlayer, floor == 34 ? CampAction::Upgrade : CampAction::Remove,
                                    static_cast<std::size_t>(it - deck.begin())), "火堆删牌或升级战栗失败");
}

void StarterShop(AdventureRun& run, int stage, MapNodeId node) {
  // 第一家删最后一张防御，第二家删打击，使用商店实时价格扣款。
  const auto price = run.RemovalPrice(kPlayer).value();
  const auto& player = run.Resources().Players().at(0);
  const int gold = player.gold;
  Check(run.RemoveAtShop(kPlayer, stage, node, stage == 1 ? 5 : 0) &&
        player.gold == gold - price, "商店付费删牌失败");
  if (stage != 2) return;

  // 第二家再从真实货架购买与我一战！，沿用当前有效折扣。
  const auto stock = run.Stock(kPlayer).value();
  const auto item = std::find_if(stock.cards.begin(), stock.cards.end(), [](const auto& slot) {
    return !slot.sold && slot.card.definition == CardId(CardPool::Ironclad, 205);
  });
  Check(item != stock.cards.end(), "第二家商店没有与我一战！");
  const auto slot = static_cast<std::size_t>(item - stock.cards.begin());
  const int beforePurchase = player.gold;
  Check(run.BuyCard(kPlayer, stage, node, slot) && player.gold == beforePurchase - item->price &&
        player.deck.back().definition == item->card.definition && run.Stock(kPlayer)->cards.at(slot).sold,
        "商店购牌未扣款、未入组或未标记售罄");
}

void FullRun(std::uint64_t& visited, RunRandom* starter = nullptr) {
  visited = 0;
  auto map = GenerateStageMap(1, kSeed).value();
  AdventureRun run({starter ? StarterWarrior(*starter) : TestWarrior()}, map, kSeed);
  int bosses = 0;
  for (int stage = 1; stage <= 4; ++stage) {
    // 此种子的三张常规图依次走第 1、3、1 条生成主路，均无问号；最终图走编号 1 的火堆入口。
    const auto path = stage == 4 ? MapPath{1, 3} : map.mainPaths.at(stage == 2 ? 2 : 0);
    Check(map.stage == stage && path.size() == (stage == 4 ? 2u : 11u), "地图阶段或层数错误");
    int floor = 0;
    for (const auto node : path) {
      ++visited;
      const auto& expected = map.nodes.at(node);
      Check(!run.Won() && expected.floor == ++floor && expected.type != RoomType::Event,
            "提前通关、跳层或固定路线出现问号");
      const auto room = run.Enter(node);
      Check(room && room->type == expected.type, "进房失败或房间类型错误");
      switch (room->type) {
        case RoomType::Shop:
          if (starter) StarterShop(run, stage, node);
          break;
        case RoomType::Campfire:
          if (starter) StarterCamp(run, visited);
          else Check(run.Camp(kPlayer, CampAction::Rest), "火堆休息失败");
          break;
        case RoomType::Monster:
        case RoomType::Elite:
        case RoomType::Boss:
        case RoomType::Dragon:
          WinBattle(run, room->type, visited, starter);
          break;
        case RoomType::Chest: break;
        case RoomType::Event: throw std::runtime_error("固定路线不应进入事件");
      }
      if (room->type == RoomType::Chest || room->type == RoomType::Elite) {
        std::optional<std::size_t> slot;
        if (starter) {
          // 餐券进店回血，熔火之蛋强化后续攻击牌，船夹板抵挡第二轮伤害。
          const auto offer = run.OpenRelics(kPlayer).value();
          const auto relic = offer.slots.at(0).id;
          if (relic == CommonRelic(18) || relic == UncommonRelic(8) || relic == UncommonRelic(2)) slot = 0;
        }
        Check(run.ChooseRelic(kPlayer, stage, node, slot), "房间遗物领取或跳过失败");
      } else if (room->type == RoomType::Boss) {
        const auto offer = run.OpenBossRelics(kPlayer);
        Check(floor == 11 && offer && offer->boss == map.boss && !offer->selected,
              "阶段首领或遗物候选错误");
        if (starter && stage == 1) {
          Check(run.ChooseBossRelic(kPlayer, offer->boss, GeneralBossRelicId(14), {0, 1}),
                "空鸟笼未能删除两张打击");
          ++bosses;
          continue;
        }
        // 剪刀路线从当前候选领取诅咒钥匙与狂怒战旗；预设构筑沿用原来的选择。
        const auto relic = !starter ? offer->relics[offer->boss == StageBoss::Mirror ? 0 : 2]
            : stage == 2 ? GeneralBossRelicId(3) : BossRelicId(StageBoss::Minotaur, 2);
        Check(run.ChooseBossRelic(kPlayer, offer->boss, relic) &&
              run.Resources().Assets(kPlayer)->relics.count(relic), "首领遗物未入库");
        ++bosses;
      }
    }
    if (stage < 4) {
      map = GenerateStageMap(stage + 1, kSeed).value();
      Check(bosses == stage && run.AdvanceStage(map), "未击败阶段首领或跨图失败");
    }
  }
  Check(visited == 35 && bosses == 3 && run.Won() && run.Resources().Players().at(0).hp > 0 &&
        !run.Finish() && !run.StartBattle(BattleId{36}, kSeed).update.frame && run.Won(),
        "未通过全部 35 层或终局可重复结算、重开");
}
}  // namespace

int main() {
  std::uint64_t visited = 0;
  try {
    FullRun(visited);
    std::cout << "[PASS] 固定种子 " << kSeed << "，35 层、三位阶段首领、双阶段巨龙，通关一次\n";
    RunRandom random;
    FullRun(visited, &random);
    std::cout << "[PASS] 种子 236，正式战士剪刀开局、商店删牌与正式奖励，35 层通关一次" << std::endl;
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] seed=" << kSeed << " floor=" << visited << ' ' << error.what() << '\n';
    return 1;
  }
}
