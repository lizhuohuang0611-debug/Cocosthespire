#include "Scenes/BattleScene.h"

#include <algorithm>
#include <string>

#include "Common/BattleFacadeAdapter.h"
#include "Common/Constants.h"
#include "Common/GameSession.h"
#include "Common/SceneRouter.h"
#include "Integration/AdventureBattleView.h"
#include "Mock/MockBattleClient.h"
#include "Scenes/Scenes.h"
#include "UI/HandLayout.h"
#include "UI/PotionBar.h"
#include "UI/RelicBar.h"
#include "UI/Theme.h"
#include "UI/Toast.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kEnemyCenterY = 428.0f;
constexpr float kEnemySpacing = 214.0f;
constexpr float kPlayerX = 238.0f;
constexpr float kPlayerY = 402.0f;

Color3B EnemyColor(bool boss, size_t index)
{
    if (boss)
    {
        return Color3B(140, 62, 74);
    }
    return index % 2 == 0 ? Color3B(72, 96, 108) : Color3B(96, 84, 110);
}

void DrawEnemyPortrait(DrawNode* body, const std::string& name, bool boss, size_t index,
                       float radius)
{
    const Color3B color = EnemyColor(boss, index);
    body->drawSolidCircle(Vec2(0, -radius), radius * 0.8f, 0, 32,
                          Color4F(0, 0, 0, 0.22f));
    body->drawSolidCircle(Vec2::ZERO, radius, 0, 40, theme::ToColor4F(color));
    body->drawCircle(Vec2::ZERO, radius, 0, 40, false,
                     theme::ToColor4F(theme::LerpColor(color, Color3B(255, 255, 255), 0.3f)));

    const bool dragon = name.find("龙") != std::string::npos;
    const bool serpent = name.find("蛇") != std::string::npos || name.find("美杜莎") != std::string::npos;
    if (boss || dragon)
    {
        Vec2 horns[3] = {Vec2(-radius * 0.72f, radius * 0.48f), Vec2(-radius * 0.45f, radius * 1.18f),
                         Vec2(-radius * 0.10f, radius * 0.62f)};
        body->drawPolygon(horns, 3, theme::ToColor4F(Color3B(208, 156, 82), 0.92f), 1.0f,
                          theme::ToColor4F(Color3B(248, 218, 140)));
        Vec2 horn_right[3] = {Vec2(radius * 0.72f, radius * 0.48f),
                              Vec2(radius * 0.45f, radius * 1.18f), Vec2(radius * 0.10f, radius * 0.62f)};
        body->drawPolygon(horn_right, 3, theme::ToColor4F(Color3B(208, 156, 82), 0.92f), 1.0f,
                          theme::ToColor4F(Color3B(248, 218, 140)));
        body->drawSolidCircle(Vec2(-radius * 0.28f, radius * 0.22f), radius * 0.09f, 0, 14,
                              Color4F(1.0f, 0.84f, 0.42f, 0.95f));
        body->drawSolidCircle(Vec2(radius * 0.28f, radius * 0.22f), radius * 0.09f, 0, 14,
                              Color4F(1.0f, 0.84f, 0.42f, 0.95f));
        body->drawSegment(Vec2(-radius * 0.32f, -radius * 0.22f),
                          Vec2(radius * 0.32f, -radius * 0.22f), 3.0f,
                          theme::ToColor4F(Color3B(34, 21, 25), 0.9f));
        return;
    }
    if (serpent)
    {
        body->drawSolidCircle(Vec2(0, radius * 0.35f), radius * 0.58f, 0, 30,
                              theme::ToColor4F(Color3B(68, 118, 88), 0.9f));
        body->drawSegment(Vec2(-radius * 0.72f, radius * 0.34f),
                          Vec2(-radius * 1.03f, radius * 0.82f), 4.0f,
                          theme::ToColor4F(Color3B(180, 196, 120), 0.85f));
        body->drawSegment(Vec2(radius * 0.72f, radius * 0.34f),
                          Vec2(radius * 1.03f, radius * 0.82f), 4.0f,
                          theme::ToColor4F(Color3B(180, 196, 120), 0.85f));
    }
    else if (index % 3 == 0)
    {
        body->drawSolidRect(Vec2(-radius * 0.54f, radius * 0.58f),
                            Vec2(radius * 0.54f, radius * 0.86f),
                            theme::ToColor4F(Color3B(52, 56, 68), 0.9f));
        body->drawSegment(Vec2(-radius * 0.7f, -radius * 0.1f),
                          Vec2(-radius * 1.08f, radius * 0.5f), 4.0f,
                          theme::ToColor4F(Color3B(184, 148, 102), 0.9f));
        body->drawSegment(Vec2(radius * 0.7f, -radius * 0.1f),
                          Vec2(radius * 1.08f, radius * 0.5f), 4.0f,
                          theme::ToColor4F(Color3B(184, 148, 102), 0.9f));
    }
    else
    {
        body->drawSolidCircle(Vec2(-radius * 0.3f, radius * 0.22f), radius * 0.09f, 0, 14,
                              Color4F(0.96f, 0.94f, 0.9f, 0.92f));
        body->drawSolidCircle(Vec2(radius * 0.3f, radius * 0.22f), radius * 0.09f, 0, 14,
                              Color4F(0.96f, 0.94f, 0.9f, 0.92f));
        body->drawSegment(Vec2(-radius * 0.35f, -radius * 0.28f),
                          Vec2(radius * 0.35f, -radius * 0.28f), 2.0f,
                          theme::ToColor4F(Color3B(30, 34, 44), 0.8f));
    }
}

}  // namespace

BattleScene* BattleScene::Create()
{
    auto* scene = new (std::nothrow) BattleScene();
    if (scene != nullptr && scene->init())
    {
        scene->autorelease();
        return scene;
    }
    CC_SAFE_DELETE(scene);
    return nullptr;
}

bool BattleScene::init()
{
    if (!Layer::init())
    {
        return false;
    }
    theme::AddBackground(this);

    auto& session = GameSession::Get();
    // 正式单机流程：B 的 AdventureRun 已由地图进入当前房间，这里只启动/包装
    // 同一场战斗客户端，不另建第二份永久状态或假战斗。
    if (!session.HasActiveBattle())
    {
        session.BeginBattle();
    }
    if (!session.HasActiveBattle() || session.battle_client() == nullptr)
    {
        auto* error = theme::MakeLabel("战斗启动失败，正在返回地图", 30.0f, theme::kHp);
        error->setPosition(kDesignWidth * 0.5f, kDesignHeight * 0.5f);
        addChild(error);
        scheduleOnce([](float) { SceneRouter::GoToMap(); }, 1.5f, "battle_start_failed");
        return true;
    }
    auto view = std::make_unique<AdventureBattleView>(*session.battle_client(),
                                                      session.current_enemy_names());
    facade_ = std::make_unique<BattleFacadeAdapter>(std::move(view));

    BuildTopBar();
    BuildPlayerArea();
    BuildEnemies();
    BuildHand();
    BuildBottomBar();
    BuildPauseOverlay();

    auto* keyboard = EventListenerKeyboard::create();
    keyboard->onKeyPressed = [this](EventKeyboard::KeyCode code, Event*) {
        if (code == EventKeyboard::KeyCode::KEY_SPACE)
        {
            OnEndTurn();
        }
        else if (code == EventKeyboard::KeyCode::KEY_TAB)
        {
            if (log_view_ != nullptr)
            {
                log_view_->Toggle();
            }
        }
        else if (code == EventKeyboard::KeyCode::KEY_ESCAPE)
        {
            TogglePause();
        }
    };
    getEventDispatcher()->addEventListenerWithSceneGraphPriority(keyboard, this);
    return true;
}

void BattleScene::onEnter()
{
    Layer::onEnter();
    if (!facade_)
    {
        return;
    }
    RefreshAll();
    ResolveEvents();
}

void BattleScene::BuildTopBar()
{
    auto* bar = DrawNode::create();
    bar->drawSolidRect(Vec2(0, 660), Vec2(kDesignWidth, kDesignHeight),
                       theme::ToColor4F(Color3B(16, 18, 26), 0.92f));
    bar->drawSegment(Vec2(0, 660), Vec2(kDesignWidth, 660), 1.0f,
                     theme::ToColor4F(Color3B(64, 70, 92)));
    addChild(bar, 20);

    const auto& session = GameSession::Get();
    auto* title = theme::MakeLabel("第 " + std::to_string(session.floor_number()) + " 层 · " +
                                       ToDisplayName(session.current_node_type()),
                                   20.0f);
    title->setAnchorPoint(Vec2(0, 0.5f));
    title->setPosition(36.0f, 690.0f);
    addChild(title, 21);

    turn_label_ = theme::MakeLabel("第 1 回合", 18.0f, theme::kGold);
    turn_label_->setPosition(kDesignWidth * 0.5f, 690.0f);
    addChild(turn_label_, 21);

    auto* log_button = FlatButton::Create("日志", Size(100, 42), [this]() {
        if (log_view_ != nullptr)
        {
            log_view_->Toggle();
        }
    });
    log_button->setPosition(1085.0f, 690.0f);
    addChild(log_button, 21);

    auto* pause_button = FlatButton::Create("暂停", Size(100, 42), [this]() { TogglePause(); });
    pause_button->setPosition(1200.0f, 690.0f);
    addChild(pause_button, 21);

    // 顶部遗物栏：悬停显示遗物说明。
    relic_bar_ = RelicBar::Create();
    relic_bar_->setPosition(770.0f, 690.0f);
    relic_bar_->SetRelics(GameSession::Get().relics());
    addChild(relic_bar_, 21);
}

void BattleScene::BuildPlayerArea()
{
    const auto& session = GameSession::Get();

    player_body_ = Node::create();
    player_body_->setPosition(kPlayerX, kPlayerY);
    addChild(player_body_, 10);

    auto* body = DrawNode::create();
    theme::DrawCharacterPortrait(body, session.character().id, 1.24f);
    body->drawCircle(Vec2::ZERO, 82.0f, 0, 40,
                     false, theme::ToColor4F(theme::kGold, 0.32f));
    player_body_->addChild(body);

    auto* name = theme::MakeLabel(session.character().name, 18.0f);
    name->setPosition(0, 92.0f);
    player_body_->addChild(name);

    player_hp_ = HealthBar::Create(220.0f, true);
    player_hp_->setPosition(kPlayerX - 110.0f, 300.0f);
    addChild(player_hp_, 10);

    player_status_ = StatusRow::Create();
    player_status_->setPosition(kPlayerX - 110.0f, 266.0f);
    addChild(player_status_, 10);

    energy_ = EnergyOrb::Create();
    energy_->setPosition(104.0f, 148.0f);
    addChild(energy_, 12);
}

void BattleScene::BuildEnemies()
{
    const auto& state = facade_->GetState();
    enemy_layer_ = Node::create();
    addChild(enemy_layer_, 10);

    const int count = static_cast<int>(state.enemies.size());
    for (int i = 0; i < count; ++i)
    {
        const EnemyView& enemy = state.enemies[static_cast<size_t>(i)];
        EnemyWidget widget;
        widget.id = enemy.id;
        widget.alive = enemy.alive;
        widget.radius = enemy.is_boss ? 78.0f : 56.0f;

        const float center_x = kDesignWidth * 0.5f + 250.0f +
                               (static_cast<float>(i) - (count - 1) * 0.5f) * kEnemySpacing;
        widget.center = Vec2(center_x, kEnemyCenterY);

        auto* root = Node::create();
        root->setPosition(widget.center);
        enemy_layer_->addChild(root);
        widget.root = root;

        auto* body = DrawNode::create();
        DrawEnemyPortrait(body, enemy.name, enemy.is_boss, static_cast<size_t>(i), widget.radius);
        root->addChild(body);

        auto* name = theme::MakeLabel(enemy.name, 17.0f);
        name->setPosition(0, widget.radius + 26.0f);
        root->addChild(name);

        auto* intent = IntentBadge::Create();
        intent->setPosition(0, widget.radius + 62.0f);
        root->addChild(intent);
        widget.intent = intent;

        const float bar_width = enemy.is_boss ? 210.0f : 160.0f;
        auto* hp = HealthBar::Create(bar_width, true);
        hp->setPosition(-bar_width * 0.5f, -widget.radius - 30.0f);
        root->addChild(hp);
        widget.hp = hp;

        auto* statuses = StatusRow::Create();
        statuses->setPosition(-bar_width * 0.5f, -widget.radius - 56.0f);
        root->addChild(statuses);
        widget.statuses = statuses;

        enemies_.push_back(widget);
    }
}

void BattleScene::BuildHand()
{
    hand_ = HandLayout::Create();
    addChild(hand_, 100);
    hand_->SetPlayHandler(
        [this](int hand_index, int target_id) { OnPlayRequested(hand_index, target_id); });
    hand_->SetTargetHitTest([this](const Vec2& point) { return HitTestEnemy(point); });
}

void BattleScene::BuildBottomBar()
{
    auto* draw_icon = DrawNode::create();
    draw_icon->drawSolidRect(Vec2(30, 26), Vec2(78, 78), theme::ToColor4F(Color3B(46, 52, 68)));
    draw_icon->drawRect(Vec2(30, 26), Vec2(78, 78), theme::ToColor4F(Color3B(90, 98, 122)));
    addChild(draw_icon, 15);

    draw_label_ = theme::MakeLabel("抽牌堆 0", 13.0f, theme::kTextDim);
    draw_label_->setPosition(54.0f, 12.0f);
    addChild(draw_label_, 16);

    auto* discard_icon = DrawNode::create();
    discard_icon->drawSolidRect(Vec2(1202, 26), Vec2(1250, 78),
                                theme::ToColor4F(Color3B(46, 52, 68)));
    discard_icon->drawRect(Vec2(1202, 26), Vec2(1250, 78), theme::ToColor4F(Color3B(90, 98, 122)));
    addChild(discard_icon, 15);

    discard_label_ = theme::MakeLabel("弃牌堆 0", 13.0f, theme::kTextDim);
    discard_label_->setPosition(1226.0f, 12.0f);
    addChild(discard_label_, 16);

    end_turn_button_ = FlatButton::Create("结束回合", Size(166, 62), [this]() { OnEndTurn(); });
    end_turn_button_->SetAccent(true);
    end_turn_button_->setPosition(1150.0f, 128.0f);
    addChild(end_turn_button_, 30);

    auto* hint = theme::MakeLabel("空格结束回合 · Tab 查看日志", 12.0f, theme::kTextDim);
    hint->setPosition(1150.0f, 86.0f);
    addChild(hint, 30);

    potion_bar_ = PotionBar::Create();
    potion_bar_->setPosition(112.0f, 62.0f);
    potion_bar_->SetPotions(GameSession::Get().potions(), GameSession::Get().potion_capacity(), true);
    addChild(potion_bar_, 31);

    log_view_ = BattleLogView::Create();
    log_view_->setPosition(kDesignWidth, 168.0f);
    addChild(log_view_, 950);
}

void BattleScene::BuildPauseOverlay()
{
    pause_overlay_ = Node::create();
    pause_overlay_->setLocalZOrder(8000);
    pause_overlay_->setVisible(false);
    addChild(pause_overlay_);

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.6f));
    pause_overlay_->addChild(veil);

    const Rect panel_rect(kDesignWidth * 0.5f - 220.0f, kDesignHeight * 0.5f - 130.0f, 440.0f,
                          260.0f);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, panel_rect, 12.0f, theme::ToColor4F(Color3B(26, 29, 40)),
                     theme::ToColor4F(theme::kGold, 0.5f));
    pause_overlay_->addChild(panel);

    auto* title = theme::MakeLabel("已暂停", 28.0f);
    title->setPosition(panel_rect.getMidX(), panel_rect.getMaxY() - 52.0f);
    pause_overlay_->addChild(title);

    auto* resume = FlatButton::Create("继续战斗", Size(260, 54), [this]() { TogglePause(); });
    resume->SetAccent(true);
    resume->setPosition(panel_rect.getMidX(), panel_rect.getMidY() - 6.0f);
    pause_overlay_->addChild(resume);

    auto* abandon =
        FlatButton::Create("放弃本局", Size(260, 54), []() { SceneRouter::GoToMainMenu(); });
    abandon->setPosition(panel_rect.getMidX(), panel_rect.origin.y + 52.0f);
    pause_overlay_->addChild(abandon);
}

void BattleScene::RefreshBars()
{
    const auto& state = facade_->GetState();
    player_hp_->SetValue(state.player.hp, state.player.max_hp, true);
    player_hp_->SetBlock(state.player.block);
    player_status_->SetStatuses(state.player.statuses);
    energy_->SetValue(state.player.energy, state.player.max_energy, false);

    for (auto& widget : enemies_)
    {
        for (const auto& enemy : state.enemies)
        {
            if (enemy.id != widget.id)
            {
                continue;
            }
            widget.hp->SetValue(enemy.hp, enemy.max_hp, true);
            widget.hp->SetBlock(enemy.block);
            widget.intent->SetIntent(enemy.intent);
            widget.statuses->SetStatuses(enemy.statuses);
            if (!enemy.alive && widget.alive)
            {
                widget.alive = false;
                widget.root->runAction(
                    Spawn::create(FadeOut::create(0.4f), ScaleTo::create(0.4f, 0.6f), nullptr));
            }
            break;
        }
    }

    draw_label_->setString("抽牌堆 " + std::to_string(state.draw_pile_size));
    discard_label_->setString("弃牌堆 " + std::to_string(state.discard_pile_size));
    if (potion_bar_ != nullptr)
    {
        potion_bar_->SetPotions(GameSession::Get().potions(), GameSession::Get().potion_capacity(),
                                true);
    }
}

void BattleScene::RefreshHand()
{
    const auto& state = facade_->GetState();
    hand_->SetCards(state.hand);
    hand_->SetPlayerTurn(state.phase == TurnPhase::kPlayerTurn);
}

void BattleScene::RefreshAll()
{
    const auto& state = facade_->GetState();
    RefreshBars();
    RefreshHand();
    // 事件播放期间会禁用交互，播放结束后必须按当前状态恢复，
    // 否则打出第一张牌后剩余手牌将一直无法点击。
    hand_->SetInteractionEnabled(state.phase == TurnPhase::kPlayerTurn && !resolving_ &&
                                 !paused_ && !battle_finished_ && !state.pending_choice.active);
    turn_label_->setString("第 " + std::to_string(state.turn_number) + " 回合");
    if (end_turn_button_ != nullptr)
    {
        end_turn_button_->SetEnabled(state.phase == TurnPhase::kPlayerTurn && !resolving_ &&
                                     !state.battle_over && !state.pending_choice.active);
        end_turn_button_->SetText(state.phase == TurnPhase::kPlayerTurn ? "结束回合"
                                                                        : "敌方行动中");
    }
    RefreshChoicePanel();
}

namespace {
// 按钮回调里直接移除父节点会让回调返回后访问已释放对象，推迟到下一帧移除。
void DeferRemoveNode(Node* node)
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
} // namespace

void BattleScene::RefreshChoicePanel()
{
    const auto& state = facade_->GetState();
    const PendingChoiceView& pending = state.pending_choice;

    if (!pending.active)
    {
        if (choice_overlay_ != nullptr)
        {
            DeferRemoveNode(choice_overlay_);
            choice_overlay_ = nullptr;
        }
        choice_request_ = -1;
        choice_selection_.clear();
        return;
    }

    // 同一个请求（例如仅切换选中项）不重建；新请求才重建面板。
    if (choice_overlay_ != nullptr && choice_request_ == pending.request_id)
    {
        return;
    }
    if (choice_overlay_ != nullptr)
    {
        DeferRemoveNode(choice_overlay_);
        choice_overlay_ = nullptr;
    }
    choice_request_ = pending.request_id;
    choice_selection_.clear();

    auto* overlay = Node::create();
    overlay->setLocalZOrder(7000);
    addChild(overlay);
    choice_overlay_ = overlay;

    auto* veil = DrawNode::create();
    veil->drawSolidRect(Vec2(0, 0), Vec2(kDesignWidth, kDesignHeight), Color4F(0, 0, 0, 0.55f));
    overlay->addChild(veil);
    auto* swallow = EventListenerTouchOneByOne::create();
    swallow->setSwallowTouches(true);
    swallow->onTouchBegan = [](Touch*, Event*) { return true; };
    overlay->getEventDispatcher()->addEventListenerWithSceneGraphPriority(swallow, veil);

    const int count = static_cast<int>(pending.option_ids.size());
    const float width = 560.0f;
    const float height = 140.0f + count * 58.0f;
    const Rect panel_rect(kDesignWidth * 0.5f - width * 0.5f,
                          kDesignHeight * 0.5f - height * 0.5f, width, height);
    auto* panel = DrawNode::create();
    theme::DrawPanel(panel, panel_rect, 12.0f, theme::ToColor4F(Color3B(24, 27, 37), 0.98f),
                     theme::ToColor4F(theme::kGold, 0.6f));
    overlay->addChild(panel);

    auto* title = theme::MakeLabel(pending.prompt, 22.0f);
    title->setPosition(panel_rect.getMidX(), panel_rect.getMaxY() - 36.0f);
    overlay->addChild(title);

    float y = panel_rect.getMaxY() - 88.0f;
    for (int i = 0; i < count; ++i)
    {
        const int id = pending.option_ids[i];
        const bool selected =
            std::find(choice_selection_.begin(), choice_selection_.end(), id) !=
            choice_selection_.end();
        auto* button = FlatButton::Create(pending.labels[i], Size(460, 48),
                                          [this, i]() { ToggleChoice(i); });
        button->SetAccent(selected);
        button->setPosition(panel_rect.getMidX(), y);
        overlay->addChild(button);
        y -= 58.0f;
    }

    const int selected_count = static_cast<int>(choice_selection_.size());
    const bool enough = selected_count >= pending.min_count && selected_count <= pending.max_count;
    auto* confirm = FlatButton::Create("确认选择", Size(220, 54), [this]() { ConfirmChoice(); });
    confirm->SetAccent(true);
    confirm->SetEnabled(enough);
    confirm->setPosition(panel_rect.getMidX(), panel_rect.origin.y + 44.0f);
    overlay->addChild(confirm);
}

void BattleScene::ToggleChoice(int index)
{
    const auto& pending = facade_->GetState().pending_choice;
    if (index < 0 || index >= static_cast<int>(pending.option_ids.size()))
    {
        return;
    }
    const int id = pending.option_ids[index];
    auto it = std::find(choice_selection_.begin(), choice_selection_.end(), id);
    if (it != choice_selection_.end())
    {
        choice_selection_.erase(it);
    }
    else if (static_cast<int>(choice_selection_.size()) < pending.max_count)
    {
        choice_selection_.push_back(id);
    }
    choice_request_ = -1; // 强制按新的选中状态重建面板
    RefreshChoicePanel();
}

void BattleScene::ConfirmChoice()
{
    const auto& pending = facade_->GetState().pending_choice;
    if (!pending.active)
    {
        return;
    }
    const int selected_count = static_cast<int>(choice_selection_.size());
    if (selected_count < pending.min_count || selected_count > pending.max_count)
    {
        return;
    }
    const PlayResult result = pending.card_choice
                                  ? facade_->ChooseCards(choice_selection_)
                                  : facade_->ChooseTargets(choice_selection_);
    if (!result.ok())
    {
        Toast::Show(this, result.message);
        return;
    }
    choice_request_ = -1;
    ResolveEvents();
}

void BattleScene::OnPlayRequested(int hand_index, int target_id)
{
    if (resolving_ || paused_ || battle_finished_ || facade_->GetState().pending_choice.active)
    {
        return;
    }
    if (target_id == -2)
    {
        Toast::Show(this, "这张牌需要拖到敌人身上");
        return;
    }
    const PlayResult result = facade_->PlayCard(hand_index, target_id);
    if (!result.ok())
    {
        hand_->RejectCard(hand_index);
        Toast::Show(this, result.message);
        if (result.error == PlayCardError::kNotEnoughEnergy)
        {
            const auto& state = facade_->GetState();
            energy_->SetValue(state.player.energy, state.player.max_energy, true);
        }
        return;
    }
    GameSession::Get().AddCardPlayed();
    hand_->RemoveCardAnimated(hand_index, Vec2(1226.0f, 52.0f));
    ResolveEvents();
}

void BattleScene::OnEndTurn()
{
    if (resolving_ || paused_ || battle_finished_ || facade_->GetState().pending_choice.active)
    {
        return;
    }
    const PlayResult result = facade_->EndTurn();
    if (!result.ok())
    {
        Toast::Show(this, result.message);
        return;
    }
    ResolveEvents();
}

void BattleScene::ResolveEvents()
{
    pending_events_ = facade_->ConsumeEvents();
    pending_index_ = 0;
    if (pending_events_.empty())
    {
        FinishResolution();
        return;
    }
    resolving_ = true;
    hand_->SetInteractionEnabled(false);
    if (end_turn_button_ != nullptr)
    {
        end_turn_button_->SetEnabled(false);
    }
    PlayNextEvent(0.0f);
}

void BattleScene::PlayNextEvent(float /*dt*/)
{
    if (pending_index_ >= pending_events_.size())
    {
        FinishResolution();
        return;
    }
    const BattleEvent event = pending_events_[pending_index_++];
    const float delay = ApplyEvent(event);
    RefreshBars();
    scheduleOnce([this](float delta) { PlayNextEvent(delta); }, std::max(0.03f, delay),
                 "battle_event");
}

void BattleScene::FinishResolution()
{
    unschedule("battle_event");
    resolving_ = false;
    pending_events_.clear();
    pending_index_ = 0;
    RefreshAll();
    CheckBattleEnd();
}

float BattleScene::ApplyEvent(const BattleEvent& event)
{
    float delay = 0.16f;
    switch (event.type)
    {
        case BattleEventType::kDamage: {
            ShowFloating(PositionOf(event.target_id) + Vec2(0, 48),
                         "-" + std::to_string(event.value), theme::kHp);
            ShakeAt(PositionOf(event.target_id));
            if (event.target_id != 0)
            {
                GameSession::Get().AddDamageDealt(event.value);
            }
            delay = 0.32f;
            break;
        }
        case BattleEventType::kBlockGained:
            ShowFloating(PositionOf(event.target_id) + Vec2(0, 44),
                         "+" + std::to_string(event.value) + " 盾", theme::kBlock);
            delay = 0.24f;
            break;
        case BattleEventType::kBlockAbsorbed:
            ShowFloating(PositionOf(event.target_id) + Vec2(0, 44),
                         "抵挡 " + std::to_string(event.value), Color3B(160, 200, 240));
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
            ShowBanner("你的回合", theme::kGold);
            delay = 0.4f;
            break;
        case BattleEventType::kTurnEnd:
            ShowBanner("敌方回合", Color3B(200, 120, 110));
            delay = 0.4f;
            break;
        case BattleEventType::kShuffle:
            Toast::Show(this, "弃牌堆已洗入抽牌堆");
            delay = 0.2f;
            break;
        default:
            delay = 0.05f;
            break;
    }
    if (!event.text.empty())
    {
        AddLog(event);
    }
    return delay;
}

void BattleScene::AddLog(const BattleEvent& event)
{
    if (log_view_ == nullptr)
    {
        return;
    }
    Color3B color = theme::kText;
    switch (event.type)
    {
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

void BattleScene::ShowFloating(const Vec2& position, const std::string& text, const Color3B& color)
{
    auto* label = theme::MakeLabel(text, 24.0f, color);
    label->enableShadow(Color4B(0, 0, 0, 180), Size(2, -2));
    label->setPosition(position);
    label->setLocalZOrder(4000);
    addChild(label);
    label->runAction(Sequence::create(
        Spawn::create(MoveBy::create(0.55f, Vec2(0, 54)), FadeOut::create(0.55f), nullptr),
        RemoveSelf::create(), nullptr));
}

void BattleScene::ShowBanner(const std::string& text, const Color3B& color)
{
    auto* label = theme::MakeLabel(text, 40.0f, color);
    label->enableShadow(Color4B(0, 0, 0, 200), Size(3, -3));
    label->setPosition(kDesignWidth * 0.5f, 470.0f);
    label->setLocalZOrder(3000);
    label->setScale(0.85f);
    label->setOpacity(0);
    addChild(label);
    label->runAction(Sequence::create(
        Spawn::create(FadeIn::create(0.12f), ScaleTo::create(0.12f, 1.0f), nullptr),
        DelayTime::create(0.45f), FadeOut::create(0.25f), RemoveSelf::create(), nullptr));
}

void BattleScene::ShakeAt(const Vec2& position)
{
    Node* target = nullptr;
    Vec2 origin;
    for (auto& widget : enemies_)
    {
        if (widget.center.distance(position) < 1.0f)
        {
            target = widget.root;
            origin = widget.root->getPosition();
            break;
        }
    }
    if (target == nullptr && player_body_ != nullptr &&
        player_body_->getPosition().distance(position) < 1.0f)
    {
        target = player_body_;
        origin = player_body_->getPosition();
    }
    if (target == nullptr)
    {
        return;
    }
    target->runAction(Sequence::create(
        MoveTo::create(0.04f, origin + Vec2(-7, 0)), MoveTo::create(0.04f, origin + Vec2(7, 0)),
        MoveTo::create(0.04f, origin + Vec2(-4, 0)), MoveTo::create(0.05f, origin), nullptr));
}

Vec2 BattleScene::PositionOf(int entity_id) const
{
    if (entity_id == 0)
    {
        return player_body_ != nullptr ? player_body_->getPosition() : Vec2(kPlayerX, kPlayerY);
    }
    for (const auto& widget : enemies_)
    {
        if (widget.id == entity_id)
        {
            return widget.center;
        }
    }
    return Vec2(kDesignWidth * 0.5f, kDesignHeight * 0.5f);
}

int BattleScene::HitTestEnemy(const Vec2& point) const
{
    for (const auto& widget : enemies_)
    {
        if (widget.alive && widget.center.distance(point) <= widget.radius + 24.0f)
        {
            return widget.id;
        }
    }
    return -1;
}

void BattleScene::TogglePause()
{
    if (battle_finished_ || resolving_)
    {
        return;
    }
    paused_ = !paused_;
    pause_overlay_->setVisible(paused_);
    hand_->SetInteractionEnabled(!paused_);
}

void BattleScene::CheckBattleEnd()
{
    if (battle_finished_ || !facade_->IsOver())
    {
        return;
    }
    battle_finished_ = true;
    auto& session = GameSession::Get();
    const auto& state = facade_->GetState();
    const bool victory = state.victory;
    const NodeType room_type = session.current_node_type();

    // 把真实终局交回 AdventureRun：奖励、金币、回血和下一场地图都由 B 记录。
    session.FinishBattle();

    if (victory)
    {
        ShowBanner("胜利", theme::kGold);
        if (session.IsFinalMap() &&
            (room_type == NodeType::kDragon || room_type == NodeType::kBoss))
        {
            scheduleOnce([](float) { SceneRouter::GoToResult(true); }, 1.4f, "battle_end");
        }
        else
        {
            scheduleOnce([](float) { SceneRouter::GoToReward(); }, 1.2f, "battle_end");
        }
    }
    else
    {
        ShowBanner("失败", Color3B(200, 90, 86));
        scheduleOnce([](float) { SceneRouter::GoToResult(false); }, 1.6f, "battle_end");
    }
}

Scene* CreateBattleScene()
{
    auto* scene = Scene::create();
    if (auto* layer = BattleScene::Create())
    {
        scene->addChild(layer);
    }
    return scene;
}

}  // namespace cocosthespire
