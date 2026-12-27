/***************************************************************************
  文件名称：OnlineSessionSave.h
  功    能：多人会话存档（房主 / 访客）的数据结构、文件格式和原子读写。
  调用关系：OnlineLobby 在保存退出、恢复房间和访客重连时调用。
  说    明：冒险进度复用 Content/AdventureSave 的字节串，不重复实现序列化；
            写入先落临时文件并回读校验，再原子替换，损坏文件回退到 .bak，
            且不会用损坏的主档覆盖仍然有效的备份。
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

// 房主存档中的席位记录；使用 vector 以便后续扩展四人联机。
struct OnlineSeatSave {
  protocol::PlayerId player{};
  bool isHost = false;
  std::string displayName;
  std::string credential;
  std::uint32_t character = 0;
};

// 房主保存的完整多人会话；checkpointBytes 为 EncodeAdventure 的输出。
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
std::string MultiplayerSaveDirectory();
// 指定目录下的房主 / 访客存档路径；directory 为空时使用默认目录。
std::string HostSavePath(const std::string& directory = {});
std::string GuestSavePath(const std::string& directory = {});

// 编码为带魔数、版本和校验和的完整文件字节，同时校验字段合法性。
bool EncodeHostSaveFile(const OnlineHostSave& save,
                        std::vector<std::uint8_t>& out,
                        std::string* error = nullptr);
bool EncodeGuestSaveFile(const OnlineGuestSave& save,
                         std::vector<std::uint8_t>& out,
                         std::string* error = nullptr);
bool DecodeHostSaveFile(const std::vector<std::uint8_t>& bytes,
                        OnlineHostSave& out, std::string* error = nullptr);
bool DecodeGuestSaveFile(const std::vector<std::uint8_t>& bytes,
                         OnlineGuestSave& out, std::string* error = nullptr);

// 原子写入：临时文件 -> 回读校验 -> 备份有效旧档 -> 替换主档。
bool WriteHostSave(const OnlineHostSave& save, const std::string& path,
                   std::string* error = nullptr);
bool WriteGuestSave(const OnlineGuestSave& save, const std::string& path,
                    std::string* error = nullptr);

// 读取并校验；主档损坏或缺失时回退到 .bak。
bool ReadHostSave(OnlineHostSave& out, const std::string& path,
                  std::string* error = nullptr);
bool ReadGuestSave(OnlineGuestSave& out, const std::string& path,
                   std::string* error = nullptr);

// 删除主档和备份；文件不存在同样返回 true。
bool DeleteHostSave(const std::string& path);
bool DeleteGuestSave(const std::string& path);

}  // namespace cts::network

#endif  // COCOSTHESPIRE_CLASSES_NETWORK_ONLINE_SESSION_SAVE_H_
