#ifndef COCOSTHESPIRE_COMMON_ADVENTURE_SAVE_H_
#define COCOSTHESPIRE_COMMON_ADVENTURE_SAVE_H_

#include <string>

namespace cocosthespire {

/// 单机存档路径（位于 Cocos 可写目录）。
std::string SaveFilePath();
/// 是否存在可读取的存档文件。
bool HasSaveFile();
/// 删除当前存档；不存在时返回 true。
bool DeleteSaveFile();

} // namespace cocosthespire

#endif // COCOSTHESPIRE_COMMON_ADVENTURE_SAVE_H_
