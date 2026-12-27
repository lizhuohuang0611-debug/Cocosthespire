# CocosTheSpire · 场景、界面与游戏交互

**高明轩** · `feature/c-ui` · [分支提交记录](https://github.com/lizhuohuang0611-debug/Cocosthespire/commits/feature/c-ui/)

负责将游戏状态呈现给玩家，并将点击、拖动和选牌等输入转换为游戏操作。主要工作包括地图导航、战斗交互、奖励界面和音频表现。

## 从地图选择到战后奖励

1. [SceneRouter.cpp](Classes/Common/SceneRouter.cpp)　统一处理场景切换，串联角色选择、地图、战斗和结算。
2. [MapScene.cpp](Classes/Scenes/MapScene.cpp)　展示路线与节点图例，处理节点选择和类型高亮。
3. [BattleScene.cpp](Classes/Scenes/BattleScene.cpp)　显示手牌、能量与敌人意图，接收出牌和目标选择，按战斗更新刷新画面。
4. [MusicManager.cpp](Classes/Audio/MusicManager.cpp)　管理背景音乐播放与切换。

## 验证与阅读

进入地图后，将鼠标移到图例上检查同类节点高亮。完成战斗后，检查战利品界面的地图、牌组入口及滚动选牌。详见[界面与交互设计](docs/成员C-界面与交互设计.md)。

## 代表提交

- [`69e7c8a`](https://github.com/lizhuohuang0611-debug/Cocosthespire/commit/69e7c8ae8d4e54cdcc84545be343f49c01de0919) feat(ui): 地图增加节点图例与类型悬停高亮
- [`e9012e5`](https://github.com/lizhuohuang0611-debug/Cocosthespire/commit/e9012e5494617261679b351df8ee1019438eab1f) feat(audio): 主界面音乐替换并默认开启

[项目首页与运行说明](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/main) · [团队集成分支](https://github.com/lizhuohuang0611-debug/Cocosthespire/tree/develop)
