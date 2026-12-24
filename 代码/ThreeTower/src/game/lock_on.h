// Q 锁定纯逻辑（玩法设计 §4.1：按 Q 锁定最近敌人，相机与魔法自动朝向）。
#pragma once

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

// 选择最近可锁定敌人：优先取位于角色前方 ±100° 视锥内的最近者，若没有才考虑周身其余方向。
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

// 平滑角度逼近目标角度（最短路径插值，每帧最多 maxStepRad）。
inline float approachAngle(float current, float target, float maxStepRad)
{
    float d = std::fmod(target - current + static_cast<float>(3.14159265358979323846), 6.283185307179586f);
    if (d < 0.0f) d += 6.283185307179586f;
    d -= static_cast<float>(3.14159265358979323846);
    if (std::fabs(d) <= maxStepRad) return target;
    return current + (d > 0.0f ? maxStepRad : -maxStepRad);
}

// 锁定时的相机 yaw/pitch 建议值：看向玩家胸口与锁定目标中点偏目标方向（越肩视角保持玩家入镜）。
inline void lockCameraAngles(const glm::vec3& playerFeet, const glm::vec3& targetCenter,
                             float& outYaw, float& outPitch)
{
    const glm::vec3 eye = playerFeet + glm::vec3(0.0f, 0.0f, 1.55f);
    const glm::vec3 focus = glm::mix(eye, targetCenter, 0.68f);
    const glm::vec3 d = focus - eye;
    const float horiz = std::sqrt(d.x * d.x + d.y * d.y);
    if (horiz < 1.0e-3f) return;
    // 引擎相机前向 yaw 约定与 session 一致：forward = (-cos? 由调用方统一传 yaw 偏移；这里提供标准 atan2)
    outYaw = std::atan2(d.x, -d.y);
    outPitch = std::atan2(d.z, horiz);
}

} // namespace game
