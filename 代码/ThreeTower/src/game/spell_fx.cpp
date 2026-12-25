#include "game/spell_fx.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace game {

namespace {

constexpr float kTwoPi = 6.28318530718f;

// majo 三系配色（sRGB 0xff7a2a / 0x58c6ff / 0xb6f5d0 等转线性后按加色 HDR 提亮）。
const glm::vec4 kFireMain(1.15f, 0.075f, 0.008f, 1.0f);
const glm::vec4 kFireDeep(0.95f, 0.045f, 0.004f, 1.0f);
const glm::vec4 kFireBright(1.30f, 0.260f, 0.035f, 1.0f);
const glm::vec4 kWaterMain(0.16f, 0.95f, 1.90f, 1.0f);
const glm::vec4 kWaterDeep(0.05f, 0.55f, 1.50f, 1.0f);
const glm::vec4 kWaterBright(1.25f, 1.50f, 1.75f, 1.0f);
const glm::vec4 kWindMain(0.08f, 0.60f, 0.36f, 1.0f);
const glm::vec4 kWindDeep(0.02f, 0.38f, 0.20f, 1.0f);
const glm::vec4 kWindBright(0.45f, 0.85f, 0.68f, 1.0f);
// 非加色云团 / 烟雾（蓝灰 / 炭黑）。
const glm::vec4 kCloudTop(0.14f, 0.20f, 0.32f, 0.62f);
const glm::vec4 kCloudBottom(0.07f, 0.11f, 0.20f, 0.74f);
const glm::vec4 kSmokeDark(0.05f, 0.045f, 0.04f, 0.42f);
const glm::vec4 kWaterSmoke(0.10f, 0.16f, 0.27f, 0.50f);

float hash01(unsigned x)
{
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return static_cast<float>(x & 0xffffu) / 65535.0f;
}

float h1(unsigned seed, int idx)
{
    return hash01(seed * 2654435761u + static_cast<unsigned>(idx) * 2246822519u + 0x9e3779b9u);
}

glm::vec4 withA(const glm::vec4& c, float a)
{
    return glm::vec4(c.r, c.g, c.b, a);
}

glm::vec3 normalizeOr(const glm::vec3& v, const glm::vec3& fallback)
{
    const float l = glm::length(v);
    return l > 1.0e-5f ? v / l : fallback;
}

// 单次调用的输出预算（在已有帧内容之上追加，写死常量上限）。
struct Budget {
    FrameState& st;
    size_t spriteMax = 0, ribbonMax = 0, beamMax = 0;

    Budget(FrameState& state, int spriteCap, int ribbonCap, int beamCap)
        : st(state),
          spriteMax(state.vfxSprites.size() + static_cast<size_t>(std::max(0, spriteCap))),
          ribbonMax(state.vfxRibbons.size() + static_cast<size_t>(std::max(0, ribbonCap))),
          beamMax(state.vfxBeams.size() + static_cast<size_t>(std::max(0, beamCap)))
    {
    }

    void sprite(const glm::vec3& pos, const glm::vec2& size, float rot, const glm::vec4& color, VfxTex tex,
                bool additive, bool flat = false)
    {
        if (st.vfxSprites.size() >= spriteMax) return;
        st.vfxSprites.push_back(VfxSprite{pos, size, rot, color, static_cast<unsigned char>(tex), additive, flat});
    }

    void beam(const glm::vec3& a, const glm::vec3& b, float wa, float wb, const glm::vec4& color, VfxTex tex)
    {
        if (st.vfxBeams.size() >= beamMax) return;
        st.vfxBeams.push_back(VfxBeam{a, b, wa, wb, color, static_cast<unsigned char>(tex), true});
    }

    void ribbon(std::vector<glm::vec3> pts, float ws, float we, const glm::vec4& col, const glm::vec4& colEnd,
                const glm::vec4& core, VfxTex tex)
    {
        if (st.vfxRibbons.size() >= ribbonMax || pts.size() < 2) return;
        VfxRibbon r;
        r.points = std::move(pts);
        r.widthStart = ws;
        r.widthEnd = we;
        r.color = col;
        r.colorEnd = colEnd;
        r.coreColor = core;
        r.tex = static_cast<unsigned char>(tex);
        r.additive = true;
        st.vfxRibbons.push_back(std::move(r));
    }
};

float tornadoRadius(float s)
{
    // 漏斗：地面 0.45 → 中段 1.35 → 顶部 0.80。
    if (s < 0.55f) return 0.45f + (1.35f - 0.45f) * (s / 0.55f);
    return 1.35f + (0.80f - 1.35f) * ((s - 0.55f) / 0.45f);
}

} // namespace

// ---------------------------------------------------------------------------
// 左键弹体（小型标志形态）
// ---------------------------------------------------------------------------
void buildProjectileVisual(Element el, const glm::vec3& pos, const glm::vec3& dir, float traveled, float tNow,
                           FrameState& st)
{
    Budget b(st, kSpellFxProjectileSpriteCap, kSpellFxProjectileRibbonCap, 0);
    const glm::vec3 d = normalizeOr(dir, glm::vec3(0.0f, 1.0f, 0.0f));
    const float spin = traveled * 3.2f + tNow * 3.0f;

    if (el == Element::Wind) {
        // 小型龙卷风弹：竖直轴 1.4m，5 层 Twirl/Spiral 交错反向旋转，下窄上宽；3 片 Leaf 公转。
        for (int i = 0; i < 5; ++i) {
            const float f = static_cast<float>(i) / 4.0f;
            const float z = -0.70f + 1.40f * f;
            const float size = 0.72f + 0.62f * f;
            const glm::vec3 p = pos + glm::vec3(0.0f, 0.0f, z);
            const glm::vec4 c = i % 2 == 0 ? withA(kWindMain, 0.72f) : withA(kWindDeep, 0.78f);
            b.sprite(p, glm::vec2(size, size), (i % 2 == 0 ? 1.0f : -1.0f) * spin + f * 1.3f, c,
                     i % 2 == 0 ? VfxTex::Twirl : VfxTex::Spiral, true);
        }
        for (int i = 0; i < 3; ++i) {
            const float ang = spin * 1.6f + static_cast<float>(i) * (kTwoPi / 3.0f);
            const float rad = 0.40f + 0.08f * std::sin(tNow * 7.0f + static_cast<float>(i));
            const glm::vec3 p = pos + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad,
                                                -0.35f + 0.38f * static_cast<float>(i));
            b.sprite(p, glm::vec2(0.27f, 0.27f), ang * 1.7f, withA(kWindBright, 0.92f), VfxTex::Leaf, true);
        }
        // 2 条短 Streak 螺旋 Ribbon
        for (int k = 0; k < 2; ++k) {
            std::vector<glm::vec3> pts;
            for (int i = 0; i < 7; ++i) {
                const float s = static_cast<float>(i) / 6.0f;
                const float ang = spin * 1.4f + static_cast<float>(k) * kTwoPi + s * 5.2f;
                const float r = 0.24f + 0.30f * s;
                pts.push_back(pos + glm::vec3(std::cos(ang) * r, std::sin(ang) * r, -0.62f + 1.24f * s));
            }
            b.ribbon(std::move(pts), 0.16f, 0.03f, withA(kWindMain, 0.60f), withA(kWindBright, 0.85f),
                     withA(kWindBright, 0.80f), VfxTex::Streak);
        }
        b.sprite(pos, glm::vec2(0.75f, 0.75f), 0.0f, withA(kWindBright, 0.35f), VfxTex::Glow, true);
        return;
    }

    if (el == Element::Water) {
        // 小型雨云弹：云团在中心 +0.55m（3 团 SmokeB/Smoke 蓝灰），云下 5–6 个 Drop + 1–2 Bubble。
        const glm::vec3 cloud = pos + glm::vec3(0.0f, 0.0f, 0.55f);
        for (int i = 0; i < 3; ++i) {
            const float ang = tNow * 0.8f + static_cast<float>(i) * (kTwoPi / 3.0f);
            const glm::vec3 p = cloud + glm::vec3(std::cos(ang) * 0.22f, std::sin(ang) * 0.22f,
                                                  0.06f * std::sin(tNow * 2.4f + static_cast<float>(i)));
            const float size = 0.78f + 0.18f * static_cast<float>(i % 2);
            b.sprite(p, glm::vec2(size * 1.25f, size * 0.82f), ang * 0.4f,
                     i == 0 ? kCloudTop : kCloudBottom, i == 0 ? VfxTex::SmokeB : VfxTex::Smoke, false);
        }
        for (int i = 0; i < 6; ++i) {
            const float ph = std::fmod(tNow * 1.9f + static_cast<float>(i) * 0.37f, 1.0f);
            const float rx = (h1(11u, i) - 0.5f) * 0.62f;
            const float ry = (h1(17u, i) - 0.5f) * 0.62f;
            const glm::vec3 p = pos + glm::vec3(rx, ry, 0.30f - ph * 0.85f);
            b.sprite(p, glm::vec2(0.13f, 0.30f), 0.0f, withA(i % 2 == 0 ? kWaterMain : kWaterBright, 0.78f),
                     VfxTex::Drop, true);
        }
        for (int i = 0; i < 2; ++i) {
            const float ang = tNow * 2.0f + static_cast<float>(i) * 2.6f;
            const glm::vec3 p = cloud + glm::vec3(std::cos(ang) * 0.30f, std::sin(ang) * 0.30f, -0.38f);
            b.sprite(p, glm::vec2(0.24f, 0.24f), 0.0f, withA(kWaterBright, 0.72f), VfxTex::Bubble, true);
        }
        b.sprite(cloud - glm::vec3(0.0f, 0.0f, 0.2f), glm::vec2(0.85f, 0.85f), 0.0f, withA(kWaterDeep, 0.40f),
                 VfxTex::Glow, true);
        return;
    }

    // 火 · 大火球：1.8–2.2m 暗底 FireBurst + 加色火团 + 两层 Flame/FlameB 反向旋转 + 亮黄 Glow 内核。
    const float pulse = 0.94f + 0.08f * std::sin(tNow * 17.0f);
    b.sprite(pos, glm::vec2(1.95f, 1.95f) * pulse, spin * 0.15f, withA(kFireDeep, 0.85f), VfxTex::FireBurst, false);
    b.sprite(pos, glm::vec2(2.10f, 2.10f) * pulse, spin * 0.35f, withA(kFireMain, 0.92f), VfxTex::FireBurst, true);
    b.sprite(pos + glm::vec3(0.0f, 0.0f, 0.08f), glm::vec2(1.55f, 1.65f) * pulse, -spin * 0.9f,
             withA(kFireMain, 0.88f), VfxTex::Flame, true);
    b.sprite(pos + glm::vec3(0.05f, 0.0f, -0.02f), glm::vec2(1.40f, 1.50f) * pulse, spin * 1.1f + 1.7f,
             withA(kFireBright, 0.82f), VfxTex::FlameB, true);
    b.sprite(pos, glm::vec2(0.78f, 0.78f), 0.0f, withA(kFireBright, 0.90f), VfxTex::Glow, true);
    // 3–4 条火尾 Ribbon（橙红外层 + 亮黄内芯，宽 0.35 → 0.05）
    for (int k = 0; k < 3; ++k) {
        const float spread = (static_cast<float>(k) - 1.0f) * 0.22f;
        const glm::vec3 side = glm::normalize(glm::cross(d, glm::vec3(0.0f, 0.0f, 1.0f)) +
                                              glm::vec3(1.0e-4f, 0.0f, 0.0f));
        std::vector<glm::vec3> pts;
        for (int i = 0; i < 5; ++i) {
            const float s = static_cast<float>(i) / 4.0f;
            pts.push_back(pos - d * (0.20f + 1.25f * s) + side * spread * s +
                          glm::vec3(0.0f, 0.0f, 0.22f * std::sin(s * 4.0f + tNow * 11.0f + static_cast<float>(k))));
        }
        b.ribbon(std::move(pts), 0.35f, 0.05f, withA(kFireMain, 0.55f), withA(kFireBright, 0.85f),
                 withA(kFireBright, 0.80f), VfxTex::Streak);
    }
}

// ---------------------------------------------------------------------------
// 右键蓄力（0.0–1.2s）
// ---------------------------------------------------------------------------
void buildChargeVisual(Element el, const glm::vec3& feet, const glm::vec3& hand, float ratio, bool full,
                       float tNow, FrameState& st)
{
    Budget b(st, kSpellFxChargeSpriteCap, 0, 0);
    const float r = std::clamp(ratio, 0.0f, 1.0f);
    const float pulse = 0.5f + 0.5f * std::sin(tNow * (full ? 18.0f : 9.0f));

    if (el == Element::Wind) {
        // 脚下双层环 + 手前风眼旋转扩张（Twirl 1.0 → 1.8m）；Leaf / Streak 向风眼汇聚。
        b.sprite(glm::vec3(feet.x, feet.y, feet.z + 0.06f), glm::vec2(1.6f + 1.4f * r, 1.6f + 1.4f * r),
                 tNow * 1.5f, withA(kWindMain, 0.62f), VfxTex::RingSoft, true, true);
        b.sprite(glm::vec3(feet.x, feet.y, feet.z + 0.08f),
                 glm::vec2(2.4f + 1.0f * r + 0.3f * pulse, 2.4f + 1.0f * r + 0.3f * pulse), -tNow,
                 withA(kWindDeep, 0.42f), VfxTex::Ring, true, true);
        const float eye = 1.0f + 0.8f * r;   // 风眼 1.0 → 1.8m
        b.sprite(hand, glm::vec2(eye, eye), tNow * 5.0f, withA(kWindMain, 0.80f), VfxTex::Twirl, true);
        b.sprite(hand, glm::vec2(eye * 0.68f, eye * 0.68f), -tNow * 7.0f, withA(kWindDeep, 0.85f),
                 VfxTex::Spiral, true);
        b.sprite(hand, glm::vec2(0.55f + 0.35f * r, 0.55f + 0.35f * r), 0.0f, withA(kWindBright, 0.55f),
                 VfxTex::Glow, true);
        for (int i = 0; i < 4; ++i) {
            const float ang = tNow * 4.5f + static_cast<float>(i) * (kTwoPi / 4.0f);
            const float rad = 1.15f - 0.65f * r;   // 向风眼收拢
            const glm::vec3 p = hand + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad,
                                                 (h1(23u, i) - 0.5f) * 0.8f * rad);
            b.sprite(p, glm::vec2(0.30f, 0.30f), ang * 1.4f, withA(kWindBright, 0.86f), VfxTex::Leaf, true);
        }
        for (int i = 0; i < 3; ++i) {
            const float ang = tNow * 6.0f + static_cast<float>(i) * (kTwoPi / 3.0f);
            const float rad = 0.95f - 0.45f * r;
            const glm::vec3 p = hand + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad, 0.15f * std::sin(ang * 2.0f));
            b.sprite(p, glm::vec2(0.42f, 0.14f), ang + 1.57f, withA(kWindMain, 0.72f), VfxTex::Streak, true);
        }
        if (full) {
            // 满蓄：睁开的“风眼”亮核 + 外环星芒
            b.sprite(hand, glm::vec2(0.95f + 0.10f * pulse, 0.95f + 0.10f * pulse), tNow * 2.0f,
                     withA(kWindBright, 0.65f + 0.25f * pulse), VfxTex::Star, true);
            b.sprite(hand, glm::vec2(2.1f, 2.1f), -tNow * 1.2f, withA(kWindMain, 0.35f), VfxTex::RingSoft, true);
        }
        return;
    }

    if (el == Element::Water) {
        // 脚下涟漪 + 手前水汽 / 气泡上升；Drop 与 Bubble 汇聚成云种。
        b.sprite(glm::vec3(feet.x, feet.y, feet.z + 0.06f), glm::vec2(1.5f + 1.2f * r, 1.5f + 1.2f * r),
                 tNow * 0.9f, withA(kWaterMain, 0.55f), VfxTex::RingSoft, true, true);
        b.sprite(glm::vec3(feet.x, feet.y, feet.z + 0.08f),
                 glm::vec2(2.2f + 0.9f * r + 0.2f * pulse, 2.2f + 0.9f * r + 0.2f * pulse), -tNow * 0.7f,
                 withA(kWaterDeep, 0.40f), VfxTex::Ring, true, true);
        for (int i = 0; i < 4; ++i) {
            const float ph = std::fmod(tNow * 0.9f + static_cast<float>(i) * 0.25f, 1.0f);
            const float ang = static_cast<float>(i) * 1.6f + tNow * 1.4f;
            const float rad = 0.42f - 0.18f * r;
            const glm::vec3 p = hand + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad, -0.55f + ph * 1.1f);
            b.sprite(p, glm::vec2(0.22f, 0.22f), 0.0f, withA(kWaterBright, 0.55f * (1.0f - 0.4f * ph)),
                     VfxTex::Bubble, true);
        }
        for (int i = 0; i < 4; ++i) {
            const float ang = tNow * 3.0f + static_cast<float>(i) * (kTwoPi / 4.0f);
            const float rad = 1.0f - 0.55f * r;
            const glm::vec3 p = hand + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad,
                                                 -0.15f + 0.25f * std::sin(ang * 2.0f));
            b.sprite(p, glm::vec2(0.14f, 0.32f), ang + 1.57f, withA(kWaterMain, 0.75f), VfxTex::Drop, true);
        }
        // 云种：随蓄力聚成一小团蓝灰云
        b.sprite(hand + glm::vec3(0.0f, 0.0f, 0.35f), glm::vec2(0.55f + 0.55f * r, 0.42f + 0.40f * r),
                 tNow * 0.5f, kCloudTop, VfxTex::SmokeB, false);
        if (full) {
            // 满蓄：云种完全成形（额外云团 + 光核 + 气泡）
            b.sprite(hand + glm::vec3(0.25f, 0.0f, 0.40f), glm::vec2(0.95f, 0.68f), -tNow * 0.4f, kCloudBottom,
                     VfxTex::Smoke, false);
            b.sprite(hand + glm::vec3(-0.22f, 0.0f, 0.36f), glm::vec2(0.80f, 0.60f), tNow * 0.3f, kCloudTop,
                     VfxTex::SmokeB, false);
            b.sprite(hand + glm::vec3(0.0f, 0.0f, 0.10f), glm::vec2(0.85f + 0.1f * pulse, 0.85f + 0.1f * pulse),
                     0.0f, withA(kWaterBright, 0.55f + 0.2f * pulse), VfxTex::Glow, true);
        }
        return;
    }

    // 火 · 手前巨型火球：1.2m → 2.6m（FireBurst 多层 + Flame/FlameB 反向旋转 + 亮黄内核）。
    const float size = 1.2f + 1.4f * r;
    const glm::vec4 ringCol = full ? glm::vec4(1.9f, 1.5f, 0.7f, 0.85f) : withA(kFireMain, 0.62f);
    b.sprite(glm::vec3(feet.x, feet.y, feet.z + 0.06f), glm::vec2(1.7f + 1.3f * r, 1.7f + 1.3f * r), tNow * 1.6f,
             ringCol, VfxTex::RingSoft, true, true);
    b.sprite(glm::vec3(feet.x, feet.y, feet.z + 0.08f),
             glm::vec2(2.3f + 0.8f * r + 0.25f * pulse, 2.3f + 0.8f * r + 0.25f * pulse), -tNow,
             withA(kFireDeep, 0.52f), VfxTex::Ring, true, true);
    b.sprite(hand, glm::vec2(size, size), tNow * 0.6f, withA(kFireDeep, 0.88f), VfxTex::FireBurst, false);
    b.sprite(hand, glm::vec2(size * 1.06f, size * 1.06f), tNow * 1.5f, withA(kFireMain, 0.92f), VfxTex::FireBurst,
             true);
    b.sprite(hand, glm::vec2(size * 0.86f, size * 0.92f), -tNow * 2.2f, withA(kFireMain, 0.88f), VfxTex::Flame, true);
    b.sprite(hand, glm::vec2(size * 0.78f, size * 0.86f), tNow * 2.6f + 1.3f, withA(kFireBright, 0.82f),
             VfxTex::FlameB, true);
    b.sprite(hand, glm::vec2(size * 0.44f, size * 0.44f), 0.0f, withA(kFireBright, 0.90f), VfxTex::Glow, true);
    for (int i = 0; i < 4; ++i) {
        const float ang = tNow * 3.6f + static_cast<float>(i) * (kTwoPi / 4.0f);
        const float rad = size * 0.55f;
        const glm::vec3 p = hand + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad,
                                             0.22f * std::sin(tNow * 5.0f + static_cast<float>(i)));
        b.sprite(p, glm::vec2(0.20f, 0.20f), ang, withA(kFireBright, 0.85f), VfxTex::Sparkle, true);
    }
    if (full) {
        // 满蓄闪白 + 外圈亮环
        b.sprite(hand, glm::vec2(size * 1.25f, size * 1.25f) * (0.9f + 0.15f * pulse), tNow * 0.8f,
                 withA(kFireBright, 0.55f + 0.3f * pulse), VfxTex::Flash, true);
        b.sprite(hand, glm::vec2(size * 1.45f, size * 1.45f), -tNow * 1.2f, withA(kFireBright, 0.35f),
                 VfxTex::RingSoft, true);
    }
}

// ---------------------------------------------------------------------------
// 强化通道（落点大形态；由 channelTime 驱动旋转与密度）
// ---------------------------------------------------------------------------
void buildChannelVisual(Element el, const glm::vec3& origin, const glm::vec3& focus, const glm::vec3& dir,
                        float channelTime, float tNow, FrameState& st)
{
    Budget b(st, kSpellFxChannelSpriteCap, kSpellFxChannelRibbonCap, 3);
    (void)dir;

    if (el == Element::Wind) {
        // 4.2m 高大龙卷：5–6 条螺旋 Ribbon（地面 0.45 → 中段 1.35 → 顶部 0.80，随 tNow 绕 Z 旋转）。
        const float pulse = 0.85f + 0.15f * std::sin(channelTime * 6.0f + tNow * 9.0f);
        for (int r = 0; r < 6; ++r) {
            std::vector<glm::vec3> pts;
            const float phase = static_cast<float>(r) * (kTwoPi / 6.0f) + tNow * 5.2f;
            for (int i = 0; i <= 12; ++i) {
                const float s = static_cast<float>(i) / 12.0f;
                const float ang = phase + s * 10.5f;
                const float rad = tornadoRadius(s) * pulse;
                pts.push_back(focus + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad, 0.05f + s * 4.2f));
            }
            const glm::vec4 outer = (r % 2 == 0) ? withA(kWindMain, 0.66f) : withA(kWindDeep, 0.72f);
            b.ribbon(std::move(pts), 0.34f, 0.07f, outer, withA(kWindBright, 0.82f), withA(kWindBright, 0.74f),
                     VfxTex::Streak);
        }
        // 28–36 个 Twirl / Spiral 沿漏斗公转上升
        for (int i = 0; i < 32; ++i) {
            const float s = std::fmod(h1(31u, i) + tNow * 0.45f + static_cast<float>(i) * 0.031f, 1.0f);
            const float ang = tNow * 4.6f + static_cast<float>(i) * 0.793f + s * 6.4f;
            const float rad = tornadoRadius(s);
            const glm::vec3 p = focus + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad, 0.15f + s * 4.1f);
            const float size = 0.78f + 0.82f * s;
            const glm::vec4 c = i % 3 == 0 ? withA(kWindBright, 0.62f)
                                           : (i % 2 == 0 ? withA(kWindMain, 0.58f) : withA(kWindDeep, 0.64f));
            b.sprite(p, glm::vec2(size, size), (i % 2 == 0 ? 1.0f : -1.0f) * (tNow * 5.0f + static_cast<float>(i)),
                     c, i % 2 == 0 ? VfxTex::Twirl : VfxTex::Spiral, true);
        }
        // 8–12 片 Leaf 绕飞
        for (int i = 0; i < 10; ++i) {
            const float s = 0.25f + 0.65f * h1(41u, i);
            const float ang = tNow * 5.6f + static_cast<float>(i) * 0.628f + s * 4.0f;
            const float rad = tornadoRadius(s) + 0.25f;
            const glm::vec3 p = focus + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad, 0.2f + s * 4.0f);
            b.sprite(p, glm::vec2(0.38f, 0.38f), ang * 2.1f, withA(kWindBright, 0.86f), VfxTex::Leaf, true);
        }
        // 底部尘环
        b.sprite(glm::vec3(focus.x, focus.y, focus.z + 0.06f), glm::vec2(3.2f, 3.2f), tNow * 1.2f,
                 withA(kWindMain, 0.52f), VfxTex::RingSoft, true, true);
        b.sprite(glm::vec3(focus.x, focus.y, focus.z + 0.08f), glm::vec2(2.5f, 2.5f), -tNow * 0.8f,
                 withA(kWindDeep, 0.38f), VfxTex::Ring, true, true);
        // 手到龙卷 3 条风线
        for (int k = 0; k < 3; ++k) {
            const float f = static_cast<float>(k) / 2.0f;
            const glm::vec3 a = origin + glm::vec3(0.0f, 0.0f, 0.10f * static_cast<float>(k - 1));
            const glm::vec3 to = focus + glm::vec3((h1(53u, k) - 0.5f) * 0.8f,
                                                   (h1(59u, k) - 0.5f) * 0.8f, 0.9f + 2.6f * f);
            b.beam(a, to, 0.16f, 0.05f, withA(kWindMain, 0.38f), VfxTex::Streak);
        }
        return;
    }

    if (el == Element::Water) {
        // 焦点上方 5.0–5.5m 处 10–14 团蓝灰雨云（椭圆半径 2.5–3.5m，底部更深）。
        for (int i = 0; i < 12; ++i) {
            const float ang = static_cast<float>(i) * (kTwoPi / 12.0f) + tNow * 0.25f;
            const float er = 2.5f + 0.9f * h1(61u, i);
            const float yScale = 0.62f + 0.25f * h1(67u, i);
            const float drift = 0.18f * std::sin(tNow * 1.4f + static_cast<float>(i));
            const glm::vec3 p = focus + glm::vec3(std::cos(ang) * er, std::sin(ang) * er * yScale,
                                                  5.0f + 0.5f * h1(71u, i) + drift);
            const float size = 1.9f + 0.9f * h1(73u, i);
            const bool bottom = i % 3 == 0;
            b.sprite(p, glm::vec2(size * 1.35f, size * 0.82f), ang * 0.6f, bottom ? kCloudBottom : kCloudTop,
                     i % 2 == 0 ? VfxTex::SmokeB : VfxTex::Smoke, false);
        }
        // 云下 32 条雨线落到地面（半径 2.2m 内；数量恒定，位置随 tNow 下落）。
        const float cloudBase = focus.z + 4.55f;
        for (int i = 0; i < 32; ++i) {
            const float ang = h1(79u, i) * kTwoPi;
            const float rad = 0.35f + 1.85f * std::sqrt(h1(83u, i));
            const float ph = std::fmod(tNow * 2.3f + h1(89u, i), 1.0f);
            const float z = cloudBase - ph * (cloudBase - focus.z - 0.05f);
            const glm::vec3 p = focus + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad,
                                                  z - focus.z);
            b.sprite(p, glm::vec2(0.11f, 0.44f), 0.0f, withA(i % 4 == 0 ? kWaterBright : kWaterMain, 0.72f),
                     i % 3 == 0 ? VfxTex::Streak : VfxTex::Drop, true);
        }
        // 地面持续扁平涟漪（PuffRing 用 RingSoft 替代）+ 水雾 + 气泡。
        for (int i = 0; i < 4; ++i) {
            const float ph = std::fmod(tNow * 1.1f + static_cast<float>(i) * 0.25f, 1.0f);
            const float rad = 0.8f + 1.5f * ph + static_cast<float>(i) * 0.18f;
            const glm::vec3 p = focus + glm::vec3((h1(97u, i) - 0.5f) * 1.4f, (h1(101u, i) - 0.5f) * 1.4f, 0.06f);
            b.sprite(p, glm::vec2(rad * 2.0f, rad * 2.0f), static_cast<float>(i), withA(kWaterMain, 0.55f * (1.0f - 0.6f * ph)),
                     VfxTex::RingSoft, true, true);
        }
        for (int i = 0; i < 4; ++i) {
            const float ang = tNow * 1.6f + static_cast<float>(i) * 1.57f;
            const glm::vec3 p = focus + glm::vec3(std::cos(ang) * 1.8f, std::sin(ang) * 1.8f, 0.35f + 0.3f * std::sin(tNow * 2.0f + static_cast<float>(i)));
            b.sprite(p, glm::vec2(1.1f, 0.9f), ang, kWaterSmoke, VfxTex::SmokeWisp, false);
        }
        for (int i = 0; i < 4; ++i) {
            const float ph = std::fmod(tNow * 0.8f + static_cast<float>(i) * 0.27f, 1.0f);
            const float ang = static_cast<float>(i) * 1.57f + tNow * 0.7f;
            const glm::vec3 p = focus + glm::vec3(std::cos(ang) * 1.6f, std::sin(ang) * 1.6f, 0.15f + ph * 0.75f);
            b.sprite(p, glm::vec2(0.26f, 0.26f), 0.0f, withA(kWaterBright, 0.45f * (1.0f - 0.5f * ph)), VfxTex::Bubble,
                     true);
        }
        // 手到云底一条细水汽 Ribbon
        {
            const glm::vec3 mid = glm::mix(origin, focus + glm::vec3(0.0f, 0.0f, 4.6f), 0.5f) +
                                  glm::vec3(0.0f, 0.0f, 0.25f * std::sin(tNow * 2.2f));
            b.ribbon({origin, mid, focus + glm::vec3(0.0f, 0.0f, 4.6f)}, 0.10f, 0.03f, withA(kWaterMain, 0.36f),
                     withA(kWaterBright, 0.5f), withA(kWaterBright, 0.45f), VfxTex::Streak);
        }
        return;
    }

    // 火 · 炎爆火风暴：3.5–4.2m 高，20–26 个 Flame / FlameB / FireBurst 分层升腾、左右摆动，
    // 12 余烬 + 6 团烟 + 地面火环 + 暖色点光（不再绘制手→点光束）。
    const float breathe = 0.9f + 0.1f * std::sin(channelTime * 7.0f + tNow * 8.0f);
    for (int i = 0; i < 24; ++i) {
        const float s = std::fmod(h1(103u, i) + tNow * 0.62f + static_cast<float>(i) * 0.027f, 1.0f);
        const float ang = static_cast<float>(i) * 0.61f + s * 3.0f;
        const float rad = (0.35f + 0.75f * s) * (0.7f + 0.3f * h1(107u, i));
        const float sway = 0.26f * s * std::sin(tNow * 3.4f + static_cast<float>(i) * 1.7f);
        const glm::vec3 p = focus + glm::vec3(std::cos(ang) * rad + sway, std::sin(ang) * rad + sway * 0.7f,
                                              0.15f + s * 3.95f);
        const float size = (0.75f + 1.00f * s) * breathe;
        const VfxTex tex = (i % 4 == 0) ? VfxTex::FireBurst : ((i % 2 == 0) ? VfxTex::Flame : VfxTex::FlameB);
        const glm::vec4 c = (i % 4 == 0) ? withA(kFireBright, 0.55f)
                                         : (i % 2 == 0 ? withA(kFireMain, 0.62f) : withA(kFireDeep, 0.68f));
        b.sprite(p, glm::vec2(size, size * 1.12f), (i % 2 == 0 ? 1.0f : -1.0f) * (tNow * 2.6f + static_cast<float>(i)),
                 c, tex, true);
    }
    for (int i = 0; i < 12; ++i) {
        const float s = std::fmod(h1(109u, i) + tNow * 0.9f, 1.0f);
        const float ang = static_cast<float>(i) * 0.524f + s * 5.0f;
        const float rad = 0.5f + 1.1f * s;
        const glm::vec3 p = focus + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad, 0.4f + s * 3.9f);
        b.sprite(p, glm::vec2(0.20f, 0.20f), ang, withA(kFireBright, 0.86f * (1.0f - 0.4f * s)), VfxTex::Sparkle, true);
    }
    for (int i = 0; i < 6; ++i) {
        const float s = 0.55f + 0.45f * h1(113u, i);
        const float ang = static_cast<float>(i) * 1.05f + tNow * 0.5f;
        const float rad = 0.5f + 0.9f * h1(127u, i);
        const glm::vec3 p = focus + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad, 1.2f + s * 2.9f);
        b.sprite(p, glm::vec2(1.35f + 0.6f * s, 1.15f + 0.5f * s), ang, kSmokeDark, VfxTex::SmokeB, false);
    }
    b.sprite(glm::vec3(focus.x, focus.y, focus.z + 0.06f), glm::vec2(3.6f, 3.6f), tNow * 1.4f,
             withA(kFireMain, 0.62f), VfxTex::RingSoft, true, true);
    b.sprite(glm::vec3(focus.x, focus.y, focus.z + 0.08f), glm::vec2(2.9f, 2.9f), -tNow * 1.0f,
             withA(kFireDeep, 0.55f), VfxTex::Ring, true, true);
    st.glowSprites.push_back(GlowSprite{focus + glm::vec3(0.0f, 0.0f, 1.6f),
                                        glm::vec3(0.9f, 0.34f, 0.10f) * 0.55f, 2.2f});
}

} // namespace game
