/***************************************************************************
  文件名称：Encounters.cpp
  功    能：实现按章节和房间类型抽取遭遇并维护问号房概率。
  调用关系：AdventureSave、EventRun、Monsters 引用本文件的实现。
  说    明：对应 Encounters.h 的接口，文件内辅助逻辑服务于按章节和房间类型抽取遭遇并维护问号房概率。
 ***************************************************************************/
#include "Content/Maps/Encounters.h"

#include <algorithm>
#include <utility>

namespace cts::content {

/***************************************************************************
  函数名称：StageEncounters::StageEncounters
  功    能：初始化 StageEncounters 对象，接收地图、种子。
  输入参数：map：当前章节地图；seed：用于复现随机序列的种子。
  返 回 值：无。
  说    明：由 StageEncounters 提供，使用当前实例的状态。
 ***************************************************************************/
StageEncounters::StageEncounters(StageMap map, std::uint64_t seed)
    : map_(std::move(map)),
      pools_(map_.stage, seed),
      rooms_(map_.nodes.size()) {}

/***************************************************************************
  函数名称：EncounterPools::EncounterPools
  功    能：初始化 EncounterPools 对象，接收章节、种子。
  输入参数：stage：当前章节；seed：用于复现随机序列的种子。
  返 回 值：无。
  说    明：由 EncounterPools 提供，使用当前实例的状态。
 ***************************************************************************/
EncounterPools::EncounterPools(int stage, std::uint64_t seed)
    : stage_(stage), random_(seed, stage, 0x454E4300u) {}

/***************************************************************************
  函数名称：EncounterPools::Pool::Draw
  功    能：从当前遭遇池中抽取一组敌人。
  输入参数：random：用于候选抽取的随机源。
  返 回 值：抽牌。
  说    明：处理过程中调用 random.Below。
 ***************************************************************************/
int EncounterPools::Pool::Draw(map_detail::Random& random) {
  // 抽中项换到剩余区末尾。普通池耗尽时，上轮最后一组必在下标 0，新一轮首抽跳过它。
  const int first = remaining == 0 ? 1 : 0;
  if (!remaining) remaining = static_cast<int>(groups.size());
  const int index = first + random.Below(remaining - first);
  std::swap(groups[index], groups[--remaining]);
  return groups[remaining];
}

/***************************************************************************
  函数名称：StageEncounters::Enter
  功    能：进入指定节点并确定本次遭遇。
  输入参数：id：地图节点编号。
  返 回 值：房间结果，无法进入时为空。
  说    明：重复进入当前节点时复用原结果。
 ***************************************************************************/
std::optional<RoomResult> StageEncounters::Enter(MapNodeId id) {
  return Enter(id, std::nullopt);
}

/***************************************************************************
  函数名称：StageEncounters::Enter
  功    能：进入指定节点并确定本次遭遇。
  输入参数：id：地图节点编号；fixedEncounter：固定遭遇；fixedEvent：是否预先指定的事件。
  返 回 值：房间结果，无法进入时为空。
  说    明：重复进入当前节点时复用原结果。
 ***************************************************************************/
std::optional<RoomResult> StageEncounters::Enter(
    MapNodeId id, std::optional<EncounterGroup> fixedEncounter,
    bool fixedEvent) {
  if (id >= rooms_.size()) return std::nullopt;
  if (current_ == id) return rooms_[id];
  const auto& node = map_.nodes[id];
  if (current_) {
    const auto& current = map_.nodes[*current_];
    if (node.floor != current.floor + 1 ||
        std::find(current.next.begin(), current.next.end(), id) ==
            current.next.end()) {
      return std::nullopt;
    }
  } else if (node.floor != 1) {
    return std::nullopt;
  }
  if (fixedEvent && (fixedEncounter || node.type != RoomType::Event))
    return std::nullopt;
  const auto result =
      (fixedEncounter || fixedEvent)
          ? std::optional<RoomResult>{RoomResult{node.type, fixedEncounter}}
          : pools_.DrawRoom(node.type, node.floor);
  if (!result) return std::nullopt;
  current_ = id;
  rooms_[id] = result;
  return result;
}

/***************************************************************************
  函数名称：StageEncounters::ResolveEvent
  功    能：结算事件。
  输入参数：id：地图节点编号；outcome：战斗胜负。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 pools_.IncreaseQuestionChance、pools_.DrawRoom、pools_.ResetQuestionChance。
 ***************************************************************************/
bool StageEncounters::ResolveEvent(MapNodeId id, QuestionOutcome outcome) {
  if (id >= rooms_.size() || current_ != id ||
      map_.nodes[id].type != RoomType::Event)
    return false;
  auto& room = rooms_[id];
  if (!room || room->type != RoomType::Event || room->outcome) return false;
  if (map_.stage == 4 && outcome != QuestionOutcome::General) return false;

  switch (outcome) {
    case QuestionOutcome::General:
      if (map_.stage != 4) pools_.IncreaseQuestionChance();
      break;
    case QuestionOutcome::Avoided:
    case QuestionOutcome::ForcedLoss:
      break;
    case QuestionOutcome::NormalBattle: {
      const auto battle =
          pools_.DrawRoom(RoomType::Monster, map_.nodes[id].floor);
      if (!battle) return false;
      room->encounter = battle->encounter;
      [[fallthrough]];
    }
    case QuestionOutcome::SpecifiedBattle:
      pools_.ResetQuestionChance();
      break;
    default:
      return false;
  }
  room->outcome = outcome;
  return true;
}

/***************************************************************************
  函数名称：EncounterPools::IncreaseQuestionChance
  功    能：增加问号房概率。
  输入参数：无。
  返 回 值：无。
  说    明：由 EncounterPools 提供，使用当前实例的状态。
 ***************************************************************************/
void EncounterPools::IncreaseQuestionChance() {
  questionBattleChance_ = std::min(90, questionBattleChance_ + 10);
}

/***************************************************************************
  函数名称：EncounterPools::DrawRoom
  功    能：计算可选房间进入结果中的抽牌房间。
  输入参数：type：要处理的类别；floor：地图楼层。
  返 回 值：进入房间后的遭遇结果，未取得结果时为空。
  说    明：处理过程中调用 random_.Below、IncreaseQuestionChance、ResetQuestionChance。
 ***************************************************************************/
std::optional<RoomResult> EncounterPools::DrawRoom(RoomType type, int floor) {
  if (stage_ < 1 || stage_ > 4 || floor < 1 || floor > (stage_ == 4 ? 2 : 11))
    return std::nullopt;
  if (type < RoomType::Monster || type > RoomType::Dragon) return std::nullopt;
  if (stage_ == 4 && (type == RoomType::Monster || type == RoomType::Elite))
    return std::nullopt;
  RoomResult result{type, std::nullopt};
  if (type == RoomType::Event && stage_ != 4) {
    const int roll = random_.Below(100);
    if (roll >= 90) {
      result.type = RoomType::Shop;
      IncreaseQuestionChance();
    } else if (roll >= 90 - questionBattleChance_) {
      result.type = RoomType::Monster;
      ResetQuestionChance();
    }
  }
  if (result.type == RoomType::Monster) {
    // 直达与事件战斗共用两条独立保护，按进入前的场次判断。第 5、10 层为固定房。
    const bool strong = floor >= 6 && floor <= 9 && normalBattles_ >= 2 &&
                        random_.Below(100) < 50 + (floor - 6) * 10;
    result.encounter =
        EncounterGroup{strong ? EncounterPool::Strong : EncounterPool::Weak,
                       stage_, (strong ? strong_ : weak_).Draw(random_)};
    ++normalBattles_;
  } else if (result.type == RoomType::Elite) {
    if (!elite_.remaining) return std::nullopt;
    result.encounter =
        EncounterGroup{EncounterPool::Elite, stage_, elite_.Draw(random_)};
  }
  return result;
}

}  // namespace cts::content
