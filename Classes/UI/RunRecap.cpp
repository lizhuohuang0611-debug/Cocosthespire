/***************************************************************************
  文件名称：RunRecap.cpp
  功    能：实现展示冒险统计和战斗记录。
  调用关系：BattleScene、MainMenuScene、MapScene 引用本文件的实现，
            主要使用 Constants、ReplayLocal、RunHistory 中的声明。
  说    明：对应 RunRecap.h 的接口，文件内辅助逻辑服务于展示冒险统计和战斗记录。
 ***************************************************************************/
#include "UI/RunRecap.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <iomanip>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Common/Constants.h"
#include "Common/ReplayLocal.h"
#include "Common/RunHistory.h"
#include "UI/Toast.h"
#include "Content/CardCatalog.h"
#include "Content/Characters.h"
#include "UI/ReplayPlayer.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

using cts::battle::BattleOutcome;
using cts::content::Contribution;
using cts::content::FightStatistics;
using cts::content::RoomType;
using cts::content::RunStatistics;
using cts::content::SeatStatistics;

constexpr std::size_t kHistoryLimit = 100;
constexpr std::size_t kRows = 8;
constexpr int kOverlayZ = 6000;
constexpr float kCenter = kDesignWidth * 0.5f;
constexpr float kLeft = kCenter - 490.0f;
constexpr float kRight = kCenter + 490.0f;

/***************************************************************************
  函数名称：ResultName
  功    能：取得结果名称。
  输入参数：outcome：战斗胜负。
  返 回 值：结果名称对应的文本指针。
  说    明：用于界面控件中的展示冒险统计和战斗记录。
 ***************************************************************************/
const char* ResultName(std::optional<BattleOutcome> outcome) {
  return !outcome                             ? "进行中"
         : *outcome == BattleOutcome::Victory ? "胜利"
                                              : "失败";
}

/***************************************************************************
  函数名称：RoomName
  功    能：取得房间名称。
  输入参数：room：房间标识。
  返 回 值：房间名称对应的文本指针。
  说    明：用于界面控件中的展示冒险统计和战斗记录。
 ***************************************************************************/
const char* RoomName(RoomType room) {
  switch (room) {
    case RoomType::Monster:
      return "普通战斗";
    case RoomType::Elite:
      return "精英";
    case RoomType::Boss:
      return "首领";
    case RoomType::Dragon:
      return "巨龙";
    case RoomType::Event:
      return "事件战斗";
    default:
      return "战斗";
  }
}

/***************************************************************************
  函数名称：CardName
  功    能：取得牌名称。
  输入参数：entry：当前记录。
  返 回 值：牌名称对应的文本。
  说    明：处理过程中调用 cts::content::FindCardInfo。
 ***************************************************************************/
std::string CardName(const cts::battle::DeckEntry& entry) {
  const auto* card = cts::content::FindCardInfo(entry.definition);
  std::string name = card ? std::string(card->name) : "未知卡牌";
  if (entry.upgraded) name += "+";
  return name;
}

/***************************************************************************
  函数名称：SeatName
  功    能：取得席位名称。
  输入参数：seat：当前席位；index：目标索引；count：本次处理的数量。
  返 回 值：席位名称对应的文本。
  说    明：处理过程中调用 cts::content::FindCharacterInfo。
 ***************************************************************************/
std::string SeatName(const SeatStatistics& seat, std::size_t index,
                     std::size_t count) {
  const auto* character = cts::content::FindCharacterInfo(seat.character);
  std::string name = count == 1 ? "单人" : "席位 " + std::to_string(index + 1);
  if (character) name += " · " + std::string(character->name);
  return name;
}

/***************************************************************************
  函数名称：DateLabel
  功    能：取得日期标签。
  输入参数：started_at：开始位于。
  返 回 值：日期标签对应的文本。
  说    明：处理过程中调用 localtime_s、localtime_r。
 ***************************************************************************/
std::string DateLabel(std::uint64_t started_at) {
  if (started_at == 0 || started_at > 253402300799ULL) return "日期未知";
  const auto time = static_cast<std::time_t>(started_at);
  if (static_cast<std::uint64_t>(time) != started_at) return "日期未知";
  std::tm local{};
#ifdef _WIN32
  if (localtime_s(&local, &time) != 0) return "日期未知";
#else
  if (localtime_r(&time, &local) == nullptr) return "日期未知";
#endif
  char text[32]{};
  return std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local) > 0
             ? text
             : "日期未知";
}

/***************************************************************************
  函数名称：LabelAt
  功    能：取得标签位于。
  输入参数：parent：容纳控件的父节点；text：待处理的文本；x：横坐标；y：纵坐标；size：本次处理的大小，
            默认为 18.0f；color：显示颜色，默认为 theme::kText；left：是否左侧输入，
            默认为 false；width：宽度，默认为 0.0f。
  返 回 值：标签指针。
  说    明：处理过程中调用 theme::MakeLabel、label->setAnchorPoint、Vec2。
 ***************************************************************************/
Label* LabelAt(Node* parent, const std::string& text, float x, float y,
               float size = 18.0f, const Color3B& color = theme::kText,
               bool left = false, float width = 0.0f) {
  auto* label = theme::MakeLabel(text, size, color);
  if (left) label->setAnchorPoint(Vec2(0.0f, 0.5f));
  label->setPosition(x, y);
  if (width > 0.0f && label->getContentSize().width > width) {
    label->setScale(width / label->getContentSize().width);
  }
  parent->addChild(label);
  return label;
}

/***************************************************************************
  函数名称：ButtonAt
  功    能：取得按钮位于。
  输入参数：parent：容纳控件的父节点；text：待处理的文本；x：横坐标；y：纵坐标；width：宽度；
            click：点击事件；enabled：是否启用，默认为 true；accent：是否强调，
            默认为 false。
  返 回 值：扁平按钮指针。
  说    明：处理过程中调用 FlatButton::Create、Size、button->SetFontSize。
 ***************************************************************************/
FlatButton* ButtonAt(Node* parent, const std::string& text, float x, float y,
                     float width, const std::function<void()>& click,
                     bool enabled = true, bool accent = false) {
  auto* button = FlatButton::Create(text, Size(width, 40.0f), click);
  button->SetFontSize(18.0f);
  button->SetEnabled(enabled);
  button->SetAccent(accent);
  button->setPosition(x, y);
  parent->addChild(button, 1);
  return button;
}

/***************************************************************************
  函数名称：Rule
  功    能：规则。
  输入参数：parent：容纳控件的父节点；y：纵坐标。
  返 回 值：无。
  说    明：处理过程中调用 DrawNode::create、line->drawSegment、Vec2。
 ***************************************************************************/
void Rule(Node* parent, float y) {
  auto* line = DrawNode::create();
  line->drawSegment(Vec2(kLeft, y), Vec2(kRight, y), 0.5f, theme::kPanelBorder);
  parent->addChild(line);
}

/***************************************************************************
  函数名称：Share
  功    能：计算伤害量在总伤害中的占比。
  输入参数：damage：本次伤害；total：总量。
  返 回 值：共享对应的文本。
  说    明：处理过程中调用 out.str。
 ***************************************************************************/
std::string Share(std::uint64_t damage, long double total) {
  if (total == 0.0L) return "—";
  std::ostringstream out;
  out << std::fixed << std::setprecision(1) << (100.0L * damage / total) << '%';
  return out.str();
}

constexpr std::array<float, 8> kColumnX{
    {340, 470, 570, 676, 782, 878, 974, 1080}};

/***************************************************************************
  函数名称：ContributionHeader
  功    能：贡献帧头。
  输入参数：parent：容纳控件的父节点；y：纵坐标。
  返 回 值：无。
  说    明：处理过程中调用 LabelAt、Rule。
 ***************************************************************************/
void ContributionHeader(Node* parent, float y) {
  const std::array<const char*, 8> headers{{"伤害", "伤害占比", "削减敌盾",
                                            "有效格挡", "失去生命", "治疗",
                                            "出牌", "倒地"}};
  LabelAt(parent, "贡献来源", kLeft, y, 16.0f, theme::kTextDim, true);
  for (std::size_t i = 0; i < headers.size(); ++i)
    LabelAt(parent, headers[i], kColumnX[i], y, 16.0f, theme::kTextDim);
  Rule(parent, y - 22.0f);
}

/***************************************************************************
  函数名称：ContributionRow
  功    能：贡献行。
  输入参数：parent：容纳控件的父节点；y：纵坐标；name：标识对象的名称；row：行；total：总量；
            unattributed：是否标志参数，默认为 false；color：显示颜色，
            默认为 theme::kText。
  返 回 值：无。
  说    明：处理过程中调用 LabelAt、Share。
 ***************************************************************************/
void ContributionRow(Node* parent, float y, const std::string& name,
                     const Contribution& row, long double total,
                     bool unattributed = false,
                     const Color3B& color = theme::kText) {
  LabelAt(parent, name, kLeft, y, 18.0f, color, true, 133.0f);
  LabelAt(parent, std::to_string(row.damage), kColumnX[0], y, 18.0f, color,
          false, 103.0f);
  LabelAt(parent, Share(row.damage, total), kColumnX[1], y, 18.0f, color, false,
          88.0f);
  const std::array<std::uint64_t, 6> extra{{row.enemyBlock, row.block,
                                            row.taken, row.healing, row.plays,
                                            row.downs}};
  for (std::size_t i = 0; i < extra.size(); ++i)
    LabelAt(parent, unattributed ? "—" : std::to_string(extra[i]),
            kColumnX[i + 2], y, 18.0f, color, false, 87.0f);
}

/***************************************************************************
  函数名称：FightName
  功    能：取得战斗名称。
  输入参数：index：目标索引；fight：关联的战斗记录；active：是否活跃。
  返 回 值：战斗名称对应的文本。
  说    明：处理过程中调用 RoomName、ResultName。
 ***************************************************************************/
std::string FightName(std::size_t index, const FightStatistics& fight,
                      bool active) {
  return "第 " + std::to_string(index + 1) + " 战  ·  阶段 " +
         std::to_string(fight.stage) + "  /  层 " +
         std::to_string(fight.floor) + "  ·  " + RoomName(fight.room) +
         "  ·  " + std::to_string(fight.rounds) + " 回合  ·  " +
         (active            ? "进行中"
          : fight.abandoned ? "主动放弃"
          : fight.outcome   ? ResultName(fight.outcome)
                            : "未记录结果");
}

}  // namespace

/***************************************************************************
  类型名称：RunRecap::Model
  功    能：保存模型相关的当前、历史、历史选择结果。
  说    明：通过 Selected 提供相关操作。
 ***************************************************************************/
struct RunRecap::Model {
  /***************************************************************************
    类型名称：Tab
    功    能：区分标签页的取值。
    说    明：取值包括 Totals、Fights、Usage、Deck。
   ***************************************************************************/
  enum class Tab { Totals, Fights, Usage, Deck };
  std::optional<RunStatistics> current;
  std::vector<RunStatistics> history;
  std::optional<std::size_t> history_selection;
  std::optional<std::size_t> fight;
  std::string replay_notice;
  Tab tab = Tab::Totals;
  std::size_t page = 0;
  std::size_t history_page = 0;
  std::size_t fight_page = 0;
  std::size_t seat = 0;
  int mode_filter = 0;
  int outcome_filter = 0;

  /***************************************************************************
    函数名称：Selected
    功    能：计算整局冒险统计中的选中。
    输入参数：无。
    返 回 值：整局的统计信息指针。
    说    明：由 RunRecap::Model 提供，使用当前实例的状态。
   ***************************************************************************/
  const RunStatistics* Selected() const {
    if (current) return &*current;
    return history_selection ? &history[*history_selection] : nullptr;
  }
};

/***************************************************************************
  函数名称：RunRecap::RunRecap
  功    能：初始化 RunRecap 对象。
  输入参数：无。
  返 回 值：无。
  说    明：由编译器生成默认实现。
 ***************************************************************************/
RunRecap::RunRecap() = default;
/***************************************************************************
  函数名称：RunRecap::~RunRecap
  功    能：结束 RunRecap 对象的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：由编译器生成默认实现。
 ***************************************************************************/
RunRecap::~RunRecap() = default;

/***************************************************************************
  函数名称：RunRecap::Open
  功    能：打开执行回顾。
  输入参数：parent：容纳控件的父节点；statistics：本局统计信息；on_close：关闭时调用的回调。
  返 回 值：执行回顾指针。
  说    明：处理过程中调用 OpenPanel。
 ***************************************************************************/
RunRecap* RunRecap::Open(Node* parent, RunStatistics statistics,
                         OnClose on_close) {
  auto model = std::make_unique<Model>();
  model->current = std::move(statistics);
  return OpenPanel(parent, std::move(model), std::move(on_close));
}

/***************************************************************************
  函数名称：RunRecap::OpenHistory
  功    能：计算执行回顾中的打开历史。
  输入参数：parent：容纳控件的父节点；on_close：关闭时调用的回调。
  返 回 值：执行回顾指针。
  说    明：处理过程中调用 RetryPendingRunHistory、LoadRunHistory、history.resize。
 ***************************************************************************/
RunRecap* RunRecap::OpenHistory(Node* parent, OnClose on_close) {
  (void)RetryPendingRunHistory();
  auto model = std::make_unique<Model>();
  model->history = LoadRunHistory();
  auto& history = model->history;
  history.erase(std::remove_if(history.begin(), history.end(),
                               [](const RunStatistics& run) {
                                 return !cts::content::IsTerminalRun(run) ||
                                        run.assisted;
                               }),
                history.end());
  // 持久化层优先返回最近完成的记录。
  if (history.size() > kHistoryLimit) history.resize(kHistoryLimit);
  return OpenPanel(parent, std::move(model), std::move(on_close));
}

/***************************************************************************
  函数名称：RunRecap::OpenPanel
  功    能：计算执行回顾中的打开面板。
  输入参数：parent：容纳控件的父节点；model：显示数据，按值移交所有权；on_close：关闭时调用的回调。
  返 回 值：执行回顾指针，未找到时返回 nullptr。
  说    明：处理过程中调用 panel->Init、panel->autorelease、parent->addChild。
 ***************************************************************************/
RunRecap* RunRecap::OpenPanel(Node* parent, std::unique_ptr<Model> model,
                              OnClose on_close) {
  auto* panel = new (std::nothrow) RunRecap();
  if (panel != nullptr && panel->Init(std::move(model), std::move(on_close))) {
    panel->autorelease();
    parent->addChild(panel, kOverlayZ);
    return panel;
  }
  CC_SAFE_DELETE(panel);
  return nullptr;
}

/***************************************************************************
  函数名称：RunRecap::Init
  功    能：初始化执行回顾的界面节点和交互状态。
  输入参数：model：显示数据，按值移交所有权；on_close：关闭时调用的回调。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、Node::create、addChild。
 ***************************************************************************/
bool RunRecap::Init(std::unique_ptr<Model> model, OnClose on_close) {
  if (!Node::init()) return false;
  model_ = std::move(model);
  on_close_ = std::move(on_close);

  chrome_ = Node::create();
  addChild(chrome_);
  auto* veil = DrawNode::create();
  veil->drawSolidRect(Vec2::ZERO, Vec2(kDesignWidth, kDesignHeight),
                      Color4F(0, 0, 0, 0.66f));
  chrome_->addChild(veil);
  auto* swallow = EventListenerTouchOneByOne::create();
  swallow->setSwallowTouches(true);
  swallow->onTouchBegan = [this](Touch*, Event*) {
    return !closed_ && !replay_open_;
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);
  auto* wheel = EventListenerMouse::create();
  wheel->onMouseScroll = [this](Event* event) {
    if (!closed_) event->stopPropagation();
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(wheel, veil);
  auto* keyboard = EventListenerKeyboard::create();
  keyboard->onKeyPressed = [this](EventKeyboard::KeyCode key, Event* event) {
    if (closed_ || replay_open_ || key != EventKeyboard::KeyCode::KEY_ESCAPE)
      return;
    event->stopPropagation();
    Close();
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);

  auto* panel = DrawNode::create();
  theme::DrawPanel(panel,
                   Rect(kLeft - 22.0f, 45.0f, kRight - kLeft + 44.0f, 630.0f),
                   12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                   theme::ToColor4F(theme::kGold, 0.65f));
  chrome_->addChild(panel);
  ButtonAt(chrome_, "关闭 (Esc)", kRight - 68.0f, 641.0f, 136.0f,
           [this]() { Close(); });
  body_ = Node::create();
  chrome_->addChild(body_);
  Render();
  return true;
}

/***************************************************************************
  函数名称：RunRecap::Close
  功    能：关闭执行回顾。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 setVisible、runAction、Sequence::create。
 ***************************************************************************/
void RunRecap::Close() {
  if (closed_) return;
  closed_ = true;
  setVisible(false);
  // FlatButton 回调返回前不能销毁其子树。
  runAction(
      Sequence::create(DelayTime::create(0.0f), RemoveSelf::create(), nullptr));
  auto callback = std::move(on_close_);
  if (callback) callback();
}

/***************************************************************************
  函数名称：RunRecap::RequestRender
  功    能：请求绘制。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 isScheduled、scheduleOnce。
 ***************************************************************************/
void RunRecap::RequestRender() {
  if (!closed_ && !isScheduled("run_recap_render")) {
    // 翻页控件也属于被替换的内容区域。
    scheduleOnce(
        [this](float) {
          if (!closed_) Render();
        },
        0.0f, "run_recap_render");
  }
}

/***************************************************************************
  函数名称：RunRecap::OpenFightReplay
  功    能：打开战斗回放。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 m.Selected、cts::content::IsTerminalRun、cts::content::IsArchivedFight。
 ***************************************************************************/
void RunRecap::OpenFightReplay() {
  using cts::records::ReplayStatus;
  auto& m = *model_;
  const auto* run = m.Selected();
  if (closed_ || replay_open_ || !run || !cts::content::IsTerminalRun(*run) ||
      !m.fight || *m.fight >= run->fights.size())
    return;
  const auto& fight = run->fights[*m.fight];
  if (!cts::content::IsArchivedFight(fight) || !fight.replayAttempt) return;

  auto replay = LoadLocalReplay(run->id, fight.id, fight.replayAttempt);
  switch (replay.status) {
    case ReplayStatus::Ready:
      if (replay.record &&
          ReplayPlayer::Open(this, std::move(*replay.record), [this]() {
            replay_open_ = false;
            chrome_->setVisible(true);
            RequestRender();
          })) {
        m.replay_notice.clear();
        replay_open_ = true;
        chrome_->setVisible(false);
        return;
      }
      m.replay_notice = "无法打开此战回放。";
      break;
    case ReplayStatus::Missing:
      m.replay_notice = "本机找不到此战回放；文件可能已被清理。";
      break;
    case ReplayStatus::Unsupported:
      m.replay_notice = "此战回放与当前版本不兼容。";
      break;
    case ReplayStatus::Invalid:
      m.replay_notice = "此战回放记录不完整或已损坏。";
      break;
    case ReplayStatus::IoError:
      m.replay_notice = "暂时无法读取此战回放，请稍后重试。";
      break;
  }
  RequestRender();
}

/***************************************************************************
  函数名称：RunRecap::Render
  功    能：渲染执行回顾。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 body_->removeAllChildren、m.Selected、LabelAt。
 ***************************************************************************/
void RunRecap::Render() {
  /***************************************************************************
    类型名称：Tab
    功    能：为标签页定义类型别名。
    说    明：对应 Model::Tab，用于界面控件中的标签页。
   ***************************************************************************/
  using Tab = Model::Tab;
  auto& m = *model_;
  body_->removeAllChildren();
  const auto* run = m.Selected();
  LabelAt(body_, run ? "冒险复盘" : "冒险历史", kCenter, 642.0f, 32.0f,
          theme::kGold);
  if ((!run || cts::content::IsTerminalRun(*run)) && HasPendingRunHistory()) {
    ButtonAt(
        body_, "历史未写入 · 重试", 398.0f, 641.0f, 184.0f,
        [this]() {
          const bool saved = RetryPendingRunHistory();
          if (!model_->current && !model_->history_selection)
            model_->history = LoadRunHistory();
          Toast::Show(this, saved ? "冒险历史已保存"
                                  : "暂时无法写入冒险历史，请稍后重试");
          RequestRender();
        },
        true, true);
  }

  const auto paginate = [this](std::size_t& page, std::size_t count) {
    const std::size_t pages = count == 0 ? 1 : (count + kRows - 1) / kRows;
    page = std::min(page, pages - 1);
    auto* selected = &page;
    ButtonAt(
        body_, "上一页", kCenter - 245.0f, 85.0f, 130.0f,
        [this, selected]() {
          if (*selected > 0) --*selected;
          RequestRender();
        },
        page > 0);
    ButtonAt(
        body_, "下一页", kCenter + 245.0f, 85.0f, 130.0f,
        [this, selected, pages]() {
          if (*selected + 1 < pages) ++*selected;
          RequestRender();
        },
        page + 1 < pages);
    LabelAt(body_,
            std::to_string(page + 1) + " / " + std::to_string(pages) +
                " 页 · 共 " + std::to_string(count) + " 项",
            kCenter, 85.0f, 16.0f, theme::kTextDim);
    return page * kRows;
  };

  if (!run) {
    LabelAt(body_, "本机最近 100 场已结束的冒险", kCenter, 599.0f, 17.0f,
            theme::kTextDim);
    const std::array<const char*, 3> modes{{"全部模式", "单人", "联机合作"}};
    const std::array<const char*, 4> outcomes{
        {"全部结果", "胜利", "失败", "主动放弃"}};
    for (int i = 0; i < 3; ++i) {
      ButtonAt(
          body_, modes[i], 212.0f + i * 131.0f, 551.0f, 120.0f,
          [this, i]() {
            model_->mode_filter = i;
            model_->history_page = 0;
            RequestRender();
          },
          true, m.mode_filter == i);
    }
    for (int i = 0; i < static_cast<int>(outcomes.size()); ++i) {
      ButtonAt(
          body_, outcomes[i], 727.0f + i * 113.0f, 551.0f, 106.0f,
          [this, i]() {
            model_->outcome_filter = i;
            model_->history_page = 0;
            RequestRender();
          },
          true, m.outcome_filter == i);
    }

    std::vector<std::size_t> entries;
    for (std::size_t i = 0; i < m.history.size(); ++i) {
      const auto& rec = m.history[i];
      const int mode = rec.seats.size() > 1 ? 2 : 1;
      const int outcome = rec.abandoned                           ? 3
                          : rec.outcome == BattleOutcome::Victory ? 1
                                                                  : 2;
      if ((!m.mode_filter || m.mode_filter == mode) &&
          (!m.outcome_filter || m.outcome_filter == outcome))
        entries.push_back(i);
    }
    const auto start = paginate(m.history_page, entries.size());
    if (entries.empty())
      LabelAt(body_, "没有符合条件的冒险记录", kCenter, 360.0f, 22.0f,
              theme::kTextDim);
    for (std::size_t i = start; i < std::min(entries.size(), start + kRows);
         ++i) {
      const auto index = entries[i];
      const auto& rec = m.history[index];
      const bool coop = rec.seats.size() > 1;
      const float y = 489.0f - (i - start) * 48.0f;
      std::string label =
          DateLabel(rec.startedAt) + "    ·    " +
          (coop ? "联机合作" : "单人") + "    ·    " +
          (rec.abandoned ? "主动放弃" : ResultName(rec.outcome)) + "    ·    " +
          std::to_string(rec.fights.size()) + " 战";
      if (rec.partial) label += "    ·    部分记录";
      ButtonAt(body_, label, kCenter, y, 926.0f, [this, index]() {
        auto& model = *model_;
        model.history_selection = index;
        model.tab = Tab::Totals;
        model.page = model.fight_page = model.seat = 0;
        model.fight.reset();
        RequestRender();
      });
    }
    return;
  }

  std::string subtitle =
      std::string(run->seats.size() > 1 ? "联机合作" : "单人") + "  ·  " +
      (run->abandoned ? "主动放弃" : ResultName(run->outcome)) + "  ·  " +
      std::to_string(run->fights.size()) + " 场已记录战斗";
  if (run->partial) subtitle += "  ·  旧存档：仅统计恢复后的记录";
  if (run->assisted) subtitle += "  ·  调试局：不计入历史";
  LabelAt(body_, subtitle, kCenter, 600.0f, 17.0f, theme::kTextDim);
  if (m.history_selection) {
    ButtonAt(body_, "返回历史", kLeft + 68.0f, 641.0f, 136.0f, [this]() {
      model_->history_selection.reset();
      RequestRender();
    });
  }
  const std::array<const char*, 4> tabs{
      {"贡献总览", "战斗索引", "常用卡牌",
       cts::content::IsTerminalRun(*run) ? "最终牌组" : "当前牌组"}};
  for (std::size_t i = 0; i < tabs.size(); ++i) {
    const auto tab = static_cast<Tab>(i);
    ButtonAt(
        body_, tabs[i], 370.0f + i * 180.0f, 551.0f, 164.0f,
        [this, tab]() {
          model_->tab = tab;
          model_->page = model_->fight_page = 0;
          model_->fight.reset();
          RequestRender();
        },
        true, m.tab == tab);
  }

  if (m.tab == Tab::Totals || (m.tab == Tab::Fights && m.fight)) {
    const FightStatistics* fight = nullptr;
    if (m.fight && m.tab == Tab::Fights) {
      const bool active = *m.fight == run->fights.size();
      fight = active ? (run->active ? &*run->active : nullptr)
                     : &run->fights[*m.fight];
      if (fight)
        LabelAt(body_, FightName(*m.fight, *fight, active), kCenter, 489.0f,
                21.0f, theme::kGold);
      if (cts::content::IsTerminalRun(*run) && !active && fight &&
          cts::content::IsArchivedFight(*fight)) {
        if (fight->replayAttempt) {
          ButtonAt(
              body_, "观看战斗回放", kRight - 92.0f, 85.0f, 184.0f,
              [this]() { OpenFightReplay(); }, true, true);
          if (!m.replay_notice.empty())
            LabelAt(body_, m.replay_notice, kRight - 205.0f, 129.0f, 15.0f,
                    theme::kTextDim, false, 405.0f);
        } else {
          LabelAt(body_, "本机没有此战回放（旧记录或访客）", kRight - 167.0f,
                  85.0f, 15.0f, theme::kTextDim, false, 328.0f);
        }
      }
      ButtonAt(body_, "返回战斗索引", kCenter, 85.0f, 180.0f, [this]() {
        model_->fight.reset();
        RequestRender();
      });
    }
    const auto unattributed = fight ? fight->unattributed : run->unattributed;
    const auto contribution = [run, fight](std::size_t i) {
      return !fight                    ? run->seats[i].totals
             : i < fight->seats.size() ? fight->seats[i]
                                       : Contribution{};
    };
    long double total_damage = unattributed;
    for (std::size_t i = 0; i < run->seats.size(); ++i)
      total_damage += contribution(i).damage;
    ContributionHeader(body_, 431.0f);
    if (run->seats.empty())
      LabelAt(body_, "尚无席位统计", kCenter, 362.0f, 18.0f, theme::kTextDim);
    for (std::size_t i = 0; i < run->seats.size(); ++i) {
      const auto value = contribution(i);
      const float y = 376.0f - i * 56.0f;
      ContributionRow(body_, y, SeatName(run->seats[i], i, run->seats.size()),
                      value, total_damage);
      if (run->seats.size() == 2) {
        const auto aidValue = [run](std::uint64_t amount) {
          return run->allyPartial && !amount ? std::string("—")
                                             : std::to_string(amount);
        };
        const auto label = "为队友减伤 " + aidValue(value.allyPrevented) +
                           "    ·    为队友增伤 " + aidValue(value.allyBonus);
        LabelAt(body_, label, 656.0f, y - 22.0f, 14.0f, theme::kGold, false,
                620.0f);
      }
    }
    Contribution unassigned{};
    unassigned.damage = unattributed;
    const float footer_y = 376.0f - run->seats.size() * 56.0f;
    ContributionRow(body_, footer_y, "未归属伤害", unassigned, total_damage,
                    true, theme::kTextDim);
    Rule(body_, footer_y - 27.0f);
    if (run->seats.size() == 2) {
      std::string highlights;
      const auto add_highlight = [&](const char* label, std::uint64_t first,
                                     std::uint64_t second) {
        if (first == second) return;
        if (!highlights.empty()) highlights += "    ·    ";
        highlights +=
            std::string(label) + "：席位 " + (first > second ? "1" : "2");
      };
      const auto first = contribution(0);
      const auto second = contribution(1);
      add_highlight("输出最多", first.damage, second.damage);
      add_highlight("吸收最多", first.block, second.block);
      add_highlight("实收治疗最多", first.healing, second.healing);
      if (!highlights.empty())
        LabelAt(body_, highlights, kCenter, 207.0f, 17.0f, theme::kGold, false,
                920.0f);
    }
    LabelAt(body_, "伤害占比按对敌实际扣血计算（含未归属伤害）；削减敌盾单列。",
            kCenter, 155.0f, 16.0f, theme::kTextDim);
    if (run->seats.size() == 2) {
      const char* aid = run->allyPartial
                            ? "队友协助：按格挡前差值，旧记录不含这两项。"
                            : "队友协助：按格挡前伤害差值，不重复计入实损。";
      LabelAt(body_, aid, kCenter, 129.0f, 15.0f, theme::kTextDim);
    }
    return;
  }

  if (m.tab == Tab::Fights) {
    const auto count = run->fights.size() + (run->active ? 1 : 0);
    const auto start = paginate(m.fight_page, count);
    if (count == 0)
      LabelAt(body_, "尚无战斗记录", kCenter, 362.0f, 22.0f, theme::kTextDim);
    for (std::size_t i = start; i < std::min(count, start + kRows); ++i) {
      const bool active = i == run->fights.size();
      const auto& fight = active ? *run->active : run->fights[i];
      ButtonAt(
          body_, FightName(i, fight, active), kCenter,
          490.0f - (i - start) * 48.0f, 926.0f,
          [this, i]() {
            model_->fight = i;
            model_->replay_notice.clear();
            RequestRender();
          },
          true, active);
    }
    return;
  }

  if (run->seats.empty()) {
    LabelAt(body_, "尚无卡牌统计", kCenter, 362.0f, 22.0f, theme::kTextDim);
    return;
  }
  if (run->seats.size() > 1) {
    for (std::size_t i = 0; i < run->seats.size(); ++i) {
      ButtonAt(
          body_, SeatName(run->seats[i], i, run->seats.size()),
          540.0f + i * 200.0f, 497.0f, 182.0f,
          [this, i]() {
            model_->seat = i;
            model_->page = 0;
            RequestRender();
          },
          true, m.seat == i);
    }
  }
  const auto& seat = run->seats[m.seat];
  const bool usage = m.tab == Tab::Usage;
  /***************************************************************************
    类型名称：CardRow
    功    能：保存牌行相关的名称、数量。
    说    明：包含 name、count 字段。
   ***************************************************************************/
  struct CardRow {
    std::string name;
    std::uint64_t count;
  };
  std::vector<CardRow> rows;
  if (usage) {
    for (const auto& entry : seat.cards)
      if (entry.plays > 0) rows.push_back({CardName(entry.card), entry.plays});
    std::stable_sort(
        rows.begin(), rows.end(), [](const auto& a, const auto& b) {
          return a.count != b.count ? a.count > b.count : a.name < b.name;
        });
  } else {
    // 仅合并定义和升级状态均相同的牌。列表取自实际牌组，排除已移除的牌和战斗临时牌。
    /***************************************************************************
      类型名称：Key
      功    能：为键定义类型别名。
      说    明：对应 std::pair<std::uint32_t, bool>，用于界面控件中的键。
     ***************************************************************************/
    using Key = std::pair<std::uint32_t, bool>;
    std::map<Key, std::size_t> positions;
    for (const auto& entry : seat.deck) {
      const Key key{static_cast<std::uint32_t>(entry.definition),
                    entry.upgraded};
      const auto result = positions.emplace(key, rows.size());
      if (result.second)
        rows.push_back({CardName(entry), 1});
      else
        ++rows[result.first->second].count;
    }
  }
  const auto start = paginate(m.page, rows.size());
  LabelAt(body_,
          usage ? "按实际执行次数排序（含自动出牌与重放）"
                : "实际永久牌组 · 共 " + std::to_string(seat.deck.size()) +
                      " 张（相同卡牌合并）",
          kCenter, 445.0f, 17.0f, theme::kTextDim);
  Rule(body_, 421.0f);
  if (rows.empty())
    LabelAt(body_, usage ? "尚无出牌记录" : "牌组中没有卡牌", kCenter, 350.0f,
            22.0f, theme::kTextDim);
  for (std::size_t i = start; i < std::min(rows.size(), start + kRows); ++i) {
    const float y = 401.0f - (i - start) * 37.0f;
    LabelAt(body_, rows[i].name, kLeft + 95.0f, y, 20.0f, theme::kText, true,
            640.0f);
    LabelAt(body_, std::to_string(rows[i].count) + (usage ? " 次" : " 张"),
            kRight - 130.0f, y, 19.0f, theme::kGold, false, 200.0f);
  }
}

}  // namespace cocosthespire
