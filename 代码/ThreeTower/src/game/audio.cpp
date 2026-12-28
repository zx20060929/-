#include "audio.h"

#include "json.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace game {

namespace {

// 文件名固定（顺序 = Sfx 枚举 0..54）。
const char* kSfxFiles[kSfxCount] = {
    "cast_wind.wav",          // CastWind
    "cast_water.wav",         // CastWater
    "cast_fire.wav",          // CastFire
    "charge.wav",             // Charge
    "hit_wind.wav",           // HitWind
    "hit_water.wav",          // HitWater
    "hit_fire.wav",           // HitFire
    "hit_body.wav",           // HitBody
    "hit_heavy.wav",          // HitHeavy
    "explosion_small.wav",    // ExplosionSmall
    "explosion_large.wav",    // ExplosionLarge
    "player_hurt.wav",        // PlayerHurt
    "enemy_hurt.wav",         // EnemyHurt
    "steam.wav",              // Steam
    "orb.wav",                // Orb
    "chime.wav",              // Chime
    "ui_confirm.wav",         // UiConfirm
    "ui_cancel.wav",          // UiCancel
    "ui_move.wav",            // UiMove
    "ui_open.wav",            // UiOpen
    "ui_close.wav",           // UiClose
    "land.wav",               // Land
    "sfx_step_grass_1.wav",   // StepGrass1
    "sfx_step_grass_2.wav",   // StepGrass2
    "sfx_step_grass_3.wav",   // StepGrass3
    "sfx_step_grass_4.wav",   // StepGrass4
    "sfx_step_stone_1.wav",   // StepStone1
    "sfx_step_stone_2.wav",   // StepStone2
    "sfx_step_stone_3.wav",   // StepStone3
    "sfx_step_wood_1.wav",    // StepWood1
    "sfx_step_wood_2.wav",    // StepWood2
    "sfx_step_wood_3.wav",    // StepWood3
    "sfx_step_water_1.wav",   // StepWater1
    "sfx_step_water_2.wav",   // StepWater2
    "sfx_voice_jump_1.wav",   // VoiceJump1
    "sfx_voice_jump_2.wav",   // VoiceJump2
    "sfx_land.wav",           // LandSoft
    "sfx_whoosh_1.wav",       // Whoosh1
    "sfx_whoosh_2.wav",       // Whoosh2
    "sfx_whoosh_3.wav",       // Whoosh3
    "sfx_splash_1.wav",       // Splash1
    "sfx_splash_2.wav",       // Splash2
    "sfx_splash_3.wav",       // Splash3
    "sfx_steam_sizzle.wav",   // SteamSizzle
    "sfx_wood_break_1.wav",   // WoodBreak1
    "sfx_wood_break_2.wav",   // WoodBreak2
    "sfx_heal_2.wav",         // HealBless
    "sfx_book_open.wav",      // BookOpen
    "sfx_book_close.wav",     // BookClose
    "sfx_paper_1.wav",        // Paper
    "sfx_ui_stamp.wav",       // UiStamp
    "sfx_ui_confirm_2.wav",   // UiConfirm2
    "sfx_wind_chime_1.wav",   // WindChime
    "sfx_levelup_chime.wav",  // LevelUpChime
    "sfx_voice_hurt_1.wav",   // VoiceHurt
};

const char* kSfxNames[kSfxCount] = {
    "CastWind", "CastWater", "CastFire", "Charge", "HitWind", "HitWater", "HitFire", "HitBody",
    "HitHeavy", "ExplosionSmall", "ExplosionLarge", "PlayerHurt", "EnemyHurt", "Steam", "Orb", "Chime",
    "UiConfirm", "UiCancel", "UiMove", "UiOpen", "UiClose", "Land", "StepGrass1", "StepGrass2",
    "StepGrass3", "StepGrass4", "StepStone1", "StepStone2", "StepStone3", "StepWood1", "StepWood2",
    "StepWood3", "StepWater1", "StepWater2", "VoiceJump1", "VoiceJump2", "LandSoft", "Whoosh1", "Whoosh2",
    "Whoosh3", "Splash1", "Splash2", "Splash3", "SteamSizzle", "WoodBreak1", "WoodBreak2", "HealBless",
    "BookOpen", "BookClose", "Paper", "UiStamp", "UiConfirm2", "WindChime", "LevelUpChime", "VoiceHurt",
};

constexpr const char* kAmbStems[7] = {
    "amb_meadow", "amb_night", "amb_wind_high", "amb_river", "amb_rain", "amb_fire", "broom_whoosh_loop",
};
constexpr int kBroomAmbSlot = 6;

struct SfxConfig {
    std::string file;
    float volume = 1.0f;
    int cooldownMs = 50;
    int priority = 3;
    std::string bus = "sfx";
};

bool isFootstepSfx(int idx)
{
    return idx >= static_cast<int>(Sfx::StepGrass1) && idx <= static_cast<int>(Sfx::StepWater2);
}

std::array<SfxConfig, kSfxCount> makeDefaultSfxConfigs()
{
    std::array<SfxConfig, kSfxCount> cfgs{};
    for (int i = 0; i < kSfxCount; ++i) {
        cfgs[static_cast<size_t>(i)].file = kSfxFiles[i];
        const Sfx id = static_cast<Sfx>(i);
        if (isFootstepSfx(i)) cfgs[static_cast<size_t>(i)].cooldownMs = 120;
        if (id == Sfx::VoiceHurt) cfgs[static_cast<size_t>(i)].cooldownMs = 800;
        if (id == Sfx::SteamSizzle || id == Sfx::Steam) cfgs[static_cast<size_t>(i)].cooldownMs = 120;
        if (id == Sfx::UiConfirm || id == Sfx::UiCancel || id == Sfx::UiMove || id == Sfx::UiOpen ||
            id == Sfx::UiClose || id == Sfx::UiStamp || id == Sfx::UiConfirm2)
            cfgs[static_cast<size_t>(i)].cooldownMs = 40;

        int prio = 3;
        if (id == Sfx::VoiceHurt || id == Sfx::PlayerHurt || id == Sfx::UiStamp || id == Sfx::LevelUpChime)
            prio = 5;
        else if (id == Sfx::UiConfirm || id == Sfx::UiCancel || id == Sfx::UiOpen || id == Sfx::UiClose ||
                 id == Sfx::HealBless || id == Sfx::Orb)
            prio = 4;
        else if (isFootstepSfx(i) || id == Sfx::WoodBreak1 || id == Sfx::WoodBreak2 ||
                 id == Sfx::Splash1 || id == Sfx::Splash2 || id == Sfx::Splash3 ||
                 id == Sfx::Whoosh1 || id == Sfx::Whoosh2 || id == Sfx::Whoosh3)
            prio = 2;
        cfgs[static_cast<size_t>(i)].priority = prio;
    }
    return cfgs;
}

void loadSfxConfigOverrides(const std::filesystem::path& dir,
                            std::array<SfxConfig, kSfxCount>& cfgs)
{
    const std::filesystem::path path = dir.parent_path() / L"玩法数据" / L"audio.json";
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) return;
    json::Value root;
    std::string error;
    if (!json::parseFile(path, root, error) || !root.isObject()) return;
    const json::Value* list = root.find("sfx");
    if (!list || !list->isArray()) return;
    for (const json::Value& item : list->array) {
        if (!item.isObject()) continue;
        const json::Value* nameVal = item.find("name");
        if (!nameVal || !nameVal->isString()) continue;
        int idx = -1;
        for (int i = 0; i < kSfxCount; ++i) {
            if (nameVal->string == kSfxNames[i]) {
                idx = i;
                break;
            }
        }
        if (idx < 0) continue;
        SfxConfig& cfg = cfgs[static_cast<size_t>(idx)];
        if (const json::Value* v = item.find("file"); v && v->isString() && !v->string.empty())
            cfg.file = v->string;
        if (const json::Value* v = item.find("volume"); v && v->isNumber())
            cfg.volume = std::clamp(static_cast<float>(v->number), 0.0f, 4.0f);
        if (const json::Value* v = item.find("cooldownMs"); v && v->isNumber())
            cfg.cooldownMs = static_cast<int>(std::clamp(std::llround(v->number), 0LL, 60000LL));
        if (const json::Value* v = item.find("priority"); v && v->isNumber())
            cfg.priority = static_cast<int>(std::clamp(std::llround(v->number), 0LL, 10LL));
        if (const json::Value* v = item.find("bus"); v && v->isString() && !v->string.empty())
            cfg.bus = v->string;
    }
}

// 读取 PCM 16-bit WAV（单声道/立体声均可），转成 22050Hz 单声道样本。
bool loadWavMono(const std::filesystem::path& path, std::vector<int16_t>& out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<char> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (data.size() < 44 || std::memcmp(data.data(), "RIFF", 4) != 0 ||
        std::memcmp(data.data() + 8, "WAVE", 4) != 0)
        return false;
    uint16_t channels = 0, bits = 0, blockAlign = 0;
    uint32_t sampleRate = 0;
    const char* pcm = nullptr;
    size_t pcmBytes = 0;
    size_t off = 12;
    while (off + 8 <= data.size()) {
        const char* id = data.data() + off;
        uint32_t size = 0;
        std::memcpy(&size, data.data() + off + 4, 4);
        const size_t body = off + 8;
        if (body + size > data.size()) break;
        if (std::memcmp(id, "fmt ", 4) == 0 && size >= 16) {
            uint16_t fmtTag = 0;
            std::memcpy(&fmtTag, data.data() + body, 2);
            if (fmtTag != 1) return false;   // 仅 PCM
            std::memcpy(&channels, data.data() + body + 2, 2);
            std::memcpy(&sampleRate, data.data() + body + 4, 4);
            std::memcpy(&blockAlign, data.data() + body + 12, 2);
            std::memcpy(&bits, data.data() + body + 14, 2);
        } else if (std::memcmp(id, "data", 4) == 0) {
            pcm = data.data() + body;
            pcmBytes = size;
        }
        off = body + size + (size & 1u);
    }
    if (!pcm || bits != 16 || channels < 1 || channels > 2 || blockAlign < channels * 2) return false;
    const size_t frames = pcmBytes / blockAlign;
    if (frames == 0) return false;

    std::vector<int16_t> mono(frames);
    for (size_t i = 0; i < frames; ++i) {
        int16_t l = 0;
        std::memcpy(&l, pcm + i * blockAlign, 2);
        if (channels == 2) {
            int16_t r = 0;
            std::memcpy(&r, pcm + i * blockAlign + 2, 2);
            l = static_cast<int16_t>((static_cast<int>(l) + static_cast<int>(r)) / 2);
        }
        mono[i] = l;
    }
    if (sampleRate == static_cast<uint32_t>(kBgmSampleRate)) {
        out = std::move(mono);
        return true;
    }
    // 简单线性重采样到 22050Hz。
    const double ratio = static_cast<double>(sampleRate) / static_cast<double>(kBgmSampleRate);
    const size_t outN = static_cast<size_t>(std::max(1.0, static_cast<double>(frames) / ratio));
    out.resize(outN);
    for (size_t i = 0; i < outN; ++i) {
        const double srcPos = static_cast<double>(i) * ratio;
        const size_t i0 = std::min(static_cast<size_t>(srcPos), frames - 1);
        const size_t i1 = std::min(i0 + 1, frames - 1);
        const double frac = srcPos - static_cast<double>(i0);
        const double s = static_cast<double>(mono[i0]) * (1.0 - frac) + static_cast<double>(mono[i1]) * frac;
        out[i] = static_cast<int16_t>(std::max(-32768.0, std::min(32767.0, s)));
    }
    return !out.empty();
}

constexpr int kMixRate = 22050;
constexpr int kVoices = 10;
constexpr int kBgmBuffers = 8;
constexpr int kBgmChunkFrames = 1536;   // 8 × 1536 / 22050 ≈ 0.56s 缓冲余量
constexpr float kBgmMixGain = 0.34f;    // 配乐相对主音量的增益（低于音效）
constexpr int kAmbBuffers = 8;
constexpr int kAmbChunkFrames = 1536;

} // namespace

void computeAmbienceMix(const AmbienceContext& ctx,
                        std::vector<std::pair<std::string, float>>& outTargets)
{
    outTargets.clear();
    float meadow = 0.0f, night = 0.0f, wind = 0.0f, river = 0.0f, rain = 0.0f, fire = 0.0f, broom = 0.0f;
    if (ctx.outdoor) {
        if (ctx.nightFactor < 0.5f) {
            meadow = 0.55f;
        } else {
            night = 0.55f;
            meadow = 0.15f;
        }
        if (ctx.foggy) wind = std::max(wind, 0.30f);
        if (ctx.playerZ > 45.0f) wind = std::max(wind, 0.45f);
        if (ctx.raining) {
            wind = std::max(wind, 0.30f);
            rain = 0.70f;
        }
    } else {
        wind = 0.18f;
    }
    if (ctx.nearestFireDist < 12.0f)
        fire = std::max(0.0f, (1.0f - ctx.nearestFireDist / 12.0f) * 0.65f);
    if (ctx.nearestWaterDist < 22.0f)
        river = std::max(0.0f, (1.0f - ctx.nearestWaterDist / 22.0f) * 0.5f);
    if (ctx.broomRiding)
        broom = std::clamp(ctx.broomSpeed / 24.0f, 0.0f, 1.0f) * 0.65f;

    const std::pair<const char*, float> entries[7] = {
        {kAmbStems[0], meadow}, {kAmbStems[1], night}, {kAmbStems[2], wind}, {kAmbStems[3], river},
        {kAmbStems[4], rain}, {kAmbStems[5], fire}, {kAmbStems[6], broom},
    };
    for (const auto& e : entries)
        if (e.second > 0.0f) outTargets.emplace_back(e.first, e.second);
}

struct AudioSystem::Impl {
    struct AmbSlot {
        std::vector<int16_t> pcm;
        double pos = 0.0;
        double rate = 1.0;
        float currentGain = 0.0f;
        float targetGain = 0.0f;
        float mixedGain = 0.0f;
        bool active = false;
    };

    std::vector<std::vector<int16_t>> samples;
    std::array<SfxConfig, kSfxCount> sfxCfg{};
    std::array<uint64_t, kSfxCount> lastPlayTick{};
    float master = 0.8f;
    float musicVol = 0.8f;
    float sfxVol = 0.9f;
    float ambVol = 0.7f;
    float ambienceDuck = 1.0f;
    int nextVoice = 0;
    int loaded = 0;
    bool ready = false;

    std::array<AmbSlot, 7> ambSlots{};
    int ambPcmLoaded = 0;
    std::chrono::steady_clock::time_point lastAmbTick{};

    // ---- 程序化配乐 ----
    std::vector<BgmClip> bgmClips;   // 按 BgmTrack 下标（[0] = None 空）
    int bgmLoaded = 0;

    Impl() : sfxCfg(makeDefaultSfxConfigs()) {}

    void smoothAmbienceGains()
    {
        const auto now = std::chrono::steady_clock::now();
        float dt = 1.0f / 60.0f;
        if (lastAmbTick.time_since_epoch().count() != 0)
            dt = std::chrono::duration<float>(now - lastAmbTick).count();
        lastAmbTick = now;
        dt = std::clamp(dt, 0.0f, 0.25f);
        const float step = dt / 2.0f;   // 满幅权重约 2 秒线性逼近
        for (AmbSlot& s : ambSlots) {
            if (s.targetGain > 0.0f) s.active = true;
            const float diff = s.targetGain - s.currentGain;
            if (std::fabs(diff) <= step) s.currentGain = s.targetGain;
            else s.currentGain += (diff > 0.0f ? step : -step);
            if (s.targetGain <= 0.0f && s.currentGain <= 0.0005f) {
                s.currentGain = 0.0f;
                s.active = false;
            }
        }
    }

#ifdef _WIN32
    struct Voice {
        HWAVEOUT hwo = nullptr;
        WAVEHDR hdr{};
        std::vector<int16_t> buf;
        bool prepared = false;
        bool busy = false;
        int priority = 0;
        uint64_t startTick = 0;
        double estDurationMs = 1.0;
    };
    Voice voices[kVoices];
    WAVEFORMATEX fmt{};

    bool voiceDone(Voice& v) const
    {
        return !v.busy || (v.hdr.dwFlags & WHDR_DONE) != 0;
    }
    void recycle(Voice& v)
    {
        if (v.prepared && v.hwo) {
            waveOutUnprepareHeader(v.hwo, &v.hdr, sizeof(WAVEHDR));
            v.prepared = false;
        }
        v.hdr = WAVEHDR{};
        v.busy = false;
    }
    void closeVoices()
    {
        for (Voice& v : voices) {
            if (v.hwo) {
                waveOutReset(v.hwo);
                recycle(v);
                waveOutClose(v.hwo);
                v.hwo = nullptr;
            }
        }
    }

    // 配乐流：单个 waveOut 设备，多缓冲轮转；每缓冲由源码实时混合（支持交叉淡化 / 音量压低）。
    struct BgmStream {
        HWAVEOUT hwo = nullptr;
        WAVEHDR hdr[kBgmBuffers]{};
        std::vector<int16_t> buf[kBgmBuffers];
        bool prepared[kBgmBuffers]{};
        bool queued[kBgmBuffers]{};
        bool started = false;
        int curTrack = 0;
        int prevTrack = 0;
        double curPos = 0.0;
        double prevPos = 0.0;
        float curGain = 0.0f;
        float prevGain = 0.0f;
        float fadeStep = 0.0f;
        float duck = 1.0f;
        float duckTarget = 1.0f;
        float appliedVol = 0.0f;
        bool anyActive = false;
    };
    BgmStream bgm{};

    void resetBgmMix()
    {
        bgm.curTrack = 0;
        bgm.prevTrack = 0;
        bgm.curPos = 0.0;
        bgm.prevPos = 0.0;
        bgm.curGain = 0.0f;
        bgm.prevGain = 0.0f;
        bgm.fadeStep = 0.0f;
        bgm.duck = 1.0f;
        bgm.duckTarget = 1.0f;
        bgm.appliedVol = 0.0f;
    }

    void unprepareBgmBuffers()
    {
        if (!bgm.hwo) return;
        if (bgm.started) {
            waveOutReset(bgm.hwo);
            bgm.started = false;
        }
        for (int i = 0; i < kBgmBuffers; ++i) {
            if (bgm.prepared[i]) waveOutUnprepareHeader(bgm.hwo, &bgm.hdr[i], sizeof(WAVEHDR));
            bgm.hdr[i] = WAVEHDR{};
            bgm.prepared[i] = false;
            bgm.queued[i] = false;
        }
        bgm.anyActive = false;
    }

    void closeBgm()
    {
        if (bgm.hwo) {
            waveOutReset(bgm.hwo);
            for (int i = 0; i < kBgmBuffers; ++i) {
                if (bgm.prepared[i]) waveOutUnprepareHeader(bgm.hwo, &bgm.hdr[i], sizeof(WAVEHDR));
                bgm.hdr[i] = WAVEHDR{};
                bgm.prepared[i] = false;
                bgm.queued[i] = false;
                bgm.buf[i].clear();
            }
            waveOutClose(bgm.hwo);
            bgm.hwo = nullptr;
        }
        bgm.started = false;
        bgm.anyActive = false;
        resetBgmMix();
    }

    bool openBgm()
    {
        if (bgm.hwo) return true;
        if (waveOutOpen(&bgm.hwo, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            bgm.hwo = nullptr;
            return false;
        }
        resetBgmMix();
        bgm.started = false;
        bgm.anyActive = false;
        return true;
    }

    void fillBgmChunk(std::vector<int16_t>& out)
    {
        out.resize(kBgmChunkFrames);
        const float targetVol = master * musicVol * kBgmMixGain;
        for (int i = 0; i < kBgmChunkFrames; ++i) {
            float s = 0.0f;
            if (bgm.prevTrack > 0 && bgm.prevGain > 0.0f) {
                const size_t idx = static_cast<size_t>(bgm.prevTrack);
                if (idx < bgmClips.size() && bgmClips[idx].frames > 0) {
                    const BgmClip& c = bgmClips[idx];
                    int frame = static_cast<int>(bgm.prevPos);
                    if (frame < 0 || frame >= c.frames) frame = 0;
                    s += (static_cast<float>(c.samples[static_cast<size_t>(frame)]) / 32768.0f) * bgm.prevGain;
                    bgm.prevPos += 1.0;
                    if (bgm.prevPos >= static_cast<double>(c.frames))
                        bgm.prevPos -= static_cast<double>(c.frames);
                }
                bgm.prevGain -= bgm.fadeStep;
                if (bgm.prevGain <= 0.0001f) {
                    bgm.prevGain = 0.0f;
                    bgm.prevTrack = 0;
                }
            }
            if (bgm.curTrack > 0) {
                const size_t idx = static_cast<size_t>(bgm.curTrack);
                if (idx < bgmClips.size() && bgmClips[idx].frames > 0) {
                    const BgmClip& c = bgmClips[idx];
                    int frame = static_cast<int>(bgm.curPos);
                    if (frame < 0 || frame >= c.frames) frame = 0;
                    s += (static_cast<float>(c.samples[static_cast<size_t>(frame)]) / 32768.0f) * bgm.curGain;
                    bgm.curPos += 1.0;
                    if (bgm.curPos >= static_cast<double>(c.frames))
                        bgm.curPos -= static_cast<double>(c.frames);
                }
                if (bgm.curGain < 1.0f) {
                    bgm.curGain += bgm.fadeStep;
                    if (bgm.curGain > 1.0f) bgm.curGain = 1.0f;
                }
            }
            bgm.duck += (bgm.duckTarget - bgm.duck) * 0.0025f;
            const float volTarget = targetVol * bgm.duck;
            bgm.appliedVol += (volTarget - bgm.appliedVol) * 0.008f;
            const float v = std::clamp(s * bgm.appliedVol, -1.0f, 1.0f);
            out[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(v * 32767.0f));
        }
    }

    bool writeBgmBuffer(int i)
    {
        if (!bgm.hwo) return false;
        fillBgmChunk(bgm.buf[i]);
        bgm.hdr[i] = WAVEHDR{};
        bgm.hdr[i].lpData = reinterpret_cast<LPSTR>(bgm.buf[i].data());
        bgm.hdr[i].dwBufferLength = static_cast<DWORD>(bgm.buf[i].size() * sizeof(int16_t));
        if (waveOutPrepareHeader(bgm.hwo, &bgm.hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            bgm.prepared[i] = false;
            bgm.queued[i] = false;
            return false;
        }
        bgm.prepared[i] = true;
        if (waveOutWrite(bgm.hwo, &bgm.hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            waveOutUnprepareHeader(bgm.hwo, &bgm.hdr[i], sizeof(WAVEHDR));
            bgm.hdr[i] = WAVEHDR{};
            bgm.prepared[i] = false;
            bgm.queued[i] = false;
            return false;
        }
        bgm.queued[i] = true;
        return true;
    }

    void restartBgmStream()
    {
        if (!bgm.hwo) return;
        unprepareBgmBuffers();
        bool any = false;
        for (int i = 0; i < kBgmBuffers; ++i) any = writeBgmBuffer(i) || any;
        bgm.started = any;
        bgm.anyActive = any;
    }

    void pollBgmStream()
    {
        if (!bgm.hwo || !bgm.started) return;
        for (int i = 0; i < kBgmBuffers; ++i) {
            if (!bgm.queued[i]) {
                if (writeBgmBuffer(i)) bgm.started = true;
                continue;
            }
            if ((bgm.hdr[i].dwFlags & WHDR_DONE) != 0) {
                if (bgm.prepared[i]) {
                    waveOutUnprepareHeader(bgm.hwo, &bgm.hdr[i], sizeof(WAVEHDR));
                    bgm.prepared[i] = false;
                }
                bgm.hdr[i] = WAVEHDR{};
                bgm.queued[i] = false;
                writeBgmBuffer(i);
            }
        }
    }

    // ---- 环境音循环流（独立 waveOut 设备，最多 7 个常驻 PCM 同时混合）----
    struct AmbienceStream {
        HWAVEOUT hwo = nullptr;
        WAVEHDR hdr[kAmbBuffers]{};
        std::vector<int16_t> buf[kAmbBuffers];
        bool prepared[kAmbBuffers]{};
        bool queued[kAmbBuffers]{};
        bool started = false;
    };
    AmbienceStream amb{};

    void closeAmbience()
    {
        if (amb.hwo) {
            waveOutReset(amb.hwo);
            for (int i = 0; i < kAmbBuffers; ++i) {
                if (amb.prepared[i]) waveOutUnprepareHeader(amb.hwo, &amb.hdr[i], sizeof(WAVEHDR));
                amb.hdr[i] = WAVEHDR{};
                amb.prepared[i] = false;
                amb.queued[i] = false;
                amb.buf[i].clear();
            }
            waveOutClose(amb.hwo);
            amb.hwo = nullptr;
        }
        amb.started = false;
    }

    void fillAmbienceChunk(std::vector<int16_t>& out)
    {
        out.assign(kAmbChunkFrames, 0);
        std::vector<float> mixBuf(kAmbChunkFrames, 0.0f);
        for (AmbSlot& s : ambSlots) {
            if (!s.active || s.pcm.empty()) {
                s.mixedGain = 0.0f;
                continue;
            }
            const size_t n = s.pcm.size();
            double pos = s.pos;
            if (pos < 0.0 || pos >= static_cast<double>(n)) pos = std::fmod(std::max(0.0, pos), static_cast<double>(n));
            const float g0 = s.mixedGain;
            const float g1 = s.currentGain;
            for (int i = 0; i < kAmbChunkFrames; ++i) {
                const size_t i0 = static_cast<size_t>(pos);
                size_t i1 = i0 + 1;
                if (i1 >= n) i1 = 0;
                const float frac = static_cast<float>(pos - static_cast<double>(i0));
                const float sample = (static_cast<float>(s.pcm[i0]) * (1.0f - frac) +
                                      static_cast<float>(s.pcm[i1]) * frac) / 32768.0f;
                const float alpha = static_cast<float>(i) / static_cast<float>(kAmbChunkFrames - 1);
                const float g = g0 + (g1 - g0) * alpha;
                mixBuf[static_cast<size_t>(i)] += sample * g;
                pos += s.rate;
                while (pos >= static_cast<double>(n)) pos -= static_cast<double>(n);
            }
            s.pos = pos;
            s.mixedGain = g1;
        }
        const float globalGain = master * ambVol * ambienceDuck;
        for (int i = 0; i < kAmbChunkFrames; ++i) {
            const float v = std::clamp(mixBuf[static_cast<size_t>(i)] * globalGain, -1.0f, 1.0f);
            out[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(v * 32767.0f));
        }
    }

    bool writeAmbienceBuffer(int i)
    {
        if (!amb.hwo) return false;
        fillAmbienceChunk(amb.buf[i]);
        amb.hdr[i] = WAVEHDR{};
        amb.hdr[i].lpData = reinterpret_cast<LPSTR>(amb.buf[i].data());
        amb.hdr[i].dwBufferLength = static_cast<DWORD>(amb.buf[i].size() * sizeof(int16_t));
        if (waveOutPrepareHeader(amb.hwo, &amb.hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            amb.prepared[i] = false;
            amb.queued[i] = false;
            return false;
        }
        amb.prepared[i] = true;
        if (waveOutWrite(amb.hwo, &amb.hdr[i], sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
            waveOutUnprepareHeader(amb.hwo, &amb.hdr[i], sizeof(WAVEHDR));
            amb.hdr[i] = WAVEHDR{};
            amb.prepared[i] = false;
            amb.queued[i] = false;
            return false;
        }
        amb.queued[i] = true;
        return true;
    }

    bool openAmbience()
    {
        if (amb.hwo) return true;
        if (waveOutOpen(&amb.hwo, WAVE_MAPPER, &fmt, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            amb.hwo = nullptr;
            return false;
        }
        for (int i = 0; i < kAmbBuffers; ++i) amb.buf[i].resize(kAmbChunkFrames, 0);
        bool any = false;
        for (int i = 0; i < kAmbBuffers; ++i) any = writeAmbienceBuffer(i) || any;
        amb.started = any;
        return true;
    }

    void pollAmbienceStream()
    {
        if (!amb.hwo || !amb.started) return;
        for (int i = 0; i < kAmbBuffers; ++i) {
            if (!amb.queued[i]) {
                writeAmbienceBuffer(i);
                continue;
            }
            if ((amb.hdr[i].dwFlags & WHDR_DONE) != 0) {
                if (amb.prepared[i]) {
                    waveOutUnprepareHeader(amb.hwo, &amb.hdr[i], sizeof(WAVEHDR));
                    amb.prepared[i] = false;
                }
                amb.hdr[i] = WAVEHDR{};
                amb.queued[i] = false;
                writeAmbienceBuffer(i);
            }
        }
    }
#endif
};

AudioSystem::AudioSystem() : impl_(new Impl()) {}

AudioSystem::~AudioSystem()
{
    shutdown();
}

bool AudioSystem::init(const std::filesystem::path& dir)
{
    shutdown();
    Impl& im = *impl_;
    im.sfxCfg = makeDefaultSfxConfigs();
    loadSfxConfigOverrides(dir, im.sfxCfg);
    im.samples.assign(kSfxCount, {});
    im.loaded = 0;
    for (int i = 0; i < kSfxCount; ++i) {
        std::vector<int16_t> s;
        const std::filesystem::path filePath = dir / std::filesystem::path(im.sfxCfg[static_cast<size_t>(i)].file);
        if (loadWavMono(filePath, s)) {
            im.samples[static_cast<size_t>(i)] = std::move(s);
            ++im.loaded;
        }
    }
    // 环境音 PCM 常驻内存：即使没有可用输出设备也保留解码结果供导演逻辑使用。
    im.ambPcmLoaded = 0;
    for (int j = 0; j < 7; ++j) {
        Impl::AmbSlot& slot = im.ambSlots[static_cast<size_t>(j)];
        const std::filesystem::path p = dir / L"ambience" / (std::string(kAmbStems[j]) + ".wav");
        if (loadWavMono(p, slot.pcm)) ++im.ambPcmLoaded;
    }
    im.lastAmbTick = std::chrono::steady_clock::now();
    if (im.loaded == 0) return false;
#ifdef _WIN32
    im.fmt.wFormatTag = WAVE_FORMAT_PCM;
    im.fmt.nChannels = 1;
    im.fmt.nSamplesPerSec = kMixRate;
    im.fmt.wBitsPerSample = 16;
    im.fmt.nBlockAlign = static_cast<WORD>(im.fmt.nChannels * im.fmt.wBitsPerSample / 8);
    im.fmt.nAvgBytesPerSec = im.fmt.nSamplesPerSec * im.fmt.nBlockAlign;
    im.fmt.cbSize = 0;
    int opened = 0;
    for (int i = 0; i < kVoices; ++i) {
        if (waveOutOpen(&im.voices[i].hwo, WAVE_MAPPER, &im.fmt, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR)
            ++opened;
        else
            im.voices[i].hwo = nullptr;
    }
    im.ready = opened > 0;
    if (!im.ready) {
        im.closeVoices();
        return false;
    }
    im.bgmClips.clear();
    im.bgmLoaded = 0;
    if (im.openBgm()) {
        im.bgmClips = synthesizeBgmLibrary();
        for (const BgmClip& clip : im.bgmClips)
            if (!clip.samples.empty()) ++im.bgmLoaded;
    }
    im.openAmbience();
    return true;
#else
    return false;
#endif
}

void AudioSystem::shutdown()
{
    if (!impl_) return;
    Impl& im = *impl_;
#ifdef _WIN32
    im.closeVoices();
    im.closeBgm();
    im.closeAmbience();
#endif
    im.samples.clear();
    im.loaded = 0;
    im.bgmClips.clear();
    im.bgmLoaded = 0;
    im.ready = false;
    im.lastPlayTick.fill(0);
    for (Impl::AmbSlot& s : im.ambSlots) {
        s.pcm.clear();
        s.pos = 0.0;
        s.rate = 1.0;
        s.currentGain = 0.0f;
        s.targetGain = 0.0f;
        s.mixedGain = 0.0f;
        s.active = false;
    }
    im.ambPcmLoaded = 0;
#ifdef _WIN32
    im.resetBgmMix();
#endif
}

bool AudioSystem::ready() const
{
    return impl_ && impl_->ready;
}

int AudioSystem::loadedCount() const
{
    return impl_ ? impl_->loaded : 0;
}

bool AudioSystem::hasSound(Sfx id) const
{
    const int idx = static_cast<int>(id);
    if (!impl_ || idx < 0 || idx >= kSfxCount) return false;
    const std::size_t slot = static_cast<std::size_t>(idx);
    return slot < impl_->samples.size() && !impl_->samples[slot].empty();
}

void AudioSystem::setMasterVolume(float volume)
{
    if (impl_) impl_->master = std::clamp(volume, 0.0f, 1.0f);
}

float AudioSystem::masterVolume() const
{
    return impl_ ? impl_->master : 0.0f;
}

void AudioSystem::setMusicVolume(float volume)
{
    if (impl_) impl_->musicVol = std::clamp(volume, 0.0f, 1.0f);
}

float AudioSystem::musicVolume() const
{
    return impl_ ? impl_->musicVol : 0.0f;
}

void AudioSystem::setSfxVolume(float volume)
{
    if (impl_) impl_->sfxVol = std::clamp(volume, 0.0f, 1.0f);
}

float AudioSystem::sfxVolume() const
{
    return impl_ ? impl_->sfxVol : 0.0f;
}

void AudioSystem::setAmbienceVolume(float volume)
{
    if (impl_) impl_->ambVol = std::clamp(volume, 0.0f, 1.0f);
}

float AudioSystem::ambienceVolume() const
{
    return impl_ ? impl_->ambVol : 0.0f;
}

void AudioSystem::setAmbienceDuck(float gain)
{
    if (impl_) impl_->ambienceDuck = std::clamp(gain, 0.0f, 1.0f);
}

BusGainSnapshot AudioSystem::debugBusGainSnapshot(float localSfx, float duckMusic, float duckAmb) const
{
    BusGainSnapshot s{};
    if (!impl_) return s;
    s.music = impl_->master * impl_->musicVol * duckMusic;
    s.sfx = impl_->master * impl_->sfxVol * localSfx;
    s.ambience = impl_->master * impl_->ambVol * duckAmb;
    return s;
}

void AudioSystem::play(Sfx id, float volume, float pitch)
{
    if (!impl_) return;
    const int idx = static_cast<int>(id);
    if (idx < 0 || idx >= kSfxCount) return;
#ifdef _WIN32
    Impl& im = *impl_;
    if (!im.ready) return;
    const std::vector<int16_t>& src = im.samples[static_cast<size_t>(idx)];
    if (src.empty()) return;
    const SfxConfig& cfg = im.sfxCfg[static_cast<size_t>(idx)];

    const uint64_t now = static_cast<uint64_t>(GetTickCount64());
    const uint64_t last = im.lastPlayTick[static_cast<size_t>(idx)];
    if (last != 0 && now >= last && (now - last) < static_cast<uint64_t>(std::max(0, cfg.cooldownMs)))
        return;

    float busVol = im.sfxVol;
    if (cfg.bus == "ambience") busVol = im.ambVol;
    else if (cfg.bus == "music") busVol = im.musicVol;
    const float gain = std::clamp(im.master * busVol * volume * cfg.volume, 0.0f, 1.0f);
    if (gain <= 0.001f) return;
    pitch = std::clamp(pitch, 0.5f, 2.0f);

    int voiceIdx = -1;
    for (int k = 0; k < kVoices; ++k) {
        const int vi = (im.nextVoice + k) % kVoices;
        Impl::Voice& v = im.voices[vi];
        if (v.hwo && im.voiceDone(v)) {
            voiceIdx = vi;
            im.nextVoice = (vi + 1) % kVoices;
            break;
        }
    }
    if (voiceIdx < 0) {
        // 无空闲声部：仅在优先级更高，或同优先级且原声部已播放 >60% 时，抢占最低优先级最旧声部。
        int victim = -1;
        for (int vi = 0; vi < kVoices; ++vi) {
            Impl::Voice& v = im.voices[vi];
            if (!v.hwo) continue;
            if (victim < 0 || v.priority < im.voices[victim].priority ||
                (v.priority == im.voices[victim].priority && v.startTick < im.voices[victim].startTick))
                victim = vi;
        }
        if (victim < 0) return;
        Impl::Voice& v = im.voices[victim];
        const uint64_t elapsed = now >= v.startTick ? (now - v.startTick) : 0;
        const bool canPreempt = cfg.priority > v.priority ||
                                (cfg.priority == v.priority &&
                                 static_cast<double>(elapsed) > 0.6 * v.estDurationMs);
        if (!canPreempt) return;
        waveOutReset(v.hwo);
        im.recycle(v);
        voiceIdx = victim;
        im.nextVoice = (victim + 1) % kVoices;
    }

    Impl::Voice* voice = &im.voices[voiceIdx];
    im.recycle(*voice);
    const size_t outN = std::max<size_t>(1, static_cast<size_t>(static_cast<double>(src.size()) / pitch));
    voice->buf.resize(outN);
    const double ratio = static_cast<double>(src.size()) / static_cast<double>(outN);
    for (size_t i = 0; i < outN; ++i) {
        const double pos = static_cast<double>(i) * ratio;
        const size_t i0 = std::min(static_cast<size_t>(pos), src.size() - 1);
        const size_t i1 = std::min(i0 + 1, src.size() - 1);
        const double frac = pos - static_cast<double>(i0);
        const double s = (static_cast<double>(src[i0]) * (1.0 - frac) + static_cast<double>(src[i1]) * frac) * gain;
        voice->buf[i] = static_cast<int16_t>(std::max(-32768.0, std::min(32767.0, s)));
    }
    voice->hdr = WAVEHDR{};
    voice->hdr.lpData = reinterpret_cast<LPSTR>(voice->buf.data());
    voice->hdr.dwBufferLength = static_cast<DWORD>(voice->buf.size() * sizeof(int16_t));
    if (waveOutPrepareHeader(voice->hwo, &voice->hdr, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) return;
    voice->prepared = true;
    voice->busy = true;
    if (waveOutWrite(voice->hwo, &voice->hdr, sizeof(WAVEHDR)) != MMSYSERR_NOERROR) {
        im.recycle(*voice);
        return;
    }
    voice->priority = cfg.priority;
    voice->startTick = now;
    voice->estDurationMs = std::max(1.0, static_cast<double>(outN) * 1000.0 / static_cast<double>(kMixRate));
    im.lastPlayTick[static_cast<size_t>(idx)] = now;
#else
    (void)volume;
    (void)pitch;
#endif
}

void AudioSystem::update()
{
    if (!impl_) return;
    impl_->smoothAmbienceGains();
#ifdef _WIN32
    impl_->pollBgmStream();
    impl_->pollAmbienceStream();
#endif
}

bool AudioSystem::bgmReady() const
{
#ifdef _WIN32
    return impl_ && impl_->bgm.hwo != nullptr && impl_->bgmLoaded > 0;
#else
    return false;
#endif
}

bool AudioSystem::hasBgm(BgmTrack id) const
{
    if (!impl_) return false;
    const int idx = static_cast<int>(id);
    if (idx <= 0 || idx >= static_cast<int>(impl_->bgmClips.size())) return false;
    return !impl_->bgmClips[static_cast<size_t>(idx)].samples.empty();
}

int AudioSystem::bgmLoadedCount() const
{
    return impl_ ? impl_->bgmLoaded : 0;
}

void AudioSystem::playBgm(BgmTrack id, float fadeSeconds)
{
    if (!impl_ || !bgmReady()) return;
    const int idx = static_cast<int>(id);
    if (idx <= 0 || idx >= static_cast<int>(impl_->bgmClips.size())) return;
    if (impl_->bgmClips[static_cast<size_t>(idx)].samples.empty()) return;
#ifdef _WIN32
    Impl& im = *impl_;
    Impl::BgmStream& b = im.bgm;
    if (b.curTrack == idx) return;
    if (b.curTrack != 0) {
        b.prevTrack = b.curTrack;
        b.prevPos = b.curPos;
        b.prevGain = std::min(1.0f, b.prevGain + b.curGain);
    }
    b.curTrack = idx;
    b.curPos = 0.0;
    if (fadeSeconds <= 0.01f) {
        b.prevTrack = 0;
        b.prevGain = 0.0f;
        b.curGain = 1.0f;
        b.fadeStep = 0.0f;
    } else {
        b.curGain = 0.0f;
        b.fadeStep = 1.0f / std::max(1.0f, fadeSeconds * static_cast<float>(kBgmSampleRate));
    }
    im.restartBgmStream();
    std::printf("[audio] bgm -> %s (%s)\n", bgmTrackInfo(id).id, bgmTrackInfo(id).name);
    std::fflush(stdout);
#else
    (void)fadeSeconds;
#endif
}

void AudioSystem::stopBgm(float fadeSeconds)
{
    if (!impl_ || !bgmReady()) return;
#ifdef _WIN32
    Impl& im = *impl_;
    Impl::BgmStream& b = im.bgm;
    if (b.curTrack == 0 && b.prevTrack == 0) return;
    if (b.curTrack != 0) {
        b.prevTrack = b.curTrack;
        b.prevPos = b.curPos;
        b.prevGain = std::min(1.0f, b.prevGain + b.curGain);
        b.curTrack = 0;
        b.curPos = 0.0;
        b.curGain = 0.0f;
    }
    if (fadeSeconds <= 0.01f) {
        b.prevTrack = 0;
        b.prevGain = 0.0f;
        b.fadeStep = 0.0f;
    } else {
        b.fadeStep = 1.0f / std::max(1.0f, fadeSeconds * static_cast<float>(kBgmSampleRate));
    }
    im.restartBgmStream();
#else
    (void)fadeSeconds;
#endif
}

void AudioSystem::setBgmDuck(float gain)
{
    if (!impl_) return;
#ifdef _WIN32
    impl_->bgm.duckTarget = std::clamp(gain, 0.0f, 1.0f);
#else
    (void)gain;
#endif
}

BgmTrack AudioSystem::currentBgm() const
{
#ifdef _WIN32
    if (!impl_) return BgmTrack::None;
    return static_cast<BgmTrack>(impl_->bgm.curTrack);
#else
    return BgmTrack::None;
#endif
}

void AudioSystem::applyAmbienceTargets(const AmbienceContext& ctx)
{
    if (!impl_) return;
    std::vector<std::pair<std::string, float>> targets;
    computeAmbienceMix(ctx, targets);
    std::array<float, 7> bySlot{};
    std::array<bool, 7> present{};
    for (const auto& kv : targets) {
        for (int j = 0; j < 7; ++j) {
            if (kv.first == kAmbStems[j]) {
                bySlot[static_cast<size_t>(j)] = std::clamp(kv.second, 0.0f, 1.0f);
                present[static_cast<size_t>(j)] = true;
                break;
            }
        }
    }
    for (int j = 0; j < 7; ++j) {
        Impl::AmbSlot& s = impl_->ambSlots[static_cast<size_t>(j)];
        s.targetGain = (present[static_cast<size_t>(j)] && !s.pcm.empty())
                           ? bySlot[static_cast<size_t>(j)] : 0.0f;
        if (j == kBroomAmbSlot)
            s.rate = 1.0 + static_cast<double>(std::clamp(ctx.broomSpeed / 24.0f, 0.0f, 1.0f)) * 0.3;
        else
            s.rate = 1.0;
    }
}

bool AudioSystem::ambienceReady() const
{
    if (!impl_) return false;
#ifdef _WIN32
    if (impl_->amb.hwo != nullptr) return true;
#endif
    return impl_->ambPcmLoaded > 0;
}

std::vector<std::pair<std::string, float>> AudioSystem::ambienceDebugGains() const
{
    std::vector<std::pair<std::string, float>> out;
    if (!impl_) return out;
#ifdef _WIN32
    if (!impl_->amb.hwo) return out;
#else
    return out;
#endif
    for (int j = 0; j < 7; ++j) {
        const Impl::AmbSlot& s = impl_->ambSlots[static_cast<size_t>(j)];
        if (s.active || s.targetGain > 0.0f || s.currentGain > 0.0f)
            out.emplace_back(kAmbStems[j], s.currentGain);
    }
    return out;
}

} // namespace game
