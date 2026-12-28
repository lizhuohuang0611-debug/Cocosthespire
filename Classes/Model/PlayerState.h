/***************************************************************************
  文件名称：PlayerState.h
  功    能：保存单个玩家的牌区、战斗资源、触发器和结算历史。
  调用关系：BattleState 按席位持有玩家，DrawSystem 与各规则系统更新对应字段。
  说    明：洗牌、效果和药水分别使用独立随机流，选择记录只在相关出牌链内有效。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_MODEL_PLAYER_STATE_H_
#define COCOSTHESPIRE_CLASSES_MODEL_PLAYER_STATE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include "Common/Ids.h"
#include <array>
#include "Battle/Systems/EventRelicRuntime.h"
#include "Battle/Systems/RoninCardRuntime.h"
#include "Model/CardPiles.h"
#include <vector>

#include "Model/StatusEffect.h"
#include "Core/Contracts/ContentProvider.h"

namespace cts::battle {

/***************************************************************************
  类型名称：CardSelectionRecord
  功    能：保存最近一组成功选择的实例编号和牌区。
  说    明：仅在当前出牌链有效，下一组选择覆盖旧记录，变牌前可单独保存旧卡面。
 ***************************************************************************/
struct CardSelectionRecord {
  CardZone source = CardZone::Hand;
  std::optional<CardZone> destination;
  std::vector<CardInstanceId> cards;
  // 若随后发生变牌，冻结选择时卡面；ID 仍指向当前实例。
  std::optional<std::vector<CardView>> viewsBeforeMutation;
};

/***************************************************************************
  类型名称：ActiveCardTrigger
  功    能：记录已安装的触发规格、来源牌、时机和触发次数。
  说    明：按安装顺序保存，绑定目标死亡后不改绑其他实体。
 ***************************************************************************/
struct ActiveCardTrigger {
  CardTriggerSpec spec;
  CardInstanceId source{};
  std::uint32_t startRound = 0;
  std::uint64_t installedAt = 0, occurrences = 0;
  EntityId boundTarget{};  // 只跟随原目标；死亡后不转移给其他实体。
  std::uint64_t lastEnemyAction = 0;
};

/***************************************************************************
  类型名称：PlayerState
  功    能：维护一个席位的可变战斗数据。
  说    明：按值保存五个牌区、资源和规则计数，存活状态从生命值推导。
 ***************************************************************************/
struct PlayerState {
  PlayerId player{};  // 冒险过程中的玩家身份。
  EntityId entity{};  // 行为及目标选择使用的战斗实体身份。
  CardPiles piles;    // 当前玩家独立的五个牌区。

  int hp = 0;
  int maxHp = 0;
  int block = 0;
  int energy = 0;

  // 轮初清盾前值；仅作本轮规则只读输入，不保留格挡本身。
  int blockBeforeTurn = 0;
  // 仅从恢复基础能量至常规抽牌开始前有效，允许有符号修正。
  std::optional<std::int64_t> normalDrawPending;

  // 表示玩家已请求结束当前回合。
  // 此时不代表回合结束结算已经执行。
  bool ready = false;

  /***************************************************************************
    函数名称：isAlive
    功    能：判断玩家是否存活。
    输入参数：无。
    返 回 值：生命值大于零时为true，否则为false。
    说    明：直接由生命值推导，避免维护额外的存活标记。
   ***************************************************************************/
  bool isAlive() const noexcept { return hp > 0; }

  // 本玩家独立的洗牌随机引擎，只在开战时按战斗种子和席位初始化。
  // 由 DrawSystem 推进；不与队友或敌人的随机决策共享。
  std::mt19937_64 shuffleRandom{};
  // 效果随机独立于洗牌及敌人决策，房主按席位派生。
  std::mt19937_64 effectRandom{};
  // 轮初将本轮记录转存为上一轮记录，整场累计值跨轮保留。
  EffectHistory roundHistory;
  EffectHistory previousRoundHistory;
  EffectHistory battleHistory;
  // 当前结算的实例与实付能量供效果读取，自动出牌时随子牌切换。
  std::optional<CardInstanceId> resolvingCard;
  std::int32_t paidEnergy = 0;
  std::vector<CardInstanceId> lastDrawn;
  std::optional<DamageReadResult> lastDamage;

  // 本实体的状态记录；由 StatusSystem 统一维护。
  StatusEffects statuses;
  // 记录出牌前的手牌位置及本次选择，供后续效果定位原实例。
  std::optional<std::size_t> resolvingHandIndex;
  std::optional<CardSelectionRecord> lastSelection;
  // 变牌前的实际抽牌卡面；新抽牌请求开始或轮次清理时复位。
  std::optional<std::vector<CardView>> lastDrawnBeforeMutation;
  int xValue = 0;
  std::uint64_t executionNumber =
      0;  // 本次执行的序号；自动打出子牌返回时恢复父序号。
  // 按牌型记录待重放次数，首张攻击和药水赋予的重放另行跟踪。
  int replayAttacks = 0, replaySkills = 0;
  bool replayFirstAttack = false;
  int potionNextCardReplays = 0;
  // 依次记录接下来三次常规抽牌后的追加张数，每次结算后向前移动一格。
  std::array<std::uint32_t, 3> potionDrawAfterNormal{};
  // 药水保留手牌的剩余轮数，回合结束时递减。
  std::uint32_t potionRetainRounds = 0;
  CharacterDefinitionId potionCharacter{};
  std::vector<PotionDefinitionId> potions;
  std::uint32_t potionCapacity = 0;
  bool canGainPotion = true;
  bool sacredBark = false;
  bool lizardTail = false;
  bool lizardTailSpent = false;
  std::mt19937_64 potionRandom{};
  EventRelicState eventRelics;
  int freeAttacks = 0, freeSkills = 0;
  // 当前出牌产生的伤害记录在出牌链结束时清空。
  std::vector<DamageReadResult> playDamage;
  std::vector<ActiveCardTrigger> triggers;
  // 以轮号标记本轮生效的规则，零表示尚未设置。
  std::uint32_t keepHandRound = 0, keepBlockRound = 0, noDrawRound = 0;
  std::uint32_t protectFocusRound = 0, doubleBlockRound = 0,
                attackBoostRound = 0;
  // 禁止卡牌提供格挡的最后一轮，包含该轮。
  std::uint32_t noCardBlockUntil = 0;
  // 斩杀收益仅由房主在真实胜利后领取一次；中止、失败均不提交。
  int earnedMaxHp = 0, nextBattleEnergy = 0, nextBattleDraw = 0,
      extraCardGroups = 0;
  int weakTargetAttackBonus = 0;
  RoninCardRuntime::State ronin;
  bool slySkills = false, returnFirstCard = false, autoPlayStrikes = false,
       corruption = false;
  std::uint32_t returnedCardRound = 0, shivPlayedRound = 0;
  int shivBonus = 0, firstShivBonus = 0, extraPoisonTicks = 0;
  int attackDexterity = 0, crueltyPercent = 0;
  bool firstCardBlock = false, bodyguard = false;
  std::uint32_t firstBlockRound = 0, colossusRound = 0;
  std::vector<EntityId> flankedEnemies;
  std::uint64_t thirdAttackExecution =
      0;  // 记录执行而非实例，同一张牌可重复结算。
  bool dragonG2Shield = false, dragonW2Shield = false, dragonSeal = false;
  int dragonEndHandGuards = 0;
  bool drawOnFirstHeavyAttack = false;
  CardClass resolvingClass = CardClass::Other;
};

}  // namespace cts::battle

#endif  // COCOSTHESPIRE_CLASSES_MODEL_PLAYER_STATE_H_
