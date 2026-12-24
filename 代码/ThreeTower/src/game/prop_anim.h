// 世界空间枢轴变换工具：所有 delta 左乘 item.baseModel（引擎 Z-up 世界坐标），
// 与 scene.cpp 中 model = pose.delta * model 的约定一致。
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace game {

// 绕世界坐标 pivot、绕 axis 方向旋转 angleRad 的刚体变换矩阵（pivot 点自身保持不动）。
inline glm::mat4 pivotRotateAround(const glm::vec3& pivot, const glm::vec3& axis, float angleRad)
{
    if (glm::length(axis) < 1.0e-6f) return glm::mat4(1.0f);
    const glm::vec3 a = glm::normalize(axis);
    return glm::translate(glm::mat4(1.0f), pivot) *
           glm::rotate(glm::mat4(1.0f), angleRad, a) *
           glm::translate(glm::mat4(1.0f), -pivot);
}

// 以 worldBasePivot 为基准沿世界 Z 缩放（底点不动，用于水桶水面/水柱高度变化）。
inline glm::mat4 scaleZFromPivot(const glm::vec3& baseBottomPivot, float scaleZ)
{
    return glm::translate(glm::mat4(1.0f), baseBottomPivot) *
           glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, scaleZ)) *
           glm::translate(glm::mat4(1.0f), -baseBottomPivot);
}

// NPC / 整体道具根变换：绕旧脚点 homeFoot 旋转 yawRad，再平移到 newFoot。
inline glm::mat4 actorRootDelta(const glm::vec3& homeFoot, const glm::vec3& newFoot, float yawRad)
{
    return glm::translate(glm::mat4(1.0f), newFoot) *
           glm::rotate(glm::mat4(1.0f), yawRad, glm::vec3(0.0f, 0.0f, 1.0f)) *
           glm::translate(glm::mat4(1.0f), -homeFoot);
}

// G4：无 E 轴井式升降台纯逻辑状态机（S1 升降台与 S2 水井浮台共用）。
// 行为：通电后玩家站上一层的平台并停留 boardingDwell 秒自动上行到二层停靠位；
// 到站后玩家须先走下平台一次（防止刚下客又被带走），再次站回平台停留即自动下行；
// 若平台停在高处而玩家在一层井口附近召唤区且不在平台上，自动降回一层登船位接人。
// value 在 [bottomV, topV] 部件归一值域内平滑移动；调用方负责 partValue/COL 同步与载人位移。
struct ShaftLiftController {
    float value = 0.0f;
    float target = 0.0f;
    float dwell = 0.0f;
    bool leftSinceArrival = true;
    bool moving = false;

    void reset(float startV) {
        value = startV;
        target = startV;
        dwell = 0.0f;
        leftSinceArrival = true;
        moving = false;
    }

    void requestTarget(float vTarget) {
        target = vTarget;
        moving = true;
    }

    static float topZAt(float v, float bottomV, float topV, float bottomTopZ, float topTopZ) {
        const float span = std::max(1.0e-4f, topV - bottomV);
        const float u = std::clamp((v - bottomV) / span, 0.0f, 1.0f);
        return bottomTopZ + (topTopZ - bottomTopZ) * u;
    }

    bool onBoard(const glm::vec3& p, float topZ, const glm::vec2& centerXY,
                 const glm::vec2& halfXY) const {
        return std::fabs(p.x - centerXY.x) <= halfXY.x &&
               std::fabs(p.y - centerXY.y) <= halfXY.y &&
               std::fabs(p.z - topZ) <= 0.45f;
    }

    void tick(float dt, bool powered, float bottomV, float topV,
              float bottomTopZ, float topTopZ, const glm::vec2& centerXY,
              const glm::vec2& halfXY, const glm::vec3& playerPos,
              float speedZ, float dwellSec) {
        if (!(dt > 0.0f)) return;
        const float spanV = std::max(1.0e-4f, topV - bottomV);
        const float spanZ = std::max(0.1f, topTopZ - bottomTopZ);
        const float maxStepV = (speedZ / spanZ) * spanV * dt;

        if (!powered) {
            value = std::max(bottomV, value - maxStepV);
            target = value;
            moving = false;
            dwell = 0.0f;
            leftSinceArrival = true;
            return;
        }

        if (moving) {
            const float step = (target > value) ? std::min(target - value, maxStepV)
                                                : std::max(target - value, -maxStepV);
            value += step;
            if (std::fabs(value - target) <= 1.0e-5f) {
                value = target;
                moving = false;
                dwell = 0.0f;
                const float tZ = topZAt(value, bottomV, topV, bottomTopZ, topTopZ);
                leftSinceArrival = !onBoard(playerPos, tZ, centerXY, halfXY);
            }
            return;
        }

        const float topZ = topZAt(value, bottomV, topV, bottomTopZ, topTopZ);
        const bool riding = onBoard(playerPos, topZ, centerXY, halfXY);
        const bool atBottom = std::fabs(value - bottomV) <= 1.0e-3f;
        const bool atTop = std::fabs(value - topV) <= 1.0e-3f;
        if (!atBottom && !atTop) {
            requestTarget(bottomV);
            return;
        }
        if (!riding) {
            leftSinceArrival = true;
            dwell = 0.0f;
        } else if (leftSinceArrival) {
            dwell += dt;
            if (dwell >= dwellSec) {
                dwell = 0.0f;
                requestTarget(atBottom ? topV : bottomV);
                return;
            }
        }
        // 一层井口附近自动召台接人（平台在高处且当前未在运行）
        if (atTop && !riding && playerPos.z < bottomTopZ + 2.4f &&
            std::fabs(playerPos.x - centerXY.x) <= halfXY.x + 1.0f &&
            std::fabs(playerPos.y - centerXY.y) <= halfXY.y + 1.0f) {
            dwell = 0.0f;
            leftSinceArrival = true;
            requestTarget(bottomV);
        }
    }
};

} // namespace game
