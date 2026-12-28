/***************************************************************************
  文件名称：Encounters.h
  功    能：声明用于按章节和房间类型抽取遭遇并维护问号房概率的接口和数据类型。
  调用关系：AdventureSave、EventRun、Monsters 引用本文件的声明，
            主要使用 StageMap 中的声明。
  说    明：具体实现位于 Encounters.cpp，调用方通过本文件使用游戏内容接口。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_MAPS_ENCOUNTERS_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_MAPS_ENCOUNTERS_H_

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "Content/Maps/StageMap.h"

namespace cts::content {

struct SaveLoadAccess;

/***************************************************************************
  类型名称：EncounterPool
  功    能：区分遭遇候选池的取值。
  说    明：取值包括 Weak、Strong、Elite。
 ***************************************************************************/
enum class EncounterPool { Weak, Strong, Elite };

/***************************************************************************
  类型名称：EncounterGroup
  功    能：保存遭遇分组相关的候选池、章节、分组。
  说    明：包含 pool、stage、group 字段。
 ***************************************************************************/
struct EncounterGroup {
  EncounterPool pool;
  int stage;
  int group;  // 池内编号从 1 开始；由 FindMonsterEncounter 查找对应阵容。
};

/***************************************************************************
  类型名称：QuestionOutcome
  功    能：区分问号房胜负的取值。
  说    明：取值包括 General、Avoided、ForcedLoss、NormalBattle、SpecifiedBattle。
 ***************************************************************************/
enum class QuestionOutcome {
  General,
  Avoided,
  ForcedLoss,
  NormalBattle,
  SpecifiedBattle
};

/***************************************************************************
  类型名称：RoomResult
  功    能：汇总房间的处理结果。
  说    明：包含 type、encounter、outcome 字段。
 ***************************************************************************/
struct RoomResult {
  RoomType type;  // 揭示后的类型；正文选项开战仍保留 Event，地图上的图标不变。
  std::optional<EncounterGroup>
      encounter;  // 仅普通战斗和精英；阶段 Boss 由地图指定。
  std::optional<QuestionOutcome> outcome{};  // 仅正文结算后记录。
};

// 仅负责按实际进入顺序揭示房间，不读取路线。独立于地图生成随机流。
/***************************************************************************
  类型名称：EncounterPools
  功    能：保存遭遇候选池相关的k初始问号房概率、章节、随机。
  说    明：通过 NormalBattles、QuestionBattleChance、DrawRoom 提供相关操作。
 ***************************************************************************/
class EncounterPools {
 public:
  /***************************************************************************
    函数名称：EncounterPools
    功    能：初始化 EncounterPools 对象，接收章节、种子。
    输入参数：stage：当前章节；seed：用于复现随机序列的种子。
    返 回 值：无。
    说    明：由 EncounterPools 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  EncounterPools(int stage, std::uint64_t seed);
  /***************************************************************************
    函数名称：NormalBattles
    功    能：读取常规战斗。
    输入参数：无。
    返 回 值：常规战斗。
    说    明：直接访问成员 normalBattles_。
   ***************************************************************************/
  int NormalBattles() const { return normalBattles_; }
  /***************************************************************************
    函数名称：QuestionBattleChance
    功    能：读取问号房战斗概率。
    输入参数：无。
    返 回 值：问号房战斗概率。
    说    明：直接访问成员 questionBattleChance_。
   ***************************************************************************/
  int QuestionBattleChance() const { return questionBattleChance_; }
  /***************************************************************************
    函数名称：DrawRoom
    功    能：计算可选房间进入结果中的抽牌房间。
    输入参数：type：要处理的类别；floor：地图楼层。
    返 回 值：进入房间后的遭遇结果，未取得结果时为空。
    说    明：由 EncounterPools 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  std::optional<RoomResult> DrawRoom(RoomType type, int floor);

 private:
  friend class StageEncounters;
  friend struct SaveLoadAccess;
  static constexpr int kInitialQuestionChance = 20;
  /***************************************************************************
    函数名称：IncreaseQuestionChance
    功    能：增加问号房概率。
    输入参数：无。
    返 回 值：无。
    说    明：由 EncounterPools 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  void IncreaseQuestionChance();
  /***************************************************************************
    函数名称：ResetQuestionChance
    功    能：重置问号房概率。
    输入参数：无。
    返 回 值：无。
    说    明：由 EncounterPools 提供，使用当前实例的状态。
   ***************************************************************************/
  void ResetQuestionChance() { questionBattleChance_ = kInitialQuestionChance; }

  /***************************************************************************
    类型名称：Pool
    功    能：保存候选池相关的剩余、分组。
    说    明：通过 Draw 提供相关操作。
   ***************************************************************************/
  struct Pool {
    friend struct SaveLoadAccess;
    int remaining;
    std::array<int, 4> groups{1, 2, 3, 4};
    /***************************************************************************
      函数名称：Draw
      功    能：从当前遭遇池中抽取一组敌人。
      输入参数：random：用于候选抽取的随机源。
      返 回 值：抽牌。
      说    明：由 Pool 实现，调用方按返回结果处理后续流程。
     ***************************************************************************/
    int Draw(map_detail::Random& random);
  };
  int stage_;
  map_detail::Random random_;
  int normalBattles_ = 0;
  int questionBattleChance_ = kInitialQuestionChance;
  Pool weak_{4}, strong_{4}, elite_{3};
};

// 每图一份。换图时新建，重载时恢复整份值（含随机流、剩余池和已揭示房间）。
/***************************************************************************
  类型名称：StageEncounters
  功    能：保存章节遭遇相关的地图、候选池、房间。
  说    明：通过 Map、NormalBattles、QuestionBattleChance 提供相关操作。
 ***************************************************************************/
class StageEncounters {
 public:
  /***************************************************************************
    函数名称：StageEncounters
    功    能：初始化 StageEncounters 对象，接收地图、种子。
    输入参数：map：当前章节地图；seed：用于复现随机序列的种子。
    返 回 值：无。
    说    明：由 StageEncounters 实现，调用方按当前会话状态调用。
   ***************************************************************************/
  StageEncounters(StageMap map, std::uint64_t seed);
  /***************************************************************************
    函数名称：Map
    功    能：计算章节地图中的读取地图。
    输入参数：无。
    返 回 值：本章地图及房间连接关系的引用。
    说    明：直接访问成员 map_。
   ***************************************************************************/
  const StageMap& Map() const { return map_; }
  /***************************************************************************
    函数名称：NormalBattles
    功    能：取得常规战斗。
    输入参数：无。
    返 回 值：常规战斗。
    说    明：以 pools_.NormalBattles() 为依据。
   ***************************************************************************/
  int NormalBattles() const { return pools_.NormalBattles(); }
  /***************************************************************************
    函数名称：QuestionBattleChance
    功    能：取得问号房战斗概率。
    输入参数：无。
    返 回 值：问号房战斗概率。
    说    明：以 pools_.QuestionBattleChance() 为依据。
   ***************************************************************************/
  int QuestionBattleChance() const { return pools_.QuestionBattleChance(); }

  // 调用方在当前房间结算后调用。首选只能是第 1 层，此后只能选直连后继。
  // 重载当前位置只读已缓存结果；拒绝的操作不推进随机流。
  /***************************************************************************
    函数名称：Enter
    功    能：进入指定节点并确定本次遭遇。
    输入参数：id：地图节点编号。
    返 回 值：房间结果，无法进入时为空。
    说    明：重复进入当前节点时复用原结果。
   ***************************************************************************/
  std::optional<RoomResult> Enter(MapNodeId id);
  // 只接受当前位置尚未结算的事件正文；选项引发的普通战斗也缓存到本房间。
  /***************************************************************************
    函数名称：ResolveEvent
    功    能：结算事件。
    输入参数：id：地图节点编号；outcome：战斗胜负。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：由 StageEncounters 实现，调用方按返回结果处理后续流程。
   ***************************************************************************/
  bool ResolveEvent(MapNodeId id, QuestionOutcome outcome);
  /***************************************************************************
    函数名称：Current
    功    能：获取可选地图节点编号。
    输入参数：无。
    返 回 值：地图节点编号，通过 optional 表示结果是否存在。
    说    明：直接访问成员 current_。
   ***************************************************************************/
  std::optional<MapNodeId> Current() const { return current_; }
  // 历史节点只供回看，不改变当前位置，也不允许从已走过的分叉重新选路。
  /***************************************************************************
    函数名称：Visited
    功    能：取得已访问。
    输入参数：id：地图节点编号。
    返 回 值：进入房间后的遭遇结果，未取得结果时为空。
    说    明：缺少所需数据时返回空值。
   ***************************************************************************/
  std::optional<RoomResult> Visited(MapNodeId id) const {
    return id < rooms_.size() ? rooms_[id] : std::nullopt;
  }

 private:
  friend class EventRun;
  friend struct SaveLoadAccess;
  // 独立测试可指定怪物组；教程可保留事件而不掷问号房的实际类型。
  /***************************************************************************
    函数名称：Enter
    功    能：进入指定节点并确定本次遭遇。
    输入参数：id：地图节点编号；fixedEncounter：固定遭遇；fixedEvent：是否预先指定的事件，
              默认为 false。
    返 回 值：房间结果，无法进入时为空。
    说    明：重复进入当前节点时复用原结果。
   ***************************************************************************/
  std::optional<RoomResult> Enter(MapNodeId id,
                                  std::optional<EncounterGroup> fixedEncounter,
                                  bool fixedEvent = false);
  StageMap map_;
  EncounterPools pools_;
  std::vector<std::optional<RoomResult>> rooms_;
  std::optional<MapNodeId> current_{};
};

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_MAPS_ENCOUNTERS_H_
