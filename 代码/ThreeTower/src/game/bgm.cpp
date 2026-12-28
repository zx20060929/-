#include "bgm.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace game {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;
constexpr int kSinTableSize = 4096;

// 正弦查找表（4096 点线性插值）：把启动时 6 首曲目合成从约 1s 降到百毫秒级。
struct SinTable {
    float data[kSinTableSize + 1]{};
    SinTable()
    {
        for (int i = 0; i <= kSinTableSize; ++i)
            data[i] = static_cast<float>(std::sin(kTwoPi * static_cast<double>(i) /
                                                  static_cast<double>(kSinTableSize)));
    }
};

float fastSin(double phase)
{
    static const SinTable table;
    const double pos = phase * (static_cast<double>(kSinTableSize) / kTwoPi);
    const double ip = std::floor(pos);
    const int i0 = static_cast<int>(ip) & (kSinTableSize - 1);
    const float frac = static_cast<float>(pos - ip);
    const float a = table.data[i0];
    const float b = table.data[i0 + 1];
    return a + (b - a) * frac;
}

enum class Inst {
    Pad,
    Strings,
    Choir,
    Flute,
    Bell,
    Pluck,
    Bass,
    Brass,
    Arp,
    Sine
};

enum class Drum { Kick, Snare, Hat, Shaker, Rim, Tom, Crash };

uint32_t mix32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

// 确定性的 [-1, 1] 噪声（无全局状态，复现结果与调用顺序无关）。
float noiseAt(uint32_t seed, uint32_t i)
{
    const uint32_t h = mix32(seed + i * 0x9e3779b9u);
    return static_cast<float>(h & 0xffffu) / 32767.5f - 1.0f;
}

double midiToHz(int midi)
{
    return 440.0 * std::pow(2.0, static_cast<double>(midi - 69) / 12.0);
}

// 在 7 音音阶上取级数（支持负级数 / 跨八度；degree 为 0 时即 rootMidi）。
int scaleNote(int rootMidi, const int* scale, int scaleSize, int degree)
{
    int oct = degree / scaleSize;
    int idx = degree % scaleSize;
    if (idx < 0) {
        idx += scaleSize;
        --oct;
    }
    return rootMidi + oct * 12 + scale[idx];
}

// 每个音色 / MIDI 音高预计算一周期采样表：合成循环内只做相位累加与线性插值，不再逐采样算 sin/exp。
constexpr int kWaveTableSize = 1024;
struct WaveCache {
    std::array<std::array<float, kWaveTableSize>, 128> table[10];
    WaveCache()
    {
        for (int ti = 0; ti < 10; ++ti) {
            const Inst inst = static_cast<Inst>(ti);
            for (int midi = 0; midi < 128; ++midi) {
                auto& dst = table[ti][midi];
                for (int j = 0; j < kWaveTableSize; ++j) {
                    const double p = kTwoPi * static_cast<double>(j) / static_cast<double>(kWaveTableSize);
                    float s = 0.0f;
                    switch (inst) {
                        case Inst::Pad:
                            s = static_cast<float>(0.50 * fastSin(p) + 0.28 * fastSin(p + 0.6) +
                                                   0.14 * fastSin(2.0 * p + 0.3) + 0.08 * fastSin(3.0 * p + 0.9));
                            break;
                        case Inst::Strings:
                            s = static_cast<float>(0.42 * fastSin(p) + 0.19 * fastSin(2.0 * p + 0.17) +
                                                   0.11 * fastSin(3.0 * p + 0.34) + 0.07 * fastSin(4.0 * p + 0.51) +
                                                   0.05 * fastSin(5.0 * p + 0.68));
                            break;
                        case Inst::Choir:
                            s = static_cast<float>(0.52 * fastSin(p) + 0.22 * fastSin(2.0 * p + 0.5) +
                                                   0.14 * fastSin(3.0 * p + 0.2) + 0.08 * fastSin(4.0 * p + 0.8));
                            break;
                        case Inst::Flute:
                            s = static_cast<float>(0.78 * fastSin(p) + 0.14 * fastSin(2.0 * p) + 0.05 * fastSin(3.0 * p));
                            break;
                        case Inst::Pluck:
                            s = static_cast<float>(0.55 * fastSin(p) + 0.28 * fastSin(2.0 * p) +
                                                   0.15 * fastSin(3.0 * p) + 0.08 * fastSin(4.0 * p));
                            break;
                        case Inst::Bass:
                            s = static_cast<float>(0.70 * fastSin(p) + 0.24 * fastSin(2.0 * p + 0.1) +
                                                   0.08 * fastSin(3.0 * p + 0.2));
                            break;
                        case Inst::Brass:
                            s = static_cast<float>(0.42 * fastSin(p) + 0.22 * fastSin(2.0 * p + 0.12) +
                                                   0.14 * fastSin(3.0 * p + 0.25) + 0.09 * fastSin(4.0 * p + 0.38) +
                                                   0.06 * fastSin(5.0 * p + 0.50) + 0.035 * fastSin(6.0 * p + 0.62) +
                                                   0.02 * fastSin(7.0 * p + 0.74) + 0.012 * fastSin(8.0 * p + 0.86));
                            break;
                        case Inst::Arp:
                            s = static_cast<float>(0.70 * fastSin(p) + 0.16 * fastSin(2.0 * p) + 0.08 * fastSin(3.0 * p));
                            break;
                        case Inst::Sine:
                            s = static_cast<float>(fastSin(p));
                            break;
                        case Inst::Bell:
                            s = 0.0f;   // 非整数泛音直接在 note() 内用正弦表合成
                            break;
                    }
                    dst[static_cast<size_t>(j)] = s;
                }
            }
        }
    }
};

const WaveCache& waveCache()
{
    static const WaveCache cache;
    return cache;
}

inline float waveSample(const std::array<float, kWaveTableSize>& tbl, double phaseCycles)
{
    if (phaseCycles >= 1.0) phaseCycles -= 1.0;
    else if (phaseCycles < 0.0) phaseCycles += 1.0;
    const double pos = phaseCycles * static_cast<double>(kWaveTableSize);
    const int i0 = static_cast<int>(pos);
    const float frac = static_cast<float>(pos - static_cast<double>(i0));
    const float a = tbl[static_cast<size_t>(i0)];
    const float b = tbl[static_cast<size_t>(i0 == kWaveTableSize - 1 ? 0 : i0 + 1)];
    return a + (b - a) * frac;
}

struct TrackBuilder {
    int rate = kBgmSampleRate;
    int bpm = 90;
    double beatSec = 0.6666667;
    int frames = 0;
    std::vector<float> mix;

    TrackBuilder(int bpmIn, int bars, int sampleRate)
        : rate(sampleRate),
          bpm(bpmIn),
          beatSec(60.0 / static_cast<double>(bpmIn)),
          frames(static_cast<int>(std::llround(static_cast<double>(bars) * 4.0 * 60.0 /
                                               static_cast<double>(bpmIn) * sampleRate))),
          mix(static_cast<size_t>(frames), 0.0f)
    {
    }

    int beatFrame(double beat) const
    {
        return static_cast<int>(std::llround(beat * beatSec * static_cast<double>(rate)));
    }

    void addWrap(int frame, float v)
    {
        int idx = frame % frames;
        if (idx < 0) idx += frames;
        mix[static_cast<size_t>(idx)] += v;
    }

    // 单音合成（包络 + 音色），尾音越过循环末端时回绕到开头，保证无缝循环。
    void note(Inst inst, int midi, double beat, double durBeats, float gain)
    {
        const double freq = midiToHz(midi);
        const double durSec = std::max(0.04, durBeats * beatSec);
        const int durFrames = std::max(1, static_cast<int>(std::llround(durSec * rate)));

        double attSec = 0.01;
        double relSec = 0.15;
        switch (inst) {
            case Inst::Pad: attSec = 0.65; relSec = 0.90; break;
            case Inst::Strings: attSec = 0.12; relSec = 0.35; break;
            case Inst::Choir: attSec = 0.38; relSec = 0.70; break;
            case Inst::Flute: attSec = 0.055; relSec = 0.15; break;
            case Inst::Bell: attSec = 0.004; relSec = 0.28; break;
            case Inst::Pluck: attSec = 0.003; relSec = 0.12; break;
            case Inst::Bass: attSec = 0.008; relSec = 0.07; break;
            case Inst::Brass: attSec = 0.022; relSec = 0.14; break;
            case Inst::Arp: attSec = 0.004; relSec = 0.06; break;
            case Inst::Sine: attSec = 0.15; relSec = 0.25; break;
        }
        attSec = std::min(attSec, durSec * 0.45);
        const int attFrames = std::max(1, static_cast<int>(std::llround(attSec * rate)));
        int relFrames = std::max(1, static_cast<int>(std::llround(relSec * rate)));
        relFrames = std::min(relFrames, std::max(1, frames - 1));
        const int totalFrames = std::min(frames, durFrames + relFrames);
        const int start = ((beatFrame(beat) % frames) + frames) % frames;
        const uint32_t seed = mix32(static_cast<uint32_t>(start) * 2654435761u ^
                                    static_cast<uint32_t>(midi) * 40503u ^
                                    static_cast<uint32_t>(inst) * 97u);

        const float invAtt = 1.0f / static_cast<float>(attFrames);
        const float invRel = 1.0f / static_cast<float>(std::max(1, relFrames));
        const double invRate = 1.0 / static_cast<double>(rate);
        const double phaseStep = freq * invRate;
        const auto& tbl = waveCache().table[static_cast<int>(inst)][static_cast<size_t>(std::clamp(midi, 0, 127))];

        // 递归指数衰减（避免逐样本 std::exp）。
        const double expStep1 = std::exp(-(inst == Inst::Pluck ? 2.4 : (inst == Inst::Arp ? 5.5 : 1.8)) * invRate);
        const double expStep2 = std::exp(-2.6 * invRate);
        const double expStep3 = std::exp(-5.0 * invRate);
        double expTerm1 = 1.0;
        double expTerm2 = 1.0;
        double expTerm3 = 1.0;

        // 颤音相位（周期单位），深度按原正弦相位调制近似。
        double vibDepth = 0.0;
        double vibRateHz = 5.0;
        double vibRampStart = 0.15;
        double vibRampLen = 0.25;
        if (inst == Inst::Strings) { vibDepth = 0.45 / kTwoPi; vibRateHz = 5.0; vibRampStart = 0.15; }
        else if (inst == Inst::Choir) { vibDepth = 0.8 / kTwoPi; vibRateHz = 4.6; vibRampStart = 0.20; vibRampLen = 0.30; }
        else if (inst == Inst::Flute) { vibDepth = 0.9 / kTwoPi; vibRateHz = 5.1; vibRampStart = 0.10; }
        else if (inst == Inst::Brass) { vibDepth = 0.6 / kTwoPi; vibRateHz = 5.3; vibRampStart = 0.20; }
        double vibPhase = 0.0;
        const double vibStep = vibRateHz * invRate;

        double phase = 0.0;
        int idx = start;
        for (int i = 0; i < totalFrames; ++i) {
            const double t = static_cast<double>(i) * invRate;
            float env = 1.0f;
            if (i < attFrames) env = static_cast<float>(i) * invAtt;
            if (i >= durFrames)
                env *= std::max(0.0f, 1.0f - static_cast<float>(i - durFrames) * invRel);

            float s = 0.0f;
            if (inst == Inst::Bell) {
                const double p = kTwoPi * freq * t;
                expTerm1 *= expStep1;
                expTerm2 *= expStep2;
                expTerm3 *= expStep3;
                const double decay = 0.35 + 0.65 * expTerm1;
                s = static_cast<float>((0.70 * fastSin(p) + 0.25 * fastSin(2.76 * p) * expTerm2 +
                                        0.12 * fastSin(5.4 * p) * expTerm3) * decay);
            } else {
                double modPhase = phase;
                if (vibDepth > 0.0) {
                    const double ramp = t < vibRampStart ? 0.0 : std::min(1.0, (t - vibRampStart) / vibRampLen);
                    if (ramp > 0.0) modPhase += vibDepth * ramp * fastSin(kTwoPi * vibPhase);
                    vibPhase += vibStep;
                    if (vibPhase >= 1.0) vibPhase -= 1.0;
                }
                s = waveSample(tbl, modPhase);
                if (inst == Inst::Flute) {
                    const float breath = noiseAt(seed, static_cast<uint32_t>(i)) * 0.05f;
                    s += breath;
                } else if (inst == Inst::Pluck) {
                    expTerm1 *= expStep1;
                    s *= static_cast<float>(0.4 + 0.6 * expTerm1);
                } else if (inst == Inst::Arp) {
                    expTerm1 *= expStep1;
                    s *= static_cast<float>(0.35 + 0.65 * expTerm1);
                }
            }
            mix[static_cast<size_t>(idx)] += s * env * gain;
            phase += phaseStep;
            if (phase >= 1.0) phase -= 1.0;
            if (++idx == frames) idx = 0;
        }
    }

    void drum(Drum d, double beat, float gain)
    {
        const int start = ((beatFrame(beat) % frames) + frames) % frames;
        double durSec = 0.3;
        switch (d) {
            case Drum::Kick: durSec = 0.36; break;
            case Drum::Snare: durSec = 0.26; break;
            case Drum::Hat: durSec = 0.09; break;
            case Drum::Shaker: durSec = 0.10; break;
            case Drum::Rim: durSec = 0.06; break;
            case Drum::Tom: durSec = 0.45; break;
            case Drum::Crash: durSec = 2.4; break;
        }
        const int n = std::min(frames, std::max(1, static_cast<int>(std::llround(durSec * rate))));
        const uint32_t seed = mix32(static_cast<uint32_t>(start) * 2246822519u ^
                                    static_cast<uint32_t>(d) * 3266489917u);
        int idx = start;
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(rate);
            const float fade = (i > n - 120)
                                   ? static_cast<float>(n - i) / static_cast<float>(std::min(120, n))
                                   : 1.0f;
            const float nz = noiseAt(seed, static_cast<uint32_t>(i));
            const float nzPrev = i > 0 ? noiseAt(seed, static_cast<uint32_t>(i - 1)) : 0.0f;
            float v = 0.0f;
            switch (d) {
                case Drum::Kick: {
                    constexpr double f0 = 44.0, sweep = 95.0, k = 32.0;
                    const double ph = kTwoPi * (f0 * t + (sweep / k) * (1.0 - std::exp(-k * t)));
                    v = static_cast<float>(fastSin(ph) * std::exp(-t * 11.5) +
                                           0.05 * nz * std::exp(-t * 80.0));
                    break;
                }
                case Drum::Snare: {
                    const float hp = (nz - nzPrev) * 0.55f;
                    const double body = 0.35 * fastSin(kTwoPi * 185.0 * t) * std::exp(-t * 26.0);
                    v = static_cast<float>(hp * std::exp(-t * 20.0) * 0.75 + body);
                    break;
                }
                case Drum::Hat: {
                    const float hp = (nz - nzPrev) * 0.5f;
                    v = static_cast<float>(hp * std::exp(-t * 75.0) * 0.75);
                    break;
                }
                case Drum::Shaker: {
                    const float prev2 = i > 1 ? noiseAt(seed, static_cast<uint32_t>(i - 2)) : 0.0f;
                    const float band = (nz - prev2) * 0.25f;
                    const double env = std::min(1.0, t / 0.012) * std::exp(-t * 38.0);
                    v = static_cast<float>(band * env * 1.5);
                    break;
                }
                case Drum::Rim: {
                    v = static_cast<float>(nz * std::exp(-t * 120.0) * 0.35 +
                                           fastSin(kTwoPi * 1450.0 * t) * std::exp(-t * 95.0) * 0.4);
                    break;
                }
                case Drum::Tom: {
                    constexpr double f0 = 78.0, sweep = 100.0, k = 24.0;
                    const double ph = kTwoPi * (f0 * t + (sweep / k) * (1.0 - std::exp(-k * t)));
                    v = static_cast<float>(fastSin(ph) * std::exp(-t * 9.0));
                    break;
                }
                case Drum::Crash: {
                    const double env = std::exp(-t * 2.2) * std::min(1.0, t / 0.005);
                    const double metal = 0.25 * (fastSin(kTwoPi * 3120.0 * t) +
                                                 0.8 * fastSin(kTwoPi * 4470.0 * t) +
                                                 0.6 * fastSin(kTwoPi * 5890.0 * t));
                    v = static_cast<float>(((nz - nzPrev * 0.6f) * 0.45 + metal) * env);
                    break;
                }
            }
            mix[static_cast<size_t>(idx)] += v * fade * gain;
            if (++idx == frames) idx = 0;
        }
    }

    BgmClip finish()
    {
        double mean = 0.0;
        for (float v : mix) mean += static_cast<double>(v);
        mean /= static_cast<double>(std::max(1, frames));
        float peak = 0.0f;
        for (float& v : mix) {
            v = static_cast<float>(v - mean);
            peak = std::max(peak, std::fabs(v));
        }
        const float scale = peak > 1.0e-6f ? 0.84f / peak : 0.0f;
        BgmClip clip;
        clip.sampleRate = rate;
        clip.frames = frames;
        clip.samples.resize(static_cast<size_t>(frames));
        for (int i = 0; i < frames; ++i) {
            float v = std::clamp(mix[static_cast<size_t>(i)] * scale, -0.999f, 0.999f);
            clip.samples[static_cast<size_t>(i)] = static_cast<int16_t>(std::lround(v * 32767.0f));
        }
        return clip;
    }
};

void addTriad(TrackBuilder& b, Inst inst, int padBase, const int* scale, int degRoot, double beat,
              double durBeats, float gain)
{
    for (int k = 0; k < 3; ++k)
        b.note(inst, scaleNote(padBase, scale, 7, degRoot + k * 2), beat, durBeats, gain);
}

// 四段式主题展开：A（原形）→ A'（局部加花/高八度铃音）→ B（动机片段对调与音程倒影）→ A''（回归与点缀）。
// 只重排原动机在小节内的位置与装饰，不改变原有调式、主音色与核心旋律走向。
template <typename NoteT>
void addVariedMelody(TrackBuilder& b, Inst inst, int melodyBase, const int* scale,
                     const NoteT* notes, size_t count, int totalBars, int motifBars)
{
    for (int bar = 0; bar < totalBars; ++bar) {
        const int section = std::min(3, (bar * 4) / std::max(1, totalBars));
        int srcBar = bar % motifBars;
        if (section == 2) srcBar = (bar + motifBars / 2) % motifBars;
        const double barBeat = static_cast<double>(bar) * 4.0;
        for (size_t j = 0; j < count; ++j) {
            const auto& n = notes[j];
            if (static_cast<int>(n.beat / 4.0) != srcBar) continue;
            const double localBeat = n.beat - static_cast<double>(srcBar) * 4.0;
            int deg = n.deg;
            double dur = n.dur;
            float gain = n.gain;
            if (section == 1) {
                if (j % 3 == 1) deg += 1;
                gain *= 1.03f;
            } else if (section == 2) {
                const int shift = (j % 3 == 0) ? 2 : ((j % 3 == 1) ? -2 : 1);
                deg = n.deg + shift;
                dur = std::min(dur, (j % 2) ? 1.0 : 1.5);
                gain *= 0.96f;
            } else if (section == 3) {
                if (j % 5 == 0) deg += 7;
                gain *= 1.05f;
            }
            const double beat = barBeat + localBeat;
            b.note(inst, scaleNote(melodyBase, scale, 7, deg), beat, dur * 0.96, gain);
            if (section == 1 && (j % 4 == 0))
                b.note(Inst::Bell, scaleNote(melodyBase + 12, scale, 7, deg), beat + 0.5, 0.4, gain * 0.30f);
            if (section == 2 && (j % 3 == 0))
                b.note(Inst::Strings, scaleNote(melodyBase - 12, scale, 7, deg), beat, dur * 0.9, gain * 0.38f);
        }
    }
}

// 1) 标题 / 开场：雾中三塔 —— D 自然小调，72 BPM，8 小节；竖琴钟音 + 长笛主题。
BgmClip composeTitle()
{
    const int scale[7] = {0, 2, 3, 5, 7, 8, 10};
    const int prog[8] = {0, 5, 2, 6, 0, 5, 3, 4};
    const int padBase = 50;      // D3
    const int bassBase = 38;     // D2
    const int bellBase = 74;     // D5
    const int melodyBase = 62;   // D4
    constexpr int kBars = 14;
    TrackBuilder b(72, kBars, kBgmSampleRate);

    for (int bar = 0; bar < kBars; ++bar) {
        const double beat = bar * 4.0;
        const int chord = prog[bar % 8];
        addTriad(b, Inst::Pad, padBase, scale, chord, beat, 4.0, 0.115f);
        b.note(Inst::Pad, scaleNote(padBase, scale, 7, chord + 7), beat, 4.0, 0.042f);
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord), beat, 2.4, 0.24f);
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord + 4), beat + 2.5, 1.3, 0.14f);

        static const int arp[8] = {4, 2, 0, 2, 4, 6, 4, 2};
        for (int s = 0; s < 8; ++s) {
            if ((bar % 2) && (s == 1 || s == 5)) continue;
            b.note(Inst::Bell, scaleNote(bellBase, scale, 7, chord + arp[s]), beat + s * 0.5, 0.55,
                   0.072f);
        }
    }

    struct Note {
        double beat;
        int deg;
        double dur;
        float gain;
    };
    static const Note melody[] = {
        {0.0, 4, 2.0, 0.140f},  {2.0, 2, 1.0, 0.125f},  {3.0, 1, 1.0, 0.115f},
        {4.0, 5, 1.5, 0.140f},  {5.5, 4, 0.5, 0.120f},  {6.0, 2, 2.0, 0.125f},
        {8.0, 2, 1.0, 0.120f},  {9.0, 4, 1.0, 0.130f},  {10.0, 6, 2.0, 0.145f},
        {12.0, 6, 1.0, 0.135f}, {13.0, 5, 1.0, 0.125f}, {14.0, 4, 2.0, 0.125f},
        {16.0, 4, 2.0, 0.145f}, {18.0, 2, 1.0, 0.120f}, {19.0, 1, 1.0, 0.115f},
        {20.0, 5, 1.0, 0.135f}, {21.0, 6, 1.0, 0.130f}, {22.0, 7, 1.0, 0.140f},
        {23.0, 4, 1.0, 0.120f}, {24.0, 3, 1.0, 0.120f}, {25.0, 5, 1.0, 0.130f},
        {26.0, 4, 1.0, 0.120f}, {27.0, 2, 1.0, 0.115f}, {28.0, 4, 2.0, 0.140f},
        {30.0, 6, 1.0, 0.120f}, {31.0, 4, 1.0, 0.110f},
    };
    addVariedMelody(b, Inst::Flute, melodyBase, scale, melody, sizeof(melody) / sizeof(melody[0]), kBars, 8);
    return b.finish();
}

// 2) 外景探索：麦溪晨风 —— G 大调，100 BPM，8 小节；拨弦琶音 + 长笛田园主题。
BgmClip composeOverworld()
{
    const int scale[7] = {0, 2, 4, 5, 7, 9, 11};
    const int prog[8] = {0, 4, 5, 3, 0, 4, 3, 4};
    const int padBase = 55;     // G3
    const int bassBase = 43;    // G2
    const int arpBase = 67;     // G4
    const int melodyBase = 67;  // G4
    constexpr int kBars = 19;
    TrackBuilder b(100, kBars, kBgmSampleRate);

    for (int bar = 0; bar < kBars; ++bar) {
        const double beat = bar * 4.0;
        const int chord = prog[bar % 8];
        addTriad(b, Inst::Pad, padBase, scale, chord, beat, 4.0, 0.095f);
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord), beat, 1.2, 0.22f);
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord), beat + 2.0, 0.9, 0.16f);
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord + 4), beat + 3.5, 0.45, 0.12f);

        static const int arp[8] = {0, 2, 4, 2, 0, 2, 4, 6};
        static const int arpVar[8] = {0, 4, 2, 4, 5, 4, 2, 4};
        const int* pat = (bar / 4 % 4 == 2) ? arpVar : arp;
        for (int s = 0; s < 8; ++s)
            b.note(Inst::Pluck, scaleNote(arpBase, scale, 7, chord + pat[s]), beat + s * 0.5, 0.42,
                   0.100f);

        b.drum(Drum::Kick, beat, 0.15f);
        b.drum(Drum::Kick, beat + 2.0, 0.10f);
        for (int s = 0; s < 8; ++s)
            b.drum(Drum::Shaker, beat + s * 0.5, (s % 2) ? 0.032f : 0.048f);
    }

    struct Note {
        double beat;
        int deg;
        double dur;
        float gain;
    };
    static const Note melody[] = {
        {0.0, 4, 1.0, 0.140f},  {1.0, 2, 1.0, 0.130f},  {2.0, 0, 1.5, 0.140f},  {3.5, 1, 0.5, 0.120f},
        {4.0, 3, 1.0, 0.135f},  {5.0, 4, 2.0, 0.150f},  {7.0, 2, 1.0, 0.125f},
        {8.0, 5, 1.0, 0.145f},  {9.0, 4, 1.0, 0.135f},  {10.0, 2, 1.5, 0.130f}, {11.5, 1, 0.5, 0.120f},
        {12.0, 3, 1.0, 0.135f}, {13.0, 4, 1.0, 0.140f}, {14.0, 2, 2.0, 0.130f},
        {16.0, 0, 0.5, 0.125f}, {16.5, 2, 0.5, 0.125f}, {17.0, 4, 1.0, 0.140f}, {18.0, 6, 1.0, 0.150f},
        {19.0, 4, 1.0, 0.130f}, {20.0, 5, 1.0, 0.145f}, {21.0, 4, 1.0, 0.135f}, {22.0, 2, 1.0, 0.130f},
        {23.0, 1, 1.0, 0.120f}, {24.0, 2, 1.0, 0.130f}, {25.0, 3, 1.0, 0.135f}, {26.0, 4, 2.0, 0.145f},
        {28.0, 4, 1.5, 0.145f}, {29.5, 2, 0.5, 0.125f}, {30.0, 1, 1.0, 0.125f}, {31.0, 2, 0.75, 0.120f},
    };
    addVariedMelody(b, Inst::Flute, melodyBase, scale, melody, sizeof(melody) / sizeof(melody[0]), kBars, 8);
    return b.finish();
}

// 3) 室内遗迹：尘封回廊 —— A 自然小调，84 BPM，8 小节；低音持续音 + 玻璃钟音 + 空灵长笛。
BgmClip composeRuins()
{
    const int scale[7] = {0, 2, 3, 5, 7, 8, 10};
    const int prog[8] = {0, 5, 3, 4, 0, 2, 3, 4};
    const int padBase = 57;     // A3
    const int droneBase = 45;   // A2
    const int bassBase = 45;    // A2
    const int bellBase = 69;    // A4
    const int melodyBase = 69;  // A4
    constexpr int kBars = 16;
    TrackBuilder b(84, kBars, kBgmSampleRate);

    for (int bar = 0; bar < kBars; ++bar) {
        const double beat = bar * 4.0;
        const int chord = prog[bar % 8];
        addTriad(b, Inst::Pad, padBase, scale, chord, beat, 4.0, 0.085f);
        b.note(Inst::Sine, scaleNote(droneBase, scale, 7, chord), beat, 4.0, 0.105f);
        b.note(Inst::Choir, scaleNote(padBase + 12, scale, 7, chord + 4), beat, 4.0, 0.038f);
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord), beat, 2.0, 0.17f);
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord + 4), beat + 2.5, 1.1, 0.09f);

        static const int patA[4] = {4, 2, 4, 7};
        static const int patB[4] = {0, 4, 2, 4};
        const int* pat = (bar % 2) ? patB : patA;
        const double times[4] = {0.5, 1.5, 2.5, 3.25};
        for (int s = 0; s < 4; ++s)
            b.note(Inst::Bell, scaleNote(bellBase, scale, 7, chord + pat[s]), beat + times[s], 0.8,
                   0.062f);
        if (bar % 2 == 0) b.drum(Drum::Tom, beat, 0.075f);
        b.drum(Drum::Rim, beat + 1.5, 0.035f);
        b.drum(Drum::Rim, beat + 3.0, 0.030f);
    }

    struct Note {
        double beat;
        int deg;
        double dur;
        float gain;
    };
    static const Note melody[] = {
        {0.0, 4, 1.5, 0.105f},  {1.5, 2, 1.0, 0.095f},  {2.5, 1, 1.5, 0.095f},
        {4.0, 5, 2.0, 0.110f},  {6.0, 4, 1.0, 0.095f},  {7.0, 2, 1.0, 0.090f},
        {8.0, 3, 1.5, 0.100f},  {9.5, 5, 1.5, 0.110f},  {11.0, 4, 1.0, 0.095f},
        {12.0, 4, 2.0, 0.105f}, {14.0, 2, 1.0, 0.090f}, {15.0, 1, 1.0, 0.090f},
        {16.0, 4, 1.0, 0.100f}, {17.0, 2, 1.0, 0.095f}, {18.0, 0, 2.0, 0.090f},
        {20.0, 2, 2.0, 0.100f}, {22.0, 4, 1.0, 0.105f}, {23.0, 6, 1.0, 0.110f},
        {24.0, 3, 1.5, 0.100f}, {25.5, 2, 0.5, 0.090f}, {26.0, 0, 2.0, 0.100f},
        {28.0, 1, 1.0, 0.090f}, {29.0, 3, 1.0, 0.095f}, {30.0, 4, 1.5, 0.105f}, {31.5, 1, 0.5, 0.090f},
    };
    addVariedMelody(b, Inst::Flute, melodyBase, scale, melody, sizeof(melody) / sizeof(melody[0]), kBars, 8);
    return b.finish();
}

// 4) 杂兵遭遇战：蚀影来袭 —— E 自然小调，126 BPM，8 小节；驱动贝斯 + 弦乐固定音型 + 铜管主题。
BgmClip composeCombat()
{
    const int scale[7] = {0, 2, 3, 5, 7, 8, 10};
    const int prog[8] = {0, 5, 6, 4, 0, 5, 2, 4};
    const int padBase = 52;     // E3
    const int bassBase = 40;    // E2
    const int arpBase = 64;     // E4
    const int leadBase = 64;    // E4
    constexpr int kBars = 24;
    TrackBuilder b(126, kBars, kBgmSampleRate);

    for (int bar = 0; bar < kBars; ++bar) {
        const double beat = bar * 4.0;
        const int chord = prog[bar % 8];
        addTriad(b, Inst::Strings, padBase, scale, chord, beat, 4.0, 0.060f);
        b.note(Inst::Brass, scaleNote(padBase, scale, 7, chord), beat, 0.35, 0.070f);
        b.note(Inst::Brass, scaleNote(padBase, scale, 7, chord), beat + 2.5, 0.30, 0.055f);

        static const int bassPat[8] = {0, 0, 4, 0, 0, 0, 4, 7};
        for (int s = 0; s < 8; ++s) {
            b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord + bassPat[s]), beat + s * 0.5,
                   0.42, (s % 2) ? 0.135f : 0.185f);
        }
        static const int arpPat[8] = {0, 4, 2, 4, 0, 4, 2, 6};
        for (int s = 0; s < 8; ++s) {
            b.note(Inst::Arp, scaleNote(arpBase, scale, 7, chord + arpPat[s]), beat + s * 0.5, 0.22,
                   0.066f);
        }

        b.drum(Drum::Kick, beat, 0.27f);
        b.drum(Drum::Kick, beat + 2.0, 0.21f);
        if (bar % 2) b.drum(Drum::Kick, beat + 3.5, 0.12f);
        b.drum(Drum::Snare, beat + 1.0, 0.145f);
        b.drum(Drum::Snare, beat + 3.0, 0.155f);
        for (int s = 0; s < 8; ++s)
            b.drum(Drum::Hat, beat + s * 0.5, (s % 2) ? 0.034f : 0.050f);
        if (bar % 8 == 0 || bar % 8 == 4) b.drum(Drum::Crash, beat, 0.075f);
        if (bar % 4 == 3) b.drum(Drum::Tom, beat + 3.5, 0.13f);
    }

    struct Note {
        double beat;
        int deg;
        double dur;
        float gain;
    };
    static const Note melody[] = {
        {0.0, 0, 0.5, 0.110f},  {0.5, 0, 0.5, 0.105f},  {1.0, 2, 0.5, 0.115f},  {1.5, 3, 1.0, 0.120f},
        {2.5, 4, 1.5, 0.125f},  {4.0, 5, 1.0, 0.125f},  {5.0, 4, 0.5, 0.110f},  {5.5, 2, 0.5, 0.110f},
        {6.0, 0, 2.0, 0.110f},  {8.0, 6, 1.0, 0.130f},  {9.0, 5, 0.5, 0.115f},  {9.5, 4, 0.5, 0.115f},
        {10.0, 2, 1.0, 0.115f}, {11.0, 3, 1.0, 0.120f}, {12.0, 4, 1.5, 0.125f}, {13.5, 2, 0.5, 0.110f},
        {14.0, 1, 1.0, 0.110f}, {15.0, 0, 1.0, 0.110f}, {16.0, 0, 0.5, 0.110f}, {16.5, 0, 0.5, 0.105f},
        {17.0, 2, 0.5, 0.115f}, {17.5, 3, 1.0, 0.115f}, {18.5, 4, 1.5, 0.125f}, {20.0, 5, 1.5, 0.130f},
        {21.5, 4, 0.5, 0.110f}, {22.0, 2, 1.0, 0.115f}, {23.0, 0, 1.0, 0.110f}, {24.0, 2, 1.0, 0.120f},
        {25.0, 4, 1.0, 0.125f}, {26.0, 6, 2.0, 0.135f}, {28.0, 4, 1.0, 0.120f}, {29.0, 3, 1.0, 0.120f},
        {30.0, 1, 1.0, 0.125f}, {31.0, 0, 1.0, 0.125f},
    };
    addVariedMelody(b, Inst::Brass, leadBase, scale, melody, sizeof(melody) / sizeof(melody[0]), kBars, 8);
    return b.finish();
}

// 5) Boss 战：塔心守卫 —— D 和声小调（升七级），142 BPM，12 小节；十六分固定音型 + 铜管主题 + 强鼓组。
BgmClip composeBoss()
{
    const int scale[7] = {0, 2, 3, 5, 7, 8, 11};
    const int prog[12] = {0, 5, 3, 4, 0, 2, 5, 4, 0, 5, 3, 4};
    const int padBase = 50;      // D3
    const int bassBase = 38;     // D2
    const int ostBase = 62;      // D4
    const int leadBase = 62;     // D4
    constexpr int kBars = 28;
    TrackBuilder b(142, kBars, kBgmSampleRate);

    for (int bar = 0; bar < kBars; ++bar) {
        const double beat = bar * 4.0;
        const int chord = prog[bar % 12];
        addTriad(b, Inst::Pad, padBase, scale, chord, beat, 4.0, 0.060f);
        addTriad(b, Inst::Choir, padBase + 12, scale, chord, beat, 4.0, 0.038f);
        for (int k = 0; k < 3; ++k)
            b.note(Inst::Brass, scaleNote(padBase + 12, scale, 7, chord + k * 2), beat, 0.45, 0.045f);

        static const int bassPat[8] = {0, 0, 4, 0, 0, 0, 4, 7};
        for (int s = 0; s < 8; ++s) {
            b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord + bassPat[s]), beat + s * 0.5,
                   0.28, (s % 2) ? 0.135f : 0.190f);
        }
        static const int ostPat[4] = {0, 4, 2, 4};
        for (int s = 0; s < 16; ++s) {
            b.note(Inst::Arp, scaleNote(ostBase, scale, 7, chord + ostPat[s & 3]), beat + s * 0.25,
                   0.22, 0.050f);
        }

        b.drum(Drum::Kick, beat, 0.28f);
        b.drum(Drum::Kick, beat + 0.75, 0.14f);
        b.drum(Drum::Kick, beat + 2.0, 0.24f);
        b.drum(Drum::Kick, beat + 2.75, 0.13f);
        if (bar % 2 == 0) b.drum(Drum::Kick, beat + 3.5, 0.15f);
        b.drum(Drum::Snare, beat + 1.0, 0.155f);
        b.drum(Drum::Snare, beat + 3.0, 0.165f);
        for (int s = 0; s < 16; ++s)
            b.drum(Drum::Hat, beat + s * 0.25, (s % 4 == 2) ? 0.042f : ((s % 2) ? 0.020f : 0.030f));
        if (bar == 0 || bar == 4 || bar == 8) b.drum(Drum::Crash, beat, 0.085f);
        if (bar % 4 == 3) {
            b.drum(Drum::Tom, beat + 2.5, 0.16f);
            b.drum(Drum::Tom, beat + 2.75, 0.14f);
            b.drum(Drum::Tom, beat + 3.0, 0.17f);
            b.drum(Drum::Tom, beat + 3.25, 0.15f);
            b.drum(Drum::Tom, beat + 3.5, 0.18f);
            b.drum(Drum::Tom, beat + 3.75, 0.19f);
        }
    }

    struct Note {
        double beat;
        int deg;
        double dur;
        float gain;
    };
    static const Note melody[] = {
        {0.0, 0, 0.5, 0.105f},  {0.5, 1, 0.5, 0.100f},  {1.0, 2, 0.5, 0.110f},  {1.5, 4, 1.5, 0.120f},
        {3.0, 3, 0.5, 0.105f},  {3.5, 2, 0.5, 0.100f},  {4.0, 5, 1.0, 0.120f},  {5.0, 4, 0.5, 0.105f},
        {5.5, 3, 0.5, 0.105f},  {6.0, 2, 1.0, 0.105f},  {7.0, 0, 1.0, 0.105f},  {8.0, 3, 0.5, 0.100f},
        {8.5, 5, 0.5, 0.105f},  {9.0, 4, 0.5, 0.110f},  {9.5, 2, 0.5, 0.105f},  {10.0, 3, 2.0, 0.105f},
        {12.0, 4, 0.5, 0.115f}, {12.5, 6, 0.5, 0.120f}, {13.0, 4, 0.5, 0.110f}, {13.5, 3, 0.5, 0.105f},
        {14.0, 4, 2.0, 0.115f}, {16.0, 0, 0.5, 0.105f}, {16.5, 1, 0.5, 0.100f}, {17.0, 2, 0.5, 0.110f},
        {17.5, 4, 1.0, 0.115f}, {18.5, 4, 1.5, 0.115f}, {20.0, 2, 0.5, 0.105f}, {20.5, 4, 0.5, 0.110f},
        {21.0, 2, 0.5, 0.105f}, {21.5, 4, 0.5, 0.110f}, {22.0, 4, 1.0, 0.115f}, {23.0, 2, 1.0, 0.105f},
        {24.0, 5, 1.5, 0.120f}, {25.5, 4, 0.5, 0.105f}, {26.0, 5, 0.5, 0.110f}, {26.5, 4, 0.5, 0.105f},
        {27.0, 2, 1.0, 0.105f}, {28.0, 4, 0.5, 0.115f}, {28.5, 6, 0.5, 0.125f}, {29.0, 6, 1.0, 0.125f},
        {30.0, 4, 0.5, 0.110f}, {30.5, 1, 0.5, 0.105f}, {31.0, 0, 1.0, 0.105f}, {32.0, 7, 0.5, 0.115f},
        {32.5, 8, 0.5, 0.110f}, {33.0, 9, 0.5, 0.120f}, {33.5, 11, 1.5, 0.125f}, {35.0, 10, 0.5, 0.110f},
        {35.5, 9, 0.5, 0.105f}, {36.0, 5, 1.5, 0.120f}, {37.5, 7, 0.5, 0.110f}, {38.0, 9, 1.0, 0.115f},
        {39.0, 7, 1.0, 0.105f}, {40.0, 10, 1.0, 0.120f}, {41.0, 9, 0.5, 0.110f}, {41.5, 7, 0.5, 0.105f},
        {42.0, 10, 1.0, 0.115f}, {43.0, 9, 1.0, 0.110f}, {44.0, 4, 1.0, 0.115f}, {45.0, 6, 0.5, 0.120f},
        {45.5, 7, 0.5, 0.115f}, {46.0, 6, 1.5, 0.120f}, {47.5, 4, 0.5, 0.105f},
    };
    addVariedMelody(b, Inst::Brass, leadBase, scale, melody, sizeof(melody) / sizeof(melody[0]), kBars, 12);
    return b.finish();
}

// 6) 终章 / 通关：三塔重明 —— C 大调，88 BPM，8 小节；竖琴 + 弦乐 + 合唱 + 长笛。
BgmClip composeEnding()
{
    const int scale[7] = {0, 2, 4, 5, 7, 9, 11};
    const int prog[8] = {0, 3, 5, 4, 0, 4, 3, 4};
    const int padBase = 48;      // C3
    const int bassBase = 36;     // C2
    const int arpBase = 60;      // C4
    const int bellBase = 72;     // C5
    const int melodyBase = 60;   // C4
    constexpr int kBars = 16;
    TrackBuilder b(88, kBars, kBgmSampleRate);

    for (int bar = 0; bar < kBars; ++bar) {
        const double beat = bar * 4.0;
        const int chord = prog[bar % 8];
        addTriad(b, Inst::Pad, padBase, scale, chord, beat, 4.0, 0.115f);
        if (bar >= 4) {
            b.note(Inst::Choir, scaleNote(arpBase, scale, 7, chord), beat, 4.0, 0.052f);
            b.note(Inst::Choir, scaleNote(arpBase, scale, 7, chord + 4), beat, 4.0, 0.042f);
        }
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord), beat, 1.8, 0.21f);
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord), beat + 2.0, 1.6, 0.16f);
        b.note(Inst::Bass, scaleNote(bassBase, scale, 7, chord + 4), beat + 3.5, 0.45, 0.10f);

        static const int arpPat[8] = {0, 2, 4, 2, 0, 2, 4, 7};
        for (int s = 0; s < 8; ++s)
            b.note(Inst::Pluck, scaleNote(arpBase, scale, 7, chord + arpPat[s]), beat + s * 0.5, 0.42,
                   0.082f);
        b.note(Inst::Bell, scaleNote(bellBase, scale, 7, chord), beat, 1.2, 0.060f);
        b.note(Inst::Bell, scaleNote(bellBase, scale, 7, chord + 4), beat + 2.5, 1.2, 0.050f);

        b.drum(Drum::Kick, beat, 0.12f);
        b.drum(Drum::Kick, beat + 2.0, 0.08f);
        for (int s = 0; s < 8; ++s)
            b.drum(Drum::Shaker, beat + s * 0.5, (s % 2) ? 0.028f : 0.040f);
        if (bar == 0 || bar == 4) b.drum(Drum::Crash, beat, 0.055f);
    }

    struct Note {
        double beat;
        int deg;
        double dur;
        float gain;
    };
    static const Note melody[] = {
        {0.0, 4, 1.0, 0.130f},  {1.0, 2, 1.0, 0.120f},  {2.0, 0, 2.0, 0.125f},
        {4.0, 3, 1.0, 0.125f},  {5.0, 5, 1.0, 0.130f},  {6.0, 4, 1.5, 0.130f},  {7.5, 2, 0.5, 0.115f},
        {8.0, 5, 1.0, 0.130f},  {9.0, 6, 1.0, 0.135f},  {10.0, 5, 1.0, 0.125f}, {11.0, 2, 1.0, 0.115f},
        {12.0, 4, 1.5, 0.130f}, {13.5, 6, 1.5, 0.140f}, {15.0, 4, 1.0, 0.125f}, {16.0, 7, 1.0, 0.145f},
        {17.0, 6, 0.5, 0.125f}, {17.5, 4, 0.5, 0.125f}, {18.0, 2, 1.0, 0.120f}, {19.0, 0, 1.0, 0.120f},
        {20.0, 6, 1.0, 0.135f}, {21.0, 4, 1.0, 0.130f}, {22.0, 1, 1.0, 0.120f}, {23.0, 2, 1.0, 0.120f},
        {24.0, 3, 1.0, 0.125f}, {25.0, 5, 1.0, 0.130f}, {26.0, 7, 2.0, 0.145f}, {28.0, 6, 1.0, 0.135f},
        {29.0, 5, 1.0, 0.130f}, {30.0, 4, 1.5, 0.130f}, {31.5, 2, 0.5, 0.115f},
    };
    addVariedMelody(b, Inst::Flute, melodyBase, scale, melody, sizeof(melody) / sizeof(melody[0]), kBars, 8);
    return b.finish();
}

// 7) 骑帚远行：G 大调，120 BPM，22 小节（44s）；Overworld 主题动机上移四度的原创变奏 + 拨弦低音 + 流动分解和弦。
BgmClip composeFlight()
{
    const int scale[7] = {0, 2, 4, 5, 7, 9, 11};
    const int prog[8] = {0, 4, 5, 3, 0, 4, 3, 4};
    const int padBase = 55;     // G3
    const int bassBase = 43;    // G2
    const int arpBase = 67;     // G4
    const int melodyBase = 67;  // G4（级数 +3 即上移四度）
    constexpr int kBars = 22;
    TrackBuilder b(120, kBars, kBgmSampleRate);

    for (int bar = 0; bar < kBars; ++bar) {
        const double beat = bar * 4.0;
        const int chord = prog[bar % 8];
        addTriad(b, Inst::Pad, padBase, scale, chord, beat, 4.0, 0.072f);
        // 拨弦低音：根音与五音交替推进。
        b.note(Inst::Pluck, scaleNote(bassBase, scale, 7, chord), beat, 0.9, 0.22f);
        b.note(Inst::Pluck, scaleNote(bassBase, scale, 7, chord + 4), beat + 1.0, 0.8, 0.16f);
        b.note(Inst::Pluck, scaleNote(bassBase, scale, 7, chord), beat + 2.0, 0.9, 0.20f);
        b.note(Inst::Pluck, scaleNote(bassBase, scale, 7, chord + 4), beat + 3.0, 0.8, 0.16f);

        static const int flowA[8] = {0, 2, 4, 6, 4, 2, 4, 7};
        static const int flowB[8] = {0, 4, 2, 4, 5, 4, 2, 6};
        const int* flow = (bar / 4 % 4 == 2) ? flowB : flowA;
        for (int s = 0; s < 8; ++s)
            b.note(Inst::Arp, scaleNote(arpBase, scale, 7, chord + flow[s]), beat + s * 0.5, 0.40,
                   0.072f);

        b.drum(Drum::Kick, beat, 0.16f);
        b.drum(Drum::Kick, beat + 2.0, 0.12f);
        b.drum(Drum::Rim, beat + 1.0, 0.055f);
        b.drum(Drum::Rim, beat + 3.0, 0.060f);
        for (int s = 0; s < 8; ++s)
            b.drum(Drum::Shaker, beat + s * 0.5, (s % 2) ? 0.030f : 0.044f);
        if (bar % 4 == 0) b.drum(Drum::Crash, beat, 0.045f);
    }

    struct Note {
        double beat;
        int deg;
        double dur;
        float gain;
    };
    static const Note motifUpFourth[] = {
        {0.0, 7, 1.0, 0.135f},  {1.0, 5, 1.0, 0.125f},  {2.0, 3, 1.5, 0.135f},  {3.5, 4, 0.5, 0.118f},
        {4.0, 6, 1.0, 0.130f},  {5.0, 7, 2.0, 0.145f},  {7.0, 5, 1.0, 0.120f},
        {8.0, 8, 1.0, 0.138f},  {9.0, 7, 1.0, 0.130f},  {10.0, 5, 1.5, 0.126f}, {11.5, 4, 0.5, 0.115f},
        {12.0, 6, 1.0, 0.130f}, {13.0, 7, 1.0, 0.135f}, {14.0, 5, 2.0, 0.128f},
        {16.0, 3, 0.5, 0.120f}, {16.5, 5, 0.5, 0.120f}, {17.0, 7, 1.0, 0.135f}, {18.0, 9, 1.0, 0.142f},
        {19.0, 7, 1.0, 0.126f}, {20.0, 8, 1.0, 0.138f}, {21.0, 7, 1.0, 0.130f}, {22.0, 5, 1.0, 0.125f},
        {23.0, 4, 1.0, 0.116f}, {24.0, 5, 1.0, 0.125f}, {25.0, 6, 1.0, 0.130f}, {26.0, 7, 2.0, 0.140f},
        {28.0, 7, 1.5, 0.140f}, {29.5, 5, 0.5, 0.120f}, {30.0, 4, 1.0, 0.122f}, {31.0, 5, 0.75, 0.118f},
    };
    addVariedMelody(b, Inst::Flute, melodyBase, scale, motifUpFourth,
                    sizeof(motifUpFourth) / sizeof(motifUpFourth[0]), kBars, 8);
    return b.finish();
}

} // namespace

float bgmClipSeconds(const BgmClip& clip)
{
    if (clip.sampleRate <= 0) return 0.0f;
    return static_cast<float>(clip.frames) / static_cast<float>(clip.sampleRate);
}

const BgmTrackInfo& bgmTrackInfo(BgmTrack track)
{
    static const BgmTrackInfo kEmpty{};
    static const BgmTrackInfo kInfos[] = {
        {"title", "雾中三塔", 72, 14},
        {"overworld", "麦溪晨风", 100, 19},
        {"ruins", "尘封回廊", 84, 16},
        {"combat", "蚀影来袭", 126, 24},
        {"boss", "塔心守卫", 142, 28},
        {"ending", "三塔重明", 88, 16},
        {"flight", "骑帚远行", 120, 22},
    };
    const int idx = static_cast<int>(track) - 1;
    if (idx < 0 || idx >= static_cast<int>(sizeof(kInfos) / sizeof(kInfos[0]))) return kEmpty;
    return kInfos[idx];
}

BgmTrack selectBgmTrack(const BgmSelection& s)
{
    if (s.titleMenu) return BgmTrack::Title;
    if (s.endingStory || s.endingSummary) return BgmTrack::Ending;
    if (s.openingStory) return BgmTrack::Title;
    if (s.bossActive) return BgmTrack::Boss;
    if (s.combatActive) return BgmTrack::Combat;
    if (s.broomFlight) return BgmTrack::Flight;
    if (s.outdoor) return s.allBuildingsLiberated ? BgmTrack::Ending : BgmTrack::Overworld;
    return BgmTrack::Ruins;
}

std::vector<BgmClip> synthesizeBgmLibrary()
{
    std::vector<BgmClip> out(static_cast<size_t>(BgmTrack::Count));
    out[static_cast<size_t>(BgmTrack::Title)] = composeTitle();
    out[static_cast<size_t>(BgmTrack::Overworld)] = composeOverworld();
    out[static_cast<size_t>(BgmTrack::Ruins)] = composeRuins();
    out[static_cast<size_t>(BgmTrack::Combat)] = composeCombat();
    out[static_cast<size_t>(BgmTrack::Boss)] = composeBoss();
    out[static_cast<size_t>(BgmTrack::Ending)] = composeEnding();
    out[static_cast<size_t>(BgmTrack::Flight)] = composeFlight();
    return out;
}

uint32_t bgmClipChecksum(const BgmClip& clip)
{
    uint32_t h = 2166136261u;
    for (int16_t s : clip.samples) {
        const uint16_t u = static_cast<uint16_t>(s);
        h = (h ^ static_cast<uint32_t>(u & 0xffu)) * 16777619u;
        h = (h ^ static_cast<uint32_t>((u >> 8) & 0xffu)) * 16777619u;
    }
    return h;
}

} // namespace game
