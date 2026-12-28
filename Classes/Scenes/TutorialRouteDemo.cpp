/***************************************************************************
  文件名称：TutorialRouteDemo.cpp
  功    能：实现演示教程中的地图路线和房间选择。
  调用关系：由游戏场景模块编译，主要使用 TutorialDemos、CardView、Theme 中的声明。
  说    明：本文件属于游戏场景模块，负责演示教程中的地图路线和房间选择。
 ***************************************************************************/
#include "Scenes/TutorialDemos.h"

#include "UI/CardView.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire::tutorial {
namespace {

constexpr float kIntroPause = 0.65f;

/***************************************************************************
  函数名称：AddLabel
  功    能：计算标签中的添加标签。
  输入参数：parent：容纳控件的父节点；text：待处理的文本；size：本次处理的大小；at：目标位置；
            color：显示颜色。
  返 回 值：标签指针。
  说    明：处理过程中调用 theme::MakeLabel、label->setPosition、parent->addChild。
 ***************************************************************************/
Label* AddLabel(Node* parent, const char* text, float size, const Vec2& at,
                const Color3B& color) {
  auto* label = theme::MakeLabel(text, size, color);
  label->setPosition(at);
  parent->addChild(label, 1);
  return label;
}

/***************************************************************************
  函数名称：AddRoom
  功    能：计算标签中的添加房间。
  输入参数：parent：容纳控件的父节点；at：目标位置；glyph：文本参数；name：标识对象的名称；
            color：显示颜色；dimmed：是否变暗，默认为 false。
  返 回 值：标签指针。
  说    明：处理过程中调用 DrawNode::create、room->setPosition、room->drawSolidCircle。
 ***************************************************************************/
Label* AddRoom(Node* parent, const Vec2& at, const char* glyph,
               const char* name, const Color3B& color, bool dimmed = false) {
  auto* room = DrawNode::create();
  room->setPosition(at);
  room->drawSolidCircle(Vec2::ZERO, 25.0f, 0, 36,
                        theme::ToColor4F(color, 0.68f));
  room->drawSolidCircle(Vec2::ZERO, 22.0f, 0, 36, theme::kPanelFill);
  parent->addChild(room, 1);
  AddLabel(room, glyph, 20.0f, Vec2::ZERO, color);
  return AddLabel(room, name, 16.0f, Vec2(0, -43),
                  dimmed ? theme::kTextDim : theme::kText);
}

/***************************************************************************
  函数名称：AddPawn
  功    能：计算抽牌节点中的添加棋子。
  输入参数：parent：容纳控件的父节点；at：目标位置。
  返 回 值：抽牌节点指针。
  说    明：处理过程中调用 DrawNode::create、theme::ToColor4F、pawn->drawSolidCircle。
 ***************************************************************************/
DrawNode* AddPawn(Node* parent, const Vec2& at) {
  auto* pawn = DrawNode::create();
  const auto gold = theme::ToColor4F(theme::kGold);
  pawn->drawSolidCircle(Vec2::ZERO, 17.0f, 0, 32, gold);
  pawn->drawSolidCircle(Vec2::ZERO, 15.0f, 0, 32, theme::kPanelFill);
  pawn->drawSolidCircle(Vec2(0, 5), 4.2f, 0, 16, gold);
  pawn->drawTriangle(Vec2(0, 4), Vec2(-6, -6), Vec2(6, -6), gold);
  pawn->drawSegment(Vec2(-6, -8), Vec2(6, -8), 1.1f, gold);
  pawn->setPosition(at);
  parent->addChild(pawn, 4);
  return pawn;
}

/***************************************************************************
  函数名称：AddRewardCard
  功    能：添加奖励牌。
  输入参数：parent：容纳控件的父节点；data：卡牌的显示数据。
  返 回 值：供界面读取的卡牌视图指针。
  说    明：处理过程中调用 CardView::Create、parent->addChild、DrawNode::create。
 ***************************************************************************/
CardView* AddRewardCard(Node* parent, const CardViewData& data) {
  auto* card = CardView::Create(data);
  parent->addChild(card);

  // 保留卡牌原有的标题和说明，在卡面下半部补一个简洁的类型图案。
  auto* art = DrawNode::create();
  art->setPosition(0, -47);
  card->addChild(art, 2);
  auto accent = theme::ToColor4F(theme::kSkillColor);
  if (data.type == CardType::kAttack) {
    accent = theme::ToColor4F(theme::kGold);
  }
  art->drawSolidCircle(Vec2::ZERO, 24.0f, 0, 28, theme::kPanelFill);
  art->drawCircle(Vec2::ZERO, 24.0f, 0, 28, false, accent);
  if (data.type == CardType::kAttack) {
    art->drawSegment(Vec2(-10, -12), Vec2(7, 7), 2.7f, accent);
    const Vec2 head[] = {Vec2(-3, 9), Vec2(7, -1), Vec2(15, 7), Vec2(5, 17)};
    art->drawSolidPoly(head, 4, accent);
  } else {
    const Vec2 shield[] = {Vec2(-11, 10), Vec2(-9, -4), Vec2(0, -13),
                           Vec2(9, -4), Vec2(11, 10)};
    art->drawSolidPoly(shield, 5, accent);
    art->drawSegment(Vec2(0, -5), Vec2(0, 5), 1.5f, theme::kPanelFill);
  }
  return card;
}

/***************************************************************************
  函数名称：AddDeck
  功    能：计算抽牌节点中的添加牌组。
  输入参数：parent：容纳控件的父节点；at：目标位置。
  返 回 值：抽牌节点指针。
  说    明：处理过程中调用 DrawNode::create、stack->setPosition、parent->addChild。
 ***************************************************************************/
DrawNode* AddDeck(Node* parent, const Vec2& at) {
  auto* stack = DrawNode::create();
  stack->setPosition(at);
  parent->addChild(stack);

  for (int i = 2; i >= 0; --i) {
    const float offset = 6.0f * i;
    theme::DrawPanel(stack, Rect(-39 + offset, -54 + offset, 78, 108), 8.0f,
                     theme::kPanelFillLight, theme::kPanelBorder);
  }
  const Vec2 mark[] = {Vec2(0, 16), Vec2(-12, 0), Vec2(0, -16), Vec2(12, 0)};
  stack->drawSolidPoly(mark, 4, theme::ToColor4F(theme::kTextDim));
  return stack;
}

}  // namespace

/***************************************************************************
  函数名称：PlayMap
  功    能：出牌地图。
  输入参数：demo：演示配置；status：状态效果。
  返 回 值：无。
  说    明：处理过程中调用 status->setString、DrawNode::create、demo->addChild。
 ***************************************************************************/
void PlayMap(Node* demo, Label* status) {
  const Vec2 start(100, 145);
  const Vec2 battle(332, 207);
  const Vec2 rest(332, 86);
  const Vec2 elite(544, 207);
  status->setString("从当前位置出发，沿连线选择下一间房。");

  auto* paths = DrawNode::create();
  demo->addChild(paths);
  paths->drawSegment(start, battle, 2.0f,
                     theme::ToColor4F(theme::kTextDim, 0.65f));
  paths->drawSegment(start, rest, 2.0f,
                     theme::ToColor4F(theme::kTextDim, 0.65f));
  paths->drawSegment(battle, elite, 2.0f, theme::kPanelBorder);

  auto* highlight = DrawNode::create();
  const auto gold = theme::ToColor4F(theme::kGold);
  highlight->drawSegment(start, battle, 3.0f, gold);
  const auto direction = (battle - start).getNormalized();
  const Vec2 tip = start + (battle - start) * 0.72f;
  const Vec2 arrow_base = tip - direction * 18.0f;
  const Vec2 wing(-direction.y * 8.0f, direction.x * 8.0f);
  highlight->drawTriangle(tip, arrow_base + wing, arrow_base - wing, gold);
  highlight->setVisible(false);
  demo->addChild(highlight);

  auto* start_name = AddRoom(demo, start, "始", "当前位置", theme::kGold);
  auto* battle_name = AddRoom(demo, battle, "战", "战斗", theme::kAttackColor);
  AddRoom(demo, rest, "火", "休息", theme::kPoison);
  AddRoom(demo, elite, "精", "精英", theme::kDisabled, true);

  auto* destination = DrawNode::create();
  destination->drawSolidCircle(Vec2::ZERO, 30.0f, 0, 36, gold);
  destination->drawSolidCircle(Vec2::ZERO, 26.5f, 0, 36, theme::kPanelFill);
  destination->setPosition(battle);
  destination->setVisible(false);
  demo->addChild(destination);
  auto* pawn = AddPawn(demo, start);

  // 动作挂在棋子上；清理演示子树时也会取消状态文字的回调。
  const RefPtr<Label> caption(status);
  pawn->runAction(Sequence::create(
      DelayTime::create(kIntroPause),
      CallFunc::create([highlight, destination, caption]() {
        highlight->setVisible(true);
        destination->setVisible(true);
        caption->setString("战斗房和当前位置相连，可以前往。");
      }),
      DelayTime::create(0.28f),
      EaseSineInOut::create(MoveTo::create(1.02f, battle)),
      CallFunc::create([start_name, battle_name, caption]() {
        start_name->setString("起点");
        theme::SetLabelColor(start_name, theme::kTextDim);
        theme::SetLabelColor(battle_name, theme::kGold);
        caption->setString("已进入战斗房；只能沿连线前往下一间房。");
      }),
      ScaleTo::create(0.14f, 1.18f), ScaleTo::create(0.15f, 1.0f), nullptr));
}

/***************************************************************************
  函数名称：PlayReward
  功    能：出牌奖励。
  输入参数：demo：演示配置；status：状态效果。
  返 回 值：无。
  说    明：处理过程中调用 status->setString、AddRewardCard、other->setPosition。
 ***************************************************************************/
void PlayReward(Node* demo, Label* status) {
  const Vec2 offer_at(320, 145);
  const Vec2 raised(320, 159);
  const Vec2 deck_at(524, 152);
  status->setString("战斗结束后，可以选一张奖励牌，也可以跳过。");

  // 用固定卡面演示选牌，不生成奖励或读写真实牌组。
  CardViewData skill;
  skill.name = "耸肩无视";
  skill.description = "获得 8 点格挡。抽 1 张牌。";
  skill.cost = 1;
  skill.type = CardType::kSkill;
  skill.rarity = CardRarity::kCommon;
  skill.faction = CardFaction::kIronclad;
  auto* other = AddRewardCard(demo, skill);
  other->setPosition(142, offer_at.y);

  auto* stack = AddDeck(demo, deck_at);
  auto* rim = DrawNode::create();
  theme::StrokeRoundRect(rim, Rect(-39, -54, 78, 108), 8.0f,
                         theme::ToColor4F(theme::kGold), 2.0f);
  rim->setVisible(false);
  stack->addChild(rim);
  auto* count =
      AddLabel(demo, "牌组 · 10 张", 18.0f, Vec2(deck_at.x, 65), theme::kText);

  // 在外层容器上移动，卡面自己的描边反馈不会打断动作。
  auto* flying = Node::create();
  flying->setPosition(offer_at);
  demo->addChild(flying, 3);
  CardViewData attack;
  attack.name = "重锤";
  attack.description = "造成 32 点伤害。";
  attack.cost = 3;
  attack.type = CardType::kAttack;
  attack.rarity = CardRarity::kUncommon;
  attack.faction = CardFaction::kIronclad;
  auto* selected = AddRewardCard(flying, attack);

  ccBezierConfig into_deck{};
  into_deck.endPosition = deck_at;
  into_deck.controlPoint_1 = Vec2(382, 237);
  into_deck.controlPoint_2 = Vec2(474, 201);
  const RefPtr<Label> caption(status);
  flying->runAction(Sequence::create(
      DelayTime::create(kIntroPause),
      CallFunc::create([other, selected, caption]() {
        other->SetDimmed(true);
        selected->SetTargeting(true);
        caption->setString("选中「重锤」，将它加入牌组。");
      }),
      EaseSineOut::create(Spawn::create(MoveTo::create(0.22f, raised),
                                        ScaleTo::create(0.22f, 1.05f),
                                        nullptr)),
      DelayTime::create(0.48f),
      EaseSineInOut::create(Spawn::create(BezierTo::create(0.82f, into_deck),
                                          ScaleTo::create(0.82f, 0.40f),
                                          nullptr)),
      CallFunc::create([flying, rim, count, caption]() {
        flying->setVisible(false);
        rim->setVisible(true);
        count->setString("牌组 · 11 张");
        theme::SetLabelColor(count, theme::kGold);
        count->runAction(Sequence::create(ScaleTo::create(0.14f, 1.15f),
                                          ScaleTo::create(0.16f, 1.0f),
                                          nullptr));
        caption->setString("「重锤」已加入牌组，卡牌数量增加 1 张。");
      }),
      nullptr));
}

}  // namespace cocosthespire::tutorial
