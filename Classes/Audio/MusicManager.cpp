/***************************************************************************
  文件名称：MusicManager.cpp
  功    能：实现管理场景背景音乐和曲目切换时的交叉淡化。
  调用关系：通过 AudioEngine 播放曲目，Director 调度器推进音量变化。
  说    明：分别维护当前和上一首曲目的播放编号及音量。
 ***************************************************************************/
#include "Audio/MusicManager.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <random>
#include <vector>

#include "audio/include/AudioEngine.h"
#include "cocos2d.h"

USING_NS_CC;

namespace cocosthespire {
namespace {

constexpr float kFadeSeconds = 3.0f;
constexpr float kMusicVolume = 0.65f;

const std::vector<std::string> kBattleTracks = {
    "Audio/battle1.mp3", "Audio/battle2.mp3", "Audio/battle3.mp3",
    "Audio/battle5.mp3", "Audio/battle6.mp3", "Audio/battle7.mp3"};

const std::vector<std::string> kBossTracks = {
    "Audio/boss1.mp3", "Audio/boss2.mp3", "Audio/boss3.mp3", "Audio/boss4.mp3",
    "Audio/boss5.mp3", "Audio/boss6.mp3", "Audio/boss7.mp3", "Audio/boss8.mp3"};

const std::string kThirdStageBattle = "Audio/battle4_third_stage.mp3";

/***************************************************************************
  函数名称：RandomEngine
  功    能：取得随机引擎。
  输入参数：无。
  返 回 值：mt19937的引用。
  说    明：用于音频中的管理场景背景音乐和曲目切换时的交叉淡化。
 ***************************************************************************/
std::mt19937& RandomEngine() {
  static std::mt19937 engine(
      static_cast<std::uint32_t>(std::chrono::high_resolution_clock::now()
                                     .time_since_epoch()
                                     .count()) ^
      static_cast<std::uint32_t>(std::random_device{}()));
  return engine;
}

/***************************************************************************
  函数名称：PickTrack
  功    能：取得选择跟踪。
  输入参数：tracks：文本列表参数。
  返 回 值：选择跟踪对应的文本。
  说    明：处理过程中调用 distribution、RandomEngine。
 ***************************************************************************/
std::string PickTrack(const std::vector<std::string>& tracks) {
  std::uniform_int_distribution<std::size_t> distribution(0, tracks.size() - 1);
  return tracks[distribution(RandomEngine())];
}

}  // namespace

/***************************************************************************
  函数名称：MusicManager::Get
  功    能：获取背景音乐管理器。
  输入参数：无。
  返 回 值：共享实例的引用。
  说    明：各场景共用播放状态。
 ***************************************************************************/
MusicManager& MusicManager::Get() {
  static MusicManager* instance = new MusicManager();
  return *instance;
}

/***************************************************************************
  函数名称：MusicManager::MusicManager
  功    能：初始化 MusicManager 对象。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 Director::getInstance。
 ***************************************************************************/
MusicManager::MusicManager() {
  if (auto* scheduler = Director::getInstance()->getScheduler()) {
    scheduler->scheduleUpdate<MusicManager>(this, 0, false);
  }
}

/***************************************************************************
  函数名称：MusicManager::PlayMainMenu
  功    能：出牌主菜单。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 PlayTrack。
 ***************************************************************************/
void MusicManager::PlayMainMenu() { PlayTrack("Audio/main_menu.mp3"); }

/***************************************************************************
  函数名称：MusicManager::PlayMap
  功    能：出牌地图。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 PlayTrack。
 ***************************************************************************/
void MusicManager::PlayMap() { PlayTrack("Audio/map.mp3"); }

/***************************************************************************
  函数名称：MusicManager::PlayShop
  功    能：出牌商店。
  输入参数：无。
  返 回 值：无。
  说    明：处理过程中调用 PlayTrack。
 ***************************************************************************/
void MusicManager::PlayShop() { PlayTrack("Audio/shop.mp3"); }

/***************************************************************************
  函数名称：MusicManager::PlayBattle
  功    能：根据战斗类型和章节选择音乐。
  输入参数：boss：是否当前首领；stage：当前章节。
  返 回 值：无。
  说    明：第三章普通战斗额外加入该阶段的专属曲目。
 ***************************************************************************/
void MusicManager::PlayBattle(bool boss, int stage) {
  std::vector<std::string> tracks = boss ? kBossTracks : kBattleTracks;
  if (!boss && stage == 3) {
    // 第三阶段才把这首加入随机池；其他阶段不会抽到它。
    tracks.push_back(kThirdStageBattle);
  }
  PlayTrack(PickTrack(tracks));
}

/***************************************************************************
  函数名称：MusicManager::Stop
  功    能：停止当前背景音乐。
  输入参数：无。
  返 回 值：无。
  说    明：处理当前曲目及仍在淡出的上一首曲目。
 ***************************************************************************/
void MusicManager::Stop() {
  if (current_id_ == -1) {
    if (previous_id_ != -1) {
      AudioEngine::stop(previous_id_);
      previous_id_ = -1;
    }
    return;
  }
  if (previous_id_ != -1) {
    AudioEngine::stop(previous_id_);
    previous_id_ = -1;
  }
  previous_id_ = current_id_;
  previous_volume_ = current_volume_;
  previous_start_volume_ = current_volume_;
  current_id_ = -1;
  current_path_.clear();
  current_volume_ = 0.0f;
}

/***************************************************************************
  函数名称：MusicManager::SetEnabled
  功    能：设置启用。
  输入参数：enabled：是否启用。
  返 回 值：无。
  说    明：处理过程中调用 Stop、PlayTrack。
 ***************************************************************************/
void MusicManager::SetEnabled(bool enabled) {
  if (enabled_ == enabled) {
    return;
  }
  enabled_ = enabled;
  if (!enabled_) {
    Stop();
    return;
  }
  if (!desired_path_.empty()) {
    PlayTrack(desired_path_);
  }
}

/***************************************************************************
  函数名称：MusicManager::PlayTrack
  功    能：切换到指定背景音乐。
  输入参数：path：目标文件路径。
  返 回 值：无。
  说    明：音乐关闭时也保留目标曲目，以便重新开启后播放。
 ***************************************************************************/
void MusicManager::PlayTrack(const std::string& path) {
  if (path.empty()) {
    return;
  }
  // 关闭音乐时仍记录场景要求的曲目，重新开启后直接从当前场景的音乐开始。
  desired_path_ = path;
  if (!enabled_ || path == current_path_) {
    return;
  }

  // 连续切换时只保留新曲和上一首，避免同时叠出三首音乐。
  if (previous_id_ != -1) {
    AudioEngine::stop(previous_id_);
    previous_id_ = -1;
  }
  if (current_id_ != -1) {
    if (current_volume_ <= 0.001f) {
      AudioEngine::stop(current_id_);
    } else {
      previous_id_ = current_id_;
      previous_volume_ = current_volume_;
      previous_start_volume_ = current_volume_;
    }
  }

  current_id_ = AudioEngine::play2d(path, true, 0.0f);
  current_path_ =
      current_id_ == AudioEngine::INVALID_AUDIO_ID ? std::string() : path;
  current_volume_ = 0.0f;
}

/***************************************************************************
  函数名称：MusicManager::update
  功    能：按帧推进背景音乐的交叉淡化。
  输入参数：dt：距上一帧的时间间隔，单位为秒。
  返 回 值：无。
  说    明：按时间间隔逐步调节当前和上一首曲目的音量。
 ***************************************************************************/
void MusicManager::update(float dt) {
  if (current_id_ != -1) {
    current_volume_ = std::min(
        kMusicVolume, current_volume_ + dt * kMusicVolume / kFadeSeconds);
    AudioEngine::setVolume(current_id_, current_volume_);
  }
  if (previous_id_ != -1) {
    previous_volume_ = std::max(
        0.0f, previous_volume_ - dt * previous_start_volume_ / kFadeSeconds);
    AudioEngine::setVolume(previous_id_, previous_volume_);
    if (previous_volume_ <= 0.001f) {
      AudioEngine::stop(previous_id_);
      previous_id_ = -1;
    }
  }
}

}  // namespace cocosthespire
