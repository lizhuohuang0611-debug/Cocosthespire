/***************************************************************************
  文件名称：ResultScene.cpp
  功    能：实现展示本局结果及后续导航入口。
  调用关系：由游戏场景模块编译，主要使用 Constants、GameSession、SceneRouter 中的声明。
  说    明：本文件属于游戏场景模块，负责展示本局结果及后续导航入口。
 ***************************************************************************/
#include "Common/Constants.h"

#include <algorithm>
#include <utility>

#include "Common/GameSession.h"
#include "Common/SceneRouter.h"
#include "Scenes/Scenes.h"
#include "UI/RunRecap.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

/***************************************************************************
  类型名称：ResultLayer
  功    能：组织展示本局结果及后续导航入口所需的界面和事件处理。
  说    明：继承 Cocos2d-x 的 Layer，通过场景树管理子节点。
 ***************************************************************************/
class ResultLayer : public Layer {
 public:
  /***************************************************************************
    函数名称：Create
    功    能：创建结果图层。
    输入参数：result：上一步的处理结果。
    返 回 值：创建的结果图层节点指针，失败时返回 nullptr。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static ResultLayer* Create(AdventureResult result) {
    auto* layer = new (std::nothrow) ResultLayer();
    if (layer != nullptr && layer->Init(result)) {
      layer->autorelease();
      return layer;
    }
    CC_SAFE_DELETE(layer);
    return nullptr;
  }

  /***************************************************************************
    函数名称：Init
    功    能：初始化结果图层的界面节点和交互状态。
    输入参数：result：上一步的处理结果。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：处理过程中调用 Layer::init、theme::AddBackground、GameSession::Get。
   ***************************************************************************/
  bool Init(AdventureResult result) {
    if (!Layer::init()) {
      return false;
    }
    theme::AddBackground(this);
    const auto& session = GameSession::Get();
    const bool victory = result == AdventureResult::Victory;
    const bool abandoned = result == AdventureResult::Abandoned;
    if (const auto* run = session.run()) recap_statistics_ = run->Statistics();

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                        Color4F(0, 0, 0, victory ? 0.25f : 0.45f));
    addChild(veil, -1);

    auto* title =
        theme::MakeLabel(abandoned ? "主动放弃"
                         : victory ? "尖塔已被征服"
                                   : "冒险结束",
                         58.0f, victory ? theme::kGold : Color3B(200, 90, 86));
    title->enableShadow(Color4B(0, 0, 0, 180), Size(3, -3));
    title->setPosition(kDesignWidth * 0.5f, 540.0f);
    title->setScale(0.6f);
    title->runAction(EaseBackOut::create(ScaleTo::create(0.35f, 1.0f)));
    addChild(title);

    auto* subtitle = theme::MakeLabel(
        abandoned ? "冒险停止于此。复盘和回放仅记录已发生的战斗。"
        : victory ? "你击败了本章首领，冒险告一段落。"
                  : "你倒在了尖塔之中，但故事仍会继续。",
        20.0f, theme::kTextDim);
    subtitle->setPosition(kDesignWidth * 0.5f, 486.0f);
    addChild(subtitle);

    const float panel_width = 520.0f;
    const float panel_height = 190.0f;
    const Rect rect(kDesignWidth * 0.5f - panel_width * 0.5f, 250.0f,
                    panel_width, panel_height);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, rect, 12.0f, theme::kPanelFill,
                     theme::kPanelBorder);
    addChild(panel);

    const auto hp = abandoned && session.abandoned_hp()
                        ? *session.abandoned_hp()
                        : std::pair{session.hp(), session.max_hp()};
    const auto* owner = recap_statistics_ && !recap_statistics_->seats.empty()
                            ? &recap_statistics_->seats.front().totals
                            : nullptr;
    const auto plays = owner
                           ? owner->plays
                           : static_cast<std::uint64_t>(session.cards_played());
    const auto damage =
        owner ? owner->damage
              : static_cast<std::uint64_t>(session.damage_dealt());
    const std::string stats[] = {
        "到达层数：第 " + std::to_string(session.floor_number()) + " 层",
        "出牌次数：" + std::to_string(plays) + " 张",
        "造成伤害：" + std::to_string(damage) + " 点",
        "剩余生命：" + std::to_string(std::max(0, hp.first)) + " / " +
            std::to_string(hp.second),
    };
    for (int i = 0; i < 4; ++i) {
      auto* label = theme::MakeLabel(stats[i], 19.0f);
      label->setAnchorPoint(Vec2(0, 0.5f));
      label->setPosition(rect.origin.x + 46.0f,
                         rect.getMaxY() - 44.0f - i * 36.0f);
      addChild(label);
    }

    auto* again = FlatButton::Create("再来一局", Size(230, 58), []() {
      SceneRouter::GoToCharacterSelect();
    });
    again->SetAccent(true);
    again->setPosition(kDesignWidth * 0.5f - 130.0f, 170.0f);
    addChild(again);

    auto* menu = FlatButton::Create("返回主菜单", Size(230, 58),
                                    []() { SceneRouter::GoToMainMenu(); });
    menu->setPosition(kDesignWidth * 0.5f + 130.0f, 170.0f);
    addChild(menu);

    if (recap_statistics_ && cts::content::IsTerminalRun(*recap_statistics_)) {
      auto* recap = FlatButton::Create("查看冒险复盘", Size(190, 42), [this]() {
        ShowRecap(*recap_statistics_);
      });
      recap->setPosition(kDesignWidth * 0.5f, 90.0f);
      addChild(recap);
      if (!abandoned) ShowRecap(*recap_statistics_);
    }
    return true;
  }

 private:
  /***************************************************************************
    函数名称：ShowRecap
    功    能：显示回顾。
    输入参数：statistics：本局统计信息。
    返 回 值：无。
    说    明：处理过程中调用 RunRecap::Open。
   ***************************************************************************/
  void ShowRecap(cts::content::RunStatistics statistics) {
    if (recap_ == nullptr) {
      recap_ = RunRecap::Open(this, std::move(statistics),
                              [this]() { recap_ = nullptr; });
    }
  }

  std::optional<cts::content::RunStatistics> recap_statistics_;
  RunRecap* recap_ = nullptr;
};

}  // namespace

/***************************************************************************
  函数名称：CreateResultScene
  功    能：创建结果场景。
  输入参数：result：上一步的处理结果。
  返 回 值：创建的结果场景节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateResultScene(AdventureResult result) {
  auto* scene = Scene::create();
  if (auto* layer = ResultLayer::Create(result)) {
    scene->addChild(layer);
  }
  return scene;
}

}  // namespace cocosthespire
