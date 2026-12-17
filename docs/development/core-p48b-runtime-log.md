# P4.8B 开发日志：自定义内容规则与运行时效果

## 1. 本次目标与验收状态

P4.8A 已经让 B 可以通过 ContentRegistry 提供静态卡牌、角色、遗物和敌人计划。根据用户更新的 P4.8A PR 文案，本地 MSVC、CTest、完整游戏和正式内容库联调均已通过。P4.8B 解决另一类内容：效果数值或分支必须根据执行时的真实状态决定。例如“获得当前格挡值那么多的格挡”，或者“按目标格挡计算攻击伤害”。这类规则不能在静态 CardDefinition 中直接写一个固定数值。

本阶段按 core-api.md 的 EffectReadView、IContentRule、CustomEffectSpec 契约接入玩家出牌和四类角色/遗物钩子。不提前调用 evaluate，不允许 B 写入 BattleState，不给 B 传 ActionContext；规则只返回 PrimitiveEffectSpec，再由 A 的既有 EffectResolver 转换行为。选择、挂起恢复、敌人自定义计划、群体绑定和自定义规则的意图预览另行处理。

本次实际开发分支读取仍返回 404。编译验证使用上阶段 P48 参考工程，旧 P1 出牌、执行器和部分模型是重建依赖；为检验补丁真实结构，将参考 PlayCardSystem 的内联实现移到 cpp，补全参考工程中的 CustomEffectSpec 和 BattleViewStamp。新增规则源码和测试均为本包真实文件。GCC C++17 严格警告及 UBSan 检查通过，56 项旧检查及 17 项新增检查共 73 项 PASS；并非真实 Windows 全量回归。

## 2. 文件及责任划分

| 文件 | 变更 | 职责 |
|---|---|---|
| RuntimeEffectSystem.h/.cpp | 新增 | 静态准备、运行时视图、CustomRuleAction、派生基础效果检查 |
| PlayCardSystem.h/.cpp | 增量修改 | 追加可选 registry 参数，改用运行时准备入口，保留 P1 完整出牌链 |
| TurnManager.h/.cpp | 增量修改 | TurnConfig 保存可信 registry，传递给 PlayCardSystem |
| HookSystem.h/.cpp | 增量修改 | RegisteredHook 保存 registry，统一预检及运行时解析 |
| ContentAssembly.cpp | 增量修改 | 开场验证规则引用，自动为卡牌及角色/遗物登记内容库 |
| Common/Ids.h、ContentProvider.h、ContentTypes.h | 仅必要时修改 | 如果 CustomEffectSpec 仍为空占位，补齐 rule 与 arguments；避免重复定义 ContentRuleId |
| RuntimeEffectTests.cpp | 新增 | 17 项检查 |
| Core / tests CMakeLists、TestMain | 增量修改 | 注册源码和测试，保留旧测试 |

源码使用 C++17、中文结构化文件/类/函数注释；保留旧公有类型及字段命名。接入工具读取你本地的已有文件再生成新版本，不需要逐个手工替换。此工具不是游戏运行时依赖。代码为项目独立实现，不复制游戏源码。

## 3. 为什么不能在出牌前直接调用 evaluate？

假设 A 当前有 2 格挡，卡牌费用 1，效果如下：先获得 3 格挡，再获得等于当前格挡值的格挡。如果在出牌前求值，自定义规则读到的是 2，最终得到 7 格挡；如果在真正执行该效果时求值，则先变成 5，之后再加 5，最终得到 10。显然后者才满足定义。

`RuntimeEffectSystem::Resolve` 只验证静态内容是否可准备：已实现的基础效果通过原 EffectResolver；CustomEffectSpec 要求 registry 非空、rule ID 存在、参数数量在上限内，创建 CustomRuleAction，不调用 evaluate。这样未知规则仍能在 P1 扣费前被拒绝，但运行时输出必须等执行时才能校验。

```
TurnManager::TryPlay
  -> PlayCardSystem::TryPlay(..., registry)
      -> RuntimeEffectSystem::Resolve（准备，不求值）
      -> PlayCardAction（扣费、Hand→Resolving）
         ├─ GainBlockAction(3)
         ├─ CustomRuleAction
         │   ├─ BuildReadView（此时格挡为5）
         │   ├─ IContentRule::evaluate（返回基础规格）
         │   └─ GainBlockAction(5)
         └─ FinishPlayCardAction
      -> CardResolved Hook（现有 P4 同步第二根链）
      -> 意图刷新与 Ready 门槛
```

这一实现刻意不改 ActionExecutor。自定义动作通过 scheduleFollowUp 登记其全部子动作，P0.3 的依赖计划栈保证子链结束后才执行下一项卡牌效果或收尾。所有状态修改依然通过原动作完成。`RuntimeEffectSystem` 是 EffectResolver 的组合入口，不重新实现格挡、状态、伤害、抽牌逻辑。

## 4. 只读 EffectReadView

公共接口在 P4.8A 已补齐。本次实际构造它：

| 字段 | 来源 |
|---|---|
| stamp | 权威 BattleState 当前标记 |
| phase | 实时 BattlePhase |
| actor | 当前施放者实体 ID |
| hook | 卡牌为 nullopt；遗物或角色规则为实际 HookPoint |
| targets | 已通过 P1 入口校验的命令目标，保持顺序 |
| combatants | 按玩家席位再敌人站位复制 HP、最大 HP、格挡、状态 |
| ownHand | 仅施放者自己的当前手牌，读取真实实例及升级形态费用 |

视图是值对象，不借出真实 HP 字段地址或容器引用。自定义规则只能通过其 const 引用读取。敌方状态与队友公开战斗属性可读，但不暴露队友手牌、抽牌堆顺序或随机引擎。由于当前正在使用的牌已经移到 Resolving，所以它不在 ownHand 中；CardResolved 规则则在普通收尾之后运行。费用目前取静态普通/升级形态，尚未实现临时费用修正。视图不是最终对 C/D 的公开快照，不能直接序列化当作网络协议。

注意 C++ const 不是安全沙箱。B 是团队内受信任代码，应遵守纯规则约定，不保存视图引用、不直接访问全局状态、不使用非确定性外部输入、不阻塞、不抛异常。核心只能校验返回规格及捕获 C++ 异常，不能阻止任意恶意 native 代码。

## 5. B 如何提供一条自定义规则？

示例：根据当前格挡获得额外格挡。

```cpp
class DoubleBlockRule final : public IContentRule {
 public:
  std::vector<PrimitiveEffectSpec> evaluate(
      const EffectReadView& view,
      const std::vector<std::int32_t>& arguments) const override {
    (void)arguments;
    for (const auto& entity : view.combatants) {
      if (entity.id == view.actor) {
        return {{TargetBinding::Actor, GainBlockSpec{entity.block}}};
      }
    }
    return {};
  }
};
```

B 需要在自己的 ContentRegistry::findRule 中按约定 ContentRuleId 返回该对象地址，保证对象在整场战斗及所有行为完成前有效。假设团队分配规则 ID 101（只是示例，不自动占用正式编号）：

```cpp
card.base.effects = {
    PrimitiveEffectSpec{TargetBinding::Actor, GainBlockSpec{3}},
    CustomEffectSpec{ContentRuleId{101}, {}}};
```

规则接口的 arguments 是 int32_t 列表，供 B 解释成自己的参数协议。例如同一规则可以接受不同倍率。A 当前只能验证参数列表上限及规则引用是否存在；参数的具体业务语义由 B 的 evaluate 负责。若 B 返回空列表，就是一个合法的无效果分支。返回基础规格而非 EffectSpec 意味着规则不能直接返回另一条 CustomEffectSpec，从类型层阻止直接递归展开。

## 6. 静态拒绝与运行时故障不是一回事

| 时机 | 错误例子 | 结果 |
|---|---|---|
| 开场装配或出牌预检查 | 未知 rule ID、无 registry、参数超过 128 项 | InvalidContent / 装配失败，扣费前拒绝 |
| 实际执行时 | registry 查询或 evaluate 抛出异常 | InvalidEffect，执行器停止 |
| 实际执行时 | 返回负数格挡、未知状态、非法绑定、选择规格 | 整批派生列表拒绝，不登记其中任何动作 |
| 实际执行时 | 超过 128 个派生规格 | InvalidEffect |
| 实际执行时 | 战斗已关闭 | 正常取消，不调用 evaluate |
| 实际执行时 | 所属实体死亡 | 正常跳过 |

整批派生规格校验成功才登记 follow-ups。例如返回 [获得5格挡, 获得-1格挡]，第一项也不会执行。但这不是整条出牌的事务回滚：如果此前已经扣费并执行了另一项独立效果，运行时故障不会撤销它。原 P1 的故障停止机制仍适用。运行时整数溢出等故障也仍由实际行为检查，不保证一批合法规格在任何未来状态均可执行。

128 的规模上限是本次选择的内部保护，不是原团队公共契约；它限制的是返回后可调度的行为规模，不是 native 插件实际运行时的 CPU/内存上限。执行器仍有自己原来的步数限制。

## 7. Hook 接入与安全边界

ContentAssembly 将 `&registry` 写入 TurnConfig，同时将相同地址保存在各条 RegisteredHook 中。这样钩子不依赖全局注册表，也不会将另一个战斗的上下文混入本场。原直接构造 TurnConfig 和 RegisteredHook 的测试仍可省略末尾 registry 字段，基础效果行为不变。

HookSystem 在注册预检查及 RunHookAction 运行时通过统一 RuntimeEffectSystem 准备效果。自定义钩子在 evaluate 时得到真实 hook，例如 TurnStarting。P4 规定的安全钩子白名单继续有效：只能返回 Actor 的 GainBlock、DrawCards、ApplyStatus；不能通过自定义规则绕过 PayHp、DealDamage、选择及跨实体限制。原因是整根链取消机制尚不能安全表达钩子所属者死亡后局部跳过并继续其他席位。

举例：遗物 CardResolved 先获得 3 格挡，再由自定义规则读取当前格挡，后者看到前一项已结算的值。HookSystem 原有优先级和固定顺序不变。CardResolved 仍在 P4 的第二条同步根链中，不与原出牌链共享暂停恢复或步数预算。

## 8. 对 P5 和 P4.8.6 的影响

这次不修改 EnemyPlanning 的规格解析及意图预览，所以敌人计划仍然仅支持 P4.8A 基础组合效果。群体命令目标、ChoiceTargets、RequestChoiceSpec、MoveChosenCardsSpec 尚未开放。复杂选择不是简单增加一条 EffectResolver 分派：需要等待结果类型、请求 ID、挂起 current_ 行为和未执行计划、合法回应验证、跨暂停重新查找对象、出牌收尾及 CardResolved 的统一恢复边界，并让 TurnManager/BattleSystem 在恢复后继续命令链。因为未取得实际 ActionExecutor 与 PlayCardSystem 源码，不用重建替身盲覆盖正式执行器。

下一阶段建议先完成 P4.8.6 的选择与恢复，再实现 P5 BattleSystem 开战装配、公共命令、快照事件、去重和胜利复活。当前规则通道已经使 B 能实现基于实时状态的条件效果及玩家钩子，无需新增一张卡一个 Action 子类。

## 9. 测试与本地验收

新增 17 项检查：

1. 静态准备不调用 evaluate；2. 实际先前效果对规则可见；3. 视图排除结算牌和队友手牌，升级费用正确；4. 普通收尾及队友隔离；5. 未知后续规则在扣费前拒绝；6. 无可信注册表拒绝；7. 过量参数拒绝；8. 无效尾部使整批派生规格不执行；9. 内容异常转换故障；10. 钩子不可绕过自伤限制；11. 派生数量上限；12. 空效果合法；13. 终局不调用规则；14. 装配只登记不求值；15. 遗物开战钩子读取真实时机；16. TurnManager 出牌和 CardResolved 两条路径共享可信内容库；17. 命令目标读取与真实伤害规则复用。

参考验证 73 项 PASS，详见 verification/reference-test.txt；当前没有真实 MSVC 或正式 B 内容库测试结果。接入工具另验证 dry-run、重复应用、冲突保护及空占位契约补全（见 verification/integration-test.txt）。

在 feature/a-core 保存既有改动并同步 develop 后，解压增量包，在解压目录运行：

```powershell
python apply_p48b.py --repo "E:\work\Cocosthespire" --test
```

脚本预检全部目标文件、匹配已有 P1/P48A 结构，备份旧文件后写入，自动注册构建及测试，执行原 Core 构建和 CTest。若已有文件结构与预期不同，预检停止且不写文件；如测试失败则保留改动和备份供诊断。可以先使用 --dry-run，不需要手动编辑代码。若出现无法定位的错误，请提供具体报错与对应实际源码，避免直接覆盖团队文件。Core 通过后再构建完整游戏：

```powershell
cmake --build build/win32-vs2026 --config Debug --target CocosTheSpire --parallel 8
```

检查 Git diff 后暂存本次相关文件，提交并推送：

```powershell
git status -sb
git diff --stat
git add Classes/Battle Classes/Core Classes/Common tests/core docs/development/core-p48b-runtime-log.md docs/development/core-p48b-pr.md
git diff --cached
git commit -m "feat(core): evaluate custom content rules at runtime"
git push
```

PR：base develop、compare feature/a-core。建议本地通过且 B 核对规则 ID 与生命周期后再合并。PR 文案见同目录，实际结果由本地填写。本阶段只完成 P4.8.5 的玩家卡牌及钩子子集，不能将 P4.8.6 或整个 P5 标为完成。
