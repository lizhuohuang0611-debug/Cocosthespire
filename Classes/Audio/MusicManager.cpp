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

std::mt19937& RandomEngine()
{
    static std::mt19937 engine(
        static_cast<std::uint32_t>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count()) ^
        static_cast<std::uint32_t>(std::random_device{}()));
    return engine;
}

std::string PickTrack(const std::vector<std::string>& tracks)
{
    std::uniform_int_distribution<std::size_t> distribution(0, tracks.size() - 1);
    return tracks[distribution(RandomEngine())];
}

} // namespace

MusicManager& MusicManager::Get()
{
    static MusicManager* instance = new MusicManager();
    return *instance;
}

MusicManager::MusicManager()
{
    if (auto* scheduler = Director::getInstance()->getScheduler())
    {
        scheduler->scheduleUpdate<MusicManager>(this, 0, false);
    }
}

void MusicManager::PlayMainMenu()
{
    PlayTrack("Audio/main_menu.mp3");
}

void MusicManager::PlayMap()
{
    PlayTrack("Audio/map.mp3");
}

void MusicManager::PlayShop()
{
    PlayTrack("Audio/shop.mp3");
}

void MusicManager::PlayBattle(bool boss, int stage)
{
    std::vector<std::string> tracks = boss ? kBossTracks : kBattleTracks;
    if (!boss && stage == 3)
    {
        // 第三阶段才把这首加入随机池；其他阶段不会抽到它。
        tracks.push_back(kThirdStageBattle);
    }
    PlayTrack(PickTrack(tracks));
}

void MusicManager::Stop()
{
    if (current_id_ == -1)
    {
        if (previous_id_ != -1)
        {
            AudioEngine::stop(previous_id_);
            previous_id_ = -1;
        }
        return;
    }
    if (previous_id_ != -1)
    {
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

void MusicManager::SetEnabled(bool enabled)
{
    if (enabled_ == enabled)
    {
        return;
    }
    enabled_ = enabled;
    if (!enabled_)
    {
        Stop();
        return;
    }
    if (!desired_path_.empty())
    {
        PlayTrack(desired_path_);
    }
}

void MusicManager::PlayTrack(const std::string& path)
{
    if (path.empty())
    {
        return;
    }
    // 关闭音乐时仍记录场景要求的曲目，重新开启后直接从当前场景的音乐开始。
    desired_path_ = path;
    if (!enabled_ || path == current_path_)
    {
        return;
    }

    // 连续切换时只保留新曲和上一首，避免同时叠出三首音乐。
    if (previous_id_ != -1)
    {
        AudioEngine::stop(previous_id_);
        previous_id_ = -1;
    }
    if (current_id_ != -1)
    {
        if (current_volume_ <= 0.001f)
        {
            AudioEngine::stop(current_id_);
        }
        else
        {
            previous_id_ = current_id_;
            previous_volume_ = current_volume_;
            previous_start_volume_ = current_volume_;
        }
    }

    current_id_ = AudioEngine::play2d(path, true, 0.0f);
    current_path_ = current_id_ == AudioEngine::INVALID_AUDIO_ID ? std::string() : path;
    current_volume_ = 0.0f;
}

void MusicManager::update(float dt)
{
    if (current_id_ != -1)
    {
        current_volume_ = std::min(kMusicVolume, current_volume_ + dt * kMusicVolume / kFadeSeconds);
        AudioEngine::setVolume(current_id_, current_volume_);
    }
    if (previous_id_ != -1)
    {
        previous_volume_ = std::max(
            0.0f, previous_volume_ - dt * previous_start_volume_ / kFadeSeconds);
        AudioEngine::setVolume(previous_id_, previous_volume_);
        if (previous_volume_ <= 0.001f)
        {
            AudioEngine::stop(previous_id_);
            previous_id_ = -1;
        }
    }
}

} // namespace cocosthespire
