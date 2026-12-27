#ifndef COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURESAVE_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURESAVE_H_

#include <optional>
#include <string>

#include "Content/AdventureRun.h"

namespace cts::content {

/// 将当前冒险检查点编码为可写入磁盘的字节串。
std::string EncodeAdventure(const AdventureCheckpoint& checkpoint);
/// 解码并校验冒险检查点；数据损坏时返回空。
std::optional<AdventureCheckpoint> DecodeAdventure(const std::string& data);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURESAVE_H_
