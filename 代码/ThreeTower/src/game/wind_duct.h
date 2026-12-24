// 风语哨垒“导风口”纯几何逻辑（玩法设计 5.2 可选加分项，全量实现包含）：
// 风弹或风锥射流进入导风入口球（且运动方向朝向管内，即与入口外法线点积为负）后，
// 从出风口沿出口方向重新射出剩余射程。
#pragma once

#include <algorithm>
#include <cmath>

#include <glm/glm.hpp>

namespace game {

struct WindDuctSegment {
    glm::vec3 start{0.0f};
    glm::vec3 dir{0.0f, 1.0f, 0.0f}; // 单位向量
    float remainingRange = 0.0f;
};

struct WindDuctParams {
    glm::vec3 inlet{0.0f};        // 入风口中心（世界坐标）
    glm::vec3 inletNormal{0.0f, -1.0f, 0.0f}; // 入风口朝外的单位法线（吹进管子时风方向 · inletNormal < 0）
    float inletRadius = 1.25f;    // 吸入判定半径 m
    glm::vec3 outlet{0.0f};       // 出风口中心（世界坐标）
    glm::vec3 outletDir{0.0f, 1.0f, 0.0f};   // 出风口射出方向（世界单位向量）
    float rangeEfficiency = 0.85f; // 弯管折损后保留的射程比例
};

inline bool ductRayIntersectsInlet(const glm::vec3& origin, const glm::vec3& dir, float range,
                                  const WindDuctParams& duct, glm::vec3* outEntryPoint = nullptr,
                                  float* outEntryDist = nullptr)
{
    if (range <= 0.0f) return false;
    const glm::vec3 d = glm::length(dir) > 1.0e-5f ? glm::normalize(dir) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 n = glm::length(duct.inletNormal) > 1.0e-5f ? glm::normalize(duct.inletNormal)
                                                              : glm::vec3(0.0f, -1.0f, 0.0f);
    // 必须从外侧朝入口吹入（排除站在管口背面往外吹也触发的情况）
    if (glm::dot(d, n) > 0.15f) return false;

    const glm::vec3 seg = d * range;
    const glm::vec3 m = origin - duct.inlet;
    const float b = glm::dot(m, seg);
    const float c = glm::dot(m, m) - duct.inletRadius * duct.inletRadius;
    const float a = glm::dot(seg, seg);
    if (a < 1.0e-8f) return false;
    float disc = b * b - a * c;
    if (disc < 0.0f) return false;
    disc = std::sqrt(disc);
    float t = (-b - disc) / a;
    if (t < 0.0f) t = (-b + disc) / a; // 起点已在管内
    if (t < 0.0f || t > 1.0f) return false;
    if (outEntryPoint) *outEntryPoint = origin + seg * t;
    if (outEntryDist) *outEntryDist = t * range;
    return true;
}

// 计算重定向后的风段：入口距离 + 弯管折损决定剩余射程；fromStart=true 时第一段从原起点吹到管口。
inline bool makeRedirectedDuctStream(const glm::vec3& origin, const glm::vec3& dir, float range,
                                     const WindDuctParams& duct, WindDuctSegment& outSegment,
                                     float& outSegmentStartDistance)
{
    glm::vec3 entry(0.0f);
    float entryDist = 0.0f;
    if (!ductRayIntersectsInlet(origin, dir, range, duct, &entry, &entryDist)) return false;
    // 投射弹需能先飞到入风口：若弹体已在入口后或射程未到入口则不触发
    if (entryDist < 0.0f) return false;
    const glm::vec3 od = glm::length(duct.outletDir) > 1.0e-5f ? glm::normalize(duct.outletDir)
                                                             : glm::vec3(0.0f, 1.0f, 0.0f);
    outSegment.start = duct.outlet + od * 0.45f; // 离开管壁喷嘴口，避免被管口碰撞立即拦截
    outSegment.dir = od;
    const float remain = std::max(0.0f, (range - entryDist)) * duct.rangeEfficiency;
    // 若风锥射程本身较远，允许导风口保持基本出风距离（至少吹达相邻风铃距离，由场景设计保证）
    outSegment.remainingRange = std::max(remain, duct.rangeEfficiency * std::min(range, 8.0f));
    outSegmentStartDistance = entryDist;
    return true;
}

// 判断线段 AB 是否扫到半径 r 的目标球（供重定向风段命中风铃等反应目标）。
inline bool segmentSweepsTarget(const glm::vec3& a, const glm::vec3& b, const glm::vec3& target,
                               float targetRadius)
{
    const glm::vec3 ab = b - a;
    const float lenSq = glm::dot(ab, ab);
    float t = lenSq > 1.0e-8f ? glm::dot(target - a, ab) / lenSq : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const glm::vec3 closest = a + ab * t;
    const glm::vec3 d = target - closest;
    return glm::dot(d, d) <= targetRadius * targetRadius;
}

} // namespace game
