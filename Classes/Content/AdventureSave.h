/***************************************************************************
  文件名称：AdventureSave.h
  功    能：声明用于编解码冒险检查点并校验恢复所需的数据的接口和数据类型。
  调用关系：由单机存档和房主恢复流程调用，提供 AdventureCheckpoint 编解码。
  说    明：存档内容用于恢复冒险，文件路径和实际写入由调用方决定。
 ***************************************************************************/
#ifndef COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURESAVE_H_
#define COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURESAVE_H_

#include <optional>
#include <string>

#include "Content/AdventureRun.h"

namespace cts::content {

/// 将当前冒险检查点编码为可写入磁盘的字节串。
/***************************************************************************
  函数名称：EncodeAdventure
  功    能：编码可保存的冒险检查点。
  输入参数：checkpoint：用于恢复进度的检查点。
  返 回 值：可写入磁盘的字节串。
  说    明：调用方负责实际文件写入。
 ***************************************************************************/
std::string EncodeAdventure(const AdventureCheckpoint& checkpoint);
/// 解码并校验冒险检查点；数据损坏时返回空。
/***************************************************************************
  函数名称：DecodeAdventure
  功    能：解析并校验冒险存档。
  输入参数：data：待处理的数据。
  返 回 值：恢复所需的检查点，数据无效时为空。
  说    明：先校验数据，再将结果交给冒险流程。
 ***************************************************************************/
std::optional<AdventureCheckpoint> DecodeAdventure(const std::string& data);

}  // namespace cts::content

#endif  // COCOSTHESPIRE_CLASSES_CONTENT_ADVENTURESAVE_H_
