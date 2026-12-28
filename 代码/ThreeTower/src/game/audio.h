// 轻量音效播放（Windows waveOut + 22kHz 单声道 16-bit WAV；无第三方依赖）。
// 资源缺失或没有音频设备时 init() 返回 false，之后 play() 为空操作，不影响游戏运行。
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "bgm.h"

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
    StepGrass1,
    StepGrass2,
    StepGrass3,
    StepGrass4,
    StepStone1,
    StepStone2,
    StepStone3,
    StepWood1,
    StepWood2,
    StepWood3,
    StepWater1,
    StepWater2,
    VoiceJump1,
    VoiceJump2,
    LandSoft,
    Whoosh1,
    Whoosh2,
    Whoosh3,
    Splash1,
    Splash2,
    Splash3,
    SteamSizzle,
    WoodBreak1,
    WoodBreak2,
    HealBless,
    BookOpen,
    BookClose,
    Paper,
    UiStamp,
    UiConfirm2,
    WindChime,
    LevelUpChime,
    VoiceHurt,
    Count
};
inline constexpr int kSfxCount = static_cast<int>(Sfx::Count);

struct BusGainSnapshot {
    float music = 0.0f;
    float sfx = 0.0f;
    float ambience = 0.0f;
};

struct AmbienceContext {
    bool outdoor = true;
    float nightFactor = 0.0f;
    bool raining = false;
    bool foggy = false;
    float playerZ = 10.0f;
    float nearestFireDist = 999.0f;
    float nearestWaterDist = 999.0f;
    float broomSpeed = 0.0f;
    bool broomRiding = false;
};

// 纯逻辑环境音导演：输出固定顺序的 (stem, 目标权重)，不访问音频设备。
void computeAmbienceMix(const AmbienceContext& ctx,
                        std::vector<std::pair<std::string, float>>& outTargets);

class AudioSystem {
public:
    using BusGainSnapshot = ::game::BusGainSnapshot;
    using AmbienceContext = ::game::AmbienceContext;

    AudioSystem();
    ~AudioSystem();
    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    // 从 dir 载入 资源/音效/*.wav 并打开 waveOut 声部。
    bool init(const std::filesystem::path& dir);
    void shutdown();
    bool ready() const;
    int loadedCount() const;

    // 播放一次性音效（volume 0..1，叠加 master 与 sfx 总线；pitch 1.0 = 原调）。
    void play(Sfx id, float volume = 1.0f, float pitch = 1.0f);
    void setMasterVolume(float volume);
    float masterVolume() const;
    void setMusicVolume(float volume);
    float musicVolume() const;
    void setSfxVolume(float volume);
    float sfxVolume() const;
    void setAmbienceVolume(float volume);
    float ambienceVolume() const;
    void setAmbienceDuck(float gain);
    BusGainSnapshot debugBusGainSnapshot(float localSfx = 1.0f, float duckMusic = 1.0f,
                                         float duckAmb = 1.0f) const;
    bool hasSound(Sfx id) const;

    // ---- 程序化配乐（BGM）----
    // 每帧调用一次：轮询 waveOut 已完成缓冲并续写下一段、平滑环境音权重（未初始化时安全 no-op）。
    void update();
    bool bgmReady() const;
    bool hasBgm(BgmTrack id) const;
    int bgmLoadedCount() const;
    // 交叉淡入淡出切换（同一曲目重复调用为空操作）；fadeSeconds <= 0 立即切换。
    void playBgm(BgmTrack id, float fadeSeconds = 1.2f);
    void stopBgm(float fadeSeconds = 0.6f);
    // 暂停 / 对话 / 死亡时的配乐压低系数（0..1，1 = 正常）。
    void setBgmDuck(float gain);
    BgmTrack currentBgm() const;

    // ---- 环境音循环层 ----
    static void computeAmbienceMix(const AmbienceContext& ctx,
                                   std::vector<std::pair<std::string, float>>& outTargets)
    {
        ::game::computeAmbienceMix(ctx, outTargets);
    }
    void applyAmbienceTargets(const AmbienceContext& ctx);
    bool ambienceReady() const;
    std::vector<std::pair<std::string, float>> ambienceDebugGains() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace game
