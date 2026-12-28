/***************************************************************************
  文件名称：OnlineScene.cpp
  功    能：实现处理联机大厅的发现、直连、准备和恢复。
  调用关系：由游戏场景模块编译，主要使用 MusicManager、Constants、UIEditBox 中的声明。
  说    明：本文件属于游戏场景模块，负责处理联机大厅的发现、直连、准备和恢复。
 ***************************************************************************/
#include "Audio/MusicManager.h"
#include "Common/Constants.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#if defined(__ANDROID__)
#include <android/log.h>
#include "ui/UIEditBox/UIEditBox.h"
#endif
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

/***************************************************************************
  函数名称：RoomKey
  功    能：取得房间键。
  输入参数：rooms：房间进度。
  返 回 值：房间键对应的文本。
  说    明：处理过程中调用 room.StableKey。
 ***************************************************************************/
std::string RoomKey(const std::vector<cts::network::DiscoveredRoom>& rooms) {
  std::string key;
  for (const auto& room : rooms) {
    key += room.StableKey();
    key += "|";
    key += room.joinable ? "1" : "0";
    key += "|";
    key += std::to_string(static_cast<int>(room.playerCount));
    key += ";";
  }
  return key;
}

/***************************************************************************
  类型名称：OnlineLayer
  功    能：组织处理联机大厅的发现、直连、准备和恢复所需的界面和事件处理。
  说    明：继承 Cocos2d-x 的 Layer，通过场景树管理子节点。
 ***************************************************************************/
class OnlineLayer : public Layer {
 public:
  /***************************************************************************
    函数名称：OnlineLayer
    功    能：初始化 OnlineLayer 对象。
    输入参数：无。
    返 回 值：无。
    说    明：由 OnlineLayer 提供，使用当前实例的状态。
   ***************************************************************************/
  OnlineLayer() : lobby_(OnlineGame::Get().lobby()) {}

  /***************************************************************************
    函数名称：Create
    功    能：创建联机图层。
    输入参数：无。
    返 回 值：创建的联机图层节点指针，失败时返回 nullptr。
    说    明：由场景树管理节点的生命周期。
   ***************************************************************************/
  static OnlineLayer* Create() {
    auto* layer = new (std::nothrow) OnlineLayer();
    if (layer != nullptr && layer->init()) {
      layer->autorelease();
      return layer;
    }
    CC_SAFE_DELETE(layer);
    return nullptr;
  }

  /***************************************************************************
    函数名称：init
    功    能：初始化联机图层的界面节点和交互状态。
    输入参数：无。
    返 回 值：初始化成功时为 true，否则为 false。
    说    明：处理过程中调用 Layer::init、theme::AddBackground、MusicManager::Get。
   ***************************************************************************/
  bool init() override {
    if (!Layer::init()) {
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
      if (lobby_.Hosting()) {
        return;
      }
      host_ready_ = false;
      try {
        const auto seed = cts::network::OnlineLobby::RollAdventureSeed();
        if (!lobby_.StartAdventureHost("联机房间", "房主", seed)) {
          Toast::Show(this, lobby_.LastError());
        }
      } catch (const std::exception&) {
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
      if (!lobby_.Hosting()) {
        return;
      }
      const bool next = !host_ready_;
      if (lobby_.ReadyHost(next)) {
        host_ready_ = next;
      }
      RefreshUi();
    });
    host_ready_button_->setPosition(200, 293);
    addChild(host_ready_button_);

    host_start_ = FlatButton::Create("开始冒险", Size(220, 50),
                                     [this]() { OnStartAdventureClick(); });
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
      if (!lobby_.RestoreHostFromSave()) {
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
      if (lobby_.GuestDisconnected() ||
          lobby_.GuestRejectReason() != cts::protocol::JoinRejectReason::None) {
        lobby_.LeaveGuest();
      }
      if (!lobby_.Discovering()) {
        if (!lobby_.StartDiscovery("访客")) {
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

    guest_status_ =
        theme::MakeWrappedLabel("点击搜索房间，或使用下方手动直连", 16.0f,
                                500.0f, Color3B(205, 210, 225));
    guest_status_->setAnchorPoint(Vec2::ANCHOR_MIDDLE);
    guest_status_->setAlignment(TextHAlignment::CENTER);
    guest_status_->setPosition(950, 474);
    addChild(guest_status_);

    guest_ready_button_ = FlatButton::Create("准备", Size(220, 46), [this]() {
      if (!lobby_.GuestJoined()) {
        return;
      }
      const bool next = !guest_ready_;
      if (lobby_.ReadyGuest(next)) {
        guest_ready_ = next;
      }
      RefreshUi();
    });
    guest_ready_button_->SetAccent(true);
    guest_ready_button_->setPosition(820, 191);
    addChild(guest_ready_button_);

    guest_resume_ = FlatButton::Create("继续访客存档", Size(220, 46), [this]() {
      guest_ready_ = false;
      if (!lobby_.ResumeGuestFromSave()) {
        Toast::Show(this, lobby_.LastError());
      }
      RefreshUi();
    });
    guest_resume_->setPosition(1080, 191);
    addChild(guest_resume_);

#if defined(__ANDROID__)
    auto* direct =
        FlatButton::Create("手动直连 · 输入房主 IP / 端口 / 房间号",
                           Size(840, 64), [this]() { ShowDirectInput(); });
    direct->setPosition(640, 98);
    addChild(direct);
#else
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
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard,
                                                                 this);

#endif
    schedule(
        [this](float) {
          lobby_.Poll();
          RefreshUi();
        },
        "online_lobby");
    RefreshUi();
    return true;
  }

  /***************************************************************************
    函数名称：onExit
    功    能：离开场景树时处理联机图层的生命周期。
    输入参数：无。
    返 回 值：无。
    说    明：由 Cocos2d-x 在节点退出场景树时调用。
   ***************************************************************************/
  void onExit() override {
    unschedule("online_lobby");
    unschedule("online_rooms");
    Layer::onExit();
  }

 private:
  /***************************************************************************
    函数名称：OnStartAdventureClick
    功    能：响应开始冒险点击操作。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 lobby_.BothReady、Toast::Show、RefreshUi。
   ***************************************************************************/
  void OnStartAdventureClick() {
    if (!lobby_.BothReady()) {
      Toast::Show(this, "需要双方都准备后才能开始冒险");
      RefreshUi();
      return;
    }
    if (!lobby_.StartAdventure()) {
      Toast::Show(this, lobby_.LastError());
      RefreshUi();
      return;
    }
    EnterOnlineMapScene();
  }

  /***************************************************************************
    函数名称：EnterOnlineMapScene
    功    能：进入联机地图场景。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 RefreshUi、scheduleOnce。
   ***************************************************************************/
  void EnterOnlineMapScene() {
    if (entering_) {
      return;
    }
    entering_ = true;
    RefreshUi();
    scheduleOnce([](float) { SceneRouter::GoToOnlineMap(); }, 0.0f,
                 "online_enter_map");
  }

#if defined(__ANDROID__)
  /***************************************************************************
    函数名称：ShowDirectInput
    功    能：显示直接输入。
    输入参数：无。
    返 回 值：无。
    说    明：输入框复用引擎原生EditText，关闭面板时由EditBox收起键盘。
   ***************************************************************************/
  void ShowDirectInput() {
    if (direct_panel_) return;
    if (lobby_.GuestJoined()) {
      Toast::Show(this, "请先离开当前房间");
      return;
    }
    direct_panel_ = LayerColor::create(Color4B(0, 0, 0, 195));
    addChild(direct_panel_, 100);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [](Touch*, Event*) { return true; };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                 direct_panel_);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, Rect(105, 482, 1070, 215), 12, theme::kPanelFill,
                     theme::kPanelBorder);
    theme::DrawPanel(panel, Rect(155, 548, 970, 64), 8, theme::kPanelFillLight,
                     theme::kPanelBorder);
    direct_panel_->addChild(panel);
    auto* input = ui::EditBox::create(Size(930, 60), "");
    if (!input) {
      direct_panel_->removeFromParent();
      direct_panel_ = nullptr;
      Toast::Show(this, "无法打开输入框，请重试");
      return;
    }
    input->setPosition(Vec2(640, 580));
    input->setFont("sans-serif", 24);
    input->setFontColor(theme::kGold);
    input->setInputMode(ui::EditBox::InputMode::URL);
    input->setMaxLength(64);
    input->setPlaceHolder("IP/端口/房间号");
    input->setText(direct_text_.c_str());
    direct_panel_->addChild(input);
    auto* hint =
        theme::MakeLabel("输入或长按粘贴  IP/端口/房间号", 20, theme::kText);
    hint->setPosition(640, 518);
    direct_panel_->addChild(hint);
    auto* clear = FlatButton::Create("清空", Size(180, 50), [input]() {
      input->setText("");
      input->openKeyboard();
    });
    clear->setPosition(370, 655);
    direct_panel_->addChild(clear);
    auto* cancel = FlatButton::Create("取消", Size(180, 50), [this, input]() {
      direct_text_ = input->getText();
      direct_panel_->removeFromParent();
      direct_panel_ = nullptr;
    });
    cancel->setPosition(910, 655);
    direct_panel_->addChild(cancel);
    auto* connect =
        FlatButton::Create("连接", Size(240, 50), [this, input, hint]() {
          direct_text_ = input->getText();
          if (!ConnectDirect()) {
            hint->setString("检查 IPv4、端口（1–65535）和房间号");
            return;
          }
          direct_panel_->removeFromParent();
          direct_panel_ = nullptr;
        });
    connect->SetAccent(true);
    connect->setPosition(640, 655);
    direct_panel_->addChild(connect);
    input->openKeyboard();
  }
#else
  /***************************************************************************
    函数名称：OnKeyPressed
    功    能：响应键按下操作。
    输入参数：code：用于区分错误或状态的编号。
    返 回 值：无。
    说    明：处理过程中调用 direct_text_.pop_back、RefreshDirectLabel、ConnectDirect。
   ***************************************************************************/
  void OnKeyPressed(EventKeyboard::KeyCode code) {
    char ch = '\0';
    switch (code) {
      case EventKeyboard::KeyCode::KEY_0:
        ch = '0';
        break;
      case EventKeyboard::KeyCode::KEY_1:
        ch = '1';
        break;
      case EventKeyboard::KeyCode::KEY_2:
        ch = '2';
        break;
      case EventKeyboard::KeyCode::KEY_3:
        ch = '3';
        break;
      case EventKeyboard::KeyCode::KEY_4:
        ch = '4';
        break;
      case EventKeyboard::KeyCode::KEY_5:
        ch = '5';
        break;
      case EventKeyboard::KeyCode::KEY_6:
        ch = '6';
        break;
      case EventKeyboard::KeyCode::KEY_7:
        ch = '7';
        break;
      case EventKeyboard::KeyCode::KEY_8:
        ch = '8';
        break;
      case EventKeyboard::KeyCode::KEY_9:
        ch = '9';
        break;
      case EventKeyboard::KeyCode::KEY_PERIOD:
        ch = '.';
        break;
      case EventKeyboard::KeyCode::KEY_SLASH:
        ch = '/';
        break;
      case EventKeyboard::KeyCode::KEY_BACKSPACE:
        if (!direct_text_.empty()) {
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
    if (ch != '\0' && direct_text_.size() < 64) {
      direct_text_.push_back(ch);
      RefreshDirectLabel();
    }
  }

  /***************************************************************************
    函数名称：RefreshDirectLabel
    功    能：更新直接标签的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 direct_input_->setString、theme::FitLabelToBox。
   ***************************************************************************/
  void RefreshDirectLabel() {
    direct_input_->setString(
        "输入：" + (direct_text_.empty() ? "（等待键盘输入）" : direct_text_));
    theme::FitLabelToBox(direct_input_, 850, 29);
  }

#endif
  // 触摸和键盘入口共用解析及加入流程，输入错误时保留编辑内容。
  /***************************************************************************
    函数名称：ConnectDirect
    功    能：连接直接。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 cts::network::ParseDirectInput、Toast::Show、lobby_.JoinDirect。
   ***************************************************************************/
  bool ConnectDirect() {
    std::string address;
    std::uint16_t port = 0;
    cts::protocol::RoomId room = 0;
    if (!cts::network::ParseDirectInput(direct_text_, address, port, room)) {
      Toast::Show(this, "格式应为 IPv4/端口/房间号");
      return false;
    }
    guest_ready_ = false;
    if (!lobby_.JoinDirect(address, port, room)) {
      Toast::Show(this, lobby_.LastError());
    }
    RefreshUi();
    return true;
  }

  /***************************************************************************
    函数名称：JoinRoomClick
    功    能：加入房间点击。
    输入参数：room：房间标识。
    返 回 值：无。
    说    明：处理过程中调用 lobby_.JoinRoom、Toast::Show、lobby_.LastError。
   ***************************************************************************/
  void JoinRoomClick(const cts::network::DiscoveredRoom& room) {
    if (!lobby_.JoinRoom(room)) {
      Toast::Show(this, lobby_.LastError());
      RefreshUi();
      return;
    }
    guest_ready_ = false;
    RefreshUi();
  }

  /***************************************************************************
    函数名称：RefreshUi
    功    能：更新界面的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 lobby_.Hosting、lobby_.HostAdventureStarted、EnterOnlineMapScene。
   ***************************************************************************/
  void RefreshUi() {
    if (entering_) {
      return;
    }
    if (lobby_.Hosting() && lobby_.HostAdventureStarted()) {
      EnterOnlineMapScene();
      return;
    }
    if (lobby_.GuestAdventureStarted()) {
      EnterOnlineMapScene();
      return;
    }
    std::string host_text;
    if (!lobby_.Hosting()) {
      next_address_refresh_ = {};
      host_text = "创建房间后，队友可在局域网中搜索加入。";
      host_create_->SetEnabled(true);
      host_ready_button_->SetEnabled(false);
      host_start_->SetEnabled(false);
      host_stop_->SetEnabled(false);
      host_resume_->SetEnabled(lobby_.HasHostSave());
    } else {
      const auto state = lobby_.HostRoomState();
      const auto now = std::chrono::steady_clock::now();
      if (now >= next_address_refresh_) {
        next_address_refresh_ = now + std::chrono::seconds(2);
        const auto addresses = cts::network::ListLocalIPv4Addresses();
#if defined(__ANDROID__)
        const auto previous = host_address_;
#endif
        host_address_.clear();
        for (const auto& address : addresses) {
          if (!host_address_.empty()) host_address_ += "  ";
          host_address_ += address;
          if (host_address_.size() >= 32) break;
        }
#if defined(__ANDROID__)
        if (host_address_ != previous) {
          __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "local IPv4=%s",
                              host_address_.c_str());
        }
#endif
      }
      const auto ready =
          std::count_if(state.players.begin(), state.players.end(),
                        [](const auto& player) { return player.ready; });
      const auto connected =
          std::count_if(state.players.begin(), state.players.end(),
                        [](const auto& player) { return player.connected; });
      host_text = host_address_.empty() ? "未找到局域网地址，请检查 Wi-Fi"
                                        : host_address_;
      host_text += "\nTCP " + std::to_string(lobby_.HostTcpPort()) +
                   "   房间 " + std::to_string(lobby_.HostRoomId()) +
                   "\n已连接 " + std::to_string(connected) + "/" +
                   std::to_string(cts::protocol::kDiscoveryMaxPlayers) +
                   "   已准备 " + std::to_string(ready) + " 人";
      if (state.players.size() > static_cast<std::size_t>(connected)) {
        host_text += " · 等待队友重连";
      }
      if (!lobby_.HostDiscoveryPort()) host_text += " · 请用手动直连";
      for (const auto& player : state.players) {
        if (player.isHost) host_ready_ = player.ready;
      }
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
    seed_label_->setString(seed ? "冒险种子：" + std::to_string(*seed)
                                : "创建房间后生成种子");
    theme::FitLabelToBox(seed_label_, 272, 30);
    seed_roll_->SetEnabled(seed.has_value() && !lobby_.HostAdventureStarted());

    RefreshGuestUi();
    theme::FitLabelToBox(guest_status_, 500, 68);
    RefreshRoomButtons();
  }

  /***************************************************************************
    函数名称：RefreshGuestUi
    功    能：更新访客界面的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 lobby_.GuestAdventureStarted、EnterOnlineMapScene、lobby_.GuestJoined。
   ***************************************************************************/
  void RefreshGuestUi() {
    if (lobby_.GuestAdventureStarted()) {
      EnterOnlineMapScene();
      return;
    }
    if (lobby_.GuestJoined()) {
      const auto state = lobby_.GuestRoomState();
      int joined = 0;
      int ready = 0;
      if (state.has_value()) {
        for (const auto& player : state->players) {
          if (player.connected) ++joined;
          if (player.player == cts::protocol::kGuestPlayer)
            guest_ready_ = player.ready;
          if (player.ready) {
            ++ready;
          }
        }
      }
      std::string text = "已加入房间（" + std::to_string(joined) + "/" +
                         std::to_string(cts::protocol::kDiscoveryMaxPlayers) +
                         "），已准备 " + std::to_string(ready) + " 人";
      if (ready == cts::protocol::kDiscoveryMaxPlayers) {
        text += "\n双方已准备，等待房主点击“开始冒险”。";
      }
      if (!lobby_.LastError().empty()) {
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
    const bool retry =
        lobby_.GuestDisconnected() ||
        lobby_.GuestRejectReason() != cts::protocol::JoinRejectReason::None;
    guest_resume_->SetEnabled(lobby_.HasGuestSave() &&
                              (lobby_.GuestClient() == nullptr || retry));
    if (lobby_.GuestClient() != nullptr) {
      std::string text = "正在连接房主并加入房间...";
      if (!lobby_.LastError().empty()) {
        text = lobby_.LastError();
      }
      guest_status_->setString(text);
      guest_leave_->SetEnabled(true);
      guest_refresh_->SetEnabled(retry);
      return;
    }
    std::string text = lobby_.Discovering()
                           ? "正在搜索局域网房间..."
                           : "点击搜索房间，或使用下方手动直连";
    if (!lobby_.LastError().empty()) {
      text += "\n" + lobby_.LastError();
    }
    guest_status_->setString(text);
    guest_leave_->SetEnabled(lobby_.Discovering());
    guest_refresh_->SetEnabled(true);
  }

  /***************************************************************************
    函数名称：RefreshRoomButtons
    功    能：更新房间按钮的显示状态。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 RoomKey、lobby_.Rooms、scheduleOnce。
   ***************************************************************************/
  void RefreshRoomButtons() {
    const std::string key = RoomKey(lobby_.Rooms());
    if (key == room_key_) {
      return;
    }
    room_key_ = key;
    if (!rooms_rebuild_pending_) {
      rooms_rebuild_pending_ = true;
      scheduleOnce([this](float) { RebuildRoomButtons(); }, 0.0f,
                   "online_rooms");
    }
  }

  /***************************************************************************
    函数名称：RebuildRoomButtons
    功    能：重建房间按钮。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 RoomKey、lobby_.Rooms、button->removeFromParentAndCleanup。
   ***************************************************************************/
  void RebuildRoomButtons() {
    rooms_rebuild_pending_ = false;
    room_key_ = RoomKey(lobby_.Rooms());
    shown_rooms_ = lobby_.Rooms();
    for (auto* button : room_buttons_) {
      if (button != nullptr) {
        button->removeFromParentAndCleanup(true);
      }
    }
    room_buttons_.clear();
    const std::size_t count = shown_rooms_.size() < 5 ? shown_rooms_.size() : 5;
    for (std::size_t i = 0; i < count; ++i) {
      const auto room = shown_rooms_[i];
      std::string text =
          room.hostName + " · 房间 " + std::to_string(room.room) + " · " +
          std::to_string(static_cast<int>(room.playerCount)) + "/" +
          std::to_string(static_cast<int>(room.maxPlayers));
      if (!room.joinable) {
        text += "（不可加入）";
      }
      auto* button = FlatButton::Create(
          text, Size(500, 38), [this, room]() { JoinRoomClick(room); });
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
  std::string host_address_;
  std::chrono::steady_clock::time_point next_address_refresh_;
  bool rooms_rebuild_pending_ = false;
  std::vector<cts::network::DiscoveredRoom> shown_rooms_;
  std::vector<FlatButton*> room_buttons_;
  Label* host_status_ = nullptr;
  Label* seed_label_ = nullptr;
  FlatButton* seed_roll_ = nullptr;
  Label* guest_status_ = nullptr;
#if defined(__ANDROID__)
  LayerColor* direct_panel_ = nullptr;
#else
  Label* direct_hint_ = nullptr;
  Label* direct_input_ = nullptr;
#endif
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

/***************************************************************************
  函数名称：CreateOnlineScene
  功    能：创建联机场景。
  输入参数：无。
  返 回 值：创建的联机场景节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateOnlineScene() {
  auto* scene = Scene::create();
  if (auto* layer = OnlineLayer::Create()) {
    scene->addChild(layer);
  }
  return scene;
}

}  // namespace cocosthespire
