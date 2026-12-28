/***************************************************************************
  文件名称：TutorialDemos.h
  功    能：提供教程演示的界面入口。
  调用关系：MainMenuScene、TutorialCombatDemo、TutorialRouteDemo 引用本文件的声明。
  说    明：定义游戏场景使用的教程Demos数据。
 ***************************************************************************/
// 新手教程的独立演示，不创建冒险或战斗状态。
#ifndef COCOSTHESPIRE_SCENES_TUTORIAL_DEMOS_H_
#define COCOSTHESPIRE_SCENES_TUTORIAL_DEMOS_H_

namespace cocos2d {
class Node;
class Label;
}  // namespace cocos2d

namespace cocosthespire::tutorial {

/***************************************************************************
  函数名称：PlayMap
  功    能：出牌地图。
  输入参数：demo：演示配置；status：状态效果。
  返 回 值：无。
  说    明：用于游戏场景中的提供教程演示的界面入口。
 ***************************************************************************/
void PlayMap(cocos2d::Node* demo, cocos2d::Label* status);
/***************************************************************************
  函数名称：PlayAttack
  功    能：出牌攻击。
  输入参数：demo：演示配置；status：状态效果。
  返 回 值：无。
  说    明：用于游戏场景中的提供教程演示的界面入口。
 ***************************************************************************/
void PlayAttack(cocos2d::Node* demo, cocos2d::Label* status);
/***************************************************************************
  函数名称：PlayBlock
  功    能：出牌格挡。
  输入参数：demo：演示配置；status：状态效果。
  返 回 值：无。
  说    明：用于游戏场景中的提供教程演示的界面入口。
 ***************************************************************************/
void PlayBlock(cocos2d::Node* demo, cocos2d::Label* status);
/***************************************************************************
  函数名称：PlayReward
  功    能：出牌奖励。
  输入参数：demo：演示配置；status：状态效果。
  返 回 值：无。
  说    明：用于游戏场景中的提供教程演示的界面入口。
 ***************************************************************************/
void PlayReward(cocos2d::Node* demo, cocos2d::Label* status);

}  // namespace cocosthespire::tutorial

#endif  // COCOSTHESPIRE_SCENES_TUTORIAL_DEMOS_H_
