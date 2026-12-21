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
    float moveSpeed = 6.0f;       // m/s (design: run 6 m/s)
    float jumpHeight = 1.0f;      // m (design: jump 1.0m)
    float gravity = 20.0f;        // m/s^2
    float maxSlopeDeg = 42.0f;    // uphill slope limit
    float maxGroundSnapDown = 0.45f; // 地形模式：单步可贴地下降的最大落差（m），超过则进入下落
    float coyoteTime = 0.10f;     // s
    float jumpBufferTime = 0.12f; // s
    float boundsMargin = 1.0f;    // keep feet inside terrain bounds by this margin (m)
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
