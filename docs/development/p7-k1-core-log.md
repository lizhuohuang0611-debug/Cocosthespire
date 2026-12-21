# P7-K1：固有关键词

前置：完成并提交 P7-E1，基线仍为 `develop@041858a`。依据 B 的三角色卡牌交付单。

## 实现边界

`CardForm` 增加 `bool innate = false`。升级与普通独立设置。`BattleSystem::start` 先完成原有实例构造、每席确定性初始洗牌及 `ContentAssembly::Build`，再从已校验的卡牌形态读取固有标记。`PrioritizeOpeningCards` 稳定分区每席位抽牌堆，将固有移到 `back()` 一端。组内保留原洗牌顺序，不推进 RNG，不发布虚构抽牌事件，不改变常规补牌/额外抽牌数量。

**暂定溢出规则：** 固有牌多于可实际抽入的首手数量时，按照种子确定的原洗牌相对顺序取牌，剩余固有继续留在抽牌堆。开战钩子仍先于正常补牌，故开战额外抽牌也可取到固有；蛇戒仍额外抽 2，不额外增加正常补牌。此选择需 B/C 确认。如果目标设计要求超出首手数量的固有牌强制额外抽入，则需另行协商，不能由 B 私自修改手牌。

仅正式开场调用一次；第二轮及普通重新洗牌不再次强制排序。重开同种子得到相同首手。没有新增 wire 字段、卡牌实例字段或独立 `CardZone`。

## B 的接入

根据卡牌设计分别设置普通与升级 `CardForm::innate = true`。核对交付单所列猎手 #201、#301、#501 和浪人 #218 的实际对应形态及名称，以 B 最新设计为准；若其他形态也要求固有，按正式目录补齐。猎手 #301 进入正式稀有奖励池后应达到四张（前提 #302 已接入）。先古 #501 不属于普通角色奖励池。牌面和目录标记仍由 B 完成。

## 验收

`cts_p7_k1_tests` 使用真实房主开局和结束回合，检查普通/升级独立固有、首手数量不变、第二轮不强制抽回弃牌、固有超出首手时确定性、开战额外抽牌数量及双席独立。专项只通过公开视图观察结果，不直接断言 RNG 内部字节状态。实际构建和运行由本机验收，交付时未运行 C++ 测试。

```powershell
cmake --build build/core-vs2026 --config Debug --target cts_p7_k1_tests --parallel 8
ctest --test-dir build/core-vs2026 -C Debug -R '^cts_p7_k1_tests$' --output-on-failure --no-tests=error
cmake --build build/core-vs2026 --config Debug --parallel 8
ctest --test-dir build/core-vs2026 -C Debug --output-on-failure --no-tests=error
```
