// Capsule-style character controller on the terrain heightfield (M1a).
// Feet position is the origin; Z up (Blender world). No wall collision yet (see M1b).
#pragma once

#include <glm/glm.hpp>

#include <string>

namespace game {

class Terrain;

struct PlayerInput {
    glm::vec2 move{0.0f, 0.0f};   // desired world-XY direction; normalized by the controller
    bool jump = false;            // pressed-edge this step (buffered internally)
};

struct PlayerConfig {
    float radius = 0.4f;          // capsule radius (m)
    float height = 1.7f;          // capsule height (m)
    float moveSpeed = 6.0f;       // m/s (design: run 6 m/s)
    float jumpHeight = 1.0f;      // m (design: jump 1.0m)
    float gravity = 20.0f;        // m/s^2
    float maxSlopeDeg = 42.0f;    // uphill slope limit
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
    void step(float dt, const PlayerInput& input);

    const PlayerState& state() const { return state_; }
    PlayerState& state() { return state_; }
    const PlayerConfig& config() const { return config_; }
    PlayerConfig& config() { return config_; }

private:
    const Terrain* terrain_ = nullptr;
    PlayerConfig config_;
    PlayerState state_;
    float coyote_ = 0.0f;
    float jumpTimer_ = 0.0f;
};

} // namespace game
