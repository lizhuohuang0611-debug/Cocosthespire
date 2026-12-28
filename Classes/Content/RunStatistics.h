/***************************************************************************
  文件名称：RunStatistics.h
  功    能：汇总冒险统计并编解码战报数据。
  调用关系：RunHistory、AdventureRun、AdventureSave 引用本文件的声明，
            主要使用 StageMap、BattleProtocol 中的声明。
  说    明：具体实现位于 RunStatistics.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_RUNSTATISTICS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_RUNSTATISTICS_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Content/Maps/StageMap.h"
#include "Core/Contracts/BattleProtocol.h"

namespace cts::content {

/***************************************************************************
  类型名称：Contribution
  功    能：保存贡献相关的伤害、敌人格挡、格挡。
  说    明：包含 damage、enemyBlock、block、taken、healing 等字段。
 ***************************************************************************/
struct Contribution {
  std::uint64_t damage = 0;      // 对敌实际扣血，不含破盾。
  std::uint64_t enemyBlock = 0;  // 本席伤害吸收的敌方格挡，不含自然清盾。
  std::uint64_t block = 0;       // 由本席格挡实际吸收的伤害。
  std::uint64_t taken = 0;       // 实际损失的生命（包含自身效果）。
  std::uint64_t healing = 0;     // 战斗事件记录的实收治疗，不含复活。
  std::uint64_t plays = 0;       // 实际执行次数，含自动出牌与重放。
  std::uint64_t downs = 0;
  std::uint64_t allyPrevented =
      0;  // 施加给敌人的虚弱/降力为另一席减少的格挡前伤害。
  std::uint64_t allyBonus = 0;  // 为另一席提供力量增加的格挡前伤害。
};

/***************************************************************************
  类型名称：CardUsage
  功    能：保存卡牌使用记录相关的牌、出牌。
  说    明：包含 card、plays 字段。
 ***************************************************************************/
struct CardUsage {
  battle::DeckEntry card{};
  std::uint64_t plays = 0;
};

/***************************************************************************
  类型名称：SeatStatistics
  功    能：保存席位统计相关的玩家、角色、总计。
  说    明：包含 player、character、totals、cards、deck 字段。
 ***************************************************************************/
struct SeatStatistics {
  battle::PlayerId player{};
  battle::CharacterDefinitionId character{};
  Contribution totals{};
  std::vector<CardUsage> cards;
  std::vector<battle::DeckEntry> deck;
};

/***************************************************************************
  类型名称：FightStatistics
  功    能：保存战斗统计相关的编号、章节、楼层。
  说    明：包含 id、stage、floor、room、rounds 等字段。
 ***************************************************************************/
struct FightStatistics {
  battle::BattleId id{};
  int stage = 0;
  int floor = 0;
  RoomType room = RoomType::Monster;
  std::uint32_t rounds = 0;
  std::optional<battle::BattleOutcome> outcome;
  std::uint64_t unattributed = 0;
  std::vector<Contribution> seats;  // 与 RunStatistics::seats 顺序对应。
  std::uint64_t replayAttempt = 0;  // 本地录像的尝试键；0 表示无录像引用。
  bool abandoned = false;           // 战斗未出现胜负，本局已主动放弃。
};

/***************************************************************************
  类型名称：RunStatistics
  功    能：汇总冒险统计并编解码战报数据。
  说    明：包含 id、startedAt、seed、partial、allyPartial 等字段。
 ***************************************************************************/
struct RunStatistics {
  std::string id;               // 独立于地图种子；用于本地去重。
  std::uint64_t startedAt = 0;  // Unix 秒。
  std::uint64_t seed = 0;
  bool partial = false;      // 旧档恢复，无更早明细。
  bool allyPartial = false;  // 早于协助统计的存档或历史记录。
  bool assisted = false;     // 使用了调试修改；不进入正式历史。
  std::optional<battle::BattleOutcome> outcome;
  std::uint64_t unattributed = 0;
  std::vector<SeatStatistics> seats;
  std::vector<FightStatistics> fights;
  std::optional<FightStatistics> active;  // 只读实时投影，不能写进稳定检查点。
  bool abandoned = false;                 // 主动放弃，不是胜利或战败。
};

/***************************************************************************
  函数名称：IsTerminalRun
  功    能：判断是否终局执行。
  输入参数：run：所属的整局冒险统计。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 run.outcome.has_value() || run.abandoned 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
inline bool IsTerminalRun(const RunStatistics& run) noexcept {
  return run.outcome.has_value() || run.abandoned;
}

/***************************************************************************
  函数名称：IsArchivedFight
  功    能：判断是否已归档战斗。
  输入参数：fight：关联的战斗记录。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：以 fight.outcome.has_value() || fight.abandoned 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
inline bool IsArchivedFight(const FightStatistics& fight) noexcept {
  return fight.outcome.has_value() || fight.abandoned;
}

inline constexpr std::size_t kMaxStatisticsFights = 128;
inline constexpr std::size_t kMaxStatisticsCards = 1024;
inline constexpr std::size_t kMaxStatisticsDeck = 4096;
inline constexpr std::size_t kMaxStatisticsBytes = 256 * 1024;

/***************************************************************************
  类型名称：RunStatisticsEncoding
  功    能：区分执行统计编码的取值。
  说    明：取值包括 Local、OnlineProjection。
 ***************************************************************************/
enum class RunStatisticsEncoding { Local, OnlineProjection };
// 联机视图使用 CTSREC2，省略回放引用并拒绝放弃记录。
/***************************************************************************
  函数名称：EncodeRunStatistics
  功    能：编码执行统计。
  输入参数：value：待处理的值；encoding：编码，默认为 RunStatisticsEncoding::Local。
  返 回 值：编码执行统计对应的文本。
  说    明：用于游戏内容中的汇总冒险统计并编解码战报数据。
 ***************************************************************************/
std::string EncodeRunStatistics(
    const RunStatistics& value,
    RunStatisticsEncoding encoding = RunStatisticsEncoding::Local);
/***************************************************************************
  函数名称：DecodeRunStatistics
  功    能：解码执行统计。
  输入参数：bytes：待处理的字节序列；encoding：编码，
            默认为 RunStatisticsEncoding::Local。
  返 回 值：整局的统计信息，未取得结果时为空。
  说    明：用于游戏内容中的汇总冒险统计并编解码战报数据。
 ***************************************************************************/
std::optional<RunStatistics> DecodeRunStatistics(
    const std::string& bytes,
    RunStatisticsEncoding encoding = RunStatisticsEncoding::Local);

}  // namespace cts::content

#endif
