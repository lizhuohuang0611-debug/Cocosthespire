/***************************************************************************
  文件名称：OnlineBattleClient.cpp
  功    能：实现将房主与访客会话适配为统一的战斗客户端。
  调用关系：MissingColorlessTests、RoninCardRuntimeTests、OnlineBattleView 引用本文件的实现，
            主要使用 FramedConnection、ProtocolConversions、TcpSocket 中的声明。
  说    明：对应 OnlineBattleClient.h 的接口，
            文件内辅助逻辑服务于将房主与访客会话适配为统一的战斗客户端。
 ***************************************************************************/
#include "Network/OnlineBattleClient.h"

#include <utility>

#include "Network/FramedConnection.h"
#include "Network/ProtocolConversions.h"
#include "Network/TcpSocket.h"

namespace cts::network {

/***************************************************************************
  函数名称：OnlineBattleClient::EnemyDefinitionAt
  功    能：取得敌人定义位于。
  输入参数：battle：战斗场次；slot：目标槽位的索引。
  返 回 值：敌人定义编号，未取得结果时为空。
  说    明：处理过程中调用 CurrentSetup、ToProtocol、ToBattle。
 ***************************************************************************/
std::optional<cts::battle::EnemyDefinitionId>
OnlineBattleClient::EnemyDefinitionAt(cts::battle::BattleId battle,
                                      std::size_t slot) const {
  const auto* setup = CurrentSetup();
  if (setup == nullptr || setup->battle != ToProtocol(battle) ||
      slot >= setup->encounter.size()) {
    return std::nullopt;
  }
  return ToBattle(setup->encounter[slot]);
}

/***************************************************************************
  函数名称：OnlineBattleClient::PileCards
  功    能：取得牌堆卡牌。
  输入参数：zone：指定的牌区。
  返 回 值：卡牌控件列表。
  说    明：处理过程中调用 pile->size、ToBattle。
 ***************************************************************************/
std::vector<cts::battle::CardView> OnlineBattleClient::PileCards(
    cts::battle::CardZone zone) const {
  if (!privatePiles_) return {};
  const std::vector<protocol::PileCardFace>* pile = nullptr;
  switch (zone) {
    case cts::battle::CardZone::Draw:
      pile = &privatePiles_->draw;
      break;
    case cts::battle::CardZone::Discard:
      pile = &privatePiles_->discard;
      break;
    case cts::battle::CardZone::Exhaust:
      pile = &privatePiles_->exhaust;
      break;
    default:
      return {};
  }
  std::vector<cts::battle::CardView> result;
  result.reserve(pile->size());
  for (const auto& face : *pile) {
    const protocol::CardView card{{},
                                  face.definition,
                                  face.upgraded,
                                  face.energyCost,
                                  face.infection,
                                  face.inky,
                                  face.addedKeywords,
                                  face.replay};
    result.push_back(ToBattle(card));
  }
  return result;
}

/***************************************************************************
  函数名称：HostBattleClient::HostBattleClient
  功    能：初始化 HostBattleClient 对象，接收会话。
  输入参数：session：当前会话。
  返 回 值：无。
  说    明：由 HostBattleClient 提供，使用当前实例的状态。
 ***************************************************************************/
HostBattleClient::HostBattleClient(HostSession& session) : session_(session) {}

/***************************************************************************
  函数名称：HostBattleClient::submit
  功    能：按界面所见的战斗版本提交操作。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次提交的命令编号。
  说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
 ***************************************************************************/
cts::battle::CommandId HostBattleClient::submit(
    cts::battle::BattleViewStamp observed, cts::battle::BattleCommand command) {
  const protocol::CommandId id =
      session_.SubmitLocal(ToProtocol(observed), ToProtocol(command));
  return ToBattle(id);
}

/***************************************************************************
  函数名称：HostBattleClient::latestSnapshot
  功    能：读取最近一次发布的战斗快照。
  输入参数：无。
  返 回 值：最新快照副本，尚无快照时为空。
  说    明：读取不消费更新队列。
 ***************************************************************************/
std::optional<cts::battle::BattleSnapshot> HostBattleClient::latestSnapshot()
    const {
  return latest_;
}

/***************************************************************************
  函数名称：HostBattleClient::pollUpdates
  功    能：取出尚未消费的战斗更新。
  输入参数：无。
  返 回 值：按顺序排列的更新列表。
  说    明：取出后清空待消费队列。
 ***************************************************************************/
std::vector<cts::battle::BattleUpdate> HostBattleClient::pollUpdates() {
  Drain();
  std::vector<cts::battle::BattleUpdate> result;
  result.swap(updates_);
  return result;
}

/***************************************************************************
  函数名称：HostBattleClient::Poll
  功    能：轮询房主的战斗更新。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 session_.Poll、Drain。
 ***************************************************************************/
void HostBattleClient::Poll() {
  session_.Poll();
  Drain();
}

/***************************************************************************
  函数名称：HostBattleClient::SetLocalReady
  功    能：设置本地准备状态。
  输入参数：ready：是否准备就绪。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 ok 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool HostBattleClient::SetLocalReady(bool ready) {
  const bool ok = session_.SetLocalReady(ready);
  Drain();
  return ok;
}

/***************************************************************************
  函数名称：HostBattleClient::Resend
  功    能：重发。
  输入参数：id：待定位的命令编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 ok 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool HostBattleClient::Resend(cts::battle::CommandId id) {
  const bool ok = session_.ResendLocal(ToProtocol(id));
  Drain();
  return ok;
}

/***************************************************************************
  函数名称：HostBattleClient::StartBattleLocal
  功    能：开始战斗本地。
  输入参数：setup：本场战斗的入场配置；checkpoint：用于恢复进度的检查点；
            restoreFactory：根据检查点重建战斗的回调。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 session_.StartBattleLocal、ToProtocol、Drain。
 ***************************************************************************/
bool HostBattleClient::StartBattleLocal(
    const cts::battle::BattleSetup& setup,
    const protocol::RoomCheckpoint& checkpoint,
    RestoreBattleFactory restoreFactory) {
  const bool ok = session_.StartBattleLocal(ToProtocol(setup), checkpoint,
                                            std::move(restoreFactory));
  Drain();
  return ok;
}

/***************************************************************************
  函数名称：HostBattleClient::Close
  功    能：关闭房主战斗客户端的操作。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 session_.Close。
 ***************************************************************************/
void HostBattleClient::Close() {
  session_.Close();
  privatePiles_.reset();
}

/***************************************************************************
  函数名称：HostBattleClient::FinalResolution
  功    能：取得最终结算。
  输入参数：无。
  返 回 值：战斗结算，未取得结果时为空。
  说    明：处理过程中调用 BuildResolution、ToProtocol。
 ***************************************************************************/
std::optional<protocol::BattleResolution> HostBattleClient::FinalResolution()
    const {
  if (!latest_.has_value()) {
    return std::nullopt;
  }
  return BuildResolution(ToProtocol(*latest_));
}

/***************************************************************************
  函数名称：HostBattleClient::Session
  功    能：访问房主会话。
  输入参数：无。
  返 回 值：借用的 HostSession 引用。
  说    明：会话由外部持有，客户端存活期间必须有效。
 ***************************************************************************/
HostSession& HostBattleClient::Session() { return session_; }

/***************************************************************************
  函数名称：HostBattleClient::CurrentSetup
  功    能：取得当前入场配置。
  输入参数：无。
  返 回 值：入场配置指针。
  说    明：处理过程中调用 session_.CurrentSetup。
 ***************************************************************************/
const protocol::BattleSetup* HostBattleClient::CurrentSetup() const {
  const auto& setup = session_.CurrentSetup();
  return setup ? &*setup : nullptr;
}

/***************************************************************************
  函数名称：HostBattleClient::Drain
  功    能：取出房主会话中待消费的战斗更新。
  输入参数：无。
  返 回 值：无。
  说    明：将协议状态转换为核心视图，按战斗场次更新缓存。
 ***************************************************************************/
void HostBattleClient::Drain() {
  std::vector<protocol::BattleUpdate> incoming = session_.PollLocalUpdates();
  for (const protocol::BattleUpdate& update : incoming) {
    if (update.frame.has_value()) {
      cts::battle::BattleSnapshot snapshot = ToBattle(update.frame->snapshot);
      const bool freshBattle = !latest_.has_value() ||
                               latest_->stamp.battle != snapshot.stamp.battle;
      if (freshBattle || snapshot.stamp.version >= latest_->stamp.version) {
        latest_ = snapshot;
        privatePiles_ = update.frame->snapshot.privatePiles;
        if (privatePiles_ && privatePiles_->owner != protocol::kHostPlayer)
          privatePiles_.reset();
      }
    }
    if (update.stopped) privatePiles_.reset();
    updates_.push_back(ToBattle(update));
  }
}

/***************************************************************************
  函数名称：GuestBattleClient::GuestBattleClient
  功    能：初始化 GuestBattleClient 对象，接收会话。
  输入参数：session：当前会话，按值移交所有权。
  返 回 值：无。
  说    明：由 GuestBattleClient 提供，使用当前实例的状态。
 ***************************************************************************/
GuestBattleClient::GuestBattleClient(std::unique_ptr<ClientSession> session)
    : session_(std::move(session)) {}

/***************************************************************************
  函数名称：GuestBattleClient::GuestBattleClient
  功    能：初始化 GuestBattleClient 对象，接收房主、端口、房间。
  输入参数：host：房主；port：通信端口；room：房间标识；displayName：玩家显示名称；
            timeoutMs：等待上限，单位为毫秒；error：错误信息的输出位置。
  返 回 值：无。
  说    明：处理过程中调用 TcpSocket::Connect、socket.IsValid、FramedConnection。
 ***************************************************************************/
GuestBattleClient::GuestBattleClient(const std::string& host,
                                     std::uint16_t port, protocol::RoomId room,
                                     const std::string& displayName,
                                     int timeoutMs, std::string* error) {
  std::string connectError;
  TcpSocket socket = TcpSocket::Connect(host, port, timeoutMs, &connectError);
  if (!socket.IsValid()) {
    if (error != nullptr) {
      *error = connectError;
    }
    return;
  }
  session_ = std::make_unique<ClientSession>(
      FramedConnection(std::move(socket)), room, displayName);
}

/***************************************************************************
  函数名称：GuestBattleClient::submit
  功    能：按界面所见的战斗版本提交操作。
  输入参数：observed：发起操作时所见的战斗标记；command：待提交的战斗操作。
  返 回 值：本次提交的命令编号。
  说    明：通过 pollUpdates 取得操作对应的回执和状态更新。
 ***************************************************************************/
cts::battle::CommandId GuestBattleClient::submit(
    cts::battle::BattleViewStamp observed, cts::battle::BattleCommand command) {
  if (!session_) {
    return cts::battle::CommandId{0};
  }
  const protocol::CommandId id =
      session_->Submit(ToProtocol(observed), ToProtocol(command));
  return ToBattle(id);
}

/***************************************************************************
  函数名称：GuestBattleClient::latestSnapshot
  功    能：读取最近一次发布的战斗快照。
  输入参数：无。
  返 回 值：最新快照副本，尚无快照时为空。
  说    明：读取不消费更新队列。
 ***************************************************************************/
std::optional<cts::battle::BattleSnapshot> GuestBattleClient::latestSnapshot()
    const {
  return latest_;
}

/***************************************************************************
  函数名称：GuestBattleClient::pollUpdates
  功    能：取出尚未消费的战斗更新。
  输入参数：无。
  返 回 值：按顺序排列的更新列表。
  说    明：取出后清空待消费队列。
 ***************************************************************************/
std::vector<cts::battle::BattleUpdate> GuestBattleClient::pollUpdates() {
  Drain();
  std::vector<cts::battle::BattleUpdate> result;
  result.swap(updates_);
  return result;
}

/***************************************************************************
  函数名称：GuestBattleClient::Poll
  功    能：轮询访客的战斗更新。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 session_->Poll、Drain。
 ***************************************************************************/
void GuestBattleClient::Poll() {
  if (session_) {
    session_->Poll();
    Drain();
  }
}

/***************************************************************************
  函数名称：GuestBattleClient::SetCredential
  功    能：设置凭证。
  输入参数：credential：用于核对原席位的重连凭证。
  返 回 值：无。
  说    明：处理过程中调用 session_->SetCredential。
 ***************************************************************************/
void GuestBattleClient::SetCredential(const std::string& credential) {
  if (session_) {
    session_->SetCredential(credential);
  }
}

/***************************************************************************
  函数名称：GuestBattleClient::StartJoin
  功    能：开始加入。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 session_->Start。
 ***************************************************************************/
bool GuestBattleClient::StartJoin() {
  if (!session_) {
    return false;
  }
  session_->Start();
  return true;
}

/***************************************************************************
  函数名称：GuestBattleClient::LeaveRoom
  功    能：离开房间。
  输入参数：reason：触发处理的原因。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 session_ && session_->SendLeaveRoom(reason) 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::LeaveRoom(protocol::LeaveRoomReason reason) {
  return session_ && session_->SendLeaveRoom(reason);
}

/***************************************************************************
  函数名称：GuestBattleClient::SendReady
  功    能：发送准备状态。
  输入参数：ready：是否准备就绪。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 session_ && session_->SendReady(ready) 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::SendReady(bool ready) {
  return session_ && session_->SendReady(ready);
}

/***************************************************************************
  函数名称：GuestBattleClient::SendAdventureAction
  功    能：发送冒险行为。
  输入参数：request：本次请求；payload：待传输的消息内容。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：处理过程中调用 session_->SendAdventureAction。
 ***************************************************************************/
bool GuestBattleClient::SendAdventureAction(
    std::uint64_t request, const std::vector<std::uint8_t>& payload) {
  return session_ && session_->SendAdventureAction(request, payload);
}

/***************************************************************************
  函数名称：GuestBattleClient::Resend
  功    能：重发。
  输入参数：id：待定位的命令编号。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 session_ && session_->Resend(id) 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::Resend(protocol::CommandId id) {
  return session_ && session_->Resend(id);
}

/***************************************************************************
  函数名称：GuestBattleClient::Valid
  功    能：检查访客战斗客户端是否合法。
  输入参数：无。
  返 回 值：检查通过时为 true，否则为 false。
  说    明：以 session_ != nullptr 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::Valid() const { return session_ != nullptr; }

/***************************************************************************
  函数名称：GuestBattleClient::JoinAccepted
  功    能：加入已接受。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 session_ && session_->JoinAccepted() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::JoinAccepted() const {
  return session_ && session_->JoinAccepted();
}

/***************************************************************************
  函数名称：GuestBattleClient::JoinResumed
  功    能：加入已恢复。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 session_ && session_->JoinResumed() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::JoinResumed() const {
  return session_ && session_->JoinResumed();
}

/***************************************************************************
  函数名称：GuestBattleClient::IssuedCredential
  功    能：取得已发放凭证。
  输入参数：无。
  返 回 值：已发放凭证对应的文本的引用。
  说    明：处理过程中调用 session_->IssuedCredential。
 ***************************************************************************/
const std::string& GuestBattleClient::IssuedCredential() const {
  static const std::string empty;
  return session_ ? session_->IssuedCredential() : empty;
}

/***************************************************************************
  函数名称：GuestBattleClient::JoinRunId
  功    能：取得加入执行编号。
  输入参数：无。
  返 回 值：冒险编号。
  说    明：处理过程中调用 session_->JoinRunId。
 ***************************************************************************/
protocol::RunId GuestBattleClient::JoinRunId() const {
  return session_ ? session_->JoinRunId() : protocol::RunId{};
}

/***************************************************************************
  函数名称：GuestBattleClient::LeaveAcked
  功    能：离开已确认。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 session_ && session_->LeaveAcked() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::LeaveAcked() const {
  return session_ && session_->LeaveAcked();
}

/***************************************************************************
  函数名称：GuestBattleClient::RoomPaused
  功    能：房间已暂停。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 session_ && session_->RoomPaused() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::RoomPaused() const {
  return session_ && session_->RoomPaused();
}

/***************************************************************************
  函数名称：GuestBattleClient::TakeRoomPaused
  功    能：取出房间已暂停。
  输入参数：notice：待处理的通知。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 session_ && session_->TakeRoomPaused(notice) 为依据，
            返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::TakeRoomPaused(protocol::RoomPausedNotice& notice) {
  return session_ && session_->TakeRoomPaused(notice);
}

/***************************************************************************
  函数名称：GuestBattleClient::Connected
  功    能：已连接。
  输入参数：无。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：以 session_ && session_->Connected() 为依据，返回值随当前状态变化。
 ***************************************************************************/
bool GuestBattleClient::Connected() const {
  return session_ && session_->Connected();
}

/***************************************************************************
  函数名称：GuestBattleClient::Self
  功    能：获取自身信息。
  输入参数：无。
  返 回 值：对应的玩家席位编号。
  说    明：处理过程中调用 session_->Self。
 ***************************************************************************/
protocol::PlayerId GuestBattleClient::Self() const {
  return session_ ? session_->Self() : protocol::PlayerId{};
}

/***************************************************************************
  函数名称：GuestBattleClient::ActiveBattle
  功    能：取得活跃战斗。
  输入参数：无。
  返 回 值：战斗场次，未取得结果时为空。
  说    明：处理过程中调用 session_->ActiveBattle。
 ***************************************************************************/
std::optional<protocol::BattleId> GuestBattleClient::ActiveBattle() const {
  if (!session_) {
    return std::nullopt;
  }
  return session_->ActiveBattle();
}

/***************************************************************************
  函数名称：GuestBattleClient::FinalResolution
  功    能：取得最终结算。
  输入参数：无。
  返 回 值：战斗结算，未取得结果时为空。
  说    明：处理过程中调用 BuildResolution、ToProtocol。
 ***************************************************************************/
std::optional<protocol::BattleResolution> GuestBattleClient::FinalResolution()
    const {
  if (!latest_.has_value()) {
    return std::nullopt;
  }
  return BuildResolution(ToProtocol(*latest_));
}

/***************************************************************************
  函数名称：GuestBattleClient::LastError
  功    能：取得上一次错误。
  输入参数：无。
  返 回 值：上一次错误对应的文本的引用。
  说    明：处理过程中调用 session_->LastError。
 ***************************************************************************/
const std::string& GuestBattleClient::LastError() const {
  static const std::string empty;
  return session_ ? session_->LastError() : empty;
}

/***************************************************************************
  函数名称：GuestBattleClient::Session
  功    能：访问访客会话。
  输入参数：无。
  返 回 值：借用的 ClientSession 指针，未建立会话时为空。
  说    明：断开或替换会话后须重新获取。
 ***************************************************************************/
ClientSession* GuestBattleClient::Session() { return session_.get(); }

/***************************************************************************
  函数名称：GuestBattleClient::CurrentSetup
  功    能：取得当前入场配置。
  输入参数：无。
  返 回 值：入场配置指针，未找到时返回 nullptr。
  说    明：处理过程中调用 session_->CurrentSetup。
 ***************************************************************************/
const protocol::BattleSetup* GuestBattleClient::CurrentSetup() const {
  if (!session_) {
    return nullptr;
  }
  const auto& setup = session_->CurrentSetup();
  return setup ? &*setup : nullptr;
}

/***************************************************************************
  函数名称：GuestBattleClient::Drain
  功    能：取出访客会话中的战斗更新。
  输入参数：无。
  返 回 值：无。
  说    明：缺少会话时直接返回，收到状态帧时更新本地快照。
 ***************************************************************************/
void GuestBattleClient::Drain() {
  if (!session_) {
    return;
  }
  std::vector<protocol::BattleUpdate> incoming = session_->PollUpdates();
  for (const protocol::BattleUpdate& update : incoming) {
    updates_.push_back(ToBattle(update));
  }
  const std::optional<protocol::BattleSnapshot> snapshot =
      session_->LatestSnapshot();
  if (!snapshot) {
    privatePiles_.reset();
    latest_.reset();
  }
  if (snapshot.has_value()) {
    cts::battle::BattleSnapshot converted = ToBattle(*snapshot);
    const bool freshBattle =
        !latest_.has_value() || latest_->stamp.battle != converted.stamp.battle;
    if (freshBattle || converted.stamp.version >= latest_->stamp.version) {
      latest_ = converted;
      privatePiles_ = snapshot->privatePiles;
    }
  }
}

}  // namespace cts::network
