#include "game/vfx_textures.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace game {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr int kHalf = kGlyphTexSize / 2;

// 抗锯齿线段距离（像素单位）→ alpha。
float distToSegment(float px, float py, float ax, float ay, float bx, float by)
{
    const float vx = bx - ax;
    const float vy = by - ay;
    const float wx = px - ax;
    const float wy = py - ay;
    const float len2 = vx * vx + vy * vy;
    float t = len2 > 1.0e-6f ? (wx * vx + wy * vy) / len2 : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const float dx = px - (ax + vx * t);
    const float dy = py - (ay + vy * t);
    return std::sqrt(dx * dx + dy * dy);
}

float lineAlpha(float d, float halfWidth)
{
    // 归一化坐标 [-1,1] 下 512 像素单像素宽约 0.0039；用约 1px 抗锯齿过渡带。
    constexpr float kAA = 2.0f / static_cast<float>(kGlyphTexSize);
    return std::clamp((halfWidth - d) / kAA + 0.5f, 0.0f, 1.0f);
}

float ringDist(float r, float radius)
{
    return std::fabs(r - radius);
}

// 极坐标像素位置（相对中心，x 向右、y 向上，范围 -1..1）。
float segmentA(float x, float y, float ang, float r0, float r1)
{
    return distToSegment(x, y, std::cos(ang) * r0, std::sin(ang) * r0, std::cos(ang) * r1,
                         std::sin(ang) * r1);
}

void putPixel(unsigned char* px, float alpha)
{
    const float a = std::clamp(alpha, 0.0f, 1.0f);
    const unsigned char v = static_cast<unsigned char>(std::lround(a * 255.0f));
    px[0] = 255;
    px[1] = 255;
    px[2] = 255;
    px[3] = v;
}

} // namespace

void generateGlyphTextures(std::vector<unsigned char>& out)
{
    const size_t layerPixels = static_cast<size_t>(kGlyphTexSize) * kGlyphTexSize * 4;
    out.assign(layerPixels * kGlyphLayerCount, 0);
    for (int y = 0; y < kGlyphTexSize; ++y) {
        for (int x = 0; x < kGlyphTexSize; ++x) {
            // 归一化到 [-1, 1]（像素中心；y 向上便于数学极坐标）。
            const float u = (static_cast<float>(x) + 0.5f) / kGlyphTexSize * 2.0f - 1.0f;
            const float v = 1.0f - (static_cast<float>(y) + 0.5f) / kGlyphTexSize * 2.0f;
            const float r = std::sqrt(u * u + v * v);
            const float theta = std::atan2(v, u);
            const size_t p = (static_cast<size_t>(y) * kGlyphTexSize + x) * 4;

            // ---- Layer 0: 几何符文环（双外环 + 刻度 + 内环 + 十二向小菱形）----
            {
                float a = 0.0f;
                a = std::max(a, lineAlpha(ringDist(r, 0.88f), 0.016f));
                a = std::max(a, lineAlpha(ringDist(r, 0.80f), 0.007f));
                a = std::max(a, lineAlpha(ringDist(r, 0.46f), 0.010f));
                for (int i = 0; i < 24; ++i) {
                    const float ang = (static_cast<float>(i) / 24.0f) * 2.0f * kPi;
                    const float r0 = (i % 2 == 0) ? 0.82f : 0.85f;
                    a = std::max(a, lineAlpha(segmentA(u, v, ang, r0, 0.885f), 0.007f));
                }
                for (int i = 0; i < 12; ++i) {
                    const float ang = (static_cast<float>(i) / 12.0f) * 2.0f * kPi + kPi / 12.0f;
                    const float cx = std::cos(ang) * 0.63f;
                    const float cy = std::sin(ang) * 0.63f;
                    // 小菱形（四个方向的短线段组成）
                    const float dx = u - cx;
                    const float dy = v - cy;
                    const float d = std::fabs(dx) + std::fabs(dy);
                    a = std::max(a, lineAlpha(std::fabs(d - 0.045f), 0.008f));
                    a = std::max(a, lineAlpha(std::sqrt(dx * dx + dy * dy), 0.018f) * 0.55f);
                }
                putPixel(&out[0 * layerPixels + p], a);
            }

            // ---- Layer 1: 星形多边形（六芒星 + 旋转方形 + 外环）----
            {
                float a = 0.0f;
                a = std::max(a, lineAlpha(ringDist(r, 0.90f), 0.012f));
                a = std::max(a, lineAlpha(ringDist(r, 0.34f), 0.008f));
                for (int tri = 0; tri < 2; ++tri) {
                    const float base = (tri == 0 ? 0.0f : kPi / 3.0f) - kPi / 2.0f;
                    for (int i = 0; i < 3; ++i) {
                        const float a0 = base + static_cast<float>(i) * 2.0f * kPi / 3.0f;
                        const float a1 = base + static_cast<float>((i + 1) % 3) * 2.0f * kPi / 3.0f;
                        a = std::max(a, lineAlpha(distToSegment(u, v, std::cos(a0) * 0.76f, std::sin(a0) * 0.76f,
                                                               std::cos(a1) * 0.76f, std::sin(a1) * 0.76f),
                                                  0.011f));
                    }
                }
                for (int i = 0; i < 4; ++i) {
                    const float a0 = kPi / 4.0f + static_cast<float>(i) * kPi / 2.0f;
                    const float a1 = kPi / 4.0f + static_cast<float>((i + 1) % 4) * kPi / 2.0f;
                    a = std::max(a, lineAlpha(distToSegment(u, v, std::cos(a0) * 0.48f, std::sin(a0) * 0.48f,
                                                           std::cos(a1) * 0.48f, std::sin(a1) * 0.48f),
                                              0.007f));
                }
                putPixel(&out[1 * layerPixels + p], a);
            }

            // ---- Layer 2: 符号环（环带上的 16 个几何小符号 + 环）----
            {
                float a = 0.0f;
                a = std::max(a, lineAlpha(ringDist(r, 0.86f), 0.008f));
                a = std::max(a, lineAlpha(ringDist(r, 0.70f), 0.008f));
                const int sectors = 16;
                const float step = 2.0f * kPi / static_cast<float>(sectors);
                const float th = std::fmod(theta + 2.0f * kPi * 4.0f, 2.0f * kPi);
                const int sector = static_cast<int>(th / step) % sectors;
                if (r > 0.71f && r < 0.85f) {
                    // 以极角局部坐标画几何符号：每个扇区不同形状。
                    const float ang = (static_cast<float>(sector) + 0.5f) * step;
                    const float pr = r - 0.78f;                  // 径向局部
                    float dAng = th - ang;                       // 用归一化 th（0..2π）避免下半圆扇区丢失
                    if (dAng > kPi) dAng -= 2.0f * kPi;
                    if (dAng < -kPi) dAng += 2.0f * kPi;
                    const float pt = dAng * 0.78f;               // 切向局部（约 -0.15..0.15）
                    const int type = sector % 4;
                    float d = 1.0f;
                    if (type == 0) {          // 十字
                        d = std::min(std::fabs(pr), std::fabs(pt));
                    } else if (type == 1) {   // 菱形
                        d = std::fabs(std::fabs(pr) + std::fabs(pt) - 0.055f);
                    } else if (type == 2) {   // 两条平行竖线
                        d = std::fabs(std::fabs(pt) - 0.035f);
                        if (std::fabs(pr) > 0.055f) d = 1.0f;
                    } else {                  // 三角
                        const float tri = std::max(std::fabs(pt) * 1.6f + pr * 0.9f - 0.06f,
                                                   -pr - 0.05f);
                        d = std::fabs(tri);
                    }
                    a = std::max(a, lineAlpha(d, 0.010f));
                }
                putPixel(&out[2 * layerPixels + p], a);
            }

            // ---- Layer 3: 核心星芒（中心亮核 + 四/八向长芒 + 散射细芒）----
            {
                float a = 0.0f;
                // 中心柔光核
                const float core = std::exp(-r * r * 26.0f) * 0.9f;
                a = std::max(a, core);
                // 四向长芒
                for (int i = 0; i < 4; ++i) {
                    const float ang = static_cast<float>(i) * kPi / 2.0f;
                    const float d = segmentA(u, v, ang, 0.04f, 0.86f);
                    const float fall = std::max(0.0f, 1.0f - r / 0.9f);
                    a = std::max(a, lineAlpha(d, 0.014f) * (0.35f + 0.65f * fall));
                }
                // 四向短芒（斜向）
                for (int i = 0; i < 4; ++i) {
                    const float ang = kPi / 4.0f + static_cast<float>(i) * kPi / 2.0f;
                    const float d = segmentA(u, v, ang, 0.04f, 0.52f);
                    const float fall = std::max(0.0f, 1.0f - r / 0.6f);
                    a = std::max(a, lineAlpha(d, 0.010f) * (0.25f + 0.6f * fall));
                }
                // 散射细芒
                for (int i = 0; i < 8; ++i) {
                    const float ang = kPi / 8.0f + static_cast<float>(i) * kPi / 4.0f;
                    a = std::max(a, lineAlpha(segmentA(u, v, ang, 0.10f, 0.30f), 0.006f) * 0.6f);
                }
                // 外细环
                a = std::max(a, lineAlpha(ringDist(r, 0.66f), 0.006f) * 0.45f);
                putPixel(&out[3 * layerPixels + p], a);
            }
        }
    }
}

} // namespace game
