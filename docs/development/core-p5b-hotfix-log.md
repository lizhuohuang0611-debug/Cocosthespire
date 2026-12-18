# P5B 热修复：客户端回合集成测试的对象生命周期问题

## 1. 基线与问题

基线为用户上传的 `P5B-debug-context.zip`（已经接入 P5B、尚待验收）。Windows 日志显示 Core 和测试程序均编译通过，363 项检查成功、1 项失败。失败项为 `P5B client: full round publishes phases, ready reset, enemy damage and stable intent`。

该测试在 `tests/core/BattleClientTests.cpp` 原第 102 行使用 `const auto& play = *updates[1].frame;` 引用 `updates` 所有的帧。原第 115 行重新赋值 `updates = port.pollUpdates();`，旧 vector 的元素和帧随之销毁；原第 119 行却仍读取 `play.snapshot.lastEvent`。这是悬空引用造成的 heap-use-after-free，属于未定义行为，不是战斗事件系统已证实的逻辑缺陷。

普通 Linux Debug 构建恰好全部通过，但对该测试翻译单元使用 AddressSanitizer 后，成功复现非法读取：

```text
ERROR: AddressSanitizer: heap-use-after-free
READ of size 8
runBattleClientTests() tests/core/BattleClientTests.cpp:119
freed by: vector<BattleUpdate>::operator=(...)
runBattleClientTests() tests/core/BattleClientTests.cpp:115
```

## 2. 修改内容

- `tests/core/BattleClientTests.cpp`：在覆盖 updates 之前，按值保存 `const EventSequence last_play_event = play.snapshot.lastEvent;`，随后使用此值验证事件序号连续性。保留原有全部断言，不增加伪造事件，不改变生产代码和公共接口。
- `tests/core/ContentPlanningTests.cpp`：对两次故意推进洗牌随机流的调用使用 `static_cast<void>`，明确丢弃采样值，对应 Windows 日志的 C4834 警告。调用次数及随机流行为不变。

两处均保持原文件编码、换行风格及现有接口，仅新增中文解释注释。

## 3. 验证

实际执行环境：Linux、GCC 14.2.0、CMake 3.31.6、Ninja。因原项目要求 CMake 4.2，测试副本仅临时降低根 CMake 最低版本并设置 CTS_BUILD_GAME=OFF；原始 CMakeLists.txt 已恢复，未纳入交付。生产 Core 使用原上传源码。

| 检查 | 实际结果 |
|---|---|
| 修复前普通 Core 编译与 CTest | 通过（未定义行为未触发可见失败） |
| 修复前 BattleClientTests.cpp 单翻译单元 ASan 插桩并链接全部原 Core/测试对象 | 失败，定位 heap-use-after-free |
| 修复后 Core 测试程序重新构建 | 成功 |
| 修复后 CTest 详细模式 | 364 PASS、0 FAIL；1/1 注册测试通过 |
| 修复后同样的局部 ASan 验证 | 退出码 0；364 PASS、0 FAIL，无 ASan 报错 |
| Windows/MSVC 全量验证及 C4834 消除 | 待用户本机验证 |
| Cocos2d-x 游戏构建 | 待用户本机验证 |

注意：ASan 仅对 BattleClientTests.cpp 插桩，不能据此宣称整个 Core 已完成内存安全审计。

## 4. 接入方式

将本压缩包直接解压至 `E:\work\Cocosthespire`，允许覆盖两个测试文件。保留已有 P5B 改动；不必重新运行 apply_p5b.py 或回滚。

```powershell
cd E:\work\Cocosthespire
cmake --build build/core-vs2026 --config Debug --target cts_core_tests
ctest --test-dir build/core-vs2026 -C Debug --output-on-failure
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
git status -sb
```

全部成功后再提交 P5B、创建 PR。由于这两处测试文件基于已接入的 P5B 版本，若上传后又有本地修改，应先比较差异，避免覆盖个人新增内容。

## 5. PR 补充说明（本机验收后使用）

- 修复本地客户端回合集成测试中因更新队列重新赋值而产生的悬空引用，保留事件序号连续性及阶段、Ready、伤害和意图断言。
- 明确测试中有意丢弃的随机采样值，消除相应的 C4834 警告（以实际 MSVC 日志为准）。
- Linux Core 364 项检查全部通过，局部 ASan 复验未再出现原错误。
- Windows Core、完整游戏构建及最终合并状态以本地复验为准。
