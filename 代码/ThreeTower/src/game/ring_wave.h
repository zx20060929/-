// 地面扩散环波纯逻辑（队长“水波”“火圈外扩”、磨盘“拍地冲击波”通用）：
// 环半径随时间扩张；环带扫过玩家时，玩家处于空中跳跃（脚底离地 >= 0.35m）或翻滚无敌则不被命中；
// 每个环波对同一玩家最多命中一次。
#pragma once

#include <cmath>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct RingWave {
    glm::vec3 center{0.0f};      // 地面中心（z 为地面高度）
    float startRadius = 0.4f;
    float radius = 0.4f;
    float maxRadius = 6.0f;      // 水波 6m / 二阶段火圈外扩 ~7.5m
    float expandSpeed = 5.0f;    // m/s 扩散速度
    float bandWidth = 0.65f;     // 环带半厚 m
    float minJumpClearance = 0.35f; // 跳跃躲避所需脚底离地面高度（m）
    bool active = true;
    bool consumedHit = false;    // 已结算过一次命中（或已被玩家翻滚穿过消耗）

    bool finished() const { return !active || radius > maxRadius + bandWidth + 0.1f; }
    float lifeAlpha() const {
        if (maxRadius <= startRadius) return 0.0f;
        const float frac = (radius - startRadius) / (maxRadius - startRadius);
        return std::max(0.0f, 1.0f - frac * 0.85f);
    }
};

// 推进环波；返回值表示本帧是否新命中玩家（需要由会话扣血/播放受击，只返回一次 true）。
inline bool stepRingWave(RingWave& w, float dt, const glm::vec3& playerFeet, float bodyRadius,
                         float groundZ, bool playerInvulnerable, bool contactAllowed = false)
{
    if (!w.active) return false;
    w.radius += w.expandSpeed * std::max(0.0f, dt);
    if (w.finished()) {
        w.active = false;
        return false;
    }
    if (w.consumedHit) return false;
    // 贴身高差太大不命中（上下层隔离）
    if (std::fabs(playerFeet.z - w.center.z) > 1.6f) return false;
    const float dx = playerFeet.x - w.center.x, dy = playerFeet.y - w.center.y;
    const float dist = std::sqrt(dx * dx + dy * dy);
    const float band = w.bandWidth + bodyRadius * 0.5f;
    const bool inBand = std::fabs(dist - w.radius) <= band;
    // 若玩家站在环内近距离且环已超过玩家并远离、或刚生成贴脸时按接触判定（仅 contactAllowed）
    const bool contact = contactAllowed && w.radius < 1.2f && dist < w.radius;
    if (!inBand && !contact) return false;

    const bool airborneClear = (playerFeet.z - groundZ) >= w.minJumpClearance;
    if (playerInvulnerable || airborneClear) {
        // 玩家在环波穿过身体期间处于无敌/跳跃：等环完全掠过玩家后再标记消耗，避免落地瞬间被同一环尾判中。
        // 简单规则：只有当环内缘越过玩家（w.radius - band > dist）才算穿身过去。
        if (w.radius - band > dist) w.consumedHit = true;
        return false;
    }
    w.consumedHit = true;
    return true;
}

} // namespace game
