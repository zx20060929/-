// 世界空间枢轴变换工具：所有 delta 左乘 item.baseModel（引擎 Z-up 世界坐标），
// 与 scene.cpp 中 model = pose.delta * model 的约定一致。
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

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

} // namespace game
