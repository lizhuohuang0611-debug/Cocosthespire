/***************************************************************************
  文件名称：BattleMapPreview.h
  功    能：声明用于构造战斗内地图预览的接口和数据类型。
  调用关系：BattleScene、MapScene、RewardScene 引用本文件的声明。
  说    明：具体实现位于 BattleMapPreview.cpp，调用方通过本文件使用界面控件接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_UI_BATTLE_MAP_PREVIEW_H_
#define COCOSTHESPIRE_UI_BATTLE_MAP_PREVIEW_H_

namespace cocos2d {
class Node;
}

namespace cts::protocol {
struct BattleMapView;
}

namespace cocosthespire {

// 绘制只读快照。将返回节点置于目标中心，局部范围为 x [-420, 420]、y [-231, 231]。
/***************************************************************************
  函数名称：CreateBattleMapPreview
  功    能：创建战斗地图预览。
  输入参数：map：当前章节地图。
  返 回 值：创建的战斗地图预览节点指针。
  说    明：由场景树管理节点的生命周期。
 ***************************************************************************/
cocos2d::Node* CreateBattleMapPreview(const cts::protocol::BattleMapView& map);

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_BATTLE_MAP_PREVIEW_H_
