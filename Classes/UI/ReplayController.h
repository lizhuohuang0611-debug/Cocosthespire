/***************************************************************************
  文件名称：ReplayController.h
  功    能：管理回放帧的位置及播放控制。
  调用关系：ReplayPlayer、ReplayControllerTests、ReplayHistoryTests 引用本文件的声明，
            主要使用 Replay 中的声明。
  说    明：使用 Replay 定义的类型表达界面控件数据。
 ***************************************************************************/
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include <variant>

#include "Records/Replay.h"

namespace cocosthespire {

// 只持有记录值，不暴露命令、时钟、实时客户端或可变视图。
/***************************************************************************
  类型名称：ReplayController
  功    能：管理回放帧的位置及播放控制。
  说    明：通过 record、count、index 提供相关操作。
 ***************************************************************************/
class ReplayController {
 public:
  /***************************************************************************
    函数名称：ReplayController
    功    能：初始化 ReplayController 对象，接收记录。
    输入参数：record：待处理的记录。
    返 回 值：无。
    说    明：由 ReplayController 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit ReplayController(cts::records::ReplayRecord record)
      : record_(std::move(record)) {}

  /***************************************************************************
    函数名称：record
    功    能：计算记录回放记录中的读取记录。
    输入参数：无。
    返 回 值：记录回放记录的引用。
    说    明：直接访问成员 record_。
   ***************************************************************************/
  const cts::records::ReplayRecord& record() const { return record_; }
  /***************************************************************************
    函数名称：count
    功    能：查询当前记录包含的步数。
    输入参数：无。
    返 回 值：回放步数。
    说    明：用于限制导航范围。
   ***************************************************************************/
  std::size_t count() const { return record_.steps.size(); }
  /***************************************************************************
    函数名称：index
    功    能：计算数量中的读取索引。
    输入参数：无。
    返 回 值：索引。
    说    明：直接访问成员 index_。
   ***************************************************************************/
  std::size_t index() const { return index_; }
  /***************************************************************************
    函数名称：at_end
    功    能：位于结束。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 count() == 0 || index_ == count() - 1 为依据，
              返回值随当前状态变化。
   ***************************************************************************/
  bool at_end() const { return count() == 0 || index_ == count() - 1; }
  /***************************************************************************
    函数名称：playing
    功    能：读取正在播放。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 playing_。
   ***************************************************************************/
  bool playing() const { return playing_; }
  /***************************************************************************
    函数名称：speed
    功    能：计算数值中的读取速度。
    输入参数：无。
    返 回 值：速度。
    说    明：直接访问成员 speed_。
   ***************************************************************************/
  int speed() const { return speed_; }

  /***************************************************************************
    函数名称：step
    功    能：查询当前回放位置。
    输入参数：无。
    返 回 值：当前步骤下标。
    说    明：用于定位播放中的记录。
   ***************************************************************************/
  const cts::records::ReplayStep* step() const {
    return count() ? &record_.steps[index_] : nullptr;
  }

  /***************************************************************************
    函数名称：hand_owner
    功    能：取得手牌持有者。
    输入参数：无。
    返 回 值：玩家视图指针，未找到时返回 nullptr。
    说    明：处理过程中调用 step。
   ***************************************************************************/
  const cts::protocol::PlayerView* hand_owner() const {
    const auto* current = step();
    if (!current || record_.viewer == cts::protocol::PlayerId{}) return nullptr;
    for (const auto& player : current->frame.snapshot.players)
      if (player.player == record_.viewer) return &player;
    return nullptr;
  }

  /***************************************************************************
    类型名称：NextAction
    功    能：封装下一项的执行步骤。
    说    明：包含 action、hand_index、legacy_potion_name 字段。
   ***************************************************************************/
  struct NextAction {
    cts::records::ReplayAction action;
    std::optional<std::size_t> hand_index;
    std::string_view legacy_potion_name;  // 借用 record() 中的 v1 操作文本。
  };

  /***************************************************************************
    函数名称：next_action
    功    能：取得下一项行为。
    输入参数：无。
    返 回 值：下一项行为，未取得结果时为空。
    说    明：处理过程中调用 at_end、step、LegacyAction。
   ***************************************************************************/
  std::optional<NextAction> next_action() const {
    namespace wire = cts::protocol;
    using cts::records::ReplayActionKind;
    if (at_end()) return std::nullopt;
    const auto& snapshot = step()->frame.snapshot;
    if (snapshot.outcome || snapshot.phase == wire::BattlePhase::Victory ||
        snapshot.phase == wire::BattlePhase::Defeat)
      return std::nullopt;

    const auto& next = record_.steps[index_ + 1];
    std::optional<NextAction> result;
    if (next.markedAction)
      result = NextAction{*next.markedAction, {}, {}};
    else if (record_.legacy &&
             snapshot.phase == wire::BattlePhase::PlayerAction &&
             !snapshot.pendingChoice)
      result = LegacyAction(next);
    if (!result) return std::nullopt;

    auto& action = result->action;
    const auto* owner =
        action.player == record_.viewer ? hand_owner() : nullptr;
    if (action.kind == ReplayActionKind::Card) {
      if (owner && action.card != wire::CardInstanceId{}) {
        const auto found = std::find_if(
            owner->hand.begin(), owner->hand.end(),
            [&](const auto& card) { return card.id == action.card; });
        if (found != owner->hand.end())
          result->hand_index =
              static_cast<std::size_t>(found - owner->hand.begin());
      }
      if (!result->hand_index) action.card = {};
    } else if (action.slot &&
               (!owner || *action.slot >= owner->potionCapacity ||
                *action.slot >= owner->potions.size() ||
                owner->potions[*action.slot] != action.potion)) {
      action.slot.reset();
    }
    return result;
  }

  /***************************************************************************
    函数名称：SetSpeed
    功    能：设置速度。
    输入参数：speed：速度。
    返 回 值：无。
    说    明：由 ReplayController 提供，使用当前实例的状态。
   ***************************************************************************/
  void SetSpeed(int speed) {
    if (speed == 1 || speed == 2 || speed == 4) speed_ = speed;
  }

  /***************************************************************************
    函数名称：Pause
    功    能：暂停回放控制器。
    输入参数：无。
    返 回 值：无。
    说    明：由 ReplayController 提供，使用当前实例的状态。
   ***************************************************************************/
  void Pause() {
    playing_ = false;
    elapsed_ = 0.0;
  }
  /***************************************************************************
    函数名称：Toggle
    功    能：切换回放控制器。
    输入参数：无。
    返 回 值：无。
    说    明：以 Pause() 为依据。
   ***************************************************************************/
  void Toggle() {
    if (playing_) return Pause();
    if (count() < 2) return;
    if (at_end()) Seek(0);
    playing_ = true;
  }

  /***************************************************************************
    函数名称：Seek
    功    能：定位回放控制器。
    输入参数：index：目标索引。
    返 回 值：无。
    说    明：处理过程中调用 Pause。
   ***************************************************************************/
  void Seek(std::size_t index) {
    Pause();
    index_ = count() ? std::min(index, count() - 1) : 0;
  }

  /***************************************************************************
    函数名称：Step
    功    能：步进回放控制器。
    输入参数：direction：数值参数。
    返 回 值：无。
    说    明：处理过程中调用 Seek、at_end。
   ***************************************************************************/
  void Step(int direction) {
    if (direction < 0) Seek(index_ > 0 ? index_ - 1 : 0);
    if (direction > 0 && !at_end()) Seek(index_ + 1);
  }

  /***************************************************************************
    函数名称：RoundTarget
    功    能：取得轮次目标。
    输入参数：direction：数值参数。
    返 回 值：轮次目标。
    说    明：处理过程中调用 step、round_at。
   ***************************************************************************/
  std::size_t RoundTarget(int direction) const {
    if (!step() || direction == 0) return index_;
    const auto round_at = [this](std::size_t i) {
      return record_.steps[i].frame.snapshot.stamp.round;
    };
    const auto current = round_at(index_);
    std::size_t i = index_;
    if (direction > 0) {
      while (i + 1 < count() && round_at(i + 1) == current) ++i;
      return i + 1 < count() ? i + 1 : index_;
    }
    while (i > 0 && round_at(i - 1) == current) --i;
    if (i < index_ || i == 0) return i;
    const auto previous = round_at(--i);
    while (i > 0 && round_at(i - 1) == previous) --i;
    return i;
  }

  // 模拟传输节奏，录像只保存帧顺序，不记录实际时间。
  /***************************************************************************
    函数名称：Tick
    功    能：单次结算。
    输入参数：seconds：数值参数。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 at_end、Pause。
   ***************************************************************************/
  bool Tick(double seconds) {
    if (!playing_ || !std::isfinite(seconds) || seconds <= 0.0) return false;
    constexpr double kSecondsPerStep = 0.8;
    elapsed_ += std::min(seconds, 0.25) * speed_;
    const auto first = index_;
    while (!at_end() && elapsed_ >= kSecondsPerStep) {
      elapsed_ -= kSecondsPerStep;
      ++index_;
    }
    if (at_end()) Pause();
    return first != index_;
  }

 private:
  /***************************************************************************
    函数名称：LegacyAction
    功    能：取得旧版行为。
    输入参数：next：下一条命令的预期序号。
    返 回 值：下一项行为，未取得结果时为空。
    说    明：处理过程中调用 take、text.substr、is_command。
   ***************************************************************************/
  std::optional<NextAction> LegacyAction(
      const cts::records::ReplayStep& next) const {
    namespace wire = cts::protocol;
    using cts::records::ReplayActionKind;
    auto text = std::string_view(next.action);
    const auto take = [&text](std::string_view prefix) {
      if (text.substr(0, prefix.size()) != prefix) return false;
      text.remove_prefix(prefix.size());
      return true;
    };
    // v1 使用固定的房主和访客前缀，与名单展示顺序无关。
    wire::PlayerId player;
    if (take("席1："))
      player = wire::kHostPlayer;
    else if (take("席2："))
      player = wire::kGuestPlayer;
    else
      return std::nullopt;

    text = text.substr(0, std::min(text.find(" → "), text.find(" · ")));
    const auto is_command = [&text](std::string_view verb) {
      return text == verb ||
             (text.size() > verb.size() && text[verb.size()] == ' ' &&
              text.substr(0, verb.size()) == verb);
    };
    constexpr std::string_view potion_verb = "使用药水";
    if (is_command(potion_verb)) {
      // 仅使用记录中的公开名称，v1 不提供位置。
      if (text.size() > potion_verb.size())
        text.remove_prefix(potion_verb.size() + 1);
      else
        text = {};
      cts::records::ReplayAction action{};
      action.kind = ReplayActionKind::Potion;
      action.player = player;
      return NextAction{action, {}, text};
    }
    // 自动出牌、重放和选择后结算也会产生 CardPlayed。
    // 读取首次出牌前，先确认 v1 记录器写入了明确的手动命令。
    if (!is_command("出牌")) return std::nullopt;
    for (const auto& event : next.frame.events) {
      const auto* played = std::get_if<wire::CardPlayedEvent>(&event.data);
      if (!played) continue;
      if (played->player != player ||
          played->card.definition == wire::CardDefinitionId{})
        return std::nullopt;
      cts::records::ReplayAction action{};
      action.kind = ReplayActionKind::Card;
      action.player = player;
      if (player == record_.viewer) action.card = played->card.id;
      action.definition = played->card.definition;
      action.upgraded = played->card.upgraded;
      return NextAction{action, {}, {}};
    }
    return std::nullopt;
  }

  cts::records::ReplayRecord record_;
  std::size_t index_ = 0;
  int speed_ = 1;
  bool playing_ = false;
  double elapsed_ = 0.0;
};

}  // namespace cocosthespire
