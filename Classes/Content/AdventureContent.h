/***************************************************************************
  文件名称：AdventureContent.h
  功    能：声明用于装配冒险遭遇并将战斗结果交回房间流程的接口和数据类型。
  调用关系：BossTestConfig、AdventureRun、AdventureContentTests 引用本文件的声明，
            主要使用 BattleContent、EventRun、Monsters 中的声明。
  说    明：具体实现位于 AdventureContent.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURECONTENT_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURECONTENT_H_

#if defined(CTS_CONTENT_HAS_P5B)
#include <map>
#include <optional>
#include <variant>

#include "Content/BattleContent.h"
#include "Content/Events/EventRun.h"
#include "Content/Monsters.h"
#include "Content/Relics/BossRewards.h"
#include "Core/Contracts/BattleSystem.h"
#include "Core/Contracts/GameState.h"

namespace cts::content {

/***************************************************************************
  类型名称：DragonEncounter
  功    能：标识最终巨龙遭遇。
  说    明：房间流程提供已确定的遭遇，冒险内容层据此装配战斗。
 ***************************************************************************/
struct DragonEncounter {};
/***************************************************************************
  类型名称：BattleEncounter
  功    能：为战斗遭遇定义类型别名。
  说    明：通过 variant 保存一个分支，调用方按实际类型访问。
 ***************************************************************************/
using BattleEncounter =
    std::variant<EncounterGroup, StageBoss, DragonEncounter>;

/***************************************************************************
  类型名称：BattleSettlement
  功    能：记录房间战斗的结算结果。
  说    明：胜负与燃烧鲜血的治疗量分别提供，供冒险流程写回。
 ***************************************************************************/
struct BattleSettlement {
  battle::BattleOutcome outcome;
  // 仅报告战后应恢复的数值，不改写终局快照或假装已经恢复。
  std::map<battle::PlayerId, int> burningBloodHealing;
};

/***************************************************************************
  类型名称：RewardMode
  功    能：区分奖励模式的取值。
  说    明：取值包括 RequireFull、AllowShortfallForTesting。
 ***************************************************************************/
enum class RewardMode { RequireFull, AllowShortfallForTesting };
/***************************************************************************
  类型名称：RewardOptions
  功    能：配置奖励牌的抽取条件。
  说    明：按稀有度和形态筛选，候选不足时由抽取模式决定处理方式。
 ***************************************************************************/
struct RewardOptions {
  // 普通/精英战由上层决定品质及是否升级。阶段 Boss 固定为未升级稀有牌。
  Rarity rarity = Rarity::Common;
  bool upgraded = false;
  RewardMode mode = RewardMode::RequireFull;
  const BossRewards* bossHistory =
      nullptr;                // 本席位已有的阶段奖励记录（如破碎金冠）。
  bool questionCard = false;  // 问号牌在破碎金冠调整后另加一个候选。
  bool brokenCrown = false;
};

/***************************************************************************
  类型名称：AdventureCardOffer
  功    能：跟踪一组卡牌奖励的选择进度。
  说    明：比较实际候选与要求数量判断缺额，结算时记录所选条目。
 ***************************************************************************/
struct AdventureCardOffer {
  std::vector<battle::DeckEntry> choices;
  std::size_t required = 3;
  bool resolved = false;
  std::optional<std::size_t> selected;
  /***************************************************************************
    函数名称：HasShortfall
    功    能：检查是否存在缺额。
    输入参数：无。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：以 choices.size() < required 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool HasShortfall() const { return choices.size() < required; }
};

// 房主每局持有一份。game 和 core 使用 BattleContent() 初始化，生命周期须覆盖本对象。
// 只缓存本场身份和候选；永久 HP、牌组及已提交席位由 GameState 校验和写回。
/***************************************************************************
  类型名称：AdventureContent
  功    能：装配冒险遭遇并将战斗结果交回房间流程。
  说    明：普通房间与事件战斗分别建立入场配置，结算时关联原房间。
 ***************************************************************************/
class AdventureContent {
 public:
  /***************************************************************************
    函数名称：AdventureContent
    功    能：装配冒险遭遇并将战斗结果交回房间流程。
    输入参数：game：游戏；core：执行战斗规则的核心对象；
              enemyHitsAllPlayers：是否让敌方攻击面向所有玩家，默认为 false。
    返 回 值：无。
    说    明：普通房间与事件战斗分别建立入场配置，结算时关联原房间。
   ***************************************************************************/
  AdventureContent(battle::GameState& game, battle::BattleSystem& core,
                   bool enemyHitsAllPlayers = false)
      : game_(game), core_(core), enemyHitsAllPlayers_(enemyHitsAllPlayers) {}
  /***************************************************************************
    函数名称：AdventureContent
    功    能：装配冒险遭遇并将战斗结果交回房间流程。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无。
    说    明：普通房间与事件战斗分别建立入场配置，结算时关联原房间。
   ***************************************************************************/
  AdventureContent(const AdventureContent&) = delete;
  /***************************************************************************
    函数名称：operator=
    功    能：禁止复制赋值 AdventureContent 对象。
    输入参数：未命名参数：用于声明被禁止的复制操作的同类对象。
    返 回 值：无，调用在编译期被禁止。
    说    明：通过 delete 禁止调用此特殊成员函数。
   ***************************************************************************/
  AdventureContent& operator=(const AdventureContent&) = delete;

  // started 只在首帧成功时返回交给核心的实际配置；开战失败时清空。
  /***************************************************************************
    函数名称：Start
    功    能：根据遭遇类型装配并启动战斗。
    输入参数：id：本次战斗的场次编号；seed：用于复现随机序列的种子；encounter：遭遇配置；
              started：用于接收实际开场配置的可选输出指针，默认为 nullptr。
    返 回 值：配置错误或开场更新。
    说    明：根据参战人数选择敌人定义，按需通过 started 返回实际配置。
   ***************************************************************************/
  battle::BattleStartResult Start(
      battle::BattleId id, std::uint64_t seed, BattleEncounter encounter,
      std::optional<battle::BattleSetup>* started = nullptr);
  // 选项战斗与普通战斗共用实际核心。先 Finish，领取正常战利品后再 CloseEvent。
  /***************************************************************************
    函数名称：StartEvent
    功    能：根据事件房间的状态启动战斗。
    输入参数：events：当前事件房间的流程状态；id：本次战斗的场次编号；seed：用于复现随机序列的种子；
              started：用于接收实际开场配置的可选输出指针，默认为 nullptr。
    返 回 值：配置错误或开场更新。
    说    明：先核对事件席位与当前玩家，按事件规则选择遭遇。
   ***************************************************************************/
  battle::BattleStartResult StartEvent(
      EventRun& events, battle::BattleId id, std::uint64_t seed,
      std::optional<battle::BattleSetup>* started = nullptr);
  /***************************************************************************
    函数名称：Finish
    功    能：读取终局并结算本场遭遇。
    输入参数：无。
    返 回 值：结算结果，没有匹配的终局时为空。
    说    明：先核对场次及胜负，再计算相应的席位收益。
   ***************************************************************************/
  std::optional<BattleSettlement> Finish();
  /***************************************************************************
    函数名称：CloseEvent
    功    能：关闭事件。
    输入参数：events：当前事件房间的流程状态。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureContent 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool CloseEvent(EventRun& events);
  /***************************************************************************
    函数名称：Cancel
    功    能：取消当前未结束的普通战斗。
    输入参数：id：本次战斗的场次编号；update：本次处理产生的战斗更新，默认为 nullptr。
    返 回 值：取消成功时为 true，否则为 false。
    说    明：排除事件战斗和已有终局的场次，按需写出停止更新。
   ***************************************************************************/
  bool Cancel(battle::BattleId id, battle::BattleUpdate* update = nullptr);
  /***************************************************************************
    函数名称：CancelEvent
    功    能：取消与事件房间关联的战斗。
    输入参数：events：当前事件房间的流程状态；id：本次战斗的场次编号；update：本次处理产生的战斗更新，
              默认为 nullptr。
    返 回 值：取消成功时为 true，否则为 false。
    说    明：核对事件、场次及终局状态，按需写出停止更新。
   ***************************************************************************/
  bool CancelEvent(EventRun& events, battle::BattleId id,
                   battle::BattleUpdate* update = nullptr);

  // 第 0 组为原战后选牌，其余为斩杀追加组。每席每组最多生成一次。
  // 严格模式候选不足返回空指针且不消耗随机数；已解决记录保留至下一场成功开战。
  /***************************************************************************
    函数名称：PendingCardRewardGroup
    功    能：取得待处理牌奖励分组。
    输入参数：player：玩家身份。
    返 回 值：数量，未取得结果时为空。
    说    明：查询 AdventureContent 当前保存的数据。
   ***************************************************************************/
  std::optional<std::size_t> PendingCardRewardGroup(
      battle::PlayerId player) const;
  /***************************************************************************
    函数名称：OpenCards
    功    能：计算冒险牌候选奖励中的打开卡牌。
    输入参数：id：本次战斗的场次编号；player：玩家身份；random：用于候选抽取的随机源；
              options：本次操作的可选设置，默认为 {}。
    返 回 值：冒险牌候选奖励指针。
    说    明：由 AdventureContent 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  const AdventureCardOffer* OpenCards(battle::BattleId id,
                                      battle::PlayerId player,
                                      battle::DecisionRandom& random,
                                      RewardOptions options = {});
  /***************************************************************************
    函数名称：OpenCards
    功    能：计算冒险牌候选奖励中的打开卡牌。
    输入参数：id：本次战斗的场次编号；player：玩家身份；group：当前处理的组号；
              random：用于候选抽取的随机源；options：本次操作的可选设置，默认为 {}。
    返 回 值：冒险牌候选奖励指针。
    说    明：由 AdventureContent 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  const AdventureCardOffer* OpenCards(battle::BattleId id,
                                      battle::PlayerId player,
                                      std::size_t group,
                                      battle::DecisionRandom& random,
                                      RewardOptions options = {});
  // 严格模式检测到缺额后，该席位仍可显式传 nullopt 跳过，不自动消耗选择权。
  /***************************************************************************
    函数名称：ChooseCard
    功    能：选择牌。
    输入参数：id：本次战斗的场次编号；player：玩家身份；index：目标索引。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureContent 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ChooseCard(battle::BattleId id, battle::PlayerId player,
                  std::optional<std::size_t> index);
  /***************************************************************************
    函数名称：ChooseCard
    功    能：选择牌。
    输入参数：id：本次战斗的场次编号；player：玩家身份；group：当前处理的组号；index：目标索引。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 AdventureContent 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ChooseCard(battle::BattleId id, battle::PlayerId player,
                  std::size_t group, std::optional<std::size_t> index);

 private:
  /***************************************************************************
    类型名称：RewardGroup
    功    能：保存一组待结算的卡牌奖励。
    说    明：缺额标记说明实际候选是否少于要求数量。
   ***************************************************************************/
  struct RewardGroup {
    std::optional<AdventureCardOffer> offer;
    bool shortfall = false;
  };
  /***************************************************************************
    类型名称：SeatReward
    功    能：记录单个席位的奖励牌池和分组。
    说    明：各组独立处理选择，候选来源按席位确定。
   ***************************************************************************/
  struct SeatReward {
    CardPool pool;
    std::vector<RewardGroup> groups;
  };
  /***************************************************************************
    类型名称：EventBinding
    功    能：关联事件与其触发的战斗。
    说    明：用场次编号定位对应事件，保留指定遭遇信息供结算使用。
   ***************************************************************************/
  struct EventBinding {
    battle::BattleId battle;
    EventId event;
    bool specified;
  };
  std::optional<EventBinding> event_;
  /***************************************************************************
    函数名称：RewardsComplete
    功    能：奖励完成。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 AdventureContent 当前保存的数据。
   ***************************************************************************/
  bool RewardsComplete() const;
  /***************************************************************************
    函数名称：Matches
    功    能：匹配。
    输入参数：events：当前事件房间的流程状态。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：查询 AdventureContent 当前保存的数据。
   ***************************************************************************/
  bool Matches(const EventRun& events) const;
  /***************************************************************************
    函数名称：StartLineup
    功    能：计算入场结果中的开始阵容。
    输入参数：id：本次战斗的场次编号；seed：用于复现随机序列的种子；lineup：阵容；boss：当前首领；
              scaling：缩放；started：用于接收实际开场配置的可选输出指针。
    返 回 值：入场校验错误或开场更新。
    说    明：查询 AdventureContent 当前保存的数据。
   ***************************************************************************/
  battle::BattleStartResult StartLineup(
      battle::BattleId id, std::uint64_t seed, const EnemyLineup& lineup,
      std::optional<StageBoss> boss, battle::EnemyScalingProfile scaling,
      std::optional<battle::BattleSetup>* started);
  battle::GameState& game_;
  battle::BattleSystem& core_;
  std::optional<battle::BattleId> active_;
  std::optional<battle::BattleId> victory_;
  std::optional<StageBoss> boss_;
  bool finalBattle_ = false;
  bool enemyHitsAllPlayers_ = false;
  std::map<battle::PlayerId, SeatReward> rewards_;
};

}  // namespace cts::content
#endif
#endif  // COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURECONTENT_H_
