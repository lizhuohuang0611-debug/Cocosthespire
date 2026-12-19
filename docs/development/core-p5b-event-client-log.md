# P5B 开发日志：真实战斗事件、本地客户端及冒险结算

## 一、目标与实际基线

P5A 已经将战斗封装成正式的 `BattleSystem`，但是 `BattleFrame.events` 还是空的。P5B 的任务是把战斗中真正发生的事实记录下来，供 C 播放动画和日志、D 同步；实现单人 `IBattleClient` 具体适配器；提供跨战斗永久状态的最小写回入口。现有 `BattleEventData`、`BattleFrame`、`BattleCommand`、`CommandEnvelope` 等公共数据字段不变。

GitHub 上 `feature/a-core` 与 `develop` 的 `Classes/Battle/Systems/BattleSystem.cpp` 均为 blob `d8c00866477f430b1f96d8bd6a8613fac0658ff2`。本次读取了所有待替换旧文件的远程 blob 与必要源码，逐一核对安装计划中的替换位置。上传的 `P48C2-core-context.zip` 实际是 P4.8C1 源码；此前生成的 P4.8C2 和 P5A ZIP 虽能在 Library 列出，但当前环境拒绝原始字节物化，且容器不能直接克隆 GitHub。因此没有当前 P5A 仓库的完整逐字节检出。对上传 ZIP 内与 GitHub blob 一致的八个文件，以及从上阶段实际改动重建后 blob 也一致的 `DrawSystem.cpp`、`PlayCardAction.cpp`，提供完整替换文件。其他旧文件必须先通过远端 Git blob 校验，再由脚本在内存中生成完整文件，不需要用户手动粘贴。验证分两部分：原始上传 Core 的 255 个旧检查加 16 个事件检查实际通过；从真实上传源码、上阶段改动及本轮读取的实际 GitHub P5A 逻辑重建的验证副本，使用真实 C++ Core 调用链运行 34 个新增检查通过（含上述 16 项，不可重复相加）。完整远程 P5A 的 330 个旧检查未在本环境重新跑通，不宣称 364 项已通过。Windows 与四模块实际联调仍待本地验收。没有操作远程仓库。

## 二、本阶段实现范围

| 路线 | 完成情况 |
|---|---|
| P5B.1 事件缓冲 | 实现 BattleEventDispatcher |
| P5B.2 伤害、状态、卡牌 | 实现公共契约内的实际事件；格挡增加没有现成事件类型，仍由快照展示 |
| P5B.3 Ready、阶段、敌人意图、等待 | 实现 |
| P5B.4 编号、批次、快照 | 实现；内部故障丢弃待发批次 |
| P5B.5 LocalBattleClient | 实现单人具体适配器 |
| P5B.6 冒险结算 | 实现内存 GameState、可信终局一次性写回和卡牌奖励选择；文件存档/地图仍由 C/D 接入 |
| P5B.7 联合验收 | 新增 34 项实际验证副本测试；真实 B 内容、UI、TCP 与 MSVC 联调尚待完成 |

## 三、为什么从真实生效点记录？

假如一个效果链内先打 6 点，再打 4 点，敌人初始 HP 40、格挡 2。最终 HP 为 32。比较两份快照只能得知生命值损失 8、格挡损失 2，无法知道有两次攻击。本次在 `BattleLifecycle::AfterDamage` 取得 `DamageResolver` 的实际 `DamageResult` 后登记 `DamageAppliedEvent`，其字段是来源、目标、伤害类别、格挡实际吸收、HP 实际损失。第一次吸收 2、损失 4，第二次吸收 0、损失 4。已经死亡的目标被跳过时不产生事件。随后才登记死亡、Ready、意图清除和终局。因此死亡动画不会早于实际伤害。

```text
GameAction::advance
  ↓
规则系统修改 BattleState
  ↓
state.events.Record(值事件)
  ↓
ActionExecutor 完成 / WaitingForChoice
  ↓
BattleSystem::Session::Publish
  ├── BuildBatch(新版本)
  ├── 生成完整 BattleSnapshot + lastEvent
  └── CommitBatch → BattleFrame
```

核心不调用 Cocos2d-x 动画，也不会等待表现完成。展示端可快进或丢弃动画，再以权威快照重建。房主的执行时序与 C 的帧率完全分离。

## 四、BattleEventDispatcher 与所有权

新增 `Classes/Battle/Systems/BattleEventDispatcher.h/.cpp`。BattleState 按值持有 `events`，收集器内部是 `const ContentRegistry* content_`、`EventSequence last_published_`、`std::vector<BattleEventData> pending_`。Standalone 规则测试默认禁用事件；P5A Session 创建后、首轮行为开始前启用。内容库保证本场地址和定义稳定。

`Record` 只追加已发生的事实；`BuildBatch` 是 const，不改变缓冲和编号，按照执行顺序从 `last_published_+1` 生成 `BattleEvent`。`CommitBatch` 只有在完整帧和快照副本成功构造后才调用，推进最后序号并清空待发事件。`Discard` 清空待发但不改变上次已公开序号。公开版本使用现有 BattleVersion，事件使用独立 EventSequence；一个版本可含多条事件，也可合法为空。

`ActionContext::events()` 返回同一收集器引用，规则系统直接通过 `state.events` 使用它，不建立第二份缓存。这里不采用全局单例，因为每场战斗应有独立序号和缓冲。也没有给每个 GameAction 增加事件成员；事件是战斗事实，不需要行为对象长期持有。

## 五、事件产生位置

| 事件 | 真实产生点 |
|---|---|
| CardPlayedEvent | PlayCardAction：成功 Hand→Resolving 后实际扣费 |
| CardDrawnEvent | CardPileSystem：Draw→Hand 成功，每张一次 |
| CardMovedEvent | CardPileSystem：其他普通移牌成功，如 Resolving→Discard/Exhaust、结束清手、选择消耗 |
| PileReshuffledEvent | DrawSystem：弃牌堆真正移入抽牌堆且完成洗混，记录数量 |
| DamageAppliedEvent | BattleLifecycle：实际结算值，跳过死亡目标不发 |
| StatusChangedEvent | StatusSystem：叠加或衰减后记录实际剩余层数，0 表示移除 |
| EnemyIntentChangedEvent | EnemyPlanning：实际公开意图变化；死亡时清除 |
| ReadyChangedEvent | TurnManager：设置、撤销、轮初重置；死亡时 Ready 真正改变 |
| PhaseChangedEvent | TurnManager / BattleLifecycle / FinishVictoryAction：实际阶段与轮次变更 |
| ChoiceRequestedEvent | ActionExecutor：ChoiceSession::Open 成功后 |
| EnemyDiedEvent / PlayerDiedEvent | BattleLifecycle：首次死亡及玩家牌区清理 |
| PlayerRevivedEvent | FinishVictoryAction：死亡队友恢复到 1 HP 和入场最大 HP 后 |
| BattleEndedEvent | 失败立即结算完成或胜利复活完成后 |

不记录初始建堆时的洗牌，因为初始牌堆顺序属于房主私有信息，`PileReshuffledEvent` 的既有语义是普通弃牌堆重新洗入；首轮每张实际抽到的牌有事件。出牌离手不同时生成 CardMovedEvent 与 CardPlayedEvent，抽牌也不同时产生两类事件，避免 C 重复动画。死亡清空战斗牌区只产生 PlayerDiedEvent 和最后快照，不伪造几十条普通移牌。现有公开协议没有 GainBlockEvent、EnergyChangedEvent 等独立类型；格挡增加、轮初能量更新等当前由快照表达，不能要求 C 从这些事件还原所有中间数值。若后续确实需要逐格挡动画，应先和 C/D 核对新增事件字段和序列化兼容。

### 选择批量移牌的特殊问题

`MoveSelectedHandCards` 原先复制 BattleState，在副本中调用 CardPileSystem::Move，全部成功后只交换玩家的牌区。这意味着若把事件收集器设计成指针或共享对象，预检过程可能提前污染真实事件；若只复制牌区，真正的移牌事件又会消失。当前收集器是值成员，副本中的缓冲与真实状态独立。成功时同时交换 `player->piles` 和 `state.events`，失败则整个副本丢弃。这样既保留已经待发的前序事件，也追加本次合法选择的全部事件，不重复、不泄漏失败的部分操作。

## 六、公开帧的提交与故障

以第一帧已发布到 EventSequence=8、Version=1 为例：

```text
出牌扣费 → CardPlayed(9)
触发选择 → ChoiceRequested(10)
发布 Version=2，lastEvent=10
非法回应 / 原命令重发：无帧、无新编号
合法回应 → CardMoved(11) → StatusChanged(12) → CardMoved(13)
发布 Version=3，lastEvent=13
```

实际 `Publish` 先构造快照、新版本与事件批次；再复制最终快照为 `published`；最后提交 `state.stamp.version` 和 `events.CommitBatch()`。同一帧所有事件 battle/version 一致。序号溢出在发布前报错。`ActionExecutor::Fail` 和 `Session::Stop` 均丢弃未公开事件；此前已经公开的快照与序号保留。正常 StepCancelChain（例如击杀最后敌人）不是技术故障，不丢弃已经生效的事件；胜利锁定后，终局整理与复活继续记录到同一发布批次。房间中止保持 P5A 的停止更新：可清除旧快照待选项，不伪造 BattleEndedEvent，也不增加 EventSequence。客户端收到 stopped 必须关闭交互。

## 七、LocalBattleClient：C 不再手工构造命令信封

新增 `Core/Contracts/LocalBattleClient.h` 与 `Battle/Systems/LocalBattleClient.cpp`。本类独占一个 BattleSystem，绑定单人席位，管理 `next_id_`、`next_sequence_`、`latest_`、`updates_`。它实现 P5A 的 IBattleClient 接口，不修改网络契约。初始帧进入 `pollUpdates()`；所有正常或拒绝回执都进入队列。`pollUpdates()` 通过 swap 取走尚未消费更新，不运行战斗也不影响版本。命令 ID 每次本地提交递增；连续序号以房主返回的 `nextExpectedSequence` 为准。比如错误战斗的命令没有消耗席位序号，下一条合法请求仍可被受理。技术停止后禁止继续提交；新战斗成功开始时清除旧表现队列并重置本场命令编号。`start`/`abort` 返回的直接结果用于应用检查成功与否，界面不要同时消费返回值与 pollUpdates 的同一事件批次。

```cpp
#include "Core/Contracts/LocalBattleClient.h"

LocalBattleClient client(registry, player);
auto started = client.start(setup);
if (started.error || started.update.stopped) { /* 处理失败 */ }
IBattleClient& port = client;
const auto view = port.latestSnapshot();
if (view && !view->players.front().hand.empty()) {
  // 由界面依据卡牌规则取得合法目标。
  port.submit(view->stamp, PlayCardCommand{cardId, targetIds});
}
for (const auto& update : port.pollUpdates()) {
  // 先处理 stopped 和回执；从 frame.snapshot 更新真实交互状态；
  // 将 frame.events 交给 C 的表现队列。
}
```

LocalBattleClient 只用于单机，D 的远程客户端与联机房主本地路由仍由 D 实现；不要为联机的两个席位分别创建两个 LocalBattleClient，它们会持有不同的权威战斗。联机两人应共享房主的一个 BattleSystem，由 D 路由各自回执、广播同一帧。

## 八、GameState：永久冒险状态与战斗状态分离

新增 `Core/Contracts/GameState.h` 与 `Model/GameState.cpp`，这是本次为原设计中的冒险状态补充的最小具体接口，尚需与 C/D 核对方法签名。它拥有 `vector<PlayerSetup> players_`，不保存 BattleState、CardInstanceId、战斗牌区或敌人状态。创建时检查角色、卡牌形态、遗物引用、席位和 HP；永久牌组含重复与升级条目。`beginBattle` 从当前记录生成配置并登记活跃 BattleId，不能重叠开战或复用旧 BattleId；调用方随后执行 BattleSystem/LocalBattleClient::start，失败时 cancelBattle。`applyTerminal` 只接受与活跃场次匹配的可信终局、核对席位/胜负/HP/待选项，更新永久 HP/maxHP 并解除活跃状态。战斗中死亡的临时快照不可提交；永久牌组始终没有被战斗改写。相同终局再次提交为 false，不重复修改。`cancelBattle` 不提交战斗结果，保留开战前永久记录。`chooseCardReward` 只接受最近胜利场次中每个席位一次选卡或跳过；候选由可信应用生成，选择下标校验并核对内容定义与升级形态；下一次 beginBattle 读取更新后的永久牌组。候选与地图、商店、遗物奖励、存档文件格式由团队后续集成，不应从网络包直接传入可信 offers 或 terminal snapshot。

```text
GameState.players()   ← 入场前外部存档数据
       ↓ beginBattle()
BattleSetup → LocalBattleClient / BattleSystem
       ↓ 权威终局快照
GameState.applyTerminal(snapshot)（一次）
       ↓ C 展示可信候选并选卡
chooseCardReward(battle,player,offers,index/skip)
       ↓
下一场 beginBattle 使用新永久牌组
```

本阶段仅是内存级冒险结算，不是磁盘存档或实际地图流程。D 需要从房间入口保存 `players()` 等应用层进度，并在断线恢复时以新 BattleId 重新开始；新对象跨进程 ID 唯一性由房主应用保证。C/D 必须在应用层使用经过认证的房主终局与可信奖励候选，本模块不会把任意客户端快照当作合法网络写入。开始下一场即关闭上一场奖励入口；若 C 不希望允许玩家跳过奖励阶段，需要在 UI/地图流程中设置门槛。一次选卡或跳过的规则为本次最小实现的自主取舍。

## 九、验证记录

- 原上传 P4.8C1 源码 + P5B 生效点与收集器：实际独立 CMake/C++17 构建，255 旧检查及 16 新检查（271 个 PASS），CTest 1/1。验证目录另补齐与公共文档一致的 P5A 值类型，未覆盖正式根 CMake。
- P5A 公开入口验证副本：根据真实上传源码、此前 P4.8C2 变更和本轮 GitHub 读取的 BattleSystem.cpp 代码恢复生产逻辑，使用实际 Core 库（非 mock 执行器）运行新增 34 项检查，全部 PASS。包含上述 16 项事件测试，另 13 项公共客户端/房主测试、5 项冒险写回检查。
- 完整远程分支 CMake/全部旧 330 检查没有在本环境重新执行成功。重建副本的 Core 静态库构建成功，尝试继续编译全部旧测试因工具超时中断，随后独立链接新增测试成功。不能将 330+34 写成已实际验证 364 项。
- 安装脚本包含逐文件精确 blob、SHA-256、替换计数、全量预检和备份；用混合测试夹具验证 dry-run、接入、重复接入与冲突保护。真实远程修改文件的 SHA 及替换位置另由 GitHub 读取核对。用户本地 `--test` 是完整目标仓库的验收。
- 当前上传历史日志中曾有 WinSock 重定义错误；此次不修改 `proj.win32/main.cpp`、CMake 根或其他成员的网络/引擎代码。若完整游戏构建仍在 main.cpp 报同类错误，应和 C/D 一起修正 Windows 头文件包含顺序，而非改 Core 算法。MSVC、实际 B 内容、Cocos2d-x 场景、TCP 双端及存档读取均未在此环境验收。

详细测试输出位于 `verification/`。

## 十、接入与 PR

在 `feature/a-core`，保存所有改动后同步 develop（遵守团队 Git 规范）。解压本包到仓库外，执行：

```powershell
python apply_p5b.py --repo "E:\work\Cocosthespire" --test
```

`--dry-run` 可只预检。脚本不自动 commit/push。发现一个文件不同就不写入任何目标文件，避免覆盖组员的工作。新增文件提供完整版本，部分旧文件由于当前原始 ZIP 物化限制由脚本在已精确校验的本地文本上生成完整替换内容。所有正式代码都在既有 A 的职责目录与共享公共契约内。测试通过后运行完整游戏构建，再检查 `git status -sb`、`git diff --stat` 与 `git diff`，仅暂存本次文件；`git commit -m "feat(core): publish battle events and integrate local adventure"`，`git push`，PR base develop、compare feature/a-core。PR 见 `core-p5b-pr.md`。

A 核心开发应从这里转向真正的四模块集成：B 使用正式 ContentRegistry 测全部卡牌；C 通过 IBattleClient 和事件帧完成展示、地图与奖励；D 完成统一房主路由、字段序列化和双端测试；A 修复真实联调暴露的问题。不要再为了抽象而重写执行器。宿主信号等待、钩子中途选择、跨规格选择和独立格挡事件是扩展项，只在真实内容需求出现时补齐。代码独立实现，遵守开源许可证，不复制商业游戏源码。
