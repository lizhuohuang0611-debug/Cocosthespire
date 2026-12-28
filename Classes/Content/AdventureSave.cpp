/***************************************************************************
  文件名称：AdventureSave.cpp
  功    能：编解码冒险检查点并校验恢复所需的数据。
  调用关系：由应用和联机存档调用，使用冒险资源与房间进度构建检查点。
  说    明：序列化为字节串，解码时检查数据有效性。
 ***************************************************************************/
#include "Content/AdventureSave.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Content/AdventureRun.h"
#include "Content/Events/EventRun.h"
#include "Content/Maps/Encounters.h"
#include "Content/Maps/StageMap.h"
#include "Content/Potions/PotionCatalog.h"
#include "Content/Relics/BossRewards.h"
#include "Content/Relics/RelicPool.h"
#include "Content/RunStatistics.h"
#include "Content/Shop.h"

namespace {

// 旧检查点止于 retrySeed，新增尾段按 assets_ 的 PlayerId 升序逐席编码。
constexpr std::uint32_t kCardCarryVersion = 1;
constexpr std::uint32_t kRunStatisticsTag =
    0x31545352u;  // "RST1", little-endian.

/***************************************************************************
  类型名称：BinWriter
  功    能：保存二进制写入器相关的数据。
  说    明：通过 U8、Bool、U32 提供相关操作。
 ***************************************************************************/
class BinWriter {
 public:
  std::string data;

  /***************************************************************************
    函数名称：U8
    功    能：写入单字节整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：由 BinWriter 提供，使用当前实例的状态。
   ***************************************************************************/
  void U8(std::uint8_t value) { data.push_back(static_cast<char>(value)); }
  /***************************************************************************
    函数名称：Bool
    功    能：写入布尔标记。
    输入参数：value：是否待编码的布尔值。
    返 回 值：无。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  void Bool(bool value) { U8(value ? 1u : 0u); }
  /***************************************************************************
    函数名称：U32
    功    能：写入32 位无符号整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  void U32(std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
      U8(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
    }
  }
  /***************************************************************************
    函数名称：I32
    功    能：写入32 位有符号整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 U32。
   ***************************************************************************/
  void I32(std::int32_t value) { U32(static_cast<std::uint32_t>(value)); }
  /***************************************************************************
    函数名称：U64
    功    能：写入64 位无符号整数。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  void U64(std::uint64_t value) {
    for (int i = 0; i < 8; ++i) {
      U8(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
    }
  }
  /***************************************************************************
    函数名称：Str
    功    能：写入字符串。
    输入参数：value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 U32、data.append。
   ***************************************************************************/
  void Str(const std::string& value) {
    U32(static_cast<std::uint32_t>(value.size()));
    data.append(value);
  }
};

/***************************************************************************
  类型名称：BinReader
  功    能：保存二进制读取器相关的pos、成功。
  说    明：通过 U8、Bool、U32 提供相关操作。
 ***************************************************************************/
class BinReader {
 public:
  /***************************************************************************
    函数名称：BinReader
    功    能：初始化 BinReader 对象，接收数据。
    输入参数：data：待处理的数据。
    返 回 值：无。
    说    明：由 BinReader 提供，使用当前实例的状态。
   ***************************************************************************/
  explicit BinReader(const std::string& data) : data_(data) {}

  /***************************************************************************
    函数名称：U8
    功    能：读取单字节整数。
    输入参数：无。
    返 回 值：本次读取的单字节整数。
    说    明：由 BinReader 提供，使用当前实例的状态。
   ***************************************************************************/
  std::uint8_t U8() {
    if (!ok_ || pos_ + 1 > data_.size()) {
      ok_ = false;
      return 0;
    }
    return static_cast<std::uint8_t>(data_[pos_++]);
  }
  /***************************************************************************
    函数名称：Bool
    功    能：读取布尔标记。
    输入参数：无。
    返 回 值：本次读取的布尔标记。
    说    明：以 U8() != 0 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool Bool() { return U8() != 0; }
  /***************************************************************************
    函数名称：U32
    功    能：读取32 位无符号整数。
    输入参数：无。
    返 回 值：本次读取的32 位无符号整数。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  std::uint32_t U32() {
    std::uint32_t value = 0;
    for (int i = 0; i < 4; ++i) {
      value |= static_cast<std::uint32_t>(U8()) << (8 * i);
    }
    return value;
  }
  /***************************************************************************
    函数名称：I32
    功    能：读取32 位有符号整数。
    输入参数：无。
    返 回 值：本次读取的32 位有符号整数。
    说    明：以 static_cast<std::int32_t>(U32()) 为依据。
   ***************************************************************************/
  std::int32_t I32() { return static_cast<std::int32_t>(U32()); }
  /***************************************************************************
    函数名称：U64
    功    能：读取64 位无符号整数。
    输入参数：无。
    返 回 值：本次读取的64 位无符号整数。
    说    明：处理过程中调用 U8。
   ***************************************************************************/
  std::uint64_t U64() {
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) {
      value |= static_cast<std::uint64_t>(U8()) << (8 * i);
    }
    return value;
  }
  /***************************************************************************
    函数名称：Str
    功    能：读取字符串。
    输入参数：无。
    返 回 值：本次读取的字符串。
    说    明：以 Bytes(size) 为依据。
   ***************************************************************************/
  std::string Str() {
    const std::uint32_t size = U32();
    return Bytes(size);
  }
  /***************************************************************************
    函数名称：Bytes
    功    能：读取字节序列。
    输入参数：size：本次处理的大小。
    返 回 值：本次读取的字节序列。
    说    明：处理过程中调用 data_.substr。
   ***************************************************************************/
  std::string Bytes(std::size_t size) {
    if (!ok_ || pos_ + size > data_.size()) {
      ok_ = false;
      return {};
    }
    std::string value = data_.substr(pos_, size);
    pos_ += size;
    return value;
  }
  /***************************************************************************
    函数名称：ok
    功    能：计算标志中的读取成功。
    输入参数：无。
    返 回 值：条件成立时为 true，否则为 false。
    说    明：直接访问成员 ok_。
   ***************************************************************************/
  bool ok() const { return ok_; }
  /***************************************************************************
    函数名称：Done
    功    能：完成。
    输入参数：无。
    返 回 值：操作成功时为 true，否则为 false。
    说    明：以 ok_ && pos_ == data_.size() 为依据，返回值随当前状态变化。
   ***************************************************************************/
  bool Done() const { return ok_ && pos_ == data_.size(); }
  /***************************************************************************
    函数名称：Fail
    功    能：标记存档数据读取失败。
    输入参数：无。
    返 回 值：无。
    说    明：由 BinReader 提供，使用当前实例的状态。
   ***************************************************************************/
  void Fail() { ok_ = false; }

 private:
  const std::string& data_;
  std::size_t pos_ = 0;
  bool ok_ = true;
};

}  // namespace

namespace cts::content {

/***************************************************************************
  类型名称：SaveLoadAccess
  功    能：组织存档读取访问的W枚举、R枚举。
  说    明：通过 WEnum、REnum、WVec 提供相关操作。
 ***************************************************************************/
struct SaveLoadAccess {
  /***************************************************************************
    类型名称：DeckEntry
    功    能：为牌组条目定义类型别名。
    说    明：对应 battle::DeckEntry，用于游戏内容中的牌组条目。
   ***************************************************************************/
  using DeckEntry = battle::DeckEntry;

  /***************************************************************************
    函数名称：WEnum
    功    能：W枚举。
    输入参数：w：用于追加编码结果的写入器；value：待处理的值。
    返 回 值：无。
    说    明：处理过程中调用 w.U32。
   ***************************************************************************/
  template <typename E>
  static void WEnum(BinWriter& w, E value) {
    w.U32(static_cast<std::uint32_t>(value));
  }
  /***************************************************************************
    函数名称：REnum
    功    能：取得R枚举。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：E。
    说    明：以 static_cast<E>(r.U32()) 为依据。
   ***************************************************************************/
  template <typename E>
  static E REnum(BinReader& r) {
    return static_cast<E>(r.U32());
  }
  /***************************************************************************
    函数名称：WVec
    功    能：W列表。
    输入参数：w：用于追加编码结果的写入器；values：按选择顺序提交的选项；write：写入。
    返 回 值：无。
    说    明：处理过程中调用 w.U32、write。
   ***************************************************************************/
  template <typename T, typename F>
  static void WVec(BinWriter& w, const std::vector<T>& values, F write) {
    w.U32(static_cast<std::uint32_t>(values.size()));
    for (const auto& value : values) {
      write(w, value);
    }
  }
  /***************************************************************************
    函数名称：RVec
    功    能：取得R列表。
    输入参数：r：从当前游标读取字节的读取器；read：读取。
    返 回 值：T列表。
    说    明：处理过程中调用 r.U32、r.Fail、read。
   ***************************************************************************/
  template <typename T, typename F>
  static std::vector<T> RVec(BinReader& r, F read) {
    const std::uint32_t count = r.U32();
    std::vector<T> values;
    if (count > 1000000u) {
      r.Fail();
      return values;
    }
    values.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
      values.push_back(read(r));
    }
    return values;
  }
  /***************************************************************************
    函数名称：WSet
    功    能：W集合。
    输入参数：w：用于追加编码结果的写入器；values：按选择顺序提交的选项；write：写入。
    返 回 值：无。
    说    明：处理过程中调用 w.U32、write。
   ***************************************************************************/
  template <typename T, typename F>
  static void WSet(BinWriter& w, const std::set<T>& values, F write) {
    w.U32(static_cast<std::uint32_t>(values.size()));
    for (const auto& value : values) {
      write(w, value);
    }
  }
  /***************************************************************************
    函数名称：RSet
    功    能：取得R集合。
    输入参数：r：从当前游标读取字节的读取器；read：读取。
    返 回 值：集合T。
    说    明：处理过程中调用 r.U32、r.Fail、read。
   ***************************************************************************/
  template <typename T, typename F>
  static std::set<T> RSet(BinReader& r, F read) {
    const std::uint32_t count = r.U32();
    std::set<T> values;
    if (count > 1000000u) {
      r.Fail();
      return values;
    }
    for (std::uint32_t i = 0; i < count; ++i) {
      values.insert(read(r));
    }
    return values;
  }
  /***************************************************************************
    函数名称：WOpt
    功    能：W可选。
    输入参数：w：用于追加编码结果的写入器；value：待处理的值；write：写入。
    返 回 值：无。
    说    明：处理过程中调用 w.Bool、write。
   ***************************************************************************/
  template <typename T, typename F>
  static void WOpt(BinWriter& w, const std::optional<T>& value, F write) {
    w.Bool(value.has_value());
    if (value) {
      write(w, *value);
    }
  }
  /***************************************************************************
    函数名称：ROpt
    功    能：取得R可选。
    输入参数：r：从当前游标读取字节的读取器；read：读取。
    返 回 值：T，未取得结果时为空。
    说    明：处理过程中调用 r.Bool、read。
   ***************************************************************************/
  template <typename T, typename F>
  static std::optional<T> ROpt(BinReader& r, F read) {
    if (!r.Bool()) {
      return std::nullopt;
    }
    return read(r);
  }

  /***************************************************************************
    函数名称：WPlayerId
    功    能：W玩家编号。
    输入参数：w：用于追加编码结果的写入器；id：玩家身份。
    返 回 值：无。
    说    明：处理过程中调用 w.U64。
   ***************************************************************************/
  static void WPlayerId(BinWriter& w, battle::PlayerId id) {
    w.U64(static_cast<std::uint64_t>(id));
  }
  /***************************************************************************
    函数名称：RPlayerId
    功    能：取得R玩家编号。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：对应的玩家席位编号。
    说    明：以 static_cast<battle::PlayerId>(r.U64()) 为依据。
   ***************************************************************************/
  static battle::PlayerId RPlayerId(BinReader& r) {
    return static_cast<battle::PlayerId>(r.U64());
  }
  /***************************************************************************
    函数名称：WRelicId
    功    能：W遗物编号。
    输入参数：w：用于追加编码结果的写入器；id：遗物定义编号。
    返 回 值：无。
    说    明：处理过程中调用 w.U32。
   ***************************************************************************/
  static void WRelicId(BinWriter& w, battle::RelicDefinitionId id) {
    w.U32(static_cast<std::uint32_t>(id));
  }
  /***************************************************************************
    函数名称：RRelicId
    功    能：取得R遗物编号。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：遗物定义编号。
    说    明：以 static_cast<battle::RelicDefinitionId>(r.U32()) 为依据。
   ***************************************************************************/
  static battle::RelicDefinitionId RRelicId(BinReader& r) {
    return static_cast<battle::RelicDefinitionId>(r.U32());
  }
  /***************************************************************************
    函数名称：WCardDefId
    功    能：W牌定义编号。
    输入参数：w：用于追加编码结果的写入器；id：卡牌定义编号。
    返 回 值：无。
    说    明：处理过程中调用 w.U32。
   ***************************************************************************/
  static void WCardDefId(BinWriter& w, battle::CardDefinitionId id) {
    w.U32(static_cast<std::uint32_t>(id));
  }
  /***************************************************************************
    函数名称：RCardDefId
    功    能：取得R牌定义编号。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：对应的卡牌定义编号。
    说    明：以 static_cast<battle::CardDefinitionId>(r.U32()) 为依据。
   ***************************************************************************/
  static battle::CardDefinitionId RCardDefId(BinReader& r) {
    return static_cast<battle::CardDefinitionId>(r.U32());
  }
  /***************************************************************************
    函数名称：WBattleId
    功    能：W战斗编号。
    输入参数：w：用于追加编码结果的写入器；id：本次战斗的场次编号。
    返 回 值：无。
    说    明：处理过程中调用 w.U64。
   ***************************************************************************/
  static void WBattleId(BinWriter& w, battle::BattleId id) {
    w.U64(static_cast<std::uint64_t>(id));
  }
  /***************************************************************************
    函数名称：RBattleId
    功    能：取得R战斗编号。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：对应的战斗场次编号。
    说    明：以 static_cast<battle::BattleId>(r.U64()) 为依据。
   ***************************************************************************/
  static battle::BattleId RBattleId(BinReader& r) {
    return static_cast<battle::BattleId>(r.U64());
  }
  /***************************************************************************
    函数名称：WRoomKey
    功    能：W房间键。
    输入参数：w：用于追加编码结果的写入器；key：查找条目使用的键。
    返 回 值：无。
    说    明：处理过程中调用 w.I32、w.U64。
   ***************************************************************************/
  static void WRoomKey(BinWriter& w, const std::pair<int, MapNodeId>& key) {
    w.I32(key.first);
    w.U64(static_cast<std::uint64_t>(key.second));
  }
  /***************************************************************************
    函数名称：RRoomKey
    功    能：取得R房间键。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：配对int地图节点编号。
    说    明：处理过程中调用 r.I32、r.U64。
   ***************************************************************************/
  static std::pair<int, MapNodeId> RRoomKey(BinReader& r) {
    const int stage = r.I32();
    const auto node = static_cast<MapNodeId>(r.U64());
    return {stage, node};
  }
  /***************************************************************************
    函数名称：WNodeId
    功    能：W节点编号。
    输入参数：w：用于追加编码结果的写入器；id：地图节点编号。
    返 回 值：无。
    说    明：处理过程中调用 w.U64。
   ***************************************************************************/
  static void WNodeId(BinWriter& w, MapNodeId id) {
    w.U64(static_cast<std::uint64_t>(id));
  }
  /***************************************************************************
    函数名称：RNodeId
    功    能：取得R节点编号。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：地图节点编号。
    说    明：以 static_cast<MapNodeId>(r.U64()) 为依据。
   ***************************************************************************/
  static MapNodeId RNodeId(BinReader& r) {
    return static_cast<MapNodeId>(r.U64());
  }

  /***************************************************************************
    函数名称：WDeckEntry
    功    能：W牌组条目。
    输入参数：w：用于追加编码结果的写入器；entry：当前记录。
    返 回 值：无。
    说    明：处理过程中调用 WCardDefId、w.Bool。
   ***************************************************************************/
  static void WDeckEntry(BinWriter& w, const DeckEntry& entry) {
    WCardDefId(w, entry.definition);
    w.Bool(entry.upgraded);
  }
  /***************************************************************************
    函数名称：RDeckEntry
    功    能：取得R牌组条目。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：对应的永久牌组条目。
    说    明：以 entry 为依据。
   ***************************************************************************/
  static DeckEntry RDeckEntry(BinReader& r) {
    DeckEntry entry;
    entry.definition = RCardDefId(r);
    entry.upgraded = r.Bool();
    return entry;
  }

  /***************************************************************************
    函数名称：WRandom
    功    能：W随机。
    输入参数：w：用于追加编码结果的写入器；random：用于候选抽取的随机源。
    返 回 值：无。
    说    明：处理过程中调用 w.Str、stream.str。
   ***************************************************************************/
  static void WRandom(BinWriter& w, const map_detail::Random& random) {
    std::ostringstream stream;
    stream << random.engine_;
    w.Str(stream.str());
  }
  /***************************************************************************
    函数名称：RRandom
    功    能：取得R随机。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：地图详情随机。
    说    明：处理过程中调用 r.Str、stream.fail、r.Fail。
   ***************************************************************************/
  static map_detail::Random RRandom(BinReader& r) {
    map_detail::Random random(0, 0, 0);
    std::istringstream stream(r.Str());
    stream >> random.engine_;
    if (stream.fail()) {
      r.Fail();
    }
    return random;
  }

  /***************************************************************************
    函数名称：WMapNode
    功    能：W地图节点。
    输入参数：w：用于追加编码结果的写入器；node：当前章节的房间编号。
    返 回 值：无。
    说    明：处理过程中调用 w.I32、WEnum、WVec。
   ***************************************************************************/
  static void WMapNode(BinWriter& w, const MapNode& node) {
    w.I32(node.column);
    w.I32(node.floor);
    WEnum(w, node.type);
    WVec(w, node.next, [](BinWriter& ww, MapNodeId id) { WNodeId(ww, id); });
  }
  /***************************************************************************
    函数名称：RMapNode
    功    能：取得R地图节点。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：地图节点。
    说    明：处理过程中调用 r.I32。
   ***************************************************************************/
  static MapNode RMapNode(BinReader& r) {
    MapNode node;
    node.column = r.I32();
    node.floor = r.I32();
    node.type = REnum<RoomType>(r);
    node.next = RVec<MapNodeId>(r, [](BinReader& rr) { return RNodeId(rr); });
    return node;
  }
  /***************************************************************************
    函数名称：WPath
    功    能：W路径。
    输入参数：w：用于追加编码结果的写入器；path：目标文件路径。
    返 回 值：无。
    说    明：处理过程中调用 WVec。
   ***************************************************************************/
  static void WPath(BinWriter& w, const MapPath& path) {
    WVec(w, path, [](BinWriter& ww, MapNodeId id) { WNodeId(ww, id); });
  }
  /***************************************************************************
    函数名称：RPath
    功    能：取得R路径。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：地图路径。
    说    明：由 SaveLoadAccess 提供，调用时无需实例。
   ***************************************************************************/
  static MapPath RPath(BinReader& r) {
    return RVec<MapNodeId>(r, [](BinReader& rr) { return RNodeId(rr); });
  }
  /***************************************************************************
    函数名称：WStageMap
    功    能：W章节地图。
    输入参数：w：用于追加编码结果的写入器；map：当前章节地图。
    返 回 值：无。
    说    明：处理过程中调用 w.I32、WOpt、WVec。
   ***************************************************************************/
  static void WStageMap(BinWriter& w, const StageMap& map) {
    w.I32(map.stage);
    WOpt(w, map.boss, [](BinWriter& ww, StageBoss boss) { WEnum(ww, boss); });
    WVec(w, map.nodes,
         [](BinWriter& ww, const MapNode& node) { WMapNode(ww, node); });
    WVec(w, map.mainPaths,
         [](BinWriter& ww, const MapPath& path) { WPath(ww, path); });
    WVec(w, map.fillBranches,
         [](BinWriter& ww, const MapPath& path) { WPath(ww, path); });
    WVec(w, map.extraBranches,
         [](BinWriter& ww, const MapPath& path) { WPath(ww, path); });
  }
  /***************************************************************************
    函数名称：RStageMap
    功    能：取得R章节地图。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：本章地图及房间连接关系。
    说    明：处理过程中调用 r.I32。
   ***************************************************************************/
  static StageMap RStageMap(BinReader& r) {
    StageMap map;
    map.stage = r.I32();
    map.boss =
        ROpt<StageBoss>(r, [](BinReader& rr) { return REnum<StageBoss>(rr); });
    map.nodes = RVec<MapNode>(r, [](BinReader& rr) { return RMapNode(rr); });
    map.mainPaths = RVec<MapPath>(r, [](BinReader& rr) { return RPath(rr); });
    map.fillBranches =
        RVec<MapPath>(r, [](BinReader& rr) { return RPath(rr); });
    map.extraBranches =
        RVec<MapPath>(r, [](BinReader& rr) { return RPath(rr); });
    return map;
  }

  /***************************************************************************
    函数名称：WPool
    功    能：W候选池。
    输入参数：w：用于追加编码结果的写入器；pool：可选条目的候选池。
    返 回 值：无。
    说    明：处理过程中调用 w.I32。
   ***************************************************************************/
  static void WPool(BinWriter& w, const EncounterPools::Pool& pool) {
    w.I32(pool.remaining);
    for (int i = 0; i < 4; ++i) {
      w.I32(pool.groups[static_cast<std::size_t>(i)]);
    }
  }
  /***************************************************************************
    函数名称：RPool
    功    能：取得R候选池。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：遭遇候选池候选池。
    说    明：处理过程中调用 r.I32。
   ***************************************************************************/
  static EncounterPools::Pool RPool(BinReader& r) {
    EncounterPools::Pool pool{0};
    pool.remaining = r.I32();
    for (int i = 0; i < 4; ++i) {
      pool.groups[static_cast<std::size_t>(i)] = r.I32();
    }
    return pool;
  }
  /***************************************************************************
    函数名称：WEncounterPools
    功    能：W遭遇候选池。
    输入参数：w：用于追加编码结果的写入器；pools：候选池。
    返 回 值：无。
    说    明：处理过程中调用 w.I32、WRandom、WPool。
   ***************************************************************************/
  static void WEncounterPools(BinWriter& w, const EncounterPools& pools) {
    w.I32(pools.stage_);
    WRandom(w, pools.random_);
    w.I32(pools.normalBattles_);
    w.I32(pools.questionBattleChance_);
    WPool(w, pools.weak_);
    WPool(w, pools.strong_);
    WPool(w, pools.elite_);
  }
  /***************************************************************************
    函数名称：REncounterPools
    功    能：取得R遭遇候选池。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：遭遇候选池。
    说    明：处理过程中调用 r.I32、RRandom、RPool。
   ***************************************************************************/
  static EncounterPools REncounterPools(BinReader& r) {
    EncounterPools pools(0, 0);
    pools.stage_ = r.I32();
    pools.random_ = RRandom(r);
    pools.normalBattles_ = r.I32();
    pools.questionBattleChance_ = r.I32();
    pools.weak_ = RPool(r);
    pools.strong_ = RPool(r);
    pools.elite_ = RPool(r);
    return pools;
  }

  /***************************************************************************
    函数名称：WRoomResult
    功    能：W房间结果。
    输入参数：w：用于追加编码结果的写入器；room：房间标识。
    返 回 值：无。
    说    明：处理过程中调用 WEnum、WOpt。
   ***************************************************************************/
  static void WRoomResult(BinWriter& w, const RoomResult& room) {
    WEnum(w, room.type);
    WOpt(w, room.encounter, [](BinWriter& ww, const EncounterGroup& group) {
      WEnum(ww, group.pool);
      ww.I32(group.stage);
      ww.I32(group.group);
    });
    WOpt(w, room.outcome,
         [](BinWriter& ww, QuestionOutcome outcome) { WEnum(ww, outcome); });
  }
  /***************************************************************************
    函数名称：RRoomResult
    功    能：取得R房间结果。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：进入房间后的遭遇结果。
    说    明：由 SaveLoadAccess 提供，调用时无需实例。
   ***************************************************************************/
  static RoomResult RRoomResult(BinReader& r) {
    RoomResult room;
    room.type = REnum<RoomType>(r);
    room.encounter = ROpt<EncounterGroup>(r, [](BinReader& rr) {
      EncounterGroup group;
      group.pool = REnum<EncounterPool>(rr);
      group.stage = rr.I32();
      group.group = rr.I32();
      return group;
    });
    room.outcome = ROpt<QuestionOutcome>(
        r, [](BinReader& rr) { return REnum<QuestionOutcome>(rr); });
    return room;
  }
  /***************************************************************************
    函数名称：WStageEncounters
    功    能：W章节遭遇。
    输入参数：w：用于追加编码结果的写入器；encounters：遭遇。
    返 回 值：无。
    说    明：处理过程中调用 WStageMap、WEncounterPools、WVec。
   ***************************************************************************/
  static void WStageEncounters(BinWriter& w,
                               const StageEncounters& encounters) {
    WStageMap(w, encounters.map_);
    WEncounterPools(w, encounters.pools_);
    WVec(w, encounters.rooms_,
         [](BinWriter& ww, const std::optional<RoomResult>& room) {
           WOpt(ww, room, [](BinWriter& www, const RoomResult& value) {
             WRoomResult(www, value);
           });
         });
    WOpt(w, encounters.current_,
         [](BinWriter& ww, MapNodeId id) { WNodeId(ww, id); });
  }
  /***************************************************************************
    函数名称：RStageEncounters
    功    能：取得R章节遭遇。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：章节遭遇。
    说    明：处理过程中调用 RStageMap、REncounterPools。
   ***************************************************************************/
  static StageEncounters RStageEncounters(BinReader& r) {
    StageEncounters encounters(StageMap{}, 0);
    encounters.map_ = RStageMap(r);
    encounters.pools_ = REncounterPools(r);
    encounters.rooms_ = RVec<std::optional<RoomResult>>(r, [](BinReader& rr) {
      return ROpt<RoomResult>(rr,
                              [](BinReader& rrr) { return RRoomResult(rrr); });
    });
    encounters.current_ =
        ROpt<MapNodeId>(r, [](BinReader& rr) { return RNodeId(rr); });
    return encounters;
  }

  /***************************************************************************
    函数名称：WEventRoom
    功    能：W事件房间。
    输入参数：w：用于追加编码结果的写入器；room：房间标识。
    返 回 值：无。
    说    明：处理过程中调用 WEnum、w.U32、WPlayerId。
   ***************************************************************************/
  static void WEventRoom(BinWriter& w, const EventRoom& room) {
    WEnum(w, room.id);
    WEnum(w, room.phase);
    w.U32(static_cast<std::uint32_t>(room.votes.size()));
    for (const auto& vote : room.votes) {
      WPlayerId(w, vote.first);
      w.U64(static_cast<std::uint64_t>(vote.second));
    }
    WOpt(w, room.choice, [](BinWriter& ww, std::size_t value) {
      ww.U64(static_cast<std::uint64_t>(value));
    });
    w.Bool(room.rematch);
    WOpt(w, room.battle,
         [](BinWriter& ww, battle::BattleId id) { WBattleId(ww, id); });
    w.U32(room.victoryRound);
  }
  /***************************************************************************
    函数名称：REventRoom
    功    能：取得R事件房间。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：事件房间。
    说    明：处理过程中调用 r.U32、r.ok、RPlayerId。
   ***************************************************************************/
  static EventRoom REventRoom(BinReader& r) {
    EventRoom room;
    room.id = REnum<EventId>(r);
    room.phase = REnum<EventPhase>(r);
    const std::uint32_t votes = r.U32();
    for (std::uint32_t i = 0; i < votes && r.ok(); ++i) {
      const auto player = RPlayerId(r);
      room.votes[player] = static_cast<std::size_t>(r.U64());
    }
    room.choice = ROpt<std::size_t>(
        r, [](BinReader& rr) { return static_cast<std::size_t>(rr.U64()); });
    room.rematch = r.Bool();
    room.battle =
        ROpt<battle::BattleId>(r, [](BinReader& rr) { return RBattleId(rr); });
    room.victoryRound = r.U32();
    return room;
  }
  /***************************************************************************
    函数名称：WEventChange
    功    能：W事件变化。
    输入参数：w：用于追加编码结果的写入器；change：本次变化。
    返 回 值：无。
    说    明：处理过程中调用 WPlayerId、w.I32、WOpt。
   ***************************************************************************/
  static void WEventChange(BinWriter& w, const EventChange& change) {
    WPlayerId(w, change.player);
    w.I32(change.hpDelta);
    w.I32(change.maxHpDelta);
    w.I32(change.goldDelta);
    WOpt(w, change.changedDeck,
         [](BinWriter& ww, const std::vector<DeckEntry>& deck) {
           WVec(ww, deck, [](BinWriter& www, const DeckEntry& entry) {
             WDeckEntry(www, entry);
           });
         });
    WOpt(w, change.eventRelic,
         [](BinWriter& ww, battle::RelicDefinitionId id) { WRelicId(ww, id); });
    WVec(w, change.cardOffers,
         [](BinWriter& ww, const std::vector<DeckEntry>& offer) {
           WVec(ww, offer, [](BinWriter& www, const DeckEntry& entry) {
             WDeckEntry(www, entry);
           });
         });
    WOpt(w, change.request,
         [](BinWriter& ww, EventRequest request) { WEnum(ww, request); });
    w.U64(static_cast<std::uint64_t>(change.option));
    WOpt(w, change.soldCard, [](BinWriter& ww, std::size_t value) {
      ww.U64(static_cast<std::uint64_t>(value));
    });
    WOpt(w, change.tradedRelic,
         [](BinWriter& ww, battle::RelicDefinitionId id) { WRelicId(ww, id); });
  }
  /***************************************************************************
    函数名称：REventChange
    功    能：取得R事件变化。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：事件变化。
    说    明：处理过程中调用 RPlayerId、r.I32、r.U64。
   ***************************************************************************/
  static EventChange REventChange(BinReader& r) {
    EventChange change;
    change.player = RPlayerId(r);
    change.hpDelta = r.I32();
    change.maxHpDelta = r.I32();
    change.goldDelta = r.I32();
    change.changedDeck = ROpt<std::vector<DeckEntry>>(r, [](BinReader& rr) {
      return RVec<DeckEntry>(rr,
                             [](BinReader& rrr) { return RDeckEntry(rrr); });
    });
    change.eventRelic = ROpt<battle::RelicDefinitionId>(
        r, [](BinReader& rr) { return RRelicId(rr); });
    change.cardOffers = RVec<std::vector<DeckEntry>>(r, [](BinReader& rr) {
      return RVec<DeckEntry>(rr,
                             [](BinReader& rrr) { return RDeckEntry(rrr); });
    });
    change.request = ROpt<EventRequest>(
        r, [](BinReader& rr) { return REnum<EventRequest>(rr); });
    change.option = static_cast<std::size_t>(r.U64());
    change.soldCard = ROpt<std::size_t>(
        r, [](BinReader& rr) { return static_cast<std::size_t>(rr.U64()); });
    change.tradedRelic = ROpt<battle::RelicDefinitionId>(
        r, [](BinReader& rr) { return RRelicId(rr); });
    return change;
  }
  /***************************************************************************
    函数名称：WEventResult
    功    能：W事件结果。
    输入参数：w：用于追加编码结果的写入器；result：上一步的处理结果。
    返 回 值：无。
    说    明：处理过程中调用 WEnum、WOpt、WVec。
   ***************************************************************************/
  static void WEventResult(BinWriter& w, const EventResult& result) {
    WEnum(w, result.id);
    WOpt(w, result.option, [](BinWriter& ww, std::size_t value) {
      ww.U64(static_cast<std::uint64_t>(value));
    });
    WVec(w, result.changes, [](BinWriter& ww, const EventChange& change) {
      WEventChange(ww, change);
    });
  }
  /***************************************************************************
    函数名称：REventResult
    功    能：取得R事件结果。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：事件结果。
    说    明：由 SaveLoadAccess 提供，调用时无需实例。
   ***************************************************************************/
  static EventResult REventResult(BinReader& r) {
    EventResult result;
    result.id = REnum<EventId>(r);
    result.option = ROpt<std::size_t>(
        r, [](BinReader& rr) { return static_cast<std::size_t>(rr.U64()); });
    result.changes =
        RVec<EventChange>(r, [](BinReader& rr) { return REventChange(rr); });
    return result;
  }
  /***************************************************************************
    函数名称：WEventRun
    功    能：W事件执行。
    输入参数：w：用于追加编码结果的写入器；run：所属的事件与房间进度。
    返 回 值：无。
    说    明：处理过程中调用 WStageEncounters、WRandom、WSet。
   ***************************************************************************/
  static void WEventRun(BinWriter& w, const EventRun& run) {
    WStageEncounters(w, run.rooms_);
    WRandom(w, run.random_);
    WSet(w, run.seen_, [](BinWriter& ww, EventId id) { WEnum(ww, id); });
    w.Bool(run.playableOnly_);
    WVec(w, run.seats_,
         [](BinWriter& ww, battle::PlayerId id) { WPlayerId(ww, id); });
    w.U32(static_cast<std::uint32_t>(run.events_.size()));
    for (const auto& event : run.events_) {
      WNodeId(w, event.first);
      WEventRoom(w, event.second);
    }
    w.U32(static_cast<std::uint32_t>(run.receipts_.size()));
    for (const auto& receipt : run.receipts_) {
      WNodeId(w, receipt.first);
      WEventResult(w, receipt.second);
    }
    WSet(w, run.started_,
         [](BinWriter& ww, battle::BattleId id) { WBattleId(ww, id); });
  }
  /***************************************************************************
    函数名称：REventRun
    功    能：取得R事件执行。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：事件与房间进度。
    说    明：处理过程中调用 RStageEncounters、RRandom、r.Bool。
   ***************************************************************************/
  static EventRun REventRun(BinReader& r) {
    EventRun run(StageMap{}, 0);
    run.rooms_ = RStageEncounters(r);
    run.random_ = RRandom(r);
    run.seen_ =
        RSet<EventId>(r, [](BinReader& rr) { return REnum<EventId>(rr); });
    run.playableOnly_ = r.Bool();
    run.seats_ =
        RVec<battle::PlayerId>(r, [](BinReader& rr) { return RPlayerId(rr); });
    const std::uint32_t events = r.U32();
    for (std::uint32_t i = 0; i < events && r.ok(); ++i) {
      const MapNodeId node = RNodeId(r);
      run.events_[node] = REventRoom(r);
    }
    const std::uint32_t receipts = r.U32();
    for (std::uint32_t i = 0; i < receipts && r.ok(); ++i) {
      const MapNodeId node = RNodeId(r);
      run.receipts_[node] = REventResult(r);
    }
    run.started_ =
        RSet<battle::BattleId>(r, [](BinReader& rr) { return RBattleId(rr); });
    return run;
  }

  /***************************************************************************
    函数名称：WPotionInventory
    功    能：W药水库存。
    输入参数：w：用于追加编码结果的写入器；inventory：库存。
    返 回 值：无。
    说    明：处理过程中调用 w.Bool、WEnum、w.U64。
   ***************************************************************************/
  static void WPotionInventory(BinWriter& w, const PotionInventory& inventory) {
    w.Bool(inventory.canGainPotion);
    WEnum(w, inventory.character_);
    w.U64(static_cast<std::uint64_t>(inventory.capacity_));
    WVec(w, inventory.held_, [](BinWriter& ww, PotionId id) { WEnum(ww, id); });
    WOpt(w, inventory.pending_,
         [](BinWriter& ww, PotionId id) { WEnum(ww, id); });
  }
  /***************************************************************************
    函数名称：RPotionInventory
    功    能：取得R药水库存。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：药水库存。
    说    明：处理过程中调用 r.Bool、r.U64。
   ***************************************************************************/
  static PotionInventory RPotionInventory(BinReader& r) {
    const bool canGain = r.Bool();
    const CardPool character = REnum<CardPool>(r);
    const auto capacity = static_cast<std::size_t>(r.U64());
    PotionInventory inventory(character, capacity);
    inventory.canGainPotion = canGain;
    inventory.held_ =
        RVec<PotionId>(r, [](BinReader& rr) { return REnum<PotionId>(rr); });
    inventory.pending_ =
        ROpt<PotionId>(r, [](BinReader& rr) { return REnum<PotionId>(rr); });
    return inventory;
  }

  /***************************************************************************
    函数名称：WRelicPool
    功    能：W遗物候选池。
    输入参数：w：用于追加编码结果的写入器；pool：可选条目的候选池。
    返 回 值：无。
    说    明：处理过程中调用 WSet。
   ***************************************************************************/
  static void WRelicPool(BinWriter& w, const RelicPool& pool) {
    WSet(w, pool.seen_,
         [](BinWriter& ww, battle::RelicDefinitionId id) { WRelicId(ww, id); });
  }
  /***************************************************************************
    函数名称：RRelicPool
    功    能：取得R遗物候选池。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：遗物候选池。
    说    明：由 SaveLoadAccess 提供，调用时无需实例。
   ***************************************************************************/
  static RelicPool RRelicPool(BinReader& r) {
    RelicPool pool;
    pool.seen_ = RSet<battle::RelicDefinitionId>(
        r, [](BinReader& rr) { return RRelicId(rr); });
    return pool;
  }

  /***************************************************************************
    函数名称：WBossCardOffer
    功    能：W首领牌候选奖励。
    输入参数：w：用于追加编码结果的写入器；offer：本次展示的奖励候选。
    返 回 值：无。
    说    明：处理过程中调用 WEnum、WVec、w.Bool。
   ***************************************************************************/
  static void WBossCardOffer(BinWriter& w, const BossCardOffer& offer) {
    WEnum(w, offer.boss);
    WVec(w, offer.choices,
         [](BinWriter& ww, const DeckEntry& entry) { WDeckEntry(ww, entry); });
    w.Bool(offer.resolved);
    WOpt(w, offer.selected, [](BinWriter& ww, std::size_t value) {
      ww.U64(static_cast<std::uint64_t>(value));
    });
  }
  /***************************************************************************
    函数名称：RBossCardOffer
    功    能：取得R首领牌候选奖励。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：首领牌候选奖励。
    说    明：处理过程中调用 r.Bool。
   ***************************************************************************/
  static BossCardOffer RBossCardOffer(BinReader& r) {
    BossCardOffer offer;
    offer.boss = REnum<StageBoss>(r);
    offer.choices =
        RVec<DeckEntry>(r, [](BinReader& rr) { return RDeckEntry(rr); });
    offer.resolved = r.Bool();
    offer.selected = ROpt<std::size_t>(
        r, [](BinReader& rr) { return static_cast<std::size_t>(rr.U64()); });
    return offer;
  }
  /***************************************************************************
    函数名称：WBossRelicOffer
    功    能：W首领遗物候选奖励。
    输入参数：w：用于追加编码结果的写入器；offer：本次展示的奖励候选。
    返 回 值：无。
    说    明：处理过程中调用 WEnum、WRelicId、WVec。
   ***************************************************************************/
  static void WBossRelicOffer(BinWriter& w, const BossRelicOffer& offer) {
    WEnum(w, offer.boss);
    for (const auto id : offer.relics) {
      WRelicId(w, id);
    }
    WVec(w, offer.stampTargets, [](BinWriter& ww, battle::CardDefinitionId id) {
      WCardDefId(ww, id);
    });
    WOpt(w, offer.selected,
         [](BinWriter& ww, battle::RelicDefinitionId id) { WRelicId(ww, id); });
  }
  /***************************************************************************
    函数名称：RBossRelicOffer
    功    能：取得R首领遗物候选奖励。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：首领遗物候选。
    说    明：处理过程中调用 RRelicId。
   ***************************************************************************/
  static BossRelicOffer RBossRelicOffer(BinReader& r) {
    BossRelicOffer offer;
    offer.boss = REnum<StageBoss>(r);
    for (auto& id : offer.relics) {
      id = RRelicId(r);
    }
    offer.stampTargets = RVec<battle::CardDefinitionId>(
        r, [](BinReader& rr) { return RCardDefId(rr); });
    offer.selected = ROpt<battle::RelicDefinitionId>(
        r, [](BinReader& rr) { return RRelicId(rr); });
    return offer;
  }
  /***************************************************************************
    函数名称：WBossRewards
    功    能：W首领奖励。
    输入参数：w：用于追加编码结果的写入器；rewards：奖励。
    返 回 值：无。
    说    明：处理过程中调用 WOpt。
   ***************************************************************************/
  static void WBossRewards(BinWriter& w, const BossRewards& rewards) {
    for (const auto& offer : rewards.cards_) {
      WOpt(w, offer, [](BinWriter& ww, const BossCardOffer& value) {
        WBossCardOffer(ww, value);
      });
    }
    for (const auto& offer : rewards.history_) {
      WOpt(w, offer, [](BinWriter& ww, const BossRelicOffer& value) {
        WBossRelicOffer(ww, value);
      });
    }
  }
  /***************************************************************************
    函数名称：RBossRewards
    功    能：取得R首领奖励。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：首领奖励。
    说    明：按容器中的顺序逐项处理。
   ***************************************************************************/
  static BossRewards RBossRewards(BinReader& r) {
    BossRewards rewards;
    for (auto& offer : rewards.cards_) {
      offer = ROpt<BossCardOffer>(
          r, [](BinReader& rr) { return RBossCardOffer(rr); });
    }
    for (auto& offer : rewards.history_) {
      offer = ROpt<BossRelicOffer>(
          r, [](BinReader& rr) { return RBossRelicOffer(rr); });
    }
    return rewards;
  }

  /***************************************************************************
    函数名称：WShopStock
    功    能：W商店库存。
    输入参数：w：用于追加编码结果的写入器；stock：库存。
    返 回 值：无。
    说    明：处理过程中调用 WVec。
   ***************************************************************************/
  static void WShopStock(BinWriter& w, const ShopStock& stock) {
    WVec(w, stock.cards, [](BinWriter& ww, const ShopCardSlot& slot) {
      WDeckEntry(ww, slot.card);
      ww.I32(slot.price);
      ww.Bool(slot.sold);
      ww.Bool(slot.halfPriceCard);
    });
    WVec(w, stock.potions, [](BinWriter& ww, const ShopPotionSlot& slot) {
      WEnum(ww, slot.potion);
      ww.I32(slot.price);
      ww.Bool(slot.sold);
    });
  }
  /***************************************************************************
    函数名称：RShopStock
    功    能：取得R商店库存。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：当前房间商品清单。
    说    明：由 SaveLoadAccess 提供，调用时无需实例。
   ***************************************************************************/
  static ShopStock RShopStock(BinReader& r) {
    ShopStock stock;
    stock.cards = RVec<ShopCardSlot>(r, [](BinReader& rr) {
      ShopCardSlot slot;
      slot.card = RDeckEntry(rr);
      slot.price = rr.I32();
      slot.sold = rr.Bool();
      slot.halfPriceCard = rr.Bool();
      return slot;
    });
    stock.potions = RVec<ShopPotionSlot>(r, [](BinReader& rr) {
      ShopPotionSlot slot;
      slot.potion = REnum<PotionId>(rr);
      slot.price = rr.I32();
      slot.sold = rr.Bool();
      return slot;
    });
    return stock;
  }
  /***************************************************************************
    函数名称：WRelicOffer
    功    能：W遗物候选奖励。
    输入参数：w：用于追加编码结果的写入器；offer：本次展示的奖励候选。
    返 回 值：无。
    说    明：处理过程中调用 WEnum、WVec、w.Bool。
   ***************************************************************************/
  static void WRelicOffer(BinWriter& w, const RelicOffer& offer) {
    WEnum(w, offer.room);
    WVec(w, offer.slots, [](BinWriter& ww, const RelicSlot& slot) {
      WRelicId(ww, slot.id);
      ww.I32(slot.price);
      ww.Bool(slot.taken);
    });
    w.Bool(offer.closed);
  }
  /***************************************************************************
    函数名称：RRelicOffer
    功    能：取得R遗物候选奖励。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：遗物候选及价格。
    说    明：处理过程中调用 r.Bool。
   ***************************************************************************/
  static RelicOffer RRelicOffer(BinReader& r) {
    RelicOffer offer;
    offer.room = REnum<RelicRoom>(r);
    offer.slots = RVec<RelicSlot>(r, [](BinReader& rr) {
      RelicSlot slot;
      slot.id = RRelicId(rr);
      slot.price = rr.I32();
      slot.taken = rr.Bool();
      return slot;
    });
    offer.closed = r.Bool();
    return offer;
  }
  /***************************************************************************
    函数名称：WPendingBenefit
    功    能：W待处理收益。
    输入参数：w：用于追加编码结果的写入器；benefit：收益。
    返 回 值：无。
    说    明：处理过程中调用 WEnum、w.U64、w.U32。
   ***************************************************************************/
  static void WPendingBenefit(BinWriter& w, const PendingBenefit& benefit) {
    WEnum(w, benefit.event);
    w.U64(static_cast<std::uint64_t>(benefit.option));
    WEnum(w, benefit.request);
    w.U32(benefit.remaining);
  }
  /***************************************************************************
    函数名称：RPendingBenefit
    功    能：取得R待处理收益。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：待处理收益。
    说    明：处理过程中调用 r.U64、r.U32。
   ***************************************************************************/
  static PendingBenefit RPendingBenefit(BinReader& r) {
    PendingBenefit benefit;
    benefit.event = REnum<EventId>(r);
    benefit.option = static_cast<std::size_t>(r.U64());
    benefit.request = REnum<EventRequest>(r);
    benefit.remaining = r.U32();
    return benefit;
  }
  /***************************************************************************
    函数名称：WSeatAssets
    功    能：W席位资源。
    输入参数：w：用于追加编码结果的写入器；assets：席位持有的资源。
    返 回 值：无。
    说    明：处理过程中调用 WEnum、WSet、w.I32。
   ***************************************************************************/
  static void WSeatAssets(BinWriter& w, const SeatAssets& assets) {
    WEnum(w, assets.character);
    WSet(w, assets.relics,
         [](BinWriter& ww, battle::RelicDefinitionId id) { WRelicId(ww, id); });
    w.I32(assets.potionSlots);
    WOpt(w, assets.startingPotion,
         [](BinWriter& ww, Rarity rarity) { WEnum(ww, rarity); });
    WVec(w, assets.pending, [](BinWriter& ww, const PendingBenefit& benefit) {
      WPendingBenefit(ww, benefit);
    });
    WPotionInventory(w, assets.potions);
    WVec(w, assets.mapPotions,
         [](BinWriter& ww, Rarity rarity) { WEnum(ww, rarity); });
    WRelicPool(w, assets.pool);
    w.I32(assets.placeholders);
    w.I32(assets.newCards);
    w.Bool(assets.upgradeNextReward);
    w.Bool(assets.spentInShop);
    WSet(w, assets.removalShops,
         [](BinWriter& ww, const std::pair<int, MapNodeId>& key) {
           WRoomKey(ww, key);
         });
    w.U32(static_cast<std::uint32_t>(assets.relicOffers.size()));
    for (const auto& offer : assets.relicOffers) {
      WRoomKey(w, offer.first);
      WRelicOffer(w, offer.second);
    }
    WVec(w, assets.acquisitionOrder,
         [](BinWriter& ww, battle::RelicDefinitionId id) { WRelicId(ww, id); });
    WBossRewards(w, assets.bosses);
    w.U32(static_cast<std::uint32_t>(assets.shops.size()));
    for (const auto& shop : assets.shops) {
      WRoomKey(w, shop.first);
      WShopStock(w, shop.second);
    }
    WVec(w, assets.drops, [](BinWriter& ww, PotionId id) { WEnum(ww, id); });
    w.Bool(assets.showingDrop);
    w.U32(assets.potionRolls);
  }
  /***************************************************************************
    函数名称：RSeatAssets
    功    能：取得R席位资源。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：席位资源。
    说    明：处理过程中调用 r.I32、RPotionInventory、RRelicPool。
   ***************************************************************************/
  static SeatAssets RSeatAssets(BinReader& r) {
    SeatAssets assets;
    assets.character = REnum<battle::CharacterDefinitionId>(r);
    assets.relics = RSet<battle::RelicDefinitionId>(
        r, [](BinReader& rr) { return RRelicId(rr); });
    assets.potionSlots = r.I32();
    assets.startingPotion =
        ROpt<Rarity>(r, [](BinReader& rr) { return REnum<Rarity>(rr); });
    assets.pending = RVec<PendingBenefit>(
        r, [](BinReader& rr) { return RPendingBenefit(rr); });
    assets.potions = RPotionInventory(r);
    assets.mapPotions =
        RVec<Rarity>(r, [](BinReader& rr) { return REnum<Rarity>(rr); });
    assets.pool = RRelicPool(r);
    assets.placeholders = r.I32();
    assets.newCards = r.I32();
    assets.upgradeNextReward = r.Bool();
    assets.spentInShop = r.Bool();
    assets.removalShops = RSet<std::pair<int, MapNodeId>>(
        r, [](BinReader& rr) { return RRoomKey(rr); });
    const std::uint32_t relicOffers = r.U32();
    for (std::uint32_t i = 0; i < relicOffers && r.ok(); ++i) {
      const auto key = RRoomKey(r);
      assets.relicOffers[key] = RRelicOffer(r);
    }
    assets.acquisitionOrder = RVec<battle::RelicDefinitionId>(
        r, [](BinReader& rr) { return RRelicId(rr); });
    assets.bosses = RBossRewards(r);
    const std::uint32_t shops = r.U32();
    for (std::uint32_t i = 0; i < shops && r.ok(); ++i) {
      const auto key = RRoomKey(r);
      assets.shops[key] = RShopStock(r);
    }
    assets.drops =
        RVec<PotionId>(r, [](BinReader& rr) { return REnum<PotionId>(rr); });
    assets.showingDrop = r.Bool();
    assets.potionRolls = r.U32();
    return assets;
  }
  /***************************************************************************
    函数名称：WEventPlayer
    功    能：W事件玩家。
    输入参数：w：用于追加编码结果的写入器；player：玩家冒险数据。
    返 回 值：无。
    说    明：处理过程中调用 WPlayerId、w.I32、WEnum。
   ***************************************************************************/
  static void WEventPlayer(BinWriter& w, const EventPlayer& player) {
    WPlayerId(w, player.player);
    w.I32(player.hp);
    w.I32(player.maxHp);
    w.I32(player.gold);
    WEnum(w, player.character);
    WVec(w, player.deck,
         [](BinWriter& ww, const DeckEntry& entry) { WDeckEntry(ww, entry); });
    w.Bool(player.canGainGold);
    w.Bool(player.canGainPotion);
    w.Bool(player.hasUncommonRelic);
    w.I32(player.eliteWins);
    w.Bool(player.canAddCard);
    w.Bool(player.hasCommonRelic);
    WSet(w, player.tradeableRelics,
         [](BinWriter& ww, battle::RelicDefinitionId id) { WRelicId(ww, id); });
  }
  /***************************************************************************
    函数名称：REventPlayer
    功    能：取得R事件玩家。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：玩家冒险数据。
    说    明：处理过程中调用 RPlayerId、r.I32、r.Bool。
   ***************************************************************************/
  static EventPlayer REventPlayer(BinReader& r) {
    EventPlayer player;
    player.player = RPlayerId(r);
    player.hp = r.I32();
    player.maxHp = r.I32();
    player.gold = r.I32();
    player.character = REnum<CardPool>(r);
    player.deck =
        RVec<DeckEntry>(r, [](BinReader& rr) { return RDeckEntry(rr); });
    player.canGainGold = r.Bool();
    player.canGainPotion = r.Bool();
    player.hasUncommonRelic = r.Bool();
    player.eliteWins = r.I32();
    player.canAddCard = r.Bool();
    player.hasCommonRelic = r.Bool();
    player.tradeableRelics = RSet<battle::RelicDefinitionId>(
        r, [](BinReader& rr) { return RRelicId(rr); });
    return player;
  }
  /***************************************************************************
    函数名称：WAdventureResources
    功    能：W冒险资源。
    输入参数：w：用于追加编码结果的写入器；resources：各席位的冒险资源。
    返 回 值：无。
    说    明：处理过程中调用 w.U64、WSet、WVec。
   ***************************************************************************/
  static void WAdventureResources(BinWriter& w,
                                  const AdventureResources& resources) {
    w.U64(resources.seed_);
    WSet(w, resources.disabledUncommon_,
         [](BinWriter& ww, battle::PlayerId id) { WPlayerId(ww, id); });
    WVec(w, resources.players_, [](BinWriter& ww, const EventPlayer& player) {
      WEventPlayer(ww, player);
    });
    w.U32(static_cast<std::uint32_t>(resources.assets_.size()));
    for (const auto& asset : resources.assets_) {
      WPlayerId(w, asset.first);
      WSeatAssets(w, asset.second);
    }
    WSet(w, resources.settled_,
         [](BinWriter& ww, EventId id) { WEnum(ww, id); });
    WOpt(w, resources.offering_,
         [](BinWriter& ww, EventId id) { WEnum(ww, id); });
    w.U32(static_cast<std::uint32_t>(resources.offers_.size()));
    for (const auto& offer : resources.offers_) {
      WPlayerId(w, offer.first.first);
      w.U64(static_cast<std::uint64_t>(offer.first.second));
      WVec(w, offer.second, [](BinWriter& ww, const DeckEntry& entry) {
        WDeckEntry(ww, entry);
      });
    }
    WSet(w, resources.visitedCamps_,
         [](BinWriter& ww, const std::pair<int, MapNodeId>& key) {
           WRoomKey(ww, key);
         });
    WOpt(w, resources.camp_,
         [](BinWriter& ww, const std::pair<int, MapNodeId>& key) {
           WRoomKey(ww, key);
         });
    WSet(w, resources.campChoices_,
         [](BinWriter& ww, battle::PlayerId id) { WPlayerId(ww, id); });
  }
  /***************************************************************************
    函数名称：RAdventureResources
    功    能：取得R冒险资源。
    输入参数：r：从当前游标读取字节的读取器。
    返 回 值：冒险资源。
    说    明：处理过程中调用 r.U64、r.U32、r.ok。
   ***************************************************************************/
  static AdventureResources RAdventureResources(BinReader& r) {
    AdventureResources resources;
    resources.seed_ = r.U64();
    resources.disabledUncommon_ =
        RSet<battle::PlayerId>(r, [](BinReader& rr) { return RPlayerId(rr); });
    resources.players_ =
        RVec<EventPlayer>(r, [](BinReader& rr) { return REventPlayer(rr); });
    const std::uint32_t assets = r.U32();
    for (std::uint32_t i = 0; i < assets && r.ok(); ++i) {
      const auto player = RPlayerId(r);
      resources.assets_[player] = RSeatAssets(r);
    }
    resources.settled_ =
        RSet<EventId>(r, [](BinReader& rr) { return REnum<EventId>(rr); });
    resources.offering_ =
        ROpt<EventId>(r, [](BinReader& rr) { return REnum<EventId>(rr); });
    const std::uint32_t offers = r.U32();
    for (std::uint32_t i = 0; i < offers && r.ok(); ++i) {
      const auto player = RPlayerId(r);
      const auto index = static_cast<std::size_t>(r.U64());
      resources.offers_[{player, index}] =
          RVec<DeckEntry>(r, [](BinReader& rr) { return RDeckEntry(rr); });
    }
    resources.visitedCamps_ = RSet<std::pair<int, MapNodeId>>(
        r, [](BinReader& rr) { return RRoomKey(rr); });
    resources.camp_ = ROpt<std::pair<int, MapNodeId>>(
        r, [](BinReader& rr) { return RRoomKey(rr); });
    resources.campChoices_ =
        RSet<battle::PlayerId>(r, [](BinReader& rr) { return RPlayerId(rr); });
    return resources;
  }

  /***************************************************************************
    函数名称：EncodeCheckpoint
    功    能：编码检查点。
    输入参数：checkpoint：用于恢复进度的检查点。
    返 回 值：编码检查点对应的文本。
    说    明：处理过程中调用 w.U64、WAdventureResources、WEventRun。
   ***************************************************************************/
  static std::string EncodeCheckpoint(const AdventureCheckpoint& checkpoint) {
    BinWriter w;
    w.U64(checkpoint.seed);
    WAdventureResources(w, checkpoint.resources);
    WEventRun(w, checkpoint.rooms);
    w.I32(checkpoint.balance.normalGoldMin);
    w.I32(checkpoint.balance.normalGoldMax);
    w.I32(checkpoint.balance.eliteGoldMin);
    w.I32(checkpoint.balance.eliteGoldMax);
    w.I32(checkpoint.balance.potionChance);
    WSet(w, checkpoint.usedBattles,
         [](BinWriter& ww, battle::BattleId id) { WBattleId(ww, id); });
    w.Bool(checkpoint.battleCleared);
    w.Bool(checkpoint.won);
    WOpt(w, checkpoint.retrySeed,
         [](BinWriter& ww, std::uint64_t value) { ww.U64(value); });
    w.U32(kCardCarryVersion);
    for (const auto& seat : checkpoint.resources.assets_) {
      w.I32(seat.second.nextBattleEnergy);
      w.I32(seat.second.nextBattleDraw);
    }
    w.U32(0x504F5431u);  // 可选药水扩展 POT1；旧档缺段时蜥蜴尾巴未消费。
    for (const auto& seat : checkpoint.resources.assets_)
      w.Bool(seat.second.lizardTailSpent);
    if (checkpoint.statistics) {
      if (checkpoint.statistics->active || checkpoint.statistics->abandoned)
        return {};
      const auto bytes = EncodeRunStatistics(*checkpoint.statistics);
      if (bytes.empty() || bytes.size() > kMaxStatisticsBytes) return {};
      w.U32(kRunStatisticsTag);
      w.Str(bytes);
    }
    return w.data;
  }
  /***************************************************************************
    函数名称：DecodeCheckpoint
    功    能：解码检查点。
    输入参数：data：待处理的数据。
    返 回 值：恢复冒险所需的检查点，未取得结果时为空。
    说    明：处理过程中调用 r.U64、RAdventureResources、REventRun。
   ***************************************************************************/
  static std::optional<AdventureCheckpoint> DecodeCheckpoint(
      const std::string& data) {
    BinReader r(data);
    const std::uint64_t seed = r.U64();
    AdventureResources resources = RAdventureResources(r);
    EventRun rooms = REventRun(r);
    AdventureBalance balance;
    balance.normalGoldMin = r.I32();
    balance.normalGoldMax = r.I32();
    balance.eliteGoldMin = r.I32();
    balance.eliteGoldMax = r.I32();
    balance.potionChance = r.I32();
    auto usedBattles =
        RSet<battle::BattleId>(r, [](BinReader& rr) { return RBattleId(rr); });
    const bool battleCleared = r.Bool();
    const bool won = r.Bool();
    auto retrySeed =
        ROpt<std::uint64_t>(r, [](BinReader& rr) { return rr.U64(); });
    if (!r.Done()) {
      if (r.U32() != kCardCarryVersion) return std::nullopt;
      for (auto& seat : resources.assets_) {
        auto& assets = seat.second;
        assets.nextBattleEnergy = r.I32();
        assets.nextBattleDraw = r.I32();
        // 每场至多 64 个敌人，势如破竹每次真斩杀获 1 能、1 或 2 抽。
        if (assets.nextBattleEnergy < 0 || assets.nextBattleEnergy > 64 ||
            assets.nextBattleDraw < assets.nextBattleEnergy ||
            assets.nextBattleDraw > 2 * assets.nextBattleEnergy)
          return std::nullopt;
      }
    }
    if (!r.Done()) {
      if (r.U32() != 0x504F5431u) return std::nullopt;
      for (auto& seat : resources.assets_)
        seat.second.lizardTailSpent = r.Bool();
    }
    std::optional<RunStatistics> statistics;
    if (!r.Done()) {
      if (r.U32() != kRunStatisticsTag) return std::nullopt;
      const auto size = r.U32();
      if (size == 0 || size > kMaxStatisticsBytes) return std::nullopt;
      const auto bytes = r.Bytes(size);
      if (!r.Done()) return std::nullopt;
      statistics = DecodeRunStatistics(bytes);
      if (!statistics || statistics->active || statistics->abandoned)
        return std::nullopt;
    }
    return AdventureCheckpoint{seed,
                               std::move(resources),
                               std::move(rooms),
                               balance,
                               std::move(usedBattles),
                               battleCleared,
                               won,
                               retrySeed,
                               std::move(statistics)};
  }
};

}  // namespace cts::content

namespace cts::content {

/***************************************************************************
  函数名称：EncodeAdventure
  功    能：编码可保存的冒险检查点。
  输入参数：checkpoint：用于恢复进度的检查点。
  返 回 值：可写入磁盘的字节串。
  说    明：调用方负责实际文件写入。
 ***************************************************************************/
std::string EncodeAdventure(const AdventureCheckpoint& checkpoint) {
  return SaveLoadAccess::EncodeCheckpoint(checkpoint);
}

/***************************************************************************
  函数名称：DecodeAdventure
  功    能：解析并校验冒险存档。
  输入参数：data：待处理的数据。
  返 回 值：恢复所需的检查点，数据无效时为空。
  说    明：先校验数据，再将结果交给冒险流程。
 ***************************************************************************/
std::optional<AdventureCheckpoint> DecodeAdventure(const std::string& data) {
  return SaveLoadAccess::DecodeCheckpoint(data);
}

}  // namespace cts::content
