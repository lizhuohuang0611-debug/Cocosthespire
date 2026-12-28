/***************************************************************************
  文件名称：BattleMapPreview.cpp
  功    能：实现构造战斗内地图预览。
  调用关系：BattleScene、MapScene、RewardScene 引用本文件的实现，
            主要使用 ArtCatalog、WireTypes、Theme 中的声明。
  说    明：对应 BattleMapPreview.h 的接口，文件内辅助逻辑服务于构造战斗内地图预览。
 ***************************************************************************/
#include "UI/ArtCatalog.h"
#include "UI/BattleMapPreview.h"

#include <algorithm>
#include <string>

#include "Protocol/WireTypes.h"
#include "UI/Theme.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

using cts::protocol::BattleMapNode;
using cts::protocol::RoomType;

constexpr int kColumnCount = 5;
constexpr int kMaxFloors = 11;
constexpr float kNodeRadius = 12.5f;
constexpr float kGraphCenterX = -105.0f;
constexpr float kGraphCenterY = -7.0f;
constexpr float kColumnGap = 111.0f;
constexpr float kGraphHeight = 330.0f;
constexpr float kMaxFloorGap = 112.0f;

/***************************************************************************
  类型名称：RoomStyle
  功    能：保存房间样式相关的类型、图标、颜色。
  说    明：包含 type、icon、color 字段。
 ***************************************************************************/
struct RoomStyle {
  RoomType type;
  int icon;
  const char* label;
  Color3B color;
};

// 沿用冒险地图的图标和填充色。
const RoomStyle kRoomStyles[] = {
    {RoomType::Monster, 0, "普通战斗", {126, 82, 82}},
    {RoomType::Elite, 1, "精英战斗", {150, 104, 58}},
    {RoomType::Campfire, 2, "篝火", {74, 118, 88}},
    {RoomType::Chest, 3, "宝箱", {138, 116, 52}},
    {RoomType::Boss, 4, "首领", {126, 54, 70}},
    {RoomType::Shop, 5, "商店", {64, 112, 138}},
    {RoomType::Event, 6, "事件", {104, 78, 140}},
    {RoomType::Dragon, 7, "巨龙", {150, 52, 64}},
};

/***************************************************************************
  函数名称：StyleFor
  功    能：取得样式对应。
  输入参数：type：要处理的类别。
  返 回 值：房间样式的引用。
  说    明：用于界面控件中的构造战斗内地图预览。
 ***************************************************************************/
const RoomStyle& StyleFor(RoomType type) {
  for (const auto& style : kRoomStyles) {
    if (style.type == type) {
      return style;
    }
  }
  static const RoomStyle kUnknown{
      RoomType::Monster, 0, "未知房间", {90, 96, 112}};
  return kUnknown;
}

/***************************************************************************
  函数名称：AddLabel
  功    能：添加标签。
  输入参数：root：本轮执行的根行为；text：待处理的文本；size：本次处理的大小；position：目标位置；
            color：显示颜色，默认为 theme::kText；anchor_x：anchorX值，
            默认为 0.5f。
  返 回 值：无。
  说    明：处理过程中调用 theme::MakeLabel、label->setAnchorPoint、Vec2。
 ***************************************************************************/
void AddLabel(Node* root, const std::string& text, float size,
              const Vec2& position, const Color3B& color = theme::kText,
              float anchor_x = 0.5f) {
  auto* label = theme::MakeLabel(text, size, color);
  label->setAnchorPoint(Vec2(anchor_x, 0.5f));
  label->setPosition(position);
  root->addChild(label, 3);
}

/***************************************************************************
  函数名称：HasMapPosition
  功    能：检查是否存在地图位置。
  输入参数：node：当前章节的房间编号。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：用于界面控件中的构造战斗内地图预览。
 ***************************************************************************/
bool HasMapPosition(const BattleMapNode& node) {
  return node.column >= 1 && node.column <= kColumnCount && node.floor >= 1 &&
         node.floor <= kMaxFloors;
}

/***************************************************************************
  函数名称：DrawRoom
  功    能：抽牌房间。
  输入参数：ink：墨水；position：目标位置；radius：半径；fill：填充颜色；visited：是否已访问；
            current：是否当前记录。
  返 回 值：无。
  说    明：处理过程中调用 theme::ToColor4F、Color3B、ink->drawSolidCircle。
 ***************************************************************************/
void DrawRoom(DrawNode* ink, const Vec2& position, float radius,
              const Color3B& fill, bool visited, bool current) {
  const auto gold = theme::ToColor4F(theme::kGold);
  const auto outline = theme::ToColor4F(Color3B(210, 216, 230), 0.55f);
  ink->drawSolidCircle(position, radius, 0.0f, 32, theme::ToColor4F(fill));
  ink->drawCircle(position, radius, 0.0f, 32, false,
                  visited || current ? gold : outline);
  if (current) {
    ink->drawCircle(position, radius + 4.0f, 0.0f, 32, false, gold);
  }
}

/***************************************************************************
  函数名称：DrawLegend
  功    能：抽牌图例。
  输入参数：root：本轮执行的根行为；panel：容纳控件的面板；ink：墨水。
  返 回 值：无。
  说    明：处理过程中调用 panel->drawSegment、Vec2、AddLabel。
 ***************************************************************************/
void DrawLegend(Node* root, DrawNode* panel, DrawNode* ink) {
  panel->drawSegment(Vec2(213.0f, -205.0f), Vec2(213.0f, 174.0f), 0.75f,
                     theme::kPanelBorder);
  AddLabel(root, "房间图例", 17.0f, Vec2(243.0f, 155.0f), theme::kText, 0.0f);

  float y = 122.0f;
  for (const auto& style : kRoomStyles) {
    const Vec2 icon(253.0f, y);
    DrawRoom(ink, icon, 9.5f, style.color, false, false);
    if (auto* image = art::Icon(root, style.icon, 22, 3))
      image->setPosition(icon);
    AddLabel(root, style.label, 14.0f, Vec2(273.0f, y), theme::kText, 0.0f);
    y -= 27.0f;
  }

  panel->drawSegment(Vec2(243.0f, -94.0f), Vec2(389.0f, -94.0f), 0.75f,
                     theme::kPanelBorder);
  DrawRoom(ink, Vec2(253.0f, -122.0f), 8.0f, Color3B(64, 70, 92), false, true);
  AddLabel(root, "当前位置", 14.0f, Vec2(273.0f, -122.0f), theme::kGold, 0.0f);
  ink->drawSegment(Vec2(244.0f, -153.0f), Vec2(262.0f, -153.0f), 1.65f,
                   theme::ToColor4F(theme::kGold));
  AddLabel(root, "已走路线", 14.0f, Vec2(273.0f, -153.0f), theme::kText, 0.0f);
}

}  // namespace

/***************************************************************************
  函数名称：CreateBattleMapPreview
  功    能：创建战斗地图预览。
  输入参数：map：当前章节地图。
  返 回 值：创建的战斗地图预览节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
Node* CreateBattleMapPreview(const cts::protocol::BattleMapView& map) {
  auto* root = Node::create();
  auto* panel = DrawNode::create();
  root->addChild(panel);
  theme::DrawPanel(panel, Rect(-420.0f, -231.0f, 840.0f, 462.0f), 12.0f,
                   theme::kPanelFill, theme::ToColor4F(theme::kGold, 0.65f));
  panel->drawSegment(Vec2(-399.0f, 185.0f), Vec2(399.0f, 185.0f), 0.75f,
                     theme::kPanelBorder);
  AddLabel(root, "路线地图", 20.0f, Vec2(-396.0f, 207.0f), theme::kText, 0.0f);

  int floor_count = 0;
  for (const auto& node : map.nodes) {
    if (HasMapPosition(node)) {
      floor_count = std::max(floor_count, static_cast<int>(node.floor));
    }
  }

  if (floor_count > 0) {
    std::string caption = map.stage == 4
                              ? "最终地图"
                              : "第 " + std::to_string(map.stage) + " 阶段";
    if (map.current < map.nodes.size() &&
        HasMapPosition(map.nodes[map.current])) {
      caption += " · 第 " + std::to_string(map.nodes[map.current].floor) +
                 " 层 / 共 " + std::to_string(floor_count) + " 层";
    }
    AddLabel(root, caption, 15.0f, Vec2(kGraphCenterX, 207.0f),
             theme::kTextDim);
  }
  AddLabel(root, "仅查看", 14.0f, Vec2(396.0f, 207.0f), theme::kTextDim, 1.0f);

  auto* ink = DrawNode::create();
  root->addChild(ink, 2);
  DrawLegend(root, panel, ink);
  if (floor_count == 0) {
    AddLabel(root, "暂无地图数据", 18.0f, Vec2(kGraphCenterX, kGraphCenterY),
             theme::kTextDim);
    return root;
  }

  const float floor_gap =
      floor_count > 1 ? std::min(kMaxFloorGap, kGraphHeight / (floor_count - 1))
                      : 0.0f;
  const auto floor_y = [=](int floor) {
    return kGraphCenterY + (floor - (1.0f + floor_count) * 0.5f) * floor_gap;
  };
  const auto position = [&](const BattleMapNode& node) {
    // 章节地图列号从 1 开始，第 3 列位于五列网格中央。
    return Vec2(kGraphCenterX + (node.column - 3) * kColumnGap,
                floor_y(node.floor));
  };
  for (int floor = 1; floor <= floor_count; ++floor) {
    AddLabel(root, std::to_string(floor), 12.0f, Vec2(-383.0f, floor_y(floor)),
             theme::kTextDim);
  }

  auto* edges = DrawNode::create();
  auto* route = DrawNode::create();
  root->addChild(edges);
  root->addChild(route, 1);
  const auto edge_color = theme::ToColor4F(Color3B(82, 91, 114));
  const auto route_color = theme::ToColor4F(theme::kGold);
  for (std::size_t i = 0; i < map.nodes.size(); ++i) {
    const auto& node = map.nodes[i];
    if (!HasMapPosition(node)) {
      continue;
    }
    const Vec2 start = position(node);
    for (auto next : node.next) {
      if (next >= map.nodes.size() || !HasMapPosition(map.nodes[next])) {
        continue;
      }
      const auto& target = map.nodes[next];
      // 只高亮实际经过的边，避免点亮已访问房间的全部分支。
      const bool walked =
          node.visited && (target.visited || next == map.current);
      auto* lines = walked ? route : edges;
      lines->drawSegment(start, position(target), walked ? 1.65f : 0.85f,
                         walked ? route_color : edge_color);
    }
    const auto& style = StyleFor(node.type);
    DrawRoom(ink, start, kNodeRadius, style.color, node.visited,
             i == map.current);
    if (auto* image = art::Icon(root, style.icon, 29, 3))
      image->setPosition(start);
  }
  return root;
}

}  // namespace cocosthespire
