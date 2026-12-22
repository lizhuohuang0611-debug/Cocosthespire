#include "Common/Constants.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "Common/OnlineGame.h"
#include "Common/RelicInfo.h"
#include "Common/SceneRouter.h"
#include "Content/CardCatalog.h"
#include "Content/Potions/PotionCatalog.h"
#include "Network/OnlineLobby.h"
#include "Scenes/Scenes.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

const char* RoomGlyph(cts::content::RoomType type)
{
    switch (type)
    {
        case cts::content::RoomType::Monster:
            return "战";
        case cts::content::RoomType::Elite:
            return "精";
        case cts::content::RoomType::Campfire:
            return "火";
        case cts::content::RoomType::Chest:
            return "宝";
        case cts::content::RoomType::Boss:
            return "首";
        case cts::content::RoomType::Shop:
            return "商";
        case cts::content::RoomType::Event:
            return "事";
        case cts::content::RoomType::Dragon:
            return "龙";
    }
    return "?";
}

Color3B RoomColor(cts::content::RoomType type)
{
    switch (type)
    {
        case cts::content::RoomType::Monster:
            return Color3B(126, 82, 82);
        case cts::content::RoomType::Elite:
            return Color3B(150, 104, 58);
        case cts::content::RoomType::Campfire:
            return Color3B(74, 118, 88);
        case cts::content::RoomType::Chest:
            return Color3B(138, 116, 52);
        case cts::content::RoomType::Boss:
            return Color3B(126, 54, 70);
        case cts::content::RoomType::Shop:
            return Color3B(64, 112, 138);
        case cts::content::RoomType::Event:
            return Color3B(104, 78, 140);
        case cts::content::RoomType::Dragon:
            return Color3B(150, 52, 64);
    }
    return Color3B(90, 96, 112);
}

std::string CardName(const cts::network::OnlineCardRef& card)
{
    const auto* info =
        cts::content::FindCardInfo(cts::battle::CardDefinitionId{card.definition});
    std::string name = info != nullptr ? std::string(info->name) : "卡牌";
    if (card.upgraded)
    {
        name += "+";
    }
    return name;
}

std::string RelicLabel(std::uint64_t id)
{
    const cts::battle::RelicDefinitionId relic{static_cast<std::uint32_t>(id)};
    return RelicName(relic);
}

std::string PotionLabel(std::uint32_t id)
{
    const auto* info = cts::content::FindPotionInfo(static_cast<cts::content::PotionId>(id));
    return info != nullptr ? std::string(info->name) : "药水";
}

class OnlineMapLayer : public Layer
{
public:
    static OnlineMapLayer* Create()
    {
        auto* layer = new (std::nothrow) OnlineMapLayer();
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
        content_ = Node::create();
        addChild(content_);
        Tick();
        schedule([this](float) { Tick(); }, 0.1f, "online_map_poll");
        return true;
    }

    void onExit() override
    {
        unschedule("online_map_poll");
        unschedule("online_map_leave");
        Layer::onExit();
    }

private:
    void Tick()
    {
        auto& lobby = OnlineGame::Get().lobby();
        lobby.Poll();
        if (leaving_)
        {
            return;
        }
        const bool host = lobby.Hosting();
        if (host && lobby.HostBattleStarted())
        {
            EnterBattle();
            return;
        }
        if (!host && lobby.GuestBattleStarted())
        {
            EnterBattle();
            return;
        }
        if (!host && lobby.GuestAdventureStarted() && !lobby.GuestConnected() && built_)
        {
            if (!disconnected_)
            {
                disconnected_ = true;
                Rebuild(lobby.AdventureView());
            }
            return;
        }
        const cts::network::OnlineAdventureView view = lobby.AdventureView();
        if (!built_ || dirty_ || view.revision != shownRevision_ || view.phase != shownPhase_)
        {
            dirty_ = false;
            if (view.revision != shownRevision_)
            {
                campMode_ = -1;
                shopRemoveMode_ = false;
            }
            Rebuild(view);
        }
    }

    void EnterBattle()
    {
        if (leaving_)
        {
            return;
        }
        leaving_ = true;
        unschedule("online_map_poll");
        scheduleOnce([](float) { SceneRouter::GoToOnlineBattle(); }, 0.0f, "online_map_leave");
    }

    void Submit(cts::network::OnlineAdventureAction action)
    {
        auto& lobby = OnlineGame::Get().lobby();
        if (!lobby.SubmitAdventureAction(action) && !lobby.LastError().empty())
        {
            Toast::Show(this, lobby.LastError());
        }
        dirty_ = true;
    }

    void SubmitMapVote(int node)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::MapVote;
        action.arg = node;
        Submit(action);
    }

    void SubmitChooseCard(int index)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ChooseCard;
        action.arg = index;
        Submit(action);
    }

    void SubmitChooseRelic(int index)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ChooseRelic;
        action.arg = index;
        Submit(action);
    }

    void SubmitBossRelic(int index)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::ChooseBossRelic;
        action.arg = index;
        Submit(action);
    }

    void SubmitCamp(int type, int target)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::Camp;
        action.arg = type;
        action.arg2 = target;
        Submit(action);
    }

    void SubmitEventVote(int option)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::EventVote;
        action.arg = option;
        Submit(action);
    }

    void SubmitEventCard(int index)
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::EventCard;
        action.arg = index;
        Submit(action);
    }

    void SubmitShop(cts::network::OnlineAdventureActionType type, int arg, int arg2 = -1)
    {
        cts::network::OnlineAdventureAction action;
        action.type = type;
        action.arg = arg;
        action.arg2 = arg2;
        Submit(action);
    }

    void SubmitLeave()
    {
        cts::network::OnlineAdventureAction action;
        action.type = cts::network::OnlineAdventureActionType::LeaveRoom;
        Submit(action);
    }

    FlatButton* AddButton(const std::string& text, const Size& size, const Vec2& pos,
                          const std::function<void()>& callback, bool enabled = true,
                          bool accent = false, float font = 18.0f)
    {
        auto* button = FlatButton::Create(text, size, callback);
        button->SetEnabled(enabled);
        button->SetAccent(accent);
        button->SetFontSize(font);
        button->setPosition(pos);
        content_->addChild(button, 60);
        return button;
    }

    Label* AddLabel(const std::string& text, float size, const Vec2& pos,
                    const Color3B& color = theme::kText, float width = 0.0f)
    {
        Label* label = width > 0.0f ? theme::MakeWrappedLabel(text, size, width, color)
                                    : theme::MakeLabel(text, size, color);
        label->setPosition(pos);
        content_->addChild(label, 60);
        return label;
    }

    void BeginPanel(const std::string& title, float width, float height)
    {
        const Rect rect(kDesignWidth * 0.5f - width * 0.5f, kDesignHeight * 0.5f - height * 0.5f,
                        width, height);
        auto* panel = DrawNode::create();
        theme::DrawPanel(panel, rect, 12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                         theme::ToColor4F(theme::kGold, 0.6f));
        content_->addChild(panel, 40);
        AddLabel(title, 24.0f, Vec2(rect.getMidX(), rect.getMaxY() - 34.0f));
    }

    void Rebuild(const cts::network::OnlineAdventureView& view)
    {
        built_ = true;
        disconnected_ = false;
        shownRevision_ = view.revision;
        shownPhase_ = view.phase;
        content_->removeAllChildren();

        auto& lobby = OnlineGame::Get().lobby();
        if (!lobby.Hosting() && !lobby.GuestAdventureStarted())
        {
            AddLabel("尚未进入联机冒险，正在返回主菜单", 26.0f, Vec2(640.0f, 380.0f));
            AddButton("返回主菜单", Size(200, 50), Vec2(640.0f, 300.0f), []() {
                OnlineGame::Get().Reset();
                SceneRouter::GoToMainMenu();
            });
            return;
        }
        const int localSeat = lobby.Hosting() ? 0 : 1;
        AddButton("退出联机", Size(120, 44), Vec2(1200.0f, 690.0f), []() {
            OnlineGame::Get().lobby().CloseAll();
            OnlineGame::Get().Reset();
            SceneRouter::GoToMainMenu();
        });
        std::string title = "联机合作 · " +
                            (view.finalMap ? std::string("最终地图")
                                           : ("第 " + std::to_string(view.stage) + " 阶段"));
        AddLabel(title, 24.0f, Vec2(640.0f, 694.0f), theme::kGold);

        std::string players;
        const char* seatNames[2] = {"房主", "访客"};
        for (std::size_t i = 0; i < view.players.size() && i < 2; ++i)
        {
            const auto& p = view.players[i];
            if (i > 0)
            {
                players += "   |   ";
            }
            players += seatNames[i];
            if (static_cast<int>(i) == localSeat)
            {
                players += "(你)";
            }
            players += " HP " + std::to_string(p.hp) + "/" + std::to_string(p.maxHp) +
                       " 金币 " + std::to_string(p.gold) +
                       " 牌组 " + std::to_string(p.deckSize);
            if (view.phase == cts::network::OnlineAdventurePhase::Map)
            {
                players += p.vote >= 0 ? " 已投票" : " 未投票";
            }
            else if (p.done)
            {
                players += " 已完成";
            }
        }
        AddLabel(players, 15.0f, Vec2(24.0f, 668.0f), theme::kTextDim)->setAnchorPoint(
            Vec2(0.0f, 0.5f));

        if (!view.message.empty())
        {
            AddLabel(view.message, 15.0f, Vec2(640.0f, 78.0f), theme::kHp);
        }

        if (disconnected_)
        {
            BeginPanel("连接已断开", 560.0f, 220.0f);
            AddLabel("与房主的连接已断开", 20.0f, Vec2(640.0f, 370.0f), theme::kHp);
            AddButton("返回主菜单", Size(200, 48), Vec2(640.0f, 300.0f), []() {
                OnlineGame::Get().Reset();
                SceneRouter::GoToMainMenu();
            });
            return;
        }

        switch (view.phase)
        {
            case cts::network::OnlineAdventurePhase::Map:
                BuildMap(view);
                break;
            case cts::network::OnlineAdventurePhase::Battle:
                AddLabel("双方正在战斗中…", 26.0f, Vec2(640.0f, 360.0f));
                break;
            case cts::network::OnlineAdventurePhase::RewardCards:
                BuildRewardCards(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::RewardRelic:
                BuildRelicChoice(view, localSeat, "精英遗物奖励", "放弃遗物");
                break;
            case cts::network::OnlineAdventurePhase::RewardBossRelic:
                BuildBossRelic(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::Chest:
                BuildRelicChoice(view, localSeat, "宝箱遗物", "放弃离开");
                break;
            case cts::network::OnlineAdventurePhase::Campfire:
                BuildCampfire(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::Event:
                BuildEvent(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::EventCards:
                BuildEventCards(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::Shop:
                BuildShop(view, localSeat);
                break;
            case cts::network::OnlineAdventurePhase::Finished:
                BuildResult(true);
                break;
            case cts::network::OnlineAdventurePhase::Defeat:
                BuildResult(false);
                break;
        }
    }

    Vec2 NodePosition(const cts::network::OnlineAdventureView& view,
                      const cts::network::OnlineMapNodeView& node) const
    {
        const float x = 640.0f + static_cast<float>(node.column - 2) * 150.0f;
        const float y = view.finalMap
                            ? 330.0f + static_cast<float>(node.floor - 1) * 180.0f
                            : 125.0f + static_cast<float>(node.floor - 1) * 44.0f;
        return Vec2(x, y);
    }

    void BuildMap(const cts::network::OnlineAdventureView& view)
    {
        float topY = view.finalMap ? 520.0f : 565.0f;
        AddLabel("选择路线：双方选择相同路线会直接进入；不同则随机选一条", 16.0f,
                 Vec2(640.0f, topY + 32.0f), theme::kTextDim);
        std::map<int, Vec2> positions;
        for (const auto& node : view.nodes)
        {
            positions[node.id] = NodePosition(view, node);
        }
        auto* edges = DrawNode::create();
        for (const auto& node : view.nodes)
        {
            for (const int next : node.next)
            {
                const auto it = positions.find(next);
                if (it == positions.end())
                {
                    continue;
                }
                const bool walked = node.visited;
                edges->drawSegment(positions[node.id], it->second, walked ? 2.5f : 1.5f,
                                   theme::ToColor4F(walked ? theme::kGold : Color3B(64, 70, 92),
                                                    walked ? 0.7f : 0.5f));
            }
        }
        content_->addChild(edges, 5);
        for (const auto& node : view.nodes)
        {
            const bool available =
                std::find(view.available.begin(), view.available.end(), node.id) !=
                view.available.end();
            auto* root = Node::create();
            root->setPosition(positions[node.id]);
            content_->addChild(root, available ? 20 : 10);
            if (available)
            {
                auto* ring = DrawNode::create();
                ring->drawCircle(Vec2::ZERO, 26.0f, 0, 32, false,
                                 theme::ToColor4F(theme::kGold, 0.85f));
                root->addChild(ring);
            }
            auto* body = DrawNode::create();
            Color3B color = RoomColor(node.type);
            if (!available && !node.visited && node.id != view.current)
            {
                color = theme::LerpColor(color, Color3B(40, 44, 56), 0.55f);
            }
            body->drawSolidCircle(Vec2::ZERO, 18.0f, 0, 24, theme::ToColor4F(color));
            body->drawCircle(Vec2::ZERO, 18.0f, 0, 24, false,
                             theme::ToColor4F(node.id == view.current ? theme::kGold
                                                                      : Color3B(210, 216, 230),
                                              node.id == view.current ? 0.95f : 0.55f));
            root->addChild(body);
            auto* glyph = theme::MakeLabel(node.visited ? "✓" : RoomGlyph(node.type),
                                           node.visited ? 15.0f : 14.0f);
            root->addChild(glyph, 2);

            int voters = 0;
            for (const auto& player : view.players)
            {
                if (player.vote == node.id)
                {
                    ++voters;
                }
            }
            if (voters > 0)
            {
                auto* marker = DrawNode::create();
                marker->drawSolidCircle(Vec2(15.0f, 15.0f), 7.0f, 0, 16,
                                        theme::ToColor4F(theme::kGold));
                root->addChild(marker, 4);
            }
            if (available)
            {
                const int nodeId = node.id;
                auto* listener = EventListenerTouchOneByOne::create();
                listener->setSwallowTouches(true);
                listener->onTouchBegan = [root](Touch* touch, Event*) {
                    return root->convertToNodeSpace(touch->getLocation()).length() <= 28.0f;
                };
                listener->onTouchEnded = [this, root, nodeId](Touch* touch, Event*) {
                    if (root->convertToNodeSpace(touch->getLocation()).length() <= 28.0f)
                    {
                        SubmitMapVote(nodeId);
                    }
                };
                root->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener,
                                                                                  root);
            }
        }
    }

    std::string WaitText(const cts::network::OnlineAdventureView& view, int localSeat) const
    {
        const int other = 1 - localSeat;
        if (other < static_cast<int>(view.players.size()))
        {
            const auto& mate = view.players[static_cast<std::size_t>(other)];
            if (!mate.done)
            {
                return "等待队友操作…";
            }
        }
        return "等待结算…";
    }

    void BuildRewardCards(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        BeginPanel("战斗奖励 · 选择一张牌", 900.0f, 470.0f);
        if (localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            return;
        }
        const int count = static_cast<int>(me.cards.size());
        for (int i = 0; i < count; ++i)
        {
            AddButton(CardName(me.cards[static_cast<std::size_t>(i)]), Size(200, 150),
                      Vec2(640.0f + (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * 230.0f,
                           380.0f),
                      [this, i]() { SubmitChooseCard(i); }, true, i == 0, 20.0f);
        }
        AddButton("跳过", Size(180, 46), Vec2(640.0f, 250.0f),
                  [this]() { SubmitChooseCard(-1); });
        if (view.players.size() >= 2)
        {
            const auto& mate = view.players[static_cast<std::size_t>(1 - localSeat)];
            AddLabel(mate.done ? "队友已完成选择" : "队友正在选择…", 17.0f,
                     Vec2(640.0f, 190.0f), theme::kTextDim);
        }
    }

    void BuildRelicChoice(const cts::network::OnlineAdventureView& view, int localSeat,
                          const std::string& title, const std::string& skipText)
    {
        BeginPanel(title, 760.0f, 430.0f);
        if (localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            return;
        }
        const int count = static_cast<int>(me.relicChoices.size());
        if (count == 0)
        {
            AddButton(skipText, Size(220, 50), Vec2(640.0f, 360.0f), [this]() { SubmitLeave(); });
        }
        for (int i = 0; i < count; ++i)
        {
            const auto& choice = me.relicChoices[static_cast<std::size_t>(i)];
            std::string text = RelicLabel(choice.id);
            if (choice.price > 0)
            {
                text += "  " + std::to_string(choice.price) + " 金";
            }
            if (choice.taken)
            {
                text += "（已取）";
            }
            const int index = i;
            AddButton(text, Size(420, 52),
                      Vec2(640.0f, 440.0f - static_cast<float>(i) * 66.0f),
                      [this, index]() { SubmitChooseRelic(index); }, !choice.taken, i == 0,
                      18.0f);
        }
        AddButton(skipText, Size(200, 44), Vec2(640.0f, 210.0f), [this]() { SubmitLeave(); });
        if (view.players.size() >= 2)
        {
            const auto& mate = view.players[static_cast<std::size_t>(1 - localSeat)];
            AddLabel(mate.done ? "队友已完成" : "队友正在选择…", 17.0f,
                     Vec2(640.0f, 155.0f), theme::kTextDim);
        }
    }

    void BuildBossRelic(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        BeginPanel("首领遗物 · 选择一件", 820.0f, 440.0f);
        if (localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            return;
        }
        const int count = static_cast<int>(me.relicChoices.size());
        for (int i = 0; i < count; ++i)
        {
            const int index = i;
            AddButton(RelicLabel(me.relicChoices[static_cast<std::size_t>(i)].id),
                      Size(400, 56),
                      Vec2(640.0f, 430.0f - static_cast<float>(i) * 72.0f),
                      [this, index]() { SubmitBossRelic(index); }, true, i == 0, 18.0f);
        }
        if (view.players.size() >= 2)
        {
            const auto& mate = view.players[static_cast<std::size_t>(1 - localSeat)];
            AddLabel(mate.done ? "队友已完成" : "队友正在选择…", 17.0f,
                     Vec2(640.0f, 175.0f), theme::kTextDim);
        }
    }

    void BuildCampfire(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (campMode_ >= 0 && !me.done)
        {
            const bool upgrade = campMode_ == 1;
            BeginPanel(upgrade ? "选择要升级的卡牌" : "选择要删除的卡牌", 900.0f, 540.0f);
            const int count = static_cast<int>(me.deckCards.size());
            const int shown = std::min(count, 24);
            for (int i = 0; i < shown; ++i)
            {
                const int row = i / 4;
                const int col = i % 4;
                const float x = 640.0f + (static_cast<float>(col) - 1.5f) * 205.0f;
                const float y = 500.0f - static_cast<float>(row) * 48.0f;
                AddButton(CardName(me.deckCards[static_cast<std::size_t>(i)]),
                          Size(190, 38), Vec2(x, y),
                          [this, upgrade, i]() { SubmitCamp(upgrade ? 1 : 2, i); }, true, false,
                          15.0f);
            }
            AddButton("返回", Size(150, 44), Vec2(640.0f, 135.0f), [this]() {
                campMode_ = -1;
                dirty_ = true;
            });
            return;
        }
        BeginPanel("火堆 · 选择一种行动", 760.0f, 430.0f);
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            return;
        }
        AddButton("休息（回复 30% 最大生命）", Size(420, 54), Vec2(640.0f, 450.0f),
                  [this]() { SubmitCamp(0, -1); }, true, true);
        AddButton("升级一张牌", Size(420, 54), Vec2(640.0f, 380.0f), [this]() {
            campMode_ = 1;
            dirty_ = true;
        });
        AddButton("从牌组删除一张牌", Size(420, 54), Vec2(640.0f, 310.0f), [this]() {
            campMode_ = 2;
            dirty_ = true;
        });
        if (view.players.size() >= 2)
        {
            const auto& mate = view.players[static_cast<std::size_t>(1 - localSeat)];
            AddLabel(mate.done ? "队友已完成" : "队友正在选择…", 17.0f,
                     Vec2(640.0f, 220.0f), theme::kTextDim);
        }
    }

    void BuildEvent(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        BeginPanel(view.eventName.empty() ? "事件" : view.eventName, 900.0f, 520.0f);
        const int count = static_cast<int>(view.eventOptions.size());
        const float top = 500.0f;
        for (int i = 0; i < count; ++i)
        {
            const float y = top - static_cast<float>(i) * 66.0f;
            Label* option = theme::MakeWrappedLabel(view.eventOptions[static_cast<std::size_t>(i)],
                                                    17.0f, 560.0f);
            option->setAnchorPoint(Vec2(0.0f, 0.5f));
            option->setPosition(Vec2(250.0f, y));
            content_->addChild(option, 60);
            std::string votes;
            for (std::size_t p = 0; p < view.players.size() && p < 2; ++p)
            {
                if (view.players[p].vote == i)
                {
                    votes += p == 0 ? "房主 " : "访客 ";
                }
            }
            if (!votes.empty())
            {
                AddLabel(votes, 14.0f, Vec2(850.0f, y), theme::kGold);
            }
            const int index = i;
            const bool localDone =
                localSeat < static_cast<int>(view.players.size()) &&
                view.players[static_cast<std::size_t>(localSeat)].vote >= 0;
            AddButton("选择", Size(110, 42), Vec2(1010.0f, y),
                      [this, index]() { SubmitEventVote(index); }, !localDone, i == 0, 16.0f);
        }
        if (view.eventChoice >= 0)
        {
            AddLabel("队伍已做出选择", 17.0f, Vec2(640.0f, 165.0f), theme::kGold);
        }
        else
        {
            AddLabel("提示：改变/投票类事件由双方共同决定，需两人各自选择。", 15.0f,
                     Vec2(640.0f, 165.0f), theme::kTextDim);
        }
    }

    void BuildEventCards(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        BeginPanel("事件 · 选择一张牌（第 " + std::to_string(view.eventGroup + 1) + " 组）",
                   900.0f, 450.0f);
        if (localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (me.done)
        {
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 380.0f), theme::kTextDim);
            return;
        }
        const int count = static_cast<int>(me.cards.size());
        for (int i = 0; i < count; ++i)
        {
            const int index = i;
            AddButton(CardName(me.cards[static_cast<std::size_t>(i)]), Size(200, 140),
                      Vec2(640.0f + (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * 230.0f,
                           380.0f),
                      [this, index]() { SubmitEventCard(index); }, true, i == 0, 20.0f);
        }
        AddButton("跳过", Size(180, 46), Vec2(640.0f, 250.0f),
                  [this]() { SubmitEventCard(-1); });
    }

    void BuildShop(const cts::network::OnlineAdventureView& view, int localSeat)
    {
        if (localSeat >= static_cast<int>(view.players.size()))
        {
            return;
        }
        const auto& me = view.players[static_cast<std::size_t>(localSeat)];
        if (me.done)
        {
            BeginPanel("商店", 760.0f, 320.0f);
            AddLabel(WaitText(view, localSeat), 20.0f, Vec2(640.0f, 360.0f), theme::kTextDim);
            return;
        }
        if (shopRemoveMode_)
        {
            BeginPanel("选择要删除的卡牌（" + std::to_string(me.removalPrice) + " 金）",
                       900.0f, 540.0f);
            const int count = static_cast<int>(me.deckCards.size());
            const int shown = std::min(count, 24);
            for (int i = 0; i < shown; ++i)
            {
                const int row = i / 4;
                const int col = i % 4;
                const float x = 640.0f + (static_cast<float>(col) - 1.5f) * 205.0f;
                const float y = 500.0f - static_cast<float>(row) * 48.0f;
                AddButton(CardName(me.deckCards[static_cast<std::size_t>(i)]),
                          Size(190, 38), Vec2(x, y),
                          [this, i]() {
                              SubmitShop(
                                  cts::network::OnlineAdventureActionType::ShopRemoveCard,
                                  -1, i);
                          },
                          true, false, 15.0f);
            }
            AddButton("返回", Size(150, 44), Vec2(640.0f, 135.0f), [this]() {
                shopRemoveMode_ = false;
                dirty_ = true;
            });
            return;
        }
        BeginPanel("商店 · 金币 " + std::to_string(me.gold), 1060.0f, 540.0f);
        float leftY = 510.0f;
        for (int i = 0; i < static_cast<int>(me.relicChoices.size()) && i < 4; ++i)
        {
            const auto& slot = me.relicChoices[static_cast<std::size_t>(i)];
            const int index = i;
            AddButton(RelicLabel(slot.id) + "  " + std::to_string(slot.price) + " 金",
                      Size(300, 42), Vec2(310.0f, leftY),
                      [this, index]() { SubmitShopRelic(index); }, !slot.taken, false, 15.0f);
            leftY -= 50.0f;
        }
        if (!me.relicChoices.empty())
        {
            AddButton("放弃余下遗物", Size(300, 40), Vec2(310.0f, leftY),
                      [this]() { SubmitShopRelic(-1); }, true, false, 15.0f);
            leftY -= 52.0f;
        }
        AddButton("删除一张牌  " + std::to_string(me.removalPrice) + " 金", Size(300, 44),
                  Vec2(310.0f, leftY), [this]() {
                      shopRemoveMode_ = true;
                      dirty_ = true;
                  }, me.removalPrice > 0, false, 15.0f);
        leftY -= 56.0f;
        AddButton("离开商店", Size(300, 44), Vec2(310.0f, leftY),
                  [this]() { SubmitLeave(); }, true, true, 16.0f);

        float cardY = 510.0f;
        for (int i = 0; i < static_cast<int>(me.shopCards.size()) && i < 8; ++i)
        {
            const auto& slot = me.shopCards[static_cast<std::size_t>(i)];
            const int index = i;
            AddButton(CardName(slot.card) + (slot.sold ? "（已售）" : "  " + std::to_string(slot.price) + " 金"),
                      Size(310, 40), Vec2(640.0f, cardY),
                      [this, index]() {
                          SubmitShop(cts::network::OnlineAdventureActionType::ShopBuyCard, index);
                      },
                      !slot.sold, false, 15.0f);
            cardY -= 48.0f;
        }
        float potionY = 510.0f;
        for (int i = 0; i < static_cast<int>(me.shopPotions.size()) && i < 6; ++i)
        {
            const auto& slot = me.shopPotions[static_cast<std::size_t>(i)];
            const int index = i;
            AddButton(PotionLabel(slot.potion) +
                          (slot.sold ? "（已售）" : "  " + std::to_string(slot.price) + " 金"),
                      Size(300, 40), Vec2(970.0f, potionY),
                      [this, index]() {
                          SubmitShop(cts::network::OnlineAdventureActionType::ShopBuyPotion,
                                     index, -1);
                      },
                      !slot.sold, false, 15.0f);
            potionY -= 48.0f;
        }
    }

    void SubmitShopRelic(int index)
    {
        SubmitShop(cts::network::OnlineAdventureActionType::ShopBuyRelic, index);
    }

    void BuildResult(bool victory)
    {
        BeginPanel(victory ? "冒险胜利" : "冒险失败", 640.0f, 300.0f);
        AddLabel(victory ? "你与队友击败了最终首领！" : "队伍倒在了冒险途中。", 20.0f,
                 Vec2(640.0f, 390.0f),
                 victory ? theme::kGold : theme::kHp);
        AddButton("返回主菜单", Size(220, 52), Vec2(640.0f, 310.0f), []() {
            OnlineGame::Get().lobby().CloseAll();
            OnlineGame::Get().Reset();
            SceneRouter::GoToMainMenu();
        }, true, true);
    }

    Node* content_ = nullptr;
    bool built_ = false;
    bool dirty_ = false;
    bool leaving_ = false;
    bool disconnected_ = false;
    std::uint64_t shownRevision_ = 0;
    cts::network::OnlineAdventurePhase shownPhase_ = cts::network::OnlineAdventurePhase::Map;
    int campMode_ = -1;
    bool shopRemoveMode_ = false;
};

}  // namespace

Scene* CreateOnlineMapScene()
{
    auto* scene = Scene::create();
    if (auto* layer = OnlineMapLayer::Create())
    {
        scene->addChild(layer);
    }
    return scene;
}

}  // namespace cocosthespire
