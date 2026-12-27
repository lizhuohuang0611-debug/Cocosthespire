#include "Audio/MusicManager.h"
#include "Common/Constants.h"

#include <cstdint>
#include <exception>
#include <string>
#include <vector>

#include "Common/OnlineGame.h"
#include "Common/SceneRouter.h"
#include "Network/OnlineLobby.h"
#include "Scenes/Scenes.h"
#include "UI/Art.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

std::string RoomKey(const std::vector<cts::network::DiscoveredRoom>& rooms)
{
    std::string key;
    for (const auto& room : rooms)
    {
        key += room.StableKey();
        key += "|";
        key += room.joinable ? "1" : "0";
        key += "|";
        key += std::to_string(static_cast<int>(room.playerCount));
        key += ";";
    }
    return key;
}

bool ParseUnsigned(const std::string& text, std::uint64_t& value)
{
    if (text.empty())
    {
        return false;
    }
    std::uint64_t result = 0;
    for (const char ch : text)
    {
        if (ch < '0' || ch > '9')
        {
            return false;
        }
        const std::uint64_t digit = static_cast<std::uint64_t>(ch - '0');
        if (result > (18446744073709551615ull - digit) / 10ull)
        {
            return false;
        }
        result = result * 10ull + digit;
    }
    value = result;
    return true;
}

bool ParseDirectInput(const std::string& input, std::string& address, std::uint16_t& port,
                      cts::protocol::RoomId& room)
{
    const std::size_t first = input.find('/');
    if (first == std::string::npos)
    {
        return false;
    }
    const std::size_t second = input.find('/', first + 1);
    if (second == std::string::npos || input.find('/', second + 1) != std::string::npos)
    {
        return false;
    }
    address = input.substr(0, first);
    const std::string port_text = input.substr(first + 1, second - first - 1);
    const std::string room_text = input.substr(second + 1);
    std::uint64_t port_value = 0;
    std::uint64_t room_value = 0;
    if (address.empty() || !ParseUnsigned(port_text, port_value) ||
        !ParseUnsigned(room_text, room_value) || port_value == 0 || port_value > 65535 ||
        room_value == 0)
    {
        return false;
    }
    port = static_cast<std::uint16_t>(port_value);
    room = static_cast<cts::protocol::RoomId>(room_value);
    return true;
}

class OnlineLayer : public Layer
{
public:
    OnlineLayer()
        : lobby_(OnlineGame::Get().lobby())
    {
    }

    static OnlineLayer* Create()
    {
        auto* layer = new (std::nothrow) OnlineLayer();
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
        MusicManager::Get().PlayMainMenu();

        auto* title = theme::MakeLabel("联机合作", 40.0f, theme::kGold);
        title->setPosition(kDesignWidth * 0.5f, 664.0f);
        addChild(title);

        auto* back = FlatButton::Create("← 返回", Size(120, 44), [this]() {
            lobby_.CloseAll();
            SceneRouter::GoToMainMenu();
        });
        back->setPosition(90.0f, 660.0f);
        addChild(back);
        CreateMusicToggleButton(this, Vec2(kDesignWidth - 132.0f, 660.0f));

        auto* panels = DrawNode::create();
        theme::DrawPanel(panels, Rect(50.0f, 150.0f, 560.0f, 490.0f), 14.0f,
                         theme::kPanelFill, theme::kPanelBorder);
        theme::DrawPanel(panels, Rect(670.0f, 150.0f, 560.0f, 490.0f), 14.0f,
                         theme::kPanelFill, theme::kPanelBorder);
        theme::DrawPanel(panels, Rect(190.0f, 54.0f, 900.0f, 88.0f), 10.0f,
                         theme::kPanelFill, theme::kPanelBorder);
        addChild(panels, -1);

        auto* host_title = theme::MakeLabel("房主", 24.0f, theme::kGold);
        host_title->setPosition(330.0f, 596.0f);
        addChild(host_title);

        host_status_ = theme::MakeWrappedLabel("尚未创建房间", 16.0f, 500.0f,
                                               Color3B(205, 210, 225));
        host_status_->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
        host_status_->setAlignment(TextHAlignment::CENTER);
        host_status_->setPosition(330, 518);
        addChild(host_status_);

        host_create_ = FlatButton::Create("创建房间", Size(480, 50), [this]() {
            if (lobby_.Hosting())
            {
                return;
            }
            host_ready_ = false;
            try
            {
                const auto seed = cts::network::OnlineLobby::RollAdventureSeed();
                if (!lobby_.StartAdventureHost("联机房间", "房主", seed))
                {
                    Toast::Show(this, lobby_.LastError());
                }
            }
            catch (const std::exception&)
            {
                Toast::Show(this, "无法生成随机种子");
            }
            RefreshUi();
        });
        host_create_->SetAccent(true);
        host_create_->setPosition(330, 365);
        addChild(host_create_);

        if (auto* field = art::Plaque(this, 312, 48)) field->setPosition(238, 432);
        seed_label_ = theme::MakeLabel("", 18.0f, theme::kGold);
        seed_label_->setPosition(238, 432);
        addChild(seed_label_);
        seed_roll_ = FlatButton::Create("重掷种子", Size(168, 46), [this]() {
            if (!lobby_.RerollAdventureSeed()) Toast::Show(this, lobby_.LastError());
            RefreshUi();
        });
        seed_roll_->setPosition(496, 432);
        addChild(seed_roll_);

        host_ready_button_ = FlatButton::Create("准备", Size(220, 50), [this]() {
            if (!lobby_.Hosting())
            {
                return;
            }
            const bool next = !host_ready_;
            if (lobby_.ReadyHost(next))
            {
                host_ready_ = next;
            }
            RefreshUi();
        });
        host_ready_button_->setPosition(200, 293);
        addChild(host_ready_button_);

        host_start_ = FlatButton::Create("开始冒险", Size(220, 50), [this]() {
            OnStartAdventureClick();
        });
        host_start_->SetAccent(true);
        host_start_->setPosition(460, 293);
        addChild(host_start_);

        host_stop_ = FlatButton::Create("解散房间", Size(220, 46), [this]() {
            lobby_.StopHost();
            host_ready_ = false;
            RefreshUi();
        });
        host_stop_->setPosition(200.0f, 214.0f);
        addChild(host_stop_);

        host_resume_ = FlatButton::Create("继续房主存档", Size(220, 46), [this]() {
            if (!lobby_.RestoreHostFromSave())
            {
                Toast::Show(this, lobby_.LastError());
                RefreshUi();
                return;
            }
            EnterOnlineMapScene();
        });
        host_resume_->setPosition(460.0f, 214.0f);
        addChild(host_resume_);

        auto* guest_title = theme::MakeLabel("访客", 24.0f, theme::kGold);
        guest_title->setPosition(950.0f, 596.0f);
        addChild(guest_title);

        guest_refresh_ = FlatButton::Create("搜索 / 刷新", Size(200, 46), [this]() {
            if (!lobby_.Discovering())
            {
                if (!lobby_.StartDiscovery("访客"))
                {
                    Toast::Show(this, lobby_.LastError());
                    RefreshUi();
                    return;
                }
            }
            lobby_.RefreshRooms();
            RefreshUi();
        });
        guest_refresh_->setPosition(800.0f, 540.0f);
        addChild(guest_refresh_);

        guest_leave_ = FlatButton::Create("离开房间", Size(180, 46), [this]() {
            lobby_.LeaveGuest();
            guest_ready_ = false;
            RefreshUi();
        });
        guest_leave_->setPosition(1080.0f, 540.0f);
        addChild(guest_leave_);

        guest_status_ = theme::MakeWrappedLabel("点击搜索房间，或使用下方手动直连", 16.0f, 500.0f,
                                                Color3B(205, 210, 225));
        guest_status_->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
        guest_status_->setAlignment(TextHAlignment::CENTER);
        guest_status_->setPosition(950, 474);
        addChild(guest_status_);

        guest_ready_button_ = FlatButton::Create("准备", Size(220, 46), [this]() {
            if (!lobby_.GuestJoined())
            {
                return;
            }
            const bool next = !guest_ready_;
            if (lobby_.ReadyGuest(next))
            {
                guest_ready_ = next;
            }
            RefreshUi();
        });
        guest_ready_button_->SetAccent(true);
        guest_ready_button_->setPosition(820, 191);
        addChild(guest_ready_button_);

        guest_resume_ = FlatButton::Create("继续访客存档", Size(220, 46), [this]() {
            guest_ready_ = false;
            if (!lobby_.ResumeGuestFromSave())
            {
                Toast::Show(this, lobby_.LastError());
            }
            RefreshUi();
        });
        guest_resume_->setPosition(1080, 191);
        addChild(guest_resume_);

        direct_hint_ = theme::MakeLabel(
            "手动直连：输入「房主IP/端口/房间号」，例如 127.0.0.1/26888/100001，按回车连接",
            15.0f, theme::kText);
        direct_hint_->setPosition(kDesignWidth * 0.5f, 118.0f);
        addChild(direct_hint_);

        direct_input_ = theme::MakeLabel("输入：", 18.0f, theme::kGold);
        direct_input_->setPosition(kDesignWidth * 0.5f, 80.0f);
        addChild(direct_input_);

        auto* keyboard = EventListenerKeyboard::create();
        keyboard->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
            OnKeyPressed(code);
        };
        getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);

        schedule([this](float) {
            lobby_.Poll();
            RefreshUi();
        }, "online_lobby");
        RefreshUi();
        return true;
    }

    void onExit() override
    {
        unschedule("online_lobby");
        unschedule("online_rooms");
        Layer::onExit();
    }

private:
    void OnStartAdventureClick()
    {
        if (!lobby_.BothReady())
        {
            Toast::Show(this, "需要所有在场玩家都准备后才能开始冒险");
            RefreshUi();
            return;
        }
        if (!lobby_.StartAdventure())
        {
            Toast::Show(this, lobby_.LastError());
            RefreshUi();
            return;
        }
        EnterOnlineMapScene();
    }

    void EnterOnlineMapScene()
    {
        if (entering_)
        {
            return;
        }
        entering_ = true;
        RefreshUi();
        scheduleOnce([](float) { SceneRouter::GoToOnlineMap(); }, 0.0f, "online_enter_map");
    }

    void OnKeyPressed(EventKeyboard::KeyCode code)
    {
        char ch = '\0';
        switch (code)
        {
        case EventKeyboard::KeyCode::KEY_0: ch = '0'; break;
        case EventKeyboard::KeyCode::KEY_1: ch = '1'; break;
        case EventKeyboard::KeyCode::KEY_2: ch = '2'; break;
        case EventKeyboard::KeyCode::KEY_3: ch = '3'; break;
        case EventKeyboard::KeyCode::KEY_4: ch = '4'; break;
        case EventKeyboard::KeyCode::KEY_5: ch = '5'; break;
        case EventKeyboard::KeyCode::KEY_6: ch = '6'; break;
        case EventKeyboard::KeyCode::KEY_7: ch = '7'; break;
        case EventKeyboard::KeyCode::KEY_8: ch = '8'; break;
        case EventKeyboard::KeyCode::KEY_9: ch = '9'; break;
        case EventKeyboard::KeyCode::KEY_PERIOD: ch = '.'; break;
        case EventKeyboard::KeyCode::KEY_SLASH: ch = '/'; break;
        case EventKeyboard::KeyCode::KEY_BACKSPACE:
            if (!direct_text_.empty())
            {
                direct_text_.pop_back();
            }
            RefreshDirectLabel();
            return;
        case EventKeyboard::KeyCode::KEY_ENTER:
            ConnectDirect();
            return;
        default:
            return;
        }
        if (ch != '\0' && direct_text_.size() < 64)
        {
            direct_text_.push_back(ch);
            RefreshDirectLabel();
        }
    }

    void RefreshDirectLabel()
    {
        direct_input_->setString("输入：" + (direct_text_.empty() ? "（等待键盘输入）" : direct_text_));
        theme::FitLabelToBox(direct_input_, 850, 29);
    }

    void ConnectDirect()
    {
        std::string address;
        std::uint16_t port = 0;
        cts::protocol::RoomId room = 0;
        if (!ParseDirectInput(direct_text_, address, port, room))
        {
            Toast::Show(this, "格式应为 地址/端口/房间号，例如 127.0.0.1/26888/100001");
            return;
        }
        guest_ready_ = false;
        if (!lobby_.JoinDirect(address, port, room))
        {
            Toast::Show(this, lobby_.LastError());
        }
        RefreshUi();
    }

    void JoinRoomClick(const cts::network::DiscoveredRoom& room)
    {
        if (!lobby_.JoinRoom(room))
        {
            Toast::Show(this, lobby_.LastError());
            RefreshUi();
            return;
        }
        guest_ready_ = false;
        RefreshUi();
    }

    void RefreshUi()
    {
        if (entering_)
        {
            return;
        }
        if (lobby_.Hosting() && lobby_.HostAdventureStarted())
        {
            EnterOnlineMapScene();
            return;
        }
        if (lobby_.GuestAdventureStarted())
        {
            EnterOnlineMapScene();
            return;
        }
        std::string host_text;
        if (!lobby_.Hosting())
        {
            host_text = "创建房间后，队友可在局域网中搜索加入。";
            host_create_->SetEnabled(true);
            host_ready_button_->SetEnabled(false);
            host_start_->SetEnabled(false);
            host_stop_->SetEnabled(false);
            host_resume_->SetEnabled(lobby_.HasHostSave());
        }
        else
        {
            const auto state = lobby_.HostRoomState();
            const int joined = static_cast<int>(state.players.size());
            std::string guest_text = joined <= 1 ? "等待访客加入"
                                                  : "当前玩家 " + std::to_string(joined) + "/4";
            host_text = "房间 " + std::to_string(lobby_.HostRoomId()) + "    " + guest_text +
                        "\nTCP " + std::to_string(lobby_.HostTcpPort()) +
                        "    UDP " + std::to_string(lobby_.HostDiscoveryPort()) +
                        "\n" + (lobby_.BothReady() ? "所有在场玩家已准备" :
                                host_ready_ ? "房主已准备" : "房主未准备");
            host_create_->SetEnabled(false);
            host_ready_button_->SetEnabled(true);
            host_ready_button_->SetText(host_ready_ ? "取消准备" : "准备");
            host_start_->SetEnabled(lobby_.BothReady());
            host_stop_->SetEnabled(true);
            host_resume_->SetEnabled(false);
        }
        host_status_->setString(host_text);
        theme::FitLabelToBox(host_status_, 500, 96);
        const auto seed = lobby_.HostAdventureSeed();
        seed_label_->setString(seed ? "冒险种子：" + std::to_string(*seed) : "创建房间后生成种子");
        theme::FitLabelToBox(seed_label_, 272, 30);
        seed_roll_->SetEnabled(seed.has_value() && !lobby_.HostAdventureStarted());

        RefreshGuestUi();
        theme::FitLabelToBox(guest_status_, 500, 68);
        RefreshRoomButtons();
    }

    void RefreshGuestUi()
    {
        if (lobby_.GuestAdventureStarted())
        {
            EnterOnlineMapScene();
            return;
        }
        if (lobby_.GuestJoined())
        {
            const auto state = lobby_.GuestRoomState();
            int joined = 0;
            int ready = 0;
            if (state.has_value())
            {
                joined = static_cast<int>(state->players.size());
                for (const auto& player : state->players)
                {
                    if (player.ready)
                    {
                        ++ready;
                    }
                }
            }
            std::string text = "已加入房间（" + std::to_string(joined) + "/4），已准备 " +
                               std::to_string(ready) + " 人";
            if (lobby_.BothReady())
            {
                text += "\n所有在场玩家已准备，等待房主点击“开始冒险”。";
            }
            if (!lobby_.LastError().empty())
            {
                text += "\n" + lobby_.LastError();
            }
            guest_status_->setString(text);
            guest_ready_button_->SetEnabled(true);
            guest_ready_button_->SetText(guest_ready_ ? "取消准备" : "准备");
            guest_leave_->SetEnabled(true);
            guest_refresh_->SetEnabled(false);
            return;
        }
        guest_ready_button_->SetEnabled(false);
        guest_ready_button_->SetText("准备");
        guest_resume_->SetEnabled(lobby_.HasGuestSave() && lobby_.GuestClient() == nullptr);
        if (lobby_.GuestClient() != nullptr)
        {
            std::string text = "正在连接房主并加入房间...";
            if (!lobby_.LastError().empty())
            {
                text = lobby_.LastError();
            }
            guest_status_->setString(text);
            guest_leave_->SetEnabled(true);
            guest_refresh_->SetEnabled(false);
            return;
        }
        std::string text = lobby_.Discovering() ? "正在搜索局域网房间..." :
                                                  "点击搜索房间，或使用下方手动直连";
        if (!lobby_.LastError().empty())
        {
            text += "\n" + lobby_.LastError();
        }
        guest_status_->setString(text);
        guest_leave_->SetEnabled(lobby_.Discovering());
        guest_refresh_->SetEnabled(true);
    }

    void RefreshRoomButtons()
    {
        const std::string key = RoomKey(lobby_.Rooms());
        if (key == room_key_)
        {
            return;
        }
        room_key_ = key;
        if (!rooms_rebuild_pending_)
        {
            rooms_rebuild_pending_ = true;
            scheduleOnce([this](float) { RebuildRoomButtons(); }, 0.0f, "online_rooms");
        }
    }

    void RebuildRoomButtons()
    {
        rooms_rebuild_pending_ = false;
        room_key_ = RoomKey(lobby_.Rooms());
        shown_rooms_ = lobby_.Rooms();
        for (auto* button : room_buttons_)
        {
            if (button != nullptr)
            {
                button->removeFromParentAndCleanup(true);
            }
        }
        room_buttons_.clear();
        const std::size_t count = shown_rooms_.size() < 5 ? shown_rooms_.size() : 5;
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto room = shown_rooms_[i];
            std::string text = room.hostName + " · 房间 " + std::to_string(room.room) + " · " +
                               std::to_string(static_cast<int>(room.playerCount)) + "/" +
                               std::to_string(static_cast<int>(room.maxPlayers));
            if (!room.joinable)
            {
                text += "（不可加入）";
            }
            auto* button = FlatButton::Create(text, Size(500, 38), [this, room]() {
                JoinRoomClick(room);
            });
            button->SetFontSize(15.0f);
            button->setPosition(950.0f, 412.0f - static_cast<float>(i) * 42.0f);
            addChild(button);
            room_buttons_.push_back(button);
        }
    }

    cts::network::OnlineLobby& lobby_;
    bool host_ready_ = false;
    bool guest_ready_ = false;
    bool entering_ = false;
    std::string direct_text_;
    std::string room_key_;
    bool rooms_rebuild_pending_ = false;
    std::vector<cts::network::DiscoveredRoom> shown_rooms_;
    std::vector<FlatButton*> room_buttons_;
    Label* host_status_ = nullptr;
    Label* seed_label_ = nullptr;
    FlatButton* seed_roll_ = nullptr;
    Label* guest_status_ = nullptr;
    Label* direct_hint_ = nullptr;
    Label* direct_input_ = nullptr;
    FlatButton* host_create_ = nullptr;
    FlatButton* host_ready_button_ = nullptr;
    FlatButton* host_start_ = nullptr;
    FlatButton* host_stop_ = nullptr;
    FlatButton* host_resume_ = nullptr;
    FlatButton* guest_refresh_ = nullptr;
    FlatButton* guest_leave_ = nullptr;
    FlatButton* guest_ready_button_ = nullptr;
    FlatButton* guest_resume_ = nullptr;
};

}  // namespace

Scene* CreateOnlineScene()
{
    auto* scene = Scene::create();
    if (auto* layer = OnlineLayer::Create())
    {
        scene->addChild(layer);
    }
    return scene;
}

}  // namespace cocosthespire
