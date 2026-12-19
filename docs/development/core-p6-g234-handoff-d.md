# 给 D：统一 G1–G4 网络契约及整局交接任务

**发送条件：A 已依次接入并运行本地全量测试。** 当前环境只验证历史 Core 与安装器，最新协议和真实 TCP 尚未全量运行。

## 最终协议 v5（两端同时重新构建）

原有消息/事件编号保持；G1 新增 EnergyGainedEvent tag15、HpHealedEvent tag16；G2 新增 TargetDomain::OwnDiscard/OwnExhaust/OwnDraw/OtherLivingPlayers，并在 ChoiceView 加 cardOptions（实际候选 CardView）；G3 增加 DamageKind::NonAttack/HpLoss/Retaliation；G4 加 EnemyView.phase 及 EnemyPhaseChangedEvent tag17。`Codec`、`WireTypes`、`ProtocolConversions` 已编写对应增量。不能混用旧 v1–4 与 v5 客户端，不要未经核对直接 static_cast。C 要区分阶段切换和真正死亡，候选牌面只用于已签发的选择，不发布真实抽牌顺序。负数状态层数合法（力量、敏捷及临时类型）。

## D 的后续任务

- 完成真实生产编解码、房主/访客快照与事件的往返回归，检查新增 enum/variant 在所有消费位置的处理。G4 公共测试是代码已写而未在当前环境运行，仍需实际 TCP 测试：第一条生命归零后原 BattleId/EntityId、轮次不变，无死亡/终局事件；第二条归零才终局。重复命令不重复阶段事件。检索不产生 CardDrawnEvent，选择快照/事件牌面匹配。
- 与 B 决定唯一房主 AdventureRun/AdventureResources 权威记录；目前 A GameState 与 D HostAdventure 的旧局外路径不能直接作为 B 完整冒险状态同步。不要另存一份可独立修改的权威永久牌组。房间入口检查点应包含实际金币、药水、牌组、遗物顺序、已见池、计数、待兑现事件、候选与 RNG；技术中止/断线从入口基线恢复，新 BattleId，旧命令失效。具体实现需要 B 当前实码及字段约定。
- 药水命令和库存未实现。先与 A/B 确认可信品种、实例或槽位+版本、成功核销、错误目标拒绝、重复请求幂等、终局提交/中止回滚；D 不自行假设字段。访客奖励/地图/商店/事件选择消息由 D 与 B/C 对齐。
- 完成两机 LAN 和游戏进程验收。收到技术停止时正确取消当前活跃冒险场次；检查无法恢复 checkpoint 的异常路径，不继续未登记开战。

实际验收：全量 CTest ___；协议往返 ___；真实 TCP ___；两机 LAN ___；局外检查点 ___。未填的项目不写为已通过。
