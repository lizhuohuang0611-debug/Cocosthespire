#pragma once

#include <algorithm>
#include <string>
#include "cocos2d.h"
#include "Common/GameTypes.h"
#include "UI/ArtRegions.h"

namespace cocosthespire::art {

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

inline cocos2d::Sprite* Icon(cocos2d::Node* parent, int index, float size,
                             int depth = 0) {
  return Tile(parent, "icons", index, 4, 4, size, size, depth);
}

inline cocos2d::Sprite* Badge(cocos2d::Node* parent, int slot, float size) {
  return Tile(parent, "status" + std::to_string(slot / 25), slot % 25, 5, 5,
              size, size, 1);
}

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

inline cocos2d::Sprite* Plaque(cocos2d::Node* parent, float width,
                               float height) {
  return Tile(parent, "plaque", 0, 1, 1, width, height * 1.08f);
}

inline void Background(cocos2d::Node* parent, const std::string& sheet,
                       int brightness) {
  if (auto* image = Tile(parent, sheet, 0, 1, 1, 1280, 720, -100)) {
    image->setPosition(640, 360);
    image->setColor(cocos2d::Color3B(brightness, brightness, brightness));
  }
}

}  // namespace cocosthespire::art
