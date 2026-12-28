/***************************************************************************
  文件名称：TutorialOverlay.cpp
  功    能：实现在场景上叠加教程提示和操作引导。
  调用关系：SceneRouter、BattleScene、MapScene 引用本文件的实现，
            主要使用 BattleViewState、Constants、SceneRouter 中的声明。
  说    明：对应 TutorialOverlay.h 的接口，文件内辅助逻辑服务于在场景上叠加教程提示和操作引导。
 ***************************************************************************/
#include "UI/TutorialOverlay.h"

#include <algorithm>
#include <new>
#include <utility>

#include "Common/BattleViewState.h"
#include "Common/Constants.h"
#include "Common/SceneRouter.h"
#include "Common/TutorialRunContext.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

/***************************************************************************
  函数名称：AddButton
  功    能：计算扁平按钮中的添加按钮。
  输入参数：parent：容纳控件的父节点；text：待处理的文本；pos：目标位置；width：宽度；click：点击事件；
            accent：是否强调，默认为 false。
  返 回 值：扁平按钮指针。
  说    明：处理过程中调用 FlatButton::Create、Size、button->SetFontSize。
 ***************************************************************************/
FlatButton* AddButton(Node* parent, const char* text, const Vec2& pos,
                      float width, const std::function<void()>& click,
                      bool accent = false) {
  auto* button = FlatButton::Create(text, Size(width, 36), click);
  button->SetFontSize(15.0f);
  button->SetAccent(accent);
  button->setPosition(pos);
  parent->addChild(button);
  return button;
}

/***************************************************************************
  函数名称：Skippable
  功    能：可跳过。
  输入参数：step：当前步骤。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于界面控件中的在场景上叠加教程提示和操作引导。
 ***************************************************************************/
bool Skippable(TutorialStep step) {
  return step == TutorialStep::Hand || step == TutorialStep::Attack ||
         step == TutorialStep::Status || step == TutorialStep::Guard ||
         step == TutorialStep::EndTurn || step == TutorialStep::NewRound;
}

/***************************************************************************
  函数名称：SuggestedCard
  功    能：取得推荐牌。
  输入参数：battle：战斗界面状态；guard：是否保护。
  返 回 值：推荐牌对应的文本。
  说    明：用于界面控件中的在场景上叠加教程提示和操作引导。
 ***************************************************************************/
std::string SuggestedCard(const BattleViewState* battle, bool guard) {
  if (!battle) return {};
  const auto card = std::find_if(
      battle->hand.begin(), battle->hand.end(), [guard](const auto& c) {
        return c.playable &&
               (guard ? c.block > 0
                      : c.type == CardType::kAttack && c.damage > 0);
      });
  if (card == battle->hand.end()) return {};
  return "「" + card->name + "」 · " + std::to_string(card->cost) + " 能量 · " +
         std::to_string(guard ? card->block : card->damage) +
         (guard ? " 格挡" : " 伤害");
}

/***************************************************************************
  函数名称：DescribeIntent
  功    能：生成意图的说明文本。
  输入参数：battle：战斗界面状态。
  返 回 值：用于界面展示的中文说明。
  说    明：用于界面控件中的在场景上叠加教程提示和操作引导。
 ***************************************************************************/
std::string DescribeIntent(const BattleViewState* battle) {
  if (!battle) return {};
  for (const auto& enemy : battle->enemies) {
    if (!enemy.alive || !enemy.has_intent) continue;
    const auto& intent = enemy.intent;
    // 使用与实际意图标记一致的预览文本。
    return enemy.name + "的当前意图：" +
           (intent.text.empty() ? intent.title : intent.text);
  }
  return {};
}

}  // namespace

/***************************************************************************
  函数名称：TutorialOverlay::Create
  功    能：创建教程覆盖层。
  输入参数：tutorial：教程上下文。
  返 回 值：创建的教程覆盖层节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
TutorialOverlay* TutorialOverlay::Create(
    std::shared_ptr<TutorialRunContext> tutorial) {
  auto* overlay = new (std::nothrow) TutorialOverlay();
  if (overlay && overlay->Init(std::move(tutorial))) {
    overlay->autorelease();
    return overlay;
  }
  CC_SAFE_DELETE(overlay);
  return nullptr;
}

/***************************************************************************
  函数名称：TutorialOverlay::Init
  功    能：初始化教程覆盖层的界面节点和交互状态。
  输入参数：tutorial：教程上下文。
  返 回 值：初始化成功时为 true，否则为 false。
  说    明：处理过程中调用 Node::init、Node::create、addChild。
 ***************************************************************************/
bool TutorialOverlay::Init(std::shared_ptr<TutorialRunContext> tutorial) {
  if (!tutorial || !Node::init()) return false;
  tutorial_ = std::move(tutorial);
  content_ = Node::create();
  addChild(content_);
  auto* panel = DrawNode::create();
  theme::DrawPanel(panel, Rect(315, 546, 650, 112), 10.0f, theme::kPanelFill,
                   theme::ToColor4F(theme::kGold, 0.7f));
  content_->addChild(panel);
  compact_panel_ = DrawNode::create();
  theme::DrawPanel(compact_panel_, Rect(658, 546, 264, 48), 10.0f,
                   theme::kPanelFill, theme::ToColor4F(theme::kGold, 0.7f));
  compact_panel_->setVisible(false);
  addChild(compact_panel_);
  title_ = theme::MakeLabel("", 17.0f, theme::kGold);
  title_->setAnchorPoint(Vec2(0.0f, 0.5f));
  title_->setPosition(332, 645);
  content_->addChild(title_);
  hint_ = theme::MakeWrappedLabel("", 15.0f, 616.0f, theme::kText);
  hint_->setPosition(640, 630);
  content_->addChild(hint_);
  constexpr float controls_y = 570.0f;
  confirm_ = AddButton(
      content_, "确认", Vec2(453, controls_y), 113, [this]() { Confirm(); },
      true);
  skip_ = AddButton(content_, "跳过本提示", Vec2(587, controls_y), 130,
                    [this]() { tutorial_->controller.SkipHint(); });
  hide_ = AddButton(this, "隐藏提示", Vec2(726, controls_y), 116,
                    [this]() { ToggleHelp(); });
  AddButton(this, "退出教程", Vec2(854, controls_y), 116,
            [this]() { SceneRouter::ExitTutorial(tutorial_); });
  Refresh();
  return true;
}

/***************************************************************************
  函数名称：TutorialOverlay::ToggleHelp
  功    能：切换帮助。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 content_->setVisible、compact_panel_->setVisible、hide_->SetText。
 ***************************************************************************/
void TutorialOverlay::ToggleHelp() {
  hidden_ = !hidden_;
  content_->setVisible(!hidden_);
  compact_panel_->setVisible(hidden_);
  hide_->SetText(hidden_ ? "显示提示" : "隐藏提示");
}

/***************************************************************************
  函数名称：TutorialOverlay::Confirm
  功    能：确认当前教程提示。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 controller.Step、controller.InspectIntent、controller.Acknowledge。
 ***************************************************************************/
void TutorialOverlay::Confirm() {
  auto& controller = tutorial_->controller;
  if (controller.Step() == TutorialStep::Guard)
    controller.InspectIntent();
  else
    controller.Acknowledge();
}

/***************************************************************************
  函数名称：TutorialOverlay::Refresh
  功    能：更新的显示状态。
  输入参数：battle：战斗界面状态。
  返 回 值：无。
  说    明：处理过程中调用 controller.Step、SuggestedCard、controller.StatusReady。
 ***************************************************************************/
void TutorialOverlay::Refresh(const BattleViewState* battle) {
  const auto& controller = tutorial_->controller;
  const auto step = controller.Step();
  std::string title;
  std::string hint;
  const char* confirm = nullptr;
  switch (step) {
    case TutorialStep::Map:
      title = "T01 · 选择路线";
      hint =
          "沿地图连线推进。点击金框标出的「战」进入普通战斗；其余房间有不同用途。";
      break;
    case TutorialStep::Hand:
      title = "T02 · 手牌、牌堆与能量";
      hint = battle
                 ? ("起手 " + std::to_string(battle->hand.size()) +
                    " 张，当前能量 " + std::to_string(battle->player.energy) +
                    "。牌左上角显示费用，两侧可查看抽牌堆与弃牌堆。")
                 : "等待战斗生成第一手牌。";
      confirm = "继续";
      break;
    case TutorialStep::Attack:
      title = "T03 · 攻击与目标";
      hint = "把攻击牌拖到敌人身上。推荐先打「痛击」：它还会施加易伤。";
      if (const auto card = SuggestedCard(battle, false); !card.empty())
        hint += "\n可用：" + card;
      break;
    case TutorialStep::Status:
      title = "T03+ · 查看状态：易伤";
      hint = controller.StatusReady()
                 ? "将鼠标移到或点击敌人血条下的「易伤」，阅读实际状态说明。"
                 : "打出一张「痛击」给敌人施加易伤，再查看血条下的状态说明。";
      break;
    case TutorialStep::Guard:
      title = "T04 · 敌人意图与格挡";
      hint = DescribeIntent(battle);
      if (!hint.empty()) hint += "。";
      if (controller.IntentInspected()) {
        hint += "打出一张能增加格挡的牌。";
        if (const auto card = SuggestedCard(battle, true); !card.empty())
          hint += "\n可用：" + card;
      } else {
        hint += "头顶徽章预告敌人行动。确认看过意图，再打格挡牌。";
        confirm = "已查看意图";
      }
      break;
    case TutorialStep::EndTurn:
      title = "T05 · 结束回合";
      hint = "按空格或点「结束回合」，观察敌人行动以及格挡吸收的伤害。";
      break;
    case TutorialStep::NewRound:
      title = "T06 · 新一轮";
      if (controller.NewRoundReady()) {
        hint = "上一轮格挡吸收 " + std::to_string(controller.BlockAbsorbed()) +
               "，失去 " + std::to_string(controller.HpLost()) +
               " 点生命。未保留的手牌进入弃牌堆，抽牌堆空时才洗回。";
        if (battle)
          hint += "\n本轮手牌 " + std::to_string(battle->hand.size()) +
                  " 张，能量 " + std::to_string(battle->player.energy) + "。";
        confirm = "继续战斗";
      } else {
        hint = "先结束回合，让敌人行动。下一轮会抽新手牌并恢复能量。";
      }
      break;
    case TutorialStep::Victory:
      title = "T07 · 赢下战斗";
      hint = "继续用攻击和格挡打败敌人。只有真正获胜，才会进入奖励。";
      break;
    case TutorialStep::Reward:
      title = "T08 · 奖励与牌组";
      hint =
          controller.RewardResolved()
              ? "选牌已结算。若有其他战利品，处理完即可离开。"
              : "选择并确认一张奖励牌，或主动跳过。领到的牌会实际加入这局的牌组。";
      break;
    case TutorialStep::EventMap:
      title = "T09 · 进入事件房";
      hint = "沿连线进入标出的「事」。事件选项会改变这局的资源或路线。";
      break;
    case TutorialStep::Event:
      title = "T09 · 选事件，获得遗物";
      hint = "阅读并选择事件选项。在分拣台取走盐晶片，留意界面实际获得的遗物。";
      break;
    case TutorialStep::PotionMap:
      title = "T10 · 寻找药水";
      hint =
          "沿路线进入下一个事件。药水不是开局配发的，在事件里领取后才会进栏。";
      break;
    case TutorialStep::PotionEvent:
      title = "T10 · 领取药水";
      hint = "在「药剂学徒」选择领取实验药水；确认奖励后，药水才进入库存。";
      break;
    case TutorialStep::FinalMap:
      title = "T11 · 带药水进入战斗";
      hint = "点击标出的普通战斗节点。在下一场战斗点击左上角的药水。";
      break;
    case TutorialStep::PotionUse:
      title = "T11 · 实际使用药水";
      hint = "点击左上角的药瓶喝下药水，观察力量、敏捷和库存变化。";
      break;
    case TutorialStep::FinalVictory:
      title = "T12 · 完成最后一场战斗";
      hint = "继续正常出牌，打赢后处理奖励并完成教程。";
      break;
    case TutorialStep::Complete:
      title = "教程完成";
      break;
    case TutorialStep::Failed:
      title = "本次练习结束";
      break;
  }
  if (title_->getString() != title) title_->setString(title);
  if (hint_->getString() != hint) hint_->setString(hint);
  confirm_->setVisible(confirm != nullptr);
  if (confirm) confirm_->SetText(confirm);
  skip_->setVisible(Skippable(step));
}

/***************************************************************************
  函数名称：TutorialOverlay::CreateEndScene
  功    能：创建教程覆盖层。
  输入参数：success：是否成功。
  返 回 值：创建的教程覆盖层节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* TutorialOverlay::CreateEndScene(bool success) {
  auto* scene = Scene::create();
  auto* layer = Layer::create();
  scene->addChild(layer);
  theme::AddBackground(layer);
  auto* title = theme::MakeLabel(success ? "实战教程完成" : "本次练习结束",
                                 42.0f, theme::kGold);
  title->setPosition(640, 475);
  layer->addChild(title);
  auto* text = theme::MakeLabel(
      success ? "你已赢下真实战斗并结算奖励。教学进度不写入正式存档。"
              : "可以用同一个种子重试。正式存档和冒险历史不受影响。",
      20.0f, theme::kText);
  text->setPosition(640, 395);
  layer->addChild(text);
  AddButton(layer, "重试教程", Vec2(523, 268), 200, [layer]() {
    if (!SceneRouter::StartTutorial()) Toast::Show(layer, "无法重新开始教程");
  });
  AddButton(
      layer, "返回主页", Vec2(757, 268), 200,
      []() { SceneRouter::ExitTutorial(); }, true);
  auto* keys = EventListenerKeyboard::create();
  keys->onKeyReleased = [](EventKeyboard::KeyCode code, Event*) {
    if (code == EventKeyboard::KeyCode::KEY_ESCAPE) SceneRouter::ExitTutorial();
  };
  layer->getEventDispatcher()->addEventListenerWithSceneGraphPriority(keys,
                                                                      layer);
  return scene;
}

}  // namespace cocosthespire
