/***************************************************************************
  文件名称：OnlineSessionSave.h
  功    能：保存和恢复多人会话及访客重连信息。
  调用关系：OnlineLobby在保存退出、恢复房间和访客重连时调用。
  说    明：冒险进度复用Content/AdventureSave的字节串，不重复实现序列化；写入先落临时文件并回读校验，
            再原子替换，损坏文件回退到.bak，且不会用损坏的主档覆盖仍然有效的备份。
 ***************************************************************************/

#ifndef COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_SESSION_SAVE_H_
#define COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_SESSION_SAVE_H_

#include <cstdint>
#include <string>
#include <vector>

#include "Protocol/WireTypes.h"

namespace cts::network {

// 多人存档格式版本，与网络协议版本分开计数。
inline constexpr std::uint32_t kOnlineSaveFormatVersion = 1;

// 房主存档中的席位记录；按席位记录玩家及重连信息。
/***************************************************************************
  类型名称：OnlineSeatSave
  功    能：记录房主保存的玩家身份、显示名称、角色和重连凭证。
  说    明：恢复时用于绑定原席位。
 ***************************************************************************/
struct OnlineSeatSave {
  protocol::PlayerId player{};
  bool isHost = false;
  std::string displayName;
  std::string credential;
  std::uint32_t character = 0;
};

// 房主保存的完整多人会话；checkpointBytes 为 EncodeAdventure 的输出。
/***************************************************************************
  类型名称：OnlineHostSave
  功    能：保存房间、场次、地图进度和席位信息。
  说    明：checkpointBytes 保存冒险检查点的编码结果。
 ***************************************************************************/
struct OnlineHostSave {
  protocol::RoomId room{};
  protocol::RunId runId{};
  std::uint64_t seed = 0;
  std::string roomName;
  std::string hostName;
  std::uint16_t preferredTcpPort = 0;
  bool completed = false;
  bool atRoomEntry = false;
  std::uint8_t savePhase = 0;
  std::uint8_t roomType = 0;
  std::uint64_t battleSeed = 0;
  std::uint64_t nextBattleId = 1;
  std::uint32_t randomDraws = 0;
  int stage = 1;
  int current = -1;
  std::vector<int> visited;
  std::vector<std::uint8_t> checkpointBytes;
  std::vector<OnlineSeatSave> seats;
};

// 访客保存的房间识别信息与原席位重连凭证。
/***************************************************************************
  类型名称：OnlineGuestSave
  功    能：保存联机访客存档相关的房间、执行编号、房间名称。
  说    明：包含 room、runId、roomName、hostName、displayName 等字段。
 ***************************************************************************/
struct OnlineGuestSave {
  protocol::RoomId room{};
  protocol::RunId runId{};
  std::string roomName;
  std::string hostName;
  std::string displayName;
  protocol::PlayerId player{};
  std::string credential;
  std::string lastHostAddress;
  std::uint16_t lastTcpPort = 0;
};

// 多人存档目录：优先 CTS_MULTI_SAVE_DIR，其次 CTS_SAVE_DIR，否则按平台规则取默认目录。
/***************************************************************************
  函数名称：MultiplayerSaveDirectory
  功    能：取得联机存档目录。
  输入参数：无。
  返 回 值：联机存档目录对应的文本。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
std::string MultiplayerSaveDirectory();
// 指定目录下的房主 / 访客存档路径；directory 为空时使用默认目录。
/***************************************************************************
  函数名称：HostSavePath
  功    能：取得房主存档路径。
  输入参数：directory：存档目录，默认为 {}。
  返 回 值：房主存档路径对应的文本。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
std::string HostSavePath(const std::string& directory = {});
/***************************************************************************
  函数名称：GuestSavePath
  功    能：取得访客存档路径。
  输入参数：directory：存档目录，默认为 {}。
  返 回 值：访客存档路径对应的文本。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
std::string GuestSavePath(const std::string& directory = {});

// 编码为带魔数、版本和校验和的完整文件字节，同时校验字段合法性。
/***************************************************************************
  函数名称：EncodeHostSaveFile
  功    能：编码房主存档文件。
  输入参数：save：待保存或读取的存档；out：接收字节列表的输出位置，通过引用传入；error：错误信息的输出位置，
            默认为 nullptr。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool EncodeHostSaveFile(const OnlineHostSave& save,
                        std::vector<std::uint8_t>& out,
                        std::string* error = nullptr);
/***************************************************************************
  函数名称：EncodeGuestSaveFile
  功    能：编码访客存档文件。
  输入参数：save：待保存或读取的存档；out：接收字节列表的输出位置，通过引用传入；error：错误信息的输出位置，
            默认为 nullptr。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool EncodeGuestSaveFile(const OnlineGuestSave& save,
                         std::vector<std::uint8_t>& out,
                         std::string* error = nullptr);
/***************************************************************************
  函数名称：DecodeHostSaveFile
  功    能：解码房主存档文件。
  输入参数：bytes：待处理的字节序列；out：接收联机房主存档的输出位置，通过引用传入；error：错误信息的输出位置，
            默认为 nullptr。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool DecodeHostSaveFile(const std::vector<std::uint8_t>& bytes,
                        OnlineHostSave& out, std::string* error = nullptr);
/***************************************************************************
  函数名称：DecodeGuestSaveFile
  功    能：解码访客存档文件。
  输入参数：bytes：待处理的字节序列；out：接收联机访客存档的输出位置，通过引用传入；error：错误信息的输出位置，
            默认为 nullptr。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool DecodeGuestSaveFile(const std::vector<std::uint8_t>& bytes,
                         OnlineGuestSave& out, std::string* error = nullptr);

// 原子写入：临时文件 -> 回读校验 -> 备份有效旧档 -> 替换主档。
/***************************************************************************
  函数名称：WriteHostSave
  功    能：写入房主存档。
  输入参数：save：待保存或读取的存档；path：目标文件路径；error：错误信息的输出位置，默认为 nullptr。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool WriteHostSave(const OnlineHostSave& save, const std::string& path,
                   std::string* error = nullptr);
/***************************************************************************
  函数名称：WriteGuestSave
  功    能：写入访客存档。
  输入参数：save：待保存或读取的存档；path：目标文件路径；error：错误信息的输出位置，默认为 nullptr。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool WriteGuestSave(const OnlineGuestSave& save, const std::string& path,
                    std::string* error = nullptr);

// 读取并校验；主档损坏或缺失时回退到 .bak。
/***************************************************************************
  函数名称：ReadHostSave
  功    能：读取房主存档。
  输入参数：out：接收联机房主存档的输出位置，通过引用传入；path：目标文件路径；error：错误信息的输出位置，
            默认为 nullptr。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool ReadHostSave(OnlineHostSave& out, const std::string& path,
                  std::string* error = nullptr);
/***************************************************************************
  函数名称：ReadGuestSave
  功    能：读取访客存档。
  输入参数：out：接收联机访客存档的输出位置，通过引用传入；path：目标文件路径；error：错误信息的输出位置，
            默认为 nullptr。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool ReadGuestSave(OnlineGuestSave& out, const std::string& path,
                   std::string* error = nullptr);

// 删除主档和备份；文件不存在同样返回 true。
/***************************************************************************
  函数名称：DeleteHostSave
  功    能：删除房主存档。
  输入参数：path：目标文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool DeleteHostSave(const std::string& path);
/***************************************************************************
  函数名称：DeleteGuestSave
  功    能：删除访客存档。
  输入参数：path：目标文件路径。
  返 回 值：操作成功时为 true，否则为 false。
  说    明：用于联机中的保存和恢复多人会话及访客重连信息。
 ***************************************************************************/
bool DeleteGuestSave(const std::string& path);

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_SESSION_SAVE_H_
