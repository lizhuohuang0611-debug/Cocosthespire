#ifndef COCOSTHESPIRE_UI_BATTLE_MAP_PREVIEW_H_
#define COCOSTHESPIRE_UI_BATTLE_MAP_PREVIEW_H_

namespace cocos2d {
class Node;
}

namespace cts::protocol {
struct BattleMapView;
}

namespace cocosthespire {

// Draws a read-only snapshot. Place the returned node at the desired center:
// visual bounds in local coordinates are x [-420, 420], y [-231, 231].
cocos2d::Node* CreateBattleMapPreview(const cts::protocol::BattleMapView& map);

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_UI_BATTLE_MAP_PREVIEW_H_
