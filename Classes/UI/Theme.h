/***************************************************************************
  文件名称：Theme.h
  功    能：提供界面颜色、文字和控件样式。
  调用关系：BattleScene、BossTestScene、CardLibraryScene 引用本文件的声明，
            主要使用 GameTypes 中的声明。
  说    明：具体实现位于 Theme.cpp，调用方通过本文件使用界面控件接口。
 ***************************************************************************/
// 统一视觉规范：配色、字体、圆角绘制、按钮、背景
#ifndef COCOSTHESPIRE_UI_THEME_H_
#define COCOSTHESPIRE_UI_THEME_H_

#include <functional>
#include <string>

#include "cocos2d.h"
#include "Common/GameTypes.h"

namespace cocosthespire {
namespace theme {

extern const char* const kFontName;
extern const char* const kCardFont;

extern const cocos2d::Color3B kText;
extern const cocos2d::Color3B kTextDim;
extern const cocos2d::Color3B kGold;
extern const cocos2d::Color3B kHp;
extern const cocos2d::Color3B kBlock;
extern const cocos2d::Color3B kPoison;
extern const cocos2d::Color3B kDisabled;
extern const cocos2d::Color3B kAttackColor;
extern const cocos2d::Color3B kSkillColor;
extern const cocos2d::Color3B kPowerColor;
extern const cocos2d::Color3B kSurface;
extern const cocos2d::Color3B kOutline;

extern const cocos2d::Color4F kPanelFill;
extern const cocos2d::Color4F kPanelBorder;
extern const cocos2d::Color4F kPanelFillLight;

/***************************************************************************
  函数名称：FitLabelToBox
  功    能：将标签缩放到给定矩形范围内。
  输入参数：label：待更新的标签；width：宽度；height：高度。
  返 回 值：无。
  说    明：根据可用宽度和高度调整显示比例。
 ***************************************************************************/
void FitLabelToBox(cocos2d::Label* label, float width, float height);
/***************************************************************************
  函数名称：MakeCardLabel
  功    能：构造牌标签。
  输入参数：text：待处理的文本；size：本次处理的大小；color：显示颜色，默认为 kText。
  返 回 值：cocos2d标签指针。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
cocos2d::Label* MakeCardLabel(const std::string& text, float size,
                              const cocos2d::Color3B& color = kText);
/***************************************************************************
  函数名称：MakeLabel
  功    能：计算cocos2d标签中的构造标签。
  输入参数：text：待处理的文本；size：本次处理的大小；color：显示颜色，默认为 kText。
  返 回 值：cocos2d标签指针。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
cocos2d::Label* MakeLabel(const std::string& text, float size,
                          const cocos2d::Color3B& color = kText);
/***************************************************************************
  函数名称：MakeWrappedLabel
  功    能：构造换行标签。
  输入参数：text：待处理的文本；size：本次处理的大小；width：宽度；color：显示颜色，默认为 kText。
  返 回 值：cocos2d标签指针。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
cocos2d::Label* MakeWrappedLabel(const std::string& text, float size,
                                 float width,
                                 const cocos2d::Color3B& color = kText);
/***************************************************************************
  函数名称：SetLabelColor
  功    能：设置标签颜色。
  输入参数：label：待更新的标签；color：显示颜色。
  返 回 值：无。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
void SetLabelColor(cocos2d::Label* label, const cocos2d::Color3B& color);

/***************************************************************************
  函数名称：ToColor4F
  功    能：转为颜色4F。
  输入参数：color：显示颜色；alpha：数值参数，默认为 1.0f。
  返 回 值：cocos2d颜色4F。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
cocos2d::Color4F ToColor4F(const cocos2d::Color3B& color, float alpha = 1.0f);
/***************************************************************************
  函数名称：LerpColor
  功    能：取得插值颜色。
  输入参数：a：cocos2d颜色3B参数 a；b：cocos2d颜色3B参数 b；t：数值参数。
  返 回 值：cocos2d颜色3B。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
cocos2d::Color3B LerpColor(const cocos2d::Color3B& a, const cocos2d::Color3B& b,
                           float t);

/***************************************************************************
  函数名称：FillRoundRect
  功    能：填充轮次矩形。
  输入参数：node：当前章节的房间编号；rect：目标矩形；radius：半径；color：显示颜色。
  返 回 值：无。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
void FillRoundRect(cocos2d::DrawNode* node, const cocos2d::Rect& rect,
                   float radius, const cocos2d::Color4F& color);
/***************************************************************************
  函数名称：StrokeRoundRect
  功    能：描边轮次矩形。
  输入参数：node：当前章节的房间编号；rect：目标矩形；radius：半径；color：显示颜色；width：宽度。
  返 回 值：无。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
void StrokeRoundRect(cocos2d::DrawNode* node, const cocos2d::Rect& rect,
                     float radius, const cocos2d::Color4F& color, float width);
/***************************************************************************
  函数名称：DrawPanel
  功    能：抽牌面板。
  输入参数：node：当前章节的房间编号；rect：目标矩形；radius：半径；fill：填充颜色；
            border：cocos2d颜色4F参数。
  返 回 值：无。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
void DrawPanel(cocos2d::DrawNode* node, const cocos2d::Rect& rect, float radius,
               const cocos2d::Color4F& fill, const cocos2d::Color4F& border);

/***************************************************************************
  函数名称：CardColor
  功    能：取得牌颜色。
  输入参数：type：要处理的类别。
  返 回 值：cocos2d颜色3B。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
cocos2d::Color3B CardColor(CardType type);
/***************************************************************************
  函数名称：CardRarityColor
  功    能：取得牌稀有度颜色。
  输入参数：rarity：稀有度。
  返 回 值：cocos2d颜色3B。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
cocos2d::Color3B CardRarityColor(CardRarity rarity);

/***************************************************************************
  函数名称：AddBackground
  功    能：添加后台。
  输入参数：parent：容纳控件的父节点。
  返 回 值：无。
  说    明：用于界面控件中的提供界面颜色、文字和控件样式。
 ***************************************************************************/
void AddBackground(cocos2d::Node* parent);

}  // namespace theme

/***************************************************************************
  类型名称：FlatButton
  功    能：保存扁平按钮相关的本地矩形、处理点击、处理禁用点击。
  说    明：继承 cocos2d::Node，实现 Create、SetText、SetOnClick。
 ***************************************************************************/
class FlatButton : public cocos2d::Node {
 public:
  /***************************************************************************
    函数名称：Create
    功    能：创建扁平按钮。
    输入参数：text：待处理的文本；size：本次处理的大小；on_click：点击时调用的回调。
    返 回 值：创建的扁平按钮节点指针。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static FlatButton* Create(const std::string& text, const cocos2d::Size& size,
                            const std::function<void()>& on_click);

  /***************************************************************************
    函数名称：SetText
    功    能：设置文本。
    输入参数：text：待处理的文本。
    返 回 值：无。
    说    明：由 FlatButton 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetText(const std::string& text);
  /***************************************************************************
    函数名称：SetOnClick
    功    能：设置处理点击。
    输入参数：callback：操作完成时调用的回调。
    返 回 值：无。
    说    明：由 FlatButton 提供，使用当前实例的状态。
   ***************************************************************************/
  void SetOnClick(const std::function<void()>& callback) {
    on_click_ = callback;
  }
  /***************************************************************************
    函数名称：SetEnabled
    功    能：设置启用。
    输入参数：enabled：是否启用。
    返 回 值：无。
    说    明：由 FlatButton 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetEnabled(bool enabled);
  /***************************************************************************
    函数名称：IsEnabled
    功    能：计算标志中的读取启用。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 enabled_。
   ***************************************************************************/
  bool IsEnabled() const { return enabled_; }
  /***************************************************************************
    函数名称：SetAccent
    功    能：设置强调。
    输入参数：accent：是否强调。
    返 回 值：无。
    说    明：由 FlatButton 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetAccent(bool accent);
  /***************************************************************************
    函数名称：SetFontSize
    功    能：设置字体尺寸。
    输入参数：size：本次处理的大小。
    返 回 值：无。
    说    明：由 FlatButton 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetFontSize(float size);
  /***************************************************************************
    函数名称：SetGothicMenuStyle
    功    能：设置哥特式菜单样式。
    输入参数：caption：字符串参数，默认为 ""。
    返 回 值：无。
    说    明：由 FlatButton 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetGothicMenuStyle(const std::string& caption = "");
  /***************************************************************************
    函数名称：SetOnDisabledClick
    功    能：设置处理禁用点击。
    输入参数：callback：操作完成时调用的回调。
    返 回 值：无。
    说    明：由 FlatButton 提供，使用当前实例的状态。
   ***************************************************************************/
  void SetOnDisabledClick(const std::function<void()>& callback) {
    on_disabled_click_ = callback;
  }

  /***************************************************************************
    函数名称：onEnter
    功    能：进入场景树时处理扁平按钮的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由 Cocos2d-x 在节点进入场景树时调用。
   ***************************************************************************/
  void onEnter() override;
  /***************************************************************************
    函数名称：onExit
    功    能：离开场景树时处理扁平按钮的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由 Cocos2d-x 在节点退出场景树时调用。
   ***************************************************************************/
  void onExit() override;

 private:
  /***************************************************************************
    函数名称：Init
    功    能：初始化扁平按钮的界面节点和交互状态。
    输入参数：text：待处理的文本；size：本次处理的大小；on_click：点击时调用的回调。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：查询 FlatButton 当前保存的数据。
   ***************************************************************************/
  bool Init(const std::string& text, const cocos2d::Size& size,
            const std::function<void()>& on_click);
  /***************************************************************************
    函数名称：Redraw
    功    能：重新绘制扁平按钮。
    输入参数：无。
    返 回 值：无。
    说    明：由 FlatButton 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void Redraw();
  /***************************************************************************
    函数名称：HitTest
    功    能：命中测试。
    输入参数：world_point：世界坐标系中的位置。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 FlatButton 当前保存的数据。
   ***************************************************************************/
  bool HitTest(const cocos2d::Vec2& world_point) const;

  cocos2d::Sprite* background_ = nullptr;
  cocos2d::Label* label_ = nullptr;
  cocos2d::Rect local_rect_;
  std::function<void()> on_click_;
  std::function<void()> on_disabled_click_;
  cocos2d::EventListenerTouchOneByOne* touch_listener_ = nullptr;
  cocos2d::EventListenerMouse* mouse_listener_ = nullptr;
  bool enabled_ = true;
  bool hovered_ = false;
  bool pressed_ = false;
  bool accent_ = false;
  bool gothic_menu_ = false;
  cocos2d::Sprite* highlight_ = nullptr;
  cocos2d::Label* caption_ = nullptr;
  float font_size_ = 22.0f;
};

/// 创建统一的背景音乐开关按钮，并挂到指定父节点。
/***************************************************************************
  函数名称：CreateMusicToggleButton
  功    能：创建音乐切换按钮。
  输入参数：parent：容纳控件的父节点；position：目标位置；size：本次处理的大小，
            默认为 cocos2d::Size(150.0f, 44.0f)。
  返 回 值：创建的音乐切换按钮节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
FlatButton* CreateMusicToggleButton(
    cocos2d::Node* parent, const cocos2d::Vec2& position,
    const cocos2d::Size& size = cocos2d::Size(150.0f, 44.0f));

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_THEME_H_
