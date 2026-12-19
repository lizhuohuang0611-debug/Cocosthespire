# P6-I1：A+B+D 真实卡牌与网络集成验收

## 1. 本次基线与 D 的交付审查

2026-12-18 检查 GitHub develop，D 的 PR #14 已合并，合并提交 `5e1ff2ed095e7f48ccfe4de66459773147e6a5e6`；PR #16「feat(network): 接入真实战斗核心与在线客户端适配（角色 D）」也已合并，合并提交 `d9711e83ae927f7c422e7fcb82f46570ef7b6b39`。PR 地址：https://github.com/lizhuohuang0611-debug/Cocosthespire/pull/16 。远程 feature/a-core 相对 develop 落后 15 个提交、无独有提交；这不代表用户本地分支未同步。

实际读取 `BattleCoreAdapter.cpp`、`ProtocolConversions.cpp/.h`、`OnlineBattleClient.cpp/.h`、`HostAdventure.cpp/.h`、`ClientSession.cpp`、`HostSession.cpp`、`WireTypes.h`、CMake、真实网络测试及 `docs/development/network-real-core-integration.md`。

| 上轮交给 D 的任务 | 本次审查 |
|---|---|
| 真实 Core 适配 | 已实现；BattleCoreAdapter 持有真正 BattleSystem |
| 两套协议类型转换 | 已实现显式映射和终局 BuildResolution |
| 联机 IBattleClient | 已实现 HostBattleClient、GuestBattleClient；应用须驱动 Poll |
| 冒险状态 | HostAdventure 持有 GameState、入口 checkpoint、终局和奖励写回 |
| 断线恢复 | 已有正常路径，旧 BattleId 中止、新 BattleId 重开 |
| 流水线回执序号 | 已修复旧回执错误回退，并新增测试 |
| 快照缺口恢复 | 已修复过时快照响应造成重同步卡死的问题 |
| 游戏链接 | 根 CMake 已链接 cts_network、cts_protocol；实际场景接入未验收 |
| 真实 TCP 测试 | D 报告 MSVC Debug/Release 均通过 15 项新增检查，原 Core 364、协议35、网络623 项通过 |

D 的测试 `RealCoreIntegrationTests.cpp` 引入 `tests/core/EventTestRegistry.h` 的测试卡牌和测试角色/敌人；它确实执行真实 A Core 和回环 TCP，但尚未引入 B 的正式 CardCatalog。此前规划中 A 与 D 的适配器工作无需再重复实现。

## 2. 为什么现在不用等待 B？

当前 develop 的 `CardRegistry` 仍有 findCharacter、findRelic、findEnemy、findEnemyPolicy 四个空实现。真实卡牌与动态规则已经发布，B 的卡牌测试会覆盖现有发布形态及数值。P6-I1 可以先使用这些真正的卡牌和动态规则，同时只补充测试专用角色和敌人开场定义。这样可以验证 A+B+D 的共同路径，而不接管 B 的内容职责。

正式角色、遗物、Boss、地图、真实完整遭遇、角色初始牌组缺失问题必须等待 B 的代码（不只是设计文档）。在 B 合并后替换测试装配或增加正式注册表场景；现有测试保留为固定数值回归，不应直接修改成依赖所有未完成内容的验收。当前双人 HP 倍率还没有团队确认，不在本阶段猜定倍率或修改生产规则。正式 C 的场景和网络主循环也应并行接入。

## 3. 文件与目标

- 根 `CMakeLists.txt`：已从 GitHub 精确获取原文件，blob SHA `2c4b782ba68490b2db18bff7bd44e5617b8a6b43` 校验一致；仅在 BUILD_TESTING 块中新增 `add_subdirectory(tests/integration)`。无引擎、游戏目标或生产链接变化。
- `tests/integration/CMakeLists.txt`：新增 `cts_content_network_tests`，链接现有 cts_content、cts_network、cts_core、cts_protocol。
- `tests/integration/ContentNetworkTests.cpp`：只使用 A、B、D 的公共接口，测试专用 IntegrationRegistry 继承 B 的真实 CardRegistry，绝不覆盖 findCard/findRule。角色与 AI 是明确的测试夹具，没有新增任何虚拟卡牌。网络使用真实 TcpSocket、HostSession、BattleCoreAdapter、HostBattleClient、GuestBattleClient 和 HostAdventure。
- 本日志、PR 文案和自动接入工具。

## 4. 公开入口逐卡回归

`CheckPublishedForms` 遍历 CardCatalog，不硬编码 114 的数量，仅测试 CanPlayForm 为 true 的形态，未发布形态由 B 的原测试检查。每一形态独立创建一场双人战斗，测试实际 card instance、升级费用、房主出牌、版本增加、本人扣费与队友隔离、CardPlayed 和最终 CardMoved（Discard/Exhaust）。不直接写 BattleState、调用 TurnManager 或手工派生行为。与 B 原有 114 形态数值回归互补。异常逐张记录名称与升级状态，汇总失败返回非零。当前只支持现有无目标和单敌目标卡的测试流程；B 将发布涉及选择、能力牌、特殊费用、群体目标等新形态时，应扩展对应场景，不静默跳过。测试使用较高能量与生命值避免数值边界干扰，不等于正式角色平衡。

`ReportStarterReadiness` 动态读取三种角色初始牌组，报告缺失定义；这只是准备度信息，不冒充正式角色通过验收。当前基线战士完整、猎手缺生存者、浪人缺凝神/预备；实际报告以本地运行时目录为准。

## 5. 单机冒险场景

真实战士十张初始牌进入 GameState -> BattleSetup -> LocalBattleClient。抽五张后必有至少一张攻击，因为初始牌组包含五张打击、一张痛击和四张防御。测试敌人生命值为 6；打击或痛击均足以结束战斗。核对实际伤害和胜利事件、初始更新队列只消费一次、终局提交幂等、永久牌组未被清理。选择真实 B 的升级剑柄打击作为奖励，验证重复奖励拒绝、下一场入场记录有十一张牌、开场版本重置。

## 6. 真正 A+B+D 的 TCP 场景

使用系统分配的本机回环端口，双方完成加入/房间准备；房主由 HostAdventure 生成真实入场。固定测试敌人 25 HP；房主牌组：升级打击、普通防御、全身撞击；访客牌组：带毒刺击、猎手打击。两人均拥有实际独立卡实例及 3 能量。通过 IBattleClient 提交命令、Poll 驱动网络；每条合法命令等待双端新版本和归属回执，最多 4 秒，错误输出回执错误码。每批双方实际 BattleFrame 使用 D 编解码比较全部字节，同时检查事件连续序号、版本与 lastEvent。

| 操作 | 房主能量 | 访客能量 | 敌人 HP | 其他检查 |
|---|---:|---:|---:|---|
| 开场 | 3 | 3 | 25 | 独立牌组，5 张实际抽牌事件 |
| 房主升级打击 | 2 | 3 | 16 | 真实 B 升级伤害 9 |
| 访客带毒刺击 | 2 | 2 | 10 | 真实中毒 3，状态事件同步 |
| 房主防御 | 1 | 2 | 10 | 房主格挡 5，访客格挡 0 |
| 房主全身撞击 | 0 | 2 | 5 | B 的 IContentRule 读取当前格挡生成伤害 |
| 房主 Ready / 撤销 | 0 | 2 | 5 | 两次实际帧，仍为第 1 轮 |
| 访客打击 | 0 | 1 | 0 | 终局及胜利事件 |
| 房主冒险结算 | - | - | - | 幂等终局、房主奖励、访客跳过、永久牌组与完成房间 |

这补足 D 真实 Core 测试中尚未使用正式 B 卡牌的部分。它不替代 D 原有的中途选择、毒素跨回合、断线、乱序、重复命令和死亡复活测试。房主奖励 API 检查不代表访客已具备奖励选择消息。

## 7. 审查中发现需确认的边界

- `HostAdventure::RestoreForDisconnect`：若 GameState::beginBattle(fresh) 失败，当前返回 checkpoint 生成的 fallback BattleSetup，但没有恢复 GameState 的 activeBattle。若该 fallback 被实际 Core 接受，后续终局可能无法提交。正常断线路径已有测试；异常分支需 D 补测试并选择明确失败而非继续未登记的开场。
- `HostAdventure::StartRoomBattle`：HostSession::LaunchBattle 在 Core 返回 stopped 但无 SetupError 时仍可返回 true；D/C 需确保技术中止时同步取消 GameState 的 activeBattle，并能重新进入下一场，不让冒险状态卡在活动战斗。
- `HostSession::Dispatch` 当前在指定 resultSeat 时按发起席位路由所有回执。现有合法选择回应与原命令同属一个玩家；不能笼统说已发生串路由 Bug。后续要保留回执 key.player 与连接认证一致性的测试，特别是中断多条命令。
- `WireTypes.h` 的 Message variant 没有独立访客奖励选择/永久状态同步消息。房主 HostAdventure::ChooseReward 已实现，但不是联机访客可以直接选择奖励。需要 D 与 C 确定网络奖励闭环，或明确课程交付仅房主统一决策。若增加奖励消息，候选应由房主生成，访客仅提交可信身份、场次及选择索引，房主校验并广播结果。
- IBattleClient 不包含 Poll；C 持有具体在线客户端的应用控制器，先 Poll，再 pollUpdates，再更新 UI。断线或新 BattleId 时清空旧动画及选择界面。完整 Win32 游戏编译、实际跨机 LAN 和 UI 流程尚未验收。

上述均是静态审查风险或未完成的功能，不是本次运行复现的 Bug。不擅自修改 D 或 B 生产文件。

## 8. 接入、验证、PR

容器无法通过 DNS 克隆 GitHub，当前上传 ZIP 是较早 Core；因此没有真实最新三模块库可供链接。实际执行了 GCC14.2 C++17 `-Wall -Wextra -Wpedantic -Werror -fsyntax-only`：旧上传的实际 A-B 内容契约头文件配合从 GitHub 源码/架构文档整理的公共声明夹具，新增测试语法检查通过。声明夹具仅在临时目录用于语法核对，未打包、未替代实际 Core/Content/Network，也未运行任何新增业务测试。实际 114 个形态及 TCP 运行结果须在用户本地获得。根 CMake 的原始 Git blob 精确校验成功。安装工具另使用原始根 CMake + 空文件结构夹具验证预检、安装、重复安装、冲突不写入；这不是完整项目构建。

已同步 develop 后，在 feature/a-core 上，从解压目录运行：

```powershell
python apply_p6.py --repo "E:\work\Cocosthespire" --test
```

若需仅运行新增目标：

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_content_network_tests --parallel 8
ctest --test-dir build/core-vs2026 -C Debug -R '^cts_content_network_tests$' -V
```

完整回归应包含原五个测试目标加新增 cts_content_network_tests 共六个 CTest 程序。另运行游戏构建验证实际 Win32 链接。通过后检查 diff，提交 `test(integration): validate real content through battle and TCP clients`，PR base develop、compare feature/a-core。此次没有修改远程仓库。

## 9. 下一阶段

A：执行本包实际验收、记录缺陷、审核公共机制变化、确认双人难度与冒险终局规则；B：提交正式 ContentRegistry、角色/初始牌组、遗物、敌人、Boss 的可执行实现并确定实际范围；D：处理上列异常和联机奖励边界、完成两台电脑 LAN 与 C 联调；C：直接接入三种 IBattleClient 实现及地图、奖励和表现队列。B 合并后才进入正式内容全流程验收 P6-I2，而不是等待 B 完成全部 310 张才做任何工作。
