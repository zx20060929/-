// 轻量音效播放（Windows waveOut + 22kHz 单声道 16-bit WAV；无第三方依赖）。
// 资源缺失或没有音频设备时 init() 返回 false，之后 play() 为空操作，不影响游戏运行。
#pragma once

#include <filesystem>
#include <memory>

namespace game {

enum class Sfx : unsigned char {
    CastWind = 0,
    CastWater,
    CastFire,
    Charge,
    HitWind,
    HitWater,
    HitFire,
    HitBody,
    HitHeavy,
    ExplosionSmall,
    ExplosionLarge,
    PlayerHurt,
    EnemyHurt,
    Steam,
    Orb,
    Chime,
    UiConfirm,
    UiCancel,
    UiMove,
    UiOpen,
    UiClose,
    Land,
    Count
};
inline constexpr int kSfxCount = static_cast<int>(Sfx::Count);

class AudioSystem {
public:
    AudioSystem();
    ~AudioSystem();
    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    // 从 dir 载入 资源/音效/*.wav 并打开 waveOut 声部。
    bool init(const std::filesystem::path& dir);
    void shutdown();
    bool ready() const;
    int loadedCount() const;

    // 播放一次性音效（volume 0..1，叠加 master；pitch 1.0 = 原调，>1 更快更高）。
    void play(Sfx id, float volume = 1.0f, float pitch = 1.0f);
    void setMasterVolume(float volume);
    float masterVolume() const;
    bool hasSound(Sfx id) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace game
