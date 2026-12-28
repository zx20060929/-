// Q / 鼠标中键 锁定与相机角度纯逻辑（P0-01 修正相机 yaw/pitch 约定；§6.2 相机前方评分与循环切换）。
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct LockCandidate {
    std::string id;
    glm::vec3 pos{0.0f};   // 敌人胸口/中心位置
    bool alive = true;
    bool visible = true;   // 同场景且未被遮挡（LOS 由调用方筛选后传入）
};

// 旧接口保留供 headless 单测：playerYaw 为角色 yaw（0 朝 -Y，前向 (sin(yaw), -cos(yaw))）。
inline int chooseLockCandidate(const std::vector<LockCandidate>& candidates,
                               const glm::vec3& playerFeet, float playerYaw, float maxRange = 20.0f)
{
    const glm::vec3 forward(std::sin(playerYaw), -std::cos(playerYaw), 0.0f);
    int bestFront = -1;
    float bestFrontD = maxRange;
    int bestAny = -1;
    float bestAnyD = maxRange;
    for (int i = 0; i < static_cast<int>(candidates.size()); ++i) {
        const LockCandidate& c = candidates[static_cast<size_t>(i)];
        if (!c.alive || !c.visible) continue;
        const float dx = c.pos.x - playerFeet.x, dy = c.pos.y - playerFeet.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > maxRange) continue;
        if (std::fabs(c.pos.z - playerFeet.z) > 4.5f) continue; // 不同楼层太远不锁
        if (d < bestAnyD) { bestAnyD = d; bestAny = i; }
        if (d > 0.2f) {
            const float dot = (dx / d) * forward.x + (dy / d) * forward.y;
            if (dot >= -0.17f && d < bestFrontD) { bestFrontD = d; bestFront = i; } // cos(100°)≈-0.17
        }
    }
    return bestFront >= 0 ? bestFront : bestAny;
}

// §6.2 相机水平前向评分排序：camYaw 满足相机前向 = (-cos(camYaw), -sin(camYaw))。
// 优先相机前方 ±55° 内候选（angleDeg*1.0 + dist*0.6 最小者）；若无前 55° 候选则考虑 ±100°；再退到最近可见者。
inline std::vector<int> rankLockCandidates(const std::vector<LockCandidate>& candidates,
                                           const glm::vec3& playerFeet, float camYaw,
                                           float maxRange = 24.0f)
{
    struct Scored {
        int idx;
        float score;
        float angleDeg;
        float dist;
    };
    const glm::vec2 fwd(-std::cos(camYaw), -std::sin(camYaw));
    std::vector<Scored> front55, front100, all;
    for (int i = 0; i < static_cast<int>(candidates.size()); ++i) {
        const LockCandidate& c = candidates[static_cast<size_t>(i)];
        if (!c.alive || !c.visible) continue;
        const float dx = c.pos.x - playerFeet.x, dy = c.pos.y - playerFeet.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > maxRange || std::fabs(c.pos.z - playerFeet.z) > 4.5f) continue;
        float dot = 1.0f;
        if (d > 1.0e-4f) dot = std::clamp((dx / d) * fwd.x + (dy / d) * fwd.y, -1.0f, 1.0f);
        const float angleDeg = std::acos(dot) * 57.2957795f;
        const Scored s{i, angleDeg * 1.0f + d * 0.6f, angleDeg, d};
        all.push_back(s);
        if (angleDeg <= 55.0f) front55.push_back(s);
        if (angleDeg <= 100.0f) front100.push_back(s);
    }
    auto cmp = [](const Scored& a, const Scored& b) {
        if (std::fabs(a.score - b.score) > 1.0e-4f) return a.score < b.score;
        return a.idx < b.idx;
    };
    std::vector<Scored>& pool = !front55.empty() ? front55 : (!front100.empty() ? front100 : all);
    std::sort(pool.begin(), pool.end(), cmp);
    std::vector<int> out;
    out.reserve(pool.size());
    for (const Scored& s : pool) out.push_back(s.idx);
    return out;
}

// cycleLock 纯逻辑：未锁 → 列表第一；已锁且仍在列表 → 下一项；当前已是最后一项 → 返回 -1 解锁；当前锁不在列表 → 锁第一。
inline int nextLockCycleIndex(const std::vector<std::string>& orderedIds, const std::string& currentId)
{
    if (orderedIds.empty()) return -1;
    if (currentId.empty()) return 0;
    for (int i = 0; i < static_cast<int>(orderedIds.size()); ++i) {
        if (orderedIds[static_cast<size_t>(i)] == currentId)
            return (i + 1 < static_cast<int>(orderedIds.size())) ? (i + 1) : -1;
    }
    return 0;
}

// 平滑角度逼近目标角度（最短路径插值，每帧最多 maxStepRad）。
inline float approachAngle(float current, float target, float maxStepRad)
{
    float d = std::fmod(target - current + static_cast<float>(3.14159265358979323846), 6.283185307179586f);
    if (d < 0.0f) d += 6.283185307179586f;
    d -= static_cast<float>(3.14159265358979323846);
    if (std::fabs(d) <= maxStepRad) return target;
    return current + (d > 0.0f ? maxStepRad : -maxStepRad);
}

// P0-01 唯一权威相机角度函数：camEye = target + dist*(cp*cosYaw, cp*sinYaw, sinPitch)，
// aimDir = (-cp*cosYaw, -cp*sinYaw, -sinPitch)。因此看向 (toPoint - fromEye) 要求：
//   yaw = atan2(-dy, -dx)，pitch = clamp(atan2(-dz, horiz), -0.75, 1.15)（目标更高 dz>0 → pitch<0 → aimDir.z>0）。
inline void camAnglesToward(const glm::vec3& fromEye, const glm::vec3& toPoint,
                            float& outYaw, float& outPitch)
{
    const glm::vec3 d = toPoint - fromEye;
    const float horiz = std::sqrt(d.x * d.x + d.y * d.y);
    if (horiz < 1.0e-4f) {
        outPitch = 0.0f;
        return;
    }
    outYaw = std::atan2(-d.y, -d.x);
    outPitch = std::clamp(std::atan2(-d.z, horiz), -0.75f, 1.15f);
}

// P0-02：普通状态滚轮只缩放镜头距离（上滚拉近），夹紧 3..12m；返回是否改变了 camDist。
inline bool applyCameraZoomWheel(float wheelDelta, float& camDist)
{
    if (std::fabs(wheelDelta) < 1.0e-5f) return false;
    const float prev = camDist;
    camDist = std::clamp(camDist - wheelDelta * 0.5f, 3.0f, 12.0f);
    return std::fabs(camDist - prev) > 1.0e-6f;
}

} // namespace game
