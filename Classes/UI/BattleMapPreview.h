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
cocos2d::Node* CreateBattleMapPreview(const cts::protocol::BattleMapView& map);

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_BATTLE_MAP_PREVIEW_H_
