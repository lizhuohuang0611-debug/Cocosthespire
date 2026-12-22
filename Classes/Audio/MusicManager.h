// 背景音乐管理：按场景切换音乐，并在两首音乐之间做 3 秒淡入淡出。
#pragma once

#include <string>

namespace cocosthespire {

class MusicManager
{
public:
    static MusicManager& Get();

    void PlayMainMenu();
    void PlayMap();
    void PlayShop();
    // stage 为 1～4；第三阶段会额外把 battle4(third stage) 加入随机池。
    void PlayBattle(bool boss, int stage);
    void Stop();

    // 背景音乐开关：默认关闭；关闭时各场景只记住当前应播放的曲目，不真正播放。
    void SetEnabled(bool enabled);
    bool IsEnabled() const
    {
        return enabled_;
    }

    // 由 Director 的调度器每帧调用，用于推进淡入淡出。
    void update(float dt);

private:
    MusicManager();

    void PlayTrack(const std::string& path);

    bool enabled_ = false;
    std::string desired_path_;

    int current_id_ = -1;
    std::string current_path_;
    float current_volume_ = 0.0f;

    int previous_id_ = -1;
    float previous_volume_ = 0.0f;
    float previous_start_volume_ = 0.0f;
};

} // namespace cocosthespire
