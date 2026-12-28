/***************************************************************************
  文件名称：MockBattleFacade.cpp
  功    能：实现模拟界面使用的战斗操作及状态反馈。
  调用关系：MockBattleClient 引用本文件的实现。
  说    明：对应 MockBattleFacade.h 的接口，文件内辅助逻辑服务于模拟界面使用的战斗操作及状态反馈。
 ***************************************************************************/
#include "Mock/MockBattleFacade.h"

#include <algorithm>
#include <random>

namespace cocosthespire {
namespace {

constexpr int kPlayerId = 0;
constexpr int kHandLimit = 10;

}  // namespace

/***************************************************************************
  函数名称：MockBattleFacade::MockBattleFacade
  功    能：初始化 MockBattleFacade 对象，接收牌组、节点类型、玩家生命值。
  输入参数：deck：玩家永久牌组；node_type：地图节点类型；player_hp：玩家当前生命值；
            player_max_hp：玩家生命上限。
  返 回 值：无。
  说    明：处理过程中调用 mock::BuildEncounter、PushLog、StartPlayerTurn。
 ***************************************************************************/
MockBattleFacade::MockBattleFacade(const std::vector<CardData>& deck,
                                   NodeType node_type, int player_hp,
                                   int player_max_hp) {
  player_hp_ = std::max(1, player_hp);
  player_max_hp_ = std::max(1, player_max_hp);
  draw_pile_ = deck;
  std::mt19937 rng(20261206u);
  std::shuffle(draw_pile_.begin(), draw_pile_.end(), rng);

  int next_id = 100;
  for (const auto& spec : mock::BuildEncounter(node_type)) {
    EnemyState enemy;
    enemy.spec = spec;
    enemy.id = next_id++;
    enemy.hp = spec.max_hp;
    enemies_.push_back(enemy);
  }

  PushLog("战斗开始。");
  StartPlayerTurn();
  RefreshIntents();
}

/***************************************************************************
  函数名称：MockBattleFacade::PushEvent
  功    能：压入事件。
  输入参数：type：要处理的类别；source：操作来源；target：效果作用的目标；value：待处理的值；
            text：待处理的文本。
  返 回 值：无。
  说    明：由 MockBattleFacade 提供，使用当前实例的状态。
 ***************************************************************************/
void MockBattleFacade::PushEvent(BattleEventType type, int source, int target,
                                 int value, const std::string& text) {
  BattleEvent event;
  event.type = type;
  event.source_id = source;
  event.target_id = target;
  event.value = value;
  event.text = text;
  events_.push_back(event);
}

/***************************************************************************
  函数名称：MockBattleFacade::PushLog
  功    能：压入日志。
  输入参数：text：待处理的文本。
  返 回 值：无。
  说    明：处理过程中调用 PushEvent。
 ***************************************************************************/
void MockBattleFacade::PushLog(const std::string& text) {
  PushEvent(BattleEventType::kLog, -1, -1, 0, text);
}

/***************************************************************************
  函数名称：MockBattleFacade::AddStatus
  功    能：添加状态。
  输入参数：statuses：状态列表；type：要处理的类别；amount：本次数值变化量。
  返 回 值：无。
  说    明：在不满足处理条件时提前返回。
 ***************************************************************************/
void MockBattleFacade::AddStatus(std::vector<StatusStack>& statuses,
                                 StatusType type, int amount) {
  for (auto& stack : statuses) {
    if (stack.type == type) {
      stack.amount += amount;
      return;
    }
  }
  statuses.push_back(StatusStack{type, amount});
}

/***************************************************************************
  函数名称：MockBattleFacade::StatusAmount
  功    能：取得状态数值。
  输入参数：statuses：状态列表；type：要处理的类别。
  返 回 值：状态数值。
  说    明：按容器中的顺序逐项处理。
 ***************************************************************************/
int MockBattleFacade::StatusAmount(const std::vector<StatusStack>& statuses,
                                   StatusType type) const {
  for (const auto& stack : statuses) {
    if (stack.type == type) {
      return stack.amount;
    }
  }
  return 0;
}

/***************************************************************************
  函数名称：MockBattleFacade::DecayStatuses
  功    能：衰减状态。
  输入参数：statuses：状态列表。
  返 回 值：无。
  说    明：按容器中的顺序逐项处理。
 ***************************************************************************/
void MockBattleFacade::DecayStatuses(std::vector<StatusStack>& statuses) {
  for (auto& stack : statuses) {
    if ((stack.type == StatusType::kVulnerable ||
         stack.type == StatusType::kWeak) &&
        stack.amount > 0) {
      --stack.amount;
    }
  }
}

/***************************************************************************
  函数名称：MockBattleFacade::ShuffleDiscardIntoDraw
  功    能：洗牌弃牌写入抽牌。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 PushEvent。
 ***************************************************************************/
void MockBattleFacade::ShuffleDiscardIntoDraw() {
  if (discard_pile_.empty()) {
    return;
  }
  draw_pile_.insert(draw_pile_.end(), discard_pile_.begin(),
                    discard_pile_.end());
  discard_pile_.clear();
  std::mt19937 rng(
      static_cast<unsigned>(turn_number_ * 7919 + draw_pile_.size()));
  std::shuffle(draw_pile_.begin(), draw_pile_.end(), rng);
  PushEvent(BattleEventType::kShuffle, kPlayerId, -1,
            static_cast<int>(draw_pile_.size()), "弃牌堆洗入抽牌堆。");
}

/***************************************************************************
  函数名称：MockBattleFacade::DrawCards
  功    能：抽牌卡牌。
  输入参数：count：本次处理的数量。
  返 回 值：无。
  说    明：处理过程中调用 ShuffleDiscardIntoDraw、draw_pile_.pop_back、PushEvent。
 ***************************************************************************/
void MockBattleFacade::DrawCards(int count) {
  for (int i = 0; i < count; ++i) {
    if (static_cast<int>(hand_.size()) >= kHandLimit) {
      break;
    }
    if (draw_pile_.empty()) {
      ShuffleDiscardIntoDraw();
    }
    if (draw_pile_.empty()) {
      break;
    }
    hand_.push_back(draw_pile_.back());
    draw_pile_.pop_back();
    PushEvent(BattleEventType::kDraw, kPlayerId, -1, 1, "");
  }
}

/***************************************************************************
  函数名称：MockBattleFacade::StartPlayerTurn
  功    能：开始玩家回合。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 TickPoison、DrawCards、PushEvent。
 ***************************************************************************/
void MockBattleFacade::StartPlayerTurn() {
  phase_ = TurnPhase::kPlayerTurn;
  player_block_ = 0;
  energy_ = max_energy_;
  TickPoison(player_statuses_, kPlayerId, true);
  DrawCards(5);
  PushEvent(BattleEventType::kTurnStart, kPlayerId, -1, turn_number_,
            "第 " + std::to_string(turn_number_) + " 回合开始。");
  if (player_hp_ <= 0) {
    CheckBattleOver();
  }
}

/***************************************************************************
  函数名称：MockBattleFacade::RefreshIntents
  功    能：刷新意图。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StatusAmount。
 ***************************************************************************/
void MockBattleFacade::RefreshIntents() {
  for (auto& enemy : enemies_) {
    if (!enemy.alive) {
      continue;
    }
    IntentView intent;
    const int pattern = enemy.pattern++;
    if (enemy.spec.boss && pattern % 3 == 2) {
      intent.kind = IntentKind::kBuff;
      intent.value = enemy.spec.buff;
      intent.text = "强化";
    } else if (enemy.spec.defend > 0 && pattern % 2 == 1) {
      intent.kind = IntentKind::kDefend;
      intent.value = enemy.spec.defend;
      intent.text = "防御";
    } else {
      intent.kind = IntentKind::kAttack;
      intent.value = enemy.spec.attack +
                     StatusAmount(enemy.statuses, StatusType::kStrength);
      intent.text = "攻击";
    }
    enemy.intent = intent;
  }
}

/***************************************************************************
  函数名称：MockBattleFacade::DealDamageToEnemy
  功    能：造成伤害转为敌人。
  输入参数：enemy：敌人状态，通过引用传入；amount：本次数值变化量。
  返 回 值：无。
  说    明：处理过程中调用 StatusAmount、PushEvent。
 ***************************************************************************/
void MockBattleFacade::DealDamageToEnemy(EnemyState& enemy, int amount) {
  if (!enemy.alive) {
    return;
  }
  int damage = amount + StatusAmount(player_statuses_, StatusType::kStrength);
  if (StatusAmount(player_statuses_, StatusType::kWeak) > 0) {
    damage = static_cast<int>(damage * 0.75f);
  }
  if (StatusAmount(enemy.statuses, StatusType::kVulnerable) > 0) {
    damage = static_cast<int>(damage * 1.5f);
  }
  damage = std::max(0, damage);

  const int absorbed = std::min(enemy.block, damage);
  enemy.block -= absorbed;
  const int hp_loss = damage - absorbed;
  enemy.hp = std::max(0, enemy.hp - hp_loss);

  if (absorbed > 0) {
    PushEvent(BattleEventType::kBlockAbsorbed, kPlayerId, enemy.id, absorbed,
              enemy.spec.name + " 的护盾抵挡了 " + std::to_string(absorbed) +
                  " 点伤害。");
  }
  if (hp_loss > 0) {
    PushEvent(BattleEventType::kDamage, kPlayerId, enemy.id, hp_loss,
              "对 " + enemy.spec.name + " 造成 " + std::to_string(hp_loss) +
                  " 点伤害。");
  }
  if (enemy.hp <= 0 && enemy.alive) {
    enemy.alive = false;
    PushEvent(BattleEventType::kDeath, kPlayerId, enemy.id, 0,
              enemy.spec.name + " 被击败。");
  }
}

/***************************************************************************
  函数名称：MockBattleFacade::DealDamageToPlayer
  功    能：造成伤害转为玩家。
  输入参数：amount：本次数值变化量。
  返 回 值：无。
  说    明：处理过程中调用 StatusAmount、PushEvent。
 ***************************************************************************/
void MockBattleFacade::DealDamageToPlayer(int amount) {
  int damage = amount;
  if (StatusAmount(player_statuses_, StatusType::kVulnerable) > 0) {
    damage = static_cast<int>(damage * 1.5f);
  }
  damage = std::max(0, damage);

  const int absorbed = std::min(player_block_, damage);
  player_block_ -= absorbed;
  const int hp_loss = damage - absorbed;
  player_hp_ = std::max(0, player_hp_ - hp_loss);

  if (absorbed > 0) {
    PushEvent(BattleEventType::kBlockAbsorbed, -1, kPlayerId, absorbed,
              "护盾抵挡了 " + std::to_string(absorbed) + " 点伤害。");
  }
  if (hp_loss > 0) {
    PushEvent(BattleEventType::kDamage, -1, kPlayerId, hp_loss,
              "你受到 " + std::to_string(hp_loss) + " 点伤害。");
  }
  if (player_hp_ <= 0) {
    PushEvent(BattleEventType::kDeath, -1, kPlayerId, 0, "你倒下了。");
  }
}

/***************************************************************************
  函数名称：MockBattleFacade::TickPoison
  功    能：单次结算中毒。
  输入参数：statuses：状态列表；owner_id：持有者编号；player_owner：是否玩家持有者。
  返 回 值：无。
  说    明：处理过程中调用 PushEvent。
 ***************************************************************************/
void MockBattleFacade::TickPoison(std::vector<StatusStack>& statuses,
                                  int owner_id, bool player_owner) {
  for (auto& stack : statuses) {
    if (stack.type != StatusType::kPoison || stack.amount <= 0) {
      continue;
    }
    const int damage = stack.amount;
    --stack.amount;
    if (player_owner) {
      player_hp_ = std::max(0, player_hp_ - damage);
      PushEvent(BattleEventType::kPoisonTick, -1, kPlayerId, damage,
                "你受到 " + std::to_string(damage) + " 点中毒伤害。");
    } else {
      for (auto& enemy : enemies_) {
        if (enemy.id != owner_id) {
          continue;
        }
        enemy.hp = std::max(0, enemy.hp - damage);
        PushEvent(BattleEventType::kPoisonTick, -1, enemy.id, damage,
                  enemy.spec.name + " 受到 " + std::to_string(damage) +
                      " 点中毒伤害。");
        if (enemy.hp <= 0 && enemy.alive) {
          enemy.alive = false;
          PushEvent(BattleEventType::kDeath, -1, enemy.id, 0,
                    enemy.spec.name + " 毒发身亡。");
        }
        break;
      }
    }
  }
}

/***************************************************************************
  函数名称：MockBattleFacade::PlayCard
  功    能：在模拟战斗中处理手牌操作。
  输入参数：hand_index：手牌列表中的下标；target_enemy_id：界面中选中的敌人编号。
  返 回 值：供界面处理的出牌反馈。
  说    明：处理过程中调用 PlayResult::Fail、PushLog、DealDamageToEnemy。
 ***************************************************************************/
PlayResult MockBattleFacade::PlayCard(int hand_index, int target_enemy_id) {
  if (battle_over_) {
    return PlayResult::Fail(PlayCardError::kBattleOver, "战斗已经结束");
  }
  if (phase_ != TurnPhase::kPlayerTurn) {
    return PlayResult::Fail(PlayCardError::kNotPlayerTurn, "现在不是你的回合");
  }
  if (hand_index < 0 || hand_index >= static_cast<int>(hand_.size())) {
    return PlayResult::Fail(PlayCardError::kCardNotInHand, "这张牌不在手牌中");
  }

  const CardData card = hand_[static_cast<size_t>(hand_index)];
  if (energy_ < card.cost) {
    return PlayResult::Fail(PlayCardError::kNotEnoughEnergy, "能量不足");
  }

  EnemyState* target = nullptr;
  if (card.target == TargetType::kSingleEnemy) {
    for (auto& enemy : enemies_) {
      if (enemy.id == target_enemy_id) {
        target = &enemy;
        break;
      }
    }
    if (target == nullptr) {
      return PlayResult::Fail(PlayCardError::kInvalidTarget, "请选择一名敌人");
    }
    if (!target->alive) {
      return PlayResult::Fail(PlayCardError::kTargetDead, "目标已经倒下");
    }
  }

  energy_ -= card.cost;
  PushLog("打出【" + card.name + "】。");

  switch (card.type) {
    case CardType::kAttack: {
      if (card.target == TargetType::kAllEnemies) {
        for (auto& enemy : enemies_) {
          if (enemy.alive) {
            DealDamageToEnemy(enemy, card.value);
          }
        }
      } else if (target != nullptr) {
        DealDamageToEnemy(*target, card.value);
        if (card.value2 > 0 && target->alive) {
          AddStatus(target->statuses, StatusType::kPoison, card.value2);
          PushLog(target->spec.name + " 中毒 " + std::to_string(card.value2) +
                  " 层。");
        }
      }
      break;
    }
    case CardType::kSkill: {
      player_block_ += card.value;
      PushEvent(BattleEventType::kBlockGained, kPlayerId, kPlayerId, card.value,
                "获得 " + std::to_string(card.value) + " 点护盾。");
      if (card.value2 > 0) {
        DrawCards(card.value2);
      }
      break;
    }
    case CardType::kPower: {
      AddStatus(player_statuses_, StatusType::kStrength, card.value);
      PushLog("获得 " + std::to_string(card.value) + " 点力量。");
      break;
    }
    default:
      break;
  }

  hand_.erase(hand_.begin() + hand_index);
  if (card.exhaust) {
    exhaust_pile_.push_back(card);
    PushEvent(BattleEventType::kDiscard, kPlayerId, -1, 0,
              "【" + card.name + "】被消耗。");
  } else {
    discard_pile_.push_back(card);
  }

  CheckBattleOver();
  return PlayResult::Ok();
}

/***************************************************************************
  函数名称：MockBattleFacade::EndTurn
  功    能：计算操作反馈中的结束回合。
  输入参数：无。
  返 回 值：供界面处理的出牌反馈。
  说    明：处理过程中调用 PlayResult::Fail、PushEvent、RunEnemyTurn。
 ***************************************************************************/
PlayResult MockBattleFacade::EndTurn() {
  if (battle_over_) {
    return PlayResult::Fail(PlayCardError::kBattleOver, "战斗已经结束");
  }
  if (phase_ != TurnPhase::kPlayerTurn) {
    return PlayResult::Fail(PlayCardError::kNotPlayerTurn, "敌方正在行动");
  }
  for (const auto& card : hand_) {
    discard_pile_.push_back(card);
  }
  hand_.clear();
  PushEvent(BattleEventType::kDiscard, kPlayerId, -1,
            static_cast<int>(discard_pile_.size()), "手牌已弃置。");
  RunEnemyTurn();
  return PlayResult::Ok();
}

/***************************************************************************
  函数名称：MockBattleFacade::RunEnemyTurn
  功    能：执行敌人回合。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 PushEvent、TickPoison、DealDamageToPlayer。
 ***************************************************************************/
void MockBattleFacade::RunEnemyTurn() {
  phase_ = TurnPhase::kEnemyTurn;
  PushEvent(BattleEventType::kTurnEnd, kPlayerId, -1, turn_number_,
            "你的回合结束。");

  for (auto& enemy : enemies_) {
    if (!enemy.alive) {
      continue;
    }
    enemy.block = 0;
    TickPoison(enemy.statuses, enemy.id, false);
    if (!enemy.alive) {
      continue;
    }
    if (enemy.intent.kind == IntentKind::kAttack) {
      DealDamageToPlayer(enemy.intent.value);
    } else if (enemy.intent.kind == IntentKind::kDefend) {
      enemy.block += enemy.intent.value;
      PushEvent(BattleEventType::kBlockGained, enemy.id, enemy.id,
                enemy.intent.value,
                enemy.spec.name + " 获得 " +
                    std::to_string(enemy.intent.value) + " 点护盾。");
    } else if (enemy.intent.kind == IntentKind::kBuff) {
      AddStatus(enemy.statuses, StatusType::kStrength, enemy.spec.buff);
      PushLog(enemy.spec.name + " 获得 " + std::to_string(enemy.spec.buff) +
              " 点力量。");
    }
    DecayStatuses(enemy.statuses);
    if (player_hp_ <= 0) {
      break;
    }
  }

  if (player_hp_ <= 0) {
    battle_over_ = true;
    victory_ = false;
    PushLog("战斗失败。");
    return;
  }
  if (std::all_of(enemies_.begin(), enemies_.end(),
                  [](const EnemyState& enemy) { return !enemy.alive; })) {
    battle_over_ = true;
    victory_ = true;
    PushLog("战斗胜利。");
    return;
  }

  ++turn_number_;
  DecayStatuses(player_statuses_);
  StartPlayerTurn();
  RefreshIntents();
}

/***************************************************************************
  函数名称：MockBattleFacade::CheckBattleOver
  功    能：检查战斗结束。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 PushLog。
 ***************************************************************************/
void MockBattleFacade::CheckBattleOver() {
  if (battle_over_) {
    return;
  }
  if (player_hp_ <= 0) {
    battle_over_ = true;
    victory_ = false;
    PushLog("战斗失败。");
    return;
  }
  if (std::all_of(enemies_.begin(), enemies_.end(),
                  [](const EnemyState& enemy) { return !enemy.alive; })) {
    battle_over_ = true;
    victory_ = true;
    PushLog("战斗胜利。");
  }
}

/***************************************************************************
  函数名称：MockBattleFacade::GetState
  功    能：读取当前战斗的界面状态。
  输入参数：无。
  返 回 值：由实现对象持有的只读视图引用。
  说    明：调用方应在当前客户端有效期间使用，后续更新可能刷新视图。
 ***************************************************************************/
const BattleViewState& MockBattleFacade::GetState() const {
  view_ = BattleViewState();
  view_.player.id = kPlayerId;
  view_.player.name = "玩家";
  view_.player.hp = player_hp_;
  view_.player.max_hp = player_max_hp_;
  view_.player.block = player_block_;
  view_.player.energy = energy_;
  view_.player.max_energy = max_energy_;
  view_.player.statuses = player_statuses_;
  view_.player.alive = player_hp_ > 0;

  for (const auto& enemy : enemies_) {
    EnemyView enemy_view;
    enemy_view.id = enemy.id;
    enemy_view.name = enemy.spec.name;
    enemy_view.hp = enemy.hp;
    enemy_view.max_hp = enemy.spec.max_hp;
    enemy_view.block = enemy.block;
    enemy_view.statuses = enemy.statuses;
    enemy_view.intent = enemy.intent;
    enemy_view.alive = enemy.alive;
    enemy_view.is_boss = enemy.spec.boss;
    view_.enemies.push_back(enemy_view);
  }

  for (size_t i = 0; i < hand_.size(); ++i) {
    const CardData& card = hand_[i];
    CardViewData data;
    data.instance_id = static_cast<int>(i);
    data.name = card.name;
    data.description = card.description;
    data.cost = card.cost;
    data.type = card.type;
    data.rarity = card.rarity;
    data.target = card.target;
    data.faction = card.faction;
    data.upgraded = card.upgraded;
    data.playable = phase_ == TurnPhase::kPlayerTurn && energy_ >= card.cost &&
                    !battle_over_;
    view_.hand.push_back(data);
  }

  view_.draw_pile_size = static_cast<int>(draw_pile_.size());
  view_.discard_pile_size = static_cast<int>(discard_pile_.size());
  view_.exhaust_pile_size = static_cast<int>(exhaust_pile_.size());
  view_.phase = phase_;
  view_.turn_number = turn_number_;
  view_.battle_over = battle_over_;
  view_.victory = victory_;
  return view_;
}

/***************************************************************************
  函数名称：MockBattleFacade::ConsumeEvents
  功    能：取出待播放的战斗表现事件。
  输入参数：无。
  返 回 值：事件列表。
  说    明：消费后由场景按顺序播放，避免重复播放已取出的事件。
 ***************************************************************************/
std::vector<BattleEvent> MockBattleFacade::ConsumeEvents() {
  std::vector<BattleEvent> events;
  events.swap(events_);
  return events;
}

}  // namespace cocosthespire
