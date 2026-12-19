/***************************************************************************
  文件名称：FakeBattleCore.h
  功    能：按 core-api.md 语义实现的权威战斗核心测试替身，供网络层测试使用。
  说    明：
    - 每个席位维护 ClientSequence（从 1 开始）、BattleId+PlayerId+CommandId 去重账本、
      HostOrder 递增与 BattleVersion/EventSequence 发布；
    - 规则简化：玩家初始能量 3，手牌按牌组顺序取前 5 张，费用为牌组下标 + 1；
      出牌需指定存活敌人目标，造成 5 点伤害；definition 77 的牌改为发布待选择；
    - 结束回合时所有存活席位 Ready 后触发一次敌人攻击（对首个存活玩家 2 点伤害）并进入下一轮；
    - 支持中途选择等待、复位选择、终局锁定、abort 停止。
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

namespace cts::test
{

inline constexpr cts::protocol::CardDefinitionId kChoiceDefinition{77};
inline constexpr int kFakeCardDamage = 5;
inline constexpr int kFakeEnemyAttack = 2;
inline constexpr int kFakeEnergyPerTurn = 3;

class FakeBattleCore : public cts::network::IBattleCore
{
public:
    explicit FakeBattleCore(int enemyMaxHp = 30);

    cts::protocol::BattleStartResult Start(const cts::protocol::BattleSetup& setup) override;
    cts::protocol::BattleUpdate Submit(cts::protocol::PlayerId authenticated,
                                       const cts::protocol::CommandEnvelope& envelope) override;
    cts::protocol::BattleSnapshot Snapshot() const override;
    cts::protocol::BattleUpdate Abort(cts::protocol::BattleId battle,
                                      cts::protocol::BattleStopReason reason) override;

    void SetEnemyMaxHp(int hp);
    int StartCount() const;
    int AbortCount() const;
    int AppliedCount() const;
    std::optional<cts::protocol::BattleId> AbortedBattle() const;

private:
    struct FakeCard
    {
        cts::protocol::CardInstanceId id{};
        cts::protocol::CardDefinitionId definition{};
        std::int32_t energyCost = 0;
    };

    struct FakePlayer
    {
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

    struct FakeEnemy
    {
        cts::protocol::EntityId entity{};
        std::int32_t hp = 0;
        std::int32_t maxHp = 0;
        std::int32_t block = 0;
    };

    struct LedgerEntry
    {
        cts::protocol::CommandEnvelope envelope;
        cts::protocol::CommandResult result;
    };

    FakePlayer* FindPlayer(cts::protocol::PlayerId id);
    FakeEnemy* FindEnemy(cts::protocol::EntityId id);
    bool AllEnemiesDead() const;
    bool AllLivingPlayersDead() const;
    bool AllAlivePlayersReady() const;
    cts::protocol::BattleSnapshot BuildSnapshot() const;
    cts::protocol::BattleResolution BuildResolution(cts::protocol::BattleOutcome outcome) const;
    std::optional<cts::protocol::BattleFrame> Emit(std::vector<cts::protocol::BattleEventData> data);
    void ApplyDamageToEnemy(FakePlayer& source, FakeEnemy& enemy, std::int32_t damage,
                            std::vector<cts::protocol::BattleEventData>& events);

    bool active_ = false;
    cts::protocol::BattleId battle_{};
    cts::protocol::BattleVersion version_ = 0;
    cts::protocol::HostOrder hostOrder_ = 0;
    cts::protocol::EventSequence eventSeq_ = 0;
    std::uint32_t round_ = 0;
    cts::protocol::BattlePhase phase_ = cts::protocol::BattlePhase::Initialization;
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

} // namespace cts::test

#endif // COCOSTHESPIRE_TESTS_NETWORK_FAKE_BATTLE_CORE_H_
