/***************************************************************************
  文件名称：FakeBattleCore.h
  功    能：提供用于网络测试的战斗核心替身。
  调用关系：DiscoveryTests、SessionIntegrationTests 引用本文件的声明，
            主要使用 BattleCore、WireTypes 中的声明。
  说    明：-每个席位维护ClientSequence（从1开始）、BattleId+PlayerId+CommandId去重账本、HostOrder递增与BattleVersion/EventSequence发布；
            -规则简化：玩家初始能量3，手牌按牌组顺序取前5张，费用为牌组下标+1；出牌需指定存活敌人目标，
            造成5点伤害；definition77的牌改为发布待选择；
            -结束回合时所有存活席位Ready后触发一次敌人攻击（对首个存活玩家2点伤害）并进入下一轮；
            -支持中途选择等待、复位选择、终局锁定、abort停止。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_TESTS_NETWORK_FAKE_BATTLE_CORE_H_
#define COCOSTHESPIRE_TESTS_NETWORK_FAKE_BATTLE_CORE_H_

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "Network/BattleCore.h"
#include "Protocol/WireTypes.h"

namespace cts::test {

inline constexpr cts::protocol::CardDefinitionId kChoiceDefinition{77};
inline constexpr int kFakeCardDamage = 5;
inline constexpr int kFakeEnemyAttack = 2;
inline constexpr int kFakeEnergyPerTurn = 3;

/***************************************************************************
  类型名称：FakeBattleCore
  功    能：提供用于网络测试的战斗核心替身。
  说    明：继承 cts::network::IBattleCore，实现 Start、Submit、Snapshot。
 ***************************************************************************/
class FakeBattleCore : public cts::network::IBattleCore {
 public:
  /***************************************************************************
    函数名称：FakeBattleCore
    功    能：初始化 FakeBattleCore 对象，接收敌人最大生命值。
    输入参数：enemyMaxHp：敌人最大生命值，默认为 30。
    返 回 值：无。
    说    明：由 FakeBattleCore 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  explicit FakeBattleCore(int enemyMaxHp = 30);

  /***************************************************************************
    函数名称：Start
    功    能：启动当前测试场景。
    输入参数：setup：本场战斗的入场配置。
    返 回 值：入场校验错误或开场更新。
    说    明：覆写基类的 Start 接口。
   ***************************************************************************/
  cts::protocol::BattleStartResult Start(
      const cts::protocol::BattleSetup& setup) override;
  /***************************************************************************
    函数名称：Submit
    功    能：向被测接口提交操作。
    输入参数：authenticated：已核验的玩家身份；envelope：包含操作、序号及所见版本的命令。
    返 回 值：本次产生的命令回执及可选状态帧。
    说    明：覆写基类的 Submit 接口。
   ***************************************************************************/
  cts::protocol::BattleUpdate Submit(
      cts::protocol::PlayerId authenticated,
      const cts::protocol::CommandEnvelope& envelope) override;
  /***************************************************************************
    函数名称：Snapshot
    功    能：获取测试中的状态快照。
    输入参数：无。
    返 回 值：当前发布状态的快照副本。
    说    明：覆写基类的 Snapshot 接口。
   ***************************************************************************/
  cts::protocol::BattleSnapshot Snapshot() const override;
  /***************************************************************************
    函数名称：Abort
    功    能：中止当前测试记录。
    输入参数：battle：战斗场次；reason：触发处理的原因。
    返 回 值：本次产生的命令回执及可选状态帧。
    说    明：覆写基类的 Abort 接口。
   ***************************************************************************/
  cts::protocol::BattleUpdate Abort(
      cts::protocol::BattleId battle,
      cts::protocol::BattleStopReason reason) override;

  /***************************************************************************
    函数名称：SetEnemyMaxHp
    功    能：设置敌人最大生命值。
    输入参数：hp：当前生命值。
    返 回 值：无。
    说    明：由 FakeBattleCore 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void SetEnemyMaxHp(int hp);
  /***************************************************************************
    函数名称：StartCount
    功    能：计算数值中的开始数量。
    输入参数：无。
    返 回 值：开始数量。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  int StartCount() const;
  /***************************************************************************
    函数名称：AbortCount
    功    能：计算数值中的中止数量。
    输入参数：无。
    返 回 值：中止数量。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  int AbortCount() const;
  /***************************************************************************
    函数名称：AppliedCount
    功    能：取得已应用数量。
    输入参数：无。
    返 回 值：已应用数量。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  int AppliedCount() const;
  /***************************************************************************
    函数名称：AbortedBattle
    功    能：已中止战斗。
    输入参数：无。
    返 回 值：战斗场次，未取得结果时为空。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  std::optional<cts::protocol::BattleId> AbortedBattle() const;

 private:
  /***************************************************************************
    类型名称：FakeCard
    功    能：保存模拟牌相关的编号、定义、能量费用。
    说    明：包含 id、definition、energyCost 字段。
   ***************************************************************************/
  struct FakeCard {
    cts::protocol::CardInstanceId id{};
    cts::protocol::CardDefinitionId definition{};
    std::int32_t energyCost = 0;
  };

  /***************************************************************************
    类型名称：FakePlayer
    功    能：保存模拟玩家相关的编号、实体、生命值。
    说    明：包含 id、entity、hp、maxHp、block 等字段。
   ***************************************************************************/
  struct FakePlayer {
    cts::protocol::PlayerId id{};
    cts::protocol::EntityId entity{};
    std::int32_t hp = 0;
    std::int32_t maxHp = 0;
    std::int32_t block = 0;
    std::int32_t energy = 0;
    bool ready = false;
    std::vector<FakeCard> hand;
    std::uint32_t drawCount = 0;
    std::uint32_t discardCount = 0;
    std::uint32_t exhaustCount = 0;
  };

  /***************************************************************************
    类型名称：FakeEnemy
    功    能：保存模拟敌人相关的实体、生命值、最大生命值。
    说    明：包含 entity、hp、maxHp、block 字段。
   ***************************************************************************/
  struct FakeEnemy {
    cts::protocol::EntityId entity{};
    std::int32_t hp = 0;
    std::int32_t maxHp = 0;
    std::int32_t block = 0;
  };

  /***************************************************************************
    类型名称：LedgerEntry
    功    能：保存台账条目相关的命令封装、结果。
    说    明：包含 envelope、result 字段。
   ***************************************************************************/
  struct LedgerEntry {
    cts::protocol::CommandEnvelope envelope;
    cts::protocol::CommandResult result;
  };

  /***************************************************************************
    函数名称：FindPlayer
    功    能：计算模拟玩家中的查找玩家。
    输入参数：id：玩家身份。
    返 回 值：模拟玩家指针。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  FakePlayer* FindPlayer(cts::protocol::PlayerId id);
  /***************************************************************************
    函数名称：FindEnemy
    功    能：计算模拟敌人中的查找敌人。
    输入参数：id：实体编号。
    返 回 值：模拟敌人指针。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  FakeEnemy* FindEnemy(cts::protocol::EntityId id);
  /***************************************************************************
    函数名称：AllEnemiesDead
    功    能：全部敌人死亡。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  bool AllEnemiesDead() const;
  /***************************************************************************
    函数名称：AllLivingPlayersDead
    功    能：全部存活玩家死亡。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  bool AllLivingPlayersDead() const;
  /***************************************************************************
    函数名称：AllAlivePlayersReady
    功    能：全部存活玩家准备状态。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  bool AllAlivePlayersReady() const;
  /***************************************************************************
    函数名称：BuildSnapshot
    功    能：计算战斗快照中的构造快照。
    输入参数：无。
    返 回 值：当前发布状态的快照副本。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  cts::protocol::BattleSnapshot BuildSnapshot() const;
  /***************************************************************************
    函数名称：BuildResolution
    功    能：计算战斗结算中的构造结算。
    输入参数：outcome：战斗胜负。
    返 回 值：战斗结算。
    说    明：查询 FakeBattleCore 当前保存的数据。
   ***************************************************************************/
  cts::protocol::BattleResolution BuildResolution(
      cts::protocol::BattleOutcome outcome) const;
  /***************************************************************************
    函数名称：Emit
    功    能：获取发出信息。
    输入参数：data：待处理的数据。
    返 回 值：战斗帧，未取得结果时为空。
    说    明：由 FakeBattleCore 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  std::optional<cts::protocol::BattleFrame> Emit(
      std::vector<cts::protocol::BattleEventData> data);
  /***************************************************************************
    函数名称：ApplyDamageToEnemy
    功    能：应用伤害转为敌人。
    输入参数：source：操作来源；enemy：当前敌人，通过引用传入；damage：本次伤害；
              events：本次发布的事件列表。
    返 回 值：无。
    说    明：由 FakeBattleCore 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void ApplyDamageToEnemy(FakePlayer& source, FakeEnemy& enemy,
                          std::int32_t damage,
                          std::vector<cts::protocol::BattleEventData>& events);

  bool active_ = false;
  cts::protocol::BattleId battle_{};
  cts::protocol::BattleVersion version_ = 0;
  cts::protocol::HostOrder hostOrder_ = 0;
  cts::protocol::EventSequence eventSeq_ = 0;
  std::uint32_t round_ = 0;
  cts::protocol::BattlePhase phase_ =
      cts::protocol::BattlePhase::Initialization;
  std::optional<cts::protocol::BattleOutcome> outcome_;
  std::vector<FakePlayer> players_;
  std::vector<FakeEnemy> enemies_;
  std::map<std::uint64_t, cts::protocol::ClientSequence> nextSequence_;
  std::map<std::pair<std::uint64_t, std::uint64_t>, LedgerEntry> ledger_;
  std::optional<cts::protocol::ChoiceView> pendingChoice_;
  std::uint64_t choiceCounter_ = 0;
  std::uint64_t cardCounter_ = 1000;
  int enemyMaxHp_ = 30;
  int startCount_ = 0;
  int abortCount_ = 0;
  int appliedCount_ = 0;
  std::optional<cts::protocol::BattleId> abortedBattle_;
};

}  // namespace cts::test

#endif  // COCOSTHESPIRE_TESTS_NETWORK_FAKE_BATTLE_CORE_H_
