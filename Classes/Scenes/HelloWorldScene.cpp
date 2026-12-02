#include "HelloWorldScene.h"

#include "cocos2d.h"

namespace cocosthespire {

bool HelloWorldScene::init()
{
    if (!Scene::init())
    {
        return false;
    }

    auto* director = cocos2d::Director::getInstance();
    const auto size = director->getVisibleSize();
    const auto origin = director->getVisibleOrigin();
    const cocos2d::Vec2 center(origin.x + size.width / 2, origin.y + size.height / 2);

    auto* background = cocos2d::LayerColor::create(cocos2d::Color4B(21, 29, 43, 255));
    auto* title = cocos2d::Label::createWithSystemFont("CocosTheSpire", "Arial", 48);
    auto* exitLabel = cocos2d::Label::createWithSystemFont("Exit", "Arial", 26);
    if (!background || !title || !exitLabel)
    {
        return false;
    }

    addChild(background);
    title->setPosition(center + cocos2d::Vec2(0, 36));
    addChild(title);

    exitLabel->setColor(cocos2d::Color3B(143, 214, 238));
    auto* exitItem = cocos2d::MenuItemLabel::create(exitLabel, [](cocos2d::Ref*) {
        cocos2d::Director::getInstance()->end();
    });
    if (!exitItem)
    {
        return false;
    }

    auto* menu = cocos2d::Menu::createWithItem(exitItem);
    if (!menu)
    {
        return false;
    }

    menu->setPosition(center - cocos2d::Vec2(0, 35));
    addChild(menu);
    return true;
}

} // namespace cocosthespire
