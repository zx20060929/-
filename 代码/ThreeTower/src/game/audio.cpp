#include "audio.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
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

// 与 scene.cpp 的 kVfxTexFiles 一样，文件名固定（顺序 = Sfx 枚举）。
const char* kSfxFiles[kSfxCount] = {
    "cast_wind.wav",      // CastWind
    "cast_water.wav",     // CastWater
    "cast_fire.wav",      // CastFire
    "charge.wav",         // Charge
    "hit_wind.wav",       // HitWind
    "hit_water.wav",      // HitWater
    "hit_fire.wav",       // HitFire
    "hit_body.wav",       // HitBody
    "hit_heavy.wav",      // HitHeavy
    "explosion_small.wav",// ExplosionSmall
    "explosion_large.wav",// ExplosionLarge
    "player_hurt.wav",    // PlayerHurt
    "enemy_hurt.wav",     // EnemyHurt
    "steam.wav",          // Steam
    "orb.wav",            // Orb
    "chime.wav",          // Chime
    "ui_confirm.wav",     // UiConfirm
    "ui_cancel.wav",      // UiCancel
    "ui_move.wav",        // UiMove
    "ui_open.wav",        // UiOpen
    "ui_close.wav",       // UiClose
    "land.wav",           // Land
};

constexpr int kMixRate = 22050;
constexpr int kVoices = 10;
constexpr int kBgmBuffers = 8;
constexpr int kBgmChunkFrames = 1536;   // 8 × 1536 / 22050 ≈ 0.56s 缓冲余量
constexpr float kBgmMixGain = 0.34f;    // 配乐相对主音量的增益（低于音效）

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
    if (sampleRate == static_cast<uint32_t>(kMixRate)) {
        out = std::move(mono);
        return true;
    }
    // 简单线性重采样到 22050Hz。
    const double ratio = static_cast<double>(sampleRate) / static_cast<double>(kMixRate);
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

} // namespace

struct AudioSystem::Impl {
    std::vector<std::vector<int16_t>> samples;
    float master = 0.8f;
    int nextVoice = 0;
    int loaded = 0;
    bool ready = false;

    // ---- 程序化配乐 ----
    std::vector<BgmClip> bgmClips;   // 按 BgmTrack 下标（[0] = None 空）
    int bgmLoaded = 0;

#ifdef _WIN32
    struct Voice {
        HWAVEOUT hwo = nullptr;
        WAVEHDR hdr{};
        std::vector<int16_t> buf;
        bool prepared = false;
        bool busy = false;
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
        int curTrack = 0;    // BgmTrack 枚举整数值（0 = None）
        int prevTrack = 0;
        double curPos = 0.0;
        double prevPos = 0.0;
        float curGain = 0.0f;
        float prevGain = 0.0f;
        float fadeStep = 0.0f;   // 每采样增益步进
        float duck = 1.0f;       // 当前压低（平滑）
        float duckTarget = 1.0f;
        float appliedVol = 0.0f; // 当前总增益（平滑）
        bool anyActive = false;  // 至少一个缓冲已排队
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
            if (bgm.prepared[i]) {
                waveOutUnprepareHeader(bgm.hwo, &bgm.hdr[i], sizeof(WAVEHDR));
            }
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
        const float targetVol = master * kBgmMixGain;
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

    // 立即按当前混合状态重建队列（切曲 / 停曲 / 从静音启动时保证无陈旧缓冲延迟）。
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
        if (!bgm.hwo) return;
        if (!bgm.started) return;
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
                if (!writeBgmBuffer(i)) {
                    // 失败时留待下一帧重试（queued=false）。
                }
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
    im.samples.assign(kSfxCount, {});
    im.loaded = 0;
    for (int i = 0; i < kSfxCount; ++i) {
        std::vector<int16_t> s;
        if (loadWavMono(dir / kSfxFiles[i], s)) {
            im.samples[static_cast<size_t>(i)] = std::move(s);
            ++im.loaded;
        }
    }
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
    // 程序化配乐：仅在音频设备可用时合成并保留 PCM（约 3.5MB，生成约百毫秒）。
    im.bgmClips.clear();
    im.bgmLoaded = 0;
    if (im.openBgm()) {
        im.bgmClips = synthesizeBgmLibrary();
        for (const BgmClip& clip : im.bgmClips)
            if (!clip.samples.empty()) ++im.bgmLoaded;
    }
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
#endif
    im.samples.clear();
    im.loaded = 0;
    im.bgmClips.clear();
    im.bgmLoaded = 0;
    im.ready = false;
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

void AudioSystem::play(Sfx id, float volume, float pitch)
{
    if (!impl_ || !impl_->ready) return;
    const int idx = static_cast<int>(id);
    if (idx < 0 || idx >= kSfxCount) return;
    const std::vector<int16_t>& src = impl_->samples[static_cast<size_t>(idx)];
    if (src.empty()) return;
    const float gain = std::clamp(impl_->master * volume, 0.0f, 1.0f);
    if (gain <= 0.001f) return;
    pitch = std::clamp(pitch, 0.5f, 2.0f);
#ifdef _WIN32
    Impl& im = *impl_;
    // 找一个空闲声部；全忙时复用轮转的下一个。
    Impl::Voice* voice = nullptr;
    for (int k = 0; k < kVoices; ++k) {
        Impl::Voice& v = im.voices[(im.nextVoice + k) % kVoices];
        if (v.hwo && im.voiceDone(v)) {
            voice = &v;
            im.nextVoice = (im.nextVoice + k + 1) % kVoices;
            break;
        }
    }
    if (!voice) {
        Impl::Voice& v = im.voices[im.nextVoice];
        im.nextVoice = (im.nextVoice + 1) % kVoices;
        if (!v.hwo) return;
        waveOutReset(v.hwo);
        im.recycle(v);
        voice = &v;
    }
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
#else
    (void)volume;
    (void)pitch;
#endif
}

void AudioSystem::update()
{
    if (!impl_) return;
#ifdef _WIN32
    impl_->pollBgmStream();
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
    if (b.curTrack == idx) return;   // 已在播放 / 正在淡入
    if (b.curTrack != 0) {
        // 当前曲目转为淡出源（若前一次交叉淡化尚未结束，合并可闻增益并保留当前进度）。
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

} // namespace game
