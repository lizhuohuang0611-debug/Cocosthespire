/***************************************************************************
  文件名称：ReplayPlayer.h
  功    能：声明用于展示回放帧及对应的战斗画面的接口和数据类型。
  调用关系：RunRecap 引用本文件的声明，主要使用 ReplayController 中的声明。
  说    明：具体实现位于 ReplayPlayer.cpp，调用方通过本文件使用界面控件接口。
 ***************************************************************************/
#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

#include "cocos2d.h"
#include "UI/ReplayController.h"

namespace cocosthespire {

class CardView;
class FlatButton;

// 以模态窗口只读播放本地帧，保持录制时的可见范围。
/***************************************************************************
  类型名称：ReplayPlayer
  功    能：展示回放帧及对应的战斗画面。
  说    明：继承 cocos2d::Node，实现 Open、update、Init。
 ***************************************************************************/
class ReplayPlayer : public cocos2d::Node {
 public:
  /***************************************************************************
    函数名称：Open
    功    能：打开回放玩家。
    输入参数：parent：容纳控件的父节点；record：待处理的记录；on_close：关闭时调用的回调。
    返 回 值：回放玩家指针。
    说    明：由 ReplayPlayer 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  static ReplayPlayer* Open(cocos2d::Node* parent,
                            cts::records::ReplayRecord record,
                            std::function<void()> on_close);
  /***************************************************************************
    函数名称：update
    功    能：按帧更新回放玩家。
    输入参数：delta：变化量。
    返 回 值：无。
    说    明：覆写基类的 update 接口。
   ***************************************************************************/
  void update(float delta) override;

 private:
  /***************************************************************************
    函数名称：ReplayPlayer
    功    能：初始化 ReplayPlayer 对象，接收记录。
    输入参数：record：待处理的记录。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  explicit ReplayPlayer(cts::records::ReplayRecord record);
  /***************************************************************************
    函数名称：Init
    功    能：初始化回放玩家的界面节点和交互状态。
    输入参数：on_close：关闭时调用的回调。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：由 ReplayPlayer 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool Init(std::function<void()> on_close);
  /***************************************************************************
    函数名称：Close
    功    能：关闭回放玩家。
    输入参数：无。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void Close();
  /***************************************************************************
    函数名称：RequestRender
    功    能：请求绘制。
    输入参数：无。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RequestRender();
  /***************************************************************************
    类型名称：SidePanel
    功    能：区分侧面板的取值。
    说    明：取值包括 None、Events、Potions。
   ***************************************************************************/
  enum class SidePanel { None, Events, Potions };
  /***************************************************************************
    函数名称：Render
    功    能：渲染回放玩家。
    输入参数：无。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void Render();
  /***************************************************************************
    函数名称：RenderBattle
    功    能：绘制战斗。
    输入参数：step：当前步骤；next：下一条命令的预期序号。
    返 回 值：无。
    说    明：查询 ReplayPlayer 当前保存的数据。
   ***************************************************************************/
  void RenderBattle(const cts::records::ReplayStep& step,
                    const ReplayController::NextAction* next);
  /***************************************************************************
    函数名称：RenderSidePanel
    功    能：绘制侧面板。
    输入参数：step：当前步骤；next：下一条命令的预期序号。
    返 回 值：无。
    说    明：查询 ReplayPlayer 当前保存的数据。
   ***************************************************************************/
  void RenderSidePanel(const cts::records::ReplayStep& step,
                       const ReplayController::NextAction* next);
  /***************************************************************************
    函数名称：BuildTransport
    功    能：组装传输区域的控件。
    输入参数：无。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void BuildTransport();
  /***************************************************************************
    函数名称：RefreshTransport
    功    能：更新传输的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void RefreshTransport();
  /***************************************************************************
    函数名称：ToggleSidePanel
    功    能：切换侧面板。
    输入参数：panel：容纳控件的面板。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void ToggleSidePanel(SidePanel panel);
  /***************************************************************************
    函数名称：HoverHand
    功    能：悬停手牌。
    输入参数：world：世界坐标。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void HoverHand(const cocos2d::Vec2& world);
  /***************************************************************************
    函数名称：SetTimelinePosition
    功    能：设置时间线位置。
    输入参数：world：世界坐标。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetTimelinePosition(const cocos2d::Vec2& world);
  /***************************************************************************
    函数名称：Navigate
    功    能：导航至回放玩家。
    输入参数：change：本次变化。
    返 回 值：无。
    说    明：由 ReplayPlayer 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void Navigate(const std::function<void()>& change);

  ReplayController controller_;
  std::function<void()> on_close_;
  cocos2d::Node* body_ = nullptr;
  cocos2d::DrawNode* progress_ = nullptr;
  cocos2d::Label* frame_label_ = nullptr;
  FlatButton* first_ = nullptr;
  FlatButton* previous_round_ = nullptr;
  FlatButton* previous_step_ = nullptr;
  FlatButton* play_ = nullptr;
  FlatButton* next_step_ = nullptr;
  FlatButton* next_round_ = nullptr;
  FlatButton* last_ = nullptr;
  std::array<FlatButton*, 3> speed_buttons_{};
  std::vector<CardView*> hand_;
  std::optional<std::size_t> hovered_card_;
  SidePanel side_panel_ = SidePanel::None;
  std::size_t hand_page_ = 0;
  std::size_t enemy_page_ = 0;
  std::size_t event_page_ = 0;
  std::size_t status_page_ = 0;
  std::optional<int> timeline_touch_;
  bool closed_ = false;
  bool esc_held_ = false;
};

}  // namespace cocosthespire
