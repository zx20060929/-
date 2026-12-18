#include "game/player.h"

#include "game/terrain.h"

#include <algorithm>
#include <cmath>

namespace game {

bool PlayerController::init(const Terrain& terrain, glm::vec3 spawn, std::string& error)
{
    error.clear();
    if (!terrain.loaded()) { error = "player init: terrain not loaded"; return false; }
    terrain_ = &terrain;
    reset(spawn);
    return true;
}

void PlayerController::reset(glm::vec3 spawn)
{
    if (!terrain_) return;
    const float margin = config_.boundsMargin;
    const float minX = terrain_->xMin() + margin;
    const float maxX = terrain_->xMax() - margin;
    const float minY = terrain_->yMin() + margin;
    const float maxY = terrain_->yMax() - margin;
    const float x = std::clamp(spawn.x, minX, maxX);
    const float y = std::clamp(spawn.y, minY, maxY);
    state_ = PlayerState{};
    state_.pos = glm::vec3(x, y, terrain_->heightAt(x, y));
    state_.yaw = 0.0f;
    state_.grounded = true;
    coyote_ = config_.coyoteTime;
    jumpTimer_ = 0.0f;
}

void PlayerController::step(float dt, const PlayerInput& input)
{
    if (!terrain_ || dt <= 0.0f) return;

    const float g = config_.gravity;
    state_.blockedBySlope = false;

    if (input.jump) jumpTimer_ = config_.jumpBufferTime;
    else jumpTimer_ = std::max(0.0f, jumpTimer_ - dt);

    if (state_.grounded) coyote_ = config_.coyoteTime;
    else coyote_ = std::max(0.0f, coyote_ - dt);

    glm::vec2 dir(input.move.x, input.move.y);
    const float inLen = glm::length(dir);
    if (inLen > 1.0e-5f) dir /= inLen;
    else dir = glm::vec2(0.0f);

    // ---- horizontal movement ----
    float nx = state_.pos.x + dir.x * config_.moveSpeed * dt;
    float ny = state_.pos.y + dir.y * config_.moveSpeed * dt;
    const float margin = config_.boundsMargin;
    nx = std::clamp(nx, terrain_->xMin() + margin, terrain_->xMax() - margin);
    ny = std::clamp(ny, terrain_->yMin() + margin, terrain_->yMax() - margin);
    const float moveDist = std::sqrt((nx - state_.pos.x) * (nx - state_.pos.x) + (ny - state_.pos.y) * (ny - state_.pos.y));

    bool movedHorizontally = false;
    if (state_.grounded) {
        const float hNext = terrain_->heightAt(nx, ny);
        const float rise = hNext - state_.pos.z;
        float slopeDeg = 0.0f;
        if (moveDist > 1.0e-6f) slopeDeg = glm::degrees(std::atan2(rise, moveDist));
        if (moveDist > 1.0e-6f && slopeDeg > config_.maxSlopeDeg) {
            state_.blockedBySlope = true;
            nx = state_.pos.x;
            ny = state_.pos.y;
        } else {
            state_.pos.x = nx;
            state_.pos.y = ny;
            state_.pos.z = hNext;
            movedHorizontally = moveDist > 1.0e-6f;
        }
    } else {
        state_.pos.x = nx;
        state_.pos.y = ny;
        movedHorizontally = moveDist > 1.0e-6f;
    }
    if (inLen > 1.0e-5f) state_.yaw = std::atan2(dir.x, -dir.y);
    state_.speed = (inLen > 1.0e-5f && (state_.grounded ? movedHorizontally : true)) ? config_.moveSpeed : 0.0f;

    // ---- vertical movement ----
    if (state_.grounded) {
        if (jumpTimer_ > 0.0f && coyote_ > 0.0f) {
            // Discrete (semi-implicit Euler) launch speed chosen so the apex is jumpHeight.
            const float gdt = g * dt;
            state_.vel.z = 0.5f * (gdt + std::sqrt(gdt * gdt + 8.0f * g * config_.jumpHeight));
            state_.grounded = false;
            state_.airTime = 0.0f;
            jumpTimer_ = 0.0f;
            coyote_ = 0.0f;
        } else {
            state_.vel.z = 0.0f;
            state_.pos.z = terrain_->heightAt(state_.pos.x, state_.pos.y);
        }
    }
    if (!state_.grounded) {
        state_.vel.z -= g * dt;
        state_.pos.z += state_.vel.z * dt;
        state_.airTime += dt;
        const float ground = terrain_->heightAt(state_.pos.x, state_.pos.y);
        if (state_.pos.z <= ground) {
            state_.pos.z = ground;
            state_.vel.z = 0.0f;
            state_.grounded = true;
            state_.airTime = 0.0f;
        }
    }
    if (state_.grounded) state_.vel.x = state_.vel.y = 0.0f;
}

} // namespace game
