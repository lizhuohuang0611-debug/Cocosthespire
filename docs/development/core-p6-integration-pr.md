# P6-I1 Pull Request

base: develop
compare: feature/a-core

标题：`test(integration): validate real content through battle and TCP clients`

## 实现

- 新增独立 `cts_content_network_tests`，链接 B 真实 CardCatalog、A BattleSystem、D 实际网络客户端。
- 动态遍历已发布普通/升级形态，通过公开 BattleSystem 检查实际费用、玩家隔离、归堆与事件，不再依赖内部状态写入。
- 检查真实战士初始牌组的单机战斗、终局幂等、升级奖励及下一场开场。
- 通过真实回环 TCP 联调升级打击、中毒、格挡、动态全身撞击、Ready/撤销、访客击杀、房主冒险写回；核对双端帧字节及连续事件序号。
- 输出三角色初始牌组准备度；暂用测试角色与敌人配置，不将尚缺的 B 正式注册表视为已交付。
- 不修改 Core/Content/Network 的生产规则和公共协议；根 CMake 仅注册新测试目录。

## 测试

- 当前环境 GCC14.2/C++17 新增测试声明级语法检查通过，非最新完整仓库的链接/运行。
- Windows/MSVC 新目标实际结果：[填本地测试结果]
- 全量六个 CTest 程序：[填本地测试结果]
- 游戏完整构建：[填实际结果]

## 尚待完成

B 正式角色、遗物、敌人及 Boss 注册表；D 的恢复失败及技术中止异常路径、访客奖励选择/同步边界；C 的实际游戏场景接入与跨机 LAN 验收。
