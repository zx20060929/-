// Capsule-style character controller (M1a terrain + M1b mesh collision).
// Feet position is the origin; Z up (Blender world).
// - Terrain mode: ground height from the 16-bit heightmap + optional COL_* wall push-out.
// - Mesh mode (indoor): floors / stairs / walls from collision triangles (COL_*), incl. dynamic COL_PART_*.
#pragma once

#include <glm/glm.hpp>

#include <string>

namespace game {

class CollisionWorld;
class Terrain;

struct PlayerInput {
    glm::vec2 move{0.0f, 0.0f};   // desired world-XY direction; normalized by the controller
    glm::vec2 externalDisplacement{0.0f, 0.0f}; // extra movement resolved with this step's collision
    bool jump = false;            // pressed-edge this step (buffered internally)
    float speedOverride = 0.0f;   // >0: overrides moveSpeed this step (roll / special movement)
};

struct PlayerConfig {
    float radius = 0.4f;          // capsule radius (m)
    float height = 1.7f;          // capsule height (m)
    float moveSpeed = 6.0f;       // m/s（玩法设计 §4.1 初始值；会话由 player.json moveSpeed 覆盖）
    float jumpHeight = 1.0f;      // m (design: jump 1.0m)
    float gravity = 20.0f;        // m/s^2
    float maxSlopeDeg = 42.0f;    // uphill slope limit
    float maxGroundSnapDown = 0.45f; // 地形模式：单步可贴地下降的最大落差（m），超过则进入下落
    float coyoteTime = 0.10f;     // s
    float jumpBufferTime = 0.12f; // s
    float boundsMargin = 1.0f;    // keep feet inside terrain bounds by this margin (m)
    // C2：加减速与朝向角速度（accel <= 0 回退到旧的瞬时速度行为）
    float accel = 50.0f;          // 地面加速 m/s^2（0→90% 速度约 0.108s）
    float decel = 60.0f;          // 地面减速 m/s^2
    float airAccel = 20.0f;       // 空中加速 m/s^2
    float turnRateDeg = 720.0f;   // 朝向角速度上限 deg/s（<=0 = 瞬时）
};

struct PlayerState {
    glm::vec3 pos{0.0f, 0.0f, 10.0f}; // feet (bottom center) in Blender world
    glm::vec3 vel{0.0f};              // m/s
    float yaw = 0.0f;                 // 0 = facing -Y (south); atan2(dir.x, -dir.y)
    bool grounded = true;
    bool blockedBySlope = false;      // true on steps where uphill movement was rejected
    float speed = 0.0f;               // horizontal speed (m/s)
    float airTime = 0.0f;
};

// C1：程序化主角姿态（主角只有 Idle/Walk/Run 三个 clip，翻滚/跳跃/受击/死亡/施法用附加变换表现）。
struct PlayerPoseDelta {
    float pitch = 0.0f;        // 绕本地右轴（前后倾 / 倒地），弧度
    float roll = 0.0f;         // 绕本地前向轴（翻滚），弧度
    glm::vec3 scale{1.0f};     // 局部缩放（起跳拉伸 / 落地压缩）
    glm::vec3 offset{0.0f};    // 世界偏移（米）
};

// 纯逻辑姿态计算（会话写入 SkinnedInstance 附加变换，自检可断言各状态姿态不同）。
// rollTime/rollDuration: 翻滚剩余与总时长；landSquash: 落地压缩剩余 0..1；
// hurtFlash/hurtFlashDuration: 受击闪白剩余/总时长；dead/deadTime: 死亡与已死亡时长；castPhase: 0/1/2。
PlayerPoseDelta computePlayerPoseDelta(float rollTime, float rollDuration, bool grounded, float airTime,
                                       float velZ, float landSquash, float hurtFlash,
                                       float hurtFlashDuration, bool dead, float deadTime, int castPhase);

class PlayerController {
public:
    bool init(const Terrain& terrain, glm::vec3 spawn, std::string& error);
    void reset(glm::vec3 spawn);
    // Explicit spawn height / yaw (used by scene transitions & indoor spawns).
    void resetAt(glm::vec3 spawn, float groundZ, float yaw = 0.0f);

    // Enables triangle collision. meshGround=true uses the collision mesh as the floor (indoor).
    void setCollision(CollisionWorld* world, bool meshGround);
    bool meshGround() const { return meshGround_; }

    void step(float dt, const PlayerInput& input);

    const PlayerState& state() const { return state_; }
    PlayerState& state() { return state_; }
    const PlayerConfig& config() const { return config_; }
    PlayerConfig& config() { return config_; }

private:
    void stepTerrain(float dt, const PlayerInput& input, const glm::vec2& dir, float inLen);
    void stepMesh(float dt, const PlayerInput& input, const glm::vec2& dir, float inLen);

    const Terrain* terrain_ = nullptr;
    CollisionWorld* collision_ = nullptr;
    bool meshGround_ = false;
    PlayerConfig config_;
    PlayerState state_;
    float coyote_ = 0.0f;
    float jumpTimer_ = 0.0f;
};

} // namespace game
