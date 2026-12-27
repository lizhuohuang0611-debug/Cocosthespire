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
constexpr std::uint32_t kRunStatisticsTag = 0x31545352u; // "RST1", little-endian.

class BinWriter
{
public:
    std::string data;

    void U8(std::uint8_t value)
    {
        data.push_back(static_cast<char>(value));
    }
    void Bool(bool value)
    {
        U8(value ? 1u : 0u);
    }
    void U32(std::uint32_t value)
    {
        for (int i = 0; i < 4; ++i)
        {
            U8(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
        }
    }
    void I32(std::int32_t value)
    {
        U32(static_cast<std::uint32_t>(value));
    }
    void U64(std::uint64_t value)
    {
        for (int i = 0; i < 8; ++i)
        {
            U8(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFu));
        }
    }
    void Str(const std::string& value)
    {
        U32(static_cast<std::uint32_t>(value.size()));
        data.append(value);
    }
};

class BinReader
{
public:
    explicit BinReader(const std::string& data) : data_(data)
    {
    }

    std::uint8_t U8()
    {
        if (!ok_ || pos_ + 1 > data_.size())
        {
            ok_ = false;
            return 0;
        }
        return static_cast<std::uint8_t>(data_[pos_++]);
    }
    bool Bool()
    {
        return U8() != 0;
    }
    std::uint32_t U32()
    {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; ++i)
        {
            value |= static_cast<std::uint32_t>(U8()) << (8 * i);
        }
        return value;
    }
    std::int32_t I32()
    {
        return static_cast<std::int32_t>(U32());
    }
    std::uint64_t U64()
    {
        std::uint64_t value = 0;
        for (int i = 0; i < 8; ++i)
        {
            value |= static_cast<std::uint64_t>(U8()) << (8 * i);
        }
        return value;
    }
    std::string Str()
    {
        const std::uint32_t size = U32();
        return Bytes(size);
    }
    std::string Bytes(std::size_t size)
    {
        if (!ok_ || pos_ + size > data_.size())
        {
            ok_ = false;
            return {};
        }
        std::string value = data_.substr(pos_, size);
        pos_ += size;
        return value;
    }
    bool ok() const
    {
        return ok_;
    }
    bool Done() const
    {
        return ok_ && pos_ == data_.size();
    }
    void Fail()
    {
        ok_ = false;
    }

private:
    const std::string& data_;
    std::size_t pos_ = 0;
    bool ok_ = true;
};

} // namespace

namespace cts::content {

struct SaveLoadAccess
{
    using DeckEntry = battle::DeckEntry;

    template <typename E>
    static void WEnum(BinWriter& w, E value)
    {
        w.U32(static_cast<std::uint32_t>(value));
    }
    template <typename E>
    static E REnum(BinReader& r)
    {
        return static_cast<E>(r.U32());
    }
    template <typename T, typename F>
    static void WVec(BinWriter& w, const std::vector<T>& values, F write)
    {
        w.U32(static_cast<std::uint32_t>(values.size()));
        for (const auto& value : values)
        {
            write(w, value);
        }
    }
    template <typename T, typename F>
    static std::vector<T> RVec(BinReader& r, F read)
    {
        const std::uint32_t count = r.U32();
        std::vector<T> values;
        if (count > 1000000u)
        {
            r.Fail();
            return values;
        }
        values.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i)
        {
            values.push_back(read(r));
        }
        return values;
    }
    template <typename T, typename F>
    static void WSet(BinWriter& w, const std::set<T>& values, F write)
    {
        w.U32(static_cast<std::uint32_t>(values.size()));
        for (const auto& value : values)
        {
            write(w, value);
        }
    }
    template <typename T, typename F>
    static std::set<T> RSet(BinReader& r, F read)
    {
        const std::uint32_t count = r.U32();
        std::set<T> values;
        if (count > 1000000u)
        {
            r.Fail();
            return values;
        }
        for (std::uint32_t i = 0; i < count; ++i)
        {
            values.insert(read(r));
        }
        return values;
    }
    template <typename T, typename F>
    static void WOpt(BinWriter& w, const std::optional<T>& value, F write)
    {
        w.Bool(value.has_value());
        if (value)
        {
            write(w, *value);
        }
    }
    template <typename T, typename F>
    static std::optional<T> ROpt(BinReader& r, F read)
    {
        if (!r.Bool())
        {
            return std::nullopt;
        }
        return read(r);
    }

    static void WPlayerId(BinWriter& w, battle::PlayerId id)
    {
        w.U64(static_cast<std::uint64_t>(id));
    }
    static battle::PlayerId RPlayerId(BinReader& r)
    {
        return static_cast<battle::PlayerId>(r.U64());
    }
    static void WRelicId(BinWriter& w, battle::RelicDefinitionId id)
    {
        w.U32(static_cast<std::uint32_t>(id));
    }
    static battle::RelicDefinitionId RRelicId(BinReader& r)
    {
        return static_cast<battle::RelicDefinitionId>(r.U32());
    }
    static void WCardDefId(BinWriter& w, battle::CardDefinitionId id)
    {
        w.U32(static_cast<std::uint32_t>(id));
    }
    static battle::CardDefinitionId RCardDefId(BinReader& r)
    {
        return static_cast<battle::CardDefinitionId>(r.U32());
    }
    static void WBattleId(BinWriter& w, battle::BattleId id)
    {
        w.U64(static_cast<std::uint64_t>(id));
    }
    static battle::BattleId RBattleId(BinReader& r)
    {
        return static_cast<battle::BattleId>(r.U64());
    }
    static void WRoomKey(BinWriter& w, const std::pair<int, MapNodeId>& key)
    {
        w.I32(key.first);
        w.U64(static_cast<std::uint64_t>(key.second));
    }
    static std::pair<int, MapNodeId> RRoomKey(BinReader& r)
    {
        const int stage = r.I32();
        const auto node = static_cast<MapNodeId>(r.U64());
        return {stage, node};
    }
    static void WNodeId(BinWriter& w, MapNodeId id)
    {
        w.U64(static_cast<std::uint64_t>(id));
    }
    static MapNodeId RNodeId(BinReader& r)
    {
        return static_cast<MapNodeId>(r.U64());
    }

    static void WDeckEntry(BinWriter& w, const DeckEntry& entry)
    {
        WCardDefId(w, entry.definition);
        w.Bool(entry.upgraded);
    }
    static DeckEntry RDeckEntry(BinReader& r)
    {
        DeckEntry entry;
        entry.definition = RCardDefId(r);
        entry.upgraded = r.Bool();
        return entry;
    }

    static void WRandom(BinWriter& w, const map_detail::Random& random)
    {
        std::ostringstream stream;
        stream << random.engine_;
        w.Str(stream.str());
    }
    static map_detail::Random RRandom(BinReader& r)
    {
        map_detail::Random random(0, 0, 0);
        std::istringstream stream(r.Str());
        stream >> random.engine_;
        if (stream.fail())
        {
            r.Fail();
        }
        return random;
    }

    static void WMapNode(BinWriter& w, const MapNode& node)
    {
        w.I32(node.column);
        w.I32(node.floor);
        WEnum(w, node.type);
        WVec(w, node.next, [](BinWriter& ww, MapNodeId id) { WNodeId(ww, id); });
    }
    static MapNode RMapNode(BinReader& r)
    {
        MapNode node;
        node.column = r.I32();
        node.floor = r.I32();
        node.type = REnum<RoomType>(r);
        node.next = RVec<MapNodeId>(r, [](BinReader& rr) { return RNodeId(rr); });
        return node;
    }
    static void WPath(BinWriter& w, const MapPath& path)
    {
        WVec(w, path, [](BinWriter& ww, MapNodeId id) { WNodeId(ww, id); });
    }
    static MapPath RPath(BinReader& r)
    {
        return RVec<MapNodeId>(r, [](BinReader& rr) { return RNodeId(rr); });
    }
    static void WStageMap(BinWriter& w, const StageMap& map)
    {
        w.I32(map.stage);
        WOpt(w, map.boss, [](BinWriter& ww, StageBoss boss) { WEnum(ww, boss); });
        WVec(w, map.nodes, [](BinWriter& ww, const MapNode& node) { WMapNode(ww, node); });
        WVec(w, map.mainPaths, [](BinWriter& ww, const MapPath& path) { WPath(ww, path); });
        WVec(w, map.fillBranches, [](BinWriter& ww, const MapPath& path) { WPath(ww, path); });
        WVec(w, map.extraBranches, [](BinWriter& ww, const MapPath& path) { WPath(ww, path); });
    }
    static StageMap RStageMap(BinReader& r)
    {
        StageMap map;
        map.stage = r.I32();
        map.boss = ROpt<StageBoss>(r, [](BinReader& rr) { return REnum<StageBoss>(rr); });
        map.nodes = RVec<MapNode>(r, [](BinReader& rr) { return RMapNode(rr); });
        map.mainPaths = RVec<MapPath>(r, [](BinReader& rr) { return RPath(rr); });
        map.fillBranches = RVec<MapPath>(r, [](BinReader& rr) { return RPath(rr); });
        map.extraBranches = RVec<MapPath>(r, [](BinReader& rr) { return RPath(rr); });
        return map;
    }

    static void WPool(BinWriter& w, const EncounterPools::Pool& pool)
    {
        w.I32(pool.remaining);
        for (int i = 0; i < 4; ++i)
        {
            w.I32(pool.groups[static_cast<std::size_t>(i)]);
        }
    }
    static EncounterPools::Pool RPool(BinReader& r)
    {
        EncounterPools::Pool pool{0};
        pool.remaining = r.I32();
        for (int i = 0; i < 4; ++i)
        {
            pool.groups[static_cast<std::size_t>(i)] = r.I32();
        }
        return pool;
    }
    static void WEncounterPools(BinWriter& w, const EncounterPools& pools)
    {
        w.I32(pools.stage_);
        WRandom(w, pools.random_);
        w.I32(pools.normalBattles_);
        w.I32(pools.questionBattleChance_);
        WPool(w, pools.weak_);
        WPool(w, pools.strong_);
        WPool(w, pools.elite_);
    }
    static EncounterPools REncounterPools(BinReader& r)
    {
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

    static void WRoomResult(BinWriter& w, const RoomResult& room)
    {
        WEnum(w, room.type);
        WOpt(w, room.encounter, [](BinWriter& ww, const EncounterGroup& group) {
            WEnum(ww, group.pool);
            ww.I32(group.stage);
            ww.I32(group.group);
        });
        WOpt(w, room.outcome, [](BinWriter& ww, QuestionOutcome outcome) {
            WEnum(ww, outcome);
        });
    }
    static RoomResult RRoomResult(BinReader& r)
    {
        RoomResult room;
        room.type = REnum<RoomType>(r);
        room.encounter = ROpt<EncounterGroup>(r, [](BinReader& rr) {
            EncounterGroup group;
            group.pool = REnum<EncounterPool>(rr);
            group.stage = rr.I32();
            group.group = rr.I32();
            return group;
        });
        room.outcome = ROpt<QuestionOutcome>(r, [](BinReader& rr) {
            return REnum<QuestionOutcome>(rr);
        });
        return room;
    }
    static void WStageEncounters(BinWriter& w, const StageEncounters& encounters)
    {
        WStageMap(w, encounters.map_);
        WEncounterPools(w, encounters.pools_);
        WVec(w, encounters.rooms_, [](BinWriter& ww, const std::optional<RoomResult>& room) {
            WOpt(ww, room, [](BinWriter& www, const RoomResult& value) {
                WRoomResult(www, value);
            });
        });
        WOpt(w, encounters.current_, [](BinWriter& ww, MapNodeId id) { WNodeId(ww, id); });
    }
    static StageEncounters RStageEncounters(BinReader& r)
    {
        StageEncounters encounters(StageMap{}, 0);
        encounters.map_ = RStageMap(r);
        encounters.pools_ = REncounterPools(r);
        encounters.rooms_ = RVec<std::optional<RoomResult>>(
            r, [](BinReader& rr) {
                return ROpt<RoomResult>(rr, [](BinReader& rrr) { return RRoomResult(rrr); });
            });
        encounters.current_ = ROpt<MapNodeId>(r, [](BinReader& rr) { return RNodeId(rr); });
        return encounters;
    }

    static void WEventRoom(BinWriter& w, const EventRoom& room)
    {
        WEnum(w, room.id);
        WEnum(w, room.phase);
        w.U32(static_cast<std::uint32_t>(room.votes.size()));
        for (const auto& vote : room.votes)
        {
            WPlayerId(w, vote.first);
            w.U64(static_cast<std::uint64_t>(vote.second));
        }
        WOpt(w, room.choice, [](BinWriter& ww, std::size_t value) {
            ww.U64(static_cast<std::uint64_t>(value));
        });
        w.Bool(room.rematch);
        WOpt(w, room.battle, [](BinWriter& ww, battle::BattleId id) { WBattleId(ww, id); });
        w.U32(room.victoryRound);
    }
    static EventRoom REventRoom(BinReader& r)
    {
        EventRoom room;
        room.id = REnum<EventId>(r);
        room.phase = REnum<EventPhase>(r);
        const std::uint32_t votes = r.U32();
        for (std::uint32_t i = 0; i < votes && r.ok(); ++i)
        {
            const auto player = RPlayerId(r);
            room.votes[player] = static_cast<std::size_t>(r.U64());
        }
        room.choice = ROpt<std::size_t>(r, [](BinReader& rr) {
            return static_cast<std::size_t>(rr.U64());
        });
        room.rematch = r.Bool();
        room.battle = ROpt<battle::BattleId>(r, [](BinReader& rr) { return RBattleId(rr); });
        room.victoryRound = r.U32();
        return room;
    }
    static void WEventChange(BinWriter& w, const EventChange& change)
    {
        WPlayerId(w, change.player);
        w.I32(change.hpDelta);
        w.I32(change.maxHpDelta);
        w.I32(change.goldDelta);
        WOpt(w, change.changedDeck, [](BinWriter& ww, const std::vector<DeckEntry>& deck) {
            WVec(ww, deck, [](BinWriter& www, const DeckEntry& entry) {
                WDeckEntry(www, entry);
            });
        });
        WOpt(w, change.eventRelic, [](BinWriter& ww, battle::RelicDefinitionId id) {
            WRelicId(ww, id);
        });
        WVec(w, change.cardOffers,
             [](BinWriter& ww, const std::vector<DeckEntry>& offer) {
                 WVec(ww, offer, [](BinWriter& www, const DeckEntry& entry) {
                     WDeckEntry(www, entry);
                 });
             });
        WOpt(w, change.request, [](BinWriter& ww, EventRequest request) {
            WEnum(ww, request);
        });
        w.U64(static_cast<std::uint64_t>(change.option));
        WOpt(w, change.soldCard, [](BinWriter& ww, std::size_t value) {
            ww.U64(static_cast<std::uint64_t>(value));
        });
        WOpt(w, change.tradedRelic, [](BinWriter& ww, battle::RelicDefinitionId id) {
            WRelicId(ww, id);
        });
    }
    static EventChange REventChange(BinReader& r)
    {
        EventChange change;
        change.player = RPlayerId(r);
        change.hpDelta = r.I32();
        change.maxHpDelta = r.I32();
        change.goldDelta = r.I32();
        change.changedDeck = ROpt<std::vector<DeckEntry>>(
            r, [](BinReader& rr) {
                return RVec<DeckEntry>(rr, [](BinReader& rrr) { return RDeckEntry(rrr); });
            });
        change.eventRelic = ROpt<battle::RelicDefinitionId>(
            r, [](BinReader& rr) { return RRelicId(rr); });
        change.cardOffers = RVec<std::vector<DeckEntry>>(
            r, [](BinReader& rr) {
                return RVec<DeckEntry>(rr, [](BinReader& rrr) { return RDeckEntry(rrr); });
            });
        change.request = ROpt<EventRequest>(r, [](BinReader& rr) {
            return REnum<EventRequest>(rr);
        });
        change.option = static_cast<std::size_t>(r.U64());
        change.soldCard = ROpt<std::size_t>(r, [](BinReader& rr) {
            return static_cast<std::size_t>(rr.U64());
        });
        change.tradedRelic = ROpt<battle::RelicDefinitionId>(
            r, [](BinReader& rr) { return RRelicId(rr); });
        return change;
    }
    static void WEventResult(BinWriter& w, const EventResult& result)
    {
        WEnum(w, result.id);
        WOpt(w, result.option, [](BinWriter& ww, std::size_t value) {
            ww.U64(static_cast<std::uint64_t>(value));
        });
        WVec(w, result.changes, [](BinWriter& ww, const EventChange& change) {
            WEventChange(ww, change);
        });
    }
    static EventResult REventResult(BinReader& r)
    {
        EventResult result;
        result.id = REnum<EventId>(r);
        result.option = ROpt<std::size_t>(r, [](BinReader& rr) {
            return static_cast<std::size_t>(rr.U64());
        });
        result.changes = RVec<EventChange>(r, [](BinReader& rr) { return REventChange(rr); });
        return result;
    }
    static void WEventRun(BinWriter& w, const EventRun& run)
    {
        WStageEncounters(w, run.rooms_);
        WRandom(w, run.random_);
        WSet(w, run.seen_, [](BinWriter& ww, EventId id) { WEnum(ww, id); });
        w.Bool(run.playableOnly_);
        WVec(w, run.seats_, [](BinWriter& ww, battle::PlayerId id) { WPlayerId(ww, id); });
        w.U32(static_cast<std::uint32_t>(run.events_.size()));
        for (const auto& event : run.events_)
        {
            WNodeId(w, event.first);
            WEventRoom(w, event.second);
        }
        w.U32(static_cast<std::uint32_t>(run.receipts_.size()));
        for (const auto& receipt : run.receipts_)
        {
            WNodeId(w, receipt.first);
            WEventResult(w, receipt.second);
        }
        WSet(w, run.started_, [](BinWriter& ww, battle::BattleId id) { WBattleId(ww, id); });
    }
    static EventRun REventRun(BinReader& r)
    {
        EventRun run(StageMap{}, 0);
        run.rooms_ = RStageEncounters(r);
        run.random_ = RRandom(r);
        run.seen_ = RSet<EventId>(r, [](BinReader& rr) { return REnum<EventId>(rr); });
        run.playableOnly_ = r.Bool();
        run.seats_ = RVec<battle::PlayerId>(r, [](BinReader& rr) { return RPlayerId(rr); });
        const std::uint32_t events = r.U32();
        for (std::uint32_t i = 0; i < events && r.ok(); ++i)
        {
            const MapNodeId node = RNodeId(r);
            run.events_[node] = REventRoom(r);
        }
        const std::uint32_t receipts = r.U32();
        for (std::uint32_t i = 0; i < receipts && r.ok(); ++i)
        {
            const MapNodeId node = RNodeId(r);
            run.receipts_[node] = REventResult(r);
        }
        run.started_ = RSet<battle::BattleId>(r, [](BinReader& rr) { return RBattleId(rr); });
        return run;
    }

    static void WPotionInventory(BinWriter& w, const PotionInventory& inventory)
    {
        w.Bool(inventory.canGainPotion);
        WEnum(w, inventory.character_);
        w.U64(static_cast<std::uint64_t>(inventory.capacity_));
        WVec(w, inventory.held_, [](BinWriter& ww, PotionId id) { WEnum(ww, id); });
        WOpt(w, inventory.pending_, [](BinWriter& ww, PotionId id) { WEnum(ww, id); });
    }
    static PotionInventory RPotionInventory(BinReader& r)
    {
        const bool canGain = r.Bool();
        const CardPool character = REnum<CardPool>(r);
        const auto capacity = static_cast<std::size_t>(r.U64());
        PotionInventory inventory(character, capacity);
        inventory.canGainPotion = canGain;
        inventory.held_ = RVec<PotionId>(r, [](BinReader& rr) {
            return REnum<PotionId>(rr);
        });
        inventory.pending_ = ROpt<PotionId>(r, [](BinReader& rr) {
            return REnum<PotionId>(rr);
        });
        return inventory;
    }

    static void WRelicPool(BinWriter& w, const RelicPool& pool)
    {
        WSet(w, pool.seen_, [](BinWriter& ww, battle::RelicDefinitionId id) {
            WRelicId(ww, id);
        });
    }
    static RelicPool RRelicPool(BinReader& r)
    {
        RelicPool pool;
        pool.seen_ = RSet<battle::RelicDefinitionId>(
            r, [](BinReader& rr) { return RRelicId(rr); });
        return pool;
    }

    static void WBossCardOffer(BinWriter& w, const BossCardOffer& offer)
    {
        WEnum(w, offer.boss);
        WVec(w, offer.choices, [](BinWriter& ww, const DeckEntry& entry) {
            WDeckEntry(ww, entry);
        });
        w.Bool(offer.resolved);
        WOpt(w, offer.selected, [](BinWriter& ww, std::size_t value) {
            ww.U64(static_cast<std::uint64_t>(value));
        });
    }
    static BossCardOffer RBossCardOffer(BinReader& r)
    {
        BossCardOffer offer;
        offer.boss = REnum<StageBoss>(r);
        offer.choices = RVec<DeckEntry>(r, [](BinReader& rr) { return RDeckEntry(rr); });
        offer.resolved = r.Bool();
        offer.selected = ROpt<std::size_t>(r, [](BinReader& rr) {
            return static_cast<std::size_t>(rr.U64());
        });
        return offer;
    }
    static void WBossRelicOffer(BinWriter& w, const BossRelicOffer& offer)
    {
        WEnum(w, offer.boss);
        for (const auto id : offer.relics)
        {
            WRelicId(w, id);
        }
        WVec(w, offer.stampTargets, [](BinWriter& ww, battle::CardDefinitionId id) {
            WCardDefId(ww, id);
        });
        WOpt(w, offer.selected, [](BinWriter& ww, battle::RelicDefinitionId id) {
            WRelicId(ww, id);
        });
    }
    static BossRelicOffer RBossRelicOffer(BinReader& r)
    {
        BossRelicOffer offer;
        offer.boss = REnum<StageBoss>(r);
        for (auto& id : offer.relics)
        {
            id = RRelicId(r);
        }
        offer.stampTargets = RVec<battle::CardDefinitionId>(
            r, [](BinReader& rr) { return RCardDefId(rr); });
        offer.selected = ROpt<battle::RelicDefinitionId>(
            r, [](BinReader& rr) { return RRelicId(rr); });
        return offer;
    }
    static void WBossRewards(BinWriter& w, const BossRewards& rewards)
    {
        for (const auto& offer : rewards.cards_)
        {
            WOpt(w, offer, [](BinWriter& ww, const BossCardOffer& value) {
                WBossCardOffer(ww, value);
            });
        }
        for (const auto& offer : rewards.history_)
        {
            WOpt(w, offer, [](BinWriter& ww, const BossRelicOffer& value) {
                WBossRelicOffer(ww, value);
            });
        }
    }
    static BossRewards RBossRewards(BinReader& r)
    {
        BossRewards rewards;
        for (auto& offer : rewards.cards_)
        {
            offer = ROpt<BossCardOffer>(r, [](BinReader& rr) {
                return RBossCardOffer(rr);
            });
        }
        for (auto& offer : rewards.history_)
        {
            offer = ROpt<BossRelicOffer>(r, [](BinReader& rr) {
                return RBossRelicOffer(rr);
            });
        }
        return rewards;
    }

    static void WShopStock(BinWriter& w, const ShopStock& stock)
    {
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
    static ShopStock RShopStock(BinReader& r)
    {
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
    static void WRelicOffer(BinWriter& w, const RelicOffer& offer)
    {
        WEnum(w, offer.room);
        WVec(w, offer.slots, [](BinWriter& ww, const RelicSlot& slot) {
            WRelicId(ww, slot.id);
            ww.I32(slot.price);
            ww.Bool(slot.taken);
        });
        w.Bool(offer.closed);
    }
    static RelicOffer RRelicOffer(BinReader& r)
    {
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
    static void WPendingBenefit(BinWriter& w, const PendingBenefit& benefit)
    {
        WEnum(w, benefit.event);
        w.U64(static_cast<std::uint64_t>(benefit.option));
        WEnum(w, benefit.request);
        w.U32(benefit.remaining);
    }
    static PendingBenefit RPendingBenefit(BinReader& r)
    {
        PendingBenefit benefit;
        benefit.event = REnum<EventId>(r);
        benefit.option = static_cast<std::size_t>(r.U64());
        benefit.request = REnum<EventRequest>(r);
        benefit.remaining = r.U32();
        return benefit;
    }
    static void WSeatAssets(BinWriter& w, const SeatAssets& assets)
    {
        WEnum(w, assets.character);
        WSet(w, assets.relics, [](BinWriter& ww, battle::RelicDefinitionId id) {
            WRelicId(ww, id);
        });
        w.I32(assets.potionSlots);
        WOpt(w, assets.startingPotion, [](BinWriter& ww, Rarity rarity) { WEnum(ww, rarity); });
        WVec(w, assets.pending, [](BinWriter& ww, const PendingBenefit& benefit) {
            WPendingBenefit(ww, benefit);
        });
        WPotionInventory(w, assets.potions);
        WVec(w, assets.mapPotions, [](BinWriter& ww, Rarity rarity) { WEnum(ww, rarity); });
        WRelicPool(w, assets.pool);
        w.I32(assets.placeholders);
        w.I32(assets.newCards);
        w.Bool(assets.upgradeNextReward);
        w.Bool(assets.spentInShop);
        WSet(w, assets.removalShops, [](BinWriter& ww, const std::pair<int, MapNodeId>& key) {
            WRoomKey(ww, key);
        });
        w.U32(static_cast<std::uint32_t>(assets.relicOffers.size()));
        for (const auto& offer : assets.relicOffers)
        {
            WRoomKey(w, offer.first);
            WRelicOffer(w, offer.second);
        }
        WVec(w, assets.acquisitionOrder,
             [](BinWriter& ww, battle::RelicDefinitionId id) { WRelicId(ww, id); });
        WBossRewards(w, assets.bosses);
        w.U32(static_cast<std::uint32_t>(assets.shops.size()));
        for (const auto& shop : assets.shops)
        {
            WRoomKey(w, shop.first);
            WShopStock(w, shop.second);
        }
        WVec(w, assets.drops, [](BinWriter& ww, PotionId id) { WEnum(ww, id); });
        w.Bool(assets.showingDrop);
        w.U32(assets.potionRolls);
    }
    static SeatAssets RSeatAssets(BinReader& r)
    {
        SeatAssets assets;
        assets.character = REnum<battle::CharacterDefinitionId>(r);
        assets.relics = RSet<battle::RelicDefinitionId>(
            r, [](BinReader& rr) { return RRelicId(rr); });
        assets.potionSlots = r.I32();
        assets.startingPotion = ROpt<Rarity>(r, [](BinReader& rr) {
            return REnum<Rarity>(rr);
        });
        assets.pending = RVec<PendingBenefit>(r, [](BinReader& rr) {
            return RPendingBenefit(rr);
        });
        assets.potions = RPotionInventory(r);
        assets.mapPotions = RVec<Rarity>(r, [](BinReader& rr) {
            return REnum<Rarity>(rr);
        });
        assets.pool = RRelicPool(r);
        assets.placeholders = r.I32();
        assets.newCards = r.I32();
        assets.upgradeNextReward = r.Bool();
        assets.spentInShop = r.Bool();
        assets.removalShops = RSet<std::pair<int, MapNodeId>>(
            r, [](BinReader& rr) { return RRoomKey(rr); });
        const std::uint32_t relicOffers = r.U32();
        for (std::uint32_t i = 0; i < relicOffers && r.ok(); ++i)
        {
            const auto key = RRoomKey(r);
            assets.relicOffers[key] = RRelicOffer(r);
        }
        assets.acquisitionOrder = RVec<battle::RelicDefinitionId>(
            r, [](BinReader& rr) { return RRelicId(rr); });
        assets.bosses = RBossRewards(r);
        const std::uint32_t shops = r.U32();
        for (std::uint32_t i = 0; i < shops && r.ok(); ++i)
        {
            const auto key = RRoomKey(r);
            assets.shops[key] = RShopStock(r);
        }
        assets.drops = RVec<PotionId>(r, [](BinReader& rr) {
            return REnum<PotionId>(rr);
        });
        assets.showingDrop = r.Bool();
        assets.potionRolls = r.U32();
        return assets;
    }
    static void WEventPlayer(BinWriter& w, const EventPlayer& player)
    {
        WPlayerId(w, player.player);
        w.I32(player.hp);
        w.I32(player.maxHp);
        w.I32(player.gold);
        WEnum(w, player.character);
        WVec(w, player.deck, [](BinWriter& ww, const DeckEntry& entry) {
            WDeckEntry(ww, entry);
        });
        w.Bool(player.canGainGold);
        w.Bool(player.canGainPotion);
        w.Bool(player.hasUncommonRelic);
        w.I32(player.eliteWins);
        w.Bool(player.canAddCard);
        w.Bool(player.hasCommonRelic);
        WSet(w, player.tradeableRelics,
             [](BinWriter& ww, battle::RelicDefinitionId id) { WRelicId(ww, id); });
    }
    static EventPlayer REventPlayer(BinReader& r)
    {
        EventPlayer player;
        player.player = RPlayerId(r);
        player.hp = r.I32();
        player.maxHp = r.I32();
        player.gold = r.I32();
        player.character = REnum<CardPool>(r);
        player.deck = RVec<DeckEntry>(r, [](BinReader& rr) { return RDeckEntry(rr); });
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
    static void WAdventureResources(BinWriter& w, const AdventureResources& resources)
    {
        w.U64(resources.seed_);
        WSet(w, resources.disabledUncommon_,
             [](BinWriter& ww, battle::PlayerId id) { WPlayerId(ww, id); });
        WVec(w, resources.players_, [](BinWriter& ww, const EventPlayer& player) {
            WEventPlayer(ww, player);
        });
        w.U32(static_cast<std::uint32_t>(resources.assets_.size()));
        for (const auto& asset : resources.assets_)
        {
            WPlayerId(w, asset.first);
            WSeatAssets(w, asset.second);
        }
        WSet(w, resources.settled_, [](BinWriter& ww, EventId id) { WEnum(ww, id); });
        WOpt(w, resources.offering_, [](BinWriter& ww, EventId id) { WEnum(ww, id); });
        w.U32(static_cast<std::uint32_t>(resources.offers_.size()));
        for (const auto& offer : resources.offers_)
        {
            WPlayerId(w, offer.first.first);
            w.U64(static_cast<std::uint64_t>(offer.first.second));
            WVec(w, offer.second, [](BinWriter& ww, const DeckEntry& entry) {
                WDeckEntry(ww, entry);
            });
        }
        WSet(w, resources.visitedCamps_,
             [](BinWriter& ww, const std::pair<int, MapNodeId>& key) { WRoomKey(ww, key); });
        WOpt(w, resources.camp_, [](BinWriter& ww, const std::pair<int, MapNodeId>& key) {
            WRoomKey(ww, key);
        });
        WSet(w, resources.campChoices_,
             [](BinWriter& ww, battle::PlayerId id) { WPlayerId(ww, id); });
    }
    static AdventureResources RAdventureResources(BinReader& r)
    {
        AdventureResources resources;
        resources.seed_ = r.U64();
        resources.disabledUncommon_ = RSet<battle::PlayerId>(
            r, [](BinReader& rr) { return RPlayerId(rr); });
        resources.players_ = RVec<EventPlayer>(r, [](BinReader& rr) {
            return REventPlayer(rr);
        });
        const std::uint32_t assets = r.U32();
        for (std::uint32_t i = 0; i < assets && r.ok(); ++i)
        {
            const auto player = RPlayerId(r);
            resources.assets_[player] = RSeatAssets(r);
        }
        resources.settled_ = RSet<EventId>(r, [](BinReader& rr) {
            return REnum<EventId>(rr);
        });
        resources.offering_ = ROpt<EventId>(r, [](BinReader& rr) {
            return REnum<EventId>(rr);
        });
        const std::uint32_t offers = r.U32();
        for (std::uint32_t i = 0; i < offers && r.ok(); ++i)
        {
            const auto player = RPlayerId(r);
            const auto index = static_cast<std::size_t>(r.U64());
            resources.offers_[{player, index}] = RVec<DeckEntry>(
                r, [](BinReader& rr) { return RDeckEntry(rr); });
        }
        resources.visitedCamps_ = RSet<std::pair<int, MapNodeId>>(
            r, [](BinReader& rr) { return RRoomKey(rr); });
        resources.camp_ = ROpt<std::pair<int, MapNodeId>>(
            r, [](BinReader& rr) { return RRoomKey(rr); });
        resources.campChoices_ = RSet<battle::PlayerId>(
            r, [](BinReader& rr) { return RPlayerId(rr); });
        return resources;
    }

    static std::string EncodeCheckpoint(const AdventureCheckpoint& checkpoint)
    {
        BinWriter w;
        w.U64(checkpoint.seed);
        WAdventureResources(w, checkpoint.resources);
        WEventRun(w, checkpoint.rooms);
        w.I32(checkpoint.balance.normalGoldMin);
        w.I32(checkpoint.balance.normalGoldMax);
        w.I32(checkpoint.balance.eliteGoldMin);
        w.I32(checkpoint.balance.eliteGoldMax);
        w.I32(checkpoint.balance.potionChance);
        WSet(w, checkpoint.usedBattles, [](BinWriter& ww, battle::BattleId id) {
            WBattleId(ww, id);
        });
        w.Bool(checkpoint.battleCleared);
        w.Bool(checkpoint.won);
        WOpt(w, checkpoint.retrySeed, [](BinWriter& ww, std::uint64_t value) {
            ww.U64(value);
        });
        w.U32(kCardCarryVersion);
        for (const auto& seat : checkpoint.resources.assets_)
        {
            w.I32(seat.second.nextBattleEnergy);
            w.I32(seat.second.nextBattleDraw);
        }
        w.U32(0x504F5431u);  // 可选药水扩展 POT1；旧档缺段时蜥蜴尾巴未消费。
        for (const auto& seat : checkpoint.resources.assets_) w.Bool(seat.second.lizardTailSpent);
        if (checkpoint.statistics)
        {
            if (checkpoint.statistics->active || checkpoint.statistics->abandoned) return {};
            const auto bytes = EncodeRunStatistics(*checkpoint.statistics);
            if (bytes.empty() || bytes.size() > kMaxStatisticsBytes) return {};
            w.U32(kRunStatisticsTag);
            w.Str(bytes);
        }
        return w.data;
    }
    static std::optional<AdventureCheckpoint> DecodeCheckpoint(const std::string& data)
    {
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
        auto usedBattles = RSet<battle::BattleId>(
            r, [](BinReader& rr) { return RBattleId(rr); });
        const bool battleCleared = r.Bool();
        const bool won = r.Bool();
        auto retrySeed = ROpt<std::uint64_t>(r, [](BinReader& rr) { return rr.U64(); });
        if (!r.Done())
        {
            if (r.U32() != kCardCarryVersion) return std::nullopt;
            for (auto& seat : resources.assets_)
            {
                auto& assets = seat.second;
                assets.nextBattleEnergy = r.I32();
                assets.nextBattleDraw = r.I32();
                // 每场至多 64 个敌人，势如破竹每次真斩杀获 1 能、1 或 2 抽。
                if (assets.nextBattleEnergy < 0 || assets.nextBattleEnergy > 64 ||
                    assets.nextBattleDraw < assets.nextBattleEnergy ||
                    assets.nextBattleDraw > 2 * assets.nextBattleEnergy) return std::nullopt;
            }
        }
        if (!r.Done()) {
            if (r.U32() != 0x504F5431u) return std::nullopt;
            for (auto& seat : resources.assets_) seat.second.lizardTailSpent = r.Bool();
        }
        std::optional<RunStatistics> statistics;
        if (!r.Done())
        {
            if (r.U32() != kRunStatisticsTag) return std::nullopt;
            const auto size = r.U32();
            if (size == 0 || size > kMaxStatisticsBytes) return std::nullopt;
            const auto bytes = r.Bytes(size);
            if (!r.Done()) return std::nullopt;
            statistics = DecodeRunStatistics(bytes);
            if (!statistics || statistics->active || statistics->abandoned) return std::nullopt;
        }
        return AdventureCheckpoint{seed, std::move(resources), std::move(rooms), balance,
                                   std::move(usedBattles), battleCleared, won, retrySeed,
                                   std::move(statistics)};
    }
};

} // namespace cts::content

namespace cts::content {

std::string EncodeAdventure(const AdventureCheckpoint& checkpoint)
{
    return SaveLoadAccess::EncodeCheckpoint(checkpoint);
}

std::optional<AdventureCheckpoint> DecodeAdventure(const std::string& data)
{
    return SaveLoadAccess::DecodeCheckpoint(data);
}

} // namespace cts::content
