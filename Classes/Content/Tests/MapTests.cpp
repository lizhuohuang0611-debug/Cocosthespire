/***************************************************************************
  文件名称：MapTests.cpp
  功    能：验证地图相关的行为和边界条件。
  调用关系：由测试目标编译，通过用例调用被测接口，主要使用 Encounters、StageMap 中的声明。
  说    明：通过构造测试输入并核对结果检查测试用例。
 ***************************************************************************/
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "Content/Maps/Encounters.h"
#include "Content/Maps/StageMap.h"

namespace {
using namespace cts::content;
/***************************************************************************
  类型名称：Edges
  功    能：为边定义类型别名。
  说    明：对应 std::set<std::pair<MapNodeId, MapNodeId>>，用于测试中的边。
 ***************************************************************************/
using Edges = std::set<std::pair<MapNodeId, MapNodeId>>;

/***************************************************************************
  函数名称：Require
  功    能：核对测试条件并报告失败信息。
  输入参数：ok：本次检查是否通过；message：用于定位测试用例的提示文本。
  返 回 值：无。
  说    明：断言失败时抛出异常，由测试入口报告失败。
 ***************************************************************************/
void Require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

/***************************************************************************
  函数名称：SameMap
  功    能：比较两个地图是否一致。
  输入参数：a：第一个比较对象；b：第二个比较对象。
  返 回 值：匹配时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool SameMap(const StageMap& a, const StageMap& b) {
  if (a.stage != b.stage || a.boss != b.boss ||
      a.nodes.size() != b.nodes.size() || a.mainPaths != b.mainPaths ||
      a.fillBranches != b.fillBranches || a.extraBranches != b.extraBranches)
    return false;
  for (MapNodeId i = 0; i < a.nodes.size(); ++i) {
    const auto& x = a.nodes[i];
    const auto& y = b.nodes[i];
    if (x.floor != y.floor || x.column != y.column || x.type != y.type ||
        x.next != y.next)
      return false;
  }
  return true;
}

/***************************************************************************
  函数名称：CheckPaths
  功    能：验证路径的行为。
  输入参数：map：当前章节地图；edges：边。
  返 回 值：无。
  说    明：处理过程中调用 Require、append、branch。
 ***************************************************************************/
void CheckPaths(const StageMap& map, const Edges& edges) {
  Require(map.mainPaths.size() == 3 && map.extraBranches.size() <= 4,
          "主路或额外分支数量错误");
  std::set<MapNodeId> starts, seen;
  Edges traced;
  int widths[12]{};
  auto append = [&](const MapPath& path) {
    for (std::size_t i = 0; i < path.size(); ++i) {
      if (seen.insert(path[i]).second) ++widths[map.nodes.at(path[i]).floor];
      if (i) traced.emplace(path[i - 1], path[i]);
    }
  };
  for (const auto& path : map.mainPaths) {
    Require(path.size() == 11 && starts.insert(path.front()).second,
            "主路长度或起点错误");
    append(path);
  }
  // 按生成顺序回放，确认分支只在首尾与旧图相接，且确实分两轮补宽、增支。
  auto branch = [&](const MapPath& path, bool fill) {
    Require(path.size() >= 3 && path.size() <= 5 && seen.count(path.front()) &&
                seen.count(path.back()),
            "短分支未接回或长度错误");
    bool fillsGap = false;
    for (std::size_t i = 1; i + 1 < path.size(); ++i) {
      Require(!seen.count(path[i]), "短分支途经旧节点");
      const int floor = map.nodes.at(path[i]).floor;
      if (widths[floor] < (floor % 5 == 0 ? 2 : 3)) fillsGap = true;
    }
    Require(fill == fillsGap, "补宽与额外分支混淆");
    append(path);
  };
  for (const auto& path : map.fillBranches) branch(path, true);
  for (int f = 1; f <= 10; ++f)
    Require(widths[f] >= (f % 5 == 0 ? 2 : 3), "额外分支前未补齐最低宽度");
  for (const auto& path : map.extraBranches) branch(path, false);
  Require(seen.size() == map.nodes.size() && traced == edges,
          "路径记录与实际图不一致");
}

/***************************************************************************
  函数名称：CheckQuotas
  功    能：验证配额的行为。
  输入参数：counts：计数。
  返 回 值：无。
  说    明：处理过程中调用 Require。
 ***************************************************************************/
void CheckQuotas(std::array<int, 4> counts) {
  // 成图应恰好多一个可选火堆、少一个普通怪物；换回后检查原配额。
  Require(counts[3] > 0, "缺少额外可选火堆");
  ++counts[0];
  --counts[3];
  const int n = counts[0] + counts[1] + counts[2] + counts[3];
  const int weights[]{55, 20, 15, 10};
  int smallestBonus = 100, largestSkipped = 0;
  for (int i = 0; i < 4; ++i) {
    const int scaled = n * weights[i];
    const int bonus = counts[i] - scaled / 100;
    Require(bonus == 0 || bonus == 1, "配额未按目标取整");
    if (bonus)
      smallestBonus = std::min(smallestBonus, scaled % 100);
    else
      largestSkipped = std::max(largestSkipped, scaled % 100);
  }
  Require(smallestBonus >= largestSkipped, "未按最大余数补齐配额");
}

/***************************************************************************
  函数名称：CheckRegular
  功    能：验证常规的行为。
  输入参数：map：当前章节地图。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckRegular(const StageMap& map) {
  const auto& nodes = map.nodes;
  std::set<std::pair<int, int>> positions;
  std::array<int, 4> counts{};
  int elites = 0;
  Edges edges;
  std::vector<MapPath> incoming(nodes.size());
  MapPath floors[12];
  bool fork = false, merge = false;
  for (MapNodeId id = 0; id < nodes.size(); ++id) {
    const auto& n = nodes[id];
    const int f = n.floor;
    Require(f >= 1 && f <= 11 && n.column >= 1 && n.column <= 5 &&
                positions.emplace(f, n.column).second,
            "位置越界或重复");
    floors[f].push_back(id);
    if (f == 1)
      Require(n.type == RoomType::Monster, "起点不是普通怪物");
    else if (f == 5)
      Require(n.type == RoomType::Chest, "第 5 层不是宝箱");
    else if (f == 10)
      Require(n.type == RoomType::Campfire, "第 10 层不是火堆");
    else if (f == 11)
      Require(n.type == RoomType::Boss && n.column == 3, "Boss 未居中");
    else {
      switch (n.type) {
        case RoomType::Monster:
          ++counts[0];
          break;
        case RoomType::Event:
          ++counts[1];
          break;
        case RoomType::Shop:
          ++counts[2];
          break;
        case RoomType::Campfire:
          Require(f >= 3 && f <= 8, "火堆层数错误");
          ++counts[3];
          break;
        case RoomType::Elite:
          Require(f >= 4, "精英出现过早");
          ++elites;
          break;
        default:
          throw std::runtime_error("随机层出现固定房间");
      }
    }
    if (f == 11)
      Require(n.next.empty(), "Boss 后还有节点");
    else if (f == 10)
      Require(n.next.size() == 1, "未直达 Boss");
    else
      Require(n.next.size() == 1 || n.next.size() == 2, "网格出度错误");
    if (n.next.size() == 2) fork = true;
    for (auto to : n.next) {
      const auto& dest = nodes.at(to);
      Require(dest.floor == f + 1 &&
                  (f == 10 || std::abs(n.column - dest.column) <= 1),
              "连线方向或跨度错误");
      Require(edges.emplace(id, to).second, "重复边");
      incoming[to].push_back(id);
      if (n.type == RoomType::Shop || n.type == RoomType::Campfire ||
          n.type == RoomType::Elite)
        Require(n.type != dest.type, "限制类型同类直连");
    }
  }
  Require(elites == 2 || elites == 3, "精英数错误");
  CheckQuotas(counts);
  Require(floors[1].size() == 3 && floors[11].size() == 1,
          "起点或 Boss 数量错误");
  for (int f = 2; f <= 10; ++f) {
    const std::size_t minimum = f % 5 == 0 ? 2 : 3;
    Require(floors[f].size() >= minimum && floors[f].size() <= minimum + 2,
            "层宽错误");
    for (auto id : floors[f]) {
      Require(!incoming[id].empty() && incoming[id].size() <= 3,
              "网格入度错误");
      if (incoming[id].size() > 1) merge = true;
    }
  }
  Require(fork && merge, "网格缺少分叉或汇合");
  for (const auto& [a, b] : edges) {
    for (auto c : floors[nodes[a].floor]) {
      if (nodes[c].column <= nodes[a].column) continue;
      for (auto d : nodes[c].next)
        Require(nodes[b].column <= nodes[d].column, "连线交叉");
    }
  }
  // 分别从三个入口和唯一 Boss 逐层扩展，不依赖生成时保存的路径。
  std::set<MapNodeId> forward(floors[1].begin(), floors[1].end()),
      backward{floors[11].front()};
  for (int f = 1; f <= 10; ++f) {
    for (auto id : floors[f]) {
      if (forward.count(id))
        forward.insert(nodes[id].next.begin(), nodes[id].next.end());
    }
    for (auto id : floors[12 - f]) {
      if (backward.count(id))
        backward.insert(incoming[id].begin(), incoming[id].end());
    }
  }
  Require(forward.size() == nodes.size() && backward.size() == nodes.size(),
          "存在孤点或死路");
  CheckPaths(map, edges);
}

/***************************************************************************
  函数名称：CheckMaps
  功    能：验证地图的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckMaps() {
  Require(!GenerateStageMap(0, 0) && !GenerateStageMap(5, 0), "非法阶段未拒绝");
  const auto final = GenerateStageMap(4, 0).value();
  Require(final.stage == 4 && !final.boss && final.nodes.size() == 4 &&
              final.mainPaths.empty() && final.fillBranches.empty() &&
              final.extraBranches.empty() &&
              SameMap(final, GenerateStageMap(4, 321).value()),
          "最终图不是固定布局");
  const RoomType choices[]{RoomType::Shop, RoomType::Campfire, RoomType::Event};
  for (MapNodeId id = 0; id < 3; ++id) {
    const auto& node = final.nodes[id];
    Require(node.floor == 1 && node.column == 1 + 2 * static_cast<int>(id) &&
                node.type == choices[id] && node.next == MapPath{3},
            "最终图入口错误");
  }
  const auto& dragon = final.nodes[3];
  Require(dragon.type == RoomType::Dragon && dragon.floor == 2 &&
              dragon.column == 3 && dragon.next.empty(),
          "巨龙未合为一个终点");

  std::set<StageBoss> bosses;
  bool filled = false, added = false;
  for (std::uint64_t seed = 0; seed < 128; ++seed) {
    std::size_t visited = 1 + 2;  // 图外起始节点与最终图；阶段结算不占节点。
    for (int stage = 1; stage <= 3; ++stage) {
      try {
        const auto map = GenerateStageMap(stage, seed).value();
        Require(map.stage == stage && map.boss &&
                    (static_cast<int>(*map.boss) + 1) / 2 == stage,
                "Boss 阶段错误");
        Require(SameMap(map, GenerateStageMap(stage, seed).value()),
                "同种子地图不同");
        CheckRegular(map);
        bosses.insert(*map.boss);
        filled |= !map.fillBranches.empty();
        added |= map.extraBranches.size() >= 2;
        visited += map.mainPaths.front().size();
      } catch (const std::exception& e) {
        throw std::runtime_error("seed=" + std::to_string(seed) + " stage=" +
                                 std::to_string(stage) + " " + e.what());
      }
    }
    Require(visited == 36, "整局经过的节点数错误");
    StageEncounters last(final, seed);
    const auto event = last.Enter(2).value();
    auto pending = last;
    Require(event.type == RoomType::Event && !event.encounter &&
                !event.outcome && pending.Enter(3)->type == RoomType::Dragon &&
                !pending.NormalBattles() &&
                !pending.ResolveEvent(2, QuestionOutcome::General),
            "最终图错误抽池或允许离开后结算");
    for (auto outcome :
         {QuestionOutcome::Avoided, QuestionOutcome::ForcedLoss,
          QuestionOutcome::NormalBattle, QuestionOutcome::SpecifiedBattle}) {
      Require(!last.ResolveEvent(2, outcome), "最终图接受了非一般结局");
    }
    Require(last.ResolveEvent(2, QuestionOutcome::General) &&
                !last.ResolveEvent(2, QuestionOutcome::General) &&
                last.Enter(2)->outcome == QuestionOutcome::General &&
                !last.Visited(2)->encounter &&
                last.QuestionBattleChance() == 20 && !last.NormalBattles() &&
                last.Enter(3)->type == RoomType::Dragon,
            "最终图结算改变概率、战斗或路线");
  }
  Require(bosses.size() == 6 && filled && added,
          "种子未覆盖候选 Boss 或两种分支");
}

/***************************************************************************
  函数名称：SameRoom
  功    能：比较两个房间是否一致。
  输入参数：a：第一个比较对象；b：第二个比较对象。
  返 回 值：匹配时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool SameRoom(const RoomResult& a, const RoomResult& b) {
  if (a.type != b.type || a.outcome != b.outcome ||
      a.encounter.has_value() != b.encounter.has_value())
    return false;
  return !a.encounter || (a.encounter->pool == b.encounter->pool &&
                          a.encounter->stage == b.encounter->stage &&
                          a.encounter->group == b.encounter->group);
}

/***************************************************************************
  函数名称：CheckTraversal
  功    能：验证遍历的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 GenerateStageMap、Require、rooms.Enter。
 ***************************************************************************/
void CheckTraversal() {
  for (int seed = 0; seed < 32; ++seed) {
    const auto map = GenerateStageMap(2, seed).value();
    StageEncounters rooms(map, seed), reference(map, seed);
    const auto& path = map.mainPaths.front();
    Require(!rooms.Enter(map.nodes.size()) && !rooms.Enter(path.back()) &&
                !rooms.Current(),
            "非法入口不应揭示或改变房间");
    for (const auto id : path) {
      const auto result = rooms.Enter(id).value();
      Require(
          SameRoom(result, reference.Enter(id).value()) &&
              SameRoom(result, rooms.Enter(id).value()) &&
              rooms.NormalBattles() == reference.NormalBattles() &&
              rooms.QuestionBattleChance() == reference.QuestionBattleChance(),
          "重载改变了遭遇、概率或计数");
      const auto& next = map.nodes[id].next;
      for (MapNodeId other = 0; other < map.nodes.size(); ++other) {
        if (other != id &&
            std::find(next.begin(), next.end(), other) == next.end()) {
          Require(!rooms.Enter(other) && rooms.Current() == id,
                  "回退、跳层或切换路线未拒绝");
        }
      }
      if (!next.empty()) {
        auto saved = rooms;
        const auto after = rooms.Enter(next.front()).value();
        rooms = saved;
        Require(!rooms.Visited(next.front()) &&
                    SameRoom(after, rooms.Enter(next.front()).value()),
                "恢复房间前快照未还原抽取结果");
        rooms = saved;
      }
    }
    for (const auto id : path) {
      Require(
          SameRoom(rooms.Visited(id).value(), reference.Visited(id).value()),
          "已访问房间回看错误");
    }
  }
}

// 单独测试遭遇判定，以便抽完多个周期，不依赖实际路线恰好经过这些类型。
/***************************************************************************
  函数名称：CheckPools
  功    能：验证候选池的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 rooms.DrawRoom、Require、rooms.NormalBattles。
 ***************************************************************************/
void CheckPools() {
  EncounterPools rooms(2, 42);
  std::set<int> elite;
  for (int i = 0; i < 3; ++i) {
    const auto group = rooms.DrawRoom(RoomType::Elite, 4)->encounter.value();
    Require(group.pool == EncounterPool::Elite && group.stage == 2 &&
                group.group >= 1 && group.group <= 3 &&
                elite.insert(group.group).second,
            "精英无放回抽取错误");
  }
  Require(!rooms.DrawRoom(RoomType::Elite, 7) &&
              !rooms.DrawRoom(RoomType::Boss, 11)->encounter &&
              rooms.NormalBattles() == 0,
          "精英重复或精英、Boss 消耗了普通保护");
  std::set<int> drawn[2];
  int last[2]{}, sizes[2]{};
  for (int i = 0; i < 80; ++i) {
    const auto group =
        rooms.DrawRoom(RoomType::Monster, i < 3 ? 4 : 9)->encounter.value();
    Require(group.stage == 2 && group.group >= 1 && group.group <= 4 &&
                group.pool != EncounterPool::Elite,
            "普通组号或池错误");
    const int p = group.pool == EncounterPool::Strong ? 1 : 0;
    if (i < 3) Require(p == 0, "第 4 层第三场未保护");
    if (drawn[p].size() == 4) drawn[p].clear();
    Require(group.group != last[p] && drawn[p].insert(group.group).second,
            "同池轮内或跨轮重复");
    ++sizes[p];
    last[p] = group.group;
  }
  Require(sizes[0] > 4 && sizes[1] > 4 &&
              sizes[0] + sizes[1] == rooms.NormalBattles(),
          "未覆盖强弱池跨轮或普通计数错误");
  EncounterPools next(3, 42);
  Require(next.NormalBattles() == 0 &&
              next.DrawRoom(RoomType::Monster, 6)->encounter->stage == 3 &&
              next.DrawRoom(RoomType::Monster, 7)->encounter->pool ==
                  EncounterPool::Weak,
          "切换地图未重置保护或组别");
}

/***************************************************************************
  函数名称：CheckQuestionChance
  功    能：验证问号房概率的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、pools.QuestionBattleChance、pools.DrawRoom。
 ***************************************************************************/
void CheckQuestionChance() {
  // 第一阶段此种子的前两次揭示恰为 90、60，分别命中商店和升至 30% 后的战斗下界。
  EncounterPools pools(1, 9588);
  Require(pools.QuestionBattleChance() == 20 &&
              !pools.DrawRoom(static_cast<RoomType>(99), 2) &&
              pools.DrawRoom(RoomType::Event, 2)->type == RoomType::Shop &&
              pools.QuestionBattleChance() == 30 &&
              pools.DrawRoom(RoomType::Event, 3)->type == RoomType::Monster &&
              pools.QuestionBattleChance() == 20 && pools.NormalBattles() == 1,
          "问号边界或重置错误");

  // 合成连续问号以便在达到上限后继续揭示。前六次正文，随后两次商店，再掷出 1。
  StageMap map;
  map.stage = 1;
  for (MapNodeId id = 0; id < 9; ++id) {
    map.nodes.push_back({1, static_cast<int>(id) + 1, RoomType::Event, {}});
    if (id) map.nodes[id - 1].next.push_back(id);
  }
  StageEncounters rooms(map, 21753);
  for (MapNodeId id = 0; id < 9; ++id) {
    const auto result = rooms.Enter(id).value();
    Require(!result.outcome, "直接揭示不应有正文结局");
    if (id < 6) {
      const int chance = 20 + 10 * static_cast<int>(id);
      Require(result.type == RoomType::Event &&
                  rooms.QuestionBattleChance() == chance &&
                  rooms.ResolveEvent(id, QuestionOutcome::General) &&
                  !rooms.ResolveEvent(id, QuestionOutcome::General) &&
                  rooms.QuestionBattleChance() == chance + 10,
              "正文提前、重复或未提升概率");
    } else {
      Require(result.type == (id < 8 ? RoomType::Shop : RoomType::Monster) &&
                  !rooms.ResolveEvent(id, QuestionOutcome::NormalBattle) &&
                  SameRoom(rooms.Enter(id).value(), result) &&
                  rooms.QuestionBattleChance() == (id < 8 ? 90 : 20),
              "商店上限或高概率战斗重载错误");
    }
  }
  Require(rooms.NormalBattles() == 1 &&
              StageEncounters(map, 21753).QuestionBattleChance() == 20,
          "问号战斗重复计数或新图未重置概率");
}

/***************************************************************************
  函数名称：CheckQuestionOutcomes
  功    能：验证问号房结果的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Require、saved.ResolveEvent、saved.Enter。
 ***************************************************************************/
void CheckQuestionOutcomes() {
  StageMap map;
  map.stage = 1;
  map.nodes = {
      {1, 1, RoomType::Monster, {1}}, {1, 2, RoomType::Event, {2}},
      {1, 3, RoomType::Event, {3}},   {1, 4, RoomType::Monster, {4}},
      {1, 5, RoomType::Chest, {5}},   {1, 6, RoomType::Event, {6}},
      {1, 7, RoomType::Elite, {7}},   {1, 8, RoomType::Shop, {8}},
      {1, 9, RoomType::Monster, {9}}, {1, 10, RoomType::Campfire, {10}},
      {1, 11, RoomType::Boss, {}}};
  StageEncounters saved(map, 3);
  Require(!saved.ResolveEvent(1, QuestionOutcome::General) &&
              saved.Enter(0)->encounter &&
              !saved.ResolveEvent(0, QuestionOutcome::NormalBattle) &&
              saved.Enter(1)->type == RoomType::Event &&
              saved.ResolveEvent(1, QuestionOutcome::General) &&
              saved.Enter(2)->type == RoomType::Event &&
              saved.QuestionBattleChance() == 30,
          "仅当前位置的事件正文允许结算");

  // 从待决快照直接前进作对照，下一场明示战斗与本层选项战斗都应抽到同一组弱怪。
  auto reference = saved;
  const auto next = reference.Enter(3).value();
  Require(!reference.ResolveEvent(2, QuestionOutcome::NormalBattle) &&
              !reference.Visited(2)->outcome,
          "离开后仍可结算历史正文");
  for (auto outcome :
       {QuestionOutcome::General, QuestionOutcome::Avoided,
        QuestionOutcome::ForcedLoss, QuestionOutcome::SpecifiedBattle}) {
    auto rooms = saved;
    const int chance = outcome == QuestionOutcome::General           ? 40
                       : outcome == QuestionOutcome::SpecifiedBattle ? 20
                                                                     : 30;
    Require(rooms.ResolveEvent(2, outcome) &&
                !rooms.ResolveEvent(2, QuestionOutcome::NormalBattle) &&
                rooms.Enter(2)->outcome == outcome &&
                !rooms.Visited(2)->encounter && rooms.NormalBattles() == 1 &&
                rooms.QuestionBattleChance() == chance &&
                SameRoom(rooms.Enter(3).value(), next),
            "非普通战斗结局错误消耗怪物池、随机数或保护");
    for (MapNodeId id = 4; id < map.nodes.size(); ++id) {
      Require(
          rooms.Enter(id).has_value() && rooms.QuestionBattleChance() == chance,
          "明示房间或未结算正文改变了概率");
    }
  }

  auto rooms = saved;
  Require(!rooms.ResolveEvent(2, static_cast<QuestionOutcome>(99)) &&
              !rooms.ResolveEvent(map.nodes.size(),
                                  QuestionOutcome::NormalBattle) &&
              !rooms.ResolveEvent(5, QuestionOutcome::NormalBattle) &&
              SameRoom(rooms.Enter(2).value(), saved.Visited(2).value()) &&
              rooms.NormalBattles() == 1 && rooms.QuestionBattleChance() == 30,
          "非法结算修改了快照");
  const RoomResult expected{RoomType::Event, next.encounter,
                            QuestionOutcome::NormalBattle};
  Require(rooms.ResolveEvent(2, QuestionOutcome::NormalBattle) &&
              !rooms.ResolveEvent(2, QuestionOutcome::NormalBattle) &&
              SameRoom(rooms.Enter(2).value(), expected) &&
              rooms.NormalBattles() == 2 &&
              rooms.QuestionBattleChance() == 20 &&
              !saved.Visited(2)->outcome && saved.NormalBattles() == 1 &&
              saved.QuestionBattleChance() == 30,
          "普通战斗未复用池、重复结算或污染原快照");
  auto restored = rooms;
  const auto third = rooms.Enter(3).value();
  Require(third.encounter->pool == EncounterPool::Weak &&
              third.encounter->group != next.encounter->group &&
              SameRoom(restored.Enter(3).value(), third) &&
              SameRoom(restored.Visited(2).value(), rooms.Visited(2).value()),
          "第四层保护或战斗快照恢复错误");
  Require(rooms.Enter(4) && rooms.Enter(5)->type == RoomType::Event &&
              rooms.ResolveEvent(5, QuestionOutcome::NormalBattle) &&
              rooms.Enter(5)->encounter->pool == EncounterPool::Strong &&
              rooms.NormalBattles() == 4,
          "选项普通战斗未按当前楼层和累计场次抽强怪");
}

/***************************************************************************
  函数名称：CheckEventsAndStrength
  功    能：验证事件与力量的处理结果。
  输入参数：无。
  返 回 值：无。
  说    明：异常分支抛出 std::runtime_error。
 ***************************************************************************/
void CheckEventsAndStrength() {
  StageMap map;
  map.stage = 1;
  map.nodes = {
      {1, 1, RoomType::Monster, {6, 7}}, {1, 6, RoomType::Event, {3}},
      {2, 6, RoomType::Monster, {3}},    {2, 7, RoomType::Monster, {4}},
      {2, 8, RoomType::Monster, {5}},    {2, 9, RoomType::Monster, {}},
      {1, 2, RoomType::Monster, {8}},    {2, 2, RoomType::Shop, {8}},
      {1, 3, RoomType::Campfire, {9}},   {1, 4, RoomType::Shop, {10}},
      {1, 5, RoomType::Chest, {1, 2}}};
  int events = 0, shops = 0, fights = 0, strong[4]{};
  bool consecutive = false, eventUsedProtection = false;
  constexpr int samples = 2048;
  for (int seed = 0; seed < samples; ++seed) {
    StageEncounters rooms(map, seed);
    rooms.Enter(0);
    auto protectedRoute = rooms;
    for (auto id : {7, 8, 9, 10})
      Require(protectedRoute.Enter(id).has_value(), "商店路线连线错误");
    auto withEvent = protectedRoute;
    const auto result = withEvent.Enter(1).value();
    Require(SameRoom(result, withEvent.Enter(1).value()) &&
                withEvent.Map().nodes[1].type == RoomType::Event,
            "事件重抽或覆盖图标");
    if (result.type == RoomType::Monster) {
      ++fights;
      Require(result.encounter.value().pool == EncounterPool::Weak &&
                  withEvent.NormalBattles() == 2,
              "第 6 层事件第二场未保护");
      if (withEvent.Enter(3)->encounter->pool == EncounterPool::Strong)
        eventUsedProtection = true;
    } else {
      Require(!result.encounter && withEvent.NormalBattles() == 1,
              "非战斗事件改变计数");
      if (result.type == RoomType::Event) {
        ++events;
        Require(
            withEvent.ResolveEvent(1, QuestionOutcome::NormalBattle) &&
                withEvent.Enter(1)->encounter->pool == EncounterPool::Weak &&
                withEvent.NormalBattles() == 2,
            "第 6 层选项普通战斗第二场未保护");
      } else if (result.type == RoomType::Shop) {
        ++shops;
        Require(withEvent.QuestionBattleChance() == 30,
                "重载问号商店重复提升概率");
      } else {
        throw std::runtime_error("事件揭示了非法房间");
      }
    }
    Require(
        protectedRoute.Enter(2).value().encounter->pool == EncounterPool::Weak,
        "第 6 层第二场未保护");
    // 另一条路线在第 2 层经历普通战斗，第 6～9 层均已解除场次保护。
    for (auto id : {6, 8, 9, 10})
      Require(rooms.Enter(id).has_value(), "普通战斗路线连线错误");
    bool previous = false;
    for (int i = 0; i < 4; ++i) {
      const bool current =
          rooms.Enter(2 + i)->encounter->pool == EncounterPool::Strong;
      if (current) ++strong[i];
      consecutive |= previous && current;
      previous = current;
    }
  }
  auto matchesRate = [samples](int observed, int expected) {
    return std::abs(observed * 100 - samples * expected) < samples * 4;
  };
  Require(matchesRate(events, 70) && matchesRate(shops, 10) &&
              matchesRate(fights, 20),
          "事件分布错误");
  Require(consecutive && eventUsedProtection,
          "未覆盖连续强怪或事件战斗共用保护");
  for (int i = 0; i < 4; ++i)
    Require(matchesRate(strong[i], 50 + i * 10), "楼层强怪分布错误");
}
}  // namespace

/***************************************************************************
  函数名称：main
  功    能：执行地图相关的测试用例。
  输入参数：无。
  返 回 值：全部检查通过时返回零，失败时返回非零退出码。
  说    明：由测试程序入口调用各组用例，进程退出码用于向 CTest 报告结果。
 ***************************************************************************/
int main() {
  try {
    CheckMaps();
    CheckTraversal();
    CheckPools();
    CheckQuestionChance();
    CheckQuestionOutcomes();
    CheckEventsAndStrength();
    std::cout << "[PASS] 地图生成、连通与配额、遭遇和房间重载\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << "[FAIL] " << error.what() << '\n';
    return 1;
  }
}
