/***************************************************************************
  文件名称：Art.h
  功    能：声明用于加载插画资源并构建界面装饰节点的接口和数据类型。
  调用关系：CharacterSelectScene、MainMenuScene、OnlineScene 引用本文件的声明，
            主要使用 GameTypes、ArtRegions 中的声明。
  说    明：使用 GameTypes、ArtRegions 定义的类型表达界面控件数据。
 ***************************************************************************/
#pragma once

#include <algorithm>
#include <string>
#include "cocos2d.h"
#include "Common/GameTypes.h"
#include "UI/ArtRegions.h"

namespace cocosthespire::art {

/***************************************************************************
  函数名称：Tile
  功    能：从图集中截取指定网格并创建精灵。
  输入参数：parent：容纳控件的父节点；sheet：图集；index：目标索引；columns：图集的列数；
            rows：图集的行数；width：宽度；height：高度；depth：节点的绘制层级，默认为 0。
  返 回 值：精灵指针，图集加载失败时返回 nullptr。
  说    明：按行列计算裁剪区域，为卡面接缝留出内边距。
 ***************************************************************************/
inline cocos2d::Sprite* Tile(cocos2d::Node* parent, const std::string& sheet,
                             int index, int columns, int rows, float width,
                             float height, int depth = 0) {
  auto* sprite = cocos2d::Sprite::create("Art/" + sheet + ".png");
  if (!sprite) return nullptr;
  const auto size = sprite->getContentSize();
  const float cellWidth = size.width / columns;
  const float cellHeight = size.height / rows;
  // 绘制的卡牌接缝相对均匀网格最多偏移 6 个原图像素。
  const float inset = columns == 1                        ? 0.0f
                      : sheet.compare(0, 5, "cards") == 0 ? 8.0f
                                                          : 4.0f;
  const cocos2d::Rect cell(cellWidth * (index % columns) + inset,
                           cellHeight * (index / columns) + inset,
                           cellWidth - inset * 2, cellHeight - inset * 2);
  const auto rect = size.width == 1254 && size.height == 1254
                        ? Region(sheet, index, cell)
                        : cell;
  sprite->setTextureRect(rect);
  if (columns == rows && columns > 1 && width == height)
    sprite->setScale(width / std::max(rect.size.width, rect.size.height));
  else
    sprite->setScale(width / rect.size.width, height / rect.size.height);
  parent->addChild(sprite, depth);
  return sprite;
}

/***************************************************************************
  函数名称：Portrait
  功    能：从角色图集获取头像。
  输入参数：parent：容纳控件的父节点；id：待定位的角色编号；width：宽度；height：高度。
  返 回 值：头像精灵指针，加载失败时返回 nullptr。
  说    明：浪人使用单独素材，其他角色按枚举值选择图块。
 ***************************************************************************/
inline cocos2d::Sprite* Portrait(cocos2d::Node* parent, CharacterId id,
                                 float width, float height) {
  auto* image =
      id == CharacterId::kRonin
          ? Tile(parent, "ronin", 0, 1, 1, width, height, -1)
          : Tile(parent, "cast", static_cast<int>(id), 3, 1, width, height, -1);
  if (image) {
    auto rect = image->getTextureRect();
    rect.size.height =
        std::min(rect.size.height, rect.size.width * height / width);
    image->setTextureRect(rect);
    image->setScale(width / rect.size.width, height / rect.size.height);
  }
  return image;
}

/***************************************************************************
  函数名称：Icon
  功    能：创建图标精灵。
  输入参数：parent：容纳控件的父节点；index：目标索引；size：本次处理的大小；depth：节点的绘制层级，
            默认为 0。
  返 回 值：图标节点指针，加载失败时返回 nullptr。
  说    明：根据索引选择图集区域。
 ***************************************************************************/
inline cocos2d::Sprite* Icon(cocos2d::Node* parent, int index, float size,
                             int depth = 0) {
  return Tile(parent, "icons", index, 4, 4, size, size, depth);
}

/***************************************************************************
  函数名称：Badge
  功    能：创建徽章精灵。
  输入参数：parent：容纳控件的父节点；slot：目标槽位的索引；size：本次处理的大小。
  返 回 值：徽章节点指针，加载失败时返回 nullptr。
  说    明：按槽位和尺寸定位图集素材。
 ***************************************************************************/
inline cocos2d::Sprite* Badge(cocos2d::Node* parent, int slot, float size) {
  return Tile(parent, "status" + std::to_string(slot / 25), slot % 25, 5, 5,
              size, size, 1);
}

/***************************************************************************
  函数名称：Room
  功    能：房间。
  输入参数：parent：容纳控件的父节点；type：房间类型；size：本次处理的大小；cleared：是否标志参数。
  返 回 值：无。
  说    明：处理过程中调用 Icon、image->setOpacity、Tile。
 ***************************************************************************/
inline void Room(cocos2d::Node* parent, NodeType type, float size,
                 bool cleared) {
  using namespace cocos2d;
  if (type != NodeType::kRest || cleared) {
    if (auto* image = Icon(parent, static_cast<int>(type), size, 2))
      image->setOpacity(cleared ? 105 : 255);
    return;
  }
  auto* fire = Tile(parent, "embers", 0, 4, 2, size, size, 2);
  if (!fire) return;
  auto* texture = fire->getTexture();
  const auto dimensions = texture->getContentSize();
  const float width = dimensions.width / 4;
  const float height = dimensions.height / 2;
  Vector<SpriteFrame*> frames;
  for (int index = 0; index < 8; ++index) {
    const Rect rect(width * (index % 4) + 4, height * (index / 4) + 4,
                    width - 8, height - 8);
    frames.pushBack(SpriteFrame::createWithTexture(texture, rect));
  }
  fire->runAction(RepeatForever::create(
      Animate::create(Animation::createWithSpriteFrames(frames, 0.105f))));
}

/***************************************************************************
  函数名称：Plaque
  功    能：创建铭牌装饰。
  输入参数：parent：容纳控件的父节点；width：宽度；height：高度。
  返 回 值：铭牌精灵指针，加载失败时返回 nullptr。
  说    明：根据指定宽高设置显示尺寸。
 ***************************************************************************/
inline cocos2d::Sprite* Plaque(cocos2d::Node* parent, float width,
                               float height) {
  return Tile(parent, "plaque", 0, 1, 1, width, height * 1.08f);
}

/***************************************************************************
  函数名称：Background
  功    能：后台。
  输入参数：parent：容纳控件的父节点；sheet：图集；brightness：数值参数。
  返 回 值：无。
  说    明：处理过程中调用 Tile、image->setPosition、image->setColor。
 ***************************************************************************/
inline void Background(cocos2d::Node* parent, const std::string& sheet,
                       int brightness) {
  if (auto* image = Tile(parent, sheet, 0, 1, 1, 1280, 720, -100)) {
    image->setPosition(640, 360);
    image->setColor(cocos2d::Color3B(brightness, brightness, brightness));
  }
}

}  // namespace cocosthespire::art
