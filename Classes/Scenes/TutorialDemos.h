// 新手教程的独立演示，不创建冒险或战斗状态。
#ifndef COCOSTHESPIRE_SCENES_TUTORIAL_DEMOS_H_
#define COCOSTHESPIRE_SCENES_TUTORIAL_DEMOS_H_

namespace cocos2d {
class Node;
class Label;
}  // namespace cocos2d

namespace cocosthespire::tutorial {

void PlayMap(cocos2d::Node* demo, cocos2d::Label* status);
void PlayAttack(cocos2d::Node* demo, cocos2d::Label* status);
void PlayBlock(cocos2d::Node* demo, cocos2d::Label* status);
void PlayReward(cocos2d::Node* demo, cocos2d::Label* status);

}  // namespace cocosthespire::tutorial

#endif  // COCOSTHESPIRE_SCENES_TUTORIAL_DEMOS_H_
