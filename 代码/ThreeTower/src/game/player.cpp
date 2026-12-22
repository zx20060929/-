#include "game/player.h"

#include "game/collision.h"
#include "game/terrain.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

// 室内网格地面：当新位置在当前可迈步高度（+0.26m）之上还有地面时，视为高台立面阻挡
// （PT-01：防止角色走入视觉台地但没有碰撞的悬空区）。上限约 1.3m，再高则是上层楼板，
// 不影响从悬挑下方通过。
constexpr float kLedgeBlockHeight = 1.3f;

// C2：最短角插值（朝目标 yaw 最多转 maxStep 弧度）。
float turnTowardYaw(float cur, float target, float maxStep)
{
    float d = target - cur;
    d = std::atan2(std::sin(d), std::cos(d));
    if (std::fabs(d) <= maxStep || maxStep <= 0.0f) return target;
    return cur + std::copysign(maxStep, d);
}

} // namespace

PlayerPoseDelta computePlayerPoseDelta(float rollTime, float rollDuration, bool grounded, float airTime,
                                       float velZ, float landSquash, float hurtFlash,
                                       float hurtFlashDuration, bool dead, float deadTime, int castPhase)
{
    PlayerPoseDelta p;
    const float kPi = 3.14159265358979323846f;
    if (dead) {
        // 死亡：0.8s 内倒地（绕本地右轴 90°），身体略下沉。
        const float t = std::clamp(deadTime / 0.8f, 0.0f, 1.0f);
        const float s = t * t * (3.0f - 2.0f * t);
        p.pitch = -s * kPi * 0.5f;
        p.offset.z = -0.12f * s;
        p.scale = glm::vec3(1.0f, 1.0f, 1.0f - 0.04f * s);
        return p;
    }
    // 翻滚：绕前向轴 360°，压低 0.25m。
    if (rollTime > 0.0f && rollDuration > 1.0e-4f) {
        const float prog = std::clamp(1.0f - rollTime / rollDuration, 0.0f, 1.0f);
        p.roll = prog * 2.0f * kPi;
        p.offset.z = -0.25f * std::sin(prog * kPi);
    }
    // 跳跃 / 空中：起跳拉伸，下落轻微拉伸。
    if (!grounded) {
        const float stretch = velZ > 0.0f ? 1.08f : 1.04f;
        p.scale = glm::vec3(1.0f / std::sqrt(stretch), 1.0f / std::sqrt(stretch), stretch);
        p.pitch += 0.05f;
    }
    // 落地压缩（0.12s 内由强到弱）。
    if (landSquash > 0.0f) {
        const float s = std::clamp(landSquash, 0.0f, 1.0f);
        p.scale = glm::vec3(1.0f + 0.07f * s, 1.0f + 0.07f * s, 1.0f - 0.12f * s);
        p.offset.z -= 0.05f * s;
    }
    // 受击：后仰 + 轻微下沉（yaw=0 面朝 -Y，正 pitch 绕 +X 为前倾，后仰需负值）。
    if (hurtFlash > 0.0f && hurtFlashDuration > 1.0e-4f) {
        const float s = std::clamp(hurtFlash / hurtFlashDuration, 0.0f, 1.0f);
        p.pitch -= 0.22f * s;
        p.offset.z -= 0.03f * s;
    }
    // 施法：蓄力后仰 / 通道前倾（轻微，不抢动作）。
    if (castPhase == 1) {
        p.pitch -= 0.06f;
        p.scale.z *= 1.02f;
    } else if (castPhase == 2) {
        p.pitch += 0.09f;
        p.offset.z += 0.02f;
    }
    (void)airTime;
    return p;
}

bool PlayerController::init(const Terrain& terrain, glm::vec3 spawn, std::string& error)
{
    error.clear();
    if (!terrain.loaded()) { error = "player init: terrain not loaded"; return false; }
    terrain_ = &terrain;
    collision_ = nullptr;
    meshGround_ = false;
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

void PlayerController::resetAt(glm::vec3 spawn, float groundZ, float yaw)
{
    if (!terrain_) return;

    float x = spawn.x;
    float y = spawn.y;
    if (!meshGround_) {
        const float margin = config_.boundsMargin;
        x = std::clamp(x, terrain_->xMin() + margin, terrain_->xMax() - margin);
        y = std::clamp(y, terrain_->yMin() + margin, terrain_->yMax() - margin);
        groundZ = terrain_->heightAt(x, y);
    }

    state_ = PlayerState{};
    state_.pos = glm::vec3(x, y, groundZ);
    state_.yaw = yaw;
    state_.grounded = true;
    coyote_ = config_.coyoteTime;
    jumpTimer_ = 0.0f;
}

void PlayerController::setCollision(CollisionWorld* world, bool meshGround)
{
    collision_ = world;
    meshGround_ = meshGround;
}

void PlayerController::step(float dt, const PlayerInput& input)
{
    if (!terrain_ || dt <= 0.0f) return;

    state_.blockedBySlope = false;

    if (input.jump) jumpTimer_ = config_.jumpBufferTime;
    else jumpTimer_ = std::max(0.0f, jumpTimer_ - dt);

    if (state_.grounded) coyote_ = config_.coyoteTime;
    else coyote_ = std::max(0.0f, coyote_ - dt);

    glm::vec2 dir(input.move.x, input.move.y);
    const float inLen = glm::length(dir);
    if (inLen > 1.0e-5f) dir /= inLen;
    else dir = glm::vec2(0.0f);

    if (meshGround_) stepMesh(dt, input, dir, inLen);
    else stepTerrain(dt, input, dir, inLen);
}

void PlayerController::stepTerrain(float dt, const PlayerInput& input, const glm::vec2& dir, float inLen)
{
    const float startX = state_.pos.x;
    const float startY = state_.pos.y;
    const float g = config_.gravity;
    const float speed = input.speedOverride > 0.0f ? input.speedOverride : config_.moveSpeed;

    // ---- horizontal velocity (C2：加减速；speedOverride 翻滚保持瞬时) ----
    glm::vec2 curVel(state_.vel.x, state_.vel.y);
    const glm::vec2 targetVel = dir * (inLen > 1.0e-5f ? speed : 0.0f);
    if (input.speedOverride > 0.0f || config_.accel <= 0.0f) {
        curVel = targetVel;
    } else {
        const float accel = state_.grounded ? (inLen > 1.0e-5f ? config_.accel : config_.decel) : config_.airAccel;
        const glm::vec2 delta = targetVel - curVel;
        const float dl = glm::length(delta);
        const float maxDelta = std::max(0.0f, accel) * dt;
        if (dl > maxDelta && dl > 1.0e-6f) curVel += delta / dl * maxDelta;
        else curVel = targetVel;
    }

    // ---- horizontal movement ----
    float nx = state_.pos.x + curVel.x * dt + input.externalDisplacement.x;
    float ny = state_.pos.y + curVel.y * dt + input.externalDisplacement.y;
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
            curVel = glm::vec2(0.0f);
        } else {
            state_.pos.x = nx;
            state_.pos.y = ny;
            const float drop = state_.pos.z - hNext;
            if (drop > config_.maxGroundSnapDown) {
                // B14：走出悬崖/陡坎时保持原高度并进入下落，不再瞬移贴地。
                state_.grounded = false;
                state_.airTime = 0.0f;
                state_.vel.z = 0.0f;
            } else {
                state_.pos.z = hNext;
            }
            movedHorizontally = moveDist > 1.0e-6f;
        }
    } else {
        state_.pos.x = nx;
        state_.pos.y = ny;
        movedHorizontally = moveDist > 1.0e-6f;
    }
    if (inLen > 1.0e-5f) {
        const float targetYaw = std::atan2(dir.x, -dir.y);
        const float maxStep = config_.turnRateDeg > 0.0f ? glm::radians(config_.turnRateDeg) * dt : 1.0e9f;
        state_.yaw = turnTowardYaw(state_.yaw, targetYaw, maxStep);
    }
    // ---- vertical movement ----
    if (state_.grounded) {
        if (jumpTimer_ > 0.0f && coyote_ > 0.0f) {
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
            const glm::vec3 gn = terrain_->normalAt(state_.pos.x, state_.pos.y);
            const float slopeDeg = glm::degrees(std::acos(glm::clamp(gn.z, 0.0f, 1.0f)));
            state_.pos.z = ground;
            state_.vel.z = 0.0f;
            if (slopeDeg > config_.maxSlopeDeg) {
                // B14：陡坡无法站立——贴坡面但不落地，防止借跳跃吸附爬上超限陡坡。
                state_.grounded = false;
            } else {
                state_.grounded = true;
                state_.airTime = 0.0f;
            }
        }
    }
    // ---- building / fortress COL_* walls (M1b); no-op for M1a when no collision world is bound ----
    if (collision_ && !collision_->empty()) {
        bool hitCeiling = false;
        collision_->resolveCapsule(state_.pos, config_.radius, config_.height, state_.vel,
                                   state_.grounded, hitCeiling);
        if (state_.grounded) {
            // keep feet on the terrain after a horizontal push
            state_.pos.z = terrain_->heightAt(state_.pos.x, state_.pos.y);
        }
    }
    // C2：按最终实际位移更新速度（边界 clamp / 墙体推离后不残留向外速度与全速动画）。
    const float invDt = dt > 1.0e-6f ? 1.0f / dt : 0.0f;
    const glm::vec2 actual((state_.pos.x - startX - input.externalDisplacement.x) * invDt,
                           (state_.pos.y - startY - input.externalDisplacement.y) * invDt);
    if (state_.grounded && glm::length(actual) < glm::length(curVel) * 0.5f) curVel = actual;
    state_.vel.x = curVel.x;
    state_.vel.y = curVel.y;
    state_.speed = state_.grounded ? glm::length(actual) : glm::length(curVel);
    (void)movedHorizontally;
}

void PlayerController::stepMesh(float dt, const PlayerInput& input, const glm::vec2& dir, float inLen)
{
    const float startX = state_.pos.x;
    const float startY = state_.pos.y;
    const float g = config_.gravity;
    const float speed = input.speedOverride > 0.0f ? input.speedOverride : config_.moveSpeed;
    const bool hasWorld = collision_ && !collision_->empty();

    // ---- horizontal velocity (C2：加减速；speedOverride 翻滚保持瞬时) ----
    glm::vec2 curVel(state_.vel.x, state_.vel.y);
    const glm::vec2 targetVel = dir * (inLen > 1.0e-5f ? speed : 0.0f);
    if (input.speedOverride > 0.0f || config_.accel <= 0.0f) {
        curVel = targetVel;
    } else {
        const float accel = state_.grounded ? (inLen > 1.0e-5f ? config_.accel : config_.decel) : config_.airAccel;
        const glm::vec2 delta = targetVel - curVel;
        const float dl = glm::length(delta);
        const float maxDelta = std::max(0.0f, accel) * dt;
        if (dl > maxDelta && dl > 1.0e-6f) curVel += delta / dl * maxDelta;
        else curVel = targetVel;
    }

    // ---- horizontal movement on mesh ground ----
    const float nx = state_.pos.x + curVel.x * dt + input.externalDisplacement.x;
    const float ny = state_.pos.y + curVel.y * dt + input.externalDisplacement.y;
    bool movedHorizontally = false;
    if (state_.grounded) {
        const float oldZ = state_.pos.z;
        float supZ = oldZ;
        glm::vec3 supN(0.0f, 0.0f, 1.0f);
        const bool hasSup = hasWorld && collision_->groundAt(nx, ny, oldZ - 0.40f, oldZ + 0.26f, supZ, supN);
        if (!hasSup) {
            // 高台立面阻挡：上方（≤1.3m）还有地面 => 前方是实心台面边缘，不允许走入；
            // 否则才是真正走出平台边缘，开始下落。
            float ledgeZ = 0.0f;
            glm::vec3 ledgeN(0.0f, 0.0f, 1.0f);
            const bool hasLedge =
                hasWorld && collision_->groundAt(nx, ny, oldZ + 0.26f + 1.0e-3f, oldZ + kLedgeBlockHeight,
                                                 ledgeZ, ledgeN);
            if (hasLedge) {
                state_.blockedBySlope = true;
                curVel = glm::vec2(0.0f);
            } else {
                // Walked off a ledge: keep moving and start falling.
                state_.pos.x = nx;
                state_.pos.y = ny;
                state_.grounded = false;
                movedHorizontally = true;
            }
        } else {
            const float rise = supZ - oldZ;
            const float slopeDeg = glm::degrees(std::acos(glm::clamp(std::fabs(supN.z), 0.0f, 1.0f)));
            if (rise > 0.02f && slopeDeg > config_.maxSlopeDeg) {
                state_.blockedBySlope = true;
                curVel = glm::vec2(0.0f);
            } else {
                state_.pos.x = nx;
                state_.pos.y = ny;
                state_.pos.z = supZ;
                movedHorizontally = true;
            }
        }
    } else {
        state_.pos.x = nx;
        state_.pos.y = ny;
        movedHorizontally = true;
    }
    if (inLen > 1.0e-5f) {
        const float targetYaw = std::atan2(dir.x, -dir.y);
        const float maxStep = config_.turnRateDeg > 0.0f ? glm::radians(config_.turnRateDeg) * dt : 1.0e9f;
        state_.yaw = turnTowardYaw(state_.yaw, targetYaw, maxStep);
    }
    // ---- wall / ceiling push-out ----
    if (hasWorld) {
        bool hitCeiling = false;
        collision_->resolveCapsule(state_.pos, config_.radius, config_.height, state_.vel,
                                   state_.grounded, hitCeiling);
    }

    // ---- vertical movement ----
    if (state_.grounded) {
        if (jumpTimer_ > 0.0f && coyote_ > 0.0f) {
            const float gdt = g * dt;
            state_.vel.z = 0.5f * (gdt + std::sqrt(gdt * gdt + 8.0f * g * config_.jumpHeight));
            state_.grounded = false;
            state_.airTime = 0.0f;
            jumpTimer_ = 0.0f;
            coyote_ = 0.0f;
        } else {
            state_.vel.z = 0.0f;
        }
    }
    if (!state_.grounded) {
        const float oldZ = state_.pos.z;
        state_.vel.z -= g * dt;
        state_.pos.z += state_.vel.z * dt;
        state_.airTime += dt;
        if (state_.vel.z <= 0.0f && hasWorld) {
            float supZ = oldZ;
            glm::vec3 supN(0.0f, 0.0f, 1.0f);
            if (collision_->groundAt(state_.pos.x, state_.pos.y, oldZ - 500.0f, oldZ + 0.05f, supZ, supN) &&
                state_.pos.z <= supZ) {
                state_.pos.z = supZ;
                state_.vel.z = 0.0f;
                state_.grounded = true;
                state_.airTime = 0.0f;
            }
        }
        if (hasWorld) {
            bool hitCeiling = false;
            collision_->resolveCapsule(state_.pos, config_.radius, config_.height, state_.vel,
                                       state_.grounded, hitCeiling);
        }
    }
    // C2：按最终实际位移更新速度（墙推离 / 台面阻挡后不残留全速）。
    const float invDt = dt > 1.0e-6f ? 1.0f / dt : 0.0f;
    const glm::vec2 actual((state_.pos.x - startX - input.externalDisplacement.x) * invDt,
                           (state_.pos.y - startY - input.externalDisplacement.y) * invDt);
    if (state_.grounded && glm::length(actual) < glm::length(curVel) * 0.5f) curVel = actual;
    state_.vel.x = curVel.x;
    state_.vel.y = curVel.y;
    state_.speed = state_.grounded ? glm::length(actual) : glm::length(curVel);
    (void)movedHorizontally;
}

} // namespace game
