/***************************************************************************
  文件名称：OnlineLobby.cpp
  功    能：实现协调建房、发现、加入、联机冒险及存档恢复。
  调用关系：从场景更新循环接收操作，调用 HostSession、GuestBattleClient 和房间发现服务。
  说    明：存档成功退出时释放对应客户端，恢复时分别处理房主检查点和访客凭证。
 ***************************************************************************/
#include "Network/OnlineLobby.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

#include "Common/AdventureSave.h"
#include "Content/AdventureRun.h"
#include "Content/AdventureSave.h"
#include "Content/Characters.h"
#include "Content/Maps/StageMap.h"
#include "Content/Relics/AncientRelics.h"
#include "Network/AdventureRunHost.h"
#include "Network/OnlineSessionSave.h"
#include "Network/ProtocolConversions.h"
#include "Network/TcpSocket.h"

namespace cts::network {

namespace {

/***************************************************************************
  类型名称：LobbyOnlyCore
  功    能：组织大厅仅核心的开始、提交。
  说    明：继承 IBattleCore，实现 Start、Submit、Snapshot。
 ***************************************************************************/
class LobbyOnlyCore final : public IBattleCore {
 public:
  /***************************************************************************
    函数名称：Start
    功    能：开始大厅仅核心的处理流程。
    输入参数：未命名参数：入场配置对象。
    返 回 值：入场校验错误或开场更新。
    说    明：覆写基类的 Start 接口。
   ***************************************************************************/
  protocol::BattleStartResult Start(const protocol::BattleSetup&) override {
    protocol::BattleStartResult result;
    result.error = protocol::SetupError::InvalidContent;
    return result;
  }

  /***************************************************************************
    函数名称：Submit
    功    能：提交大厅仅核心的处理流程。
    输入参数：未命名参数：玩家身份；未命名参数：命令及其序号对象。
    返 回 值：本次产生的命令回执及可选状态帧。
    说    明：覆写基类的 Submit 接口。
   ***************************************************************************/
  protocol::BattleUpdate Submit(protocol::PlayerId,
                                const protocol::CommandEnvelope&) override {
    return protocol::BattleUpdate{};
  }

  /***************************************************************************
    函数名称：Snapshot
    功    能：读取当前战斗快照。
    输入参数：无。
    返 回 值：当前发布状态的快照副本。
    说    明：覆写基类的 Snapshot 接口。
   ***************************************************************************/
  protocol::BattleSnapshot Snapshot() const override {
    return protocol::BattleSnapshot{};
  }

  /***************************************************************************
    函数名称：Abort
    功    能：中止大厅仅核心的处理流程。
    输入参数：未命名参数：战斗场次；未命名参数：战斗停止原因。
    返 回 值：本次产生的命令回执及可选状态帧。
    说    明：覆写基类的 Abort 接口。
   ***************************************************************************/
  protocol::BattleUpdate Abort(protocol::BattleId,
                               protocol::BattleStopReason) override {
    return protocol::BattleUpdate{};
  }
};

/***************************************************************************
  函数名称：GenerateRoomId
  功    能：生成房间编号。
  输入参数：无。
  返 回 值：房间编号。
  说    明：用于联机中的协调建房、发现、加入、联机冒险及存档恢复。
 ***************************************************************************/
protocol::RoomId GenerateRoomId() {
  const auto ticks =
      std::chrono::system_clock::now().time_since_epoch().count();
  const auto value = static_cast<std::uint64_t>(ticks) % 900000000ull;
  return static_cast<protocol::RoomId>(value + 100000000ull);
}

/***************************************************************************
  函数名称：GenerateRunId
  功    能：生成执行编号。
  输入参数：无。
  返 回 值：冒险编号。
  说    明：处理过程中调用 device。
 ***************************************************************************/
protocol::RunId GenerateRunId() {
  std::random_device device;
  std::uint64_t value = (static_cast<std::uint64_t>(device()) << 32) ^
                        static_cast<std::uint64_t>(device());
  if (value == 0) {
    value = 1;
  }
  return protocol::RunId{value};
}

constexpr int kAncientPickUnset = -2;
constexpr int kAncientPickSkip = -1;

/***************************************************************************
  函数名称：IsTerminalAdventurePhase
  功    能：判断是否终局冒险阶段。
  输入参数：phase：当前战斗阶段。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：用于联机中的协调建房、发现、加入、联机冒险及存档恢复。
 ***************************************************************************/
bool IsTerminalAdventurePhase(OnlineAdventurePhase phase) {
  return phase == OnlineAdventurePhase::Finished ||
         phase == OnlineAdventurePhase::Defeat;
}

/***************************************************************************
  函数名称：TerminalOutcome
  功    能：取得终局胜负。
  输入参数：view：待补充的公开视图。
  返 回 值：胜负结果，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<cts::battle::BattleOutcome> TerminalOutcome(
    const OnlineAdventureView& view) {
  using cts::battle::BattleOutcome;
  if (view.phase == OnlineAdventurePhase::Finished && view.won &&
      !view.defeated) {
    return BattleOutcome::Victory;
  }
  if (view.phase == OnlineAdventurePhase::Defeat && view.defeated &&
      !view.won) {
    return BattleOutcome::Defeat;
  }
  return std::nullopt;
}

/***************************************************************************
  函数名称：SetupCard
  功    能：入场配置牌。
  输入参数：card：牌组条目。
  返 回 值：联机牌引用。
  说    明：用于联机中的协调建房、发现、加入、联机冒险及存档恢复。
 ***************************************************************************/
OnlineCardRef SetupCard(const cts::battle::DeckEntry& card) {
  return {static_cast<std::uint32_t>(card.definition), card.upgraded};
}

/***************************************************************************
  函数名称：AncientCardNotices
  功    能：取得先古遗物牌通知。
  输入参数：choice：本次选择；starters：初始牌；result：上一步的处理结果。
  返 回 值：联机事件牌提示列表。
  说    明：处理过程中调用 SetupCard。
 ***************************************************************************/
std::vector<OnlineEventCardNotice> AncientCardNotices(
    const cts::content::AncientChoice& choice,
    const std::vector<cts::battle::DeckEntry>& starters,
    const cts::content::AncientResult& result) {
  using namespace cts::content::ancient;
  constexpr auto source = OnlineCardNoticeSource::Ancient;
  std::vector<OnlineEventCardNotice> notices;
  if (choice.id == B02 || choice.id == B04 || choice.id == B05) {
    const bool removed = choice.id == B05;
    for (std::size_t i = removed ? 1 : 0; i < choice.starters.size(); ++i) {
      const auto slot = choice.starters[i];
      // B05 第一次选择用于删除。两次选择的相对位置决定第二次变形提交时的下标。
      const auto committedSlot =
          slot - (removed && choice.starters.front() < slot ? 1 : 0);
      notices.push_back({SetupCard(result.deck[committedSlot]),
                         SetupCard(starters[slot]), source});
    }
  }
  for (std::size_t i = starters.size(); i < result.deck.size(); ++i)
    notices.push_back({SetupCard(result.deck[i]), std::nullopt, source});
  return notices;
}

/***************************************************************************
  函数名称：SetupCards
  功    能：入场配置卡牌。
  输入参数：cards：参与处理的卡牌集合。
  返 回 值：联机牌引用列表。
  说    明：处理过程中调用 SetupCard。
 ***************************************************************************/
template <typename Cards>
std::vector<OnlineCardRef> SetupCards(const Cards& cards) {
  std::vector<OnlineCardRef> view;
  view.reserve(cards.size());
  for (const auto& card : cards) {
    view.push_back(SetupCard(card));
  }
  return view;
}

/***************************************************************************
  类型名称：SetupRandom
  功    能：保存入场配置随机相关的引擎。
  说    明：继承 cts::battle::DecisionRandom，实现 uniformIndex。
 ***************************************************************************/
struct SetupRandom final : cts::battle::DecisionRandom {
  std::mt19937_64 engine;
  /***************************************************************************
    函数名称：uniformIndex
    功    能：在指定范围内均匀抽取索引。
    输入参数：count：本次处理的数量。
    返 回 值：大于等于零且小于 count 的索引。
    说    明：覆写基类的 uniformIndex 接口。
   ***************************************************************************/
  std::uint32_t uniformIndex(std::uint32_t count) override {
    if (count <= 1) {
      return 0;
    }
    return static_cast<std::uint32_t>(
        std::uniform_int_distribution<std::uint32_t>(0, count - 1)(engine));
  }
};

/***************************************************************************
  类型名称：HostSetupSeat
  功    能：保存房主入场配置席位相关的角色、角色已确认、候选奖励。
  说    明：通过 SelectedCandidate、PendingChoice 提供相关操作。
 ***************************************************************************/
struct HostSetupSeat {
  std::uint32_t character = 0;
  bool characterConfirmed = false;
  std::optional<cts::content::AncientOffer> offer;
  int ancientSelection = -1;
  std::vector<std::size_t> selectedStarters;
  std::vector<int> cardPicks;
  std::optional<cts::content::AncientResult> ancientResult;
  SetupRandom random;

  /***************************************************************************
    函数名称：SelectedCandidate
    功    能：计算先古遗物信息中的选中候选。
    输入参数：无。
    返 回 值：先古遗物信息指针，未找到时返回 nullptr。
    说    明：处理过程中调用 offer->preview。
   ***************************************************************************/
  const cts::content::AncientInfo* SelectedCandidate() const {
    if (!offer || ancientSelection < 0 ||
        static_cast<std::size_t>(ancientSelection) >=
            offer->preview().candidates.size()) {
      return nullptr;
    }
    return &offer->preview()
                .candidates[static_cast<std::size_t>(ancientSelection)];
  }

  /***************************************************************************
    函数名称：PendingChoice
    功    能：取得待处理的选择请求。
    输入参数：hp：当前生命值；maxHp：生命上限。
    返 回 值：先古遗物选择，未取得结果时为空。
    说    明：处理过程中调用 SelectedCandidate、offer->CanConfirm。
   ***************************************************************************/
  std::optional<cts::content::AncientChoice> PendingChoice(int hp,
                                                           int maxHp) const {
    const auto* candidate = SelectedCandidate();
    if (ancientResult || candidate == nullptr) {
      return std::nullopt;
    }
    cts::content::AncientChoice choice{candidate->id, selectedStarters, {}};
    for (const auto pick : cardPicks) {
      if (pick == kAncientPickUnset) {
        return std::nullopt;
      }
      choice.picks.push_back(
          pick == kAncientPickSkip
              ? std::nullopt
              : std::optional<std::size_t>{static_cast<std::size_t>(pick)});
    }
    if (!offer->CanConfirm(choice, hp, maxHp)) {
      return std::nullopt;
    }
    return choice;
  }
};

}  // namespace

/***************************************************************************
  类型名称：HostSetupState
  功    能：保存房主入场配置状态相关的牌通知、上一次访客请求。
  说    明：包含 cardNotices、lastGuestRequest 字段。
 ***************************************************************************/
struct HostSetupState {
  HostSetupSeat seats[2];
  OnlineCardNoticeHistory cardNotices;
  std::uint64_t lastGuestRequest = 0;
};

// 十进制字段逐位检查，避免房间号溢出或被截断。
/***************************************************************************
  函数名称：ParseUnsigned
  功    能：解析无符号。
  输入参数：text：待处理的文本；value：待处理的值，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
static bool ParseUnsigned(const std::string& text, std::uint64_t& value) {
  if (text.empty()) {
    return false;
  }
  std::uint64_t result = 0;
  for (const char ch : text) {
    if (ch < '0' || ch > '9') {
      return false;
    }
    const std::uint64_t digit = static_cast<std::uint64_t>(ch - '0');
    if (result > (18446744073709551615ull - digit) / 10ull) {
      return false;
    }
    result = result * 10ull + digit;
  }
  value = result;
  return true;
}

/***************************************************************************
  函数名称：ParseDirectInput
  功    能：校验大厅共用的IPv4/端口/房间号。
  输入参数：input：当前步骤的输入；address：对端地址；port：通信端口；room：房间标识。
  返 回 值：全部字段有效时返回true。
  说    明：仅在成功时更新输出，拒绝广播、未指定地址和非规范IPv4。
 ***************************************************************************/
bool ParseDirectInput(const std::string& input, std::string& address,
                      std::uint16_t& port, cts::protocol::RoomId& room) {
  const std::size_t first = input.find('/');
  if (first == std::string::npos) {
    return false;
  }
  const std::size_t second = input.find('/', first + 1);
  if (second == std::string::npos ||
      input.find('/', second + 1) != std::string::npos) {
    return false;
  }
  // 中文输入法可能将句点转成中文句号，保留原有四段数字校验。
  auto ip = input.substr(0, first);
  for (const std::string separator : {"。", "．"}) {
    std::size_t offset = 0;
    while ((offset = ip.find(separator, offset)) != std::string::npos) {
      ip.replace(offset, separator.size(), ".");
      ++offset;
    }
  }
  std::size_t start = 0;
  for (int part = 0; part < 4; ++part) {
    const auto end = ip.find('.', start);
    if ((part == 3) != (end == std::string::npos)) {
      return false;
    }
    const auto octet = ip.substr(start, end - start);
    std::uint64_t value = 0;
    if (octet.size() > 3 || (octet.size() > 1 && octet.front() == '0') ||
        !ParseUnsigned(octet, value) || value > 255 ||
        (part == 0 && (value == 0 || value >= 224))) {
      return false;
    }
    start = end + 1;
  }
  const std::string port_text = input.substr(first + 1, second - first - 1);
  const std::string room_text = input.substr(second + 1);
  std::uint64_t port_value = 0;
  std::uint64_t room_value = 0;
  if (!ParseUnsigned(port_text, port_value) ||
      !ParseUnsigned(room_text, room_value) || port_value == 0 ||
      port_value > 65535 || room_value == 0) {
    return false;
  }
  address = ip;
  port = static_cast<std::uint16_t>(port_value);
  room = static_cast<cts::protocol::RoomId>(room_value);
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::OnlineLobby
  功    能：初始化 OnlineLobby 对象。
  输入参数：无。
  返 回 值：无。
  说    明：由编译器生成默认实现。
 ***************************************************************************/
OnlineLobby::OnlineLobby() = default;

/***************************************************************************
  函数名称：OnlineLobby::~OnlineLobby
  功    能：结束 OnlineLobby 对象的生命周期。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 CloseAll。
 ***************************************************************************/
OnlineLobby::~OnlineLobby() { CloseAll(); }

/***************************************************************************
  函数名称：OnlineLobby::StartHost
  功    能：开始房主。
  输入参数：roomName：房间名称；hostName：房主显示名称；core：执行战斗规则的核心对象，按值移交所有权；
            room：房间标识；config：本次操作的配置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 StartHostInternal、GenerateRunId。
 ***************************************************************************/
bool OnlineLobby::StartHost(const std::string& roomName,
                            const std::string& hostName,
                            std::unique_ptr<IBattleCore> core,
                            protocol::RoomId room,
                            const RoomDiscoveryConfig& config) {
  return StartHostInternal(roomName, hostName, std::move(core), room, config, 0,
                           GenerateRunId());
}

/***************************************************************************
  函数名称：OnlineLobby::StartHostInternal
  功    能：开始房主内部。
  输入参数：roomName：房间名称；hostName：房主显示名称；core：执行战斗规则的核心对象，按值移交所有权；
            room：房间标识；config：本次操作的配置；listenPort：本地监听端口；
            runId：本局冒险编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 TcpSocket::Listen、listener.IsValid、GenerateRoomId。
 ***************************************************************************/
bool OnlineLobby::StartHostInternal(const std::string& roomName,
                                    const std::string& hostName,
                                    std::unique_ptr<IBattleCore> core,
                                    protocol::RoomId room,
                                    const RoomDiscoveryConfig& config,
                                    std::uint16_t listenPort,
                                    protocol::RunId runId) {
  if (host_) {
    lastError_ = "房主房间已经创建";
    return false;
  }
  std::string listenError;
  TcpSocket listener =
      TcpSocket::Listen("0.0.0.0", listenPort, 8, &listenError);
  if (!listener.IsValid() && listenPort != 0) {
    listenError.clear();
    listener = TcpSocket::Listen("0.0.0.0", 0, 8, &listenError);
  }
  if (!listener.IsValid()) {
    lastError_ = "无法监听端口：" + listenError;
    return false;
  }
  if (!core) {
    core = std::make_unique<LobbyOnlyCore>();
  }
  const protocol::RoomId actualRoom = room != 0 ? room : GenerateRoomId();
  host_ = std::make_unique<HostSession>(std::move(listener), actualRoom,
                                        hostName, std::move(core), runId);
  discoveryHost_ = std::make_unique<RoomDiscoveryHost>(config);
  if (!discoveryHost_->Start(*host_, roomName)) {
    lastError_ = "房间发现服务启动失败：" + discoveryHost_->LastError();
    discoveryHost_.reset();
    if (!config.allowDirectOnly) {
      host_.reset();
      return false;
    }
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_WARN, "CTS_NET", "UDP unavailable: %s",
                        lastError_.c_str());
#endif
  }
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET",
                      "host listen 0.0.0.0:%u room=%llu UDP=%u", HostTcpPort(),
                      static_cast<unsigned long long>(actualRoom),
                      HostDiscoveryPort());
#endif
  hostName_ = hostName;
  hostRoomName_ = roomName;
  hostRoomId_ = actualRoom;
  hostClient_ = std::make_unique<HostBattleClient>(*host_);
  lastGuestFlowRequest_ = 0;
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::SetReplayRecorderFactory
  功    能：设置回放录制器工厂。
  输入参数：factory：创建对象的回调，按值移交所有权。
  返 回 值：无。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
void OnlineLobby::SetReplayRecorderFactory(
    std::function<std::unique_ptr<cts::content::ReplayCapture>()> factory) {
  replayRecorderFactory_ = std::move(factory);
}

/***************************************************************************
  函数名称：OnlineLobby::RollAdventureSeed
  功    能：取得随机抽取冒险种子。
  输入参数：无。
  返 回 值：随机抽取冒险种子。
  说    明：由 OnlineLobby 提供，使用当前实例的状态。
 ***************************************************************************/
std::uint64_t OnlineLobby::RollAdventureSeed() {
  std::random_device entropy;
  return std::uniform_int_distribution<std::uint64_t>{}(entropy);
}

/***************************************************************************
  函数名称：OnlineLobby::StartAdventureHost
  功    能：开始冒险房主。
  输入参数：roomName：房间名称；hostName：房主显示名称；seed：用于复现随机序列的种子；room：房间标识；
            config：本次操作的配置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 StartHost、host_->SetAdventureHandler。
 ***************************************************************************/
bool OnlineLobby::StartAdventureHost(const std::string& roomName,
                                     const std::string& hostName,
                                     std::uint64_t seed, protocol::RoomId room,
                                     const RoomDiscoveryConfig& config) {
  if (host_) {
    lastError_ = "房主房间已经创建";
    return false;
  }
  auto core = std::make_unique<AdventureRunBattleCore>();
  adventureCore_ = core.get();
  if (!StartHost(roomName, hostName, std::move(core), room, config)) {
    adventureCore_ = nullptr;
    return false;
  }
  runSeed_ = seed;
  lastSettledHostBattle_.reset();
  hostRun_.reset();
  hostAdventure_.reset();
  flow_.reset();
  setup_.reset();
  setupPhase_ = false;
  setupRevision_ = 0;
  adventureStarted_ = false;
  lastBroadcastRevision_ = 0;
  hasBroadcastRevision_ = false;
  pendingGuestActions_.clear();
  lastGuestJoined_ = false;
  lastGuestFlowRequest_ = 0;
  host_->SetAdventureHandler(
      [this](protocol::PlayerId, const std::vector<std::uint8_t>& payload) {
        pendingGuestActions_.push_back(payload);
      });
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::HostAdventureSeed
  功    能：取得房主冒险种子。
  输入参数：无。
  返 回 值：64 位无符号整数，未取得结果时为空。
  说    明：缺少所需数据时返回空值。
 ***************************************************************************/
std::optional<std::uint64_t> OnlineLobby::HostAdventureSeed() const {
  return host_ && adventureCore_ ? std::optional<std::uint64_t>{runSeed_}
                                 : std::nullopt;
}

/***************************************************************************
  函数名称：OnlineLobby::RerollAdventureSeed
  功    能：重新抽取冒险种子。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 HostAdventureSeed、RollAdventureSeed。
 ***************************************************************************/
bool OnlineLobby::RerollAdventureSeed() {
  if (!HostAdventureSeed() || adventureStarted_) {
    lastError_ = "只能在冒险开始前重掷种子";
    return false;
  }
  // 手动重抽必须改变待用种子。
  try {
    auto next = RollAdventureSeed();
    if (next == runSeed_) next ^= 1;
    runSeed_ = next;
  } catch (const std::exception&) {
    lastError_ = "无法生成随机种子";
    return false;
  }
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::ReadyHost
  功    能：准备状态房主。
  输入参数：ready：是否准备就绪。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host_->SetLocalReady。
 ***************************************************************************/
bool OnlineLobby::ReadyHost(bool ready) {
  if (!host_) {
    lastError_ = "尚未创建房主房间";
    return false;
  }
  if (!host_->SetLocalReady(ready)) {
    lastError_ = "当前无法修改房主准备状态";
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::PollHost
  功    能：轮询房主。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 hostClient_->Poll、host_->Poll、discoveryHost_->Poll。
 ***************************************************************************/
void OnlineLobby::PollHost() {
  if (!host_) {
    return;
  }
  if (hostClient_) {
    hostClient_->Poll();
  } else {
    host_->Poll();
  }
  if (discoveryHost_) {
    discoveryHost_->Poll();
  }
  if (host_->PendingRestoredBattle().has_value() && host_->GuestJoined()) {
    const protocol::RoomState state = host_->CurrentRoom();
    bool hostReady = false;
    for (const auto& player : state.players) {
      if (player.player == protocol::kHostPlayer && player.ready) {
        hostReady = true;
      }
    }
    if (!hostReady) {
      host_->SetLocalReady(true);
    }
  }
  ProcessHostAdventure();
}

/***************************************************************************
  函数名称：OnlineLobby::CurrentAdventureRevision
  功    能：取得当前冒险修订号。
  输入参数：无。
  返 回 值：当前冒险修订号。
  说    明：处理过程中调用 flow_->Revision。
 ***************************************************************************/
std::uint64_t OnlineLobby::CurrentAdventureRevision() const {
  if (setupPhase_) {
    return setupRevision_;
  }
  return flow_ ? flow_->Revision() : 0;
}

/***************************************************************************
  函数名称：OnlineLobby::ProcessHostAdventure
  功    能：处理房主冒险。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 host_->GuestJoined、host_->TakeGuestSavedQuit、host_->TakeGuestLeft。
 ***************************************************************************/
void OnlineLobby::ProcessHostAdventure() {
  if (!host_ || !adventureStarted_) {
    return;
  }
  const bool joined = host_->GuestJoined();
  const bool guestSavedQuit = host_->TakeGuestSavedQuit();
  const bool guestLeft = host_->TakeGuestLeft();
  if (guestLeft || guestSavedQuit) {
    // 终局帧和离开请求可能在房主同一次轮询中到达。
    // 已真正结束的冒险不得回滚到房间入口。
    const bool wasInBattle =
        flow_ && flow_->Phase() == OnlineAdventurePhase::Battle;
    TrySettleHostBattle();
    if (setupPhase_ && guestLeft && setup_) {
      setup_->seats[1] = HostSetupSeat{};
      setup_->seats[1].random.engine.seed(runSeed_ ^ 0x9E3779B97F4A7C15ULL);
      setup_->lastGuestRequest = 0;
      TouchSetup();
    } else if (flow_ && !setupPhase_ &&
               !IsTerminalAdventurePhase(flow_->Phase())) {
      const OnlineAdventurePhase currentPhase = flow_->Phase();
      const bool atSafePoint = currentPhase == OnlineAdventurePhase::Map ||
                               currentPhase == OnlineAdventurePhase::RouteDraw;
      if (guestLeft || (guestSavedQuit && !wasInBattle && !atSafePoint)) {
        lastGuestFlowRequest_ = 0;
        RollbackHostRoomToEntry();
      }
    }
  }
  bool joinedChanged = false;
  if (joined != lastGuestJoined_) {
    lastGuestJoined_ = joined;
    joinedChanged = true;
    if (setup_) {
      setup_->lastGuestRequest = 0;
    }
    lastGuestFlowRequest_ = 0;
  }
  std::vector<std::vector<std::uint8_t>> actions;
  actions.swap(pendingGuestActions_);
  for (const auto& payload : actions) {
    OnlineAdventureAction action;
    if (!DecodeOnlineAdventureAction(payload, action)) {
      continue;
    }
    if (setupPhase_) {
      // 点击初始牌位会切换选中状态，访客请求只能处理一次。
      if (joined && action.requestId > setup_->lastGuestRequest) {
        setup_->lastGuestRequest = action.requestId;
        ApplySetupAction(1, action);
      }
    } else if (flow_ && joined && action.requestId > lastGuestFlowRequest_) {
      lastGuestFlowRequest_ = action.requestId;
      flow_->Apply(cts::battle::PlayerId{2}, action);
    }
  }
  if (setupPhase_) {
    TryFinishSetup();
  }
  if (flow_ && flow_->Phase() == OnlineAdventurePhase::RouteDraw) {
    if (!routeDrawPending_ || !hasBroadcastRevision_) {
      routeDrawPending_ = true;
      routeDrawDeadline_ =
          std::chrono::steady_clock::now() + std::chrono::milliseconds(1900);
    } else if (std::chrono::steady_clock::now() >= routeDrawDeadline_) {
      routeDrawPending_ = false;
      flow_->CompleteRouteDraw();
    }
  } else {
    routeDrawPending_ = false;
  }
  StartPendingHostBattle();
  TrySettleHostBattle();
  RefreshHostBattleStatistics();
  if ((joinedChanged && joined) || !hasBroadcastRevision_ ||
      CurrentAdventureRevision() != lastBroadcastRevision_) {
    BroadcastHostAdventureState();
  }
}

/***************************************************************************
  函数名称：OnlineLobby::RefreshHostBattleStatistics
  功    能：刷新房主战斗统计。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 flow_->Phase、host_->CurrentSetup、hostClient_->latestSnapshot。
 ***************************************************************************/
void OnlineLobby::RefreshHostBattleStatistics() {
  if (!flow_) return;
  std::optional<cts::battle::BattleViewStamp> stamp;
  // 终局帧保留 CurrentSetup，取消时清空。
  // 等待重开期间忽略上次尝试的快照。
  if (flow_->Phase() == OnlineAdventurePhase::Battle && hostClient_) {
    if (const auto& setup = host_->CurrentSetup()) {
      const auto snapshot = hostClient_->latestSnapshot();
      if (snapshot && ToProtocol(snapshot->stamp.battle) == setup->battle) {
        stamp = snapshot->stamp;
      }
    }
  }
  flow_->ObserveBattleFrame(stamp);
}

/***************************************************************************
  函数名称：OnlineLobby::TouchSetup
  功    能：触摸入场配置。
  输入参数：无。
  返 回 值：无。
  说    明：由 OnlineLobby 提供，使用当前实例的状态。
 ***************************************************************************/
void OnlineLobby::TouchSetup() { ++setupRevision_; }

/***************************************************************************
  函数名称：OnlineLobby::ApplySetupAction
  功    能：应用入场配置行为。
  输入参数：seat：当前席位；action：待执行的行为。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host_->GuestJoined、cts::content::FindCharacterInfo、TouchSetup。
 ***************************************************************************/
bool OnlineLobby::ApplySetupAction(int seat,
                                   const OnlineAdventureAction& action) {
  if (!setup_ || seat < 0 || seat > 1 || (seat == 1 && !host_->GuestJoined())) {
    return false;
  }
  HostSetupSeat& target = setup_->seats[seat];
  const auto type = action.type;
  if (type == OnlineAdventureActionType::ChooseCharacter) {
    if (target.characterConfirmed || action.arg <= 0 || action.arg2 != -1) {
      return false;
    }
    const auto* hero = cts::content::FindCharacterInfo(
        static_cast<cts::battle::CharacterDefinitionId>(action.arg));
    if (hero == nullptr || !hero->definition || !hero->startingGold) {
      return false;
    }
    const auto character = static_cast<std::uint32_t>(hero->id);
    if (target.character != character) {
      target.character = character;
      TouchSetup();
    }
    return true;
  }
  const auto* hero = cts::content::FindCharacterInfo(
      static_cast<cts::battle::CharacterDefinitionId>(target.character));
  if (hero == nullptr || !hero->definition) {
    return false;
  }
  if (type == OnlineAdventureActionType::ConfirmCharacter) {
    if (target.characterConfirmed || action.arg != -1 || action.arg2 != -1) {
      return false;
    }
    auto random = target.random;
    auto offer =
        cts::content::AncientOffer::DrawPlayable(hero->pool, true, random);
    if (!offer) {
      lastError_ = "无法生成此角色的先古遗物";
      return false;
    }
    target.random = std::move(random);
    target.offer = std::move(offer);
    target.characterConfirmed = true;
    lastError_.clear();
    TouchSetup();
    return true;
  }

  if (!setup_->seats[0].characterConfirmed ||
      !setup_->seats[1].characterConfirmed || !target.offer ||
      target.ancientResult) {
    return false;
  }
  const auto& preview = target.offer->preview();
  if (type == OnlineAdventureActionType::ChooseAncient) {
    if (action.arg2 != -1 || action.arg < -1 ||
        action.arg >= static_cast<int>(preview.candidates.size())) {
      return false;
    }
    if (target.ancientSelection != action.arg) {
      target.ancientSelection = action.arg;
      target.selectedStarters.clear();
      target.cardPicks.assign(action.arg == 0 ? preview.groups.size() : 0,
                              kAncientPickUnset);
      TouchSetup();
    }
    return true;
  }
  const auto* candidate = target.SelectedCandidate();
  if (candidate == nullptr) {
    return false;
  }
  if (type == OnlineAdventureActionType::SelectAncientStarter) {
    const auto slot = static_cast<std::size_t>(action.arg);
    if (action.arg2 != target.ancientSelection || action.arg < 0 ||
        slot >= target.offer->starters().size() ||
        candidate->starterCount == 0) {
      return false;
    }
    auto& selected = target.selectedStarters;
    const auto existing = std::find(selected.begin(), selected.end(), slot);
    if (existing != selected.end()) {
      if (candidate->id == cts::content::ancient::B05 &&
          existing == selected.begin()) {
        // 第二次选择固定用于变形，不能自动改成删除。
        selected.clear();
      } else {
        selected.erase(existing);
      }
    } else if (selected.size() < candidate->starterCount) {
      selected.push_back(slot);
    } else {
      return false;
    }
    TouchSetup();
    return true;
  }
  if (type == OnlineAdventureActionType::SelectAncientCard) {
    const auto group = static_cast<std::size_t>(action.arg);
    if (target.ancientSelection != 0 || action.arg < 0 ||
        group >= target.cardPicks.size() || action.arg2 < kAncientPickUnset ||
        action.arg2 >= static_cast<int>(preview.groups[group].size()) ||
        (action.arg2 == kAncientPickSkip && !preview.CanSkipGroups())) {
      return false;
    }
    if (target.cardPicks[group] != action.arg2) {
      target.cardPicks[group] = action.arg2;
      TouchSetup();
    }
    return true;
  }
  if (type == OnlineAdventureActionType::ConfirmAncient && action.arg == -1 &&
      action.arg2 == -1) {
    const int hp = hero->definition->baseMaxHp;
    const auto choice = target.PendingChoice(hp, hp);
    if (!choice) {
      return false;
    }
    auto random = target.random;
    const auto starters = target.offer->starters();  // 确认时消耗原始起始牌组。
    auto result = target.offer->Confirm(*choice, hp, hp, random);
    if (!result) {
      return false;
    }
    setup_->cardNotices[seat] = AncientCardNotices(*choice, starters, *result);
    target.random = std::move(random);
    target.ancientResult = std::move(result);
    TouchSetup();
    return true;
  }
  return false;
}

/***************************************************************************
  函数名称：OnlineLobby::TryFinishSetup
  功    能：尝试结束入场配置。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 cts::content::GenerateStageMap、run->SetReplayCapture、replayRecorderFactory_。
 ***************************************************************************/
bool OnlineLobby::TryFinishSetup() {
  if (!setupPhase_ || !setup_) {
    return false;
  }
  for (int i = 0; i < 2; ++i) {
    if (!setup_->seats[i].characterConfirmed ||
        !setup_->seats[i].ancientResult) {
      return false;
    }
  }
  std::optional<cts::content::StageMap> stageMap =
      cts::content::GenerateStageMap(1, runSeed_);
  if (!stageMap.has_value()) {
    lastError_ = "生成冒险地图失败";
    return false;
  }
  try {
    std::vector<cts::content::AdventureSeat> seats;
    for (int i = 0; i < 2; ++i) {
      cts::content::AdventureSeat seat;
      seat.player = static_cast<cts::battle::PlayerId>(i + 1);
      seat.character = static_cast<cts::battle::CharacterDefinitionId>(
          setup_->seats[i].character);
      seat.ancient = setup_->seats[i].ancientResult;
      seats.push_back(std::move(seat));
    }
    auto run = std::make_unique<cts::content::AdventureRun>(
        seats, std::move(*stageMap), runSeed_,
        std::set<cts::content::EventId>{}, cts::content::AdventureBalance{},
        cts::content::AdventureMode::Campaign, std::nullopt, true);
    if (replayRecorderFactory_) {
      try {
        run->SetReplayCapture(replayRecorderFactory_());
      } catch (...) {
        // 录像可选，创建记录器失败时继续游戏。
      }
    }
    hostRun_ = std::move(run);
    hostAdventure_ =
        std::make_unique<AdventureRunHost>(*hostRun_, host_->RunId());
    if (adventureCore_ != nullptr) {
      adventureCore_->SetRun(*hostRun_);
    }
    flow_ = std::make_unique<OnlineAdventureFlow>(*hostRun_, runSeed_);
    flow_->Initialize(setup_->cardNotices);
    setupPhase_ = false;
    setup_.reset();
    hasBroadcastRevision_ = false;
    lastError_.clear();
    return true;
  } catch (const std::exception&) {
    lastError_ = "冒险初始化失败";
    return false;
  }
}

/***************************************************************************
  函数名称：OnlineLobby::BuildSetupView
  功    能：构造入场配置视图。
  输入参数：无。
  返 回 值：联机冒险视图。
  说    明：处理过程中调用 cts::content::FindCharacterInfo、seat.offer->preview、SetupCards。
 ***************************************************************************/
OnlineAdventureView OnlineLobby::BuildSetupView() {
  OnlineAdventureView view;
  view.revision = setupRevision_;
  const bool bothChars = setup_ && setup_->seats[0].characterConfirmed &&
                         setup_->seats[1].characterConfirmed;
  view.phase = bothChars ? OnlineAdventurePhase::AncientSelect
                         : OnlineAdventurePhase::CharacterSelect;
  view.stage = 1;
  if (!setup_) {
    return view;
  }
  for (int i = 0; i < 2; ++i) {
    const HostSetupSeat& seat = setup_->seats[i];
    OnlinePlayerAdventureView pv;
    pv.player = static_cast<std::uint64_t>(i + 1);
    pv.character = seat.character;
    pv.characterConfirmed = seat.characterConfirmed;
    pv.ancientSelection = seat.ancientSelection;
    pv.ancientConfirmed = seat.ancientResult.has_value();
    pv.cardNotices = setup_->cardNotices[i];
    pv.done = pv.ancientConfirmed;
    const auto* hero = cts::content::FindCharacterInfo(
        static_cast<cts::battle::CharacterDefinitionId>(seat.character));
    if (hero != nullptr && hero->definition) {
      pv.hp = hero->definition->baseMaxHp;
      pv.maxHp = hero->definition->baseMaxHp;
    }
    if (seat.offer.has_value() && bothChars) {
      const auto& preview = seat.offer->preview();
      for (std::size_t c = 0; c < preview.candidates.size(); ++c) {
        const auto& candidate = preview.candidates[c];
        OnlineAncientChoiceView choice;
        choice.id = static_cast<std::uint64_t>(candidate.id);
        choice.name = std::string(candidate.name);
        choice.effect = std::string(candidate.effect);
        choice.hpCost = candidate.hpCost;
        choice.maxHpCost = candidate.maxHpCost;
        choice.starterCount = static_cast<int>(candidate.starterCount);
        pv.ancientChoices.push_back(std::move(choice));
      }
      pv.ancientGifts = SetupCards(preview.gifts);
      if (preview.shownRelic) {
        pv.ancientShownRelic = static_cast<std::uint64_t>(*preview.shownRelic);
      }
      if (const auto* candidate = seat.SelectedCandidate()) {
        pv.ancientId = static_cast<std::uint64_t>(candidate->id);
        if (!seat.ancientResult && candidate->starterCount > 0) {
          pv.ancientSelectedStarters = seat.selectedStarters;
          for (std::size_t slot = 0; slot < seat.offer->starters().size();
               ++slot) {
            pv.ancientStarterTargets.push_back(slot);
          }
        }
        if (seat.ancientSelection == 0) {
          for (const auto& group : preview.groups) {
            pv.ancientCardGroups.push_back(SetupCards(group));
          }
          pv.ancientCardPicks = seat.cardPicks;
          pv.ancientCanSkipCardGroups = preview.CanSkipGroups();
        }
      }
      if (seat.ancientResult) {
        pv.hp = seat.ancientResult->hp;
        pv.maxHp = seat.ancientResult->maxHp;
        pv.deckCards = SetupCards(seat.ancientResult->deck);
      } else {
        pv.deckCards = SetupCards(seat.offer->starters());
        pv.ancientReady = seat.PendingChoice(pv.hp, pv.maxHp).has_value();
      }
      pv.deckSize = static_cast<int>(pv.deckCards.size());
    }
    view.players.push_back(std::move(pv));
  }
  return view;
}

/***************************************************************************
  函数名称：OnlineLobby::StartPendingHostBattle
  功    能：开始待处理房主战斗。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host_->GuestJoined、flow_->TakePendingBattle、flow_->BattleSeed。
 ***************************************************************************/
bool OnlineLobby::StartPendingHostBattle() {
  // 访客断线时，队列中的投票可能刚刚生效。
  // 保留选中的战斗，直到双方都能开始。
  if (!host_ || !host_->GuestJoined() || !hostAdventure_ || !flow_ ||
      setupPhase_) {
    return false;
  }
  const std::optional<protocol::BattleId> pending = flow_->TakePendingBattle();
  if (!pending.has_value()) {
    return false;
  }
  const std::uint64_t battleSeed = flow_->BattleSeed(*pending);
  if (!hostAdventure_->StartRoomBattle(*host_, *pending, battleSeed)) {
    flow_->OnBattleStartFailed();
    BroadcastHostAdventureState();
    lastError_ = "开始冒险战斗失败";
    return false;
  }
  if (hostClient_) {
    hostClient_->Poll();
  }
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::BroadcastHostAdventureState
  功    能：广播房主冒险状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 BuildSetupView、flow_->View、host_->GuestJoined。
 ***************************************************************************/
void OnlineLobby::BroadcastHostAdventureState() {
  if (!host_ || (!flow_ && !setupPhase_)) {
    return;
  }
  const OnlineAdventureView view =
      setupPhase_ ? BuildSetupView() : flow_->View();
  hasBroadcastRevision_ =
      !host_->GuestJoined() ||
      host_->SendAdventureState(view.revision, EncodeOnlineAdventureView(view));
  if (hasBroadcastRevision_) {
    lastBroadcastRevision_ = view.revision;
  }
  // 每场战斗结束后 HostSession 返回大厅。整局结算后才关闭房间，并确保已加入的访客收到结果。
  if (IsTerminalAdventurePhase(view.phase) && !host_->Completed()) {
    host_->MarkCompleted();
    DeleteHostSave(HostSavePath(saveDirectory_));
  }
  // 归档稳定的房主视图，其中仍保留本地回放键。
  PublishTerminalHistory(view);
}

/***************************************************************************
  函数名称：OnlineLobby::PublishTerminalHistory
  功    能：发布终局历史。
  输入参数：view：待补充的公开视图。
  返 回 值：无。
  说    明：处理过程中调用 TerminalOutcome、sink。
 ***************************************************************************/
void OnlineLobby::PublishTerminalHistory(const OnlineAdventureView& view) {
  const auto outcome = TerminalOutcome(view);
  if (!outcome || !terminalHistorySink_ || !view.statistics ||
      view.statistics->id.empty() || view.statistics->active ||
      view.statistics->outcome != outcome) {
    return;
  }
  // 调用外部逻辑前先标记，防止重复轮询发布同一局。
  if (publishedTerminalRuns_.insert(view.statistics->id).second) {
    const auto sink = terminalHistorySink_;
    const auto statistics = *view.statistics;
    sink(statistics);
  }
}

/***************************************************************************
  函数名称：OnlineLobby::SetMultiplayerSaveDirectory
  功    能：设置联机存档目录。
  输入参数：directory：存档目录。
  返 回 值：无。
  说    明：由 OnlineLobby 提供，使用当前实例的状态。
 ***************************************************************************/
void OnlineLobby::SetMultiplayerSaveDirectory(const std::string& directory) {
  saveDirectory_ = directory;
}

/***************************************************************************
  函数名称：OnlineLobby::SaveDirectory
  功    能：读取存档目录。
  输入参数：无。
  返 回 值：存档目录对应的文本的引用。
  说    明：直接访问成员 saveDirectory_。
 ***************************************************************************/
const std::string& OnlineLobby::SaveDirectory() const { return saveDirectory_; }

/***************************************************************************
  函数名称：OnlineLobby::HasHostSave
  功    能：检查是否存在房主存档。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 ReadHostSave、HostSavePath。
 ***************************************************************************/
bool OnlineLobby::HasHostSave() const {
  OnlineHostSave save;
  return ReadHostSave(save, HostSavePath(saveDirectory_)) && !save.completed;
}

/***************************************************************************
  函数名称：OnlineLobby::HasGuestSave
  功    能：检查是否存在访客存档。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：处理过程中调用 ReadGuestSave、GuestSavePath。
 ***************************************************************************/
bool OnlineLobby::HasGuestSave() const {
  OnlineGuestSave save;
  return ReadGuestSave(save, GuestSavePath(saveDirectory_));
}

/***************************************************************************
  函数名称：OnlineLobby::RollbackHostRoomToEntry
  功    能：回滚房主房间转为条目。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 flow_->TakeRoomEntrySnapshot、cts::content::DecodeAdventure、host_->RunId。
 ***************************************************************************/
void OnlineLobby::RollbackHostRoomToEntry() {
  if (!flow_ || !host_) {
    return;
  }
  OnlineAdventureSavePoint entry;
  if (!flow_->TakeRoomEntrySnapshot(entry)) {
    return;
  }
  const std::string encoded(entry.checkpoint.begin(), entry.checkpoint.end());
  const auto decoded = cts::content::DecodeAdventure(encoded);
  if (!decoded) {
    return;
  }
  try {
    auto run = std::make_unique<cts::content::AdventureRun>(*decoded);
    hostRun_ = std::move(run);
    hostAdventure_ =
        std::make_unique<AdventureRunHost>(*hostRun_, host_->RunId());
    if (adventureCore_ != nullptr) {
      adventureCore_->SetRun(*hostRun_);
    }
    flow_ = std::make_unique<OnlineAdventureFlow>(*hostRun_, runSeed_);
    flow_->Initialize();
    flow_->RestoreSavePoint(entry);
    hasBroadcastRevision_ = false;
    lastBroadcastRevision_ = 0;
    routeDrawPending_ = false;
    lastError_.clear();
  } catch (const std::exception&) {
    lastError_ = "回滚房间入口失败";
  }
}

/***************************************************************************
  函数名称：OnlineLobby::SaveHostAndQuit
  功    能：保存房主进度并退出房间。
  输入参数：无。
  返 回 值：保存成功并关闭房间时为 true，否则为 false。
  说    明：先保存检查点，再通知访客暂停并释放房主客户端。
 ***************************************************************************/
bool OnlineLobby::SaveHostAndQuit() {
  if (!host_ || !flow_ || !adventureStarted_ || setupPhase_) {
    lastError_ = "当前没有可保存的联机冒险";
    return false;
  }
  OnlineAdventureSavePoint point;
  if (!flow_->CaptureSavePoint(point)) {
    lastError_ = "当前阶段无法保存，请完成当前选择后再试";
    return false;
  }
  if (point.completed) {
    lastError_ = "冒险已结束，无需保存";
    return false;
  }
  OnlineHostSave save;
  save.room = hostRoomId_;
  save.runId = host_->RunId();
  save.seed = runSeed_;
  save.roomName = hostRoomName_;
  save.hostName = hostName_;
  save.preferredTcpPort = host_->Port();
  save.completed = false;
  save.atRoomEntry = point.atRoomEntry;
  save.savePhase = point.savePhase;
  save.roomType = point.roomType;
  save.battleSeed = point.battleSeed;
  save.nextBattleId = point.nextBattleId;
  save.randomDraws = point.randomDraws;
  save.stage = point.stage;
  save.current = point.current;
  save.visited = point.visited;
  save.checkpointBytes = point.checkpoint;
  const OnlineAdventureView view = flow_->View();
  const protocol::RoomState room = host_->CurrentRoom();
  for (const protocol::RoomPlayer& player : room.players) {
    OnlineSeatSave seat;
    seat.player = player.player;
    seat.isHost = player.isHost;
    seat.displayName = player.displayName;
    if (!player.isHost) {
      seat.credential = host_->GuestCredential();
    }
    for (const OnlinePlayerAdventureView& pv : view.players) {
      if (pv.player == static_cast<std::uint64_t>(player.player)) {
        seat.character = pv.character;
      }
    }
    save.seats.push_back(std::move(seat));
  }
  if (save.seats.empty()) {
    OnlineSeatSave seat;
    seat.player = protocol::kHostPlayer;
    seat.isHost = true;
    seat.displayName = hostName_;
    save.seats.push_back(std::move(seat));
  }
  std::string error;
  if (!WriteHostSave(save, HostSavePath(saveDirectory_), &error)) {
    lastError_ = "保存多人存档失败：" + error;
    return false;
  }
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "host save written");
#endif
  host_->PauseAndCloseGuests(protocol::RoomPauseReason::HostSavedAndQuit);
  StopHost();
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::RestoreHostFromSave
  功    能：恢复房主来源存档。
  输入参数：config：本次操作的配置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ReadHostSave、HostSavePath、cts::content::DecodeAdventure。
 ***************************************************************************/
bool OnlineLobby::RestoreHostFromSave(const RoomDiscoveryConfig& config) {
  if (host_) {
    lastError_ = "房主房间已经创建";
    return false;
  }
  OnlineHostSave save;
  std::string error;
  if (!ReadHostSave(save, HostSavePath(saveDirectory_), &error)) {
    lastError_ = "没有可恢复的多人存档：" + error;
    return false;
  }
  if (save.completed) {
    lastError_ = "多人存档对应的冒险已经结束";
    return false;
  }
  const std::string encoded(save.checkpointBytes.begin(),
                            save.checkpointBytes.end());
  auto decoded = cts::content::DecodeAdventure(encoded);
  if (!decoded) {
    lastError_ = "冒险进度存档无效";
    return false;
  }
  auto core = std::make_unique<AdventureRunBattleCore>();
  adventureCore_ = core.get();
  if (!StartHostInternal(save.roomName, save.hostName, std::move(core),
                         save.room, config, save.preferredTcpPort,
                         save.runId)) {
    adventureCore_ = nullptr;
    return false;
  }
  try {
    hostRun_ =
        std::make_unique<cts::content::AdventureRun>(std::move(*decoded));
    hostAdventure_ =
        std::make_unique<AdventureRunHost>(*hostRun_, host_->RunId());
    adventureCore_->SetRun(*hostRun_);
    flow_ = std::make_unique<OnlineAdventureFlow>(*hostRun_, save.seed);
    flow_->Initialize();
  } catch (const std::exception&) {
    lastError_ = "恢复冒险失败";
    StopHost();
    adventureCore_ = nullptr;
    return false;
  }
  runSeed_ = save.seed;
  hostName_ = save.hostName;
  hostRoomName_ = save.roomName;
  hostRoomId_ = save.room;
  adventureStarted_ = true;
  setupPhase_ = false;
  setup_.reset();
  setupRevision_ = 0;
  pendingGuestActions_.clear();
  lastGuestJoined_ = false;
  lastGuestFlowRequest_ = 0;
  hasBroadcastRevision_ = false;
  lastBroadcastRevision_ = 0;
  routeDrawPending_ = false;
  OnlineAdventureSavePoint point;
  point.atRoomEntry = save.atRoomEntry;
  point.savePhase = save.savePhase;
  point.roomType = save.roomType;
  point.battleSeed = save.battleSeed;
  point.nextBattleId = save.nextBattleId;
  point.randomDraws = save.randomDraws;
  point.stage = save.stage;
  point.current = save.current;
  point.visited = save.visited;
  point.checkpoint = save.checkpointBytes;
  flow_->RestoreSavePoint(point);
  for (const OnlineSeatSave& seat : save.seats) {
    if (!seat.isHost) {
      host_->RestoreGuestSeat(seat.displayName, seat.credential);
    }
  }
  // HostSession 只有预留已保存的访客席位后才能准备恢复战斗，否则继续排队。
  if (point.atRoomEntry && host_->Resumable()) {
    const auto restored = flow_->TakePendingBattle();
    if (!restored ||
        !host_->ArmPendingRestoredBattle(
            hostAdventure_->MakeRoomCheckpoint(save.battleSeed),
            hostAdventure_->MakeRestoreFactory(save.battleSeed), *restored)) {
      StopHost();
      lastError_ = "恢复房间战斗失败";
      return false;
    }
  }
  host_->SetAdventureHandler(
      [this](protocol::PlayerId, const std::vector<std::uint8_t>& payload) {
        pendingGuestActions_.push_back(payload);
      });
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "host save restored");
#endif
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::StopHost
  功    能：停止房主侧的发现和会话。
  输入参数：无。
  返 回 值：无。
  说    明：先停止借用会话的发现服务，再释放战斗客户端及房主对象。
 ***************************************************************************/
void OnlineLobby::StopHost() {
#if defined(__ANDROID__)
  if (host_) {
    __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "host stopped");
  }
#endif
  presentedHostCardNotices_ = 0;
  setup_.reset();
  setupPhase_ = false;
  setupRevision_ = 0;
  adventureCore_ = nullptr;
  lastGuestJoined_ = false;
  routeDrawPending_ = false;
  if (discoveryHost_) {
    discoveryHost_->Stop();
    discoveryHost_.reset();
  }
  if (hostClient_) {
    hostClient_.reset();
  }
  if (hostAdventure_) {
    hostAdventure_.reset();
  }
  if (host_) {
    host_->Close();
    host_.reset();
  }
  flow_.reset();
  if (hostRun_) {
    hostRun_.reset();
  }
  adventureStarted_ = false;
  lastBroadcastRevision_ = 0;
  hasBroadcastRevision_ = false;
  pendingGuestActions_.clear();
  runSeed_ = 0;
  lastSettledHostBattle_.reset();
  hostName_.clear();
  hostRoomName_.clear();
  hostRoomId_ = 0;
  lastGuestFlowRequest_ = 0;
}

/***************************************************************************
  函数名称：OnlineLobby::Hosting
  功    能：正在建房。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 host_ != nullptr 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool OnlineLobby::Hosting() const { return host_ != nullptr; }

/***************************************************************************
  函数名称：OnlineLobby::HostRoomId
  功    能：取得房主房间编号。
  输入参数：无。
  返 回 值：房间编号。
  说    明：处理过程中调用 host_->Room。
 ***************************************************************************/
protocol::RoomId OnlineLobby::HostRoomId() const {
  return host_ ? host_->Room() : protocol::RoomId{0};
}

/***************************************************************************
  函数名称：OnlineLobby::HostTcpPort
  功    能：取得房主TCP端口。
  输入参数：无。
  返 回 值：房主TCP端口。
  说    明：处理过程中调用 host_->Port。
 ***************************************************************************/
std::uint16_t OnlineLobby::HostTcpPort() const {
  return host_ ? host_->Port() : 0;
}

/***************************************************************************
  函数名称：OnlineLobby::HostDiscoveryPort
  功    能：取得房主发现端口。
  输入参数：无。
  返 回 值：房主发现端口。
  说    明：处理过程中调用 discoveryHost_->Port。
 ***************************************************************************/
std::uint16_t OnlineLobby::HostDiscoveryPort() const {
  return discoveryHost_ ? discoveryHost_->Port() : 0;
}

/***************************************************************************
  函数名称：OnlineLobby::HostRoomState
  功    能：取得房主房间状态。
  输入参数：无。
  返 回 值：房间状态。
  说    明：处理过程中调用 host_->CurrentRoom。
 ***************************************************************************/
protocol::RoomState OnlineLobby::HostRoomState() const {
  if (!host_) {
    return protocol::RoomState{};
  }
  return host_->CurrentRoom();
}

/***************************************************************************
  函数名称：OnlineLobby::Host
  功    能：查询房主会话。
  输入参数：无。
  返 回 值：借用指针，未建房时为空。
  说    明：会话由大厅持有，停止房主后失效。
 ***************************************************************************/
HostSession* OnlineLobby::Host() const { return host_.get(); }

/***************************************************************************
  函数名称：OnlineLobby::HostClient
  功    能：获取房主战斗客户端。
  输入参数：无。
  返 回 值：借用指针，未创建或已释放时为 nullptr。
  说    明：客户端由大厅持有，停止房主会话后不可继续使用。
 ***************************************************************************/
HostBattleClient* OnlineLobby::HostClient() const { return hostClient_.get(); }

/***************************************************************************
  函数名称：OnlineLobby::HostAdventureHost
  功    能：取得房主冒险房主。
  输入参数：无。
  返 回 值：冒险执行房主指针。
  说    明：以 hostAdventure_.get() 为依据。
 ***************************************************************************/
AdventureRunHost* OnlineLobby::HostAdventureHost() const {
  return hostAdventure_.get();
}

/***************************************************************************
  函数名称：OnlineLobby::HostRun
  功    能：取得房主执行。
  输入参数：无。
  返 回 值：冒险会话指针。
  说    明：以 hostRun_.get() 为依据。
 ***************************************************************************/
cts::content::AdventureRun* OnlineLobby::HostRun() const {
  return hostRun_.get();
}

/***************************************************************************
  函数名称：OnlineLobby::BothReady
  功    能：双方准备状态。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host_->CurrentRoom。
 ***************************************************************************/
bool OnlineLobby::BothReady() const {
  if (!host_) {
    return false;
  }
  const protocol::RoomState state = host_->CurrentRoom();
  return state.phase == protocol::RoomPhase::Lobby &&
         state.players.size() == protocol::kDiscoveryMaxPlayers &&
         std::all_of(state.players.begin(), state.players.end(),
                     [](const auto& player) {
                       return player.connected && player.ready;
                     });
}

/***************************************************************************
  函数名称：OnlineLobby::StartAdventure
  功    能：开始冒险。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host_->BattleRunning、BothReady、TouchSetup。
 ***************************************************************************/
bool OnlineLobby::StartAdventure() {
  if (!host_ || adventureCore_ == nullptr) {
    lastError_ = "尚未创建联机冒险房间";
    return false;
  }
  if (host_->BattleRunning()) {
    lastError_ = "战斗已经开始";
    return false;
  }
  if (!BothReady()) {
    lastError_ = "需要双方都准备后才能开始冒险";
    return false;
  }
  if (adventureStarted_) {
    lastError_ = "冒险已经开始";
    return false;
  }
  adventureStarted_ = true;
  setupPhase_ = true;
  setup_ = std::make_unique<HostSetupState>();
  setup_->seats[0].random.engine.seed(runSeed_ ^ 0xC0FFEE123456789ULL);
  setup_->seats[1].random.engine.seed(runSeed_ ^ 0x9E3779B97F4A7C15ULL);
  setupRevision_ = 0;
  TouchSetup();
  hasBroadcastRevision_ = false;
  BroadcastHostAdventureState();
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::StartAdventureBattle
  功    能：开始冒险战斗。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 StartAdventure() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool OnlineLobby::StartAdventureBattle() { return StartAdventure(); }

/***************************************************************************
  函数名称：OnlineLobby::HostAdventureStarted
  功    能：房主冒险开始。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 host_ != nullptr && adventureStarted_ 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool OnlineLobby::HostAdventureStarted() const {
  return host_ != nullptr && adventureStarted_;
}

/***************************************************************************
  函数名称：OnlineLobby::AdventureView
  功    能：取得冒险视图。
  输入参数：无。
  返 回 值：联机冒险视图。
  说    明：处理过程中调用 BuildSetupView、flow_->View。
 ***************************************************************************/
OnlineAdventureView OnlineLobby::AdventureView() {
  if (host_ && adventureStarted_) {
    if (setupPhase_) {
      return BuildSetupView();
    }
    if (flow_) {
      return flow_->View();
    }
  }
  return guestView_;
}

/***************************************************************************
  函数名称：OnlineLobby::PresentedCardNoticeCount
  功    能：取得已展示牌提示数量。
  输入参数：无。
  返 回 值：已展示牌提示数量。
  说    明：处理过程中调用 HostAdventureStarted。
 ***************************************************************************/
std::size_t OnlineLobby::PresentedCardNoticeCount() const {
  return HostAdventureStarted() ? presentedHostCardNotices_
                                : presentedGuestCardNotices_;
}

/***************************************************************************
  函数名称：OnlineLobby::MarkCardNoticePresented
  功    能：标记牌提示已展示。
  输入参数：index：目标索引。
  返 回 值：无。
  说    明：处理过程中调用 HostAdventureStarted。
 ***************************************************************************/
void OnlineLobby::MarkCardNoticePresented(std::size_t index) {
  auto& count = HostAdventureStarted() ? presentedHostCardNotices_
                                       : presentedGuestCardNotices_;
  if (index == count) ++count;
}

/***************************************************************************
  函数名称：OnlineLobby::SubmitAdventureAction
  功    能：提交冒险行为。
  输入参数：action：待执行的行为。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ApplySetupAction、flow_->Apply、ProcessHostAdventure。
 ***************************************************************************/
bool OnlineLobby::SubmitAdventureAction(OnlineAdventureAction action) {
  if (host_ && adventureStarted_) {
    bool applied = false;
    if (setupPhase_) {
      applied = ApplySetupAction(0, action);
    } else if (flow_) {
      applied = flow_->Apply(cts::battle::PlayerId{1}, action);
    }
    ProcessHostAdventure();
    return applied;
  }
  if (GuestJoined() && guestViewValid_) {
    action.requestId = nextAdventureRequest_++;
    const std::vector<std::uint8_t> payload =
        EncodeOnlineAdventureAction(action);
    const bool sent = guest_->SendAdventureAction(action.requestId, payload);
    if (!sent) {
      lastError_ = "发送冒险操作失败";
    }
    return sent;
  }
  lastError_ = "当前不在联机冒险中";
  return false;
}

/***************************************************************************
  函数名称：OnlineLobby::TrySettleHostBattle
  功    能：尝试结算房主战斗。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 flow_->Phase、host_->Completed、host_->BattleRunning。
 ***************************************************************************/
bool OnlineLobby::TrySettleHostBattle() {
  if (!host_ || !hostAdventure_ || !hostClient_ || !hostRun_ || !flow_ ||
      flow_->Phase() != OnlineAdventurePhase::Battle || host_->Completed() ||
      host_->BattleRunning() || host_->ActiveBattle() ||
      host_->PendingRestoredBattle() ||
      host_->CurrentRoom().phase != protocol::RoomPhase::Lobby) {
    return false;
  }
  // 正常终局分发时大厅保留当前网络配置。停止时清空，重连后可能已有新战斗编号。
  const auto& setup = host_->CurrentSetup();
  const auto& started = hostRun_->StartedSetup();
  if (!setup || !started || setup->battle != ToProtocol(started->battle) ||
      setup->battle == lastSettledHostBattle_) {
    return false;
  }
  const auto published = hostClient_->latestSnapshot();
  if (!published || published->stamp.battle != started->battle ||
      !published->outcome) {
    return false;
  }
  // 展示缓存可能含旧帧，提交整局结果前必须核对同一权威版本的真实结局。
  using cts::battle::BattleOutcome;
  using cts::battle::BattlePhase;
  const auto terminal = hostRun_->Snapshot();
  if (terminal.stamp.battle != started->battle ||
      terminal.stamp.version != published->stamp.version ||
      terminal.outcome != published->outcome ||
      !((terminal.outcome == BattleOutcome::Victory &&
         terminal.phase == BattlePhase::Victory) ||
        (terminal.outcome == BattleOutcome::Defeat &&
         terminal.phase == BattlePhase::Defeat))) {
    return false;
  }
  if (!flow_->OnBattleFinished(hostAdventure_->Finish())) {
    lastError_ = "战斗结算失败";
    return false;
  }
  lastSettledHostBattle_ = setup->battle;
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::FinishAdventureBattle
  功    能：结束冒险战斗。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host_->CurrentSetup、TrySettleHostBattle、RefreshHostBattleStatistics。
 ***************************************************************************/
bool OnlineLobby::FinishAdventureBattle() {
  if (!host_ || !flow_ || !adventureStarted_) {
    lastError_ = "尚未在联机冒险中";
    return false;
  }
  if (const auto& setup = host_->CurrentSetup();
      setup && setup->battle == lastSettledHostBattle_) {
    lastError_.clear();
    return true;
  }
  if (!TrySettleHostBattle()) {
    lastError_ = "战斗结算失败";
    return false;
  }
  RefreshHostBattleStatistics();
  BroadcastHostAdventureState();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::RestartAdventureBattle
  功    能：重开冒险战斗。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host_->BattleRunning、host_->ActiveBattle、flow_->RestartBattle。
 ***************************************************************************/
bool OnlineLobby::RestartAdventureBattle() {
  if (!host_ || !hostAdventure_ || !flow_ || !adventureStarted_ ||
      setupPhase_) {
    lastError_ = "当前无法重置战斗";
    return false;
  }
  if (!host_->BattleRunning() || !host_->ActiveBattle().has_value()) {
    lastError_ = "当前没有进行中的战斗";
    return false;
  }
  const protocol::BattleId fresh = flow_->RestartBattle();
  if (fresh == protocol::BattleId{0}) {
    lastError_ = "重置战斗失败";
    return false;
  }
  const bool restarted = hostAdventure_->RestartRoomBattle(
      *host_, fresh, flow_->BattleSeed(fresh));
  flow_->TakePendingBattle();
  if (!restarted) {
    lastError_ = "重置战斗失败";
    return false;
  }
  if (hostClient_) {
    hostClient_->Poll();
  }
  RefreshHostBattleStatistics();
  BroadcastHostAdventureState();
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::DebugWinAdventureBattle
  功    能：调试胜利冒险战斗。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host_->ActiveBattle、hostRun_->DebugWin、ToBattle。
 ***************************************************************************/
bool OnlineLobby::DebugWinAdventureBattle() {
#ifdef NDEBUG
  return false;
#else
  if (!host_ || !hostRun_ || !host_->ActiveBattle().has_value()) {
    return false;
  }
  const cts::battle::BattleUpdate update =
      hostRun_->DebugWin(ToBattle(*host_->ActiveBattle()));
  if (!update.frame.has_value()) {
    return false;
  }
  host_->InjectLocalUpdate(ToProtocol(update));
  if (hostClient_) {
    hostClient_->Poll();
  }
  return true;
#endif
}

/***************************************************************************
  函数名称：OnlineLobby::HostBattleStarted
  功    能：房主战斗开始。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 host_->ActiveBattle、hostClient_->latestSnapshot。
 ***************************************************************************/
bool OnlineLobby::HostBattleStarted() const {
  if (!host_ || !host_->ActiveBattle().has_value() || !hostClient_) {
    return false;
  }
  const auto snapshot = hostClient_->latestSnapshot();
  return snapshot.has_value() &&
         static_cast<std::uint64_t>(snapshot->stamp.battle) ==
             static_cast<std::uint64_t>(*host_->ActiveBattle()) &&
         !snapshot->outcome.has_value();
}

/***************************************************************************
  函数名称：OnlineLobby::HostActiveBattle
  功    能：取得房主活跃战斗。
  输入参数：无。
  返 回 值：战斗场次，未取得结果时为空。
  说    明：处理过程中调用 host_->ActiveBattle。
 ***************************************************************************/
std::optional<protocol::BattleId> OnlineLobby::HostActiveBattle() const {
  if (!host_) {
    return std::nullopt;
  }
  return host_->ActiveBattle();
}

/***************************************************************************
  函数名称：OnlineLobby::StartDiscovery
  功    能：开始发现。
  输入参数：displayName：玩家显示名称；config：本次操作的配置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 discoveryClient_->Stop、discoveryClient_->Start、discoveryClient_->LastError。
 ***************************************************************************/
bool OnlineLobby::StartDiscovery(const std::string& displayName,
                                 const RoomDiscoveryConfig& config) {
  if (guest_) {
    lastError_ = "已加入房间，请先离开当前房间";
    return false;
  }
  if (discoveryClient_) {
    discoveryClient_->Stop();
    discoveryClient_.reset();
  }
  guestDisplayName_ = displayName.empty() ? "Guest" : displayName;
  discoveryClient_ = std::make_unique<RoomDiscoveryClient>(config);
  if (!discoveryClient_->Start()) {
    lastError_ = "房间搜索启动失败：" + discoveryClient_->LastError();
    discoveryClient_.reset();
    return false;
  }
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::PollGuest
  功    能：轮询访客。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 discoveryClient_->Poll、discoveryClient_->LastError、guest_->Poll。
 ***************************************************************************/
void OnlineLobby::PollGuest() {
  if (discoveryClient_) {
    discoveryClient_->Poll();
    if (!discoveryClient_->LastError().empty()) {
      lastError_ = "搜索失败，请尝试手动直连：" + discoveryClient_->LastError();
    }
  }
  if (!guest_) {
    return;
  }
  guest_->Poll();
  ClientSession* session = guest_->Session();
  if (session == nullptr) {
    return;
  }
  // 已处理的拒绝回执保留给界面读取，避免每帧重复清理存档。
  if (guestDisconnected_ && !session->JoinAccepted()) {
    return;
  }
  bool joinedNow = false;
  if (session->JoinAccepted() && !guestJoinedSeen_) {
    guestJoinedSeen_ = true;
    joinedNow = true;
    guestRoomPaused_ = false;
    if (static_cast<std::uint64_t>(session->JoinRunId()) != 0) {
      guestRunId_ = session->JoinRunId();
    }
    if (session->JoinResumed()) {
      if (guestCredential_.empty()) {
        OnlineGuestSave saved;
        if (ReadMatchingGuestSave(lastGuestRoom_, guestRunId_, saved)) {
          guestCredential_ = saved.credential;
        }
      }
      guestReadyOnJoin_ = true;
    } else {
      if (!session->IssuedCredential().empty()) {
        guestCredential_ = session->IssuedCredential();
      }
      guestReadyOnJoin_ = false;
    }
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "guest joined resumed=%d",
                        session->JoinResumed());
#endif
    lastError_.clear();
    PersistGuestSave();
  }
  protocol::RoomPausedNotice paused;
  if (guest_->TakeRoomPaused(paused)) {
    // 加入成功和暂停通知可能在连接关闭前一起到达。
    guestRoomPaused_ = true;
    guestReadyOnJoin_ = false;
    lastError_ = "房主已保存并退出，房间暂时关闭";
  }
  if (!session->JoinAccepted()) {
    const protocol::JoinRejectReason reason = session->JoinReason();
    if (reason != protocol::JoinRejectReason::None) {
      guestDisconnected_ = true;
      std::string message;
      if (ParseJoinRejected(reason, message)) {
        lastError_ = message;
      }
#if defined(__ANDROID__)
      __android_log_print(ANDROID_LOG_WARN, "CTS_NET",
                          "join rejected reason=%d", static_cast<int>(reason));
#endif
      if (reason == protocol::JoinRejectReason::InvalidCredential ||
          reason == protocol::JoinRejectReason::RoomExpired ||
          reason == protocol::JoinRejectReason::RoomCompleted) {
        ForgetGuestSave();
      }
      return;
    }
    if (!session->Connected() ||
        std::chrono::steady_clock::now() >= joinDeadline_) {
      lastError_ = session->Connected()
                       ? "房主响应超时，请重试"
                       : "加入前连接已关闭，请检查房间和游戏版本";
      guest_.reset();
      guestDisconnected_ = true;
      return;
    }
  }
  bool receivedView = false;
  std::uint64_t revision = 0;
  std::vector<std::uint8_t> payload;
  while (session->JoinAccepted() &&
         session->TakeAdventureState(revision, payload)) {
    OnlineAdventureView decoded;
    if (DecodeOnlineAdventureView(payload, decoded) &&
        decoded.revision == revision) {
      guestView_ = std::move(decoded);
      guestViewValid_ = true;
      receivedView = true;
    }
  }
  if (guestJoinedSeen_ && !session->Connected()) {
#if defined(__ANDROID__)
    if (!guestDisconnected_) {
      __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "guest disconnected");
    }
#endif
    guestDisconnected_ = true;
    guestReadyOnJoin_ = false;
    if (!guestRoomPaused_) {
      lastError_ = "与房主的连接已断开";
    }
  } else if (session->JoinAccepted()) {
    guestDisconnected_ = false;
    if (joinedNow && guestReadyOnJoin_) {
      guestReadyOnJoin_ = false;
      guest_->SendReady(true);
    }
  }
  // 已结算的冒险视图足以归档。单独收到战斗帧时，保留重连存档并等待整局结果。
  if (receivedView) {
    const auto outcome = TerminalOutcome(guestView_);
    const bool completed =
        outcome &&
        (!guestView_.statistics || (!guestView_.statistics->active &&
                                    guestView_.statistics->outcome == outcome));
    PublishTerminalHistory(guestView_);
    if (completed) {
      ForgetGuestSave();
    }
  }
}

/***************************************************************************
  函数名称：OnlineLobby::RefreshRooms
  功    能：刷新房间。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 discoveryClient_->Refresh。
 ***************************************************************************/
bool OnlineLobby::RefreshRooms() {
  if (!discoveryClient_) {
    lastError_ = "尚未开始搜索房间";
    return false;
  }
  discoveryClient_->Refresh();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::Rooms
  功    能：查询大厅可展示的房间。
  输入参数：无。
  返 回 值：当前发现的房间列表，未启动发现客户端时为空。
  说    明：从发现客户端取得列表，再结合本地房主状态处理。
 ***************************************************************************/
std::vector<DiscoveredRoom> OnlineLobby::Rooms() const {
  if (!discoveryClient_) {
    return {};
  }
  std::vector<DiscoveredRoom> rooms = discoveryClient_->Rooms();
  if (host_) {
    const protocol::RoomId ownRoom = HostRoomId();
    const std::uint16_t ownPort = HostTcpPort();
    rooms.erase(std::remove_if(rooms.begin(), rooms.end(),
                               [ownRoom, ownPort](const DiscoveredRoom& room) {
                                 return room.room == ownRoom &&
                                        room.tcpPort == ownPort;
                               }),
                rooms.end());
  }
  return rooms;
}

/***************************************************************************
  函数名称：OnlineLobby::JoinRoom
  功    能：加入房间。
  输入参数：room：房间标识。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 JoinDirect。
 ***************************************************************************/
bool OnlineLobby::JoinRoom(const DiscoveredRoom& room) {
  if (!room.joinable) {
    lastError_ = "该房间当前不可加入";
    return false;
  }
  if (room.hostAddress.empty() || room.tcpPort == 0) {
    lastError_ = "房间地址无效";
    return false;
  }
  pendingJoinRunId_ = room.runId;
  pendingJoinRoomName_ = room.roomName;
  pendingJoinHostName_ = room.hostName;
  const bool joined = JoinDirect(room.hostAddress, room.tcpPort, room.room);
  pendingJoinRunId_ = {};
  pendingJoinRoomName_.clear();
  pendingJoinHostName_.clear();
  return joined;
}

/***************************************************************************
  函数名称：OnlineLobby::JoinDirect
  功    能：加入直接。
  输入参数：address：对端地址；port：通信端口；room：房间标识。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 HostRoomId、HostTcpPort、ReadMatchingGuestSave。
 ***************************************************************************/
bool OnlineLobby::JoinDirect(const std::string& address, std::uint16_t port,
                             protocol::RoomId room) {
  if (address.empty() || port == 0) {
    lastError_ = "请填写正确的房主地址和端口";
    return false;
  }
  if (host_ && room != 0 && room == HostRoomId() && port == HostTcpPort()) {
    lastError_ = "不能加入自己创建的房间";
    return false;
  }
  OnlineGuestSave saved;
  const bool hasRunHint = static_cast<std::uint64_t>(pendingJoinRunId_) != 0;
  const bool foundSaved = ReadMatchingGuestSave(room, pendingJoinRunId_, saved);
  // 直连的新房间可能复用旧房间号。缺少发现阶段的局号时，须同时匹配存档中的房主端点。显式重连和发现加入沿用明确的局号。
  const bool sameSavedEndpoint = foundSaved &&
                                 saved.lastHostAddress == address &&
                                 saved.lastTcpPort == port;
  const bool useSaved = foundSaved && (hasRunHint || sameSavedEndpoint);
  const std::string roomNameHint =
      pendingJoinRoomName_.empty() ? (useSaved ? saved.roomName : std::string{})
                                   : pendingJoinRoomName_;
  const std::string hostNameHint =
      pendingJoinHostName_.empty() ? (useSaved ? saved.hostName : std::string{})
                                   : pendingJoinHostName_;
  ResetGuestSession(true, false);
  lastGuestAddress_ = address;
  lastGuestPort_ = port;
  lastGuestRoom_ = room;
  guestSaveRoomName_ = roomNameHint;
  guestSaveHostName_ = hostNameHint;
  std::string credential;
  if (useSaved) {
    credential = saved.credential;
    guestDisplayName_ = saved.displayName;
    guestRunId_ = saved.runId;
    guestCredential_ = saved.credential;
  } else {
    guestCredential_.clear();
    guestRunId_ = {};
  }
  if (guestDisplayName_.empty()) {
    guestDisplayName_ = "Guest";
  }
  std::string connectError;
  auto client = std::make_unique<GuestBattleClient>(
      address, port, room, guestDisplayName_, 2000, &connectError);
  if (client->Valid() && !credential.empty()) {
    client->SetCredential(credential);
  }
  if (!client->Valid() || !client->StartJoin()) {
    lastError_ = "无法连接房主：" +
                 (connectError.empty() ? client->LastError() : connectError);
    return false;
  }
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "joining %s:%u room=%llu",
                      address.c_str(), port,
                      static_cast<unsigned long long>(room));
#endif
  guest_ = std::move(client);
  joinDeadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  guestJoinedSeen_ = false;
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::ReadyGuest
  功    能：准备状态访客。
  输入参数：ready：是否准备就绪。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 guest_->SendReady。
 ***************************************************************************/
bool OnlineLobby::ReadyGuest(bool ready) {
  if (!guest_) {
    lastError_ = "尚未加入房间";
    return false;
  }
  if (!guest_->SendReady(ready)) {
    lastError_ = "准备状态发送失败";
    return false;
  }
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::ResetGuestSession
  功    能：清理访客会话和连接状态。
  输入参数：notifyHost：是否通知房主；forgetSave：是否清除保存的重连数据。
  返 回 值：无。
  说    明：按参数决定是否通知房主及删除已有重连信息。
 ***************************************************************************/
void OnlineLobby::ResetGuestSession(bool notifyHost, bool forgetSave) {
  if (guest_) {
    if (notifyHost && guest_->Connected() && guestJoinedSeen_) {
      guest_->LeaveRoom(protocol::LeaveRoomReason::Left);
      guest_->Poll();
    }
    guest_.reset();
  }
  if (discoveryClient_) {
    discoveryClient_->Stop();
    discoveryClient_.reset();
  }
  if (forgetSave) {
    DeleteGuestSave(GuestSavePath(saveDirectory_));
    guestCredential_.clear();
    guestRunId_ = {};
    guestSaveRoomName_.clear();
    guestSaveHostName_.clear();
  }
  guestJoinedSeen_ = false;
  guestView_ = OnlineAdventureView{};
  guestViewValid_ = false;
  presentedGuestCardNotices_ = 0;
  nextAdventureRequest_ = 1;
  lastGuestAddress_.clear();
  lastGuestPort_ = 0;
  lastGuestRoom_ = 0;
  guestReadyOnJoin_ = false;
  guestDisconnected_ = false;
  guestRoomPaused_ = false;
}

/***************************************************************************
  函数名称：OnlineLobby::LeaveGuest
  功    能：离开访客。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 ResetGuestSession。
 ***************************************************************************/
void OnlineLobby::LeaveGuest() {
  // 本地关闭按传输断开处理，便于房主预留席位并准备恢复战斗。主动保存退出时由 SaveGuestAndQuit 发送 SavedAndQuit 请求。
  ResetGuestSession(false, false);
  lastError_.clear();
}

/***************************************************************************
  函数名称：OnlineLobby::ReadMatchingGuestSave
  功    能：读取匹配访客存档。
  输入参数：room：房间标识；runIdHint：期望加入的冒险编号；out：接收联机访客存档的输出位置，通过引用传入。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ReadGuestSave、GuestSavePath。
 ***************************************************************************/
bool OnlineLobby::ReadMatchingGuestSave(protocol::RoomId room,
                                        protocol::RunId runIdHint,
                                        OnlineGuestSave& out) const {
  if (room == 0) {
    return false;
  }
  OnlineGuestSave save;
  if (!ReadGuestSave(save, GuestSavePath(saveDirectory_))) {
    return false;
  }
  if (save.room != room) {
    return false;
  }
  if (static_cast<std::uint64_t>(runIdHint) != 0 && save.runId != runIdHint) {
    return false;
  }
  out = std::move(save);
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::PersistGuestSave
  功    能：将访客席位及原房间地址保存到私有目录。
  输入参数：无。
  返 回 值：存档成功返回true。
  说    明：错误信息不包含重连凭证。
 ***************************************************************************/
bool OnlineLobby::PersistGuestSave() {
  if (guestCredential_.empty() || lastGuestRoom_ == 0 ||
      static_cast<std::uint64_t>(guestRunId_) == 0 ||
      lastGuestAddress_.empty() || lastGuestPort_ == 0) {
    lastError_ = "访客身份或房间地址不完整";
    return false;
  }
  OnlineGuestSave save;
  save.room = lastGuestRoom_;
  save.runId = guestRunId_;
  save.roomName = guestSaveRoomName_;
  save.hostName = guestSaveHostName_;
  save.displayName = guestDisplayName_;
  save.player =
      guest_ ? guest_->Self() : protocol::PlayerId{protocol::kGuestPlayer};
  if (static_cast<std::uint64_t>(save.player) == 0) {
    save.player = protocol::kGuestPlayer;
  }
  save.credential = guestCredential_;
  save.lastHostAddress = lastGuestAddress_;
  save.lastTcpPort = lastGuestPort_;
  std::string error;
  if (!WriteGuestSave(save, GuestSavePath(saveDirectory_), &error)) {
    lastError_ = "写入访客存档失败：" + error;
#if defined(__ANDROID__)
    __android_log_print(ANDROID_LOG_WARN, "CTS_NET", "guest save failed");
#endif
    return false;
  }
#if defined(__ANDROID__)
  __android_log_print(ANDROID_LOG_INFO, "CTS_NET", "guest save written");
#endif
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::SaveGuestAndQuit
  功    能：保存访客重连信息并离开房间。
  输入参数：无。
  返 回 值：保存并发出离开请求后返回 true，前置步骤失败时为 false。
  说    明：先落盘，再等待离开确认或连接关闭，最后释放访客客户端。
 ***************************************************************************/
bool OnlineLobby::SaveGuestAndQuit() {
  if (!GuestJoined()) {
    lastError_ = "尚未加入房间，无法保存退出";
    return false;
  }
  if (guestCredential_.empty()) {
    lastError_ = "缺少重连凭证，无法保存退出";
    return false;
  }
  // 先确认凭证已落盘，再通知房主释放连接，写入失败时允许重试。
  if (!PersistGuestSave()) {
    return false;
  }
  if (!guest_->LeaveRoom(protocol::LeaveRoomReason::SavedAndQuit)) {
    lastError_ = "发送保存退出请求失败";
    return false;
  }
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
  while (std::chrono::steady_clock::now() < deadline) {
    // 终局冒险视图可能排在离开确认之前，先处理终局再保存或清除访客恢复状态。
    PollGuest();
    if (!guest_ || guest_->LeaveAcked() || !guest_->Connected()) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  ResetGuestSession(false, false);
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::ResumeGuestFromSave
  功    能：恢复访客来源存档。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ReadGuestSave、GuestSavePath、JoinDirect。
 ***************************************************************************/
bool OnlineLobby::ResumeGuestFromSave() {
  OnlineGuestSave save;
  std::string error;
  if (!ReadGuestSave(save, GuestSavePath(saveDirectory_), &error)) {
    lastError_ = "没有可恢复的访客存档：" + error;
    return false;
  }
  if (save.lastHostAddress.empty() || save.lastTcpPort == 0) {
    lastError_ = "访客存档缺少房主地址，无法重连";
    return false;
  }
  pendingJoinRunId_ = save.runId;
  pendingJoinRoomName_ = save.roomName;
  pendingJoinHostName_ = save.hostName;
  const bool joined =
      JoinDirect(save.lastHostAddress, save.lastTcpPort, save.room);
  pendingJoinRunId_ = {};
  pendingJoinRoomName_.clear();
  pendingJoinHostName_.clear();
  return joined;
}

/***************************************************************************
  函数名称：OnlineLobby::ForgetGuestSave
  功    能：清除访客存档。
  输入参数：无。
  返 回 值：true。
  说    明：处理过程中调用 DeleteGuestSave、GuestSavePath。
 ***************************************************************************/
bool OnlineLobby::ForgetGuestSave() {
  DeleteGuestSave(GuestSavePath(saveDirectory_));
  guestCredential_.clear();
  guestRunId_ = {};
  guestSaveRoomName_.clear();
  guestSaveHostName_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::GuestRoomPaused
  功    能：读取访客房间已暂停。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 guestRoomPaused_。
 ***************************************************************************/
bool OnlineLobby::GuestRoomPaused() const { return guestRoomPaused_; }

/***************************************************************************
  函数名称：OnlineLobby::StopDiscovery
  功    能：停止发现。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 discoveryClient_->Stop。
 ***************************************************************************/
void OnlineLobby::StopDiscovery() {
  if (discoveryClient_) {
    discoveryClient_->Stop();
    discoveryClient_.reset();
  }
}

/***************************************************************************
  函数名称：OnlineLobby::Discovering
  功    能：正在发现。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 discoveryClient_ != nullptr && discoveryClient_->Running() 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool OnlineLobby::Discovering() const {
  return discoveryClient_ != nullptr && discoveryClient_->Running();
}

/***************************************************************************
  函数名称：OnlineLobby::GuestJoined
  功    能：访客已加入。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 guest_ && guest_->Connected() && guest_->JoinAccepted() 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool OnlineLobby::GuestJoined() const {
  return guest_ && guest_->Connected() && guest_->JoinAccepted();
}

/***************************************************************************
  函数名称：OnlineLobby::GuestConnected
  功    能：访客已连接。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 guest_ && guest_->Connected() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool OnlineLobby::GuestConnected() const {
  return guest_ && guest_->Connected();
}

/***************************************************************************
  函数名称：OnlineLobby::GuestRejectReason
  功    能：取得访客拒绝原因。
  输入参数：无。
  返 回 值：加入拒绝原因。
  说    明：处理过程中调用 guest_->Session。
 ***************************************************************************/
protocol::JoinRejectReason OnlineLobby::GuestRejectReason() const {
  if (!guest_ || guest_->Session() == nullptr) {
    return protocol::JoinRejectReason::None;
  }
  return guest_->Session()->JoinReason();
}

/***************************************************************************
  函数名称：OnlineLobby::GuestRoomState
  功    能：取得访客房间状态。
  输入参数：无。
  返 回 值：房间状态，未取得结果时为空。
  说    明：处理过程中调用 guest_->Session。
 ***************************************************************************/
std::optional<protocol::RoomState> OnlineLobby::GuestRoomState() const {
  if (!guest_ || guest_->Session() == nullptr) {
    return std::nullopt;
  }
  return guest_->Session()->CurrentRoom();
}

/***************************************************************************
  函数名称：OnlineLobby::GuestClient
  功    能：获取访客战斗客户端。
  输入参数：无。
  返 回 值：借用指针，未创建或已释放时为 nullptr。
  说    明：客户端由大厅持有，重置访客会话后不可继续使用。
 ***************************************************************************/
GuestBattleClient* OnlineLobby::GuestClient() const { return guest_.get(); }

/***************************************************************************
  函数名称：OnlineLobby::GuestBattleStarted
  功    能：访客战斗开始。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 GuestJoined、guest_->ActiveBattle、guest_->latestSnapshot。
 ***************************************************************************/
bool OnlineLobby::GuestBattleStarted() const {
  if (!GuestJoined() || !guest_->ActiveBattle().has_value()) {
    return false;
  }
  const auto snapshot = guest_->latestSnapshot();
  return snapshot.has_value() &&
         static_cast<std::uint64_t>(snapshot->stamp.battle) ==
             static_cast<std::uint64_t>(*guest_->ActiveBattle()) &&
         !snapshot->outcome.has_value();
}

/***************************************************************************
  函数名称：OnlineLobby::GuestAdventureStarted
  功    能：读取访客视图有效。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 guestViewValid_。
 ***************************************************************************/
bool OnlineLobby::GuestAdventureStarted() const { return guestViewValid_; }

/***************************************************************************
  函数名称：OnlineLobby::GuestDisconnected
  功    能：读取访客已断开。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 guestDisconnected_。
 ***************************************************************************/
bool OnlineLobby::GuestDisconnected() const { return guestDisconnected_; }

/***************************************************************************
  函数名称：OnlineLobby::ReconnectGuest
  功    能：重连访客。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 ReadMatchingGuestSave、client->Valid、client->SetCredential。
 ***************************************************************************/
bool OnlineLobby::ReconnectGuest() {
  if (lastGuestAddress_.empty() || lastGuestPort_ == 0 || lastGuestRoom_ == 0) {
    lastError_ = "没有可重新连接的房间";
    return false;
  }
  if (guest_) {
    guest_.reset();
  }
  if (guestCredential_.empty()) {
    OnlineGuestSave saved;
    if (ReadMatchingGuestSave(lastGuestRoom_, protocol::RunId{}, saved)) {
      guestCredential_ = saved.credential;
      guestRunId_ = saved.runId;
      if (!saved.displayName.empty()) {
        guestDisplayName_ = saved.displayName;
      }
    }
  }
  guestJoinedSeen_ = false;
  guestDisconnected_ = false;
  guestRoomPaused_ = false;
  guestReadyOnJoin_ = true;
  std::string connectError;
  auto client = std::make_unique<GuestBattleClient>(
      lastGuestAddress_, lastGuestPort_, lastGuestRoom_, guestDisplayName_,
      2000, &connectError);
  if (client->Valid() && !guestCredential_.empty()) {
    client->SetCredential(guestCredential_);
  }
  if (!client->Valid() || !client->StartJoin()) {
    guestDisconnected_ = true;
    guestReadyOnJoin_ = false;
    lastError_ = "重新连接失败：" +
                 (connectError.empty() ? client->LastError() : connectError);
    return false;
  }
  guest_ = std::move(client);
  joinDeadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(5);
  lastError_.clear();
  return true;
}

/***************************************************************************
  函数名称：OnlineLobby::SetTerminalHistorySink
  功    能：设置终局历史接收端。
  输入参数：sink：接收结果的对象。
  返 回 值：无。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
void OnlineLobby::SetTerminalHistorySink(
    std::function<void(const cts::content::RunStatistics&)> sink) {
  terminalHistorySink_ = std::move(sink);
}

/***************************************************************************
  函数名称：OnlineLobby::Poll
  功    能：推进当前角色的房间连接和冒险同步。
  输入参数：无。
  返 回 值：无。
  说    明：由场景更新循环调用，分别处理房主和访客状态。
 ***************************************************************************/
void OnlineLobby::Poll() {
  PollHost();
  PollGuest();
}

/***************************************************************************
  函数名称：OnlineLobby::CloseAll
  功    能：关闭全部。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 StopHost、ResetGuestSession。
 ***************************************************************************/
void OnlineLobby::CloseAll() {
  StopHost();
  ResetGuestSession(false, false);
}

/***************************************************************************
  函数名称：OnlineLobby::LastError
  功    能：读取上一次错误。
  输入参数：无。
  返 回 值：上一次错误对应的文本的引用。
  说    明：直接访问成员 lastError_。
 ***************************************************************************/
const std::string& OnlineLobby::LastError() const { return lastError_; }

/***************************************************************************
  函数名称：OnlineLobby::ParseJoinRejected
  功    能：解析加入被拒绝。
  输入参数：reason：触发处理的原因；message：错误提示或待处理的消息。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：遇到不满足条件的输入时提前返回 false。
 ***************************************************************************/
bool OnlineLobby::ParseJoinRejected(protocol::JoinRejectReason reason,
                                    std::string& message) {
  switch (reason) {
    case protocol::JoinRejectReason::RoomNotFound:
      message = "房间不存在，可能已关闭";
      return true;
    case protocol::JoinRejectReason::RoomFull:
      message = "房间已满";
      return true;
    case protocol::JoinRejectReason::RoomInProgress:
      message = "房间正在游戏中";
      return true;
    case protocol::JoinRejectReason::InvalidName:
      message = "昵称无效";
      return true;
    case protocol::JoinRejectReason::InvalidCredential:
      message = "重连凭证无效，无法恢复原席位";
      return true;
    case protocol::JoinRejectReason::SeatOccupied:
      message = "该房间的访客席位已被占用";
      return true;
    case protocol::JoinRejectReason::RoomExpired:
      message = "原房间已不存在或已结束";
      return true;
    case protocol::JoinRejectReason::RoomCompleted:
      message = "该房间冒险已结束";
      return true;
    case protocol::JoinRejectReason::None:
      return false;
  }
  return false;
}

}  // namespace cts::network
