#include "UI/BattleLogView.h"

#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kPanelWidth = 330.0f;
constexpr float kPanelHeight = 392.0f;
constexpr int kMaxLines = 14;

}  // namespace

BattleLogView* BattleLogView::Create()
{
    auto* view = new (std::nothrow) BattleLogView();
    if (view != nullptr && view->Init())
    {
        view->autorelease();
        return view;
    }
    CC_SAFE_DELETE(view);
    return nullptr;
}

bool BattleLogView::Init()
{
    if (!Node::init())
    {
        return false;
    }
    setContentSize(Size(kPanelWidth, kPanelHeight));
    setAnchorPoint(Vec2(0.0f, 0.0f));

    panel_ = DrawNode::create();
    addChild(panel_);
    const Rect rect(0, 0, kPanelWidth, kPanelHeight);
    theme::DrawPanel(panel_, rect, 10.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.96f),
                     theme::ToColor4F(Color3B(64, 70, 92)));

    title_ = theme::MakeLabel("战斗日志", 15.0f, theme::kTextDim);
    title_->setAnchorPoint(Vec2(0, 0.5f));
    title_->setPosition(16.0f, kPanelHeight - 22.0f);
    addChild(title_, 2);

    line_container_ = Node::create();
    addChild(line_container_, 2);
    return true;
}

void BattleLogView::AddLine(const std::string& text, const Color3B& color)
{
    lines_.emplace_back(text, color);
    if (static_cast<int>(lines_.size()) > kMaxLines)
    {
        lines_.erase(lines_.begin());
    }
    Rebuild();
}

void BattleLogView::Clear()
{
    lines_.clear();
    Rebuild();
}

void BattleLogView::Rebuild()
{
    line_container_->removeAllChildren();
    float y = kPanelHeight - 52.0f;
    for (const auto& line : lines_)
    {
        auto* label = theme::MakeWrappedLabel(line.first, 12.0f, kPanelWidth - 32.0f, line.second);
        label->setAnchorPoint(Vec2(0, 1));
        label->setPosition(16.0f, y);
        line_container_->addChild(label);
        y -= label->getContentSize().height + 6.0f;
        if (y < 10.0f)
        {
            break;
        }
    }
}

void BattleLogView::Toggle()
{
    open_ = !open_;
    stopAllActions();
    runAction(MoveBy::create(0.18f, Vec2(open_ ? -kPanelWidth : kPanelWidth, 0.0f)));
}

}  // namespace cocosthespire
