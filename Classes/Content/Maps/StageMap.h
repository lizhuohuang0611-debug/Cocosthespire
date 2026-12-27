#ifndef COCOSTHESPIRE_CLASSES_CONTENT_MAPS_STAGEMAP_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_MAPS_STAGEMAP_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <vector>

#include "Content/StageBoss.h"

namespace cts::content {

struct SaveLoadAccess;

enum class RoomType {
  Monster,
  Event,
  Shop,
  Campfire,
  Elite,
  Chest,
  Boss,
  Dragon
};
using MapNodeId = std::size_t;
using MapPath = std::vector<MapNodeId>;

struct MapNode {
  int column;
  int floor;
  RoomType type;
  MapPath next;
};

struct StageMap {
  int stage = 0;
  std::optional<StageBoss> boss;  // 生成时选定；最终图的巨龙不属于阶段池。
  // 下标即本图的房间 ID。列、层从 1 开始；入口可选第 1 层任一节点，此后只沿 next 前进。
  std::vector<MapNode> nodes;
  // 仅常规图记录生成路径，均含起止节点；主路直到 Boss，分支按接入顺序保存。
  std::vector<MapPath> mainPaths;
  std::vector<MapPath> fillBranches;
  std::vector<MapPath> extraBranches;
};

// 传入整局种子，阶段 1～3 各自生成，4 为固定最终图。非法阶段或重试耗尽返回空值。
std::optional<StageMap> GenerateStageMap(int stage, std::uint64_t seed);

namespace map_detail {
// 地图和遭遇分别派生随机流，不依赖标准库分布、洗牌实现或另一条流的调用次数。
class Random {
 public:
  friend struct ::cts::content::SaveLoadAccess;
  Random(std::uint64_t seed, int stage, std::uint32_t domain);
  int Below(int bound);

 private:
  std::mt19937_64 engine_;
};
}  // namespace map_detail

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_MAPS_STAGEMAP_H_
