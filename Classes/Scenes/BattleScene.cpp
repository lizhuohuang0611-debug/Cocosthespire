/***************************************************************************
  文件名称：BattleScene.cpp
  功    能：实现组织战斗显示、玩家操作、联机轮询和事件动画。
  调用关系：单机使用 AdventureBattleView，联机使用 OnlineBattleView，
            两者均交给 BattleFacadeAdapter。
  说    明：命令回执决定操作是否完成，事件按调度顺序播放，场景退出时撤销回调。
 ***************************************************************************/
#include "Scenes/BattleScene.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "Audio/MusicManager.h"
#include "Common/AdventureSave.h"
#include "Common/BattleFacadeAdapter.h"
#include "Common/Constants.h"
#include "Common/GameSession.h"
#include "Common/OnlineGame.h"
#include "Common/RelicInfo.h"
#include "Common/SceneRouter.h"
#include "Common/TutorialRunContext.h"
#include "Content/Characters.h"
#include "Content/Potions/PotionCatalog.h"
#include "Integration/AdventureBattleView.h"
#include "Integration/OnlineBattleView.h"
#include "Mock/MockBattleClient.h"
#include "Network/AdventureRunHost.h"
#include "Network/ProtocolConversions.h"
#include "Scenes/Scenes.h"
#include "UI/BattleArt.h"
#include "UI/BattleMapPreview.h"
#include "UI/CardView.h"
#include "UI/HandLayout.h"
#include "UI/PotionBar.h"
#include "UI/RelicBar.h"
#include "UI/RunRecap.h"
#include "UI/Theme.h"
#include "UI/Toast.h"
#include "UI/TutorialOverlay.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

using battle_art::kPlayerX;
using battle_art::kOnlineSelfX;
constexpr float kPartyBarWidth = 176.f;
// 有格挡时在左侧为盾牌预留 32 像素。
constexpr float kAllyBarX = 38.f;
using battle_art::kPlayerY;
constexpr int kChoicePageSize = 6;
constexpr std::size_t kMaxQueuedPlays = 10;

/***************************************************************************
  函数名称：AddPartyBanner
  功    能：添加队伍横幅。
  输入参数：hero：角色节点；name：标识对象的名称；local：是否为本地玩家。
  返 回 值：标签指针。
  说    明：处理过程中调用 art::Plaque、plate->setPosition、theme::MakeLabel。
 ***************************************************************************/
Label* AddPartyBanner(Node* hero, const std::string& name, bool local) {
  // 名称与回合状态置于角色上方，下方显示生命和效果。
  if (auto* plate = art::Plaque(hero, 210, 46)) plate->setPosition(0, 116);
  auto* title = theme::MakeLabel((local ? "你 · " : "队友 · ") + name, 17,
                                 local ? theme::kGold : theme::kText);
  theme::FitLabelToBox(title, 110, 26);
  title->setPosition(-37, 116);
  hero->addChild(title, 1);
  auto* state = theme::MakeLabel("", 15);
  state->setPosition(59, 116);
  hero->addChild(state, 1);
  return state;
}

/***************************************************************************
  函数名称：UpdatePartyState
  功    能：更新队伍状态。
  输入参数：label：待更新的标签；alive：是否存活；ready：是否已结束本轮行动；
            player_turn：是否处于玩家行动阶段。
  返 回 值：无。
  说    明：处理过程中调用 label->setString、theme::SetLabelColor、Color3B。
 ***************************************************************************/
void UpdatePartyState(Label* label, bool alive, bool ready, bool player_turn) {
  label->setString(!alive         ? "已倒下"
                   : !player_turn ? "等待中"
                   : ready        ? "已结束"
                                  : "行动中");
  theme::SetLabelColor(label, !alive ? Color3B(245, 150, 137)
                              : (ready || !player_turn)
                                  ? theme::kTextDim
                                  : Color3B(192, 224, 174));
}

/***************************************************************************
  函数名称：OwnsChoice
  功    能：判断本地玩家是否需要回应当前选择。
  输入参数：state：当前战斗界面状态。
  返 回 值：选择有效且允许本地操作时为 true。
  说    明：以 pending_choice 的只读标记区分操作权限。
 ***************************************************************************/
bool OwnsChoice(const BattleViewState& state) {
  return state.pending_choice.active && !state.pending_choice.read_only;
}

/***************************************************************************
  函数名称：WaitsForAllyChoice
  功    能：判断本地玩家是否正在等待队友选择。
  输入参数：state：当前战斗界面状态。
  返 回 值：选择有效且只读时为 true。
  说    明：用于显示等待提示和限制出牌。
 ***************************************************************************/
bool WaitsForAllyChoice(const BattleViewState& state) {
  return state.pending_choice.active && state.pending_choice.read_only;
}

/***************************************************************************
  函数名称：IsTargetableEnemy
  功    能：检查敌人当前能否作为目标。
  输入参数：enemy：当前敌人。
  返 回 值：存活且未假死、逃跑或处于转阶段保护时为 true。
  说    明：只用于界面筛选，实际操作由核心验证。
 ***************************************************************************/
bool IsTargetableEnemy(const EnemyView& enemy) {
  return enemy.alive && !enemy.feigning && !enemy.escaped &&
         !enemy.transition_guard;
}

/***************************************************************************
  函数名称：EnemyDisplayName
  功    能：取得敌人显示名称。
  输入参数：enemy：当前敌人。
  返 回 值：敌人显示名称对应的文本。
  说    明：用于游戏场景中的组织战斗显示、玩家操作、联机轮询和事件动画。
 ***************************************************************************/
std::string EnemyDisplayName(const EnemyView& enemy) {
  std::string label = enemy.name;
  if (enemy.feigning)
    label += " · 假死";
  else if (enemy.phase > 1)
    label += " · 阶段 " + std::to_string(enemy.phase);
  if (enemy.transition_guard) label += " · 换阶段保护";
  return label;
}

/***************************************************************************
  函数名称：HandIndex
  功    能：取得手牌索引。
  输入参数：state：当前战斗界面状态；instance_id：卡牌实例编号。
  返 回 值：数值，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<int> HandIndex(const BattleViewState& state, int instance_id) {
  const auto found = std::find_if(state.hand.begin(), state.hand.end(),
                                  [instance_id](const auto& card) {
                                    return card.instance_id == instance_id;
                                  });
  if (found == state.hand.end()) return std::nullopt;
  return static_cast<int>(found - state.hand.begin());
}

/***************************************************************************
  函数名称：PileName
  功    能：取得牌堆名称。
  输入参数：kind：本次操作的类别。
  返 回 值：牌堆名称对应的文本指针。
  说    明：用于游戏场景中的组织战斗显示、玩家操作、联机轮询和事件动画。
 ***************************************************************************/
const char* PileName(PileKind kind) {
  switch (kind) {
    case PileKind::kDraw:
      return "抽牌堆";
    case PileKind::kDiscard:
      return "弃牌堆";
    case PileKind::kExhaust:
      return "消耗堆";
  }
  return "牌堆";
}

}  // namespace

/***************************************************************************
  函数名称：BattleScene::Create
  功    能：创建战斗场景。
  输入参数：tutorial：教程上下文。
  返 回 值：创建的战斗场景节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
BattleScene* BattleScene::Create(std::shared_ptr<TutorialRunContext> tutorial) {
  auto* scene = new (std::nothrow) BattleScene();
  if (scene != nullptr) scene->tutorial_ = std::move(tutorial);
  if (scene != nullptr && scene->init()) {
    scene->autorelease();
    return scene;
  }
  CC_SAFE_DELETE(scene);
  return nullptr;
}

/***************************************************************************
  函数名称：BattleScene::CreateOnline
  功    能：创建战斗场景。
  输入参数：无。
  返 回 值：创建的战斗场景节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
BattleScene* BattleScene::CreateOnline() {
  auto* scene = new (std::nothrow) BattleScene();
  if (scene != nullptr) {
    scene->online_ = true;
    if (scene->init()) {
      scene->autorelease();
      return scene;
    }
    CC_SAFE_DELETE(scene);
    return nullptr;
  }
  return nullptr;
}

/***************************************************************************
  函数名称：BattleScene::CreateBossTest
  功    能：构造首领测试。
  输入参数：config：本次操作的配置。
  返 回 值：战斗场景指针，未找到时返回 nullptr。
  说    明：处理过程中调用 GameSession::CreateBossTest、scene->init、scene->autorelease。
 ***************************************************************************/
BattleScene* BattleScene::CreateBossTest(const BossTestConfig& config) {
  auto* scene = new (std::nothrow) BattleScene();
  if (scene != nullptr) {
    scene->boss_test_config_ = config;
    scene->boss_test_session_ = GameSession::CreateBossTest(config);
    if (scene->boss_test_session_ && scene->init()) {
      scene->autorelease();
      return scene;
    }
    CC_SAFE_DELETE(scene);
  }
  return nullptr;
}

/***************************************************************************
  函数名称：BattleScene::init
  功    能：初始化战斗图层和客户端适配器。
  输入参数：无。
  返 回 值：图层初始化成功时为 true，基础图层初始化失败时为 false。
  说    明：按模式选择对应视图，联机缺少客户端时显示提示并安排返回大厅。
 ***************************************************************************/
bool BattleScene::init() {
  if (!Layer::init()) {
    return false;
  }
  art::Background(this, "arena", 198);

  if (online_) {
    auto& lobby = OnlineGame::Get().lobby();
    battle::IBattleClient* client = nullptr;
    battle::PlayerId local_player{1};
    if (lobby.Hosting() && lobby.HostClient() != nullptr &&
        lobby.HostBattleStarted()) {
      client = lobby.HostClient();
      local_player = battle::PlayerId{1};
      online_host_ = true;
    } else if (lobby.GuestClient() != nullptr) {
      client = lobby.GuestClient();
      const std::uint64_t self =
          static_cast<std::uint64_t>(lobby.GuestClient()->Self());
      local_player = battle::PlayerId{self == 0 ? 2 : self};
      online_host_ = false;
    }
    if (client == nullptr) {
      auto* error = theme::MakeLabel("联机战斗尚未开始，正在返回联机大厅",
                                     26.0f, theme::kHp);
      error->setPosition(kDesignWidth * 0.5f, kDesignHeight * 0.5f);
      addChild(error);
      scheduleOnce([](float) { SceneRouter::GoToOnline(); }, 1.5f,
                   "battle_start_failed");
      return true;
    }
    auto view = std::make_unique<OnlineBattleView>(*client);
    facade_ =
        std::make_unique<BattleFacadeAdapter>(std::move(view), local_player);
  } else {
    local_session_ = tutorial_            ? tutorial_->session.get()
                     : boss_test_session_ ? boss_test_session_.get()
                                          : &GameSession::Get();
    auto& session = *local_session_;
    // 正式单机流程：B 的 AdventureRun 已由地图进入当前房间，这里只启动/包装
    // 同一场战斗客户端，不另建第二份永久状态或假战斗。
    if (!boss_test_session_ && !session.HasActiveBattle()) {
      session.BeginBattle();
    }
    if (!session.HasActiveBattle() || session.battle_client() == nullptr) {
      if (boss_test_session_ || tutorial_) return false;
      auto* error =
          theme::MakeLabel("战斗启动失败，正在返回地图", 30.0f, theme::kHp);
      error->setPosition(kDesignWidth * 0.5f, kDesignHeight * 0.5f);
      addChild(error);
      scheduleOnce([](float) { SceneRouter::GoToMap(); }, 1.5f,
                   "battle_start_failed");
      return true;
    }
    std::function<void(const battle::BattleUpdate&)> observer;
    if (tutorial_)
      observer = [this](const auto& update) {
        tutorial_->controller.Observe(update);
      };
    auto view = std::make_unique<AdventureBattleView>(
        *session.battle_client(), session.current_enemy_lineup(),
        std::move(observer));
    facade_ = std::make_unique<BattleFacadeAdapter>(std::move(view));
  }

  bool boss_music = false;
  int stage = 1;
  if (!online_ && local_session_ != nullptr) {
    if (boss_test_session_) {
      // 全怪物测试包含普通/精英与各阶段 Boss：按所选遭遇决定曲池，
      // 第 3 阶段的普通/精英战同样允许抽到第三阶段专属曲。
      if (const auto* group = std::get_if<cts::content::EncounterGroup>(
              &boss_test_config_.encounter)) {
        stage = group->stage;
      } else {
        boss_music = true;
      }
    } else {
      const NodeType type = local_session_->current_node_type();
      boss_music = type == NodeType::kBoss || type == NodeType::kDragon;
      stage = local_session_->act() + 1;
    }
  }
  MusicManager::Get().PlayBattle(boss_music, stage);

  BuildTopBar();
  BuildPlayerArea();
  BuildEnemies();
  BuildHand();
  BuildBottomBar();
  BuildPauseOverlay();
  if (tutorial_) {
    tutorial_overlay_ = TutorialOverlay::Create(tutorial_);
    if (tutorial_overlay_) {
      // 敌人意图标记应避开教程控件。
      tutorial_overlay_->setPositionX(-170.0f);
      addChild(tutorial_overlay_, 1000);
    }
    tutorial_focus_ = DrawNode::create();
    addChild(tutorial_focus_, 999);
    // 上一条命令的动画结束后再展示下一步。
    schedule(
        [this](float) {
          if (tutorial_->exiting) return;
          if (tutorial_->controller.Step() == TutorialStep::Failed &&
              !facade_->GetState().battle_over && !battle_finished_) {
            battle_finished_ = true;
            SceneRouter::GoToTutorialEnd(tutorial_, false);
            return;
          }
          RefreshTutorial();
        },
        0.10f, "tutorial_overlay");
  }

  auto* keyboard = EventListenerKeyboard::create();
  keyboard->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
    if (abandon_confirmation_) {
      if (code == EventKeyboard::KeyCode::KEY_ESCAPE)
        CloseAbandonConfirmation();
      return;
    }
    if (inspection_panel_ != nullptr) {
      if (code == EventKeyboard::KeyCode::KEY_ESCAPE) CloseInspection();
      return;
    }
    if (code == EventKeyboard::KeyCode::KEY_SPACE) {
      OnEndTurn();
    } else if (code == EventKeyboard::KeyCode::KEY_F8) {
      ShowRunRecap();
    } else if (code == EventKeyboard::KeyCode::KEY_TAB) {
      if (log_view_ != nullptr) {
        log_view_->Toggle();
      }
    } else if (code == EventKeyboard::KeyCode::KEY_ESCAPE) {
      TogglePause();
    } else if (code == EventKeyboard::KeyCode::KEY_1) {
      // 小键盘 1：调试胜利。GLFW 把数字小键盘映射到普通数字键，因此两者都生效。
      if (online_) {
        if (online_host_ && !battle_finished_ && !resolving_ && !paused_ &&
            queued_plays_.empty() && !queued_end_turn_ &&
            !facade_->CombatActionPending() &&
            !facade_->GetState().pending_choice.active &&
            OnlineGame::Get().lobby().DebugWinAdventureBattle()) {
          facade_->Poll();
          ResolveEvents();
        }
      } else if (!tutorial_ && !boss_test_session_ && !battle_finished_ &&
                 !resolving_ && GameSession::Get().DebugWinBattle()) {
        facade_->Poll();
        ResolveEvents();
      }
    } else if (code == EventKeyboard::KeyCode::KEY_3) {
      // 小键盘 3：调试金币。
      if (!online_ && !tutorial_ && !boss_test_session_ &&
          GameSession::Get().DebugAddGold(999)) {
        Toast::Show(this, "金币 +999");
      }
    }
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);
  if (online_) {
    last_revision_ = facade_->Revision();
    online_battle_id_ = facade_->GetState().battle_id;
    schedule([this](float) { OnlineTick(); }, "online_battle_poll");
  }
  return true;
}

/***************************************************************************
  函数名称：BattleScene::onEnter
  功    能：在图层进入场景树时初始化画面。
  输入参数：无。
  返 回 值：无。
  说    明：有战斗接口时刷新控件并消费待播放事件。
 ***************************************************************************/
void BattleScene::onEnter() {
  Layer::onEnter();
  if (!facade_) {
    return;
  }
  RefreshAll();
  ResolveEvents();
}

/***************************************************************************
  函数名称：BattleScene::onExit
  功    能：在图层退出时停止调度并清理输入。
  输入参数：无。
  返 回 值：无。
  说    明：移除联机、教程、事件播放和战斗结束回调，再交给基类处理。
 ***************************************************************************/
void BattleScene::onExit() {
  unschedule("online_battle_poll");
  unschedule("tutorial_overlay");
  unschedule("battle_event");
  unschedule("battle_end");
  queued_plays_.clear();
  play_in_flight_.reset();
  Layer::onExit();
}

/***************************************************************************
  函数名称：BattleScene::OnlineBattleTitle
  功    能：取得联机战斗标题。
  输入参数：无。
  返 回 值：联机战斗标题对应的文本。
  说    明：处理过程中调用 OnlineGame::Get。
 ***************************************************************************/
std::string BattleScene::OnlineBattleTitle() {
  int floor = 1;
  int stage = 1;
  const cts::network::OnlineAdventureView view =
      OnlineGame::Get().lobby().AdventureView();
  if (view.floor > 0) {
    floor = view.floor;
  }
  if (view.stage > 0) {
    stage = view.stage;
  }
  std::string text = "联机合作 · 第 " + std::to_string(stage) + " 阶段 · 第 " +
                     std::to_string(floor) + " 层 · 战斗";
  return text;
}

/***************************************************************************
  函数名称：BattleScene::OnlineCharacterColor
  功    能：取得联机角色颜色。
  输入参数：seat：当前席位。
  返 回 值：cocos2d颜色3B。
  说    明：处理过程中调用 OnlineGame::Get、Color3B。
 ***************************************************************************/
cocos2d::Color3B BattleScene::OnlineCharacterColor(int seat) {
  const cts::network::OnlineAdventureView view =
      OnlineGame::Get().lobby().AdventureView();
  if (seat < 0 || static_cast<std::size_t>(seat) >= view.players.size()) {
    return Color3B(122, 62, 62);
  }
  const auto id = static_cast<cts::battle::CharacterDefinitionId>(
      view.players[static_cast<std::size_t>(seat)].character);
  if (id == cts::content::kSilentCharacter) {
    return Color3B(62, 104, 96);
  }
  if (id == cts::content::kRoninCharacter) {
    return Color3B(88, 78, 132);
  }
  return Color3B(122, 62, 62);
}

/***************************************************************************
  函数名称：BattleScene::OnlineCharacterName
  功    能：取得联机角色名称。
  输入参数：seat：当前席位。
  返 回 值：联机角色名称对应的文本。
  说    明：处理过程中调用 OnlineGame::Get、cts::content::FindCharacterInfo。
 ***************************************************************************/
std::string BattleScene::OnlineCharacterName(int seat) {
  const cts::network::OnlineAdventureView view =
      OnlineGame::Get().lobby().AdventureView();
  auto id = cts::content::kIroncladCharacter;
  if (seat >= 0 && static_cast<std::size_t>(seat) < view.players.size() &&
      view.players[static_cast<std::size_t>(seat)].character != 0) {
    id = static_cast<cts::battle::CharacterDefinitionId>(
        view.players[static_cast<std::size_t>(seat)].character);
  }
  if (const auto* info = cts::content::FindCharacterInfo(id)) {
    return std::string(info->name);
  }
  return "铁甲战士";
}

/***************************************************************************
  函数名称：BattleScene::OnlineRelicNames
  功    能：取得联机遗物名称。
  输入参数：无。
  返 回 值：文本列表。
  说    明：处理过程中调用 OnlineGame::Get、RelicName。
 ***************************************************************************/
std::vector<std::string> BattleScene::OnlineRelicNames() {
  std::vector<std::string> names;
  const cts::network::OnlineAdventureView view =
      OnlineGame::Get().lobby().AdventureView();
  const std::size_t seat = online_host_ ? 0 : 1;
  if (seat >= view.players.size()) {
    return names;
  }
  for (const auto relic : view.players[seat].relics) {
    names.push_back(
        RelicName(static_cast<cts::battle::RelicDefinitionId>(relic)));
  }
  return names;
}

/***************************************************************************
  函数名称：BattleScene::BuildTopBar
  功    能：组装堆顶栏区域的控件。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 DrawNode::create、bar->drawSolidRect、Vec2。
 ***************************************************************************/
void BattleScene::BuildTopBar() {
  auto* bar = DrawNode::create();
  bar->drawSolidRect(Vec2(0, 660), Vec2(kDesignWidth, kDesignHeight),
                     theme::ToColor4F(Color3B(16, 18, 26), 0.92f));
  bar->drawSegment(Vec2(0, 660), Vec2(kDesignWidth, 660), 1.0f,
                   theme::ToColor4F(Color3B(64, 70, 92)));
  addChild(bar, 20);

  const auto* test_group =
      std::get_if<cts::content::EncounterGroup>(&boss_test_config_.encounter);
  const auto* test_info =
      test_group ? cts::content::FindMonsterEncounter(*test_group) : nullptr;
  std::string title_text;
  if (boss_test_session_) {
    title_text = (test_info ? std::string(test_info->tag) + " 测试 · "
                            : "Boss 测试 · ") +
                 (boss_test_config_.custom     ? "自定义"
                  : boss_test_config_.practice ? "练习"
                                               : "原始") +
                 " · 种子 " + std::to_string(boss_test_config_.seed);
  } else if (online_) {
    title_text = OnlineBattleTitle();
  } else {
    title_text =
        local_session_->IsFinalMap()
            ? "最终地图 · 第 " +
                  std::to_string(local_session_->floor_number()) + " 层 · "
            : "第 " + std::to_string(local_session_->act() + 1) +
                  " 阶段 · 第 " +
                  std::to_string(local_session_->floor_number()) + " 层 · ";
    title_text += ToDisplayName(local_session_->current_node_type());
  }
  auto* title = theme::MakeLabel(title_text, 20.0f);
  title->setAnchorPoint(Vec2(0, 0.5f));
  theme::FitLabelToBox(title, boss_test_session_ ? 530 : 410, 34);
  title->setPosition(36.0f, 690.0f);
  addChild(title, 21);

  gold_label_ = theme::MakeLabel("", 18.0f, theme::kGold);
  gold_label_->setAnchorPoint(Vec2(0, 0.5f));
  gold_label_->setPosition(492.0f, 690.0f);
  if (!boss_test_session_)
    if (auto* coin = art::Icon(this, 13, 29, 21)) coin->setPosition(470, 690);
  addChild(gold_label_, 21);

  turn_label_ = theme::MakeLabel("第 1 回合", 18.0f, theme::kGold);
  turn_label_->setPosition(boss_test_session_ ? kDesignWidth * 0.5f : 600.0f,
                           690.0f);
  addChild(turn_label_, 21);

  if (!boss_test_session_ && !tutorial_) {
    auto* recap =
        FlatButton::Create("复盘", Size(112, 42), [this]() { ShowRunRecap(); });
    recap->setPosition(727.0f, 690.0f);
    addChild(recap, 21);
  }
  auto* map =
      FlatButton::Create("地图", Size(92, 42), [this]() { ShowBattleMap(); });
  map->setPosition(840.0f, 690.0f);
  addChild(map, 21);
  auto* deck = FlatButton::Create("完整牌组", Size(120, 42),
                                  [this]() { ShowPermanentDeck(); });
  deck->setPosition(958.0f, 690.0f);
  addChild(deck, 21);

  auto* log_button = FlatButton::Create("日志", Size(100, 42), [this]() {
    if (log_view_ != nullptr) {
      log_view_->Toggle();
    }
  });
  log_button->setPosition(1085.0f, 690.0f);
  addChild(log_button, 21);

  auto* menu_button =
      FlatButton::Create("菜单", Size(100, 42), [this]() { TogglePause(); });
  menu_button->setPosition(1200.0f, 690.0f);
  addChild(menu_button, 21);

  // 遗物单独占顶部栏下方一行，避免被右侧按钮挤掉。
  auto* relic_row = DrawNode::create();
  relic_row->drawSolidRect(Vec2(0, 624), Vec2(kDesignWidth, 660),
                           theme::ToColor4F(Color3B(20, 22, 32), 0.92f));
  relic_row->drawSegment(Vec2(0, 624), Vec2(kDesignWidth, 624), 1.0f,
                         theme::ToColor4F(Color3B(48, 52, 68)));
  addChild(relic_row, 20);

  relic_bar_ = RelicBar::Create();
  relic_bar_->setPosition(40.0f, 642.0f);
  if (online_) {
    relic_bar_->SetRelics(OnlineRelicNames());
  } else {
    relic_bar_->SetRelics(local_session_->relics());
  }
  addChild(relic_bar_, 21);
}

/***************************************************************************
  函数名称：BattleScene::BuildPlayerArea
  功    能：组装玩家区域区域的控件。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 OnlineCharacterName、OnlineCharacterColor、battle_art::HeroColor。
 ***************************************************************************/
void BattleScene::BuildPlayerArea() {
  Color3B color(122, 62, 62);
  std::string player_name = "你";
  if (online_) {
    player_name = OnlineCharacterName(online_host_ ? 0 : 1);
    color = OnlineCharacterColor(online_host_ ? 0 : 1);
  } else {
    const auto& session = *local_session_;
    color = battle_art::HeroColor(session.character().id);
    player_name = session.character().name;
  }

  // 格挡标记向血条左侧延伸 29 像素，两栏需留足距离，防止队友血条遮挡本地标记。
  const float self_x = online_ ? kOnlineSelfX : kPlayerX;
  player_body_ = Node::create();
  player_body_->setCascadeOpacityEnabled(true);
  player_body_->setPosition(self_x, kPlayerY);
  addChild(player_body_, 10);

  auto* body = DrawNode::create();
  battle_art::DrawHero(body, color, false);
  player_body_->addChild(body);

  if (online_) {
    player_state_label_ = AddPartyBanner(player_body_, player_name, true);
  } else {
    auto* name = theme::MakeLabel(player_name, 18.0f);
    name->setPosition(0, 92.0f);
    player_body_->addChild(name);
  }

  const float width = online_ ? kPartyBarWidth : 220.f;
  const float bar_x = self_x - width * 0.5f;
  player_hp_ = HealthBar::Create(width, true);
  player_hp_->SetPoisonPreview(facade_->GetState().player.poison_preview);
  player_hp_->setPosition(bar_x, online_ ? 296.0f : 300.0f);
  addChild(player_hp_, 10);

  player_status_ = StatusRow::Create();
  player_status_->SetMaxWidth(online_ ? width : 430.0f);
  player_status_->setPosition(bar_x, 266.0f);
  addChild(player_status_, 10);

  energy_ = EnergyOrb::Create();
  energy_->setPosition(104.0f, 148.0f);
  addChild(energy_, 12);

  if (online_) {
    BuildAllyArea();
  }
}

/***************************************************************************
  函数名称：BattleScene::BuildAllyArea
  功    能：组装队友区域区域的控件。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 OnlineCharacterColor、OnlineCharacterName、Node::create。
 ***************************************************************************/
void BattleScene::BuildAllyArea() {
  const int ally_seat = online_host_ ? 1 : 0;
  const Color3B color = OnlineCharacterColor(ally_seat);
  std::string character_name = OnlineCharacterName(ally_seat);

  ally_body_ = Node::create();
  ally_body_->setCascadeOpacityEnabled(true);
  ally_body_->setPosition(kAllyBarX + kPartyBarWidth * 0.5f, kPlayerY);
  addChild(ally_body_, 10);

  auto* body = DrawNode::create();
  battle_art::DrawHero(body, color, true);
  ally_body_->addChild(body);

  ally_state_label_ = AddPartyBanner(ally_body_, character_name, false);
  ally_hp_ = HealthBar::Create(kPartyBarWidth, true);
  ally_hp_->SetPoisonPreview(facade_->GetState().ally.poison_preview);
  ally_hp_->setPosition(kAllyBarX, 296.0f);
  addChild(ally_hp_, 10);

  ally_status_ = StatusRow::Create();
  ally_status_->SetMaxWidth(kPartyBarWidth);
  ally_status_->setPosition(kAllyBarX, 266.0f);
  addChild(ally_status_, 10);

  ally_body_->setVisible(false);
  ally_hp_->setVisible(false);
  ally_status_->setVisible(false);
  ally_state_label_->setVisible(false);
}

/***************************************************************************
  函数名称：BattleScene::BuildEnemies
  功    能：组装敌人区域的控件。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、Node::create、addChild。
 ***************************************************************************/
void BattleScene::BuildEnemies() {
  const auto& state = facade_->GetState();
  enemy_layer_ = Node::create();
  addChild(enemy_layer_, 10);

  const int count = static_cast<int>(state.enemies.size());
  for (int i = 0; i < count; ++i) {
    const EnemyView& enemy = state.enemies[static_cast<size_t>(i)];
    EnemyWidget widget;
    widget.id = enemy.id;
    widget.alive = enemy.alive;
    widget.feigning = enemy.feigning;
    widget.targetable = IsTargetableEnemy(enemy);
    widget.radius = battle_art::EnemyRadius(enemy.is_boss);
    // 为召唤物保留固定的侧边位置。
    widget.center =
        battle_art::EnemyCenter(i, count, state.enemies.front().is_boss);

    auto* root = Node::create();
    root->setCascadeOpacityEnabled(true);
    root->setPosition(widget.center);
    root->setVisible(widget.alive || widget.feigning);
    enemy_layer_->addChild(root);
    widget.root = root;

    auto* body = DrawNode::create();
    battle_art::DrawEnemy(body, enemy.is_boss, static_cast<std::size_t>(i),
                          enemy.name);
    root->addChild(body);
    battle_art::Act(root, 0, -12);

    auto* name =
        theme::MakeLabel(EnemyDisplayName(enemy), 17.0f,
                         enemy.transition_guard ? theme::kGold : theme::kText);
    name->setPosition(0, widget.radius + 18.0f);
    root->addChild(name);
    widget.name = name;

    auto* intent = IntentBadge::Create();
    intent->setPosition(0, widget.radius + 34.0f);
    intent->setVisible(enemy.has_intent);
    root->addChild(intent);
    widget.intent = intent;

    const float bar_width = enemy.is_boss ? 210.0f : 160.0f;
    auto* hp = HealthBar::Create(bar_width, true);
    hp->SetPoisonPreview(enemy.poison_preview);
    hp->setPosition(-bar_width * 0.5f, -widget.radius - 30.0f);
    root->addChild(hp);
    widget.hp = hp;

    auto* statuses = StatusRow::Create();
    statuses->SetMaxWidth(enemy.is_boss ? 250.0f : 196.0f);
    if (tutorial_) {
      statuses->SetOnInspect([this](StatusType status) {
        if (status == StatusType::kVulnerable && !resolving_ && !paused_ &&
            !inspection_panel_ && !potion_panel_ && !choice_overlay_)
          tutorial_->controller.InspectStatus();
      });
    }
    statuses->setPosition(-bar_width * 0.5f, -widget.radius - 56.0f);
    root->addChild(statuses);
    widget.statuses = statuses;

    enemies_.push_back(widget);
  }
}

/***************************************************************************
  函数名称：BattleScene::BuildHand
  功    能：组装手牌区域的控件。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 HandLayout::Create、addChild、hand_->SetPlayHandler。
 ***************************************************************************/
void BattleScene::BuildHand() {
  hand_ = HandLayout::Create();
  addChild(hand_, 100);
  hand_->SetPlayHandler(
      [this](const CardViewData& card, int target_id, bool dragged) {
        OnPlayRequested(card, target_id, dragged);
      });
  hand_->SetTargetHitTest(
      [this](const Vec2& point) { return HitTestEnemy(point); });
  hand_->SetAttackPreview([this](int card_instance_id, int enemy_id) {
    return facade_->PreviewAttackDamage(card_instance_id, enemy_id);
  });
}

/***************************************************************************
  函数名称：BattleScene::BuildBottomBar
  功    能：组装底部栏区域的控件。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Node::create、addChild、art::Icon。
 ***************************************************************************/
void BattleScene::BuildBottomBar() {
  const auto add_pile_listener = [this](Node* icon, const Rect& rect,
                                        PileKind kind) {
    auto* listener = EventListenerTouchOneByOne::create();
    listener->setSwallowTouches(true);
    listener->onTouchBegan = [rect](Touch* touch, Event*) {
      return rect.containsPoint(touch->getLocation());
    };
    listener->onTouchEnded = [this, rect, kind](Touch* touch, Event*) {
      if (rect.containsPoint(touch->getLocation())) {
        ShowPile(kind);
      }
    };
    icon->getEventDispatcher()->addEventListenerWithSceneGraphPriority(listener,
                                                                       icon);
  };

  auto* draw_icon = Node::create();
  addChild(draw_icon, 15);
  if (auto* stack = art::Icon(draw_icon, 8, 62)) stack->setPosition(54, 53);
  add_pile_listener(draw_icon, Rect(18, 2, 84, 78), PileKind::kDraw);

  draw_label_ = theme::MakeLabel("抽牌堆 0", 13.0f, theme::kTextDim);
  draw_label_->setPosition(54.0f, 12.0f);
  addChild(draw_label_, 16);

  auto* discard_icon = Node::create();
  addChild(discard_icon, 15);
  if (auto* stack = art::Icon(discard_icon, 9, 62))
    stack->setPosition(1226, 53);
  add_pile_listener(discard_icon, Rect(1188, 2, 84, 78), PileKind::kDiscard);

  discard_label_ = theme::MakeLabel("弃牌堆 0", 13.0f, theme::kTextDim);
  discard_label_->setPosition(1226.0f, 12.0f);
  addChild(discard_label_, 16);

  auto* exhaust_icon = Node::create();
  addChild(exhaust_icon, 15);
  if (auto* stack = art::Icon(exhaust_icon, 10, 62))
    stack->setPosition(1142, 53);
  add_pile_listener(exhaust_icon, Rect(1104, 2, 84, 78), PileKind::kExhaust);

  exhaust_label_ = theme::MakeLabel("消耗堆 0", 13.0f, theme::kTextDim);
  exhaust_label_->setPosition(1142.0f, 12.0f);
  addChild(exhaust_label_, 16);

  end_turn_button_ =
      FlatButton::Create("结束回合", Size(166, 62), [this]() { OnEndTurn(); });
  end_turn_button_->SetAccent(true);
  end_turn_button_->setPosition(1150.0f, 128.0f);
  addChild(end_turn_button_, 30);

  if (online_) {
    play_notice_ = theme::MakeLabel("", 15.0f, theme::kGold);
    play_notice_->setPosition(1140.0f, 202.0f);
    play_notice_->setVisible(false);
    addChild(play_notice_, 30);
  }

  potion_bar_ = PotionBar::Create();
  potion_bar_->setPosition(20.0f, 592.0f);
  potion_bar_->SetUseHandler([this](std::size_t slot) {
    if (potion_panel_ || inspection_panel_ || !facade_) return;
    const auto& held = facade_->GetState().potion_ids;
    if (slot < held.size()) OnPotionClicked(slot, held[slot]);
  });
  addChild(potion_bar_, 31);

  log_view_ = BattleLogView::Create();
  log_view_->setPosition(kDesignWidth, 168.0f);
  addChild(log_view_, 950);
}

/***************************************************************************
  函数名称：BattleScene::BuildPauseOverlay
  功    能：组装暂停覆盖层区域的控件。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Node::create、pause_overlay_->setLocalZOrder、pause_overlay_->setVisible。
 ***************************************************************************/
void BattleScene::BuildPauseOverlay() {
  pause_overlay_ = Node::create();
  pause_overlay_->setLocalZOrder(8000);
  pause_overlay_->setVisible(false);
  addChild(pause_overlay_);

  auto* veil = DrawNode::create();
  veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                      Color4F(0, 0, 0, 0.6f));
  pause_overlay_->addChild(veil);

  const bool can_save = !online_ && !boss_test_session_ && !tutorial_;
  const bool can_save_online = online_;
  const bool can_reset = online_ && online_host_;
  const bool four_options = can_save_online && can_reset;
  const bool three_options =
      can_save || can_save_online || can_reset || tutorial_;
  const float panel_height = four_options    ? 420.0f
                             : three_options ? 340.0f
                                             : 260.0f;
  const Rect panel_rect(kDesignWidth * 0.5f - 220.0f,
                        kDesignHeight * 0.5f - panel_height * 0.5f, 440.0f,
                        panel_height);
  auto* panel = DrawNode::create();
  theme::DrawPanel(panel, panel_rect, 12.0f,
                   theme::ToColor4F(Color3B(26, 29, 40)),
                   theme::ToColor4F(theme::kGold, 0.5f));
  pause_overlay_->addChild(panel);

  auto* title = theme::MakeLabel("菜单", 28.0f);
  title->setPosition(panel_rect.getMidX(), panel_rect.getMaxY() - 52.0f);
  pause_overlay_->addChild(title);

  pause_status_label_ = theme::MakeLabel("", 14.0f, theme::kTextDim);
  pause_status_label_->setPosition(panel_rect.getMidX(),
                                   panel_rect.getMaxY() - 86.0f);
  pause_overlay_->addChild(pause_status_label_);

  const float resume_y = four_options    ? panel_rect.getMidY() + 92.0f
                         : three_options ? panel_rect.getMidY() + 46.0f
                                         : panel_rect.getMidY() - 6.0f;
  auto* resume = FlatButton::Create("继续战斗", Size(260, 54),
                                    [this]() { TogglePause(); });
  resume->SetAccent(true);
  resume->setPosition(panel_rect.getMidX(), resume_y);
  pause_overlay_->addChild(resume);

  auto* swallow = EventListenerTouchOneByOne::create();
  swallow->setSwallowTouches(true);
  swallow->onTouchBegan = [this](Touch*, Event*) { return paused_; };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

  if (can_save || can_save_online) {
    auto* save_quit = FlatButton::Create(
        can_save_online ? "保存并退出联机" : "保存并返回主菜单", Size(260, 54),
        [this, can_save_online]() {
          if (can_save_online) {
            if (!SaveOnlineAndQuit()) {
              Toast::Show(this, OnlineGame::Get().lobby().LastError());
            }
            return;
          }
          if (local_session_ == nullptr ||
              !local_session_->SaveRoomEntry(SaveFilePath())) {
            Toast::Show(this, "保存失败，无法退出");
            return;
          }
          SceneRouter::GoToMainMenu();
        });
    save_quit->setPosition(panel_rect.getMidX(),
                           four_options ? panel_rect.getMidY() + 22.0f
                                        : panel_rect.getMidY() - 18.0f);
    pause_overlay_->addChild(save_quit);
  }

  if (can_reset) {
    auto* reset =
        FlatButton::Create("重置当前战斗（SL）", Size(260, 54), [this]() {
          if (!OnlineGame::Get().lobby().RestartAdventureBattle()) {
            Toast::Show(this, "重置战斗失败");
            return;
          }
          paused_ = false;
          unschedule("online_battle_poll");
          unschedule("battle_event");
          battle_finished_ = true;
          SceneRouter::GoToOnlineBattle();
        });
    reset->setPosition(panel_rect.getMidX(),
                       four_options ? panel_rect.getMidY() - 48.0f
                                    : panel_rect.getMidY() - 18.0f);
    pause_overlay_->addChild(reset);
  }

  if (tutorial_) {
    auto* retry = FlatButton::Create("重试教程", Size(260, 54), [this]() {
      if (SceneRouter::StartTutorial()) {
        tutorial_->exiting = true;
        unschedule("battle_end");
      } else
        Toast::Show(this, "无法重新开始教程");
    });
    retry->setPosition(panel_rect.getMidX(), panel_rect.getMidY() - 18.0f);
    pause_overlay_->addChild(retry);
  }

  auto* abandon = FlatButton::Create(
      tutorial_            ? "退出教程"
      : boss_test_session_ ? "退出测试"
                           : (online_ ? "退出联机到主菜单" : "放弃本局游戏"),
      Size(260, 54), [this]() {
        if (boss_test_session_) {
          LeaveBossTest(BossTestResult::Abandoned);
          return;
        }
        if (online_) {
          LeaveOnlineToMainMenu();
          return;
        }
        if (tutorial_) {
          unschedule("battle_end");
          SceneRouter::ExitTutorial(tutorial_);
          return;
        }
        ShowAbandonConfirmation();
      });
  const float abandon_y = four_options    ? panel_rect.getMidY() - 116.0f
                          : three_options ? panel_rect.getMidY() - 82.0f
                                          : panel_rect.origin.y + 52.0f;
  abandon->setPosition(panel_rect.getMidX(), abandon_y);
  pause_overlay_->addChild(abandon);

  CreateMusicToggleButton(
      pause_overlay_,
      Vec2(panel_rect.getMaxX() - 75.0f, panel_rect.getMaxY() - 28.0f),
      Size(130.0f, 38.0f));
}

/***************************************************************************
  函数名称：BattleScene::ShowAbandonConfirmation
  功    能：显示放弃确认。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Node::create、pause_overlay_->setVisible、addChild。
 ***************************************************************************/
void BattleScene::ShowAbandonConfirmation() {
  if (abandon_confirmation_ || !paused_ || battle_finished_ || !local_session_)
    return;
  auto* overlay = Node::create();
  abandon_confirmation_ = overlay;
  pause_overlay_->setVisible(false);
  addChild(overlay, 8500);

  auto* panel = DrawNode::create();
  panel->drawSolidRect(Vec2::ZERO, Vec2(kDesignWidth, kDesignHeight),
                       Color4F(0, 0, 0, 0.65f));
  theme::DrawPanel(panel, Rect(360, 230, 560, 260), 12.0f, theme::kPanelFill,
                   theme::kPanelBorder);
  overlay->addChild(panel);
  auto* swallow = EventListenerTouchOneByOne::create();
  swallow->setSwallowTouches(true);
  swallow->onTouchBegan = [this, overlay](Touch*, Event*) {
    return abandon_confirmation_ == overlay;
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, panel);

  auto* title = theme::MakeLabel("放弃本局游戏？", 25.0f, theme::kGold);
  title->setPosition(640, 440);
  overlay->addChild(title);
  auto* hint =
      theme::MakeLabel("本局将无法继续。已发生的战斗会保留在复盘中。", 16.0f);
  hint->setPosition(640, 382);
  overlay->addChild(hint);
  auto* back = FlatButton::Create("返回", Size(166, 48),
                                  [this]() { CloseAbandonConfirmation(); });
  back->setPosition(538, 298);
  overlay->addChild(back);
  auto* abandon = FlatButton::Create("确认放弃", Size(166, 48), [this]() {
    if (battle_finished_) return;
    if (!local_session_->AbandonGame()) {
      Toast::Show(this, "无法放弃本局，请检查当前战斗或存档状态");
      return;
    }
    battle_finished_ = true;
    unschedule("battle_event");
    unschedule("battle_end");
    SceneRouter::GoToAbandonedResult();
  });
  abandon->SetAccent(true);
  abandon->setPosition(742, 298);
  overlay->addChild(abandon);
}

/***************************************************************************
  函数名称：BattleScene::CloseAbandonConfirmation
  功    能：关闭放弃确认。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 overlay->setVisible、overlay->runAction、Sequence::create。
 ***************************************************************************/
void BattleScene::CloseAbandonConfirmation() {
  if (!abandon_confirmation_) return;
  auto* overlay = std::exchange(abandon_confirmation_, nullptr);
  overlay->setVisible(false);
  overlay->runAction(
      Sequence::create(DelayTime::create(0), RemoveSelf::create(), nullptr));
  pause_overlay_->setVisible(true);
}

/***************************************************************************
  函数名称：BattleScene::RefreshBars
  功    能：更新栏的显示状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、gold_label_->setString、OnlineGame::Get。
 ***************************************************************************/
void BattleScene::RefreshBars() {
  const auto& state = facade_->GetState();
  if (gold_label_ != nullptr) {
    if (boss_test_session_) {
      gold_label_->setString("");
    } else if (online_) {
      const auto view = OnlineGame::Get().lobby().AdventureView();
      const std::size_t seat = online_host_ ? 0 : 1;
      gold_label_->setString(seat < view.players.size()
                                 ? std::to_string(view.players[seat].gold)
                                 : std::string());
    } else if (local_session_ != nullptr) {
      gold_label_->setString(std::to_string(local_session_->gold()));
    }
  }
  if (gold_label_) theme::FitLabelToBox(gold_label_, 54, 26);
  const bool player_turn =
      !state.battle_over && state.phase == TurnPhase::kPlayerTurn;
  if (player_state_label_)
    UpdatePartyState(player_state_label_, state.player.alive, state.self_ready,
                     player_turn);
  player_hp_->SetValue(state.player.hp, state.player.max_hp, true);
  player_hp_->SetBlock(state.player.block);
  player_hp_->SetPoisonPreview(state.player.poison_preview);
  player_status_->SetStatuses(state.player.statuses);
  energy_->SetValue(state.player.energy, state.player.max_energy, false);

  for (auto& widget : enemies_) {
    for (const auto& enemy : state.enemies) {
      if (enemy.id != widget.id) {
        continue;
      }
      const bool appeared = enemy.alive && !widget.alive;
      widget.hp->SetValue(enemy.hp, enemy.max_hp, !appeared);
      widget.hp->SetBlock(enemy.block);
      widget.hp->SetPoisonPreview(enemy.poison_preview);
      widget.intent->setVisible(enemy.has_intent);
      if (enemy.has_intent) widget.intent->SetIntent(enemy.intent);
      widget.statuses->SetStatuses(enemy.statuses);
      widget.name->setString(EnemyDisplayName(enemy));
      widget.name->setColor(enemy.transition_guard ? theme::kGold
                                                   : theme::kText);
      if (appeared) {
        widget.root->stopAllActions();
        widget.root->setPosition(widget.center);
        widget.root->setOpacity(255);
        widget.root->setScale(1.0f);
        widget.root->setVisible(true);
        AddLog(
            BattleEvent{BattleEventType::kLog, -1, enemy.id, 0,
                        enemy.name + (widget.feigning ? "复活。" : "登场。")});
      } else if (enemy.feigning && !widget.feigning) {
        widget.root->stopAllActions();
        widget.root->setVisible(true);
        widget.root->setOpacity(145);
      } else if (!enemy.alive && !enemy.feigning &&
                 (widget.alive || widget.feigning)) {
        widget.root->runAction(Sequence::create(
            Spawn::create(FadeOut::create(0.32f), ScaleTo::create(0.32f, 0.65f),
                          nullptr),
            Hide::create(), nullptr));
      }
      if (enemy.escaped && widget.alive)
        AddLog(BattleEvent{BattleEventType::kLog, -1, enemy.id, 0,
                           enemy.name + "逃离。"});
      widget.alive = enemy.alive;
      widget.feigning = enemy.feigning;
      widget.targetable = IsTargetableEnemy(enemy);
      break;
    }
  }

  draw_label_->setString("抽牌堆 " + std::to_string(state.draw_pile_size));
  discard_label_->setString("弃牌堆 " +
                            std::to_string(state.discard_pile_size));
  exhaust_label_->setString("消耗堆 " +
                            std::to_string(state.exhaust_pile_size));

  if (ally_body_ != nullptr && ally_hp_ != nullptr && ally_status_ != nullptr &&
      ally_state_label_ != nullptr) {
    const AllyView& ally = state.ally;
    ally_body_->setVisible(ally.present);
    ally_hp_->setVisible(ally.present);
    ally_status_->setVisible(ally.present);
    ally_state_label_->setVisible(ally.present);
    if (ally.present) {
      ally_hp_->SetValue(ally.hp, ally.max_hp, true);
      ally_hp_->SetBlock(ally.block);
      ally_hp_->SetPoisonPreview(ally.poison_preview);
      ally_status_->SetStatuses(ally.statuses);
      UpdatePartyState(ally_state_label_, ally.alive, ally.ready, player_turn);
      ally_body_->setOpacity(ally.alive ? 255 : 178);
    }
  }

  if (potion_bar_ != nullptr) {
    std::vector<cts::content::PotionId> held;
    for (const int id : state.potion_ids)
      held.push_back(static_cast<cts::content::PotionId>(id));
    potion_bar_->setVisible(state.potion_capacity > 0);
    potion_bar_->SetPotions(
        held, static_cast<std::size_t>(std::max(0, state.potion_capacity)));
  }
}

/***************************************************************************
  函数名称：BattleScene::CanAimCards
  功    能：判断能否目标卡牌。
  输入参数：state：当前战斗界面状态。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 OwnsChoice。
 ***************************************************************************/
bool BattleScene::CanAimCards(const BattleViewState& state) const {
  return state.player.alive && !state.self_ready && !state.battle_over &&
         !OwnsChoice(state) && state.phase == TurnPhase::kPlayerTurn &&
         (!state.pending_choice.active || online_);
}

/***************************************************************************
  函数名称：BattleScene::RefreshHand
  功    能：更新手牌的显示状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、hand_->CancelGesture、hand_->ClearHover。
 ***************************************************************************/
void BattleScene::RefreshHand() {
  const auto& state = facade_->GetState();
  if (hand_battle_id_ != state.battle_id || hand_round_ != state.turn_number) {
    hand_->CancelGesture();
    hand_->ClearHover();
    hand_battle_id_ = state.battle_id;
    hand_round_ = state.turn_number;
  }
  hand_->SetPlayerTurn(CanAimCards(state));
  hand_->SetCards(state.hand);
}

/***************************************************************************
  函数名称：BattleScene::RefreshAll
  功    能：从战斗视图刷新各区域。
  输入参数：无。
  返 回 值：无。
  说    明：牌堆查看面板根据版本变化重新获取卡面。
 ***************************************************************************/
void BattleScene::RefreshAll() {
  const auto& state = facade_->GetState();
  RefreshBars();
  RefreshHand();
  CloseInspectionIfInterrupted();
  if (inspection_pile_ && inspection_pile_version_ != state.battle_version) {
    inspection_pile_version_ = state.battle_version;
    inspection_cards_ = facade_->GetPileCards(*inspection_pile_);
    RefreshPilePage();
  }
  RefreshCombatInput();
  turn_label_->setString("第 " + std::to_string(state.turn_number) + " 回合");
  theme::FitLabelToBox(turn_label_, 90, 28);
  if (end_turn_button_ != nullptr) {
    const char* end_text = "敌方行动中";
    if (queued_end_turn_ || end_turn_in_flight_) {
      end_text = "已排队结束回合";
    } else if (WaitsForAllyChoice(state) && !CanAimCards(state)) {
      end_text = "等待队友选择";
    } else if (OwnsChoice(state)) {
      end_text = "等待选择";
    } else if (state.phase == TurnPhase::kPlayerTurn) {
      end_text = "结束回合";
    } else if (online_ && state.self_ready) {
      end_text = "等待队友结束回合";
    }
    end_turn_button_->SetText(end_text);
  }
  RefreshChoicePanel();
  RefreshPotionPanel();
  RefreshPlayNotice();
}

/***************************************************************************
  函数名称：BattleScene::RefreshTutorial
  功    能：更新教程的显示状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 tutorial_focus_->clear、tutorial_overlay_->Refresh、facade_->GetState。
 ***************************************************************************/
void BattleScene::RefreshTutorial() {
  if (!tutorial_overlay_ || !tutorial_focus_) return;
  tutorial_focus_->clear();
  if (resolving_ || paused_ || inspection_panel_ || potion_panel_ ||
      choice_overlay_)
    return;
  tutorial_overlay_->Refresh(&facade_->GetState());
  if (!tutorial_overlay_->HelpVisible()) return;
  const auto outline = [this](const Rect& rect) {
    theme::StrokeRoundRect(tutorial_focus_, rect, 10.0f,
                           theme::ToColor4F(theme::kGold, 0.85f), 2.0f);
  };
  switch (tutorial_->controller.Step()) {
    case TutorialStep::Hand:
    case TutorialStep::NewRound:
      outline(Rect(68, 110, 72, 76));
      outline(Rect(22, 18, 64, 66));
      outline(Rect(1194, 18, 64, 66));
      break;
    case TutorialStep::Attack:
    case TutorialStep::Guard:
      for (const auto& enemy : enemies_) {
        if (!enemy.targetable) continue;
        if (tutorial_->controller.Step() == TutorialStep::Attack)
          tutorial_focus_->drawCircle(enemy.center, enemy.radius + 7.0f, 0, 45,
                                      false, theme::ToColor4F(theme::kGold));
        else if (enemy.intent && enemy.intent->isVisible())
          outline(Rect(enemy.center.x - 42.0f,
                       enemy.center.y + enemy.radius + 29.0f, 84.0f, 63.0f));
      }
      break;
    case TutorialStep::Status:
      for (const auto& enemy : enemies_) {
        if (!enemy.targetable || !enemy.statuses) continue;
        if (const auto badge =
                enemy.statuses->BadgeBounds(StatusType::kVulnerable))
          outline(Rect(badge->getMinX() - 4, badge->getMinY() - 4,
                       badge->size.width + 8, badge->size.height + 8));
      }
      break;
    case TutorialStep::PotionUse:
      outline(Rect(20, 567, potion_bar_->getContentSize().width, 50));
      break;
    case TutorialStep::EndTurn:
      outline(Rect(1060, 89, 179, 78));
      break;
    default:
      break;
  }
}

/***************************************************************************
  函数名称：BattleScene::RefreshCombatInput
  功    能：根据当前战斗状态更新手牌和结束回合控件。
  输入参数：无。
  返 回 值：无。
  说    明：暂停、终局或面板占用输入时限制操作。
 ***************************************************************************/
void BattleScene::RefreshCombatInput() {
  const auto& state = facade_->GetState();
  const bool can_aim = CanAimCards(state) && !paused_ && !battle_finished_ &&
                       !inspection_panel_ && !potion_panel_;
  hand_->SetInteractionEnabled(can_aim && (online_ || !resolving_) &&
                               !queued_end_turn_ && !end_turn_in_flight_);
  if (end_turn_button_ != nullptr) {
    end_turn_button_->SetEnabled(can_aim && (online_ || !resolving_) &&
                                 !queued_end_turn_ && !end_turn_in_flight_);
  }
}

/***************************************************************************
  函数名称：BattleScene::RefreshPlayNotice
  功    能：刷新选择等待和出牌队列提示。
  输入参数：无。
  返 回 值：无。
  说    明：根据待确认操作和暂存牌数构造提示，暂停或终局时隐藏。
 ***************************************************************************/
void BattleScene::RefreshPlayNotice() {
  if (!play_notice_) return;
  const auto& state = facade_->GetState();
  std::string notice;
  if (WaitsForAllyChoice(state)) notice = "队友选择中";
  if (play_in_flight_)
    notice += (notice.empty() ? "" : " · ") + std::string("等待出牌确认");
  if (!queued_plays_.empty())
    notice += (notice.empty() ? "" : " · ") + std::string("已暂存 ") +
              std::to_string(queued_plays_.size()) + " 张牌";
  play_notice_->setVisible(!battle_finished_ && !paused_ && !notice.empty());
  play_notice_->setString(notice);
}

namespace {
// 按钮回调里直接移除父节点会让回调返回后访问已释放对象，推迟到下一帧移除。
/***************************************************************************
  函数名称：DeferRemoveNode
  功    能：延迟移除节点。
  输入参数：node：当前章节的房间编号。
  返 回 值：无。
  说    明：处理过程中调用 node->setVisible、node->runAction、Sequence::create。
 ***************************************************************************/
void DeferRemoveNode(Node* node) {
  if (node == nullptr) {
    return;
  }
  node->setVisible(false);
  node->runAction(
      Sequence::create(DelayTime::create(0.0f), RemoveSelf::create(), nullptr));
}
}  // namespace

/***************************************************************************
  函数名称：BattleScene::RefreshChoicePanel
  功    能：更新选择面板的显示状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、OwnsChoice、DeferRemoveNode。
 ***************************************************************************/
void BattleScene::RefreshChoicePanel() {
  const auto& state = facade_->GetState();
  const PendingChoiceView& pending = state.pending_choice;

  if (!OwnsChoice(state) || battle_finished_) {
    if (choice_overlay_ != nullptr) {
      DeferRemoveNode(choice_overlay_);
      choice_overlay_ = nullptr;
    }
    choice_request_ = -1;
    choice_page_ = 0;
    choice_selection_.clear();
    return;
  }

  const bool new_request = choice_request_ != pending.request_id;
  if (choice_overlay_ != nullptr && !new_request) {
    return;
  }
  if (choice_overlay_ != nullptr) {
    DeferRemoveNode(choice_overlay_);
    choice_overlay_ = nullptr;
  }
  if (new_request) {
    choice_request_ = pending.request_id;
    choice_page_ = 0;
    choice_selection_.clear();
  }

  auto* overlay = Node::create();
  overlay->setLocalZOrder(7000);
  addChild(overlay);
  choice_overlay_ = overlay;

  auto* veil = DrawNode::create();
  veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                      Color4F(0, 0, 0, 0.55f));
  overlay->addChild(veil);
  auto* swallow = EventListenerTouchOneByOne::create();
  swallow->setSwallowTouches(true);
  swallow->onTouchBegan = [this, overlay](Touch*, Event*) {
    return choice_overlay_ == overlay;
  };
  overlay->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                        veil);

  const int count = static_cast<int>(pending.option_ids.size());
  const float width = 560.0f;

  // 分页显示抽牌堆、弃牌堆等较长的选择列表。
  const int page_count =
      std::max(1, (count + kChoicePageSize - 1) / kChoicePageSize);
  choice_page_ = std::max(0, std::min(choice_page_, page_count - 1));
  const int start = choice_page_ * kChoicePageSize;
  const int visible_count =
      std::max(0, std::min(kChoicePageSize, count - start));
  const float height = 162.0f + visible_count * 58.0f;
  const Rect panel_rect(kDesignWidth * 0.5f - width * 0.5f,
                        kDesignHeight * 0.5f - height * 0.5f, width, height);
  auto* panel = DrawNode::create();
  theme::DrawPanel(panel, panel_rect, 12.0f,
                   theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                   theme::ToColor4F(theme::kGold, 0.6f));
  overlay->addChild(panel);

  auto* title = theme::MakeLabel(pending.prompt, 22.0f);
  if (title->getContentSize().width > width - 32.0f) {
    title->setScale((width - 32.0f) / title->getContentSize().width);
  }
  title->setPosition(panel_rect.getMidX(), panel_rect.getMaxY() - 32.0f);
  overlay->addChild(title);
  const int selected_count = static_cast<int>(choice_selection_.size());
  std::string status = "已选 " + std::to_string(selected_count);
  status += "  ·  可选 " + std::to_string(pending.min_count);
  if (pending.min_count != pending.max_count)
    status += "～" + std::to_string(pending.max_count);
  status += pending.card_choice ? " 张" : " 个";
  if (page_count > 1) {
    status += "  ·  第 " + std::to_string(choice_page_ + 1) + " / " +
              std::to_string(page_count) + " 页";
  }
  auto* progress = theme::MakeLabel(status, 14.0f, theme::kTextDim);
  progress->setPosition(panel_rect.getMidX(), panel_rect.getMaxY() - 60.0f);
  overlay->addChild(progress);

  float y = panel_rect.getMaxY() - 102.0f;
  for (int i = 0; i < visible_count; ++i) {
    const int index = start + i;
    const int id = pending.option_ids[static_cast<std::size_t>(index)];
    const bool selected =
        std::find(choice_selection_.begin(), choice_selection_.end(), id) !=
        choice_selection_.end();
    auto* button = FlatButton::Create(
        pending.labels[static_cast<std::size_t>(index)], Size(460, 48),
        [this, index]() { ToggleChoice(index); });
    button->SetAccent(selected);
    button->setPosition(panel_rect.getMidX(), y);
    overlay->addChild(button);
    y -= 58.0f;
  }

  const bool enough = selected_count >= pending.min_count &&
                      selected_count <= pending.max_count;
  auto* confirm =
      FlatButton::Create(enough && selected_count == 0 ? "跳过" : "确认选择",
                         Size(200, 54), [this]() { ConfirmChoice(); });
  confirm->SetAccent(true);
  confirm->SetEnabled(enough);
  confirm->setPosition(panel_rect.getMidX(), panel_rect.origin.y + 44.0f);
  overlay->addChild(confirm);

  if (page_count > 1) {
    auto* prev = FlatButton::Create("上一页", Size(130, 44),
                                    [this]() { ChangeChoicePage(-1); });
    prev->SetEnabled(choice_page_ > 0);
    prev->setPosition(panel_rect.getMidX() - 190.0f,
                      panel_rect.origin.y + 44.0f);
    overlay->addChild(prev);

    auto* next = FlatButton::Create("下一页", Size(130, 44),
                                    [this]() { ChangeChoicePage(1); });
    next->SetEnabled(choice_page_ + 1 < page_count);
    next->setPosition(panel_rect.getMidX() + 190.0f,
                      panel_rect.origin.y + 44.0f);
    overlay->addChild(next);
  }
}

/***************************************************************************
  函数名称：BattleScene::RebuildChoicePanel
  功    能：重建选择面板。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 DeferRemoveNode、RefreshChoicePanel。
 ***************************************************************************/
void BattleScene::RebuildChoicePanel() {
  if (choice_overlay_ != nullptr) {
    DeferRemoveNode(choice_overlay_);
    choice_overlay_ = nullptr;
  }
  RefreshChoicePanel();
}

/***************************************************************************
  函数名称：BattleScene::ChangeChoicePage
  功    能：变化选择页面。
  输入参数：delta：变化量。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、RebuildChoicePanel。
 ***************************************************************************/
void BattleScene::ChangeChoicePage(int delta) {
  const auto& pending = facade_->GetState().pending_choice;
  if (!pending.active || pending.read_only ||
      pending.request_id != choice_request_) {
    return;
  }
  const int count = static_cast<int>(pending.option_ids.size());
  const int page_count =
      std::max(1, (count + kChoicePageSize - 1) / kChoicePageSize);
  const int next = std::max(0, std::min(choice_page_ + delta, page_count - 1));
  if (next == choice_page_) {
    return;
  }
  choice_page_ = next;
  RebuildChoicePanel();
}

/***************************************************************************
  函数名称：BattleScene::ToggleChoice
  功    能：切换选择。
  输入参数：index：目标索引。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、RebuildChoicePanel。
 ***************************************************************************/
void BattleScene::ToggleChoice(int index) {
  const auto& pending = facade_->GetState().pending_choice;
  if (!pending.active || pending.read_only ||
      pending.request_id != choice_request_ || index < 0 ||
      index >= static_cast<int>(pending.option_ids.size())) {
    return;
  }
  const int id = pending.option_ids[index];
  auto it = std::find(choice_selection_.begin(), choice_selection_.end(), id);
  if (it != choice_selection_.end()) {
    choice_selection_.erase(it);
  } else if (static_cast<int>(choice_selection_.size()) < pending.max_count) {
    choice_selection_.push_back(id);
  }
  // 同一请求只重建高亮，不清空已选项；新请求由 RefreshChoicePanel 清空。
  RebuildChoicePanel();
}

/***************************************************************************
  函数名称：BattleScene::ConfirmChoice
  功    能：确认选择。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、facade_->ChooseCards、facade_->ChooseTargets。
 ***************************************************************************/
void BattleScene::ConfirmChoice() {
  const auto& pending = facade_->GetState().pending_choice;
  if ((!online_ && resolving_) || paused_ || battle_finished_ ||
      !pending.active || pending.read_only ||
      pending.request_id != choice_request_) {
    return;
  }
  const int selected_count = static_cast<int>(choice_selection_.size());
  if (selected_count < pending.min_count ||
      selected_count > pending.max_count) {
    return;
  }
  const PlayResult result = pending.card_choice
                                ? facade_->ChooseCards(choice_selection_)
                                : facade_->ChooseTargets(choice_selection_);
  if (!result.ok()) {
    Toast::Show(this, result.message);
    RefreshAll();
    return;
  }
  // 联机提交成功只意味着已发送，房主仍可能拒绝。相同请求保留本页和选择，
  // 只有收到下一步请求或等待结束时才由 RefreshChoicePanel 重置。
  RefreshChoicePanel();
  ResolveEvents();
}

/***************************************************************************
  函数名称：BattleScene::CloseInspection
  功    能：关闭查看。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 recap->Close、DeferRemoveNode、RefreshCombatInput。
 ***************************************************************************/
void BattleScene::CloseInspection() {
  if (inspection_panel_ != nullptr) {
    auto* panel = inspection_panel_;
    inspection_panel_ = nullptr;
    if (recap_panel_ != nullptr) {
      auto* recap = recap_panel_;
      recap_panel_ = nullptr;
      recap->Close();
    } else {
      DeferRemoveNode(panel);
    }
    pile_cards_ = nullptr;
    pile_page_label_ = nullptr;
    pile_prev_ = nullptr;
    pile_next_ = nullptr;
    inspection_cards_.clear();
    inspection_pile_.reset();
    RefreshCombatInput();
    RefreshPotionPanel();
  }
}

/***************************************************************************
  函数名称：BattleScene::CloseInspectionIfInterrupted
  功    能：关闭查看在条件满足时中断。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、OnlineGame::Get、lobby.GuestConnected。
 ***************************************************************************/
void BattleScene::CloseInspectionIfInterrupted() {
  if (!inspection_panel_) return;
  const auto& state = facade_->GetState();
  auto& lobby = OnlineGame::Get().lobby();
  const bool unavailable =
      online_ && (!online_host_ ? !lobby.GuestConnected()
                                : !lobby.HostActiveBattle().has_value());
  if (OwnsChoice(state) || state.battle_over || unavailable) CloseInspection();
}

/***************************************************************************
  函数名称：BattleScene::RefreshPotionPanel
  功    能：更新药水面板的显示状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、OwnsChoice、ClosePotionPanel。
 ***************************************************************************/
void BattleScene::RefreshPotionPanel() {
  if (!facade_) return;
  const auto& state = facade_->GetState();
  if (OwnsChoice(state) || state.battle_over) {
    ClosePotionPanel();
    return;
  }
  const bool usable_now = CanUseBattlePotion();
  if (potion_panel_ != nullptr && (online_ || !resolving_) &&
      (displayed_potions_ != state.potion_ids ||
       potion_actions_enabled_ != usable_now)) {
    ShowPotions();
  }
}

/***************************************************************************
  函数名称：BattleScene::ClosePotionPanel
  功    能：关闭药水面板。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 DeferRemoveNode、RefreshCombatInput。
 ***************************************************************************/
void BattleScene::ClosePotionPanel() {
  if (potion_panel_ != nullptr) {
    DeferRemoveNode(potion_panel_);
    potion_panel_ = nullptr;
    RefreshCombatInput();
  }
}

/***************************************************************************
  函数名称：BattleScene::BeginPotionPanel
  功    能：开始药水面板。
  输入参数：width：宽度；height：高度；title：标题文本。
  返 回 值：节点指针。
  说    明：处理过程中调用 ClosePotionPanel、Node::create、panel->setLocalZOrder。
 ***************************************************************************/
Node* BattleScene::BeginPotionPanel(float width, float height,
                                    const std::string& title) {
  ClosePotionPanel();
  auto* panel = Node::create();
  panel->setLocalZOrder(6500);
  addChild(panel);
  potion_panel_ = panel;
  RefreshCombatInput();

  auto* veil = DrawNode::create();
  veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                      Color4F(0, 0, 0, 0.55f));
  panel->addChild(veil);
  auto* swallow = EventListenerTouchOneByOne::create();
  swallow->setSwallowTouches(true);
  swallow->onTouchBegan = [this, panel](Touch*, Event*) {
    return potion_panel_ == panel;
  };
  panel->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow,
                                                                      veil);

  const Rect rect(kDesignWidth * 0.5f - width * 0.5f,
                  kDesignHeight * 0.5f - height * 0.5f, width, height);
  auto* frame = DrawNode::create();
  theme::DrawPanel(frame, rect, 12.0f,
                   theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                   theme::ToColor4F(theme::kGold, 0.6f));
  panel->addChild(frame);
  auto* label = theme::MakeLabel(title, 22.0f);
  label->setPosition(rect.getMidX(), rect.getMaxY() - 34.0f);
  panel->addChild(label);
  return panel;
}

/***************************************************************************
  函数名称：BattleScene::CanUseBattlePotion
  功    能：判断能否使用战斗药水。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 facade_->CombatActionPending、facade_->GetState、CanAimCards。
 ***************************************************************************/
bool BattleScene::CanUseBattlePotion() const {
  if (facade_ == nullptr || inspection_panel_ || paused_ || resolving_ ||
      battle_finished_ || !queued_plays_.empty() || queued_end_turn_ ||
      end_turn_in_flight_ || facade_->CombatActionPending()) {
    return false;
  }
  const auto& state = facade_->GetState();
  return CanAimCards(state) && !state.pending_choice.active &&
         state.phase == TurnPhase::kPlayerTurn;
}

/***************************************************************************
  函数名称：BattleScene::ShowPotions
  功    能：显示药水。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、OwnsChoice、CanUseBattlePotion。
 ***************************************************************************/
void BattleScene::ShowPotions() {
  if (facade_ == nullptr || inspection_panel_ || paused_ ||
      (!online_ && resolving_) || battle_finished_) {
    return;
  }
  const auto& state = facade_->GetState();
  if (OwnsChoice(state) || state.battle_over) return;
  const auto held = state.potion_ids;
  const int capacity = state.potion_capacity;
  const bool usable_now = CanUseBattlePotion();
  constexpr float width = 660.0f;
  const float height = 150.0f + std::max<std::size_t>(1, held.size()) * 76.0f;
  const Rect rect((kDesignWidth - width) * 0.5f,
                  (kDesignHeight - height) * 0.5f, width, height);
  auto* panel = BeginPotionPanel(width, height,
                                 "药水栏 " + std::to_string(held.size()) +
                                     " / " + std::to_string(capacity));
  displayed_potions_ = held;
  potion_actions_enabled_ = usable_now;
  if (held.empty()) {
    auto* empty = theme::MakeLabel("没有药水", 18.0f, theme::kTextDim);
    empty->setPosition(rect.getMidX(), rect.getMidY());
    panel->addChild(empty);
  }

  float y = rect.getMaxY() - 90.0f;
  for (std::size_t slot = 0; slot < held.size(); ++slot) {
    const int id = held[slot];
    const auto* info =
        cts::content::FindPotionInfo(static_cast<cts::content::PotionId>(id));
    const bool active = info != nullptr && info->CanUseInBattle();
    const std::string name =
        info == nullptr ? "未知药水" : std::string(info->name);
    std::string detail =
        info == nullptr ? std::string() : std::string(info->effect);
    if (info != nullptr && !active) {
      detail +=
          info->CanUseOutsideBattle() ? "（仅战斗外可用）" : "（不能主动使用）";
    }
    if (auto* image = art::Flask(panel, name, 51))
      image->setPosition(rect.origin.x + 45, y);
    auto* name_label = theme::MakeLabel(name, 19.0f, theme::kGold);
    name_label->setAnchorPoint(Vec2(0, 0.5f));
    name_label->setPosition(rect.origin.x + 84.0f, y + 12.0f);
    panel->addChild(name_label);
    auto* detail_label =
        theme::MakeWrappedLabel(detail, 15.0f, width - 238.0f, theme::kTextDim);
    detail_label->setAnchorPoint(Vec2(0, 0.5f));
    detail_label->setPosition(rect.origin.x + 84.0f, y - 16.0f);
    panel->addChild(detail_label);
    if (active) {
      auto* use = FlatButton::Create("使用", Size(110, 44), [this, slot, id]() {
        OnPotionClicked(slot, id);
      });
      use->SetEnabled(usable_now);
      use->setPosition(rect.getMaxX() - 80.0f, y);
      panel->addChild(use);
    }
    y -= 76.0f;
  }

  auto* close = FlatButton::Create("关闭", Size(140, 44),
                                   [this]() { ClosePotionPanel(); });
  close->setPosition(rect.getMidX(), rect.origin.y + 40.0f);
  panel->addChild(close);
}

/***************************************************************************
  函数名称：BattleScene::OnPotionClicked
  功    能：响应药水已点击操作。
  输入参数：slot：目标槽位的索引；potion_id：药水定义编号。
  返 回 值：无。
  说    明：处理过程中调用 CanUseBattlePotion、Toast::Show、facade_->GetState。
 ***************************************************************************/
void BattleScene::OnPotionClicked(std::size_t slot, int potion_id) {
  if (!CanUseBattlePotion()) {
    Toast::Show(this, "当前不能使用药水");
    return;
  }
  const auto& held = facade_->GetState().potion_ids;
  if (slot >= held.size() || held[slot] != potion_id) {
    ShowPotions();
    Toast::Show(this, "药水栏已变更，请重新选择");
    return;
  }
  const auto* definition = cts::content::FindPotionBattleDefinition(
      static_cast<battle::PotionDefinitionId>(potion_id));
  if (definition == nullptr || !definition->active) {
    Toast::Show(this, "这瓶药水无法在战斗内主动使用");
    return;
  }
  if (definition->canAid ||
      definition->targets.domain != battle::TargetDomain::None) {
    ShowPotionTargets(slot, potion_id, *definition);
    return;
  }
  UsePotionAtSlot(slot, potion_id, std::nullopt);
}

/***************************************************************************
  函数名称：BattleScene::ShowPotionTargets
  功    能：显示药水目标集合。
  输入参数：slot：目标槽位的索引；potion_id：药水定义编号；definition：内容库中的定义。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、IsTargetableEnemy、Toast::Show。
 ***************************************************************************/
void BattleScene::ShowPotionTargets(
    std::size_t slot, int potion_id,
    const battle::PotionDefinition& definition) {
  const auto& state = facade_->GetState();
  const auto domain = definition.targets.domain;
  /***************************************************************************
    类型名称：Domain
    功    能：为目标域定义类型别名。
    说    明：对应 battle::TargetDomain，用于游戏场景中的目标域。
   ***************************************************************************/
  using Domain = battle::TargetDomain;
  std::vector<std::pair<int, std::string>> targets;
  if (domain == Domain::LivingEnemies) {
    for (const auto& enemy : state.enemies) {
      if (IsTargetableEnemy(enemy)) {
        targets.emplace_back(enemy.id, enemy.name);
      }
    }
  } else {
    if (state.player.alive && (definition.canAid || domain == Domain::Self ||
                               domain == Domain::LivingPlayers)) {
      targets.emplace_back(state.player.id, "自己");
    }
    if (state.ally.present && state.ally.alive &&
        (definition.canAid || domain == Domain::LivingPlayers ||
         domain == Domain::OtherLivingPlayers)) {
      targets.emplace_back(-1, state.ally.name);
    }
  }
  if (targets.empty()) {
    Toast::Show(this, "没有可选的存活目标");
    return;
  }
  const auto* info = cts::content::FindPotionInfo(
      static_cast<cts::content::PotionId>(potion_id));
  const float height = 140.0f + targets.size() * 64.0f;
  auto* panel = BeginPotionPanel(
      520.0f, height,
      std::string(info == nullptr ? "药水" : info->name) + " · 选择目标");
  float y = (kDesignHeight + height) * 0.5f - 90.0f;
  for (const auto& [id, name] : targets) {
    auto* button = FlatButton::Create(
        name, Size(360, 48), [this, slot, potion_id, target = id]() {
          UsePotionAtSlot(slot, potion_id, target);
        });
    button->setPosition(kDesignWidth * 0.5f, y);
    panel->addChild(button);
    y -= 64.0f;
  }
  auto* cancel = FlatButton::Create("返回药水栏", Size(160, 44),
                                    [this]() { ShowPotions(); });
  cancel->setPosition(kDesignWidth * 0.5f,
                      (kDesignHeight - height) * 0.5f + 40.0f);
  panel->addChild(cancel);
}

/***************************************************************************
  函数名称：BattleScene::UsePotionAtSlot
  功    能：使用药水位于槽位。
  输入参数：slot：目标槽位的索引；potion_id：药水定义编号；target_id：界面实体编号，零为自身，负一为队友，
            正数为敌人。
  返 回 值：无。
  说    明：处理过程中调用 CanUseBattlePotion、Toast::Show、ClosePotionPanel。
 ***************************************************************************/
void BattleScene::UsePotionAtSlot(std::size_t slot, int potion_id,
                                  std::optional<int> target_id) {
  if (!CanUseBattlePotion()) {
    Toast::Show(this, "当前不能使用药水");
    return;
  }
  ClosePotionPanel();
  const PlayResult result = facade_->UsePotion(slot, potion_id, target_id);
  if (!result.ok()) {
    Toast::Show(this, result.message);
    RefreshPotionPanel();
    return;
  }
  ResolveEvents();
  RefreshPotionPanel();
}

/***************************************************************************
  函数名称：BattleScene::CanInspectBattle
  功    能：判断能否检查战斗。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：处理过程中调用 OwnsChoice、facade_->GetState、facade_->IsOver。
 ***************************************************************************/
bool BattleScene::CanInspectBattle() const {
  return facade_ && !paused_ && (online_ || !resolving_) && !battle_finished_ &&
         !inspection_panel_ && !potion_panel_ &&
         !OwnsChoice(facade_->GetState()) && !facade_->IsOver();
}

/***************************************************************************
  函数名称：BattleScene::ShowBattleMap
  功    能：显示战斗地图。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CanInspectBattle、local_session_->run、cts::network::ProjectBattleMap。
 ***************************************************************************/
void BattleScene::ShowBattleMap() {
  if (!CanInspectBattle()) return;
  std::optional<cts::protocol::BattleMapView> map;
  if (!boss_test_session_) {
    if (!online_) {
      if (const auto* run = local_session_->run())
        map = cts::network::ProjectBattleMap(*run);
    } else {
      auto& lobby = OnlineGame::Get().lobby();
      if (online_host_) {
        if (const auto* run = lobby.HostRun())
          map = cts::network::ProjectBattleMap(*run);
      } else if (auto* guest = lobby.GuestClient();
                 guest && lobby.GuestConnected()) {
        const auto* session = guest->Session();
        if (session && session->CurrentSetup() &&
            guest->ActiveBattle() == session->CurrentSetup()->battle) {
          map = session->CurrentBattleMap();
        }
      }
    }
  }
  BeginInspection("地图 · 仅查看", 630.0f);
  if (map) {
    auto* preview = CreateBattleMapPreview(*map);
    preview->setPosition(kDesignWidth * 0.5f, 365.0f);
    inspection_panel_->addChild(preview);
  } else {
    auto* label =
        theme::MakeLabel(boss_test_session_ ? "此测试战斗没有冒险路线"
                                            : "当前战斗没有可查看的地图",
                         22.0f, theme::kTextDim);
    label->setPosition(kDesignWidth * 0.5f, 365.0f);
    inspection_panel_->addChild(label);
  }
}

/***************************************************************************
  函数名称：BattleScene::ShowRunRecap
  功    能：显示执行回顾。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CanInspectBattle、OnlineGame::Get、lobby.HostRun。
 ***************************************************************************/
void BattleScene::ShowRunRecap() {
  if (tutorial_ || boss_test_session_ || choice_overlay_ || !CanInspectBattle())
    return;

  std::optional<cts::content::RunStatistics> statistics;
  if (online_) {
    auto& lobby = OnlineGame::Get().lobby();
    if (online_host_) {
      if (const auto* run = lobby.HostRun()) statistics = run->Statistics();
    } else if (lobby.GuestConnected()) {
      statistics = lobby.AdventureView().statistics;
    }
  } else if (const auto* run = local_session_->run()) {
    statistics = run->Statistics();
  }
  if (!statistics) {
    Toast::Show(this, "暂无可查看的冒险复盘数据");
    return;
  }

  recap_panel_ = RunRecap::Open(this, std::move(*statistics),
                                [this]() { CloseInspection(); });
  if (recap_panel_ != nullptr) {
    inspection_panel_ = recap_panel_;
    RefreshCombatInput();
    RefreshPotionPanel();
  }
}

/***************************************************************************
  函数名称：BattleScene::ShowPermanentDeck
  功    能：显示永久牌组。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CanInspectBattle、local_session_->active_battle、read_run。
 ***************************************************************************/
void BattleScene::ShowPermanentDeck() {
  if (!CanInspectBattle()) return;
  std::vector<CardViewData> cards;
  bool found_deck = false;
  auto add_entry = [&cards](battle::DeckEntry entry) {
    cards.push_back(ToCardViewData(GameSession::BuildCardData(entry)));
  };
  const auto read_run = [&](const cts::content::AdventureRun* run,
                            battle::BattleId id) {
    if (!run || !run->StartedSetup() || run->StartedSetup()->battle != id)
      return;
    for (const auto& seat : run->StartedSetup()->players) {
      if (seat.player != battle::PlayerId{1}) continue;
      for (const auto& entry : seat.permanentDeck) add_entry(entry);
      found_deck = true;
      break;
    }
  };
  if (!online_) {
    if (auto id = local_session_->active_battle())
      read_run(local_session_->run(), *id);
  } else {
    auto& lobby = OnlineGame::Get().lobby();
    if (online_host_) {
      if (auto id = lobby.HostActiveBattle())
        read_run(lobby.HostRun(), cts::network::ToBattle(*id));
    } else if (auto* guest = lobby.GuestClient();
               guest && lobby.GuestConnected()) {
      const auto* session = guest->Session();
      if (session && session->CurrentSetup() &&
          guest->ActiveBattle() == session->CurrentSetup()->battle) {
        for (const auto& seat : session->CurrentSetup()->players) {
          if (seat.player != guest->Self()) continue;
          for (const auto& entry : seat.permanentDeck)
            add_entry(cts::network::ToBattle(entry));
          found_deck = true;
          break;
        }
      }
    }
  }
  if (!found_deck) {
    Toast::Show(this, "当前战斗没有可查看的入战牌组");
    return;
  }
  ShowCardInspection("完整牌组 · 本人入战时", std::move(cards));
}

/***************************************************************************
  函数名称：BattleScene::ShowPile
  功    能：显示牌堆。
  输入参数：kind：本次操作的类别。
  返 回 值：无。
  说    明：处理过程中调用 CanInspectBattle、facade_->GetState、ShowCardInspection。
 ***************************************************************************/
void BattleScene::ShowPile(PileKind kind) {
  if (!CanInspectBattle()) return;
  inspection_pile_ = kind;
  inspection_pile_version_ = facade_->GetState().battle_version;
  ShowCardInspection(std::string(PileName(kind)) + " · 顺序已隐藏",
                     facade_->GetPileCards(kind));
}

/***************************************************************************
  函数名称：BattleScene::BeginInspection
  功    能：开始查看。
  输入参数：title：标题文本；height：高度。
  返 回 值：无。
  说    明：处理过程中调用 Node::create、addChild、DrawNode::create。
 ***************************************************************************/
void BattleScene::BeginInspection(const std::string& title, float height) {
  inspection_panel_ = Node::create();
  addChild(inspection_panel_, 6000);

  auto* veil = DrawNode::create();
  veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight),
                      Color4F(0, 0, 0, 0.6f));
  inspection_panel_->addChild(veil);
  auto* swallow = EventListenerTouchOneByOne::create();
  swallow->setSwallowTouches(true);
  swallow->onTouchBegan = [this, panel = inspection_panel_](Touch*, Event*) {
    return inspection_panel_ == panel;
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);
  auto* wheel = EventListenerMouse::create();
  wheel->onMouseScroll = [this, panel = inspection_panel_](Event* event) {
    if (inspection_panel_ == panel) event->stopPropagation();
  };
  getEventDispatcher()->addEventListenerWithSceneGraphPriority(wheel, veil);

  constexpr float width = 940.0f;
  const Rect rect((kDesignWidth - width) * 0.5f,
                  (kDesignHeight - height) * 0.5f, width, height);
  auto* panel = DrawNode::create();
  theme::DrawPanel(panel, rect, 12.0f,
                   theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                   theme::ToColor4F(theme::kGold, 0.6f));
  inspection_panel_->addChild(panel);
  auto* label = theme::MakeLabel(title, 22.0f);
  label->setPosition(rect.getMidX(), rect.getMaxY() - 32.0f);
  inspection_panel_->addChild(label);

  auto* close = FlatButton::Create("关闭", Size(140, 46),
                                   [this]() { CloseInspection(); });
  close->setPosition(rect.getMidX(), rect.origin.y + 44.0f);
  inspection_panel_->addChild(close);
  RefreshCombatInput();
  RefreshPotionPanel();
}

/***************************************************************************
  函数名称：BattleScene::ShowCardInspection
  功    能：显示牌查看。
  输入参数：title：标题文本；cards：参与处理的卡牌集合。
  返 回 值：无。
  说    明：处理过程中调用 BeginInspection、theme::MakeLabel、pile_page_label_->setPosition。
 ***************************************************************************/
void BattleScene::ShowCardInspection(const std::string& title,
                                     std::vector<CardViewData> cards) {
  inspection_cards_ = std::move(cards);
  pile_page_ = 0;
  BeginInspection(title, kDesignHeight);

  pile_page_label_ = theme::MakeLabel("", 14.0f, theme::kTextDim);
  pile_page_label_->setPosition(kDesignWidth * 0.5f, kDesignHeight - 62.0f);
  inspection_panel_->addChild(pile_page_label_);

  pile_cards_ = Node::create();
  inspection_panel_->addChild(pile_cards_, 2);

  pile_prev_ = FlatButton::Create("上一页", Size(140, 44), [this]() {
    if (pile_page_ > 0) {
      --pile_page_;
      RefreshPilePage();
    }
  });
  pile_prev_->setPosition(kDesignWidth * 0.5f - 250.0f, 44.0f);
  inspection_panel_->addChild(pile_prev_);

  pile_next_ = FlatButton::Create("下一页", Size(140, 44), [this]() {
    if (pile_page_ + 1 < pile_page_count_) {
      ++pile_page_;
      RefreshPilePage();
    }
  });
  pile_next_->setPosition(kDesignWidth * 0.5f + 250.0f, 44.0f);
  inspection_panel_->addChild(pile_next_);

  RefreshPilePage();
}

/***************************************************************************
  函数名称：BattleScene::RefreshPilePage
  功    能：更新牌堆页面的显示状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 pile_cards_->removeAllChildren、pile_page_label_->setString、pile_prev_->SetEnabled。
 ***************************************************************************/
void BattleScene::RefreshPilePage() {
  if (pile_cards_ == nullptr || facade_ == nullptr) {
    return;
  }
  pile_cards_->removeAllChildren();
  const auto& cards = inspection_cards_;
  const int per_page = 8;
  pile_page_count_ =
      std::max(1, (static_cast<int>(cards.size()) + per_page - 1) / per_page);
  pile_page_ = std::max(0, std::min(pile_page_, pile_page_count_ - 1));
  if (pile_page_label_ != nullptr) {
    pile_page_label_->setString("第 " + std::to_string(pile_page_ + 1) + " / " +
                                std::to_string(pile_page_count_) + " 页 · 共 " +
                                std::to_string(cards.size()) + " 张");
  }
  if (pile_prev_ != nullptr) {
    pile_prev_->SetEnabled(pile_page_ > 0);
  }
  if (pile_next_ != nullptr) {
    pile_next_->SetEnabled(pile_page_ + 1 < pile_page_count_);
  }
  if (cards.empty()) {
    auto* empty = theme::MakeLabel("没有卡牌", 20.0f, theme::kTextDim);
    empty->setPosition(kDesignWidth * 0.5f, 360.0f);
    pile_cards_->addChild(empty);
    return;
  }

  const int start = pile_page_ * per_page;
  const int count = std::min(per_page, static_cast<int>(cards.size()) - start);
  const float scale = 1.2f;
  const float card_width = kCardWidth * scale;
  const float card_height = kCardHeight * scale;
  const float gap_x = 24.0f;
  const float gap_y = 24.0f;
  const float top = 620.0f;
  for (int i = 0; i < count; ++i) {
    const int row = i / 4;
    const int column = i % 4;
    const int row_start = row * 4;
    const int row_count = std::min(4, count - row_start);
    const float row_width = row_count * card_width + (row_count - 1) * gap_x;
    const float start_x =
        kDesignWidth * 0.5f - row_width * 0.5f + card_width * 0.5f;
    const float x = start_x + column * (card_width + gap_x);
    const float y = top - row * (card_height + gap_y) - card_height * 0.5f;
    auto* card_view =
        CardView::Create(cards[static_cast<std::size_t>(start + i)]);
    card_view->setScale(scale);
    card_view->setPosition(x, y);
    pile_cards_->addChild(card_view);
  }
}

/***************************************************************************
  函数名称：BattleScene::ValidateQueuedPlay
  功    能：检查已排队出牌是否合法。
  输入参数：state：当前战斗界面状态；play：出牌。
  返 回 值：数值，未取得结果时为空。
  说    明：处理过程中调用 HandIndex。
 ***************************************************************************/
std::optional<int> BattleScene::ValidateQueuedPlay(
    const BattleViewState& state, const QueuedPlay& play) const {
  if (play.battle_id != state.battle_id || play.round != state.turn_number)
    return std::nullopt;
  const auto index = HandIndex(state, play.instance_id);
  if (!index) return std::nullopt;
  const auto& card = state.hand[*index];
  if (card.definition_id != play.definition_id ||
      card.upgraded != play.upgraded || card.target != play.targeting ||
      !card.playable)
    return std::nullopt;
  if (card.target == TargetType::kSingleEnemy &&
      std::none_of(
          state.enemies.begin(), state.enemies.end(), [&](const auto& enemy) {
            return IsTargetableEnemy(enemy) && enemy.id == play.target_id;
          }))
    return std::nullopt;
  return index;
}

/***************************************************************************
  函数名称：BattleScene::CancelQueuedPlay
  功    能：清除暂存出牌和结束行动标记。
  输入参数：无。
  返 回 值：无。
  说    明：消费失败反馈并更新输入状态及提示，调用时需要有效的战斗接口。
 ***************************************************************************/
void BattleScene::CancelQueuedPlay() {
  queued_plays_.clear();
  play_in_flight_.reset();
  queued_end_turn_ = false;
  end_turn_in_flight_ = false;
  wait_for_choice_after_.reset();
  (void)facade_->ConsumeCombatActionFailure();
  RefreshCombatInput();
  RefreshPlayNotice();
}

/***************************************************************************
  函数名称：BattleScene::FinishQueuedAction
  功    能：结束已排队行为。
  输入参数：failure：失败。
  返 回 值：无。
  说    明：处理过程中调用 queued_plays_.push_front、hand_->RejectCard、Toast::Show。
 ***************************************************************************/
void BattleScene::FinishQueuedAction(const std::optional<PlayResult>& failure) {
  const bool retry =
      failure && failure->error == PlayCardError::kWaitingForChoice;
  if (retry) {
    // 上一帧之后，另一席位可能已经触发选择。
    wait_for_choice_after_ = failure->wait_for_choice_after;
    if (play_in_flight_) queued_plays_.push_front(*play_in_flight_);
    if (end_turn_in_flight_) queued_end_turn_ = true;
  } else if (failure) {
    if (play_in_flight_) hand_->RejectCard(play_in_flight_->instance_id);
    Toast::Show(this, failure->message);
  }
  play_in_flight_.reset();
  end_turn_in_flight_ = false;
}

/***************************************************************************
  函数名称：BattleScene::TrySubmitQueuedPlay
  功    能：按当前快照推进联机操作队列。
  输入参数：state：当前战斗界面状态。
  返 回 值：无。
  说    明：选择等待期间保留队列，重新校验卡牌和目标后一次提交一项。
 ***************************************************************************/
void BattleScene::TrySubmitQueuedPlay(const BattleViewState& state) {
  if (paused_ || facade_->CombatActionPending()) return;
  const auto failure = facade_->ConsumeCombatActionFailure();
  const bool finished_action = play_in_flight_ || end_turn_in_flight_;
  if (finished_action) FinishQueuedAction(failure);
  const bool valid_turn = state.player.alive && !state.self_ready &&
                          !state.battle_over &&
                          state.phase == TurnPhase::kPlayerTurn;
  if (!valid_turn ||
      (queued_end_turn_ && (end_turn_battle_ != state.battle_id ||
                            end_turn_round_ != state.turn_number)))
    queued_end_turn_ = false;
  if (!valid_turn) {
    queued_plays_.clear();
    wait_for_choice_after_.reset();
  }
  if (wait_for_choice_after_ && state.battle_version > *wait_for_choice_after_)
    wait_for_choice_after_.reset();
  // 多次选择期间保留剩余队列，动画不阻塞联机队列。
  if (!valid_turn || wait_for_choice_after_ || state.pending_choice.active ||
      (inspection_panel_ && !recap_panel_) || potion_panel_) {
    if (finished_action) RefreshAll();
    return;
  }
  if (!finished_action && queued_plays_.empty() && !queued_end_turn_) return;
  while (!queued_plays_.empty()) {
    auto play = queued_plays_.front();
    queued_plays_.pop_front();
    const auto index = ValidateQueuedPlay(state, play);
    if (!index) {
      hand_->RejectCard(play.instance_id);
      Toast::Show(this, "暂存的卡牌或目标已失效");
      continue;
    }
    play_in_flight_ = play;
    const auto result = facade_->PlayCard(*index, play.target_id);
    if (!result.ok())
      FinishQueuedAction(result);
    else if (!facade_->CombatActionPending())
      FinishQueuedAction(std::nullopt);
    ResolveEvents();
    return;
  }
  if (queued_end_turn_) {
    queued_end_turn_ = false;
    end_turn_in_flight_ = true;
    const auto result = facade_->EndTurn();
    if (!result.ok())
      FinishQueuedAction(result);
    else if (!facade_->CombatActionPending())
      FinishQueuedAction(std::nullopt);
    ResolveEvents();
    return;
  }
  if (finished_action)
    RefreshAll();
  else {
    RefreshCombatInput();
    RefreshPlayNotice();
  }
}

/***************************************************************************
  函数名称：BattleScene::OnPlayRequested
  功    能：响应出牌请求操作。
  输入参数：released：卡面数据参数；target_id：界面实体编号，零为自身，负一为队友，正数为敌人；
            dragged：是否标志参数。
  返 回 值：无。
  说    明：处理过程中调用 facade_->GetState、CanAimCards、HandIndex。
 ***************************************************************************/
void BattleScene::OnPlayRequested(const CardViewData& released, int target_id,
                                  bool dragged) {
  const auto& state = facade_->GetState();
  if ((!online_ && resolving_) || paused_ || battle_finished_ ||
      inspection_panel_ || potion_panel_ || queued_end_turn_ ||
      end_turn_in_flight_ || !CanAimCards(state) ||
      state.battle_id != hand_battle_id_ || state.turn_number != hand_round_) {
    return;
  }
  const int instance_id = released.instance_id;
  const auto index = HandIndex(state, instance_id);
  if (!index) return;
  const auto& card = state.hand[*index];
  if (card.definition_id != released.definition_id ||
      card.upgraded != released.upgraded || card.target != released.target) {
    Toast::Show(this, "卡牌已变化，请重新出牌");
    return;
  }
  if (target_id == -2) {
    int alive = 0;
    int only_enemy = -1;
    for (const auto& enemy : state.enemies) {
      if (IsTargetableEnemy(enemy)) {
        ++alive;
        only_enemy = enemy.id;
      }
    }
    const bool teach_target =
        tutorial_ && tutorial_->controller.Step() == TutorialStep::Attack;
    if (!teach_target && alive == 1 && (!online_ || !dragged)) {
      target_id = only_enemy;
    } else {
      Toast::Show(this, "这张牌需要拖到敌人身上");
      return;
    }
  }
  if (card.target == TargetType::kSingleEnemy &&
      std::none_of(state.enemies.begin(), state.enemies.end(),
                   [target_id](const auto& enemy) {
                     return enemy.id == target_id && IsTargetableEnemy(enemy);
                   })) {
    Toast::Show(this, "目标已不可选，请重新瞄准");
    return;
  }
  if (online_) {
    if ((play_in_flight_ && play_in_flight_->instance_id == instance_id) ||
        std::any_of(queued_plays_.begin(), queued_plays_.end(),
                    [instance_id](const auto& play) {
                      return play.instance_id == instance_id;
                    }))
      return;
    if (card.unplayable) {
      Toast::Show(this, card.blocked_reason.empty() ? "此牌不可打出"
                                                    : card.blocked_reason);
      return;
    }
    if (queued_plays_.size() + (play_in_flight_ ? 1u : 0u) >= kMaxQueuedPlays) {
      Toast::Show(this, "暂存出牌已满，请等待结算");
      return;
    }
    queued_plays_.push_back({state.battle_id, state.turn_number, instance_id,
                             card.definition_id, card.upgraded, card.target,
                             target_id});
    RefreshPlayNotice();
    TrySubmitQueuedPlay(state);
    return;
  }
  SubmitPlay(*index, instance_id, target_id);
}

/***************************************************************************
  函数名称：BattleScene::SubmitPlay
  功    能：提交手牌操作并安排表现反馈。
  输入参数：hand_index：手牌列表中的下标；instance_id：卡牌实例编号；target_id：界面实体编号，
            零为自身，负一为队友，正数为敌人。
  返 回 值：无。
  说    明：单机成功后播放动作并移除手牌，访客等待房主快照确认。
 ***************************************************************************/
void BattleScene::SubmitPlay(int hand_index, int instance_id, int target_id) {
  const auto& cards = facade_->GetState().hand;
  const bool attack = hand_index >= 0 &&
                      static_cast<std::size_t>(hand_index) < cards.size() &&
                      cards[hand_index].type == CardType::kAttack;
  const PlayResult result = facade_->PlayCard(hand_index, target_id);
  if (!result.ok()) {
    hand_->RejectCard(instance_id);
    Toast::Show(this, result.message);
    if (result.error == PlayCardError::kNotEnoughEnergy) {
      const auto& state = facade_->GetState();
      energy_->SetValue(state.player.energy, state.player.max_energy, true);
    }
    return;
  }
  if (!online_) {
    battle_art::Act(player_body_, attack ? 1 : 2, attack ? 66 : 8);
    local_session_->AddCardPlayed();
    hand_->RemoveCardAnimated(instance_id, Vec2(1226.0f, 52.0f));
  }
  // 访客可能先收到发送结果。只有房主确认并返回权威快照后才更新手牌。
  ResolveEvents();
}

/***************************************************************************
  函数名称：BattleScene::OnEndTurn
  功    能：处理结束行动按钮请求。
  输入参数：无。
  返 回 值：无。
  说    明：联机时登记场次和轮次，等待暂存出牌处理完毕后提交。
 ***************************************************************************/
void BattleScene::OnEndTurn() {
  const auto& state = facade_->GetState();
  if ((!online_ && resolving_) || paused_ || battle_finished_ ||
      inspection_panel_ || potion_panel_ || queued_end_turn_ ||
      end_turn_in_flight_ || !CanAimCards(state))
    return;
  if (online_) {
    queued_end_turn_ = true;
    end_turn_battle_ = state.battle_id;
    end_turn_round_ = state.turn_number;
    RefreshAll();
    TrySubmitQueuedPlay(facade_->GetState());
    return;
  }
  const PlayResult result = facade_->EndTurn();
  if (!result.ok()) {
    Toast::Show(this, result.message);
    return;
  }
  ResolveEvents();
}

/***************************************************************************
  函数名称：BattleScene::ResolveEvents
  功    能：将战斗更新转换为待播放的表现事件。
  输入参数：refresh_if_idle：是否刷新在条件满足时idle。
  返 回 值：无。
  说    明：正式单机终局需要及时交回冒险层，避免展示结束后丢失结果。
 ***************************************************************************/
void BattleScene::ResolveEvents(bool refresh_if_idle) {
  // 正式冒险结果在展示完毕和结算场景销毁后仍须保留。
  if (!online_ && !tutorial_ && !boss_test_session_ &&
      !local_terminal_settled_ && facade_->IsOver() && local_session_) {
    const auto room = local_session_->current_node_type();
    if (!facade_->GetState().victory ||
        (local_session_->IsFinalMap() &&
         (room == NodeType::kDragon || room == NodeType::kBoss))) {
      local_terminal_settled_ = local_session_->FinishBattle();
    }
  }
  auto events = facade_->ConsumeEvents();
  if (resolving_) {
    // 本地出牌到达时，先前的房主事件可能仍在播放。按顺序追加事件，避免中断或重播。
    for (auto& event : events) pending_events_.push_back(std::move(event));
    if (refresh_if_idle) RefreshAll();
    return;
  }
  if (events.empty()) {
    if (refresh_if_idle) FinishResolution();
    return;
  }
  pending_events_ = std::move(events);
  pending_index_ = 0;
  resolving_ = true;
  if (online_)
    RefreshAll();
  else
    RefreshCombatInput();
  PlayNextEvent(0.0f);
}

/***************************************************************************
  函数名称：BattleScene::PlayNextEvent
  功    能：按队列顺序播放下一条战斗事件。
  输入参数：未命名参数：数值。
  返 回 值：无。
  说    明：依据事件的播放时长调度下一步，队列耗尽后执行收尾。
 ***************************************************************************/
void BattleScene::PlayNextEvent(float /*dt*/) {
  if (pending_index_ >= pending_events_.size()) {
    FinishResolution();
    return;
  }
  const BattleEvent event = pending_events_[pending_index_++];
  const float delay = ApplyEvent(event);
  RefreshBars();
  scheduleOnce([this](float delta) { PlayNextEvent(delta); },
               std::max(0.03f, delay), "battle_event");
}

/***************************************************************************
  函数名称：BattleScene::FinishResolution
  功    能：结束当前一轮事件播放。
  输入参数：无。
  返 回 值：无。
  说    明：清除播放进度，重新刷新视图并检查终局。
 ***************************************************************************/
void BattleScene::FinishResolution() {
  unschedule("battle_event");
  resolving_ = false;
  pending_events_.clear();
  pending_index_ = 0;
  RefreshAll();
  CheckBattleEnd();
}

/***************************************************************************
  函数名称：BattleScene::ApplyEvent
  功    能：计算数值中的应用事件。
  输入参数：event：当前事件。
  返 回 值：应用事件。
  说    明：处理过程中调用 battle_art::Act、ShowFloating、PositionOf。
 ***************************************************************************/
float BattleScene::ApplyEvent(const BattleEvent& event) {
  float delay = 0.16f;
  switch (event.type) {
    case BattleEventType::kDamage: {
      for (const auto& enemy : enemies_)
        if (enemy.id == event.source_id && enemy.alive)
          battle_art::Act(enemy.root, 1, -48);
      if (online_ && event.source_id == 0) battle_art::Act(player_body_, 1, 56);
      ShowFloating(PositionOf(event.target_id) + Vec2(0, 48),
                   "-" + std::to_string(event.value), theme::kHp);
      ShakeAt(PositionOf(event.target_id));
      if (!online_ && event.target_id != 0) {
        local_session_->AddDamageDealt(event.value);
      }
      delay = 0.32f;
      break;
    }
    case BattleEventType::kBlockGained:
      if (event.target_id == 0) battle_art::Act(player_body_, 2, 9);
      if (event.target_id == -1) battle_art::Act(ally_body_, 2, 9);
      ShowFloating(PositionOf(event.target_id) + Vec2(0, 44),
                   "+" + std::to_string(event.value) + " 盾", theme::kBlock);
      delay = 0.24f;
      break;
    case BattleEventType::kBlockAbsorbed:
      ShowFloating(PositionOf(event.target_id) + Vec2(0, 44),
                   "抵挡 " + std::to_string(event.value),
                   Color3B(160, 200, 240));
      delay = 0.26f;
      break;
    case BattleEventType::kPoisonTick:
      ShowFloating(PositionOf(event.target_id) + Vec2(0, 44),
                   "-" + std::to_string(event.value) + " 毒", theme::kPoison);
      delay = 0.3f;
      break;
    case BattleEventType::kHeal:
      ShowFloating(PositionOf(event.target_id) + Vec2(0, 44),
                   "+" + std::to_string(event.value), theme::kPoison);
      delay = 0.24f;
      break;
    case BattleEventType::kDeath:
      delay = 0.36f;
      break;
    case BattleEventType::kTurnStart:
      battle_art::Act(player_body_, 0, 14);
      ShowBanner("你的回合", theme::kGold);
      // 联机手牌已按最新权威快照更新，不回放旧的交互状态。
      if (!online_) RefreshHand();
      delay = 0.4f;
      break;
    case BattleEventType::kTurnEnd:
      battle_art::Act(player_body_, 2, -14);
      ShowBanner("敌方回合", Color3B(200, 120, 110));
      // 单机按回合事件播弃牌；联机的动画不能取消下一轮的拖拽。
      if (!online_) {
        hand_->ClearHover();
        hand_->SetPlayerTurn(false);
        hand_->DiscardToHand(facade_->GetState().hand);
      }
      delay = 0.4f;
      break;
    case BattleEventType::kShuffle:
      Toast::Show(this, "弃牌堆已洗入抽牌堆");
      delay = 0.2f;
      break;
    case BattleEventType::kCardChanged:
      return ShowCardChanges(event);
    case BattleEventType::kPotionRejected:
      Toast::Show(this, event.text);
      return 0.03f;
    default:
      delay = 0.05f;
      break;
  }
  if (!event.text.empty()) {
    AddLog(event);
  }
  return delay;
}

/***************************************************************************
  函数名称：BattleScene::ShowCardChanges
  功    能：显示牌变化。
  输入参数：first：首个条目。
  返 回 值：显示牌变化。
  说    明：处理过程中调用 AddLog、Node::create、panel->setPosition。
 ***************************************************************************/
float BattleScene::ShowCardChanges(const BattleEvent& first) {
  // 每次展示一页，超出的结果留到下一次播放，不只写进战斗日志。
  const bool paired = first.previous_card.has_value();
  const bool transformed = paired || first.card_transformation;
  const std::size_t page_size = paired ? 2 : 4;
  std::vector<const BattleEvent*> shown{&first};
  AddLog(first);
  while (shown.size() < page_size && pending_index_ < pending_events_.size()) {
    const auto& next = pending_events_[pending_index_];
    if (next.type != BattleEventType::kCardChanged ||
        next.previous_card.has_value() != paired ||
        (next.previous_card.has_value() || next.card_transformation) !=
            transformed)
      break;
    ++pending_index_;
    shown.push_back(&next);
    AddLog(next);
  }
  const bool more =
      pending_index_ < pending_events_.size() &&
      pending_events_[pending_index_].type == BattleEventType::kCardChanged;
  auto* panel = Node::create();
  panel->setPosition(kDesignWidth * 0.5f, 408.0f);
  panel->setCascadeOpacityEnabled(true);
  addChild(panel, 3000);
  auto* background = DrawNode::create();
  const float spacing = paired ? 328.0f : 148.0f;
  const float width = std::max(220.0f, spacing * shown.size() + 28.0f);
  theme::DrawPanel(background, Rect(-width * 0.5f, -112, width, 230), 10.0f,
                   Color4F(0.09f, 0.10f, 0.15f, 0.97f),
                   theme::ToColor4F(theme::kGold, 0.65f));
  panel->addChild(background);
  std::string caption = transformed ? "卡牌变化" : "获得卡牌";
  if (more) caption += " · 还有结果";
  auto* title = theme::MakeLabel(caption, 18.0f, theme::kGold);
  title->setPosition(0, 98);
  panel->addChild(title);
  const auto show = [&](const CardViewData& data, float x) {
    auto* card = CardView::Create(data);
    if (!card) return;
    card->setScale(0.83f);
    card->setPosition(x, -12);
    panel->addChild(card);
  };
  const float left = -spacing * 0.5f * (shown.size() - 1);
  for (std::size_t i = 0; i < shown.size(); ++i) {
    const auto& event = *shown[i];
    if (!event.card) continue;
    const float x = left + spacing * i;
    if (event.previous_card) {
      show(*event.previous_card, x - 77.0f);
      show(*event.card, x + 77.0f);
      auto* arrow = theme::MakeLabel("→", 22.0f, theme::kGold);
      arrow->setPosition(x, -12);
      panel->addChild(arrow);
    } else {
      show(*event.card, x);
    }
  }
  panel->setOpacity(0);
  panel->runAction(
      Sequence::create(FadeIn::create(0.12f), DelayTime::create(1.10f),
                       FadeOut::create(0.14f), RemoveSelf::create(), nullptr));
  return 1.4f;
}

/***************************************************************************
  函数名称：BattleScene::AddLog
  功    能：添加日志。
  输入参数：event：当前事件。
  返 回 值：无。
  说    明：处理过程中调用 log_view_->AddLine。
 ***************************************************************************/
void BattleScene::AddLog(const BattleEvent& event) {
  if (log_view_ == nullptr) {
    return;
  }
  Color3B color = theme::kText;
  switch (event.type) {
    case BattleEventType::kDamage:
      color = theme::kHp;
      break;
    case BattleEventType::kBlockGained:
    case BattleEventType::kBlockAbsorbed:
      color = theme::kBlock;
      break;
    case BattleEventType::kPoisonTick:
      color = theme::kPoison;
      break;
    case BattleEventType::kTurnStart:
    case BattleEventType::kTurnEnd:
      color = theme::kGold;
      break;
    case BattleEventType::kDeath:
      color = theme::kTextDim;
      break;
    default:
      break;
  }
  log_view_->AddLine(event.text, color);
}

/***************************************************************************
  函数名称：BattleScene::ShowFloating
  功    能：显示浮动。
  输入参数：position：目标位置；text：待处理的文本；color：显示颜色。
  返 回 值：无。
  说    明：处理过程中调用 theme::MakeLabel、label->enableShadow、Color4B。
 ***************************************************************************/
void BattleScene::ShowFloating(const Vec2& position, const std::string& text,
                               const Color3B& color) {
  auto* label = theme::MakeLabel(text, 24.0f, color);
  label->enableShadow(Color4B(0, 0, 0, 180), Size(2, -2));
  label->setPosition(position);
  label->setLocalZOrder(4000);
  addChild(label);
  label->runAction(
      Sequence::create(Spawn::create(MoveBy::create(0.55f, Vec2(0, 54)),
                                     FadeOut::create(0.55f), nullptr),
                       RemoveSelf::create(), nullptr));
}

/***************************************************************************
  函数名称：BattleScene::ShowBanner
  功    能：显示横幅。
  输入参数：text：待处理的文本；color：显示颜色。
  返 回 值：无。
  说    明：处理过程中调用 theme::MakeLabel、label->enableShadow、Color4B。
 ***************************************************************************/
void BattleScene::ShowBanner(const std::string& text, const Color3B& color) {
  auto* label = theme::MakeLabel(text, 40.0f, color);
  label->enableShadow(Color4B(0, 0, 0, 200), Size(3, -3));
  label->setPosition(kDesignWidth * 0.5f, 470.0f);
  label->setLocalZOrder(3000);
  label->setScale(0.85f);
  label->setOpacity(0);
  addChild(label);
  label->runAction(
      Sequence::create(Spawn::create(FadeIn::create(0.12f),
                                     ScaleTo::create(0.12f, 1.0f), nullptr),
                       DelayTime::create(0.45f), FadeOut::create(0.25f),
                       RemoveSelf::create(), nullptr));
}

/***************************************************************************
  函数名称：BattleScene::ShakeAt
  功    能：抖动位于。
  输入参数：position：目标位置。
  返 回 值：无。
  说    明：处理过程中调用 widget.center.distance、battle_art::Recoil、hero->getPosition。
 ***************************************************************************/
void BattleScene::ShakeAt(const Vec2& position) {
  for (const auto& widget : enemies_) {
    if (widget.center.distance(position) < 1.0f) {
      battle_art::Recoil(widget.root);
      return;
    }
  }
  for (auto* hero : {player_body_, ally_body_})
    if (hero && hero->getPosition().distance(position) < 1.0f)
      battle_art::Recoil(hero);
}

/***************************************************************************
  函数名称：BattleScene::PositionOf
  功    能：取得位置的。
  输入参数：entity_id：实体编号。
  返 回 值：列表2。
  说    明：处理过程中调用 player_body_->getPosition、Vec2、ally_body_->getPosition。
 ***************************************************************************/
Vec2 BattleScene::PositionOf(int entity_id) const {
  if (entity_id == 0) {
    return player_body_ != nullptr ? player_body_->getPosition()
                                   : Vec2(kPlayerX, kPlayerY);
  }
  if (entity_id == -1 && ally_body_ != nullptr) {
    return ally_body_->getPosition();
  }
  for (const auto& widget : enemies_) {
    if (widget.id == entity_id) {
      return widget.center;
    }
  }
  return Vec2(kDesignWidth * 0.5f, kDesignHeight * 0.5f);
}

/***************************************************************************
  函数名称：BattleScene::HitTestEnemy
  功    能：取得命中测试敌人。
  输入参数：point：当前处理位置。
  返 回 值：命中测试敌人。
  说    明：处理过程中调用 widget.center.distance。
 ***************************************************************************/
int BattleScene::HitTestEnemy(const Vec2& point) const {
  for (const auto& widget : enemies_) {
    if (widget.targetable &&
        widget.center.distance(point) <= widget.radius + 24.0f) {
      return widget.id;
    }
  }
  return -1;
}

/***************************************************************************
  函数名称：BattleScene::RefreshPauseStatus
  功    能：更新暂停状态的显示状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 pause_status_label_->setString、OnlineGame::Get、local_session_->hp。
 ***************************************************************************/
void BattleScene::RefreshPauseStatus() {
  if (pause_status_label_ == nullptr) {
    return;
  }
  if (boss_test_session_) {
    pause_status_label_->setString("测试战斗");
    return;
  }
  if (online_) {
    const auto view = OnlineGame::Get().lobby().AdventureView();
    const std::size_t seat = online_host_ ? 0 : 1;
    if (seat >= view.players.size()) {
      pause_status_label_->setString("");
      return;
    }
    const auto& p = view.players[seat];
    pause_status_label_->setString(
        "HP " + std::to_string(p.hp) + "/" + std::to_string(p.maxHp) +
        " · 金币 " + std::to_string(p.gold) + " · " +
        (view.finalMap ? std::string("最终地图")
                       : "第 " + std::to_string(view.stage) + " 阶段") +
        " · 第 " + std::to_string(view.floor) + " 层 · 牌组 " +
        std::to_string(p.deckSize) + " 张");
    return;
  }
  if (local_session_ != nullptr) {
    pause_status_label_->setString(
        "HP " + std::to_string(local_session_->hp()) + "/" +
        std::to_string(local_session_->max_hp()) + " · 金币 " +
        std::to_string(local_session_->gold()) + " · " +
        (local_session_->IsFinalMap()
             ? std::string("最终地图")
             : "第 " + std::to_string(local_session_->act() + 1) + " 阶段") +
        " · 第 " + std::to_string(local_session_->floor_number()) +
        " 层 · 牌组 " + std::to_string(local_session_->deck().size()) + " 张");
  }
}

/***************************************************************************
  函数名称：BattleScene::TogglePause
  功    能：切换战斗暂停状态。
  输入参数：无。
  返 回 值：无。
  说    明：暂停时停止事件播放，恢复时从当前进度继续。
 ***************************************************************************/
void BattleScene::TogglePause() {
  if (inspection_panel_ || (battle_finished_ && !tutorial_) ||
      (resolving_ && !tutorial_ && !boss_test_session_ && !online_)) {
    return;
  }
  if (!paused_) {
    CloseInspection();
    ClosePotionPanel();
    if (resolving_) unschedule("battle_event");
  }
  paused_ = !paused_;
  pause_overlay_->setVisible(paused_);
  if (paused_) {
    RefreshPauseStatus();
  }
  RefreshAll();
  if (!paused_ && resolving_) {
    // 从已经处理的最后一个真实事件继续；不重发上一条战斗命令。
    PlayNextEvent(0.0f);
  }
}

/***************************************************************************
  函数名称：BattleScene::CheckBattleEnd
  功    能：处理已确认的战斗终局。
  输入参数：无。
  返 回 值：无。
  说    明：通过结束标记避免重复结算，按模式安排返回地图、测试结果或奖励流程。
 ***************************************************************************/
void BattleScene::CheckBattleEnd() {
  if (battle_finished_ || !facade_->IsOver()) {
    return;
  }
  battle_finished_ = true;
  CancelQueuedPlay();
  CloseInspection();
  RefreshPlayNotice();
  const auto& state = facade_->GetState();
  const bool victory = state.victory;
  if (boss_test_session_) {
    ShowBanner(victory ? "测试胜利" : "测试失败",
               victory ? theme::kGold : Color3B(200, 90, 86));
    scheduleOnce(
        [this, victory](float) {
          LeaveBossTest(victory ? BossTestResult::Victory
                                : BossTestResult::Defeat);
        },
        1.4f, "battle_end");
    return;
  }
  if (online_) {
    ShowBanner(victory ? "胜利" : "失败",
               victory ? theme::kGold : Color3B(200, 90, 86));
    scheduleOnce([this](float) { LeaveOnlineToMap(); }, 1.8f, "battle_end");
    return;
  }
  auto& session = *local_session_;
  const NodeType room_type = session.current_node_type();
  if (tutorial_) {
    const bool settled = session.FinishBattle();
    ShowBanner(settled && victory ? "练习胜利" : "练习结束",
               settled && victory ? theme::kGold : theme::kHp);
    scheduleOnce(
        [this, settled, victory](float) {
          if (settled && victory &&
              tutorial_->controller.Step() == TutorialStep::Reward)
            SceneRouter::GoToReward(tutorial_);
          else
            SceneRouter::GoToTutorialEnd(tutorial_, false);
        },
        1.0f, "battle_end");
    return;
  }

  // 把真实终局交回 AdventureRun：奖励、金币、回血和下一场地图都由 B 记录。
  const bool settled = local_terminal_settled_ ? *local_terminal_settled_
                                               : session.FinishBattle();
  if (!settled) {
    ShowBanner("战斗结算失败 · 未覆盖存档", Color3B(200, 90, 86));
    scheduleOnce([](float) { SceneRouter::GoToMainMenu(); }, 2.0f,
                 "battle_end");
    return;
  }

  const bool final_victory =
      victory && session.IsFinalMap() &&
      (room_type == NodeType::kDragon || room_type == NodeType::kBoss);
  if (!victory || final_victory) {
    // 本局结束（失败或最终胜利）后不再保留可继续的存档。
    DeleteSaveFile();
    session.ClearRoomEntry();
  }

  if (victory) {
    ShowBanner("胜利", theme::kGold);
    if (final_victory) {
      scheduleOnce([](float) { SceneRouter::GoToResult(true); }, 1.4f,
                   "battle_end");
    } else if (room_type == NodeType::kEvent &&
               !session.PendingCardRewardGroup()) {
      // 指定事件战已进入 Reward/Rematch；先固定胜利，再展示后续选项。
      // 写入失败时由地图显示重试，不允许进入还未保存的奖励阶段。
      if (session.HasUnsavedEventVictory())
        session.SaveWonEvent(SaveFilePath());
      scheduleOnce([](float) { SceneRouter::GoToMap(); }, 1.2f, "battle_end");
    } else {
      scheduleOnce([](float) { SceneRouter::GoToReward(); }, 1.2f,
                   "battle_end");
    }
  } else {
    ShowBanner("失败", Color3B(200, 90, 86));
    scheduleOnce([](float) { SceneRouter::GoToResult(false); }, 1.6f,
                 "battle_end");
  }
}

/***************************************************************************
  函数名称：BattleScene::OnlineTick
  功    能：轮询联机状态并刷新当前战斗。
  输入参数：无。
  返 回 值：无。
  说    明：先处理大厅消息，再读取战斗更新，访客断线时返回联机地图。
 ***************************************************************************/
void BattleScene::OnlineTick() {
  if (!online_ || !facade_) {
    return;
  }
  auto& lobby = OnlineGame::Get().lobby();
  lobby.Poll();
  if (!online_host_ && lobby.GuestDisconnected()) {
    LeaveOnlineToMap();
    return;
  }
  facade_->Poll();
  const auto& current_state = facade_->GetState();
  // 正常终局也会停止 HostSession；先处理最终快照，再由 CheckBattleEnd 结算。
  if (!battle_finished_ && !current_state.battle_over &&
      ((online_host_ && lobby.Host() && !lobby.Host()->BattleRunning()) ||
       (!online_host_ && lobby.GuestClient() &&
        !lobby.GuestClient()->ActiveBattle()))) {
    LeaveOnlineToMap();
    return;
  }
  const std::uint64_t battle_id = current_state.battle_id;
  if (battle_id != 0 && online_battle_id_ != 0 &&
      battle_id != online_battle_id_) {
    online_battle_id_ = battle_id;
    unschedule("battle_event");
    unschedule("battle_end");
    battle_finished_ = false;
    resolving_ = false;
    pending_events_.clear();
    pending_index_ = 0;
    paused_ = false;
    if (pause_overlay_ != nullptr) {
      pause_overlay_->setVisible(false);
    }
    CancelQueuedPlay();
    ClosePotionPanel();
    CloseInspection();
    choice_request_ = -1;
    last_revision_ = facade_->Revision();
    Toast::Show(this, "房主已重置本场战斗");
    RefreshAll();
  } else {
    if (battle_id != 0 && online_battle_id_ == 0) {
      online_battle_id_ = battle_id;
    }
    CloseInspectionIfInterrupted();
  }
  if (battle_finished_ || paused_) {
    return;
  }
  const std::uint64_t revision = facade_->Revision();
  if (revision != last_revision_) {
    last_revision_ = revision;
    RefreshAll();
  }
  ResolveEvents(false);
  if (!resolving_) CheckBattleEnd();
  if (!battle_finished_) TrySubmitQueuedPlay(facade_->GetState());
}

/***************************************************************************
  函数名称：BattleScene::LeaveBossTest
  功    能：离开首领测试。
  输入参数：result：上一步的处理结果。
  返 回 值：无。
  说    明：处理过程中调用 SceneRouter::GoToBossTest。
 ***************************************************************************/
void BattleScene::LeaveBossTest(BossTestResult result) {
  if (leaving_boss_test_) {
    return;
  }
  leaving_boss_test_ = true;
  battle_finished_ = true;
  // 只销毁本场的临时冒险；不走 FinishBattle、奖励、地图或读写存档。
  SceneRouter::GoToBossTest(boss_test_config_, result);
}

/***************************************************************************
  函数名称：BattleScene::LeaveOnlineToMainMenu
  功    能：停止战斗调度并返回主菜单。
  输入参数：无。
  返 回 值：无。
  说    明：清理队列和提示时会读取战斗视图，保存退出路径需留意客户端已被释放的情况。
 ***************************************************************************/
void BattleScene::LeaveOnlineToMainMenu() {
  unschedule("online_battle_poll");
  unschedule("battle_event");
  battle_finished_ = true;
  CancelQueuedPlay();
  CloseInspection();
  RefreshPlayNotice();
  paused_ = false;
  if (pause_overlay_ != nullptr) {
    pause_overlay_->setVisible(false);
  }
  if (choice_overlay_ != nullptr) {
    choice_overlay_->setVisible(false);
  }
  if (hand_ != nullptr) {
    hand_->SetInteractionEnabled(false);
  }
  if (end_turn_button_ != nullptr) {
    end_turn_button_->SetEnabled(false);
  }
  OnlineGame::Get().Reset();
  SceneRouter::GoToMainMenu();
}

/***************************************************************************
  函数名称：BattleScene::SaveOnlineAndQuit
  功    能：通过当前角色对应的大厅入口保存并退出。
  输入参数：无。
  返 回 值：保存成功并进入退出流程时为 true，否则为 false。
  说    明：保存成功后大厅会释放客户端，场景清理必须注意其生命周期。
 ***************************************************************************/
bool BattleScene::SaveOnlineAndQuit() {
  if (!online_) {
    return false;
  }
  auto& lobby = OnlineGame::Get().lobby();
  const bool saved =
      online_host_ ? lobby.SaveHostAndQuit() : lobby.SaveGuestAndQuit();
  if (!saved) {
    return false;
  }
  LeaveOnlineToMainMenu();
  return true;
}

/***************************************************************************
  函数名称：BattleScene::LeaveOnlineToMap
  功    能：结束当前联机战斗场景并切换到联机地图。
  输入参数：无。
  返 回 值：无。
  说    明：停止战斗轮询和事件播放，交由地图处理冒险进度。
 ***************************************************************************/
void BattleScene::LeaveOnlineToMap() {
  unschedule("online_battle_poll");
  unschedule("battle_event");
  unschedule("battle_end");
  battle_finished_ = true;
  CancelQueuedPlay();
  CloseInspection();
  RefreshPlayNotice();
  paused_ = false;
  if (pause_overlay_ != nullptr) {
    pause_overlay_->setVisible(false);
  }
  if (choice_overlay_ != nullptr) {
    choice_overlay_->setVisible(false);
  }
  if (hand_ != nullptr) {
    hand_->SetInteractionEnabled(false);
  }
  if (end_turn_button_ != nullptr) {
    end_turn_button_->SetEnabled(false);
  }
  OnlineGame::Get().lobby().Poll();
  SceneRouter::GoToOnlineMap();
}

/***************************************************************************
  函数名称：CreateBattleScene
  功    能：创建战斗场景。
  输入参数：tutorial：教程上下文。
  返 回 值：创建的战斗场景节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateBattleScene(std::shared_ptr<TutorialRunContext> tutorial) {
  auto* scene = Scene::create();
  const bool is_tutorial = tutorial != nullptr;
  if (auto* layer = BattleScene::Create(std::move(tutorial))) {
    scene->addChild(layer);
  } else if (is_tutorial) {
    return nullptr;
  }
  return scene;
}

/***************************************************************************
  函数名称：CreateBossTestBattleScene
  功    能：创建首领测试战斗场景。
  输入参数：config：本次操作的配置。
  返 回 值：创建的首领测试战斗场景节点指针，失败时返回 nullptr。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateBossTestBattleScene(const BossTestConfig& config) {
  auto* layer = BattleScene::CreateBossTest(config);
  if (layer == nullptr) {
    return nullptr;
  }
  auto* scene = Scene::create();
  scene->addChild(layer);
  return scene;
}

/***************************************************************************
  函数名称：CreateOnlineBattleScene
  功    能：创建联机战斗场景。
  输入参数：无。
  返 回 值：创建的联机战斗场景节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Scene* CreateOnlineBattleScene() {
  auto* scene = Scene::create();
  if (auto* layer = BattleScene::CreateOnline()) {
    scene->addChild(layer);
  }
  return scene;
}

}  // namespace cocosthespire
