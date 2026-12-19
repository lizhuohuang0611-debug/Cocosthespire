#pragma once

#include "2d/CCScene.h"

namespace cocosthespire {

class HelloWorldScene final : public cocos2d::Scene
{
public:
    CREATE_FUNC(HelloWorldScene);

private:
    bool init() override;
};

} // namespace cocosthespire
