#include "Common/Constants.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>
#include <unordered_map>

#include "Audio/MusicManager.h"
#include "Common/AdventureSave.h"
#include "Common/GameSession.h"
#include "Common/RelicInfo.h"
#include "Common/SceneRouter.h"
#include "Content/CardCatalog.h"
#include "Content/CardDescriptions.h"
#include "Content/Events/EventCatalog.h"
#include "Content/Potions/PotionCatalog.h"
#include "Content/Relics/RelicPool.h"
#include "Scenes/Scenes.h"
#include "UI/CardView.h"
#include "UI/HealthBar.h"
#include "UI/RelicBar.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kNodeRadius = 21.0f;
constexpr float kEventOptionWidth = 540.0f;
constexpr float kEventOptionLabelWidth = 516.0f;

const char* NodeGlyph(NodeType type)
{
    switch (type)
    {
        case NodeType::kBattle:
            return "战";
        case NodeType::kElite:
            return "精";
        case NodeType::kRest:
            return "火";
        case NodeType::kTreasure:
            return "宝";
        case NodeType::kBoss:
            return "首";
        case NodeType::kShop:
            return "商";
        case NodeType::kEvent:
            return "事";
        case NodeType::kDragon:
            return "龙";
    }
    return "?";
}

Color3B NodeColor(NodeType type)
{
    switch (type)
    {
        case NodeType::kBattle:
            return Color3B(126, 82, 82);
        case NodeType::kElite:
            return Color3B(150, 104, 58);
        case NodeType::kRest:
            return Color3B(74, 118, 88);
        case NodeType::kTreasure:
            return Color3B(138, 116, 52);
        case NodeType::kBoss:
            return Color3B(126, 54, 70);
        case NodeType::kShop:
            return Color3B(64, 112, 138);
        case NodeType::kEvent:
            return Color3B(104, 78, 140);
        case NodeType::kDragon:
            return Color3B(150, 52, 64);
    }
    return Color3B(90, 96, 112);
}

std::string EntryName(const cts::battle::DeckEntry& entry)
{
    return ToCardViewData(GameSession::BuildCardData(entry)).ListLabel();
}

std::string EntryDescription(const cts::battle::DeckEntry& entry)
{
    return cts::content::DescribeCard(entry);
}

class MapLayer : public Layer
{
public:
    static MapLayer* Create()
    {
        auto* layer = new (std::nothrow) MapLayer();
        if (layer != nullptr && layer->init())
        {
            layer->autorelease();
            return layer;
        }
        CC_SAFE_DELETE(layer);
        return nullptr;
    }

    bool init() override
    {
        if (!Layer::init())
        {
            return false;
        }
        theme::AddBackground(this);
        MusicManager::Get().PlayMap();
        BuildHeader();
        // 地图内容高于屏幕，放进裁剪容器里上下滚动（类似原版地图）。
        auto* stencil = DrawNode::create();
        stencil->drawSolidRect(Vec2(0, 70), Vec2(kDesignWidth, 624), Color4F(1, 1, 1, 1));
        auto* clip = ClippingNode::create(stencil);
        clip->setAlphaThreshold(0.05f);
        addChild(clip, 5);
        map_content_ = Node::create();
        map_content_->setPosition(0, 70.0f);
        clip->addChild(map_content_);

        auto* drag = EventListenerTouchOneByOne::create();
        drag->setSwallowTouches(false);
        drag->onTouchBegan = [this](Touch* touch, Event*) {
            scroll_dragging_ = true;
            last_touch_y_ = touch->getLocation().y;
            return true;
        };
        drag->onTouchMoved = [this](Touch* touch, Event*) {
            if (!scroll_dragging_)
            {
                return;
            }
            const float y = touch->getLocation().y;
            SetScroll(scroll_ + (y - last_touch_y_));
            last_touch_y_ = y;
        };
        drag->onTouchEnded = [this](Touch*, Event*) { scroll_dragging_ = false; };
        drag->onTouchCancelled = [this](Touch*, Event*) { scroll_dragging_ = false; };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(drag, this);

        auto* wheel = EventListenerMouse::create();
        wheel->onMouseScroll = [this](Event* event) {
            auto* mouse = dynamic_cast<EventMouse*>(event);
            if (mouse != nullptr && deck_panel_ == nullptr && modal_ == nullptr)
            {
                SetScroll(scroll_ + mouse->getScrollY() * 40.0f);
            }
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(wheel, this);

        auto* debug_keys = EventListenerKeyboard::create();
        debug_keys->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
            if (code == EventKeyboard::KeyCode::KEY_2)
            {
                // 小键盘 2：调试进入下一层。GLFW 把数字小键盘映射到普通数字键。
                if (modal_ == nullptr && deck_panel_ == nullptr)
                {
                    DebugNextFloor();
                }
            }
            else if (code == EventKeyboard::KeyCode::KEY_3)
            {
                // 小键盘 3：调试金币。
                if (GameSession::Get().DebugAddGold(999))
                {
                    RefreshHeader();
                    Toast::Show(this, "金币 +999");
                }
            }
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(debug_keys, this);

        auto* scroll_hint = theme::MakeLabel("拖动地图或滚轮上下滚动", 13.0f, theme::kTextDim);
        scroll_hint->setPosition(kDesignWidth * 0.5f, 38.0f);
        addChild(scroll_hint, 21);

        potion_button_ = FlatButton::Create("药水", Size(130, 40), [this]() { ShowPotionModal(); });
        potion_button_->setPosition(90.0f, 38.0f);
        addChild(potion_button_, 21);
        RefreshPotionButton();

        seed_label_ = theme::MakeLabel("", 13.0f, theme::kTextDim);
        seed_label_->setAnchorPoint(Vec2(0, 0.5f));
        seed_label_->setPosition(170.0f, 38.0f);
        addChild(seed_label_, 21);

        BuildMap();
        RefreshHeader();
        const auto* event = GameSession::Get().current_event();
        if (event != nullptr && GameSession::Get().current_node_type() == NodeType::kEvent)
        {
            if (event->phase == cts::content::EventPhase::Rematch ||
                event->phase == cts::content::EventPhase::Choosing ||
                event->phase == cts::content::EventPhase::Chosen)
            {
                ShowEventModal();
            }
            else if (event->phase == cts::content::EventPhase::Done &&
                     !GameSession::Get().EventCardOffer(0).empty())
            {
                ShowNextEventCardOffer(0);
            }
        }
        // 回到地图即是一个稳定存档点：此时没有进行中的战斗或待确认奖励。
        GameSession::Get().SaveGame(SaveFilePath());
        return true;
    }

private:
    Node* BeginModal(const std::string& title, float height)
    {
        CloseModal();
        modal_options_.clear();
        modal_ = Node::create();
        modal_->setLocalZOrder(60);
        auto* veil = DrawNode::create();
        veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.6f));
        modal_->addChild(veil);
        // 弹窗选项直接在图层坐标系里按绘制矩形判定，避免按钮自身坐标变换造成的
        // “光标在选项上、点击却落到别处”的问题。
        auto* swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [](Touch*, Event*) { return true; };
        swallow->onTouchEnded = [this](Touch* touch, Event*) {
            const Vec2 point = convertTouchToNodeSpace(touch);
            for (const auto& option : modal_options_)
            {
                if (option.rect.containsPoint(point))
                {
                    std::function<void()> callback = option.callback;
                    callback();
                    return;
                }
            }
        };
        modal_->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

        const float width = 620.0f;
        const Rect rect(kDesignWidth * 0.5f - width * 0.5f, kDesignHeight * 0.5f - height * 0.5f,
                        width, height);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, rect, 12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                         theme::ToColor4F(theme::kGold, 0.6f));
        modal_->addChild(panel);
        auto* label = theme::MakeLabel(title, 22.0f);
        label->setPosition(rect.getMidX(), rect.getMaxY() - 36.0f);
        modal_->addChild(label);
        addChild(modal_, 60);
        return modal_;
    }

    // 在按钮自己的点击回调里直接 removeFromParent 会把按钮连同父节点一起销毁，
    // 回调返回后触摸监听继续访问已释放的对象就会闪退；推迟到下一帧再移除。
    void DeferRemove(Node* node)
    {
        if (node == nullptr)
        {
            return;
        }
        node->retain();
        node->runAction(Sequence::create(
            DelayTime::create(0.0f),
            CallFunc::create([node]() {
                node->removeFromParent();
                node->release();
            }),
            nullptr));
    }

    struct ModalOption
    {
        Rect rect;
        std::function<void()> callback;
    };

    void AddModalOption(float center_y, const std::string& text,
                        const std::function<void()>& callback, bool accent = false,
                        const std::string& description = "")
    {
        const float width = 480.0f;
        const float height = description.empty() ? 54.0f : 62.0f;
        const Rect rect(kDesignWidth * 0.5f - width * 0.5f, center_y - height * 0.5f, width,
                        height);
        auto* background = DrawNode::create();
        theme::DrawPanel(background, rect, 8.0f,
                         accent ? theme::ToColor4F(theme::kGold) : theme::kPanelFillLight,
                         theme::ToColor4F(accent ? Color3B(255, 226, 150) : theme::kGold, 0.8f));
        modal_->addChild(background);
        auto* label =
            theme::MakeLabel(text, 20.0f, accent ? Color3B(20, 22, 30) : theme::kText);
        if (label->getContentSize().width > width - 24.0f)
        {
            label->setScale((width - 24.0f) / label->getContentSize().width);
        }
        label->setPosition(rect.getMidX(), description.empty() ? center_y : center_y + 14.0f);
        modal_->addChild(label);
        if (!description.empty())
        {
            auto* desc_label =
                theme::MakeWrappedLabel(description, 12.0f, width - 24.0f, theme::kTextDim);
            desc_label->setAnchorPoint(Vec2(0.5f, 0.5f));
            if (desc_label->getContentSize().height > 28.0f)
            {
                desc_label->setScale(28.0f / desc_label->getContentSize().height);
            }
            desc_label->setPosition(rect.getMidX(), center_y - 12.0f);
            modal_->addChild(desc_label);
        }
        modal_options_.push_back({rect, callback});
    }

    void CloseModal()
    {
        if (modal_ != nullptr)
        {
            modal_options_.clear();
            DeferRemove(modal_);
            modal_ = nullptr;
        }
        shop_gold_label_ = nullptr;
    }

    void FinishNode()
    {
        CloseModal();
        MusicManager::Get().PlayMap();
        RefreshHeader();
        BuildMap();
    }

    void ShowChestModal()
    {
        auto& session = GameSession::Get();
        const auto offer = session.OpenRelics();
        if (!offer || offer->slots.empty())
        {
            if (offer)
            {
                session.ChooseRelic(std::nullopt);
            }
            FinishNode();
            return;
        }
        const int count = static_cast<int>(offer->slots.size());
        const float height = 190.0f + count * 86.0f;
        BeginModal("宝箱：选择一件遗物", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        for (int i = 0; i < count; ++i)
        {
            const auto& slot = offer->slots[static_cast<std::size_t>(i)];
            const std::string name = RelicName(slot.id);
            const std::string desc = RelicDescription(name);
            AddModalOption(top - 104.0f - i * 86.0f, name,
                           [this, i]() {
                               if (GameSession::Get().ChooseRelic(static_cast<std::size_t>(i)))
                               {
                                   FinishNode();
                               }
                               else
                               {
                                   Toast::Show(this, "领取遗物失败");
                               }
                           },
                           false, desc);
        }
        AddModalOption(top - 104.0f - count * 86.0f, "放弃这件遗物", [this]() {
            if (GameSession::Get().ChooseRelic(std::nullopt))
            {
                FinishNode();
            }
            else
            {
                Toast::Show(this, "放弃遗物失败");
            }
        });
    }

    void ShowShopModal()
    {
        MusicManager::Get().PlayShop();
        auto& session = GameSession::Get();
        RefreshHeader();
        const float height = 560.0f;
        BeginModal("商店", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;

        int cards = 0;
        int potions = 0;
        if (const auto stock = session.OpenShopStock())
        {
            for (const auto& slot : stock->cards)
            {
                if (!slot.sold)
                {
                    ++cards;
                }
            }
            for (const auto& slot : stock->potions)
            {
                if (!slot.sold)
                {
                    ++potions;
                }
            }
        }
        int relics = 0;
        if (const auto offer = session.OpenRelics())
        {
            for (const auto& slot : offer->slots)
            {
                if (!slot.taken)
                {
                    ++relics;
                }
            }
        }

        shop_gold_label_ = theme::MakeLabel("当前金币 " + std::to_string(session.gold()), 14.0f,
                                             theme::kTextDim);
        shop_gold_label_->setPosition(kDesignWidth * 0.5f, top - 66.0f);
        modal_->addChild(shop_gold_label_);

        float y = top - 116.0f;
        AddModalOption(y, "卡牌  " + std::to_string(cards) + " 件在售",
                       [this]() { ShowShopCards(); }, false, "购买角色牌与无色牌");
        y -= 80.0f;
        AddModalOption(y, "遗物  " + std::to_string(relics) + " 件在售",
                       [this]() { ShowShopRelics(); }, false, "购买本店遗物");
        y -= 80.0f;
        AddModalOption(y, "药水  " + std::to_string(potions) + " 瓶在售",
                       [this]() { ShowShopPotions(); }, false, "购买药水");
        y -= 80.0f;
        const auto price = session.ShopRemovalPrice();
        AddModalOption(y,
                       price ? ("删牌服务  " + std::to_string(*price) + " 金币")
                             : std::string("删牌服务  已使用"),
                       [this]() { ShowShopRemoval(); }, false, "从永久牌组中移除一张牌");
        y -= 80.0f;
        AddModalOption(y, "离开商店", [this]() { FinishNode(); }, true);
    }

    void ShowShopCards()
    {
        auto& session = GameSession::Get();
        const auto stock = session.OpenShopStock();
        const float height = 620.0f;
        BeginModal("商店 · 卡牌", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        if (!stock || stock->cards.empty())
        {
            AddModalOption(top - 120.0f, "本店暂时没有卡牌", []() {});
            AddModalOption(top - 200.0f, "返回商店", [this]() { ShowShopModal(); }, true);
            return;
        }
        float y = top - 100.0f;
        for (std::size_t i = 0; i < stock->cards.size(); ++i)
        {
            const auto& slot = stock->cards[i];
            std::string name = EntryName(slot.card);
            if (slot.sold)
            {
                name += "  [已售出]";
            }
            else
            {
                name += "   " + std::to_string(slot.price) + " 金币";
            }
            const std::string desc = slot.sold ? std::string("已售出") : EntryDescription(slot.card);
            const bool sold = slot.sold;
            AddModalOption(y, name,
                           [this, i, sold]() {
                               if (sold)
                               {
                                   Toast::Show(this, "这件商品已经售出");
                                   return;
                               }
                               if (GameSession::Get().BuyShopCard(i))
                               {
                                   RefreshHeader();
                                   ShowShopCards();
                               }
                               else
                               {
                                   Toast::Show(this, "金币不足或无法购买");
                               }
                           },
                           false, desc);
            y -= 74.0f;
        }
        AddModalOption(y - 10.0f, "返回商店", [this]() { ShowShopModal(); }, true);
    }

    void ShowShopRelics()
    {
        auto& session = GameSession::Get();
        const auto offer = session.OpenRelics();
        if (!offer || offer->slots.empty())
        {
            BeginModal("商店 · 遗物", 340.0f);
            AddModalOption(480.0f, "本店遗物已售罄", []() {});
            AddModalOption(400.0f, "返回商店", [this]() { ShowShopModal(); }, true);
            return;
        }
        const int count = static_cast<int>(offer->slots.size());
        const float height = 190.0f + count * 84.0f;
        BeginModal("商店 · 遗物", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 100.0f;
        for (int i = 0; i < count; ++i)
        {
            const auto& slot = offer->slots[static_cast<std::size_t>(i)];
            const std::string relic_name = RelicName(slot.id);
            std::string name = relic_name;
            if (slot.taken)
            {
                name += "  [已售出]";
            }
            else
            {
                name += "   " + std::to_string(slot.Price(session.ShopMember())) + " 金币";
            }
            const bool taken = slot.taken;
            AddModalOption(y, name,
                           [this, i, taken]() {
                               if (taken)
                               {
                                   Toast::Show(this, "这件遗物已经售出");
                                   return;
                               }
                               if (GameSession::Get().ChooseRelic(static_cast<std::size_t>(i)))
                               {
                                   RefreshHeader();
                                   ShowShopRelics();
                               }
                               else
                               {
                                   Toast::Show(this, "金币不足或无法购买");
                               }
                           },
                           false, RelicDescription(relic_name));
            y -= 84.0f;
        }
        AddModalOption(y - 10.0f, "返回商店", [this]() { ShowShopModal(); }, true);
    }

    void ShowShopPotions()
    {
        auto& session = GameSession::Get();
        const auto stock = session.OpenShopStock();
        if (!stock || stock->potions.empty())
        {
            BeginModal("商店 · 药水", 340.0f);
            AddModalOption(480.0f, "本店药水已售罄", []() {});
            AddModalOption(400.0f, "返回商店", [this]() { ShowShopModal(); }, true);
            return;
        }
        const int count = static_cast<int>(stock->potions.size());
        const float height = 250.0f + count * 84.0f;
        BeginModal("商店 · 药水", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        auto* held = theme::MakeLabel(
            "药水栏 " + std::to_string(session.held_potions().size()) + " / " +
                std::to_string(session.potion_capacity()),
            14.0f, theme::kTextDim);
        held->setPosition(kDesignWidth * 0.5f, top - 66.0f);
        modal_->addChild(held);
        float y = top - 116.0f;
        for (int i = 0; i < count; ++i)
        {
            const auto& slot = stock->potions[static_cast<std::size_t>(i)];
            const auto* potion = cts::content::FindPotionInfo(slot.potion);
            std::string name = potion == nullptr ? "未知药水" : std::string(potion->name);
            if (slot.sold)
            {
                name += "  [已售出]";
            }
            else
            {
                name += "   " + std::to_string(slot.price) + " 金币";
            }
            const std::string desc = potion == nullptr ? std::string() : std::string(potion->effect);
            const bool sold = slot.sold;
            AddModalOption(y, name,
                           [this, i, sold]() {
                               if (sold)
                               {
                                   Toast::Show(this, "这瓶药水已经售出");
                                   return;
                               }
                               auto& current = GameSession::Get();
                               const auto held_now = current.held_potions();
                               if (held_now.size() < static_cast<std::size_t>(current.potion_capacity()))
                               {
                                   if (current.BuyShopPotion(static_cast<std::size_t>(i)))
                                   {
                                       RefreshHeader();
                                       ShowShopPotions();
                                   }
                                   else
                                   {
                                       Toast::Show(this, "无法购买这瓶药水");
                                   }
                               }
                               else
                               {
                                   ShowShopPotionReplace(i);
                               }
                           },
                           false, desc);
            y -= 84.0f;
        }
        AddModalOption(y - 10.0f, "返回商店", [this]() { ShowShopModal(); }, true);
    }

    void RefreshPotionButton()
    {
        if (potion_button_ == nullptr)
        {
            return;
        }
        auto& session = GameSession::Get();
        potion_button_->SetText("药水 " + std::to_string(session.held_potions().size()) + "/" +
                                std::to_string(session.potion_capacity()));
    }

    void ShowPotionModal()
    {
        auto& session = GameSession::Get();
        const auto held = session.held_potions();
        const int count = static_cast<int>(held.size());
        const float height = 190.0f + std::max(1, count) * 82.0f;
        BeginModal("药水栏 " + std::to_string(held.size()) + " / " +
                       std::to_string(session.potion_capacity()),
                   height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 100.0f;
        if (held.empty())
        {
            AddModalOption(y, "没有药水", []() {});
            // 空栏提示也要占一行，否则会与下方「关闭」按钮的点击区域重叠。
            y -= 82.0f;
        }
        for (int i = 0; i < count; ++i)
        {
            const auto id = held[static_cast<std::size_t>(i)];
            const auto* info = cts::content::FindPotionInfo(id);
            const std::string name = info == nullptr ? "未知药水" : std::string(info->name);
            const bool outside = info != nullptr &&
                (info->outsideBattleHeal > 0 || info->outsideBattleHealPercent > 0);
            std::string desc = info == nullptr ? std::string() : std::string(info->effect);
            if (!outside)
            {
                desc += "（仅战斗内可用）";
            }
            AddModalOption(y, name,
                           [this, i, outside]() {
                               if (!outside)
                               {
                                   Toast::Show(this, "这瓶药水只能在战斗内使用");
                                   return;
                               }
                               if (GameSession::Get().UsePotionOutsideBattle(
                                       static_cast<std::size_t>(i)))
                               {
                                   Toast::Show(this, "已使用药水");
                                   RefreshHeader();
                                   RefreshPotionButton();
                                   ShowPotionModal();
                               }
                               else
                               {
                                   Toast::Show(this, "现在无法使用这瓶药水（满血或已阵亡）");
                               }
                           },
                           false, desc);
            y -= 82.0f;
        }
        AddModalOption(y - 10.0f, "关闭", [this]() { CloseModal(); }, true);
    }

    void ShowShopPotionReplace(int shop_slot)
    {
        auto& session = GameSession::Get();
        const auto held = session.held_potions();
        const int count = static_cast<int>(held.size());
        const float height = 190.0f + (count + 1) * 76.0f;
        BeginModal("药水栏已满 · 选择要替换的药水", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 100.0f;
        for (int i = 0; i < count; ++i)
        {
            const auto* potion = cts::content::FindPotionInfo(held[static_cast<std::size_t>(i)]);
            const std::string name = potion == nullptr ? "未知药水" : std::string(potion->name);
            AddModalOption(y, "替换 " + name,
                           [this, shop_slot, i]() {
                               if (GameSession::Get().BuyShopPotion(
                                       static_cast<std::size_t>(shop_slot),
                                       static_cast<std::size_t>(i)))
                               {
                                   RefreshHeader();
                                   ShowShopPotions();
                               }
                               else
                               {
                                   Toast::Show(this, "无法购买这瓶药水");
                               }
                           },
                           false, potion == nullptr ? std::string() : std::string(potion->effect));
            y -= 76.0f;
        }
        AddModalOption(y, "取消", [this]() { ShowShopPotions(); }, true);
    }

    void ShowShopRemoval(int page = 0)
    {
        auto& session = GameSession::Get();
        const auto price = session.ShopRemovalPrice();
        if (!price)
        {
            BeginModal("商店 · 删牌服务", 340.0f);
            AddModalOption(480.0f, "本店删牌服务已使用", []() {});
            AddModalOption(400.0f, "返回商店", [this]() { ShowShopModal(); }, true);
            return;
        }
        const auto* run = session.run();
        if (run == nullptr || run->Resources().Players().empty())
        {
            ShowShopModal();
            return;
        }
        const auto& deck = run->Resources().Players().front().deck;
        std::vector<std::size_t> legal;
        for (std::size_t i = 0; i < deck.size(); ++i)
        {
            if (cts::content::CanRemoveEventCard(deck[i]))
            {
                legal.push_back(i);
            }
        }
        if (legal.empty())
        {
            BeginModal("商店 · 删牌服务", 340.0f);
            AddModalOption(480.0f, "没有可以移除的牌", []() {});
            AddModalOption(400.0f, "返回商店", [this]() { ShowShopModal(); }, true);
            return;
        }
        constexpr int kPageSize = 6;
        const int pages = (static_cast<int>(legal.size()) + kPageSize - 1) / kPageSize;
        page = std::max(0, std::min(page, pages - 1));
        const int count =
            std::min(kPageSize, static_cast<int>(legal.size()) - page * kPageSize);
        const int extra_rows = pages > 1 ? 3 : 1;
        const float height = 230.0f + count * 74.0f + extra_rows * 70.0f;
        BeginModal("商店 · 删牌服务  " + std::to_string(*price) + " 金币", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 100.0f;
        for (int i = 0; i < count; ++i)
        {
            const std::size_t index =
                legal[static_cast<std::size_t>(page * kPageSize + i)];
            const auto& entry = deck[index];
            AddModalOption(y, EntryName(entry),
                           [this, index]() {
                               if (GameSession::Get().RemoveShopCard(index))
                               {
                                   Toast::Show(this, "已移除卡牌");
                                   RefreshHeader();
                                   ShowShopModal();
                               }
                               else
                               {
                                   Toast::Show(this, "金币不足或无法移除");
                               }
                           },
                           false, EntryDescription(entry));
            y -= 74.0f;
        }
        y -= 10.0f;
        if (pages > 1)
        {
            AddModalOption(y, "上一页  (" + std::to_string(page + 1) + " / " +
                                   std::to_string(pages) + ")",
                           [this, page]() { ShowShopRemoval(page - 1); }, false);
            y -= 70.0f;
            AddModalOption(y, "下一页", [this, page]() { ShowShopRemoval(page + 1); }, false);
            y -= 70.0f;
        }
        AddModalOption(y, "返回商店", [this]() { ShowShopModal(); }, true);
    }

    float MeasureEventOptionHeight(const std::string& text) const
    {
        auto* label = theme::MakeWrappedLabel(text, 15.0f, kEventOptionLabelWidth, theme::kText);
        return std::max(44.0f, label->getContentSize().height + 18.0f);
    }

    void AddEventOption(float center_y, float height, const std::string& text,
                        const std::function<void()>& callback)
    {
        const Rect rect(kDesignWidth * 0.5f - kEventOptionWidth * 0.5f, center_y - height * 0.5f,
                        kEventOptionWidth, height);
        auto* background = DrawNode::create();
        theme::DrawPanel(background, rect, 8.0f, theme::kPanelFillLight,
                         theme::ToColor4F(theme::kGold, 0.8f));
        modal_->addChild(background);

        auto* label = theme::MakeWrappedLabel(text, 15.0f, kEventOptionLabelWidth, theme::kText);
        label->setAnchorPoint(Vec2(0.5f, 1.0f));
        label->setPosition(rect.getMidX(), rect.getMaxY() - 8.0f);
        modal_->addChild(label);
        modal_options_.push_back({rect, callback});
    }

    void ShowEventModal()
    {
        auto& session = GameSession::Get();
        const auto* event = session.current_event();
        if (event == nullptr)
        {
            FinishNode();
            return;
        }
        const auto* info = cts::content::FindEvent(event->id);
        if (info == nullptr)
        {
            FinishNode();
            return;
        }
        const int count = static_cast<int>(info->options.size());
        std::vector<float> heights;
        heights.reserve(static_cast<std::size_t>(count));
        float total = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            const float height = MeasureEventOptionHeight(
                std::string(info->options[static_cast<std::size_t>(i)]));
            heights.push_back(height);
            total += height + 10.0f;
        }
        const float height = 156.0f + total;
        BeginModal("事件：" + std::string(info->name), height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 98.0f;
        for (int i = 0; i < count; ++i)
        {
            const float option_height = heights[static_cast<std::size_t>(i)];
            AddEventOption(y - option_height * 0.5f, option_height,
                           std::string(info->options[static_cast<std::size_t>(i)]),
                           [this, i]() { ChooseEventOption(i); });
            y -= option_height + 10.0f;
        }
    }

    void ChooseEventOption(int option)
    {
        auto& session = GameSession::Get();
        if (!session.Vote(static_cast<std::size_t>(option)))
        {
            Toast::Show(this, "这个选项当前不可选择");
            return;
        }
        event_option_ = static_cast<std::size_t>(option);
        event_targets_.clear();
        event_relic_trade_.reset();
        BeginEventResolution();
    }

    void BeginEventResolution()
    {
        auto& session = GameSession::Get();
        const auto* event = session.current_event();
        const auto* run = session.run();
        if (event == nullptr || run == nullptr || run->Resources().Players().empty())
        {
            SceneRouter::GoToMap();
            return;
        }
        const auto& player = run->Resources().Players().front();
        const bool duo = run->Resources().Players().size() == 2;
        const auto rule = cts::content::EventTargetRuleFor(
            event->id, event_option_, event->victoryRound, player, duo);
        if (rule.relicTrade)
        {
            ShowEventRelicPicker();
            return;
        }
        if (rule.deck != cts::content::EventDeckTargetMode::None)
        {
            ShowEventTargetPicker(0);
            return;
        }
        SettleEventAndContinue();
    }

    void SettleEventAndContinue()
    {
        auto& session = GameSession::Get();
        cts::content::EventTargets targets;
        cts::content::EventRelicTargets trade_ins;
        const auto* run = session.run();
        if (run != nullptr && !run->Resources().Players().empty())
        {
            const auto player = run->Resources().Players().front().player;
            if (!event_targets_.empty())
            {
                targets[player] = event_targets_;
            }
            if (event_relic_trade_)
            {
                trade_ins[player] = *event_relic_trade_;
            }
        }
        if (session.SettleEventWithTargets(targets, trade_ins))
        {
            event_targets_.clear();
            event_relic_trade_.reset();
            ShowNextEventCardOffer(0);
            return;
        }
        // 普通/指定战斗选项在投票后仍处于 Chosen；Settle 失败时由 B 的
        // StartEvent 负责校验选项并转入战斗，不在这里自造战斗。
        if (session.BeginBattle())
        {
            event_targets_.clear();
            event_relic_trade_.reset();
            SceneRouter::GoToBattle();
            return;
        }
        Toast::Show(this, "这个选项还需要选择目标，或当前无法结算");
    }

    void ShowEventRelicPicker()
    {
        auto& session = GameSession::Get();
        const auto* run = session.run();
        if (run == nullptr || run->Resources().Players().empty())
        {
            return;
        }
        const auto& player = run->Resources().Players().front();
        std::vector<cts::battle::RelicDefinitionId> relics;
        for (const auto id : player.tradeableRelics)
        {
            if (cts::content::CanTradeInRelic(id))
            {
                relics.push_back(id);
            }
        }
        if (relics.empty())
        {
            Toast::Show(this, "没有可以交换的遗物");
            return;
        }
        const int count = static_cast<int>(relics.size());
        const float height = 190.0f + count * 80.0f;
        BeginModal("事件：选择要交出的遗物", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 100.0f;
        for (int i = 0; i < count; ++i)
        {
            const auto id = relics[static_cast<std::size_t>(i)];
            const std::string relic_name = RelicName(id);
            AddModalOption(y, relic_name,
                           [this, id]() {
                               event_relic_trade_ = id;
                               SettleEventAndContinue();
                           },
                           false, RelicDescription(relic_name));
            y -= 80.0f;
        }
    }

    void ShowEventTargetPicker(int page)
    {
        auto& session = GameSession::Get();
        const auto* event = session.current_event();
        const auto* run = session.run();
        if (event == nullptr || run == nullptr || run->Resources().Players().empty())
        {
            return;
        }
        const auto& player = run->Resources().Players().front();
        const bool duo = run->Resources().Players().size() == 2;
        const auto rule = cts::content::EventTargetRuleFor(
            event->id, event_option_, event->victoryRound, player, duo);
        if (rule.deck == cts::content::EventDeckTargetMode::None)
        {
            SettleEventAndContinue();
            return;
        }
        const auto legal = cts::content::LegalEventDeckTargets(
            event->id, event_option_, event->victoryRound, player, duo);
        event_targets_.erase(
            std::remove_if(event_targets_.begin(), event_targets_.end(),
                           [&legal](std::size_t index) {
                               return std::find(legal.begin(), legal.end(), index) == legal.end();
                           }),
            event_targets_.end());
        const int max_count = std::min<int>(rule.maxCount, static_cast<int>(legal.size()));
        constexpr int kPageSize = 6;
        const int pages =
            std::max(1, (static_cast<int>(legal.size()) + kPageSize - 1) / kPageSize);
        page = std::max(0, std::min(page, pages - 1));
        const int count =
            std::min(kPageSize, static_cast<int>(legal.size()) - page * kPageSize);
        const float height = 640.0f;
        const std::string range = rule.minCount == max_count
                                      ? std::to_string(max_count) + " 张"
                                      : std::to_string(rule.minCount) + "～" +
                                            std::to_string(max_count) + " 张";
        BeginModal("事件：选择 " + range + "牌", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        float y = top - 100.0f;
        for (int i = 0; i < count; ++i)
        {
            const std::size_t index =
                legal[static_cast<std::size_t>(page * kPageSize + i)];
            const auto& entry = player.deck[index];
            std::string text = EntryName(entry);
            if (std::find(event_targets_.begin(), event_targets_.end(), index) !=
                event_targets_.end())
            {
                text += "  [已选]";
            }
            AddModalOption(y, text,
                           [this, index, page]() {
                               const auto it =
                                   std::find(event_targets_.begin(), event_targets_.end(), index);
                               if (it != event_targets_.end())
                               {
                                   event_targets_.erase(it);
                               }
                               else
                               {
                                   auto& current = GameSession::Get();
                                   const auto* ev = current.current_event();
                                   const auto* r = current.run();
                                   if (ev != nullptr && r != nullptr &&
                                       !r->Resources().Players().empty())
                                   {
                                       const auto& p = r->Resources().Players().front();
                                       const auto current_rule =
                                           cts::content::EventTargetRuleFor(
                                               ev->id, event_option_, ev->victoryRound, p,
                                               r->Resources().Players().size() == 2);
                                       if (static_cast<int>(event_targets_.size()) <
                                           current_rule.maxCount)
                                       {
                                           event_targets_.push_back(index);
                                       }
                                       else
                                       {
                                           Toast::Show(this, "最多选择 " +
                                                                 std::to_string(
                                                                     current_rule.maxCount) +
                                                                 " 张");
                                       }
                                   }
                               }
                               ShowEventTargetPicker(page);
                           },
                           false, EntryDescription(entry));
            y -= 62.0f;
        }
        auto* count_label = theme::MakeLabel(
            "已选 " + std::to_string(event_targets_.size()) + " / " +
                std::to_string(max_count) + " 张",
            14.0f, theme::kTextDim);
        count_label->setPosition(kDesignWidth * 0.5f, y - 4.0f);
        modal_->addChild(count_label);

        if (pages > 1)
        {
            auto* prev = FlatButton::Create("上一页", Size(160, 42), [this, page]() {
                ShowEventTargetPicker(page - 1);
            });
            prev->setPosition(kDesignWidth * 0.5f - 110.0f, 190.0f);
            modal_->addChild(prev);
            auto* next = FlatButton::Create("下一页", Size(160, 42), [this, page]() {
                ShowEventTargetPicker(page + 1);
            });
            next->setPosition(kDesignWidth * 0.5f + 110.0f, 190.0f);
            modal_->addChild(next);
            auto* page_label = theme::MakeLabel(
                std::to_string(page + 1) + " / " + std::to_string(pages), 14.0f,
                theme::kTextDim);
            page_label->setPosition(kDesignWidth * 0.5f, 190.0f);
            modal_->addChild(page_label);
        }

        auto* confirm = FlatButton::Create("确认", Size(220, 48), [this]() {
            auto& current = GameSession::Get();
            const auto* ev = current.current_event();
            const auto* r = current.run();
            if (ev == nullptr || r == nullptr || r->Resources().Players().empty())
            {
                return;
            }
            const auto& p = r->Resources().Players().front();
            const auto current_rule = cts::content::EventTargetRuleFor(
                ev->id, event_option_, ev->victoryRound, p,
                r->Resources().Players().size() == 2);
            if (static_cast<int>(event_targets_.size()) < current_rule.minCount)
            {
                Toast::Show(this, "还需要选择 " +
                                      std::to_string(current_rule.minCount -
                                                     static_cast<int>(event_targets_.size())) +
                                      " 张牌");
                return;
            }
            SettleEventAndContinue();
        });
        confirm->SetAccent(true);
        confirm->SetEnabled(static_cast<int>(event_targets_.size()) >= rule.minCount &&
                            static_cast<int>(event_targets_.size()) <= max_count);
        confirm->setPosition(kDesignWidth * 0.5f, 120.0f);
        modal_->addChild(confirm);
    }

    void ShowNextEventCardOffer(int group)
    {
        auto& session = GameSession::Get();
        for (int g = group; g < 4; ++g)
        {
            const auto offer = session.EventCardOffer(static_cast<std::size_t>(g));
            if (!offer.empty())
            {
                ShowEventCardOffer(g, offer);
                return;
            }
        }
        FinishNode();
    }

    void ShowEventCardOffer(int group, const std::vector<cts::battle::DeckEntry>& offer)
    {
        const int count = static_cast<int>(offer.size());
        const float height = 180.0f + count * 80.0f;
        BeginModal("事件选牌（第 " + std::to_string(group + 1) + " 组）", height);
        const float top = kDesignHeight * 0.5f + height * 0.5f;
        for (int i = 0; i < count; ++i)
        {
            const CardData card = GameSession::BuildCardData(offer[static_cast<std::size_t>(i)]);
            AddModalOption(top - 104.0f - i * 80.0f, ToCardViewData(card).ListLabel(),
                           [this, group, i]() {
                               if (GameSession::Get().ChooseEventCard(static_cast<std::size_t>(group),
                                                                      static_cast<std::size_t>(i)))
                               {
                                   ShowNextEventCardOffer(group + 1);
                               }
                               else
                               {
                                   Toast::Show(this, "选择卡牌失败");
                               }
                           },
                           false, card.description);
        }
        AddModalOption(top - 104.0f - count * 80.0f, "跳过这张", [this, group]() {
            if (GameSession::Get().ChooseEventCard(static_cast<std::size_t>(group), std::nullopt))
            {
                ShowNextEventCardOffer(group + 1);
            }
            else
            {
                Toast::Show(this, "跳过卡牌失败");
            }
        });
    }

    void ShowRestModal()
    {
        BeginModal("火堆：选择一项", 360.0f);
        AddModalOption(430.0f, "休息：恢复 25% 最大生命", [this]() {
            auto& session = GameSession::Get();
            const int before = session.hp();
            if (!session.Camp(cts::content::CampAction::Rest))
            {
                Toast::Show(this, "休息失败");
                return;
            }
            Toast::Show(this, "休息：恢复 " + std::to_string(session.hp() - before) + " 点生命");
            FinishNode();
        });
        AddModalOption(360.0f, "升级一张牌", [this]() { ShowDeckPick(true); });
        AddModalOption(290.0f, "删除一张牌", [this]() { ShowDeckPick(false); });
    }

    void ShowDeckPick(bool upgrade, int page = 0)
    {
        auto& session = GameSession::Get();
        std::vector<int> candidates;
        for (int i = 0; i < static_cast<int>(session.deck().size()); ++i)
        {
            const auto& card = session.deck()[static_cast<std::size_t>(i)];
            const battle::DeckEntry entry{
                static_cast<battle::CardDefinitionId>(card.definition_id), card.upgraded};
            if (upgrade)
            {
                if (cts::content::CanUpgradeEventCard(entry) &&
                    cts::content::NextCardUpgrade(entry).has_value())
                {
                    candidates.push_back(i);
                }
            }
            else if (cts::content::CanRemoveEventCard(entry))
            {
                candidates.push_back(i);
            }
        }
        if (candidates.empty())
        {
            Toast::Show(this, upgrade ? "没有可升级的牌" : "没有可删除的牌");
            return;
        }

        const int per_page = 6;
        const int page_count =
            std::max(1, (static_cast<int>(candidates.size()) + per_page - 1) / per_page);
        page = std::max(0, std::min(page, page_count - 1));
        const int start = page * per_page;
        const int shown =
            std::min(per_page, static_cast<int>(candidates.size()) - start);
        const float height =
            150.0f + shown * 62.0f + (page_count > 1 ? 60.0f : 0.0f);
        BeginModal(upgrade ? "选择一张牌升级" : "选择一张牌删除", height);
        for (int k = 0; k < shown; ++k)
        {
            const int index = candidates[static_cast<std::size_t>(start + k)];
            const auto& card = session.deck()[static_cast<std::size_t>(index)];
            const battle::DeckEntry entry{
                static_cast<battle::CardDefinitionId>(card.definition_id), card.upgraded};
            const auto next = upgrade ? cts::content::NextCardUpgrade(entry) : std::nullopt;
            std::string name = ToCardViewData(card).ListLabel();
            if (next) name += "  →  " + EntryName(*next);
            AddModalOption(360.0f + height * 0.5f - 96.0f - k * 62.0f, name,
                           [this, upgrade, index, name]() {
                               auto& s = GameSession::Get();
                               const auto action = upgrade ? cts::content::CampAction::Upgrade
                                                           : cts::content::CampAction::Remove;
                               if (!s.Camp(action, static_cast<std::size_t>(index)))
                               {
                                   Toast::Show(this, "这张牌无法处理");
                                   return;
                               }
                               Toast::Show(this, (upgrade ? "升级：" : "删除：") + name);
                               FinishNode();
                           }, false, next ? EntryDescription(*next) : card.description);
        }

        const float button_y = 360.0f - height * 0.5f + 44.0f;
        auto* cancel = FlatButton::Create("取消", Size(150, 46), [this]() { ShowRestModal(); });
        cancel->setPosition(kDesignWidth * 0.5f, button_y);
        modal_->addChild(cancel);
        if (page_count > 1)
        {
            auto* prev = FlatButton::Create("上一页", Size(150, 46), [this, upgrade, page]() {
                ShowDeckPick(upgrade, page - 1);
            });
            prev->SetEnabled(page > 0);
            prev->setPosition(kDesignWidth * 0.5f - 180.0f, button_y);
            modal_->addChild(prev);

            auto* next = FlatButton::Create("下一页", Size(150, 46), [this, upgrade, page]() {
                ShowDeckPick(upgrade, page + 1);
            });
            next->SetEnabled(page + 1 < page_count);
            next->setPosition(kDesignWidth * 0.5f + 180.0f, button_y);
            modal_->addChild(next);
        }
    }
    Vec2 NodePosition(const MapNode& node) const
    {
        // 5 列 × 11 层（最终地图 2 层），自下而上。最终地图层数少，垂直居中显示。
        const bool final_map = GameSession::Get().IsFinalMap();
        const float x = 640.0f + (node.column - 2) * 170.0f;
        const float y = final_map ? 320.0f + (node.floor - 1) * 140.0f
                                  : 120.0f + (node.floor - 1) * 110.0f;
        return Vec2(x, y);
    }

    void BuildHeader()
    {
        auto* bar = DrawNode::create();
        bar->drawSolidRect(Vec2(0, 660), Vec2(kDesignWidth, kDesignHeight),
                           theme::ToColor4F(Color3B(16, 18, 26), 0.9f));
        bar->drawSegment(Vec2(0, 660), Vec2(kDesignWidth, 660), 1.0f,
                         theme::ToColor4F(Color3B(64, 70, 92)));
        addChild(bar, 20);

        floor_label_ = theme::MakeLabel("", 20.0f);
        floor_label_->setAnchorPoint(Vec2(0, 0.5f));
        floor_label_->setPosition(40.0f, 690.0f);
        addChild(floor_label_, 21);

        hp_bar_ = HealthBar::Create(180.0f, true);
        hp_bar_->setPosition(320.0f, 682.0f);
        addChild(hp_bar_, 21);

        gold_label_ = theme::MakeLabel("", 18.0f, theme::kGold);
        gold_label_->setAnchorPoint(Vec2(0, 0.5f));
        gold_label_->setPosition(520.0f, 690.0f);
        addChild(gold_label_, 21);

        deck_label_ = theme::MakeLabel("", 18.0f, theme::kTextDim);
        deck_label_->setAnchorPoint(Vec2(0, 0.5f));
        deck_label_->setPosition(650.0f, 690.0f);
        addChild(deck_label_, 21);

        // 遗物单独占顶部栏下方一行，避免被右侧按钮挤掉。
        auto* relic_row = DrawNode::create();
        relic_row->drawSolidRect(Vec2(0, 624), Vec2(kDesignWidth, 660),
                                 theme::ToColor4F(Color3B(20, 22, 32), 0.92f));
        relic_row->drawSegment(Vec2(0, 624), Vec2(kDesignWidth, 624), 1.0f,
                               theme::ToColor4F(Color3B(48, 52, 68)));
        addChild(relic_row, 20);

        relic_bar_ = RelicBar::Create();
        relic_bar_->setPosition(40.0f, 642.0f);
        addChild(relic_bar_, 21);

        auto* deck_button =
            FlatButton::Create("查看牌组", Size(110, 44), [this]() { ToggleDeck(); });
        deck_button->setPosition(1000.0f, 690.0f);
        addChild(deck_button, 21);

        auto* save_button = FlatButton::Create("存档", Size(110, 44), [this]() {
            if (GameSession::Get().SaveGame(SaveFilePath()))
            {
                Toast::Show(this, "已保存当前进度");
            }
            else
            {
                Toast::Show(this, "当前无法存档");
            }
        });
        save_button->setPosition(1115.0f, 690.0f);
        addChild(save_button, 21);

        auto* menu_button =
            FlatButton::Create("返回菜单", Size(110, 44), []() { SceneRouter::GoToMainMenu(); });
        menu_button->setPosition(1225.0f, 690.0f);
        addChild(menu_button, 21);
    }

    void RefreshHeader()
    {
        auto& session = GameSession::Get();
        if (session.IsFinalMap())
        {
            floor_label_->setString("最终地图 · 第 " + std::to_string(session.floor_number()) +
                                    " 层 / 共 2 层");
        }
        else
        {
            floor_label_->setString("第 " + std::to_string(session.act() + 1) +
                                    " 阶段 · 第 " + std::to_string(session.floor_number()) +
                                    " 层 / 共 11 层");
        }
        hp_bar_->SetValue(session.hp(), session.max_hp(), false);
        hp_bar_->SetBlock(0);
        gold_label_->setString("金币 " + std::to_string(session.gold()));
        deck_label_->setString("牌组 " + std::to_string(session.deck().size()) + " 张");
        if (seed_label_ != nullptr)
        {
            seed_label_->setString("种子 " + std::to_string(session.seed()));
        }
        if (relic_bar_ != nullptr)
        {
            relic_bar_->SetRelics(session.relics());
        }
        if (shop_gold_label_ != nullptr)
        {
            shop_gold_label_->setString("当前金币 " + std::to_string(session.gold()));
        }
        RefreshPotionButton();
    }

    void SetScroll(float value)
    {
        scroll_ = std::max(min_scroll_, std::min(0.0f, value));
        if (map_content_ != nullptr)
        {
            map_content_->setPositionY(70.0f + scroll_);
        }
    }

    void BuildMap()
    {
        map_content_->removeAllChildren();
        auto& session = GameSession::Get();
        const auto& nodes = session.map().nodes();
        const std::vector<int> available = session.map().AvailableNodes(session.current_node());

        std::map<int, Vec2> positions;
        for (const auto& node : nodes)
        {
            positions[node.id] = NodePosition(node);
        }

        auto* edges = DrawNode::create();
        for (const auto& node : nodes)
        {
            for (int next_id : node.next)
            {
                const bool walked = node.cleared;
                edges->drawSegment(positions[node.id], positions[next_id], walked ? 2.5f : 1.5f,
                                   theme::ToColor4F(walked ? theme::kGold : Color3B(64, 70, 92),
                                                    walked ? 0.7f : 0.5f));
            }
        }
        map_content_->addChild(edges, -1);

        float max_y = 0.0f;
        for (const auto& node : nodes)
        {
            const bool is_available =
                std::find(available.begin(), available.end(), node.id) != available.end();
            auto* button = CreateNodeButton(node, positions[node.id], is_available,
                                            node.id == session.current_node());
            map_content_->addChild(button, is_available ? 5 : 2);
            max_y = std::max(max_y, positions[node.id].y);
        }

        // 内容总高与可滚动范围；进入地图时滚到当前位置（没有则停在底部）。
        content_height_ = max_y + 90.0f;
        min_scroll_ = std::min(0.0f, 554.0f - content_height_);
        if (session.current_node() >= 0)
        {
            const auto it = positions.find(session.current_node());
            if (it != positions.end())
            {
                scroll_ = -(it->second.y - 290.0f);
            }
        }
        else
        {
            scroll_ = 0.0f;
        }
        SetScroll(scroll_);
    }

    Node* CreateNodeButton(const MapNode& node, const Vec2& position, bool available, bool current)
    {
        auto* root = Node::create();
        root->setPosition(position);

        if (available)
        {
            auto* ring = DrawNode::create();
            ring->drawCircle(Vec2::ZERO, kNodeRadius + 8.0f, 0, 32, false,
                             theme::ToColor4F(theme::kGold, 0.85f));
            root->addChild(ring);
            ring->runAction(RepeatForever::create(Sequence::create(
                ScaleTo::create(0.7f, 1.12f), ScaleTo::create(0.7f, 1.0f), nullptr)));
        }

        auto* body = DrawNode::create();
        Color3B color = NodeColor(node.type);
        if (!available && !node.cleared)
        {
            color = theme::LerpColor(color, Color3B(40, 44, 56), 0.55f);
        }
        body->drawSolidCircle(Vec2::ZERO, kNodeRadius, 0, 32, theme::ToColor4F(color));
        body->drawCircle(Vec2::ZERO, kNodeRadius, 0, 32, false,
                         theme::ToColor4F(current ? theme::kGold : Color3B(210, 216, 230),
                                          current ? 0.95f : 0.5f));
        root->addChild(body);

        auto* icon = theme::MakeLabel(node.cleared ? "✓" : NodeGlyph(node.type),
                                      node.cleared ? 18.0f : 17.0f);
        root->addChild(icon, 2);

        if (current)
        {
            // 当前位置用外圈金色描边表示（见 body 的描边），不再额外放文字以免遮挡相邻层。
        }

        if (available)
        {
            auto* listener = EventListenerTouchOneByOne::create();
            listener->setSwallowTouches(true);
            listener->onTouchBegan = [root](Touch* touch, Event*) {
                const Vec2 point = touch->getLocation();
                if (point.y < 70.0f || point.y > 624.0f)
                {
                    return false;
                }
                return root->convertToNodeSpace(point).length() <= kNodeRadius + 12.0f;
            };
            listener->onTouchEnded = [this, root, node](Touch* touch, Event*) {
                const Vec2 point = touch->getLocation();
                if (point.y < 70.0f || point.y > 624.0f)
                {
                    return;
                }
                if (root->convertToNodeSpace(point).length() <= kNodeRadius + 12.0f)
                {
                    EnterNode(node);
                }
            };
            root->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener, root);
        }
        return root;
    }

    void DebugNextFloor()
    {
        auto& session = GameSession::Get();
        if (!session.HasRun())
        {
            return;
        }
        const auto available = session.map().AvailableNodes(session.current_node());
        if (available.empty())
        {
            Toast::Show(this, "当前没有可进入的下一层");
            return;
        }
        const MapNode* target = nullptr;
        for (int id : available)
        {
            const auto* node = session.map().Find(id);
            if (node == nullptr)
            {
                continue;
            }
            if (target == nullptr || node->floor < target->floor)
            {
                target = node;
            }
        }
        if (target == nullptr)
        {
            Toast::Show(this, "当前没有可进入的下一层");
            return;
        }
        EnterNode(*target);
    }

    void EnterNode(const MapNode& node)
    {
        auto& session = GameSession::Get();
        const auto room = session.EnterNode(node.id);
        if (!room)
        {
            Toast::Show(this, "当前房间尚未完成，或这条路线无法进入");
            return;
        }

        switch (room->type)
        {
            case cts::content::RoomType::Campfire:
                ShowRestModal();
                break;
            case cts::content::RoomType::Chest:
                ShowChestModal();
                break;
            case cts::content::RoomType::Shop:
                ShowShopModal();
                break;
            case cts::content::RoomType::Event:
                ShowEventModal();
                break;
            case cts::content::RoomType::Monster:
            case cts::content::RoomType::Elite:
            case cts::content::RoomType::Boss:
            case cts::content::RoomType::Dragon:
                SceneRouter::GoToBattle();
                break;
        }
    }

    void ToggleDeck()
    {
        if (deck_panel_ != nullptr)
        {
            DeferRemove(deck_panel_);
            deck_panel_ = nullptr;
            deck_cards_ = nullptr;
            deck_page_label_ = nullptr;
            deck_prev_ = nullptr;
            deck_next_ = nullptr;
            return;
        }
        auto& session = GameSession::Get();
        deck_panel_ = Node::create();

        auto* veil = DrawNode::create();
        veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.6f));
        deck_panel_->addChild(veil);
        auto* swallow = EventListenerTouchOneByOne::create();
        swallow->setSwallowTouches(true);
        swallow->onTouchBegan = [](Touch*, Event*) { return true; };
        veil->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

        const float width = 940.0f;
        const float height = 720.0f;
        const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                        kDesignHeight * 0.5f - height * 0.5f, width, height);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, rect, 12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                         theme::ToColor4F(theme::kGold, 0.6f));
        deck_panel_->addChild(panel);

        auto* title = theme::MakeLabel(
            "当前牌组（" + std::to_string(session.deck().size()) + " 张）", 22.0f);
        title->setPosition(rect.getMidX(), rect.getMaxY() - 32.0f);
        deck_panel_->addChild(title);

        deck_page_label_ = theme::MakeLabel("", 14.0f, theme::kTextDim);
        deck_page_label_->setPosition(rect.getMidX(), rect.getMaxY() - 62.0f);
        deck_panel_->addChild(deck_page_label_);

        deck_cards_ = Node::create();
        deck_panel_->addChild(deck_cards_, 2);

        deck_prev_ = FlatButton::Create("上一页", Size(140, 44), [this]() {
            if (deck_page_ > 0)
            {
                --deck_page_;
                RefreshDeckPage();
            }
        });
        deck_prev_->setPosition(rect.getMidX() - 250.0f, rect.origin.y + 44.0f);
        deck_panel_->addChild(deck_prev_);

        deck_next_ = FlatButton::Create("下一页", Size(140, 44), [this]() {
            if (deck_page_ + 1 < deck_page_count_)
            {
                ++deck_page_;
                RefreshDeckPage();
            }
        });
        deck_next_->setPosition(rect.getMidX() + 250.0f, rect.origin.y + 44.0f);
        deck_panel_->addChild(deck_next_);

        auto* close = FlatButton::Create("关闭", Size(140, 46), [this]() {
            if (deck_panel_ != nullptr)
            {
                DeferRemove(deck_panel_);
                deck_panel_ = nullptr;
                deck_cards_ = nullptr;
                deck_page_label_ = nullptr;
                deck_prev_ = nullptr;
                deck_next_ = nullptr;
            }
        });
        close->setPosition(rect.getMidX(), rect.origin.y + 44.0f);
        deck_panel_->addChild(close);

        addChild(deck_panel_, 50);
        deck_page_ = 0;
        RefreshDeckPage();
    }

    void RefreshDeckPage()
    {
        if (deck_cards_ == nullptr)
        {
            return;
        }
        deck_cards_->removeAllChildren();
        const auto& deck = GameSession::Get().deck();
        const int per_page = 8;
        deck_page_count_ =
            std::max(1, (static_cast<int>(deck.size()) + per_page - 1) / per_page);
        deck_page_ = std::max(0, std::min(deck_page_, deck_page_count_ - 1));
        if (deck_page_label_ != nullptr)
        {
            deck_page_label_->setString("第 " + std::to_string(deck_page_ + 1) + " / " +
                                        std::to_string(deck_page_count_) + " 页 · 共 " +
                                        std::to_string(deck.size()) + " 张");
        }
        if (deck_prev_ != nullptr)
        {
            deck_prev_->SetEnabled(deck_page_ > 0);
        }
        if (deck_next_ != nullptr)
        {
            deck_next_->SetEnabled(deck_page_ + 1 < deck_page_count_);
        }
        if (deck.empty())
        {
            auto* empty = theme::MakeLabel("牌组为空", 20.0f, theme::kTextDim);
            empty->setPosition(kDesignWidth * 0.5f, 360.0f);
            deck_cards_->addChild(empty);
            return;
        }

        const int start = deck_page_ * per_page;
        const int count = std::min(per_page, static_cast<int>(deck.size()) - start);
        const float scale = 1.2f;
        const float card_width = kCardWidth * scale;
        const float card_height = kCardHeight * scale;
        const float gap_x = 24.0f;
        const float gap_y = 24.0f;
        const float top = 620.0f;
        for (int i = 0; i < count; ++i)
        {
            const int row = i / 4;
            const int column = i % 4;
            const int row_start = row * 4;
            const int row_count = std::min(4, count - row_start);
            const float row_width = row_count * card_width + (row_count - 1) * gap_x;
            const float start_x = kDesignWidth * 0.5f - row_width * 0.5f + card_width * 0.5f;
            const float x = start_x + column * (card_width + gap_x);
            const float y = top - row * (card_height + gap_y) - card_height * 0.5f;
            auto* card_view =
                CardView::Create(ToCardViewData(deck[static_cast<std::size_t>(start + i)]));
            card_view->setScale(scale);
            card_view->setPosition(x, y);
            deck_cards_->addChild(card_view);
        }
    }

    Node* map_content_ = nullptr;
    Node* deck_panel_ = nullptr;
    Node* deck_cards_ = nullptr;
    Label* deck_page_label_ = nullptr;
    FlatButton* deck_prev_ = nullptr;
    FlatButton* deck_next_ = nullptr;
    int deck_page_ = 0;
    int deck_page_count_ = 1;
    RelicBar* relic_bar_ = nullptr;
    Label* shop_gold_label_ = nullptr;
    FlatButton* potion_button_ = nullptr;
    Node* modal_ = nullptr;
    std::vector<ModalOption> modal_options_;
    std::size_t event_option_ = 0;
    std::vector<std::size_t> event_targets_;
    std::optional<cts::battle::RelicDefinitionId> event_relic_trade_;
    float content_height_ = 554.0f;
    float min_scroll_ = 0.0f;
    float scroll_ = 0.0f;
    float last_touch_y_ = 0.0f;
    bool scroll_dragging_ = false;
    HealthBar* hp_bar_ = nullptr;
    Label* floor_label_ = nullptr;
    Label* gold_label_ = nullptr;
    Label* deck_label_ = nullptr;
    Label* seed_label_ = nullptr;
};

}  // namespace

Scene* CreateMapScene()
{
    auto* scene = Scene::create();
    if (auto* layer = MapLayer::Create())
    {
        scene->addChild(layer);
    }
    return scene;
}

}  // namespace cocosthespire
