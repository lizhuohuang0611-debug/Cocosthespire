/***************************************************************************
  文件名称：TutorialCombatDemo.cpp
  功    能：实现演示教程中的战斗交互。
  调用关系：由游戏场景模块编译，主要使用 TutorialDemos、CardView、EnergyOrb 中的声明。
  说    明：本文件属于游戏场景模块，负责演示教程中的战斗交互。
 ***************************************************************************/
#include "Scenes/TutorialDemos.h"

#include "UI/CardView.h"
#include "UI/EnergyOrb.h"
#include "UI/HealthBar.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire::tutorial {
namespace {

constexpr float kReadTime = 0.65f;
constexpr float kCardScale = 0.70f;
const Vec2 kHand(250.0f, 81.0f);
const Vec2 kDiscard(398.0f, 64.0f);
const Vec2 kPlayer(125.0f, 218.0f);
const Vec2 kDummy(515.0f, 218.0f);
const Vec2 kEndTurn(541.0f, 64.0f);
constexpr int kEnergy = 3;
constexpr int kCardCost = 1;
constexpr int kDummyHp = 18;
constexpr int kPlayerHp = 30;
constexpr int kStrike = 6;
constexpr int kBlock = 5;
constexpr int kIncoming = 8;
constexpr int kHealthLoss = kIncoming - kBlock;

/***************************************************************************
  函数名称：AddLabel
  功    能：计算标签中的添加标签。
  输入参数：parent：容纳控件的父节点；text：待处理的文本；size：本次处理的大小；position：目标位置；
            color：显示颜色，默认为 theme::kText。
  返 回 值：标签指针。
  说    明：处理过程中调用 theme::MakeLabel、label->setPosition、parent->addChild。
 ***************************************************************************/
Label* AddLabel(Node* parent, const char* text, float size,
                const Vec2& position, const Color3B& color = theme::kText) {
  auto* label = theme::MakeLabel(text, size, color);
  label->setPosition(position);
  parent->addChild(label, 2);
  return label;
}

/***************************************************************************
  函数名称：AddDrawing
  功    能：计算抽牌节点中的添加绘制。
  输入参数：parent：容纳控件的父节点；z：数值参数，默认为 0。
  返 回 值：抽牌节点指针。
  说    明：以 drawing 为依据。
 ***************************************************************************/
DrawNode* AddDrawing(Node* parent, int z = 0) {
  auto* drawing = DrawNode::create();
  parent->addChild(drawing, z);
  return drawing;
}

// 清空演示子节点时可能连同行为所属对象一起移除。
/***************************************************************************
  函数名称：AddStage
  功    能：计算节点中的添加章节。
  输入参数：demo：演示配置。
  返 回 值：节点指针。
  说    明：处理过程中调用 Node::create、demo->addChild、AddDrawing。
 ***************************************************************************/
Node* AddStage(Node* demo) {
  auto* stage = Node::create();
  demo->addChild(stage);
  auto* board = AddDrawing(stage);
  board->drawSegment(Vec2(18, 155), Vec2(622, 155), 0.6f, theme::kPanelBorder);
  return stage;
}

/***************************************************************************
  类型名称：Hand
  功    能：组织教程演示中的手牌控件。
  说    明：出牌示例同时更新卡牌、能量与弃牌计数。
 ***************************************************************************/
struct Hand {
  CardView* card;
  EnergyOrb* energy;
  Label* discard_count;

  /***************************************************************************
    函数名称：Play
    功    能：出牌手牌的操作。
    输入参数：无。
    返 回 值：无。
    说    明：处理过程中调用 energy->SetValue、card->PlayToDiscard。
   ***************************************************************************/
  void Play() const {
    energy->SetValue(kEnergy - kCardCost, kEnergy, true);
    card->PlayToDiscard(
        (kDiscard - kHand) / kCardScale,
        [label = discard_count]() { label->setString("弃牌堆 1"); });
  }
};

/***************************************************************************
  函数名称：AddHand
  功    能：计算手牌中的添加手牌。
  输入参数：stage：当前章节；data：卡牌的显示数据。
  返 回 值：手牌。
  说    明：处理过程中调用 Node::create、slot->setPosition、slot->setScale。
 ***************************************************************************/
Hand AddHand(Node* stage, const CardViewData& data) {
  auto* slot = Node::create();
  slot->setPosition(kHand);
  slot->setScale(kCardScale);
  stage->addChild(slot, 3);
  auto* card = CardView::Create(data);
  slot->addChild(card);
  card->SetBasePosition(Vec2::ZERO, 0.0f, false);

  auto* orb_slot = Node::create();
  orb_slot->setPosition(78, 77);
  orb_slot->setScale(0.75f);
  stage->addChild(orb_slot, 2);
  auto* energy = EnergyOrb::Create();
  energy->SetValue(kEnergy, kEnergy, false);
  orb_slot->addChild(energy);
  AddLabel(stage, "能量", 15.0f, Vec2(78, 30), theme::kGold);

  auto* pile = AddDrawing(stage);
  theme::DrawPanel(pile, Rect(kDiscard.x - 43, kDiscard.y - 30, 86, 60), 8.0f,
                   theme::kPanelFillLight, theme::kPanelBorder);
  auto* discard = AddLabel(stage, "弃牌堆 0", 15.0f, kDiscard, theme::kTextDim);
  return {card, energy, discard};
}

/***************************************************************************
  类型名称：Fighter
  功    能：组织教程中参战者的显示控件。
  说    明：将角色图形、生命条和姓名标签一起更新。
 ***************************************************************************/
struct Fighter {
  DrawNode* body;
  HealthBar* health;
  Label* name;
};

/***************************************************************************
  函数名称：AddFighter
  功    能：计算战士中的添加战士。
  输入参数：stage：当前章节；center：中心；dummy：是否标志参数；name：标识对象的名称；hp：当前生命值。
  返 回 值：战士。
  说    明：处理过程中调用 AddDrawing、body->setPosition、body->drawSolidCircle。
 ***************************************************************************/
Fighter AddFighter(Node* stage, const Vec2& center, bool dummy,
                   const char* name, int hp) {
  const Color3B accent = dummy ? theme::kAttackColor : theme::kSkillColor;
  auto* body = AddDrawing(stage, 1);
  body->setPosition(center);
  body->drawSolidCircle(Vec2::ZERO, 28.0f, 0, 32,
                        theme::ToColor4F(accent, 0.25f));
  body->drawCircle(Vec2::ZERO, 28.0f, 0, 32, false, theme::ToColor4F(accent));
  const Color4F ink = theme::ToColor4F(accent);
  if (dummy) {
    body->drawCircle(Vec2::ZERO, 15.0f, 0, 24, false, ink);
    body->drawCircle(Vec2::ZERO, 8.0f, 0, 20, false, ink);
    body->drawSolidCircle(Vec2::ZERO, 3.0f, 0, 12, ink);
  } else {
    const Vec2 shield[] = {{-14, 12}, {14, 12},  {13, -3}, {6, -11},
                           {0, -15},  {-6, -11}, {-13, -3}};
    body->drawPolygon(shield, 7, theme::ToColor4F(accent, 0.4f), 1.4f, ink);
    body->drawSegment(Vec2(0, 8), Vec2(0, -8), 1.0f, ink);
  }

  auto* title = AddLabel(stage, name, 16.0f, center + Vec2(0, 46), accent);
  auto* health = HealthBar::Create(126.0f, true);
  health->setPosition(center + Vec2(-63, -51));
  health->SetValue(hp, hp, false);
  stage->addChild(health, 2);
  return {body, health, title};
}

/***************************************************************************
  函数名称：AddCursor
  功    能：计算抽牌节点中的添加光标。
  输入参数：stage：当前章节。
  返 回 值：抽牌节点指针。
  说    明：处理过程中调用 AddDrawing、cursor->drawPolygon、cursor->setPosition。
 ***************************************************************************/
DrawNode* AddCursor(Node* stage) {
  auto* cursor = AddDrawing(stage, 8);
  const Vec2 pointer[] = {{0, 0}, {2, -22}, {8, -16}, {16, -16}};
  cursor->drawPolygon(pointer, 4, Color4F::WHITE, 1.0f, theme::kPanelFill);
  cursor->setPosition(kHand + Vec2(12, 34));
  cursor->setVisible(false);
  return cursor;
}

/***************************************************************************
  函数名称：OnCurve
  功    能：处理曲线时的回调。
  输入参数：start：开始；control：控件；tip：列表2参数；t：数值参数。
  返 回 值：列表2。
  说    明：处理过程中调用 start.lerp、control.lerp。
 ***************************************************************************/
Vec2 OnCurve(const Vec2& start, const Vec2& control, const Vec2& tip, float t) {
  return start.lerp(control, t).lerp(control.lerp(tip, t), t);
}

/***************************************************************************
  函数名称：DrawArrow
  功    能：抽牌箭头。
  输入参数：drawing：绘制；start：开始；control：控件；tip：列表2参数；color：显示颜色。
  返 回 值：无。
  说    明：处理过程中调用 drawing->clear、OnCurve、drawing->drawSegment。
 ***************************************************************************/
void DrawArrow(DrawNode* drawing, const Vec2& start, const Vec2& control,
               const Vec2& tip, const Color4F& color) {
  drawing->clear();
  Vec2 previous = start;
  for (int i = 1; i <= 16; ++i) {
    const Vec2 next = OnCurve(start, control, tip, i / 16.0f);
    drawing->drawSegment(previous, next, 2.0f, color);
    previous = next;
  }
  const Vec2 direction = (tip - control).getNormalized();
  const Vec2 side(-direction.y, direction.x);
  const Vec2 base = tip - direction * 14.0f;
  drawing->drawTriangle(tip, base + side * 6.0f, base - side * 6.0f, color);
}

/***************************************************************************
  函数名称：FlashHit
  功    能：闪烁命中。
  输入参数：stage：当前章节；center：中心；tint：颜色3B参数。
  返 回 值：无。
  说    明：处理过程中调用 AddDrawing、flash->setPosition、theme::ToColor4F。
 ***************************************************************************/
void FlashHit(Node* stage, const Vec2& center, const Color3B& tint) {
  auto* flash = AddDrawing(stage, 5);
  flash->setPosition(center);
  const Color4F color = theme::ToColor4F(tint);
  flash->drawSolidCircle(Vec2::ZERO, 28.0f, 0, 32,
                         theme::ToColor4F(tint, 0.35f));
  flash->drawSegment(Vec2(-19, -15), Vec2(14, 21), 2.8f, color);
  flash->drawSegment(Vec2(-7, -19), Vec2(22, 8), 1.4f, color);
  flash->runAction(
      Sequence::create(Spawn::create(FadeOut::create(0.30f),
                                     ScaleTo::create(0.30f, 1.35f), nullptr),
                       RemoveSelf::create(), nullptr));
}

/***************************************************************************
  函数名称：Pop
  功    能：取出节点。
  输入参数：stage：当前章节；text：待处理的文本；position：目标位置；color：显示颜色。
  返 回 值：无。
  说    明：处理过程中调用 AddLabel、label->setLocalZOrder、label->runAction。
 ***************************************************************************/
void Pop(Node* stage, const char* text, const Vec2& position,
         const Color3B& color) {
  auto* label = AddLabel(stage, text, 22.0f, position, color);
  label->setLocalZOrder(6);
  label->runAction(Sequence::create(
      MoveBy::create(0.20f, Vec2(0, 10)), DelayTime::create(0.16f),
      FadeOut::create(0.22f), RemoveSelf::create(), nullptr));
}

}  // namespace

/***************************************************************************
  函数名称：PlayAttack
  功    能：出牌攻击。
  输入参数：demo：演示配置；status：状态效果。
  返 回 值：无。
  说    明：处理过程中调用 AddStage、caption->setString、AddHand。
 ***************************************************************************/
void PlayAttack(Node* demo, Label* status) {
  if (!demo || !status) return;
  auto* stage = AddStage(demo);
  const RefPtr<Label> caption(status);
  caption->setString("打击消耗 1 点能量，拖向敌人以瞄准。");

  CardViewData strike;
  strike.name = "打击";
  strike.description = "造成6点伤害。";
  strike.cost = kCardCost;
  strike.faction = CardFaction::kIronclad;
  strike.type = CardType::kAttack;
  strike.target = TargetType::kSingleEnemy;
  strike.base_damage = strike.damage = kStrike;
  const auto hand = AddHand(stage, strike);
  const auto dummy = AddFighter(stage, kDummy, true, "训练木偶", kDummyHp);
  auto* phase =
      AddLabel(stage, "玩家回合", 22.0f, Vec2(136, 225), theme::kGold);
  auto* cursor = AddCursor(stage);
  auto* aim = AddDrawing(stage, 7);

  const Vec2 aim_start = kHand + Vec2(0, kCardHeight * kCardScale * 0.5f);
  const Vec2 cursor_start = aim_start + Vec2(16, 8);
  stage->runAction(Sequence::create(
      DelayTime::create(kReadTime), CallFunc::create([=]() {
        cursor->setVisible(true);
        cursor->runAction(MoveTo::create(0.17f, cursor_start));
      }),
      DelayTime::create(0.19f), CallFunc::create([=]() {
        // 瞄准时在原手牌位置高亮卡牌，只移动光标。
        hand.card->SetTargeting(true);
        phase->setString("瞄准中");
        caption->setString("瞄准时，手牌留在原位；箭头变金后松开。");
      }),
      ActionFloat::create(
          0.67f, 0.0f, 1.0f,
          [=](float t) {
            const Vec2 tip = OnCurve(cursor_start, Vec2(363, 242), kDummy, t);
            const bool valid = tip.distance(kDummy) < 28.0f;
            const Color4F color = valid ? theme::ToColor4F(theme::kGold)
                                        : theme::ToColor4F(theme::kText, 0.58f);
            cursor->setPosition(tip);
            DrawArrow(aim, aim_start,
                      Vec2((aim_start.x + tip.x) * 0.5f, tip.y + 49), tip,
                      color);
            if (valid) aim->drawCircle(kDummy, 33.0f, 0, 32, false, color);
          }),
      DelayTime::create(0.30f), CallFunc::create([=]() {
        cursor->setVisible(false);
        aim->clear();
        hand.card->SetTargeting(false);
        hand.Play();
        dummy.health->SetValue(kDummyHp - kStrike, kDummyHp, true);
        dummy.body->runAction(
            Sequence::create(MoveBy::create(0.06f, Vec2(8, 0)),
                             MoveTo::create(0.14f, kDummy), nullptr));
        FlashHit(stage, kDummy, theme::kAttackColor);
        Pop(stage, "−6", kDummy + Vec2(56, 10), theme::kAttackColor);
        phase->setString("命中 · 6 点伤害");
        caption->setString("打击命中：能量 3 → 2，木偶生命 18 → 12。");
      }),
      nullptr));
}

/***************************************************************************
  函数名称：PlayBlock
  功    能：出牌格挡。
  输入参数：demo：演示配置；status：状态效果。
  返 回 值：无。
  说    明：处理过程中调用 AddStage、caption->setString、AddHand。
 ***************************************************************************/
void PlayBlock(Node* demo, Label* status) {
  if (!demo || !status) return;
  auto* stage = AddStage(demo);
  const RefPtr<Label> caption(status);
  caption->setString("敌人下次攻击 8 点；先点击防御，获得 5 点格挡。");

  CardViewData defend;
  defend.name = "防御";
  defend.description = "获得5点格挡。";
  defend.cost = kCardCost;
  defend.type = CardType::kSkill;
  defend.target = TargetType::kSelf;
  defend.faction = CardFaction::kIronclad;
  defend.base_block = defend.block = kBlock;
  const auto hand = AddHand(stage, defend);
  const auto player = AddFighter(stage, kPlayer, false, "玩家", kPlayerHp);
  const auto enemy = AddFighter(stage, kDummy, true, "木偶 · 攻击 8", kDummyHp);
  auto* cursor = AddCursor(stage);
  auto* arrow = AddDrawing(stage, 4);
  auto* phase =
      AddLabel(stage, "玩家回合", 20.0f, Vec2(320, 263), theme::kGold);
  auto* button = AddDrawing(stage);
  theme::DrawPanel(button, Rect(kEndTurn.x - 66, kEndTurn.y - 23, 132, 46),
                   8.0f, theme::kPanelFillLight,
                   theme::ToColor4F(theme::kGold, 0.65f));
  auto* end_turn = AddLabel(stage, "结束回合", 17.0f, kEndTurn, theme::kGold);

  stage->runAction(Sequence::create(
      DelayTime::create(kReadTime),
      CallFunc::create([=]() { cursor->setVisible(true); }),
      DelayTime::create(0.16f), CallFunc::create([=]() {
        hand.Play();
        player.health->SetBlock(kBlock);
        Pop(stage, "+5 格挡", kPlayer + Vec2(76, 3), theme::kSkillColor);
        caption->setString("花费 1 点能量获得 5 点格挡。现在结束回合。");
      }),
      DelayTime::create(0.49f), CallFunc::create([=]() {
        cursor->runAction(EaseInOut::create(
            MoveTo::create(0.44f, kEndTurn + Vec2(-26, 6)), 2.0f));
      }),
      DelayTime::create(0.55f), CallFunc::create([=]() {
        cursor->setVisible(false);
        phase->setString("敌方回合");
        end_turn->setString("敌方行动中");
        theme::SetLabelColor(end_turn, theme::kTextDim);
        caption->setString("敌人的 8 点攻击将先消耗格挡。");
        enemy.body->runAction(
            Sequence::create(MoveBy::create(0.14f, Vec2(10, 0)),
                             MoveTo::create(0.19f, kDummy), nullptr));
      }),
      DelayTime::create(0.20f),
      ActionFloat::create(0.43f, 0.0f, 1.0f,
                          [=](float t) {
                            const Vec2 origin = kDummy + Vec2(-28, 0);
                            const Vec2 tip = origin.lerp(kPlayer + Vec2(28, 0),
                                                         0.06f + 0.94f * t);
                            DrawArrow(arrow, origin,
                                      (origin + tip) * 0.5f + Vec2(0, 43), tip,
                                      theme::ToColor4F(theme::kAttackColor));
                          }),
      CallFunc::create([=]() {
        arrow->clear();
        enemy.name->setString("训练木偶");
        player.health->SetBlock(0);
        player.health->SetValue(kPlayerHp - kHealthLoss, kPlayerHp, true);
        FlashHit(stage, kPlayer, theme::kSkillColor);
        Pop(stage, "−3", kPlayer + Vec2(-55, 8), theme::kAttackColor);
        phase->setString("格挡 5 · 失去 3 生命");
        end_turn->setString("敌方已行动");
        caption->setString("攻击 8 − 格挡 5 = 失去 3 点生命。剩余格挡：0。");
      }),
      nullptr));
}

}  // namespace cocosthespire::tutorial
