// 程序化配乐（CPU 合成，无外部音频资源）。
// 七首循环曲目由 C++ 代码合成 22050Hz 单声道 16-bit PCM；音频设备层由 AudioSystem 负责播放。
#pragma once

#include <cstdint>
#include <vector>

namespace game {

constexpr int kBgmSampleRate = 22050;

enum class BgmTrack : unsigned char {
    None = 0,
    Title,       // 标题 / 开场序章
    Overworld,   // 村庄与野外探索
    Ruins,       // 室内堡垒 / 谜题回廊
    Combat,      // 杂兵遭遇战
    Boss,        // 队长 / 守护者战
    Ending,      // 终章 / 通关
    Flight,      // 骑帚远行
    Count
};
constexpr int kBgmTrackCount = static_cast<int>(BgmTrack::Count) - 1;

struct BgmClip {
    int sampleRate = kBgmSampleRate;
    int frames = 0;
    std::vector<int16_t> samples;
};

// 曲目时长（秒）；frames 以 sampleRate 为准。
float bgmClipSeconds(const BgmClip& clip);

struct BgmTrackInfo {
    const char* id = "";
    const char* name = "";
    int bpm = 0;
    int bars = 0;
};

// 曲目元数据（None 返回空信息）。
const BgmTrackInfo& bgmTrackInfo(BgmTrack track);

// 配乐选择上下文：由会话收集（标题 / 叙事 / 战斗 / 场景 / 解放进度）→ 目标曲目。
struct BgmSelection {
    bool titleMenu = false;
    bool openingStory = false;
    bool endingStory = false;
    bool endingSummary = false;
    bool bossActive = false;
    bool combatActive = false;
    bool outdoor = false;
    bool allBuildingsLiberated = false;
    bool broomFlight = false;
};

// 纯逻辑选择（优先级：标题/开场/终章 > Boss > 战斗 > 骑帚飞行 > 全解放外景 > 外景 > 室内遗迹）。
BgmTrack selectBgmTrack(const BgmSelection& s);

// 用代码合成全部 7 首曲目；返回按 BgmTrack 枚举下标索引的数组（[0] 为空，[1..7] 为曲目）。
// 确定性：同一版本每次合成的 PCM 完全一致；不依赖音频设备 / 文件。
std::vector<BgmClip> synthesizeBgmLibrary();

// FNV-1a 校验（按 int16 样本），自检用于确定性 / 区分度断言。
uint32_t bgmClipChecksum(const BgmClip& clip);

} // namespace game
