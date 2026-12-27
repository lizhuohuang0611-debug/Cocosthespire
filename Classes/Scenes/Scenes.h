// 场景工厂声明
#ifndef COCOSTHESPIRE_SCENES_SCENES_H_
#define COCOSTHESPIRE_SCENES_SCENES_H_

#include <functional>
#include <memory>

#include "cocos2d.h"
#include "Common/BossTestConfig.h"

namespace cocosthespire {

struct TutorialRunContext;
enum class AdventureResult;

cocos2d::Scene* CreateMainMenuScene();
cocos2d::Scene* CreateCardLibraryScene(std::function<void()> on_close = {});
cocos2d::Scene* CreateCharacterSelectScene();
cocos2d::Scene* CreateMapScene(
    std::shared_ptr<TutorialRunContext> tutorial = {});
cocos2d::Scene* CreateBattleScene(
    std::shared_ptr<TutorialRunContext> tutorial = {});
cocos2d::Scene* CreateBossTestScene(const BossTestConfig& config,
                                    BossTestResult result);
cocos2d::Scene* CreateBossTestBattleScene(const BossTestConfig& config);
cocos2d::Scene* CreateRewardScene(
    std::shared_ptr<TutorialRunContext> tutorial = {});
cocos2d::Scene* CreateResultScene(AdventureResult result);
cocos2d::Scene* CreateOnlineScene();
cocos2d::Scene* CreateOnlineMapScene();
cocos2d::Scene* CreateOnlineBattleScene();

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_SCENES_SCENES_H_
