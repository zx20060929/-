#include "game/audio.h"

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
    return true;
#else
    return false;
#endif
}

void AudioSystem::shutdown()
{
    if (!impl_) return;
#ifdef _WIN32
    impl_->closeVoices();
#endif
    impl_->samples.clear();
    impl_->loaded = 0;
    impl_->ready = false;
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

} // namespace game
