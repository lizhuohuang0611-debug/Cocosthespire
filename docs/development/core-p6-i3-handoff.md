# P6-I3 A → B / C / D 统一冒险入口交接

基线：P6-I2 `5761c60`，原 25/25 测试及完整游戏构建已通过。P6-I3 合并前以 A 本地新增测试与全量回归实际结果为准。

## C：现在可以接入正式单机冒险

新文件 `Content/AdventureBattleClient.h`，命名空间 `cts::content`。应用控制器拥有一局 AdventureRun 和一个 AdventureBattleClient。BattleScene 持有 IBattleClient 引用，不拥有独立 Core。

```cpp
using namespace cts::battle;
using namespace cts::content;
const PlayerId player{1};
auto map = GenerateStageMap(1, runSeed);
if (!map) { /* 显示地图生成失败，返回 */ }
// 以下代码在 map 有值的正常路径执行；两个对象应为长期存活的控制器成员。
AdventureRun run({{player, kIroncladCharacter}}, std::move(*map), runSeed);
AdventureBattleClient local(run, player);
IBattleClient& client = local;
```

应用通过 `run.Rooms()` / `run.Resources()` 读取真实地图和永久属性。玩家选择合法房间，`run.Enter(node)` 返回实际 RoomResult。只有实际战斗/事件战进入战斗时才调用 `local.start(id, seed)`。若 result.error 非空、update.stopped 非空或没有首帧，显示对应失败/停止并按应用流程恢复，不构造假的战斗 UI。成功时首帧已经排入 `client.pollUpdates()`。

场景内：

```cpp
const auto snapshot = client.latestSnapshot();
if (snapshot && !snapshot->outcome) {
  // 示例：只有用户确认合法目标时才提交。
  client.submit(snapshot->stamp, PlayCardCommand{cardInstance, {enemyEntity}});
}
auto updates = client.pollUpdates();
// 依次处理真实回执、帧/事件、停止原因。
```

中途选择使用快照的 pendingChoice（请求 ID、owner、rule、options、cardOptions）；不要自行扣牌或继续动作。拒绝回执更新交互状态，`WaitingForInput` 保留原命令，选择成功可能同时有两个回执。新场次时清理旧动画和选择；收到 stopped 时取消交互和清空表现等待，不把技术停止当作败北。

真实终局后应用调用 `local.finish(id)`；只有成功才进入奖励/失败。奖励调用 `run.OpenCards(id, player, random, options)` / `run.ChooseCard(id, player, selected)`，由 B 决定候选和门禁。奖励为空不得自造候选；显式跳过规则依 B 实际 API。地图、商店、事件、火堆和局外血条仍读取 run 的正式数据；不要用战斗终局快照覆盖局外回血。下一场分配新 BattleId，复用同一个 local（不重建本场命令编号器）。

取消：`local.cancel(id)`，成功后正常消费真实停止更新；若已有 InternalFault，仍可调用 cancel 清理活动会话，但可能没有第二份停止帧。适配器只用于单机单席位，不能同时使用 LocalBattleClient 或直接 run.Submit。联机用 D 的 HostBattleClient / GuestBattleClient，仍可复用同一个 BattleScene。游戏目标接入由 C 负责，不需要新建 Cocos 静态库架构。

C 首个验收：正式铁甲战士、真实怪物、出牌、结束回合、胜利或失败、奖励/返回地图；然后正式猎手选择生存者；与 D 联调实际双人房间列表和 Ready。

## B：保持唯一 AdventureRun 及正式内容职责

此次仅扩展原取消接口，默认参数兼容既有 `run.Cancel(id)` / `content.Cancel(id)` / `content.CancelEvent(events,id)` 调用：

```cpp
bool AdventureRun::Cancel(battle::BattleId id,
                          battle::BattleUpdate* update = nullptr);
```

取消成功且提供 update 指针时，返回 Core 实际停止更新，已技术停止时允许空更新。失败不写该输出。保留旧事件 RetryBattle 门禁和资源语义，B 的既有测试仍应全跑。B 不需要另外实现单机客户端或复制战斗快照；请与 C 核对角色可发布列表、卡牌面、真实房间、奖励候选和事件视图。

B 后续：完成首领奖励门槛、真实巨龙最终遭遇、普通/精英经济、已支持遗物与卡牌接入。与 D 设计可信局外快照/检查点导出和恢复，包含资源、地图、已见池、遗物获得顺序、待领候选、待兑现项及随机流。此阶段没有实现通用深拷贝或磁盘存档。

## D：整局联机唯一权威状态

不要把 AdventureBattleClient 用于联机；它只绑定单个本地席位。保留已经测试过的 D 网络客户端与协议 v5。生产房主会话应借用一局 AdventureRun，不能另创建会实际执行战斗的 BattleSystem，也不能让旧 HostAdventure 的独立 GameState 与 B 的永久资源同时可写。独立网络与固定数值测试仍可使用现有 BattleCoreAdapter / HostAdventure。

目标映射（拟议协作方案，不是已实现网络接口）：

| 房主操作 | B 已有入口 |
|---|---|
| 进入房间 | Enter(node)；先核对当前房间与地图进度 |
| 开场 | StartBattle(id, seed)；房主按当前房间确定实际遭遇和资源 |
| 真实命令 | Submit(authenticated, envelope)；D 继续做显式协议转换 |
| 重同步 | Snapshot()（仅已有真实首帧后） |
| 取消 | Cancel(id, &update)，发送实际停止帧及中断回执 |
| 终局 | Finish()；房主唯一提交者 |
| 奖励 | OpenCards / ChooseCard；由房主生成候选，访客只提交选择 |

原 IBattleCore::Start 接收完整 BattleSetup，而 AdventureRun 负责从当前房间和 Resources 装配。需要 D/B 共同改造应用的可信开战入口或实现受控适配，不能简单忽略客户端传入字段来通过授权。正常 RoomAborted 使用上述 cancel；Core 已 InternalFault 时，原停止回执已发送，再取消 B 会话，不能重复发布或伪造帧。开战技术停止无首帧时 AdventureRun 已清理 Session。

下一步须实现完整局外命令、房间身份与版本、回执幂等、房间入口检查点及断线重开。对事件房、奖励门槛及随机流，须与 B 核对真实恢复语义。局域网房间自动检索已具备代码，D/C 接入实际界面和跨机 LAN 测试即可。当前不新增协议版本，不重复实现 TCP 底层，不使用两份独立永久资源。全部状态恢复验证、正式内容 TCP 验收和实际跨机游戏属于后续任务。

## A：验收与提交

A 负责本次新增正式客户端和取消契约回归。其后优先审查 D 的权威冒险适配与 C 的单机实际运行；剩余 G5–G7 只根据正式内容的实际阻塞实施，不将未实现药水、动态触发、巨龙完整专属机制标为完成。
