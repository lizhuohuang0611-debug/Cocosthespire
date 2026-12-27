#ifndef COCOSTHESPIRE_COMMON_ADVENTURE_SAVE_H_
#define COCOSTHESPIRE_COMMON_ADVENTURE_SAVE_H_

#include <string>

namespace cocosthespire {

/// 单机存档的 UTF-8 路径；存档目录不可用时返回空字符串。
std::string SaveFilePath();
/// 是否存在可读取的存档文件。
bool HasSaveFile();
/// 删除当前存档；不存在时返回 true。
bool DeleteSaveFile();

}  // namespace cocosthespire

#endif  // COCOSTHESPIRE_COMMON_ADVENTURE_SAVE_H_
