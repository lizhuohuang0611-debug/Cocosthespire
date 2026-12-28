/***************************************************************************
  文件名称：ReplayPlayer.cpp
  功    能：实现展示回放帧及对应的战斗画面。
  调用关系：RunRecap 引用本文件的实现，
            主要使用 Constants、CardDescriptions、Characters 中的声明。
  说    明：对应 ReplayPlayer.h 的接口，文件内辅助逻辑服务于展示回放帧及对应的战斗画面。
 ***************************************************************************/
#include "UI/ReplayPlayer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "Common/Constants.h"
#include "Content/CardDescriptions.h"
#include "Content/Characters.h"
#include "Content/Potions/PotionCatalog.h"
#include "Core/Contracts/StatusIds.h"
#include "Integration/EnemyDisplayInfo.h"
#include "UI/BattleArt.h"
#include "UI/CardView.h"
#include "UI/HealthBar.h"
#include "UI/IntentBadge.h"
#include "UI/StatusRow.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

namespace wire = cts::protocol;
namespace content = cts::content;
using cts::records::ReplayActionKind;
using cts::records::ReplayRecord;

constexpr float kLogX = 807.0f;
constexpr float kLogWidth = 450.0f;
constexpr float kTimelineX = 190.0f;
constexpr float kTimelineWidth = 900.0f;
constexpr float kTimelineY = 90.0f;
constexpr std::size_t kEnemiesPerPage = 5;
constexpr std::size_t kCardsPerPage = 10;
constexpr std::size_t kEventsPerPage = 9;
constexpr float kReplayHandY = 181.0f;  // 播放控件位于扇形手牌下方。
constexpr float kReplayCardScale = 0.74f;
const Rect kSidePanelRect(kLogX, 222.0f, kLogWidth, 392.0f);

/***************************************************************************
  函数名称：Text
  功    能：计算标签中的读取文本。
  输入参数：node：当前章节的房间编号；value：待处理的值；x：横坐标；y：纵坐标；width：宽度；font：字体，
            默认为 17.0f；color：显示颜色，默认为 theme::kText；center：是否中心，
            默认为 false。
  返 回 值：本次读取的文本。
  说    明：处理过程中调用 theme::MakeLabel、label->setAnchorPoint、Vec2。
 ***************************************************************************/
Label* Text(Node* node, const std::string& value, float x, float y, float width,
            float font = 17.0f, const Color3B& color = theme::kText,
            bool center = false) {
  auto* label = theme::MakeLabel(value, font, color);
  label->setAnchorPoint(Vec2(center ? 0.5f : 0.0f, 0.5f));
  label->setPosition(x, y);
  const auto actual = label->getContentSize().width;
  if (actual > width) label->setScale(width / actual);
  node->addChild(label, 1);
  return label;
}

/***************************************************************************
  函数名称：Panel
  功    能：面板。
  输入参数：node：当前章节的房间编号；rect：目标矩形；fill：填充颜色，默认为 theme::kPanelFill。
  返 回 值：无。
  说    明：处理过程中调用 DrawNode::create、theme::DrawPanel、node->addChild。
 ***************************************************************************/
void Panel(Node* node, const Rect& rect,
           const Color4F& fill = theme::kPanelFill) {
  auto* draw = DrawNode::create();
  theme::DrawPanel(draw, rect, 9.0f, fill, theme::kPanelBorder);
  node->addChild(draw);
}

/***************************************************************************
  函数名称：Button
  功    能：构建回放界面的操作按钮。
  输入参数：node：当前章节的房间编号；text：待处理的文本；x：横坐标；y：纵坐标；width：宽度；
            click：点击事件；enabled：是否启用，默认为 true；active：是否活跃，
            默认为 false；height：高度，默认为 34.0f。
  返 回 值：扁平按钮指针。
  说    明：处理过程中调用 FlatButton::Create、Size、button->SetFontSize。
 ***************************************************************************/
FlatButton* Button(Node* node, const std::string& text, float x, float y,
                   float width, const std::function<void()>& click,
                   bool enabled = true, bool active = false,
                   float height = 34.0f) {
  auto* button = FlatButton::Create(text, Size(width, height), click);
  button->SetFontSize(15.0f);
  button->SetEnabled(enabled);
  button->SetAccent(active);
  button->setPosition(x, y);
  node->addChild(button, 2);
  return button;
}

/***************************************************************************
  函数名称：PageCount
  功    能：取得页面数量。
  输入参数：size：本次处理的大小；page_size：页面尺寸。
  返 回 值：页面数量。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
std::size_t PageCount(std::size_t size, std::size_t page_size) {
  return std::max(std::size_t{1}, (size + page_size - 1) / page_size);
}

/***************************************************************************
  函数名称：Pager
  功    能：分页器。
  输入参数：node：当前章节的房间编号；page：当前页号；size：本次处理的大小；page_size：页面尺寸；
            x：横坐标；y：纵坐标；refresh：刷新。
  返 回 值：无。
  说    明：处理过程中调用 PageCount、Button、Text。
 ***************************************************************************/
void Pager(Node* node, std::size_t& page, std::size_t size,
           std::size_t page_size, float x, float y,
           const std::function<void()>& refresh) {
  const auto pages = PageCount(size, page_size);
  page = std::min(page, pages - 1);
  if (pages < 2) return;
  auto* value = &page;
  Button(
      node, "‹", x - 49.0f, y, 29.0f,
      [value, refresh]() {
        --*value;
        refresh();
      },
      page > 0, false, 25.0f);
  Text(node, std::to_string(page + 1) + "/" + std::to_string(pages), x, y,
       65.0f, 13.0f, theme::kTextDim, true);
  Button(
      node, "›", x + 49.0f, y, 29.0f,
      [value, refresh]() {
        ++*value;
        refresh();
      },
      page + 1 < pages, false, 25.0f);
}

/***************************************************************************
  函数名称：IdText
  功    能：取得编号文本。
  输入参数：id：待定位的编号。
  返 回 值：编号文本对应的文本。
  说    明：以 std::to_string(static_cast<std::uint64_t>(id)) 为依据。
 ***************************************************************************/
template <class Id>
std::string IdText(Id id) {
  return std::to_string(static_cast<std::uint64_t>(id));
}

/***************************************************************************
  函数名称：CardName
  功    能：取得牌名称。
  输入参数：id：卡牌定义编号；upgraded：是否使用升级形态。
  返 回 值：牌名称对应的文本。
  说    明：处理过程中调用 content::FindCardInfo、IdText。
 ***************************************************************************/
std::string CardName(wire::CardDefinitionId id, bool upgraded) {
  const auto* info =
      content::FindCardInfo(static_cast<cts::battle::CardDefinitionId>(id));
  return (info ? std::string(info->name) : "未知卡牌 #" + IdText(id)) +
         (upgraded ? "+" : "");
}

/***************************************************************************
  函数名称：PotionName
  功    能：取得药水名称。
  输入参数：id：药水定义编号。
  返 回 值：药水名称对应的文本。
  说    明：处理过程中调用 content::FindPotionInfo、IdText。
 ***************************************************************************/
std::string PotionName(wire::PotionDefinitionId id) {
  const auto* info =
      content::FindPotionInfo(static_cast<content::PotionId>(id));
  return info ? std::string(info->name) : "未知药水 #" + IdText(id);
}

/***************************************************************************
  函数名称：StatusName
  功    能：取得状态名称。
  输入参数：id：状态类型编号。
  返 回 值：状态名称对应的文本。
  说    明：处理过程中调用 content::StatusName、IdText。
 ***************************************************************************/
std::string StatusName(wire::StatusTypeId id) {
  auto label = content::StatusName(static_cast<cts::battle::StatusTypeId>(id));
  if (label == "未知状态") label += " #" + IdText(id);
  return label;
}

/***************************************************************************
  函数名称：SeatName
  功    能：取得席位名称。
  输入参数：record：待处理的记录；id：玩家身份。
  返 回 值：席位名称对应的文本。
  说    明：处理过程中调用 content::FindCharacterInfo、IdText。
 ***************************************************************************/
std::string SeatName(const ReplayRecord& record, wire::PlayerId id) {
  for (std::size_t i = 0; i < record.seats.size(); ++i) {
    const auto& seat = record.seats[i];
    if (seat.player != id) continue;
    const auto* info = content::FindCharacterInfo(
        static_cast<cts::battle::CharacterDefinitionId>(seat.character));
    const auto name = !seat.name.empty() ? seat.name
                      : info             ? std::string(info->name)
                                         : "角色 #" + IdText(seat.character);
    return "席位 " + std::to_string(i + 1) + " · " + name;
  }
  return "未知席位 #" + IdText(id);
}

/***************************************************************************
  函数名称：EntityName
  功    能：取得实体名称。
  输入参数：record：待处理的记录；snapshot：已发布的战斗状态快照；id：实体编号。
  返 回 值：实体名称对应的文本。
  说    明：处理过程中调用 SeatName、IdText。
 ***************************************************************************/
std::string EntityName(const ReplayRecord& record,
                       const wire::BattleSnapshot& snapshot,
                       wire::EntityId id) {
  for (const auto& player : snapshot.players)
    if (player.combatant.id == id) return SeatName(record, player.player);
  for (const auto& enemy : record.enemies)
    if (enemy.entity == id)
      return !enemy.name.empty()
                 ? enemy.name
                 : (enemy.definition ? "敌人 #" + IdText(enemy.definition)
                                     : "敌方实体 #" + IdText(id));
  if (std::any_of(snapshot.enemies.begin(), snapshot.enemies.end(),
                  [id](const auto& enemy) { return enemy.combatant.id == id; }))
    return "敌方实体 #" + IdText(id);
  return "未知实体 #" + IdText(id);
}

/***************************************************************************
  函数名称：RoomName
  功    能：取得房间名称。
  输入参数：room：房间标识。
  返 回 值：房间名称对应的文本指针。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
const char* RoomName(content::RoomType room) {
  switch (room) {
    case content::RoomType::Monster:
      return "普通战斗";
    case content::RoomType::Elite:
      return "精英";
    case content::RoomType::Boss:
      return "首领";
    case content::RoomType::Dragon:
      return "巨龙";
    case content::RoomType::Event:
      return "事件战斗";
    default:
      return "未知战斗房间";
  }
}

/***************************************************************************
  函数名称：OutcomeName
  功    能：取得胜负名称。
  输入参数：outcome：战斗胜负。
  返 回 值：胜负名称对应的文本指针。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
const char* OutcomeName(wire::BattleOutcome outcome) {
  switch (outcome) {
    case wire::BattleOutcome::Victory:
      return "胜利";
    case wire::BattleOutcome::Defeat:
      return "失败";
  }
  return "未知结果";
}

/***************************************************************************
  函数名称：PhaseName
  功    能：取得阶段名称。
  输入参数：phase：当前战斗阶段。
  返 回 值：阶段名称对应的文本指针。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
const char* PhaseName(wire::BattlePhase phase) {
  switch (phase) {
    case wire::BattlePhase::Initialization:
      return "初始化";
    case wire::BattlePhase::PlayerAction:
      return "玩家行动";
    case wire::BattlePhase::EndTurnSettlement:
      return "回合结束结算";
    case wire::BattlePhase::EnemyAction:
      return "敌方行动";
    case wire::BattlePhase::NextRound:
      return "开始下回合";
    case wire::BattlePhase::VictorySettlement:
      return "胜利结算";
    case wire::BattlePhase::Victory:
      return "胜利";
    case wire::BattlePhase::Defeat:
      return "失败";
  }
  return "未知阶段";
}

/***************************************************************************
  函数名称：ZoneName
  功    能：取得牌区名称。
  输入参数：zone：指定的牌区。
  返 回 值：牌区名称对应的文本指针。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
const char* ZoneName(wire::CardZone zone) {
  switch (zone) {
    case wire::CardZone::Draw:
      return "抽牌堆";
    case wire::CardZone::Hand:
      return "手牌";
    case wire::CardZone::Resolving:
      return "结算区";
    case wire::CardZone::Discard:
      return "弃牌堆";
    case wire::CardZone::Exhaust:
      return "消耗堆";
  }
  return "未知牌区";
}

/***************************************************************************
  函数名称：DamageName
  功    能：取得伤害名称。
  输入参数：kind：本次操作的类别。
  返 回 值：伤害名称对应的文本指针。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
const char* DamageName(wire::DamageKind kind) {
  switch (kind) {
    case wire::DamageKind::Attack:
      return "攻击";
    case wire::DamageKind::Poison:
      return "中毒";
    case wire::DamageKind::HpCost:
      return "生命消耗";
    case wire::DamageKind::NonAttack:
      return "非攻击伤害";
    case wire::DamageKind::HpLoss:
      return "失去生命";
    case wire::DamageKind::Retaliation:
      return "反击";
  }
  return "伤害";
}

/***************************************************************************
  函数名称：ChoiceName
  功    能：取得选择名称。
  输入参数：domain：允许选择的目标范围。
  返 回 值：选择名称对应的文本指针。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
const char* ChoiceName(wire::TargetDomain domain) {
  switch (domain) {
    case wire::TargetDomain::None:
      return "选择";
    case wire::TargetDomain::Self:
      return "选择自身";
    case wire::TargetDomain::LivingPlayers:
      return "选择玩家";
    case wire::TargetDomain::LivingEnemies:
      return "选择敌人";
    case wire::TargetDomain::OwnHand:
      return "选择手牌";
    case wire::TargetDomain::OwnDiscard:
      return "选择弃牌堆中的牌";
    case wire::TargetDomain::OwnExhaust:
      return "选择消耗堆中的牌";
    case wire::TargetDomain::OwnDraw:
      return "选择抽牌堆中的牌";
    case wire::TargetDomain::OtherLivingPlayers:
      return "选择队友";
    case wire::TargetDomain::GeneratedCards:
      return "选择生成的牌";
  }
  return "未知选择";
}

/***************************************************************************
  函数名称：DescribeChoice
  功    能：生成选择的说明文本。
  输入参数：record：待处理的记录；choice：本次选择。
  返 回 值：用于界面展示的中文说明。
  说    明：处理过程中调用 SeatName、ChoiceName。
 ***************************************************************************/
std::string DescribeChoice(const ReplayRecord& record,
                           const wire::ChoiceView& choice) {
  auto label = SeatName(record, choice.owner) + "：";
  if (choice.owner != record.viewer) return label + "等待选择（选项不公开）";
  label += ChoiceName(choice.rule.domain);
  label += " · " + std::to_string(choice.rule.minCount);
  if (choice.rule.minCount != choice.rule.maxCount)
    label += "–" + std::to_string(choice.rule.maxCount);
  return label + " 项";
}

/***************************************************************************
  函数名称：Intent
  功    能：从回放状态中提取敌方意图。
  输入参数：record：待处理的记录；snapshot：已发布的战斗状态快照；intent：敌方行动意图。
  返 回 值：意图视图。
  说    明：处理过程中调用 content::FindBossMove、content::FindMonster、monster->FindMove。
 ***************************************************************************/
IntentView Intent(const ReplayRecord& record,
                  const wire::BattleSnapshot& snapshot,
                  const wire::EnemyIntent& intent) {
  IntentView result;
  if (intent.moveId == static_cast<unsigned>(content::DragonMove::W1))
    result.title = "僵直";
  else if (const auto* move = content::FindBossMove(intent.moveId))
    result.title = move->name;
  else if (const auto* monster = content::FindMonster(intent.moveId / 10))
    if (const auto* move = monster->FindMove(intent.moveId))
      result.title = move->name;

  bool first = true;
  for (const auto& preview : intent.previews) {
    std::string text;
    IntentKind style = IntentKind::kUnknown;
    switch (preview.kind) {
      case wire::IntentKind::Attack:
        style = IntentKind::kAttack;
        text = "攻击 " + std::to_string(preview.amount);
        if (preview.repetitions > 1)
          text += "×" + std::to_string(preview.repetitions);
        break;
      case wire::IntentKind::Block:
        style = IntentKind::kDefend;
        text = "格挡 " + std::to_string(preview.amount);
        break;
      case wire::IntentKind::Status:
        style = IntentKind::kDebuff;
        text = preview.status ? StatusName(*preview.status) : "施加状态";
        if (preview.amount) text += " " + std::to_string(preview.amount);
        break;
      case wire::IntentKind::Special:
        style = IntentKind::kSpecial;
        text = "特殊行动";
        // 旧版 W2 塞入两张灼伤；只使用回放实际记录的效果和数量。
        if (record.room == content::RoomType::Dragon && !preview.status &&
            preview.amount > 0 &&
            (intent.moveId == static_cast<unsigned>(content::DragonMove::W2) ||
             intent.moveId == static_cast<unsigned>(content::DragonMove::W4))) {
          text = "加入手牌灼伤×" + std::to_string(preview.amount);
        }
        break;
    }
    if (first)
      result.kind = style;
    else
      result.text += " / ";
    result.text += text.empty() ? "未知意图" : text;
    first = false;
  }
  if (result.text.empty()) result.text = "意图 #" + IdText(intent.moveId);
  for (const auto id : intent.targets) {
    result.follow_up += result.follow_up.empty() ? "指向 " : "、";
    result.follow_up += EntityName(record, snapshot, id);
  }
  return result;
}

/***************************************************************************
  函数名称：EventText
  功    能：取得事件文本。
  输入参数：record：待处理的记录；snapshot：已发布的战斗状态快照；data：待处理的数据。
  返 回 值：事件文本对应的文本。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
std::string EventText(const ReplayRecord& record,
                      const wire::BattleSnapshot& snapshot,
                      const wire::BattleEventData& data) {
  const auto seat = [&](wire::PlayerId id) { return SeatName(record, id); };
  const auto entity = [&](wire::EntityId id) {
    return EntityName(record, snapshot, id);
  };
  const auto card = [](const wire::CardView& value) {
    return CardName(value.definition, value.upgraded);
  };
  return std::visit(
      [&](const auto& event) -> std::string {
        /***************************************************************************
          类型名称：T
          功    能：为T定义类型别名。
          说    明：对应 std::decay_t<decltype(event)>，用于界面控件中的T。
         ***************************************************************************/
        using T = std::decay_t<decltype(event)>;
        if constexpr (std::is_same_v<T, wire::CardPlayedEvent>)
          return seat(event.player) + " 打出 " + card(event.card);
        else if constexpr (std::is_same_v<T, wire::CardDrawnEvent>)
          return seat(event.player) + (event.player == record.viewer
                                           ? " 抽到 " + card(event.card)
                                           : " 抽牌");
        else if constexpr (std::is_same_v<T, wire::CardMovedEvent>)
          return seat(event.player) +
                 (event.player == record.viewer ? " 移动 " + card(event.card)
                                                : " 移动卡牌") +
                 "（" + ZoneName(event.from) + " → " + ZoneName(event.to) +
                 "）";
        else if constexpr (std::is_same_v<T, wire::PileReshuffledEvent>)
          return seat(event.player) + " 洗牌 " + std::to_string(event.count) +
                 " 张";
        else if constexpr (std::is_same_v<T, wire::DamageAppliedEvent>)
          return (event.source ? entity(*event.source) + " → " : "") +
                 entity(event.target) + " · " + DamageName(event.kind) +
                 "：失去生命 " + std::to_string(event.hpLost) + "，格挡吸收 " +
                 std::to_string(event.blockAbsorbed);
        else if constexpr (std::is_same_v<T, wire::StatusChangedEvent>)
          return entity(event.target) + " · " + StatusName(event.status) +
                 " → " + std::to_string(event.stacks);
        else if constexpr (std::is_same_v<T, wire::EnemyIntentChangedEvent>) {
          if (!event.intent) return entity(event.enemy) + " · 清除意图";
          const auto intent = Intent(record, snapshot, *event.intent);
          return entity(event.enemy) + " · 意图更新：" +
                 (intent.title.empty() ? "" : intent.title + " · ") +
                 intent.text;
        } else if constexpr (std::is_same_v<T, wire::EnemyDiedEvent>)
          return entity(event.enemy) + " 被击败";
        else if constexpr (std::is_same_v<T, wire::ReadyChangedEvent>)
          return seat(event.player) +
                 (event.ready ? " 已准备结束回合" : " 取消准备");
        else if constexpr (std::is_same_v<T, wire::PhaseChangedEvent>)
          return "回合 " + std::to_string(event.round) + " · " +
                 PhaseName(event.phase);
        else if constexpr (std::is_same_v<T, wire::ChoiceRequestedEvent>)
          return "请求选择 · " + DescribeChoice(record, event.choice);
        else if constexpr (std::is_same_v<T, wire::PlayerDiedEvent>)
          return seat(event.player) + " 倒地";
        else if constexpr (std::is_same_v<T, wire::PlayerRevivedEvent>)
          return seat(event.player) + " 复活 · 生命 " +
                 std::to_string(event.hp) + "/" + std::to_string(event.maxHp);
        else if constexpr (std::is_same_v<T, wire::BattleEndedEvent>)
          return std::string("战斗结果：") + OutcomeName(event.outcome);
        else if constexpr (std::is_same_v<T, wire::EnergyGainedEvent>)
          return seat(event.player) + " 获得能量 " +
                 std::to_string(event.amount);
        else if constexpr (std::is_same_v<T, wire::HpHealedEvent>)
          return seat(event.player) + " 恢复生命 " +
                 std::to_string(event.amount);
        else if constexpr (std::is_same_v<T, wire::EnemyPhaseChangedEvent>)
          return entity(event.enemy) + " 进入阶段 " +
                 std::to_string(event.phase) + " · 生命 " +
                 std::to_string(event.hp) + "/" + std::to_string(event.maxHp);
        else if constexpr (std::is_same_v<T, wire::CardChangedEvent>) {
          const bool changed = event.kind == wire::CardChangeKind::Transformed;
          if (event.player != record.viewer)
            return seat(event.player) + (changed ? " 变换卡牌" : " 获得卡牌");
          return seat(event.player) + (changed ? " 变换 " : " 获得 ") +
                 (event.previous ? CardName(event.previous->definition,
                                            event.previous->upgraded) +
                                       " → "
                                 : "") +
                 card(event.card);
        } else if constexpr (std::is_same_v<T, wire::PrivateCardChangeEvent>) {
          std::string label;
          for (const auto& change : event.outcomes) {
            if (change.player != record.viewer) continue;
            if (!label.empty()) label += "、";
            label += CardName(change.result.definition, change.result.upgraded);
          }
          return label.empty() ? "非公开卡牌变化" : "本席卡牌变化：" + label;
        } else if constexpr (std::is_same_v<T, wire::AllyAttackAssistEvent>)
          return seat(event.player) + " 协助 · 减伤 " +
                 std::to_string(event.prevented) + " / 增伤 " +
                 std::to_string(event.bonus);
        else
          return "未知事件";
      },
      data);
}

/***************************************************************************
  函数名称：SnapshotDiff
  功    能：取得快照差异。
  输入参数：record：待处理的记录；before：变化前的数据；after：变化后的数据。
  返 回 值：快照差异对应的文本。
  说    明：处理过程中调用 append、EntityName、SeatName。
 ***************************************************************************/
std::string SnapshotDiff(const ReplayRecord& record,
                         const wire::BattleSnapshot& before,
                         const wire::BattleSnapshot& after) {
  std::string summary;
  const auto append = [&](const std::string& change) {
    if (!summary.empty()) summary += "、";
    summary += change;
  };
  for (const auto& enemy : after.enemies) {
    const auto id = enemy.combatant.id;
    const auto prev =
        std::find_if(before.enemies.begin(), before.enemies.end(),
                     [id](const auto& old) { return old.combatant.id == id; });
    if (prev == before.enemies.end())
      append(EntityName(record, after, id) + " 出现");
    else if (prev->combatant.hp <= 0 && enemy.combatant.hp > 0)
      append(EntityName(record, after, id) + " 恢复为存活");
  }
  for (const auto& player : after.players) {
    const auto prev = std::find_if(
        before.players.begin(), before.players.end(), [&](const auto& old) {
          return old.player == player.player &&
                 old.combatant.id == player.combatant.id;
        });
    if (prev != before.players.end() && prev->combatant.hp <= 0 &&
        player.combatant.hp > 0)
      append(SeatName(record, player.player) + " 恢复为存活");
  }
  return summary.empty() ? summary : "快照变化（不代表事件顺序）：" + summary;
}

/***************************************************************************
  函数名称：StatusKind
  功    能：取得状态类别。
  输入参数：id：状态类型编号。
  返 回 值：状态类型。
  说    明：处理过程中调用 IsPlayerAbilityStatus。
 ***************************************************************************/
StatusType StatusKind(cts::battle::StatusTypeId id) {
  using namespace cts::battle;
  switch (id) {
    case kStrengthStatus:
      return StatusType::kStrength;
    case kDexterityStatus:
      return StatusType::kDexterity;
    case kFocusStatus:
      return StatusType::kFocus;
    case kPoisonStatus:
      return StatusType::kPoison;
    case kWeakStatus:
      return StatusType::kWeak;
    case kVulnerableStatus:
      return StatusType::kVulnerable;
    case kFrailStatus:
      return StatusType::kFrail;
    case kArtifactStatus:
      return StatusType::kArtifact;
    case kTemporaryStrengthStatus:
      return StatusType::kTemporaryStrength;
    case kTemporaryDexterityStatus:
      return StatusType::kTemporaryDexterity;
    case kRendStatus:
      return StatusType::kRend;
    case kFanStatus:
      return StatusType::kFan;
    case kRandomAimStatus:
      return StatusType::kRandomAim;
    case kPlatingStatus:
      return StatusType::kPlating;
    case kPetrifyStatus:
      return StatusType::kPetrify;
    case kIntangibleStatus:
      return StatusType::kIntangible;
    case kCardIntangibleStatus:
      return StatusType::kCardIntangible;
    case kReplayStrikeStatus:
      return StatusType::kReplay;
    case kRitualStatus:
      return StatusType::kRitual;
    case kSleepingStatus:
      return StatusType::kSleeping;
    case kDormantStatus:
      return StatusType::kDormant;
    case kMetallicizeStatus:
      return StatusType::kMetallicize;
    case kBarricadeStatus:
      return StatusType::kBarricade;
    case kRegenerationStatus:
      return StatusType::kRegeneration;
    case kShatterStatus:
      return StatusType::kShatter;
    case kCrownStatus:
      return StatusType::kCrown;
    case kRageStatus:
      return StatusType::kRage;
    case kStaggeredStatus:
      return StatusType::kStaggered;
    case kFeigningViewStatus:
      return StatusType::kFeigning;
    case kEscapedViewStatus:
      return StatusType::kEscaped;
    case kMinionViewStatus:
      return StatusType::kMinion;
    case kHearingStatus:
      return StatusType::kHearing;
    case kUndyingViewStatus:
      return StatusType::kUndying;
    case kAttackDexterityViewStatus:
      return StatusType::kAttackDexterity;
    default:
      return IsPlayerAbilityStatus(id) ? StatusType::kPlayerAbility
                                       : StatusType::kEnemyAbility;
  }
}

/***************************************************************************
  函数名称：RecordedStatus
  功    能：已记录状态。
  输入参数：view：待补充的公开视图；id：状态类型编号。
  返 回 值：已记录状态。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
int RecordedStatus(const wire::CombatantView& view,
                   cts::battle::StatusTypeId id) {
  const auto found = std::find_if(
      view.statuses.begin(), view.statuses.end(), [id](const auto& status) {
        return static_cast<cts::battle::StatusTypeId>(status.type) == id;
      });
  return found == view.statuses.end() ? 0 : found->stacks;
}

/***************************************************************************
  函数名称：IsBadgeStatus
  功    能：判断是否徽章状态。
  输入参数：status：状态效果。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 IsSleepStatPreviewStatus。
 ***************************************************************************/
bool IsBadgeStatus(const wire::StatusView& status) {
  using namespace cts::battle;
  const auto id = static_cast<StatusTypeId>(status.type);
  return status.stacks != 0 && id != kPoisonDamagePreviewViewStatus &&
         id != kDragonTransitionGuardViewStatus &&
         !IsSleepStatPreviewStatus(id);
}

constexpr std::size_t kStatusesPerPage = 3;
/***************************************************************************
  函数名称：Combatant
  功    能：参战实体。
  输入参数：node：当前章节的房间编号；view：待补充的公开视图；hp_y：生命值y；width：宽度；
            status_y：状态y；status_width：状态宽度；status_page：状态页面。
  返 回 值：无。
  说    明：处理过程中调用 HealthBar::Create、bar->SetValue、bar->SetBlock。
 ***************************************************************************/
void Combatant(Node* node, const wire::CombatantView& view, float hp_y,
               float width, float status_y, float status_width,
               std::size_t status_page) {
  using namespace cts::battle;
  auto* bar = HealthBar::Create(width, true);
  bar->SetValue(view.hp, view.maxHp, false);
  bar->SetBlock(view.block);
  bar->SetPoisonPreview(RecordedStatus(view, kPoisonDamagePreviewViewStatus));
  bar->setPosition(-width * 0.5f, hp_y);
  node->addChild(bar, 1);

  std::vector<StatusStack> statuses;
  const bool asleep = RecordedStatus(view, kSleepingStatus) > 0 ||
                      RecordedStatus(view, kDormantStatus) > 0;
  std::size_t skipped = 0;
  for (const auto& status : view.statuses) {
    if (!IsBadgeStatus(status)) continue;
    if (skipped++ < status_page * kStatusesPerPage) continue;
    const auto id = static_cast<StatusTypeId>(status.type);
    statuses.push_back({StatusKind(id), status.stacks,
                        static_cast<std::uint32_t>(id),
                        asleep && SuppressedBySleep(id, status.stacks),
                        status.remainingTurns});
    if (statuses.size() == kStatusesPerPage) break;
  }
  if (statuses.empty()) return;
  auto* row = StatusRow::Create();
  row->SetMaxWidth(status_width);
  row->SetStatuses(statuses);
  row->setPosition(-width * 0.5f, status_y);
  node->addChild(row, 3);
}

/***************************************************************************
  函数名称：HeroCharacter
  功    能：取得角色角色。
  输入参数：id：待定位的32 位无符号整数。
  返 回 值：角色编号。
  说    明：用于界面控件中的展示回放帧及对应的战斗画面。
 ***************************************************************************/
CharacterId HeroCharacter(std::uint32_t id) {
  const auto character = static_cast<cts::battle::CharacterDefinitionId>(id);
  if (character == content::kSilentCharacter) return CharacterId::kSilent;
  if (character == content::kRoninCharacter) return CharacterId::kRonin;
  return CharacterId::kIronclad;
}

/***************************************************************************
  函数名称：IsBoss
  功    能：判断是否首领。
  输入参数：record：待处理的记录；enemy：当前敌人。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 ResolveEnemyDisplayInfo。
 ***************************************************************************/
bool IsBoss(const ReplayRecord& record, const wire::EnemyView& enemy) {
  const auto info = std::find_if(
      record.enemies.begin(), record.enemies.end(),
      [&](const auto& value) { return value.entity == enemy.combatant.id; });
  if (info != record.enemies.end()) {
    const auto display = ResolveEnemyDisplayInfo(
        static_cast<cts::battle::EnemyDefinitionId>(info->definition));
    if (!display.name.empty()) return display.is_boss;
    return info == record.enemies.begin() &&
           (record.room == content::RoomType::Boss ||
            record.room == content::RoomType::Dragon);
  }
  return false;
}

/***************************************************************************
  函数名称：CardFace
  功    能：取得牌牌面。
  输入参数：card：卡牌控件。
  返 回 值：卡面数据。
  说    明：处理过程中调用 content::FindCardInfo、ToCardViewData、ToCardData。
 ***************************************************************************/
CardViewData CardFace(const wire::CardView& card) {
  CardViewData data;
  const auto id = static_cast<cts::battle::CardDefinitionId>(card.definition);
  if (const auto* info = content::FindCardInfo(id))
    data = ToCardViewData(ToCardData(*info, card.upgraded));
  else {
    data.name = CardName(card.definition, false);
    data.description = "当前内容目录无此卡面。";
  }
  data.definition_id = static_cast<std::uint32_t>(card.definition);
  data.upgraded = card.upgraded;
  data.cost = card.energyCost;
  data.infection = card.infection;
  data.inky = card.inky;
  data.added_ethereal = (card.addedKeywords & 1) != 0;
  data.added_exhaust = (card.addedKeywords & 2) != 0;
  data.added_retain = (card.addedKeywords & 4) != 0;
  data.added_sly = (card.addedKeywords & 8) != 0;
  data.replay = card.replay;
  // 回放中 playable 只控制卡牌外观，不绑定出牌操作。
  return data;
}

/***************************************************************************
  函数名称：MarkNextCard
  功    能：标记下一项牌。
  输入参数：card：卡牌控件。
  返 回 值：无。
  说    明：处理过程中调用 DrawNode::create、theme::ToColor4F、theme::StrokeRoundRect。
 ***************************************************************************/
void MarkNextCard(CardView* card) {
  auto* marker = DrawNode::create();
  const auto gold = theme::ToColor4F(theme::kGold);
  theme::StrokeRoundRect(
      marker,
      Rect(-kCardWidth * 0.5f, -kCardHeight * 0.5f, kCardWidth, kCardHeight),
      10.0f, gold, 3.0f);
  // 在侧栏下方和手牌露出的一侧保持标记可见。
  const Rect badge(-61.0f, -98.0f, 68.0f, 24.0f);
  theme::FillRoundRect(marker, badge, 6.0f,
                       theme::ToColor4F(Color3B(32, 27, 22)));
  theme::StrokeRoundRect(marker, badge, 6.0f, gold, 1.5f);
  card->addChild(marker, 5);
  Text(marker, "下一步", -27.0f, -86.0f, 64.0f, 17.0f, theme::kGold, true);
}

/***************************************************************************
  函数名称：DrawPile
  功    能：抽牌牌堆。
  输入参数：node：当前章节的房间编号；name：标识对象的名称；count：本次处理的数量；x：横坐标。
  返 回 值：无。
  说    明：处理过程中调用 DrawNode::create、art->drawSolidRect、Vec2。
 ***************************************************************************/
void DrawPile(Node* node, const std::string& name, std::uint32_t count,
              float x) {
  auto* art = DrawNode::create();
  art->drawSolidRect(Vec2(x - 24.0f, 131.0f), Vec2(x + 24.0f, 183.0f),
                     theme::ToColor4F(Color3B(46, 52, 68)));
  art->drawRect(Vec2(x - 24.0f, 131.0f), Vec2(x + 24.0f, 183.0f),
                theme::ToColor4F(Color3B(90, 98, 122)));
  node->addChild(art);
  Text(node, std::to_string(count), x, 157.0f, 44.0f, 17.0f, theme::kGold,
       true);
  Text(node, name, x, 117.0f, 77.0f, 13.0f, theme::kTextDim, true);
}

}  // namespace

/***************************************************************************
  函数名称：ReplayPlayer::ReplayPlayer
  功    能：初始化 ReplayPlayer 对象，接收记录。
  输入参数：record：待处理的记录。
  返 回 值：无。
  说    明：由 ReplayPlayer 提供，使用当前实例的状态。
 ***************************************************************************/
ReplayPlayer::ReplayPlayer(ReplayRecord record)
    : controller_(std::move(record)) {}

/***************************************************************************
  函数名称：ReplayPlayer::Open
  功    能：打开回放玩家。
  输入参数：parent：容纳控件的父节点；record：待处理的记录；on_close：关闭时调用的回调。
  返 回 值：回放玩家指针，未找到时返回 nullptr。
  说    明：处理过程中调用 player->Init、player->autorelease、parent->addChild。
 ***************************************************************************/
ReplayPlayer* ReplayPlayer::Open(Node* parent, ReplayRecord record,
                                 std::function<void()> on_close) {
  if (record.steps.empty()) return nullptr;
  auto* player = new (std::nothrow) ReplayPlayer(std::move(record));
  if (player && player->Init(std::move(on_close))) {
    player->autorelease();
    parent->addChild(player, 50);
    return player;
  }
  CC_SAFE_DELETE(player);
  return nullptr;
}

/***************************************************************************
  函数名称：ReplayPlayer::Init
  功    能：初始化回放玩家的界面节点和交互状态。
  输入参数：on_close：关闭时调用的回调。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、theme::AddBackground、Node::create。
 ***************************************************************************/
bool ReplayPlayer::Init(std::function<void()> on_close) {
  if (!Node::init()) return false;
  on_close_ = std::move(on_close);
  theme::AddBackground(this);
  auto* veil = Node::create();
  addChild(veil, -1);

  auto* touch = EventListenerTouchOneByOne::create();
  touch->setSwallowTouches(true);
  touch->onTouchBegan = [this](Touch* hit, Event*) {
    if (closed_) return false;
    const auto point = convertToNodeSpace(hit->getLocation());
    if (!timeline_touch_ && Rect(kTimelineX - 22.0f, kTimelineY - 16.0f,
                                 kTimelineWidth + 44.0f, 32.0f)
                                .containsPoint(point)) {
      timeline_touch_ = hit->getID();
      SetTimelinePosition(hit->getLocation());
    }
    return true;
  };
  touch->onTouchMoved = [this](Touch* hit, Event*) {
    if (timeline_touch_ && *timeline_touch_ == hit->getID())
      SetTimelinePosition(hit->getLocation());
  };
  touch->onTouchEnded = touch->onTouchCancelled = [this](Touch* hit, Event*) {
    if (timeline_touch_ && *timeline_touch_ == hit->getID())
      timeline_touch_.reset();
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(touch, veil);

  auto* mouse = EventListenerMouse::create();
  // 遮罩上方的回放控件仍接收悬停和滚动，底层场景不接收。
  mouse->onMouseScroll = mouse->onMouseDown =
      mouse->onMouseUp = [](Event* event) { event->stopPropagation(); };
  mouse->onMouseMove = [this](Event* event) {
    if (!closed_)
      HoverHand(static_cast<EventMouse*>(event)->getLocationInView());
    event->stopPropagation();
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(mouse, veil);

  auto* keyboard = EventListenerKeyboard::create();
  keyboard->onKeyPressed = [this](EventKeyboard::KeyCode key, Event* event) {
    event->stopPropagation();
    if (closed_) return;
    /***************************************************************************
      类型名称：Key
      功    能：为键定义类型别名。
      说    明：对应 EventKeyboard::KeyCode，用于界面控件中的键。
     ***************************************************************************/
    using Key = EventKeyboard::KeyCode;
    switch (key) {
      case Key::KEY_ESCAPE:
        esc_held_ = true;
        break;
      case Key::KEY_TAB:
        ToggleSidePanel(SidePanel::Events);
        break;
      case Key::KEY_SPACE:
        Navigate([this]() { controller_.Toggle(); });
        break;
      case Key::KEY_LEFT_ARROW:
        Navigate([this]() { controller_.Step(-1); });
        break;
      case Key::KEY_RIGHT_ARROW:
        Navigate([this]() { controller_.Step(1); });
        break;
      default:
        break;
    }
  };
  keyboard->onKeyReleased = [this](EventKeyboard::KeyCode key, Event* event) {
    event->stopPropagation();
    if (!closed_ && esc_held_ && key == EventKeyboard::KeyCode::KEY_ESCAPE)
      Close();
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);

  body_ = Node::create();
  addChild(body_);
  BuildTransport();
  Render();
  scheduleUpdate();
  return true;
}

/***************************************************************************
  函数名称：ReplayPlayer::Close
  功    能：关闭回放玩家。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 controller_.Pause、unscheduleUpdate、setVisible。
 ***************************************************************************/
void ReplayPlayer::Close() {
  if (closed_) return;
  closed_ = true;
  controller_.Pause();
  unscheduleUpdate();
  setVisible(false);
  // 输入分发结束前保留按钮和监听器的闭包。
  runAction(
      Sequence::create(DelayTime::create(0.0f), RemoveSelf::create(), nullptr));
  auto callback = std::move(on_close_);
  if (callback) callback();
}

/***************************************************************************
  函数名称：ReplayPlayer::RequestRender
  功    能：请求绘制。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 isScheduled、scheduleOnce。
 ***************************************************************************/
void ReplayPlayer::RequestRender() {
  if (closed_ || isScheduled("replay_render")) return;
  scheduleOnce(
      [this](float) {
        if (!closed_) Render();
      },
      0.0f, "replay_render");
}

/***************************************************************************
  函数名称：ReplayPlayer::Navigate
  功    能：导航至回放玩家。
  输入参数：change：本次变化。
  返 回 值：无。
  说    明：处理过程中调用 controller_.index、change、RequestRender。
 ***************************************************************************/
void ReplayPlayer::Navigate(const std::function<void()>& change) {
  if (closed_) return;
  const auto old = controller_.index();
  change();
  if (old != controller_.index()) event_page_ = 0;
  RequestRender();
}

/***************************************************************************
  函数名称：ReplayPlayer::SetTimelinePosition
  功    能：设置时间线位置。
  输入参数：world：世界坐标。
  返 回 值：无。
  说    明：处理过程中调用 convertToNodeSpace、controller_.index、controller_.playing。
 ***************************************************************************/
void ReplayPlayer::SetTimelinePosition(const Vec2& world) {
  const auto fraction = std::clamp(
      (convertToNodeSpace(world).x - kTimelineX) / kTimelineWidth, 0.0f, 1.0f);
  const auto index = static_cast<std::size_t>(
      std::llround(static_cast<double>(fraction) * (controller_.count() - 1)));
  if (index != controller_.index() || controller_.playing())
    Navigate([this, index]() { controller_.Seek(index); });
}

/***************************************************************************
  函数名称：ReplayPlayer::update
  功    能：按帧更新回放玩家。
  输入参数：delta：变化量。
  返 回 值：无。
  说    明：处理过程中调用 controller_.Tick、RequestRender。
 ***************************************************************************/
void ReplayPlayer::update(float delta) {
  if (!closed_ && controller_.Tick(delta)) {
    event_page_ = 0;
    RequestRender();
  }
}

/***************************************************************************
  函数名称：ReplayPlayer::ToggleSidePanel
  功    能：切换侧面板。
  输入参数：panel：容纳控件的面板。
  返 回 值：无。
  说    明：处理过程中调用 RequestRender。
 ***************************************************************************/
void ReplayPlayer::ToggleSidePanel(SidePanel panel) {
  side_panel_ = side_panel_ == panel ? SidePanel::None : panel;
  RequestRender();
}

/***************************************************************************
  函数名称：ReplayPlayer::HoverHand
  功    能：悬停手牌。
  输入参数：world：世界坐标。
  返 回 值：无。
  说    明：处理过程中调用 convertToNodeSpace、kSidePanelRect.containsPoint、battle_art::HandPose。
 ***************************************************************************/
void ReplayPlayer::HoverHand(const Vec2& world) {
  const auto point = convertToNodeSpace(world);
  std::optional<std::size_t> next;
  if (side_panel_ == SidePanel::None || !kSidePanelRect.containsPoint(point)) {
    for (auto i = hand_.size(); i > 0; --i) {
      const auto pose = battle_art::HandPose(i - 1, hand_.size(), kReplayHandY);
      const float w = kCardWidth * kReplayCardScale;
      const float h = kCardHeight * kReplayCardScale;
      if (Rect(pose.position.x - w * 0.5f, pose.position.y - h * 0.5f, w, h)
              .containsPoint(point)) {
        next = i - 1;
        break;
      }
    }
  }
  if (next == hovered_card_) return;
  if (hovered_card_) {
    const auto i = *hovered_card_;
    const auto pose = battle_art::HandPose(i, hand_.size(), kReplayHandY);
    hand_[i]->setPosition(pose.position);
    hand_[i]->setRotation(pose.rotation);
    hand_[i]->setScale(kReplayCardScale);
    hand_[i]->setLocalZOrder(static_cast<int>(i));
  }
  hovered_card_ = next;
  if (next) {
    auto* card = hand_[*next];
    card->setPositionY(card->getPositionY() + 35.0f);
    card->setRotation(0.0f);
    card->setScale(1.04f);
    card->setLocalZOrder(100);
  }
}

/***************************************************************************
  函数名称：ReplayPlayer::Render
  功    能：渲染回放玩家。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 controller_.step、body_->removeAllChildren、controller_.next_action。
 ***************************************************************************/
void ReplayPlayer::Render() {
  const auto* step = controller_.step();
  if (!step) return;
  hand_.clear();
  hovered_card_.reset();
  body_->removeAllChildren();
  const auto next = controller_.next_action();
  RenderBattle(*step, next ? &*next : nullptr);
  RenderSidePanel(*step, next ? &*next : nullptr);
  RefreshTransport();
}

/***************************************************************************
  函数名称：ReplayPlayer::RenderBattle
  功    能：绘制战斗。
  输入参数：step：当前步骤；next：下一条命令的预期序号。
  返 回 值：无。
  说    明：处理过程中调用 controller_.record、controller_.hand_owner、DrawNode::create。
 ***************************************************************************/
void ReplayPlayer::RenderBattle(const cts::records::ReplayStep& step,
                                const ReplayController::NextAction* next) {
  using namespace cts::battle;
  const auto& record = controller_.record();
  const auto& snapshot = step.frame.snapshot;
  const auto* owner = controller_.hand_owner();
  const auto refresh = [this]() { RequestRender(); };

  auto* top = DrawNode::create();
  top->drawSolidRect(Vec2(0, 660), Vec2(kDesignWidth, kDesignHeight),
                     theme::ToColor4F(Color3B(16, 18, 26), 0.92f));
  top->drawSolidRect(Vec2(0, 624), Vec2(kDesignWidth, 660),
                     theme::ToColor4F(Color3B(20, 22, 32), 0.92f));
  top->drawSegment(Vec2(0, 660), Vec2(kDesignWidth, 660), 1.0f,
                   theme::kPanelBorder);
  top->drawSegment(Vec2(0, 624), Vec2(kDesignWidth, 624), 1.0f,
                   theme::kPanelBorder);
  body_->addChild(top);
  Text(body_, "战斗回放 · 只读", 36.0f, 690.0f, 250.0f, 24.0f, theme::kGold);
  Text(body_,
       "阶段 " + std::to_string(record.stage) + " / 第 " +
           std::to_string(record.floor) + " 层 · " + RoomName(record.room),
       300.0f, 690.0f, 270.0f, 18.0f);
  std::string current = "回合 " + std::to_string(snapshot.stamp.round) + " · " +
                        PhaseName(snapshot.phase);
  if (snapshot.outcome)
    current += std::string(" · 结果：") + OutcomeName(*snapshot.outcome);
  else if (record.abandoned && controller_.at_end())
    current += " · 主动放弃";
  Text(body_, current, 590.0f, 690.0f, 266.0f, 18.0f, theme::kGold);
  const bool show_events = side_panel_ == SidePanel::Events;
  Button(
      body_,
      show_events ? "隐藏事件 (Tab)"
                  : "事件 (Tab) · " + std::to_string(step.frame.events.size()),
      947.0f, 690.0f, 158.0f, [this]() { ToggleSidePanel(SidePanel::Events); },
      true, show_events);
  Button(body_, "返回战斗详情 (Esc)", 1147.0f, 690.0f, 192.0f,
         [this]() { Close(); });
  Text(body_,
       "固定视角：" + SeatName(record, record.viewer) +
           " · 仅本席可见手牌与药水",
       36.0f, 642.0f, 460.0f, 15.0f, theme::kTextDim);
  const auto version = [](const std::string& value) {
    return value.empty() ? std::string("未知") : value;
  };
  Text(body_,
       "游戏 " + version(record.gameVersion) + " / 内容 " +
           version(record.contentVersion),
       1020.0f, 642.0f, 232.0f, 14.0f, theme::kTextDim);
  if (snapshot.pendingChoice)
    Text(body_, "待选择：" + DescribeChoice(record, *snapshot.pendingChoice),
         690.0f, 642.0f, 308.0f, 14.0f, theme::kGold);

  const auto visible = [](const wire::EnemyView& enemy) {
    return RecordedStatus(enemy.combatant, kEscapedViewStatus) <= 0 &&
           (enemy.combatant.hp > 0 ||
            RecordedStatus(enemy.combatant, kFeigningViewStatus) > 0);
  };
  if (snapshot.enemies.size() > kEnemiesPerPage)
    Text(body_, "敌方站位", 662.0f, 642.0f, 70.0f, 14.0f, theme::kTextDim,
         true);
  Pager(body_, enemy_page_, snapshot.enemies.size(), kEnemiesPerPage, 568.0f,
        642.0f, refresh);
  const auto first_enemy = enemy_page_ * kEnemiesPerPage;
  const auto count =
      std::min(kEnemiesPerPage, snapshot.enemies.size() - first_enemy);
  const bool first_is_boss =
      first_enemy == 0 && count > 0 && IsBoss(record, snapshot.enemies.front());

  std::size_t status_count = 0;
  const auto count_statuses = [&](const wire::CombatantView& combatant) {
    status_count =
        std::max(status_count, static_cast<std::size_t>(std::count_if(
                                   combatant.statuses.begin(),
                                   combatant.statuses.end(), IsBadgeStatus)));
  };
  for (const auto& player : snapshot.players) count_statuses(player.combatant);
  for (std::size_t i = 0; i < count; ++i)
    if (visible(snapshot.enemies[first_enemy + i]))
      count_statuses(snapshot.enemies[first_enemy + i].combatant);
  if (status_count > kStatusesPerPage)
    Text(body_, "状态分页", 36.0f, 540.0f, 91.0f, 14.0f, theme::kTextDim);
  Pager(body_, status_page_, status_count, kStatusesPerPage, 169.0f, 540.0f,
        refresh);

  auto* field = Node::create();
  body_->addChild(field, 10);
  const bool coop = record.seats.size() > 1;
  for (const auto& player : snapshot.players) {
    const bool ally = player.player != record.viewer;
    const bool down = player.combatant.hp <= 0;
    const auto seat = std::find_if(
        record.seats.begin(), record.seats.end(),
        [&](const auto& value) { return value.player == player.player; });
    const auto seat_index =
        static_cast<std::size_t>(seat - record.seats.begin());
    auto* root = Node::create();
    root->setPosition(ally   ? battle_art::kAllyX
                      : coop ? battle_art::kOnlineSelfX
                             : battle_art::kPlayerX,
                      battle_art::kPlayerY);
    field->addChild(root);
    auto* art = DrawNode::create();
    auto color = battle_art::HeroColor(
        HeroCharacter(seat == record.seats.end() ? 0 : seat->character));
    if (down) color = theme::LerpColor(color, Color3B(44, 45, 56), 0.64f);
    battle_art::DrawHero(art, color, ally);
    root->addChild(art);
    Text(root, (ally ? "队友 · " : "本席 · ") + SeatName(record, player.player),
         0.0f, ally ? 70.0f : 92.0f, ally ? 194.0f : 220.0f,
         ally ? 16.0f : 18.0f, ally ? theme::kText : theme::kGold, true);
    std::string state = down ? "倒地" : player.ready ? "已准备" : "";
    if (ally) {
      if (!state.empty()) state += " · ";
      state += "能量 " + std::to_string(player.energy) + " · 手牌 " +
               (seat_index < step.handCounts.size()
                    ? std::to_string(step.handCounts[seat_index])
                    : "—");
    }
    if (!state.empty())
      Text(root, state, 0.0f, -70.0f, 190.0f, 14.0f, theme::kTextDim, true);
    Combatant(root, player.combatant, -102.0f, ally ? 160.0f : 220.0f, -136.0f,
              ally   ? 160.0f
              : coop ? 220.0f
                     : 430.0f,
              status_page_);
  }
  if (snapshot.players.empty())
    Text(field, "此帧没有席位快照", battle_art::kPlayerX, 402.0f, 340.0f, 16.0f,
         theme::kTextDim, true);

  bool any_visible = false;
  for (std::size_t i = 0; i < count; ++i) {
    const auto& enemy = snapshot.enemies[first_enemy + i];
    if (!visible(enemy)) continue;  // 和实时战斗一样保留空位。
    any_visible = true;
    const auto& unit = enemy.combatant;
    const bool boss = IsBoss(record, enemy);
    const bool feigning = RecordedStatus(unit, kFeigningViewStatus) > 0;
    const bool guarded =
        RecordedStatus(unit, kDragonTransitionGuardViewStatus) > 0;
    const float radius = battle_art::EnemyRadius(boss);
    const float spacing = battle_art::EnemySlotSpacing(count);
    auto* root = Node::create();
    root->setPosition(battle_art::EnemyCenter(i, count, first_is_boss));
    if (count > 3) root->setScale(std::min(1.0f, (spacing - 4.0f) / 222.0f));
    field->addChild(root);
    auto* art = DrawNode::create();
    auto name = EntityName(record, snapshot, unit.id);
    battle_art::DrawEnemy(art, boss, first_enemy + i, name);
    if (feigning) art->setOpacity(125);
    root->addChild(art);
    if (feigning)
      name += " · 假死";
    else if (enemy.phase > 1)
      name += " · 阶段 " + std::to_string(enemy.phase);
    if (guarded) name += " · 换阶段保护";
    Text(root, name, 0.0f, radius + 18.0f, 212.0f, 17.0f,
         guarded ? theme::kGold : theme::kText, true);
    Combatant(root, unit, -radius - 30.0f, boss ? 210.0f : 160.0f,
              -radius - 56.0f, boss ? 250.0f : 196.0f, status_page_);
    if (unit.hp > 0 && enemy.intent) {
      auto* badge = IntentBadge::Create();
      badge->SetIntent(Intent(record, snapshot, *enemy.intent));
      badge->setPosition(0.0f, radius + 34.0f);
      root->addChild(badge, 4);
    }
  }
  if (!any_visible)
    Text(field, "此帧此处没有在场敌人", battle_art::kEnemyFieldCenterX,
         battle_art::kEnemyCenterY, 400.0f, 18.0f, theme::kTextDim, true);

  if (owner)
    hand_page_ =
        std::min(hand_page_, PageCount(owner->hand.size(), kCardsPerPage) - 1);
  const bool next_own_potion = next &&
                               next->action.kind == ReplayActionKind::Potion &&
                               next->action.player == record.viewer;
  if (next) {
    const auto& action = next->action;
    auto label = "下一步 · " + SeatName(record, action.player);
    if (action.kind == ReplayActionKind::Card) {
      label += " · 打出 " + CardName(action.definition, action.upgraded);
      if (next->hand_index) {
        const auto page = *next->hand_index / kCardsPerPage;
        if (page != hand_page_)
          label += " · 手牌第 " + std::to_string(page + 1) + " 页";
      }
    } else {
      label += " · 使用药水";
      if (action.potion != wire::PotionDefinitionId{})
        label += " " + PotionName(action.potion);
      else if (!next->legacy_potion_name.empty())
        label += " " + std::string(next->legacy_potion_name);
      if (action.slot)
        label += " · 第 " + std::to_string(*action.slot + 1) + " 槽";
      else if (next_own_potion)
        label += " · 槽位未记录";
    }
    const Rect banner(340.0f, 575.0f, 375.0f, 34.0f);
    auto* highlight = DrawNode::create();
    theme::DrawPanel(highlight, banner, 8.0f,
                     theme::ToColor4F(Color3B(43, 33, 23)),
                     theme::ToColor4F(theme::kGold, 0.85f));
    body_->addChild(highlight);
    Text(body_, label, banner.getMinX() + 12.0f, 592.0f,
         banner.size.width - 24.0f, 16.0f, theme::kGold);
  }

  if (!owner) {
    Text(body_, "此帧没有记录本席手牌", battle_art::kHandCenterX, 191.0f,
         450.0f, 17.0f, theme::kTextDim, true);
    return;
  }

  auto* energy = DrawNode::create();
  battle_art::DrawEnergyOrb(energy);
  energy->setPosition(105.0f, 157.0f);
  body_->addChild(energy);
  // 回放只记录当前能量，省略上限。
  Text(body_, std::to_string(owner->energy), 105.0f, 161.0f, 64.0f, 23.0f,
       owner->energy > 0 ? theme::kGold : Color3B(200, 96, 90), true);
  Text(body_, "能量", 105.0f, 139.0f, 60.0f, 12.0f, theme::kTextDim, true);
  DrawPile(body_, "抽牌堆", owner->piles.draw, 190.0f);
  DrawPile(body_, "消耗堆", owner->piles.exhaust, 1142.0f);
  DrawPile(body_, "弃牌堆", owner->piles.discard, 1226.0f);

  const auto held =
      std::count_if(owner->potions.begin(), owner->potions.end(),
                    [](auto id) { return id != wire::PotionDefinitionId{}; });
  auto potion_button = "药水 " + std::to_string(held) + "/" +
                       std::to_string(owner->potionCapacity);
  if (next_own_potion) potion_button += " · 下一步";
  Button(
      body_, potion_button, 90.0f, 592.0f, 130.0f,
      [this]() { ToggleSidePanel(SidePanel::Potions); }, true,
      next_own_potion || side_panel_ == SidePanel::Potions, 42.0f);
  std::string names;
  for (const auto id : owner->potions) {
    if (id == wire::PotionDefinitionId{}) continue;
    if (!names.empty()) names += " · ";
    names += PotionName(id);
  }
  Text(body_, names.empty() ? "无药水" : names, 169.0f, 592.0f,
       next ? 153.0f : 344.0f, 14.0f, theme::kTextDim);

  Pager(body_, hand_page_, owner->hand.size(), kCardsPerPage, 1142.0f, 209.0f,
        refresh);
  const auto first_card = hand_page_ * kCardsPerPage;
  const auto cards = std::min(kCardsPerPage, owner->hand.size() - first_card);
  auto* fan = Node::create();
  body_->addChild(fan, 12);
  for (std::size_t i = 0; i < cards; ++i) {
    const auto& recorded = owner->hand[first_card + i];
    auto data = CardFace(recorded);
    data.playable = data.playable && owner->energy >= recorded.energyCost &&
                    !owner->ready && owner->combatant.hp > 0 &&
                    !snapshot.pendingChoice &&
                    snapshot.phase == wire::BattlePhase::PlayerAction;
    if (auto* card = CardView::Create(data)) {
      if (next && next->hand_index == first_card + i) MarkNextCard(card);
      hand_.push_back(card);
    }
  }
  for (std::size_t i = 0; i < hand_.size(); ++i) {
    const auto pose = battle_art::HandPose(i, hand_.size(), kReplayHandY);
    auto* card = hand_[i];
    card->SetBasePosition(pose.position, pose.rotation, false);
    card->setScale(kReplayCardScale);
    fan->addChild(card, static_cast<int>(i));
  }
  if (cards == 0)
    Text(body_, "此帧手牌为空", battle_art::kHandCenterX, 191.0f, 450.0f, 16.0f,
         theme::kTextDim, true);
}

/***************************************************************************
  函数名称：ReplayPlayer::RenderSidePanel
  功    能：绘制侧面板。
  输入参数：step：当前步骤；next：下一条命令的预期序号。
  返 回 值：无。
  说    明：处理过程中调用 Node::create、body_->addChild、Panel。
 ***************************************************************************/
void ReplayPlayer::RenderSidePanel(const cts::records::ReplayStep& step,
                                   const ReplayController::NextAction* next) {
  if (side_panel_ == SidePanel::None) return;
  auto* sidebar = Node::create();
  body_->addChild(sidebar, 20);
  Panel(sidebar, kSidePanelRect, theme::ToColor4F(Color3B(22, 26, 39), 0.97f));
  const auto block_covered_hud = [this](Event* event) {
    const auto point = convertToNodeSpace(
        static_cast<EventMouse*>(event)->getLocationInView());
    if (kSidePanelRect.containsPoint(point)) {
      HoverHand(static_cast<EventMouse*>(event)->getLocationInView());
      event->stopPropagation();
    }
  };
  auto* mouse = EventListenerMouse::create();
  mouse->onMouseMove = mouse->onMouseScroll = block_covered_hud;
  sidebar->getEventDispatcher()->addEventListenerWithSceneGraphPriority(
      mouse, sidebar);
  const auto left = kSidePanelRect.getMinX() + 17.0f;
  const auto width = kSidePanelRect.size.width - 34.0f;
  const bool events_panel = side_panel_ == SidePanel::Events;
  Text(sidebar, events_panel ? "当前帧事件" : "本席药水栏 · 只读", left, 592.0f,
       width - 82.0f, 19.0f, theme::kGold);
  Button(
      sidebar, "收起", kSidePanelRect.getMaxX() - 45.0f, 592.0f, 67.0f,
      [this]() {
        side_panel_ = SidePanel::None;
        RequestRender();
      },
      true, false, 28.0f);

  if (!events_panel) {
    const auto* owner = controller_.hand_owner();
    if (!owner) return;
    if (owner->potionCapacity == 0)
      Text(sidebar, "此帧没有药水槽", left, 548.0f, width, 15.0f,
           theme::kTextDim);
    for (std::size_t i = 0; i < owner->potionCapacity; ++i) {
      const auto id = i < owner->potions.size() ? owner->potions[i]
                                                : wire::PotionDefinitionId{};
      const auto* info =
          content::FindPotionInfo(static_cast<content::PotionId>(id));
      const float y = 551.0f - i * 49.0f;
      const bool filled = id != wire::PotionDefinitionId{};
      const bool marked =
          next && next->action.kind == ReplayActionKind::Potion &&
          next->action.player == owner->player && next->action.slot == i;
      if (marked) {
        auto* marker = DrawNode::create();
        theme::DrawPanel(marker,
                         Rect(left - 8.0f, y - 29.0f, width + 16.0f, 45.0f),
                         7.0f, theme::ToColor4F(Color3B(43, 33, 23)),
                         theme::ToColor4F(theme::kGold));
        sidebar->addChild(marker);
      }
      auto label =
          std::to_string(i + 1) + " · " + (filled ? PotionName(id) : "空槽");
      if (marked) label += " · 下一步";
      Text(sidebar, label, left, y, width, 16.0f,
           filled ? theme::kGold : theme::kTextDim);
      if (info)
        Text(sidebar, std::string(info->effect), left + 24.0f, y - 19.0f,
             width - 24.0f, 13.0f, theme::kTextDim);
    }
    return;
  }

  const auto& record = controller_.record();
  const auto& snapshot = step.frame.snapshot;
  const auto& events = step.frame.events;
  Text(sidebar,
       "快照版本 " + std::to_string(snapshot.stamp.version) + " · 最后事件 #" +
           std::to_string(snapshot.lastEvent) + " · " +
           std::to_string(events.size()) + " 条",
       left, 566.0f, width, 14.0f, theme::kTextDim);
  Text(sidebar, step.action.empty() ? "无记录操作" : "操作：" + step.action,
       left, 542.0f, width, 16.0f,
       step.action.empty() ? theme::kTextDim : theme::kGold);
  if (controller_.index() > 0) {
    const auto& before = record.steps[controller_.index() - 1].frame.snapshot;
    const auto diff = SnapshotDiff(record, before, snapshot);
    if (!diff.empty())
      Text(sidebar, diff, left, 518.0f, width, 13.0f, theme::kTextDim);
  }
  Pager(sidebar, event_page_, events.size(), kEventsPerPage,
        kLogX + kLogWidth * 0.5f, 244.0f, [this]() { RequestRender(); });
  const auto first = event_page_ * kEventsPerPage;
  for (std::size_t i = first;
       i < std::min(events.size(), first + kEventsPerPage); ++i) {
    const auto& event = events[i];
    const auto y = 494.0f - (i - first) * 27.0f;
    Text(sidebar, "#" + std::to_string(event.sequence), left, y, 63.0f, 13.0f,
         theme::kTextDim);
    Text(sidebar, EventText(record, snapshot, event.data), left + 69.0f, y,
         width - 69.0f, 15.0f);
  }
  if (events.empty())
    Text(sidebar, "此记录帧没有事件", left, 485.0f, width, 15.0f,
         theme::kTextDim);
}

/***************************************************************************
  函数名称：ReplayPlayer::BuildTransport
  功    能：组装传输区域的控件。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Node::create、addChild、DrawNode::create。
 ***************************************************************************/
void ReplayPlayer::BuildTransport() {
  // 帧切换时保留播放控件，避免四倍速下中断按压。
  auto* controls = Node::create();
  addChild(controls, 30);
  auto* backdrop = DrawNode::create();
  backdrop->drawSolidRect(Vec2::ZERO, Vec2(kDesignWidth, 105.0f),
                          theme::ToColor4F(Color3B(16, 18, 26), 0.90f));
  backdrop->drawSegment(Vec2(0, 105), Vec2(kDesignWidth, 105), 1.0f,
                        theme::kPanelBorder);
  controls->addChild(backdrop);
  progress_ = DrawNode::create();
  controls->addChild(progress_, 1);
  Text(controls, "拖动定位", 62.0f, kTimelineY, 112.0f, 15.0f, theme::kTextDim);
  frame_label_ =
      Text(controls, "", 1106.0f, kTimelineY, 131.0f, 15.0f, theme::kGold);

  const auto seek = [this](std::size_t index) {
    Navigate([this, index]() { controller_.Seek(index); });
  };
  first_ = Button(controls, "开头", 82.0f, 39.0f, 79.0f, [seek]() { seek(0); });
  previous_round_ =
      Button(controls, "上个回合", 183.0f, 39.0f, 111.0f,
             [this, seek]() { seek(controller_.RoundTarget(-1)); });
  previous_step_ = Button(controls, "前一帧", 297.0f, 39.0f, 98.0f, [this]() {
    Navigate([this]() { controller_.Step(-1); });
  });
  play_ = Button(
      controls, "播放 (空格)", 433.0f, 39.0f, 144.0f,
      [this]() { Navigate([this]() { controller_.Toggle(); }); },
      controller_.count() > 1, true);
  next_step_ = Button(controls, "后一帧", 568.0f, 39.0f, 98.0f, [this]() {
    Navigate([this]() { controller_.Step(1); });
  });
  next_round_ = Button(controls, "下个回合", 682.0f, 39.0f, 111.0f,
                       [this, seek]() { seek(controller_.RoundTarget(1)); });
  last_ = Button(controls, "结尾", 783.0f, 39.0f, 79.0f,
                 [this, seek]() { seek(controller_.count() - 1); });
  Text(controls, "速率", 860.0f, 39.0f, 65.0f, 15.0f, theme::kTextDim);
  for (std::size_t i = 0; i < speed_buttons_.size(); ++i) {
    const int speed = 1 << i;
    speed_buttons_[i] =
        Button(controls, std::to_string(speed) + "×", 952.0f + i * 85.0f, 39.0f,
               72.0f, [this, speed]() {
                 Navigate([this, speed]() { controller_.SetSpeed(speed); });
               });
  }
}

/***************************************************************************
  函数名称：ReplayPlayer::RefreshTransport
  功    能：更新传输的显示状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 controller_.index、progress_->clear、progress_->drawSegment。
 ***************************************************************************/
void ReplayPlayer::RefreshTransport() {
  const auto fraction =
      controller_.count() > 1
          ? static_cast<float>(controller_.index()) / (controller_.count() - 1)
          : 0.0f;
  const Vec2 track(kTimelineX, kTimelineY);
  const Vec2 cursor(kTimelineX + fraction * kTimelineWidth, kTimelineY);
  progress_->clear();
  progress_->drawSegment(track, Vec2(kTimelineX + kTimelineWidth, kTimelineY),
                         3.0f, theme::kPanelBorder);
  if (fraction > 0.0f)
    progress_->drawSegment(track, cursor, 3.0f,
                           theme::ToColor4F(theme::kGold, 0.7f));
  progress_->drawSolidCircle(cursor, 8.0f, 0.0f, 24,
                             theme::ToColor4F(theme::kGold));
  frame_label_->setString(std::to_string(controller_.index() + 1) + " / " +
                          std::to_string(controller_.count()) + " 帧");

  const auto index = controller_.index();
  first_->SetEnabled(index > 0);
  previous_round_->SetEnabled(controller_.RoundTarget(-1) != index);
  previous_step_->SetEnabled(index > 0);
  play_->SetText(controller_.playing() ? "暂停 (空格)" : "播放 (空格)");
  next_step_->SetEnabled(!controller_.at_end());
  next_round_->SetEnabled(controller_.RoundTarget(1) != index);
  last_->SetEnabled(!controller_.at_end());
  for (std::size_t i = 0; i < speed_buttons_.size(); ++i)
    speed_buttons_[i]->SetAccent(controller_.speed() == (1 << i));
}

}  // namespace cocosthespire
