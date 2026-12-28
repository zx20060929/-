// 外景骑帚飞行纯逻辑状态机与运动学（无 GL / GLFW 依赖）。
// 规格：docs/游玩体验优化方案.md §9。
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

enum class BroomState : unsigned char { Dismounted, Mounting, Riding, Dismounting };

struct BroomParams {
    float cruiseSpeed = 14.0f;
    float boostSpeed = 24.0f;
    float accel = 22.0f;
    float decel = 18.0f;
    float yawTurnK = 7.0f;
    float cruiseAltitude = 3.5f;
    float verticalSpeed = 8.0f;
    float cruiseReturnMaxSpeed = 4.0f;
    float minClearance = 0.9f;
    float maxAboveTerrain = 38.0f;
    float maxWorldZ = 80.0f;
    float boundaryXY = 145.0f;
    float boundarySoftBand = 12.0f;
    float mountDuration = 0.45f;
    float dismountDuration = 0.3f;
    float landOnCDistance = 1.6f;       // 离地 <= minClearance + 此值 且按住 C 自动收帚落地
};

struct BroomInput {
    glm::vec2 moveWorld{0.0f};   // 世界 XY 移动意图（相机相对转换后，未归一化）
    bool ascendHeld = false;     // Space
    bool descendHeld = false;    // C
    bool boostHeld = false;      // Shift
    bool summonPressed = false;  // F
    bool interactPressed = false;// E（骑帚时仅落地收帚）
};

struct BroomWorldQuery {
    std::function<float(float, float)> terrainHeight;
    // 从 a 到 b 用半径 radius 球体扫掠静态障碍（COL 建筑/树木圆柱）；返回 true 表示被挡，写安全 outPos 与 outNormal。
    std::function<bool(const glm::vec3& a, const glm::vec3& b, float radius, glm::vec3& outPos,
                       glm::vec3& outNormal)> sweepObstacles;
    // 深水/致命坠落危险区判定（用于自动收帚保护）。
    std::function<bool(const glm::vec3& pos)> hazardousBelow;
};

struct BroomTickResult {
    bool landedOnGround = false;        // 本 tick 完成落地（Dismounting→Dismounted）
    bool autoLanded = false;            // 因 Boss 缓冲圈 / E / F / 低处按 C / 危险而收帚
    bool autoLandByBoss = false;
    bool boundaryPushed = false;        // 越界或边界回推中（节流提示用）
    bool ceilingReached = false;
    bool hitObstacle = false;
};

class BroomRuntime {
public:
    void configure(const BroomParams& p) { params_ = p; }
    const BroomParams& params() const { return params_; }

    void reset(const glm::vec3& footPos = glm::vec3(0.0f)); // 立即回 Dismounted，清速度

    // 尝试开始唤出骑帚（调用方已检查仅外景、无 Boss 战内、无模态）。成功进入 Mounting 返回 true。
    bool requestMount(const glm::vec3& currentFootPos);
    // 立即进入 Dismounting（0.3s 后落回下方地面）或直接落到当前最近安全地面（instant=true）。
    void forceDismount(bool instant = false);
    bool ridingOrTransitioning() const { return state_ != BroomState::Dismounted; }

    // 固定步长推进。contextAllowed=false 时立即 forceDismount(true)。
    BroomTickResult tick(float dt, const BroomInput& in, const BroomWorldQuery& world,
                         bool contextAllowed, bool bossBufferZone);

    BroomState state() const { return state_; }
    const glm::vec3& pos() const { return pos_; }          // 骑乘座位/角色参考点（飞行中离地高度）
    const glm::vec3& velocity() const { return vel_; }
    float yaw() const { return yaw_; }                     // 水平航向：0 朝 -Y，向量 (sin(yaw), -cos(yaw))
    float pitchTiltRad() const { return pitchTiltRad_; }   // 加速前倾角（视觉用）
    float horizontalSpeed() const;
    float altitudeAboveGround(const BroomWorldQuery& world) const;
    float flightTime() const { return flightTime_; }

private:
    float groundAt(const BroomWorldQuery& world, float x, float y, float fallbackZ) const;
    float safeGroundHeight(const BroomWorldQuery& world, float x, float y, float aroundZ) const;

    BroomParams params_;
    BroomState state_ = BroomState::Dismounted;
    glm::vec3 pos_{0.0f};
    glm::vec3 vel_{0.0f};
    float yaw_ = 0.0f;
    float stateTime_ = 0.0f;
    float flightTime_ = 0.0f;
    float pitchTiltRad_ = 0.0f;
};

void runBroomSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check);

} // namespace game
