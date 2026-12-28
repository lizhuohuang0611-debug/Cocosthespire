/***************************************************************************
  文件名称：HostSession.cpp
  功    能：实现管理访客席位、房间状态、命令转发和战斗恢复。
  调用关系：由大厅按帧轮询，使用 RoomStateMachine 管理准备状态，向 IBattleCore 转交命令。
  说    明：按发起席位分派回执，广播状态帧，重开战斗使用新的场次标识。
 ***************************************************************************/
#include "Network/HostSession.h"

#include <algorithm>
#include <tuple>
#include <type_traits>
#include <utility>

#include "Network/ReconnectCredential.h"
#include "Protocol/Codec.h"

namespace cts::network {
namespace {
/***************************************************************************
  函数名称：LimitChoiceToSeat
  功    能：上限选择转为席位。
  输入参数：choice：本次选择；seat：当前席位。
  返 回 值：无。
  说    明：用于联机中的管理访客席位、房间状态、命令转发和战斗恢复。
 ***************************************************************************/
void LimitChoiceToSeat(protocol::ChoiceView& choice, protocol::PlayerId seat) {
  if (choice.owner == seat) return;
  choice.cardOptions.clear();
  auto& options = choice.options;
  options.erase(
      std::remove_if(options.begin(), options.end(),
                     [](const auto& option) {
                       return std::holds_alternative<protocol::CardInstanceId>(
                           option);
                     }),
      options.end());
}

/***************************************************************************
  函数名称：SnapshotForSeat
  功    能：取得快照对应席位。
  输入参数：snapshot：已发布的战斗状态快照；seat：当前席位；core：执行战斗规则的核心对象；
            current：是否当前记录。
  返 回 值：当前发布状态的快照副本。
  说    明：处理过程中调用 LimitChoiceToSeat、snapshot.privatePiles.emplace、project。
 ***************************************************************************/
protocol::BattleSnapshot SnapshotForSeat(protocol::BattleSnapshot snapshot,
                                         protocol::PlayerId seat,
                                         const IBattleCore& core,
                                         bool current) {
  if (snapshot.pendingChoice) LimitChoiceToSeat(*snapshot.pendingChoice, seat);
  snapshot.privatePiles.reset();
  if (!current || std::none_of(snapshot.players.begin(), snapshot.players.end(),
                               [seat](const auto& player) {
                                 return player.player == seat;
                               }))
    return snapshot;
  auto& view = snapshot.privatePiles.emplace();
  view.owner = seat;
  const auto project = [&](protocol::CardZone zone, auto& faces) {
    const auto cards = core.PileCards(seat, zone);
    faces.reserve(cards.size());
    for (const auto& card : cards)
      faces.push_back({card.definition, card.upgraded, card.energyCost,
                       card.infection, card.inky, card.addedKeywords,
                       card.replay});
    // 并列项外观相同，禁止用实例编号打破平局。
    const auto key = [](const auto& face) {
      return std::tie(face.definition, face.upgraded, face.energyCost,
                      face.infection, face.inky, face.addedKeywords,
                      face.replay);
    };
    std::sort(faces.begin(), faces.end(),
              [&](const auto& l, const auto& r) { return key(l) < key(r); });
  };
  project(protocol::CardZone::Draw, view.draw);
  project(protocol::CardZone::Discard, view.discard);
  project(protocol::CardZone::Exhaust, view.exhaust);
  return snapshot;
}

/***************************************************************************
  函数名称：FrameForSeat
  功    能：取得状态帧对应席位。
  输入参数：frame：当前状态帧；seat：当前席位；core：执行战斗规则的核心对象；current：是否当前记录。
  返 回 值：战斗帧。
  说    明：处理过程中调用 SnapshotForSeat、LimitChoiceToSeat。
 ***************************************************************************/
protocol::BattleFrame FrameForSeat(const protocol::BattleFrame& frame,
                                   protocol::PlayerId seat,
                                   const IBattleCore& core, bool current) {
  protocol::BattleFrame projected{
      SnapshotForSeat(frame.snapshot, seat, core, current), frame.events};
  for (auto& event : projected.events) {
    if (auto* choice = std::get_if<protocol::ChoiceRequestedEvent>(&event.data))
      LimitChoiceToSeat(choice->choice, seat);
    if (auto* changes =
            std::get_if<protocol::PrivateCardChangeEvent>(&event.data)) {
      auto& outcomes = changes->outcomes;
      outcomes.erase(std::remove_if(outcomes.begin(), outcomes.end(),
                                    [&](const auto& change) {
                                      return change.player != seat;
                                    }),
                     outcomes.end());
    }
  }
  return projected;
}
}  // namespace

/***************************************************************************
  函数名称：HostSession::HostSession
  功    能：创建持有监听端和权威核心的房主会话。
  输入参数：listener：监听套接字；room：房间标识；hostName：房主显示名称；core：执行战斗规则的核心对象，
            按值移交所有权；runId：本局冒险编号。
  返 回 值：无。
  说    明：移动监听套接字和核心所有权，使用房间编号和名称建立房间状态。
 ***************************************************************************/
HostSession::HostSession(TcpSocket listener, protocol::RoomId room,
                         std::string hostName,
                         std::unique_ptr<IBattleCore> core,
                         protocol::RunId runId)
    : listener_(std::move(listener)),
      core_(std::move(core)),
      room_(room, hostName),
      roomId_(room),
      runId_(runId) {}

/***************************************************************************
  函数名称：HostSession::~HostSession
  功    能：释放房主会话占用的连接。
  输入参数：无。
  返 回 值：无。
  说    明：析构时调用 Close。
 ***************************************************************************/
HostSession::~HostSession() { Close(); }

/***************************************************************************
  函数名称：HostSession::Room
  功    能：查询房主房间编号。
  输入参数：无。
  返 回 值：当前房间编号。
  说    明：返回创建会话时登记的 roomId_。
 ***************************************************************************/
protocol::RoomId HostSession::Room() const { return roomId_; }

/***************************************************************************
  函数名称：HostSession::RunId
  功    能：查询房主冒险编号。
  输入参数：无。
  返 回 值：本局冒险编号。
  说    明：用于关联房间发现结果与原有冒险。
 ***************************************************************************/
protocol::RunId HostSession::RunId() const { return runId_; }

/***************************************************************************
  函数名称：HostSession::Port
  功    能：查询房主监听端口。
  输入参数：无。
  返 回 值：本地 TCP 端口号。
  说    明：由监听套接字提供实际绑定的端口。
 ***************************************************************************/
std::uint16_t HostSession::Port() const { return listener_.LocalPort(); }

/***************************************************************************
  函数名称：HostSession::Resumable
  功    能：可恢复。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 !completed_ && room_.HasGuest() && !room_.GuestConnected() 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool HostSession::Resumable() const {
  return !completed_ && room_.HasGuest() && !room_.GuestConnected();
}

/***************************************************************************
  函数名称：HostSession::GuestCredential
  功    能：取得访客凭证。
  输入参数：无。
  返 回 值：访客凭证对应的文本的引用。
  说    明：以 room_.GuestCredential() 为依据。
 ***************************************************************************/
const std::string& HostSession::GuestCredential() const {
  return room_.GuestCredential();
}

/***************************************************************************
  函数名称：HostSession::RestoreGuestSeat
  功    能：恢复访客席位。
  输入参数：displayName：玩家显示名称；credential：用于核对原席位的重连凭证。
  返 回 值：无。
  说    明：处理过程中调用 room_.RestoreGuest。
 ***************************************************************************/
void HostSession::RestoreGuestSeat(const std::string& displayName,
                                   const std::string& credential) {
  room_.RestoreGuest(displayName, credential);
}

/***************************************************************************
  函数名称：HostSession::ArmPendingRestoredBattle
  功    能：准备待处理已恢复战斗。
  输入参数：checkpoint：用于恢复进度的检查点；restoreFactory：根据检查点重建战斗的回调；
            fresh：是否为新建会话。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 room_.Phase、room_.HasGuest、restoreFactory_。
 ***************************************************************************/
bool HostSession::ArmPendingRestoredBattle(
    const protocol::RoomCheckpoint& checkpoint,
    RestoreBattleFactory restoreFactory, protocol::BattleId fresh) {
  if (!restoreFactory || room_.Phase() != protocol::RoomPhase::Lobby ||
      !room_.HasGuest()) {
    return false;
  }
  checkpoint_ = checkpoint;
  hasCheckpoint_ = true;
  restoreFactory_ = std::move(restoreFactory);
  pendingRestoredSetup_ = restoreFactory_(checkpoint_, fresh);
  return true;
}

/***************************************************************************
  函数名称：HostSession::PauseAndCloseGuests
  功    能：暂停与关闭访客。
  输入参数：reason：触发处理的原因。
  返 回 值：无。
  说    明：处理过程中调用 guest_->Send、guest_->Close。
 ***************************************************************************/
void HostSession::PauseAndCloseGuests(protocol::RoomPauseReason reason) {
  if (guest_.has_value() && guestJoined_) {
    protocol::RoomPausedNotice notice;
    notice.reason = reason;
    notice.room = roomId_;
    notice.runId = runId_;
    guest_->Send(protocol::Message{notice});
  }
  if (guest_.has_value()) {
    guest_->Close();
    guest_.reset();
  }
  guestJoined_ = false;
  guestSavedQuit_ = false;
  guestLeft_ = false;
}

/***************************************************************************
  函数名称：HostSession::TakeGuestSavedQuit
  功    能：取出访客已保存退出。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 value 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool HostSession::TakeGuestSavedQuit() {
  const bool value = guestSavedQuit_;
  guestSavedQuit_ = false;
  return value;
}

/***************************************************************************
  函数名称：HostSession::TakeGuestLeft
  功    能：取出访客离开。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 value 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool HostSession::TakeGuestLeft() {
  const bool value = guestLeft_;
  guestLeft_ = false;
  return value;
}

/***************************************************************************
  函数名称：HostSession::MarkCompleted
  功    能：标记完成。
  输入参数：无。
  返 回 值：无。
  说    明：由 HostSession 提供，使用当前实例的状态。
 ***************************************************************************/
void HostSession::MarkCompleted() { completed_ = true; }

/***************************************************************************
  函数名称：HostSession::Completed
  功    能：计算标志中的读取完成。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 completed_。
 ***************************************************************************/
bool HostSession::Completed() const { return completed_; }

/***************************************************************************
  函数名称：HostSession::SetAdventureHandler
  功    能：设置冒险处理函数。
  输入参数：handler：处理消息的回调。
  返 回 值：无。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
void HostSession::SetAdventureHandler(
    std::function<void(protocol::PlayerId, const std::vector<std::uint8_t>&)>
        handler) {
  adventureHandler_ = std::move(handler);
}

/***************************************************************************
  函数名称：HostSession::SendAdventureState
  功    能：发送冒险状态。
  输入参数：revision：冒险状态的修订号；payload：待传输的消息内容。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 guest_->Send。
 ***************************************************************************/
bool HostSession::SendAdventureState(std::uint64_t revision,
                                     const std::vector<std::uint8_t>& payload) {
  if (!guestJoined_ || !guest_.has_value()) {
    return false;
  }
  protocol::AdventureStateMessage message;
  message.revision = revision;
  message.payload = payload;
  return guest_->Send(protocol::Message{message});
}

/***************************************************************************
  函数名称：HostSession::SetLocalReady
  功    能：设置本地准备状态。
  输入参数：ready：是否准备就绪。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 room_.SetReady、BroadcastRoomState、TryLaunchPendingRestoredBattle。
 ***************************************************************************/
bool HostSession::SetLocalReady(bool ready) {
  if (room_.SetReady(protocol::kHostPlayer, ready) != RoomError::None) {
    return false;
  }
  BroadcastRoomState();
  TryLaunchPendingRestoredBattle();
  return true;
}

/***************************************************************************
  函数名称：HostSession::SubmitLocal
  功    能：提交房主本地的战斗操作。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次命令的编号。
  说    明：用本地席位和序号构造命令，交给权威核心。
 ***************************************************************************/
protocol::CommandId HostSession::SubmitLocal(
    const protocol::BattleViewStamp& observed,
    const protocol::BattleCommand& command) {
  if (!battleRunning_ || !activeBattle_.has_value()) {
    return protocol::CommandId{0};
  }
  protocol::CommandEnvelope envelope;
  envelope.observed = observed;
  envelope.claimedPlayer = protocol::kHostPlayer;
  envelope.id = nextLocalCommandId_;
  envelope.clientSequence = nextLocalSequence_;
  envelope.command = command;
  nextLocalCommandId_ =
      protocol::CommandId{static_cast<std::uint64_t>(nextLocalCommandId_) + 1};
  ++nextLocalSequence_;
  localEnvelopes_[static_cast<std::uint64_t>(envelope.id)] = envelope;
  const protocol::BattleUpdate update =
      core_->Submit(protocol::kHostPlayer, envelope);
  for (const protocol::CommandResult& result : update.results) {
    if (result.key.player != protocol::kHostPlayer ||
        result.key.id != envelope.id ||
        result.key.battle != envelope.observed.battle) {
      continue;
    }
    if (result.nextExpectedSequence != 0) {
      nextLocalSequence_ = result.nextExpectedSequence;
    } else {
      // 身份或战斗校验失败时核心未消费序号，本地序号回退以便下一条命令复用。
      nextLocalSequence_ = envelope.clientSequence;
    }
  }
  Dispatch(update);
  return envelope.id;
}

/***************************************************************************
  函数名称：HostSession::ResendLocal
  功    能：重发本地。
  输入参数：id：待定位的命令编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 core_->Submit、Dispatch。
 ***************************************************************************/
bool HostSession::ResendLocal(protocol::CommandId id) {
  const auto found = localEnvelopes_.find(static_cast<std::uint64_t>(id));
  if (found == localEnvelopes_.end() || !core_) {
    return false;
  }
  const protocol::BattleUpdate update =
      core_->Submit(protocol::kHostPlayer, found->second);
  Dispatch(update);
  return true;
}

/***************************************************************************
  函数名称：HostSession::StartBattleLocal
  功    能：在双方准备后启动房主战斗。
  输入参数：setup：本场战斗的入场配置；checkpoint：用于恢复进度的检查点；
            restoreFactory：根据检查点重建战斗的回调。
  返 回 值：开战成功时为 true，否则为 false。
  说    明：保存检查点和恢复工厂，重新初始化本地命令序号。
 ***************************************************************************/
bool HostSession::StartBattleLocal(const protocol::BattleSetup& setup,
                                   const protocol::RoomCheckpoint& checkpoint,
                                   RestoreBattleFactory restoreFactory) {
  if (room_.BeginStart() != RoomError::None) {
    return false;
  }
  checkpoint_ = checkpoint;
  hasCheckpoint_ = true;
  restoreFactory_ = std::move(restoreFactory);
  pendingRestoredSetup_.reset();
  nextLocalSequence_ = 1;
  localEnvelopes_.clear();
  return LaunchBattle(setup);
}

/***************************************************************************
  函数名称：HostSession::StartAdventureBattleLocal
  功    能：开始冒险战斗本地。
  输入参数：setup：本场战斗的入场配置；checkpoint：用于恢复进度的检查点；
            restoreFactory：根据检查点重建战斗的回调。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 room_.Phase、room_.HasGuest、room_.SetReady。
 ***************************************************************************/
bool HostSession::StartAdventureBattleLocal(
    const protocol::BattleSetup& setup,
    const protocol::RoomCheckpoint& checkpoint,
    RestoreBattleFactory restoreFactory) {
  if (room_.Phase() != protocol::RoomPhase::Lobby || !room_.HasGuest()) {
    return false;
  }
  const RoomError hostReady = room_.SetReady(protocol::kHostPlayer, true);
  if (hostReady != RoomError::None && hostReady != RoomError::AlreadyReady) {
    return false;
  }
  const RoomError guestReady = room_.SetReady(protocol::kGuestPlayer, true);
  if (guestReady != RoomError::None && guestReady != RoomError::AlreadyReady) {
    return false;
  }
  return StartBattleLocal(setup, checkpoint, std::move(restoreFactory));
}

/***************************************************************************
  函数名称：HostSession::RestartBattleLocal
  功    能：重开战斗本地。
  输入参数：setup：本场战斗的入场配置；checkpoint：用于恢复进度的检查点；
            restoreFactory：根据检查点重建战斗的回调。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 room_.Phase、core_->Abort、Dispatch。
 ***************************************************************************/
bool HostSession::RestartBattleLocal(const protocol::BattleSetup& setup,
                                     const protocol::RoomCheckpoint& checkpoint,
                                     RestoreBattleFactory restoreFactory) {
  if (room_.Phase() != protocol::RoomPhase::InBattle || !battleRunning_ ||
      !activeBattle_.has_value() || !core_) {
    return false;
  }
  const protocol::BattleId oldBattle = *activeBattle_;
  protocol::BattleUpdate stopped =
      core_->Abort(oldBattle, protocol::BattleStopReason::RoomAborted);
  if (!stopped.stopped.has_value()) {
    stopped.stopped = protocol::BattleStopReason::RoomAborted;
  }
  Dispatch(stopped);
  if (room_.SetReady(protocol::kHostPlayer, true) != RoomError::None ||
      room_.SetReady(protocol::kGuestPlayer, true) != RoomError::None) {
    return false;
  }
  return StartBattleLocal(setup, checkpoint, std::move(restoreFactory));
}

/***************************************************************************
  函数名称：HostSession::InjectLocalUpdate
  功    能：注入本地更新。
  输入参数：update：本次处理产生的战斗更新。
  返 回 值：无。
  说    明：处理过程中调用 Dispatch。
 ***************************************************************************/
void HostSession::InjectLocalUpdate(const protocol::BattleUpdate& update) {
  Dispatch(update);
}

/***************************************************************************
  函数名称：HostSession::LaunchBattle
  功    能：启动战斗。
  输入参数：setup：本场战斗的入场配置。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 room_.MarkBattleStarted、core_->Start、room_.AbortBattle。
 ***************************************************************************/
bool HostSession::LaunchBattle(const protocol::BattleSetup& setup) {
  if (room_.MarkBattleStarted(setup.battle) != RoomError::None) {
    return false;
  }
  // 先由权威核心开场；开场被拒绝时不通知访客开战，房间退回大厅。
  protocol::BattleStartResult result = core_->Start(setup);
  if (result.error.has_value()) {
    lastError_ = "battle start rejected by core";
    room_.AbortBattle(true);
    BroadcastRoomState();
    return false;
  }
  const protocol::BattleSetup effective = core_->StartedSetup().value_or(setup);
  if (effective.battle != setup.battle) {
    lastError_ = "authoritative setup battle mismatch";
    core_->Abort(setup.battle, protocol::BattleStopReason::RoomAborted);
    room_.AbortBattle(true);
    BroadcastRoomState();
    return false;
  }
  activeBattle_ = effective.battle;
  currentSetup_ = effective;
  battleRunning_ = true;
  if (guestJoined_ && guest_.has_value()) {
    protocol::StartBattleMessage start;
    start.setup = effective;
    start.setup.seed = 0;
    for (auto& player : start.setup.players)
      if (player.player != protocol::kGuestPlayer) player.permanentDeck.clear();
    start.map = core_->StartedMap();
    // 核心可省略展示数据。数据格式异常时仍保留入场配置。
    if (start.map && !protocol::IsValidBattleMap(*start.map)) {
      start.map.reset();
    }
    SendToGuest(protocol::Message{std::move(start)});
  }
  BroadcastRoomState();
  Dispatch(result.update);
  return true;
}

/***************************************************************************
  函数名称：HostSession::TryLaunchPendingRestoredBattle
  功    能：尝试启动待处理已恢复战斗。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 room_.CanStart、room_.BeginStart、LaunchBattle。
 ***************************************************************************/
void HostSession::TryLaunchPendingRestoredBattle() {
  if (pendingRestoredSetup_.has_value() && room_.CanStart()) {
    if (room_.BeginStart() != RoomError::None) {
      return;
    }
    const protocol::BattleSetup setup = *pendingRestoredSetup_;
    pendingRestoredSetup_.reset();
    nextLocalSequence_ = 1;
    localEnvelopes_.clear();
    LaunchBattle(setup);
  }
}

/***************************************************************************
  函数名称：HostSession::Poll
  功    能：轮询监听端及已连接访客的消息。
  输入参数：无。
  返 回 值：无。
  说    明：接受连接并处理当前可读的请求，已有访客时拒绝额外加入。
 ***************************************************************************/
void HostSession::Poll() {
  TcpSocket incoming;
  while (listener_.Accept(incoming)) {
    FramedConnection connection(std::move(incoming));
    if (guest_.has_value()) {
      protocol::JoinRoomResponse response;
      response.accepted = false;
      response.reason = protocol::JoinRejectReason::RoomFull;
      connection.Send(protocol::Message{response});
      // 读出对端已发送的加入请求再关闭，避免带未读数据关闭触发 RST 导致拒绝回执丢失。
      std::vector<protocol::Message> discarded;
      connection.Poll(discarded);
      connection.Close();
    } else {
      guest_ = std::move(connection);
      guestJoined_ = false;
    }
    incoming = TcpSocket();
  }

  if (guest_.has_value()) {
    std::vector<protocol::Message> messages;
    const ConnectionPollStatus status = guest_->Poll(messages);
    for (const protocol::Message& message : messages) {
      if (!guest_.has_value()) {
        break;
      }
      HandleGuestMessage(message);
    }
    if (status != ConnectionPollStatus::Ok && guest_.has_value()) {
      lastError_ = guest_->LastError();
      HandleGuestDisconnected();
    }
  }
  TryLaunchPendingRestoredBattle();
}

/***************************************************************************
  函数名称：HostSession::HandleGuestMessage
  功    能：处理访客消息。
  输入参数：message：错误提示或待处理的消息。
  返 回 值：无。
  说    明：用 std::move 转移传入数据，避免复制。
 ***************************************************************************/
void HostSession::HandleGuestMessage(const protocol::Message& message) {
  std::visit(
      [this](const auto& value) {
        /***************************************************************************
          类型名称：T
          功    能：为T定义类型别名。
          说    明：对应 std::decay_t<decltype(value)>，用于联机中的T。
         ***************************************************************************/
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, protocol::JoinRoomRequest>) {
          protocol::JoinRoomResponse response;
          if (!value.hasRoom || value.room != roomId_) {
            response.accepted = false;
            response.reason = protocol::JoinRejectReason::RoomNotFound;
            response.state = room_.Snapshot();
            SendToGuest(protocol::Message{response});
            if (guest_.has_value()) {
              guest_->Close();
              guest_.reset();
            }
            return;
          }
          if (completed_) {
            response.accepted = false;
            response.reason = protocol::JoinRejectReason::RoomCompleted;
            response.state = room_.Snapshot();
            SendToGuest(protocol::Message{response});
            if (guest_.has_value()) {
              guest_->Close();
              guest_.reset();
            }
            return;
          }
          const bool hasCredential = !value.credential.empty();
          std::string issued;
          if (!hasCredential) {
            issued = GenerateReconnectCredential();
            if (!IsValidReconnectCredential(issued)) {
              response.accepted = false;
              response.reason = protocol::JoinRejectReason::InvalidCredential;
              response.state = room_.Snapshot();
              SendToGuest(protocol::Message{response});
              if (guest_.has_value()) {
                guest_->Close();
                guest_.reset();
              }
              return;
            }
          }
          const JoinOutcome outcome =
              room_.JoinGuest(value.displayName, value.credential, issued);
          response.accepted = outcome.accepted;
          response.reason = outcome.reason;
          response.state = room_.Snapshot();
          response.runId = runId_;
          if (outcome.accepted) {
            guestJoined_ = true;
            response.player = protocol::kGuestPlayer;
            response.resumed = outcome.resumed;
            response.issuedCredential = hasCredential ? std::string{} : issued;
            SendToGuest(protocol::Message{response});
            BroadcastRoomState();
            return;
          }
          SendToGuest(protocol::Message{response});
          if (outcome.reason != protocol::JoinRejectReason::InvalidName &&
              guest_.has_value()) {
            guest_->Close();
            guest_.reset();
            if (guestJoined_) {
              // 已加入的访客重复发送加入请求视为断开连接，走统一的断线处理。
              HandleGuestDisconnected();
            }
          }
        } else if constexpr (std::is_same_v<T, protocol::ReadyRequest>) {
          if (!guestJoined_) {
            protocol::ProtocolErrorMessage error;
            error.code = 401;
            error.detail = "join room first";
            SendToGuest(protocol::Message{error});
            return;
          }
          const RoomError roomError =
              room_.SetReady(protocol::kGuestPlayer, value.ready);
          if (roomError != RoomError::None) {
            protocol::ProtocolErrorMessage error;
            error.code = 409;
            error.detail = "ready state rejected";
            SendToGuest(protocol::Message{error});
            return;
          }
          BroadcastRoomState();
          TryLaunchPendingRestoredBattle();
        } else if constexpr (std::is_same_v<T, protocol::LeaveRoomRequest>) {
          if (!guestJoined_) {
            protocol::ProtocolErrorMessage error;
            error.code = 401;
            error.detail = "join room first";
            SendToGuest(protocol::Message{error});
            return;
          }
          protocol::LeaveRoomAck ack;
          ack.accepted = true;
          SendToGuest(protocol::Message{ack});
          const bool inBattle = battleRunning_ && activeBattle_.has_value() &&
                                room_.Phase() == protocol::RoomPhase::InBattle;
          if (value.reason == protocol::LeaveRoomReason::SavedAndQuit) {
            guestSavedQuit_ = true;
            if (inBattle) {
              AbortBattleForDeparture(true);
            } else {
              room_.ReserveGuest();
            }
          } else {
            guestLeft_ = true;
            if (inBattle) {
              AbortBattleForDeparture(false);
            } else {
              room_.LeaveGuest();
            }
          }
          guestJoined_ = false;
          if (guest_.has_value()) {
            guest_->Close();
            guest_.reset();
          }
        } else if constexpr (std::is_same_v<T,
                                            protocol::CommandEnvelopeMessage>) {
          if (!guestJoined_) {
            protocol::ProtocolErrorMessage error;
            error.code = 401;
            error.detail = "join room first";
            SendToGuest(protocol::Message{error});
            return;
          }
          const protocol::BattleUpdate update =
              core_->Submit(protocol::kGuestPlayer, value.envelope);
          Dispatch(update);
        } else if constexpr (std::is_same_v<T,
                                            protocol::SnapshotRequestMessage>) {
          if (!guestJoined_) {
            SendToGuest(protocol::Message{
                protocol::ProtocolErrorMessage{401, "join room first"}});
            return;
          }
          if (battleRunning_ && activeBattle_ == value.battle) {
            const auto snapshot = core_->Snapshot();
            if (snapshot.stamp.battle == value.battle) {
              protocol::SnapshotResponseMessage response;
              response.snapshot = SnapshotForSeat(
                  snapshot, protocol::kGuestPlayer, *core_, true);
              SendToGuest(protocol::Message{std::move(response)});
              return;
            }
          }
          SendToGuest(protocol::Message{protocol::ProtocolErrorMessage{
              404, "no matching active battle"}});
        } else if constexpr (std::is_same_v<T,
                                            protocol::AdventureActionMessage>) {
          if (!guestJoined_) {
            protocol::ProtocolErrorMessage error;
            error.code = 401;
            error.detail = "join room first";
            SendToGuest(protocol::Message{error});
            return;
          }
          if (adventureHandler_) {
            adventureHandler_(protocol::kGuestPlayer, value.payload);
          }
        } else if constexpr (std::is_same_v<T, protocol::PingMessage>) {
          protocol::PongMessage pong;
          pong.nonce = value.nonce;
          SendToGuest(protocol::Message{pong});
        } else {
          protocol::ProtocolErrorMessage error;
          error.code = 400;
          error.detail = "unexpected message from guest";
          SendToGuest(protocol::Message{error});
        }
      },
      message);
}

/***************************************************************************
  函数名称：HostSession::HandleGuestDisconnected
  功    能：处理已断开连接的访客席位。
  输入参数：无。
  返 回 值：无。
  说    明：活跃战斗中止旧场次，按房间检查点准备恢复。
 ***************************************************************************/
void HostSession::HandleGuestDisconnected() {
  guest_.reset();
  if (!guestJoined_) {
    return;
  }
  guestJoined_ = false;
  if (battleRunning_ && activeBattle_.has_value() &&
      room_.Phase() == protocol::RoomPhase::InBattle) {
    const protocol::BattleId oldBattle = *activeBattle_;
    const protocol::BattleUpdate stoppedUpdate =
        core_->Abort(oldBattle, protocol::BattleStopReason::RoomAborted);
    battleRunning_ = false;
    activeBattle_.reset();
    Dispatch(stoppedUpdate);
    room_.ReserveGuest();
    if (hasCheckpoint_ && restoreFactory_) {
      const protocol::BattleId fresh{static_cast<std::uint64_t>(oldBattle) + 1};
      pendingRestoredSetup_ = restoreFactory_(checkpoint_, fresh);
    }
  } else {
    room_.ReserveGuest();
  }
}

/***************************************************************************
  函数名称：HostSession::AbortBattleForDeparture
  功    能：中止战斗对应离开。
  输入参数：keepReservedSeat：是否保留原访客席位。
  返 回 值：无。
  说    明：处理过程中调用 core_->Abort、Dispatch、room_.ReserveGuest。
 ***************************************************************************/
void HostSession::AbortBattleForDeparture(bool keepReservedSeat) {
  const protocol::BattleId oldBattle = *activeBattle_;
  const protocol::BattleUpdate stoppedUpdate =
      core_->Abort(oldBattle, protocol::BattleStopReason::RoomAborted);
  battleRunning_ = false;
  activeBattle_.reset();
  Dispatch(stoppedUpdate);
  if (keepReservedSeat) {
    room_.ReserveGuest();
    if (hasCheckpoint_ && restoreFactory_) {
      const protocol::BattleId fresh{static_cast<std::uint64_t>(oldBattle) + 1};
      pendingRestoredSetup_ = restoreFactory_(checkpoint_, fresh);
    }
  } else {
    room_.LeaveGuest();
  }
}

/***************************************************************************
  函数名称：HostSession::SendToGuest
  功    能：发送转为访客。
  输入参数：message：错误提示或待处理的消息。
  返 回 值：无。
  说    明：处理过程中调用 guest_->Send。
 ***************************************************************************/
void HostSession::SendToGuest(const protocol::Message& message) {
  if (guest_.has_value()) {
    guest_->Send(message);
  }
}

/***************************************************************************
  函数名称：HostSession::BroadcastRoomState
  功    能：广播房间状态。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 room_.Snapshot、guest_->Send。
 ***************************************************************************/
void HostSession::BroadcastRoomState() {
  if (!guestJoined_ || !guest_.has_value()) {
    return;
  }
  protocol::RoomStateUpdate update;
  update.state = room_.Snapshot();
  guest_->Send(protocol::Message{update});
}

/***************************************************************************
  函数名称：HostSession::Dispatch
  功    能：将权威战斗更新分派给对应席位。
  输入参数：update：本次处理产生的战斗更新。
  返 回 值：无。
  说    明：回执按席位路由，状态更新用于同步双方视图。
 ***************************************************************************/
void HostSession::Dispatch(const protocol::BattleUpdate& update) {
  protocol::BattleUpdate local;
  for (const protocol::CommandResult& result : update.results) {
    const protocol::PlayerId seat = result.key.player;
    if (seat == protocol::kHostPlayer) {
      local.results.push_back(result);
    } else if (seat == protocol::kGuestPlayer) {
      if (guestJoined_ && guest_.has_value()) {
        protocol::CommandResultMessage message;
        message.routedTo = protocol::kGuestPlayer;
        message.result = result;
        guest_->Send(protocol::Message{message});
      }
    }
  }
  if (update.frame.has_value()) {
    const auto& stamp = update.frame->snapshot.stamp;
    const auto authority = core_->Snapshot().stamp;
    const bool current =
        authority.battle == stamp.battle && authority.version == stamp.version;
    local.frame =
        FrameForSeat(*update.frame, protocol::kHostPlayer, *core_, current);
    if (guestJoined_ && guest_.has_value()) {
      protocol::BattleFrameMessage message;
      message.frame =
          FrameForSeat(*update.frame, protocol::kGuestPlayer, *core_, current);
      guest_->Send(protocol::Message{message});
    }
  }
  if (update.stopped.has_value()) {
    local.stopped = update.stopped;
    if (guestJoined_ && guest_.has_value() && activeBattle_.has_value()) {
      protocol::BattleStoppedMessage message;
      message.battle = *activeBattle_;
      message.reason = *update.stopped;
      guest_->Send(protocol::Message{message});
    }
    battleRunning_ = false;
    activeBattle_.reset();
    currentSetup_.reset();
    if (room_.Phase() == protocol::RoomPhase::InBattle) {
      room_.AbortBattle(true);
      BroadcastRoomState();
    }
    pendingRestoredSetup_.reset();
  }
  if (update.resolution.has_value()) {
    local.resolution = update.resolution;
  }
  if (!local.results.empty() || local.frame.has_value() ||
      local.stopped.has_value() || local.resolution.has_value()) {
    localUpdates_.push_back(local);
  }

  if (update.frame.has_value() && update.frame->snapshot.outcome.has_value()) {
    battleRunning_ = false;
    activeBattle_.reset();
    if (room_.Phase() == protocol::RoomPhase::InBattle) {
      room_.FinishBattle();
      BroadcastRoomState();
    }
    pendingRestoredSetup_.reset();
  }
}

/***************************************************************************
  函数名称：HostSession::PollLocalUpdates
  功    能：取出房主待消费的战斗更新。
  输入参数：无。
  返 回 值：按顺序保存的更新列表。
  说    明：取出后清空本地队列。
 ***************************************************************************/
std::vector<protocol::BattleUpdate> HostSession::PollLocalUpdates() {
  std::vector<protocol::BattleUpdate> result;
  result.swap(localUpdates_);
  return result;
}

/***************************************************************************
  函数名称：HostSession::CurrentRoom
  功    能：取得当前房间。
  输入参数：无。
  返 回 值：房间状态。
  说    明：以 room_.Snapshot() 为依据。
 ***************************************************************************/
protocol::RoomState HostSession::CurrentRoom() const {
  return room_.Snapshot();
}

/***************************************************************************
  函数名称：HostSession::GuestConnected
  功    能：判断是否持有访客连接。
  输入参数：无。
  返 回 值：已持有连接时为 true，否则为 false。
  说    明：连接建立与加入房间是两个阶段。
 ***************************************************************************/
bool HostSession::GuestConnected() const { return guest_.has_value(); }

/***************************************************************************
  函数名称：HostSession::GuestJoined
  功    能：查询访客是否已加入房间。
  输入参数：无。
  返 回 值：已加入时为 true，否则为 false。
  说    明：由加入请求处理和断开流程维护。
 ***************************************************************************/
bool HostSession::GuestJoined() const { return guestJoined_; }

/***************************************************************************
  函数名称：HostSession::BattleRunning
  功    能：读取战斗正在运行。
  输入参数：无。
  返 回 值：条件成立时为 true，否则为 false。
  说    明：直接访问成员 battleRunning_。
 ***************************************************************************/
bool HostSession::BattleRunning() const { return battleRunning_; }

/***************************************************************************
  函数名称：HostSession::ActiveBattle
  功    能：查询当前活跃的战斗场次。
  输入参数：无。
  返 回 值：场次编号，无活跃场次时为空。
  说    明：区别于等待重开的场次。
 ***************************************************************************/
std::optional<protocol::BattleId> HostSession::ActiveBattle() const {
  return activeBattle_;
}

/***************************************************************************
  函数名称：HostSession::CurrentSetup
  功    能：读取当前入场配置。
  输入参数：无。
  返 回 值：入场配置，通过 optional 表示结果是否存在的引用。
  说    明：直接访问成员 currentSetup_。
 ***************************************************************************/
const std::optional<protocol::BattleSetup>& HostSession::CurrentSetup() const {
  return currentSetup_;
}

/***************************************************************************
  函数名称：HostSession::PendingRestoredBattle
  功    能：取得待处理已恢复战斗。
  输入参数：无。
  返 回 值：战斗场次，未取得结果时为空。
  说    明：遇到不满足条件的输入时提前返回 std::nullopt。
 ***************************************************************************/
std::optional<protocol::BattleId> HostSession::PendingRestoredBattle() const {
  if (!pendingRestoredSetup_.has_value()) {
    return std::nullopt;
  }
  return pendingRestoredSetup_->battle;
}

/***************************************************************************
  函数名称：HostSession::LastError
  功    能：读取上一次错误。
  输入参数：无。
  返 回 值：上一次错误对应的文本的引用。
  说    明：直接访问成员 lastError_。
 ***************************************************************************/
const std::string& HostSession::LastError() const { return lastError_; }

/***************************************************************************
  函数名称：HostSession::Close
  功    能：关闭访客连接和监听端口。
  输入参数：无。
  返 回 值：无。
  说    明：清理访客加入标记及当前战斗配置。
 ***************************************************************************/
void HostSession::Close() {
  if (guest_.has_value()) {
    guest_->Close();
    guest_.reset();
  }
  guestJoined_ = false;
  currentSetup_.reset();
  listener_.Close();
}

}  // namespace cts::network
