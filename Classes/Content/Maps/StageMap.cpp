/***************************************************************************
  文件名称：StageMap.cpp
  功    能：实现生成章节地图、路径与房间连接关系。
  调用关系：GenerateStageMap 根据整局种子和章节生成连接，EventRun 按节点后继限制移动。
  说    明：前三章生成常规地图，第四章使用固定最终图。
 ***************************************************************************/
#include "Content/Maps/StageMap.h"

#include <algorithm>
#include <array>
#include <utility>

namespace cts::content {

/***************************************************************************
  函数名称：map_detail::Random::Random
  功    能：初始化 Random 对象，接收种子、章节、目标域。
  输入参数：seed：用于复现随机序列的种子；stage：当前章节；domain：允许选择的目标范围。
  返 回 值：无。
  说    明：处理过程中调用 engine_.seed。
 ***************************************************************************/
map_detail::Random::Random(std::uint64_t seed, int stage,
                           std::uint32_t domain) {
  std::seed_seq keys{static_cast<std::uint32_t>(seed),
                     static_cast<std::uint32_t>(seed >> 32),
                     static_cast<std::uint32_t>(stage), domain};
  engine_.seed(keys);
}

/***************************************************************************
  函数名称：map_detail::Random::Below
  功    能：从指定上界以下抽取随机整数。
  输入参数：bound：不包含在结果中的正整数上界。
  返 回 值：大于等于零且小于 bound 的整数。
  说    明：要求上界为正，丢弃不足整倍数的区间以避免取模偏差。
 ***************************************************************************/
int map_detail::Random::Below(int bound) {
  const auto n = static_cast<std::uint64_t>(bound);
  // 去掉不足整倍数的一段，保证所有余数等概率。
  const auto threshold = (std::uint64_t{0} - n) % n;
  auto value = engine_();
  while (value < threshold) value = engine_();
  return static_cast<int>(value % n);
}

namespace {
using map_detail::Random;
/***************************************************************************
  类型名称：Columns
  功    能：为列定义类型别名。
  说    明：对应 std::vector<int>，用于游戏内容中的列。
 ***************************************************************************/
using Columns = std::vector<int>;
constexpr int kRouteAttempts = 64;
constexpr int kEliteAttempts = 8;
constexpr int kTypeAttempts = 8;

/***************************************************************************
  函数名称：Shuffle
  功    能：洗牌序号。
  输入参数：items：按顺序写入的元素列表；random：用于候选抽取的随机源。
  返 回 值：无。
  说    明：处理过程中调用 random.Below。
 ***************************************************************************/
template <typename Sequence>
void Shuffle(Sequence& items, Random& random) {
  for (int n = static_cast<int>(items.size()); n > 1; --n) {
    std::swap(items[n - 1], items[random.Below(n)]);
  }
}

// 按权重逐个尝试，失败即排除；首个可行项在所有可行项间仍按原权重分布。
/***************************************************************************
  函数名称：Choose
  功    能：选择。
  输入参数：random：用于候选抽取的随机源；weights：权重；accept：接收。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 random.Below、accept。
 ***************************************************************************/
template <typename Try>
bool Choose(Random& random, std::array<int, 3> weights, Try accept) {
  int total = weights[0] + weights[1] + weights[2];
  while (total > 0) {
    int roll = random.Below(total);
    int i = 0;
    while (roll >= weights[i]) roll -= weights[i++];
    if (accept(i)) return true;
    total -= weights[i];
    weights[i] = 0;
  }
  return false;
}

/***************************************************************************
  函数名称：InitialType
  功    能：计算房间类型中的初始类型。
  输入参数：floor：地图楼层。
  返 回 值：房间类型。
  说    明：用于游戏内容中的生成章节地图、路径与房间连接关系。
 ***************************************************************************/
RoomType InitialType(int floor) {
  if (floor == 11) return RoomType::Boss;
  if (floor == 10) return RoomType::Campfire;
  if (floor == 5) return RoomType::Chest;
  return RoomType::Monster;
}

/***************************************************************************
  类型名称：Routes
  功    能：组织路线的是否有边、能否步骤。
  说    明：通过 HasEdge、CanStep、Connect 提供相关操作。
 ***************************************************************************/
struct Routes {
  StageMap& map;
  Random& random;
  // 直接按层、列索引。第 11 层仅用中央位置表示网格外的 Boss。
  std::optional<MapNodeId> ids[12][6]{};
  int width[12]{};

  /***************************************************************************
    函数名称：HasEdge
    功    能：检查是否存在边。
    输入参数：floor：地图楼层；from：起始位置；to：目标位置。
    返 回 值：检查通过时为 true，否则为 false。
    说    明：遇到不满足条件的输入时提前返回 false。
   ***************************************************************************/
  bool HasEdge(int floor, int from, int to) const {
    const auto a = ids[floor][from];
    const auto b = ids[floor + 1][to];
    if (!a || !b) return false;
    const auto& next = map.nodes[*a].next;
    return std::find(next.begin(), next.end(), *b) != next.end();
  }

  // 一层只走一步，未提交路径的其余边不会和当前边相交。去重后至多有三个前驱。
  /***************************************************************************
    函数名称：CanStep
    功    能：判断能否步骤。
    输入参数：floor：地图楼层；from：起始位置；to：目标位置。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：处理过程中调用 HasEdge。
   ***************************************************************************/
  bool CanStep(int floor, int from, int to) const {
    if (to < 1 || to > 5 || (from != to && HasEdge(floor, to, from)))
      return false;
    const auto id = ids[floor][from];
    return !id || map.nodes[*id].next.size() < 2 || HasEdge(floor, from, to);
  }

  // 只在路径完整后接入，复用相同坐标和有向边，不会留下探路产生的死路。
  /***************************************************************************
    函数名称：Connect
    功    能：构造楼层之间的路线连接。
    输入参数：floor：地图楼层；columns：图集的列数。
    返 回 值：地图路径。
    说    明：处理过程中调用 InitialType。
   ***************************************************************************/
  MapPath Connect(int floor, const Columns& columns) {
    MapPath path;
    for (int column : columns) {
      auto& id = ids[floor][column];
      if (!id) {
        id = map.nodes.size();
        map.nodes.push_back({column, floor, InitialType(floor), {}});
        ++width[floor];
      }
      if (!path.empty()) {
        auto& next = map.nodes[path.back()].next;
        if (std::find(next.begin(), next.end(), *id) == next.end())
          next.push_back(*id);
      }
      path.push_back(*id);
      ++floor;
    }
    return path;
  }

  /***************************************************************************
    函数名称：MainPaths
    功    能：主路径。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Shuffle、Choose、Connect。
   ***************************************************************************/
  bool MainPaths() {
    std::array<int, 5> starts{1, 2, 3, 4, 5};
    Shuffle(starts, random);
    for (int i = 0; i < 3; ++i) {
      Columns columns{starts[i]};
      for (int floor = 1; floor < 10; ++floor) {
        if (!Choose(random, {30, 40, 30}, [&](int direction) {
              const int to = columns.back() + direction - 1;
              if (!CanStep(floor, columns.back(), to)) return false;
              columns.push_back(to);
              return true;
            }))
          return false;
      }
      columns.push_back(3);
      map.mainPaths.push_back(Connect(1, columns));
    }
    return true;
  }

  // remaining 只计算新节点。用完后必须接回旧节点，或从第 10 层直接接入 Boss。
  /***************************************************************************
    函数名称：Extend
    功    能：扩展。
    输入参数：floor：地图楼层；remaining：尚未处理的数量；columns：图集的列数。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Choose。
   ***************************************************************************/
  bool Extend(int floor, int remaining, Columns& columns) {
    if (floor == 10) {
      columns.push_back(3);
      return true;
    }
    const int limit = (floor + 1) % 5 == 0 ? 4 : 5;
    if (remaining && width[floor + 1] >= limit) return false;
    return Choose(random, {30, 40, 30}, [&](int direction) {
      const int to = columns.back() + direction - 1;
      if (!CanStep(floor, columns.back(), to) ||
          ids[floor + 1][to].has_value() != (remaining == 0))
        return false;
      columns.push_back(to);
      if (!remaining || Extend(floor + 1, remaining - 1, columns)) return true;
      columns.pop_back();
      return false;
    });
  }

  // 补宽时必须经过缺口所在层；额外分支不限定层。枚举起点、长度与最多四步方向。
  /***************************************************************************
    函数名称：AddBranch
    功    能：添加分支。
    输入参数：gapFloor：缺口楼层。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 Choose。
   ***************************************************************************/
  bool AddBranch(int gapFloor) {
    return Choose(random, {50, 35, 15}, [&](int index) {
      const int length = index + 1;
      MapPath starts;
      for (MapNodeId id = 0; id < map.nodes.size(); ++id) {
        const auto& node = map.nodes[id];
        if (node.next.size() >= 2 || node.floor + length > 10) continue;
        if (gapFloor &&
            !(node.floor < gapFloor && gapFloor <= node.floor + length))
          continue;
        starts.push_back(id);
      }
      Shuffle(starts, random);
      for (auto id : starts) {
        const int floor = map.nodes[id].floor;
        Columns columns{map.nodes[id].column};
        if (!Extend(floor, length, columns)) continue;
        auto& branches = gapFloor ? map.fillBranches : map.extraBranches;
        branches.push_back(Connect(floor, columns));
        return true;
      }
      return false;
    });
  }

  /***************************************************************************
    函数名称：Build
    功    能：计算标志中的构造路线。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：处理过程中调用 MainPaths、AddBranch、random.Below。
   ***************************************************************************/
  bool Build() {
    if (!MainPaths()) return false;
    for (int floor = 2; floor <= 10; ++floor) {
      const int minimum = floor % 5 == 0 ? 2 : 3;
      for (int missing = minimum - width[floor]; missing > 0; --missing) {
        if (!AddBranch(floor)) return false;
      }
    }
    const int extras = 2 + random.Below(3);
    for (int i = 0; i < extras; ++i) {
      if (!AddBranch(0)) break;
    }

    bool fork = false, merge = false;
    std::vector<int> incoming(map.nodes.size());
    for (const auto& node : map.nodes) {
      if (node.floor >= 10) continue;  // 通往 Boss 的汇合不计入网格。
      if (node.next.size() == 2) fork = true;
      for (auto to : node.next) {
        if (++incoming[to] > 1) merge = true;
      }
    }
    return fork && merge;
  }
};

// 顺序为普通怪物、事件、商店、火堆。使用整数余数；先随机打散再稳定排序以处理平局。
/***************************************************************************
  函数名称：Quotas
  功    能：获取配额信息。
  输入参数：count：本次处理的数量；random：用于候选抽取的随机源。
  返 回 值：arrayint4。
  说    明：处理过程中调用 Shuffle。
 ***************************************************************************/
std::array<int, 4> Quotas(int count, Random& random) {
  constexpr int weights[]{55, 20, 15, 10};
  std::array<int, 4> quotas{};
  std::array<int, 4> order{0, 1, 2, 3};
  int left = count;
  for (int i : order) {
    quotas[i] = count * weights[i] / 100;
    left -= quotas[i];
  }
  Shuffle(order, random);
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
    return count * weights[a] % 100 > count * weights[b] % 100;
  });
  for (int i = 0; i < left; ++i) ++quotas[order[i]];
  return quotas;
}

/***************************************************************************
  函数名称：AssignTypes
  功    能：分配类型。
  输入参数：map：当前章节地图；elites：数值参数；random：用于候选抽取的随机源。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 Quotas、Shuffle、place。
 ***************************************************************************/
bool AssignTypes(StageMap& map, int elites, Random& random) {
  std::vector<MapPath> neighbors(map.nodes.size());
  MapPath open;
  for (MapNodeId id = 0; id < map.nodes.size(); ++id) {
    const auto& node = map.nodes[id];
    if (node.floor > 1 && node.type == RoomType::Monster) open.push_back(id);
    for (auto to : node.next) {
      neighbors[id].push_back(to);
      neighbors[to].push_back(id);
    }
  }
  const auto quota = Quotas(static_cast<int>(open.size()) - elites, random);
  // 非固定层以普通怪物为占位；检查双向邻接，也会排除与第 10 层直连的第 9 层火堆。
  auto place = [&](RoomType type, int count) {
    for (auto id : open) {
      auto& node = map.nodes[id];
      if (node.type != RoomType::Monster) continue;
      if (type == RoomType::Elite && node.floor < 4) continue;
      if (type == RoomType::Campfire && node.floor < 3) continue;
      if (type != RoomType::Event &&
          std::any_of(
              neighbors[id].begin(), neighbors[id].end(),
              [&](MapNodeId other) { return map.nodes[other].type == type; }))
        continue;
      node.type = type;
      if (--count == 0) return true;
    }
    return false;
  };
  for (int e = 0; e < kEliteAttempts; ++e) {
    for (auto id : open) map.nodes[id].type = RoomType::Monster;
    Shuffle(open, random);
    if (!place(RoomType::Elite, elites)) continue;
    for (int t = 0; t < kTypeAttempts; ++t) {
      for (auto id : open) {
        if (map.nodes[id].type != RoomType::Elite)
          map.nodes[id].type = RoomType::Monster;
      }
      Shuffle(open, random);
      if (place(RoomType::Campfire, quota[3]) &&
          place(RoomType::Shop, quota[2]) && place(RoomType::Event, quota[1]))
        return true;
    }
  }
  return false;
}

/***************************************************************************
  函数名称：AddOptionalCampfire
  功    能：添加可选火堆。
  输入参数：map：当前章节地图；random：用于候选抽取的随机源。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 random.Below。
 ***************************************************************************/
bool AddOptionalCampfire(StageMap& map, Random& random) {
  std::vector<bool> adjacentToCampfire(map.nodes.size());
  for (MapNodeId id = 0; id < map.nodes.size(); ++id) {
    for (auto to : map.nodes[id].next) {
      if (map.nodes[id].type == RoomType::Campfire)
        adjacentToCampfire[to] = true;
      if (map.nodes[to].type == RoomType::Campfire)
        adjacentToCampfire[id] = true;
    }
  }

  MapPath candidates;
  for (MapNodeId id = 0; id < map.nodes.size(); ++id) {
    const auto& node = map.nodes[id];
    if (node.type == RoomType::Monster && node.floor >= 3 && node.floor <= 8 &&
        !adjacentToCampfire[id])
      candidates.push_back(id);
  }
  if (candidates.empty()) return false;
  map.nodes[candidates[random.Below(static_cast<int>(candidates.size()))]]
      .type = RoomType::Campfire;
  return true;
}
}  // namespace

/***************************************************************************
  函数名称：GenerateStageMap
  功    能：按整局种子生成指定章节的地图。
  输入参数：stage：当前章节；seed：用于复现随机序列的种子。
  返 回 值：章节地图，阶段无效或重试耗尽时为空。
  说    明：前三章分别派生随机流，第四章使用固定图。
 ***************************************************************************/
std::optional<StageMap> GenerateStageMap(int stage, std::uint64_t seed) {
  if (stage < 1 || stage > 4) return std::nullopt;
  if (stage == 4) {
    StageMap map;
    map.stage = stage;
    map.nodes = {{1, 1, RoomType::Shop, {3}},
                 {3, 1, RoomType::Campfire, {3}},
                 {5, 1, RoomType::Event, {3}},
                 {3, 2, RoomType::Dragon, {}}};
    return map;
  }
  Random random(seed, stage, 0x4D415000u);
  Random campfireRandom(seed, stage,
                        0x43414D50u);  // CAMP：不扰动原地图随机流。
  const auto boss = static_cast<StageBoss>(2 * stage - 1 + random.Below(2));
  const int elites = 2 + random.Below(2);
  for (int i = 0; i < kRouteAttempts; ++i) {
    StageMap map;
    map.stage = stage;
    map.boss = boss;
    // 无合法替换点时重试整张图，不少放火堆，也不放宽邻接限制。
    if (Routes{map, random}.Build() && AssignTypes(map, elites, random) &&
        AddOptionalCampfire(map, campfireRandom))
      return map;
  }
  return std::nullopt;
}

}  // namespace cts::content
