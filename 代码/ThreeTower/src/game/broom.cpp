#include "game/broom.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

float horizontalLength(const glm::vec2& v)
{
    return std::sqrt(v.x * v.x + v.y * v.y);
}

float wrapAngle(float a)
{
    return std::atan2(std::sin(a), std::cos(a));
}

} // namespace

void BroomRuntime::reset(const glm::vec3& footPos)
{
    state_ = BroomState::Dismounted;
    pos_ = footPos;
    vel_ = glm::vec3(0.0f);
    stateTime_ = 0.0f;
    flightTime_ = 0.0f;
    pitchTiltRad_ = 0.0f;
}

bool BroomRuntime::requestMount(const glm::vec3& currentFootPos)
{
    if (state_ != BroomState::Dismounted) return false;
    state_ = BroomState::Mounting;
    pos_ = currentFootPos;
    vel_ = glm::vec3(0.0f);
    stateTime_ = 0.0f;
    flightTime_ = 0.0f;
    pitchTiltRad_ = 0.0f;
    return true;
}

void BroomRuntime::forceDismount(bool instant)
{
    if (instant) {
        state_ = BroomState::Dismounted;
        vel_ = glm::vec3(0.0f);
        stateTime_ = 0.0f;
        pitchTiltRad_ = 0.0f;
        return;
    }
    if (state_ == BroomState::Dismounted) return;
    state_ = BroomState::Dismounting;
    stateTime_ = 0.0f;
}

float BroomRuntime::groundAt(const BroomWorldQuery& world, float x, float y, float fallbackZ) const
{
    return world.terrainHeight ? world.terrainHeight(x, y) : fallbackZ;
}

float BroomRuntime::safeGroundHeight(const BroomWorldQuery& world, float x, float y, float aroundZ) const
{
    return groundAt(world, x, y, aroundZ);
}

float BroomRuntime::horizontalSpeed() const
{
    return std::sqrt(vel_.x * vel_.x + vel_.y * vel_.y);
}

float BroomRuntime::altitudeAboveGround(const BroomWorldQuery& world) const
{
    if (!world.terrainHeight) return 0.0f;
    return std::max(0.0f, pos_.z - world.terrainHeight(pos_.x, pos_.y));
}

BroomTickResult BroomRuntime::tick(float dt, const BroomInput& in, const BroomWorldQuery& world,
                                   bool contextAllowed, bool bossBufferZone)
{
    BroomTickResult result;
    dt = (dt > 0.0f && std::isfinite(dt)) ? dt : 0.0f;

    if (!contextAllowed) {
        const float zBefore = pos_.z;
        forceDismount(true);
        pos_.z = safeGroundHeight(world, pos_.x, pos_.y, zBefore);
        result.landedOnGround = true;
        result.autoLanded = true;
        return result;
    }

    if (state_ == BroomState::Dismounted) {
        vel_ = glm::vec3(0.0f);
        return result;
    }

    if (state_ == BroomState::Mounting) {
        if (in.summonPressed) {
            const float zBefore = pos_.z;
            forceDismount(true);
            pos_.z = safeGroundHeight(world, pos_.x, pos_.y, zBefore);
            result.landedOnGround = true;
            result.autoLanded = true;
            return result;
        }

        stateTime_ += dt;
        const float hs = horizontalSpeed();
        const float newHs = std::max(0.0f, hs - params_.decel * dt);
        if (hs > 1.0e-6f) {
            vel_.x *= newHs / hs;
            vel_.y *= newHs / hs;
        } else {
            vel_.x = vel_.y = 0.0f;
        }
        vel_.z = 0.0f;
        pos_.x += vel_.x * dt;
        pos_.y += vel_.y * dt;

        const float ground = groundAt(world, pos_.x, pos_.y, pos_.z - params_.cruiseAltitude);
        const float targetZ = ground + params_.cruiseAltitude;
        pos_.z += (targetZ - pos_.z) * (1.0f - std::exp(-10.0f * dt));
        pitchTiltRad_ += (glm::radians(4.0f) - pitchTiltRad_) * (1.0f - std::exp(-10.0f * dt));

        if (stateTime_ + 1.0e-4f >= params_.mountDuration) {
            state_ = BroomState::Riding;
            stateTime_ = 0.0f;
            flightTime_ = 0.0f;
        }
        return result;
    }

    if (state_ == BroomState::Dismounting) {
        const float prevTime = stateTime_;
        stateTime_ += dt;
        const float hs = horizontalSpeed();
        const float newHs = std::max(0.0f, hs - params_.decel * 4.0f * dt);
        if (hs > 1.0e-6f) {
            vel_.x *= newHs / hs;
            vel_.y *= newHs / hs;
        } else {
            vel_.x = vel_.y = 0.0f;
        }
        pos_.x += vel_.x * dt;
        pos_.y += vel_.y * dt;

        const float ground = safeGroundHeight(world, pos_.x, pos_.y, pos_.z);
        const float remain = std::max(params_.dismountDuration - prevTime, dt);
        const float alpha = dt > 0.0f ? std::clamp(dt / remain, 0.0f, 1.0f) : 0.0f;
        pos_.z += (ground - pos_.z) * alpha;
        vel_.z = 0.0f;
        pitchTiltRad_ *= std::exp(-10.0f * dt);

        if (stateTime_ + 1.0e-4f >= params_.dismountDuration) {
            pos_.z = groundAt(world, pos_.x, pos_.y, ground);
            vel_ = glm::vec3(0.0f);
            state_ = BroomState::Dismounted;
            stateTime_ = 0.0f;
            pitchTiltRad_ = 0.0f;
            result.landedOnGround = true;
        }
        return result;
    }

    // Riding
    if (bossBufferZone) {
        const float zBefore = pos_.z;
        forceDismount(true);
        pos_.z = safeGroundHeight(world, pos_.x, pos_.y, zBefore);
        result.landedOnGround = true;
        result.autoLanded = true;
        result.autoLandByBoss = true;
        return result;
    }

    if (in.summonPressed || in.interactPressed) {
        forceDismount(false);
        result.autoLanded = true;
        return result;
    }

    stateTime_ += dt;
    flightTime_ += dt;

    // 水平目标速度：有移动输入按输入方向；无输入但 Shift 加速沿航向前冲；否则减速悬停。
    const glm::vec2 moveInput(in.moveWorld.x, in.moveWorld.y);
    const float moveLen = horizontalLength(moveInput);
    const bool hasMove = moveLen >= 1.0e-3f;
    const glm::vec2 forward(std::sin(yaw_), -std::cos(yaw_));
    const glm::vec2 moveDir = hasMove ? moveInput / moveLen : forward;
    const float targetSpeed = (hasMove || in.boostHeld)
                                  ? (in.boostHeld ? params_.boostSpeed : params_.cruiseSpeed)
                                  : 0.0f;
    const glm::vec2 targetVel = moveDir * targetSpeed;
    const glm::vec2 curVel(vel_.x, vel_.y);
    const glm::vec2 dv = targetVel - curVel;
    const float dvLen = horizontalLength(dv);
    const float curSpeed = horizontalLength(curVel);
    const float rate = (targetSpeed > curSpeed + 1.0e-3f) ? params_.accel : params_.decel;
    if (dvLen > 1.0e-6f) {
        const float stepLen = std::min(dvLen, rate * dt);
        const glm::vec2 nextVel = curVel + dv * (stepLen / dvLen);
        vel_.x = nextVel.x;
        vel_.y = nextVel.y;
    }

    const float hsAfter = horizontalSpeed();
    if (hsAfter > 1.0e-2f) {
        const float targetYaw = std::atan2(vel_.x, -vel_.y);
        yaw_ += wrapAngle(targetYaw - yaw_) * (1.0f - std::exp(-params_.yawTurnK * dt));
    }

    const float targetTilt = glm::radians(in.boostHeld ? 8.0f : 4.0f);
    pitchTiltRad_ += (targetTilt - pitchTiltRad_) * (1.0f - std::exp(-12.0f * dt));

    // 边界柔和回推（在积分前作用于水平速度）。
    const float softLimit = params_.boundaryXY - params_.boundarySoftBand;
    if (std::abs(pos_.x) > softLimit) {
        const float signX = pos_.x > 0.0f ? 1.0f : -1.0f;
        vel_.x -= signX * (std::abs(pos_.x) - softLimit + 1.0f) * 8.0f * dt;
        result.boundaryPushed = true;
    }
    if (std::abs(pos_.y) > softLimit) {
        const float signY = pos_.y > 0.0f ? 1.0f : -1.0f;
        vel_.y -= signY * (std::abs(pos_.y) - softLimit + 1.0f) * 8.0f * dt;
        result.boundaryPushed = true;
    }

    // 垂直速度：手动升降优先，无输入时回归巡航高度。
    float targetVz = 0.0f;
    const float cruiseGround = groundAt(world, pos_.x, pos_.y, pos_.z - params_.cruiseAltitude);
    if (in.ascendHeld && in.descendHeld) {
        targetVz = 0.0f;
    } else if (in.ascendHeld) {
        targetVz = params_.verticalSpeed;
    } else if (in.descendHeld) {
        targetVz = -params_.verticalSpeed;
    } else {
        targetVz = std::clamp((cruiseGround + params_.cruiseAltitude - pos_.z) * 3.0f,
                              -params_.cruiseReturnMaxSpeed, params_.cruiseReturnMaxSpeed);
    }

    // 预测地形时按实际水平位移方向预探；静止时退化为脚下地面。
    const glm::vec2 travelDir = hsAfter > 1.0e-3f
                                    ? glm::vec2(vel_.x, vel_.y) / hsAfter
                                    : glm::vec2(std::sin(yaw_), -std::cos(yaw_));
    glm::vec3 next = pos_ + vel_ * dt;
    next.z = pos_.z + targetVz * dt;
    vel_.z = targetVz;

    const float groundNow = groundAt(world, next.x, next.y, pos_.z - params_.cruiseAltitude);
    const float groundAhead = world.terrainHeight
                                  ? world.terrainHeight(next.x + travelDir.x * hsAfter * 0.6f,
                                                        next.y + travelDir.y * hsAfter * 0.6f)
                                  : groundNow;
    const float groundRef = std::max(groundNow, std::min(groundAhead, groundNow + 8.0f * dt + 0.05f));

    // 未按 Space/C 时用前瞻参考地面修正垂直回位目标，使爬坡更平顺。
    if (!in.ascendHeld && !in.descendHeld) {
        const float refVz = std::clamp((groundRef + params_.cruiseAltitude - pos_.z) * 3.0f,
                                       -params_.cruiseReturnMaxSpeed, params_.cruiseReturnMaxSpeed);
        vel_.z = refVz;
        next.z = pos_.z + refVz * dt;
    }

    next.z = std::max(next.z, groundNow + params_.minClearance);
    const float maxZ = std::min(groundNow + params_.maxAboveTerrain, params_.maxWorldZ);
    if (next.z > maxZ) {
        next.z = maxZ;
        vel_.z = std::min(vel_.z, 0.0f);
        result.ceilingReached = true;
    }

    if (world.sweepObstacles) {
        glm::vec3 safePos = next;
        glm::vec3 normal(0.0f);
        if (world.sweepObstacles(pos_, next, 0.65f, safePos, normal)) {
            next = safePos;
            const float nLen = glm::length(normal);
            if (nLen > 1.0e-6f) {
                const glm::vec3 n = normal / nLen;
                const float vn = glm::dot(vel_, n);
                if (vn < 0.0f) vel_ -= n * vn;
            }
            result.hitObstacle = true;
            const float obstacleGround = groundAt(world, next.x, next.y, next.z - params_.minClearance);
            next.z = std::max(next.z, obstacleGround + params_.minClearance);
        }
    }

    if (std::abs(next.x) > params_.boundaryXY) {
        next.x = std::clamp(next.x, -params_.boundaryXY, params_.boundaryXY);
        if (next.x * vel_.x > 0.0f) vel_.x = 0.0f;
        result.boundaryPushed = true;
    }
    if (std::abs(next.y) > params_.boundaryXY) {
        next.y = std::clamp(next.y, -params_.boundaryXY, params_.boundaryXY);
        if (next.y * vel_.y > 0.0f) vel_.y = 0.0f;
        result.boundaryPushed = true;
    }

    pos_ = next;

    if (world.hazardousBelow && world.hazardousBelow(pos_)) {
        const float zBefore = pos_.z;
        forceDismount(true);
        pos_.z = safeGroundHeight(world, pos_.x, pos_.y, zBefore);
        result.landedOnGround = true;
        result.autoLanded = true;
        return result;
    }

    const float groundHere = groundAt(world, pos_.x, pos_.y, pos_.z - params_.minClearance);
    if (in.descendHeld && (pos_.z - groundHere) <= params_.minClearance + params_.landOnCDistance) {
        forceDismount(true);
        pos_.z = safeGroundHeight(world, pos_.x, pos_.y, groundHere);
        result.landedOnGround = true;
        result.autoLanded = true;
        return result;
    }

    return result;
}

void runBroomSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check)
{
    auto emit = [&](bool ok, const std::string& name, const std::string& detail = std::string()) {
        if (check) check(ok, "EXP/Broom: " + name, detail);
    };
    auto close = [](float a, float b, float eps) { return std::abs(a - b) <= eps; };

    BroomWorldQuery flat;
    flat.terrainHeight = [](float, float) { return 0.0f; };

    // 1. 非外景/模态 contextAllowed=false 立即落地。
    {
        BroomRuntime b;
        b.requestMount(glm::vec3(2.0f, -3.0f, 0.0f));
        for (int i = 0; i < 12; ++i) b.tick(0.05f, BroomInput{}, flat, true, false);
        BroomInput in;
        in.moveWorld = glm::vec2(1.0f, 0.0f);
        b.tick(0.2f, in, flat, true, false);
        BroomTickResult r = b.tick(0.016f, BroomInput{}, flat, false, false);
        emit(b.state() == BroomState::Dismounted && r.landedOnGround && r.autoLanded &&
                 close(b.pos().z, 0.0f, 1.0e-4f) && b.horizontalSpeed() == 0.0f,
             "contextAllowed=false instantly dismounts to ground");
    }

    // 2. 地面 requestMount 进入 Mounting，重复 requestMount 被拒绝。
    {
        BroomRuntime b;
        const bool first = b.requestMount(glm::vec3(0.0f));
        const bool second = b.requestMount(glm::vec3(1.0f, 0.0f, 0.0f));
        emit(first && !second && b.state() == BroomState::Mounting,
             "ground summon enters Mounting and rejects duplicate mount");
    }

    // 3. 0.45s 后进入 Riding。
    {
        BroomRuntime b;
        b.requestMount(glm::vec3(0.0f));
        for (int i = 0; i < 9; ++i) b.tick(0.05f, BroomInput{}, flat, true, false);
        emit(b.state() == BroomState::Riding, "Mounting transitions to Riding after 0.45s");
    }

    // 4. 巡航直线稳态约 14 m/s。
    BroomRuntime cruiseBroom;
    {
        cruiseBroom.requestMount(glm::vec3(0.0f));
        BroomInput mountIn;
        for (int i = 0; i < 10; ++i) cruiseBroom.tick(0.05f, mountIn, flat, true, false);
        BroomInput in;
        in.moveWorld = glm::vec2(0.0f, -1.0f);
        for (int i = 0; i < 180; ++i) cruiseBroom.tick(1.0f / 60.0f, in, flat, true, false);
        emit(close(cruiseBroom.horizontalSpeed(), 14.0f, 0.05f), "cruise stabilizes near 14 m/s",
             "speed=" + std::to_string(cruiseBroom.horizontalSpeed()));
    }

    // 5. Shift boost 稳态约 24 m/s。
    {
        BroomInput in;
        in.moveWorld = glm::vec2(0.0f, -1.0f);
        in.boostHeld = true;
        for (int i = 0; i < 120; ++i) cruiseBroom.tick(1.0f / 60.0f, in, flat, true, false);
        emit(close(cruiseBroom.horizontalSpeed(), 24.0f, 0.05f), "boost stabilizes near 24 m/s",
             "speed=" + std::to_string(cruiseBroom.horizontalSpeed()));
    }

    // 6. 爬坡地形净空始终 >= minClearance(0.9m)（容差 0.89m）。
    {
        BroomWorldQuery slope;
        slope.terrainHeight = [](float x, float) { return 0.4f * x + 5.0f; };
        BroomRuntime b;
        b.requestMount(glm::vec3(0.0f, 0.0f, 5.0f));
        for (int i = 0; i < 10; ++i) b.tick(0.05f, BroomInput{}, slope, true, false);
        BroomInput in;
        in.moveWorld = glm::vec2(1.0f, 0.0f);
        float minAlt = 1.0e9f;
        for (int i = 0; i < 300; ++i) {
            b.tick(1.0f / 60.0f, in, slope, true, false);
            minAlt = std::min(minAlt, b.altitudeAboveGround(slope));
        }
        emit(minAlt >= 0.89f, "slope climb keeps >=0.89m clearance",
             "minAlt=" + std::to_string(minAlt));
    }

    // 7. Space 升高不超过 min(ground+38, 80)。
    {
        BroomRuntime b;
        b.requestMount(glm::vec3(0.0f));
        for (int i = 0; i < 10; ++i) b.tick(0.05f, BroomInput{}, flat, true, false);
        BroomInput in;
        in.ascendHeld = true;
        bool ceilingSeen = false;
        for (int i = 0; i < 600; ++i) {
            BroomTickResult r = b.tick(1.0f / 60.0f, in, flat, true, false);
            ceilingSeen = ceilingSeen || r.ceilingReached;
        }
        emit(b.pos().z <= 38.001f && b.pos().z >= 37.8f && ceilingSeen,
             "Space climb capped by maxAboveTerrain ceiling", "z=" + std::to_string(b.pos().z));
    }

    // 8. 向 +X 飞越 145m 不越硬边界。
    {
        BroomRuntime b;
        b.requestMount(glm::vec3(120.0f, 0.0f, 3.5f));
        for (int i = 0; i < 10; ++i) b.tick(0.05f, BroomInput{}, flat, true, false);
        BroomInput in;
        in.moveWorld = glm::vec2(1.0f, 0.0f);
        in.boostHeld = true;
        bool pushed = false;
        float maxX = 0.0f;
        for (int i = 0; i < 600; ++i) {
            pushed = b.tick(1.0f / 60.0f, in, flat, true, false).boundaryPushed || pushed;
            maxX = std::max(maxX, b.pos().x);
        }
        emit(maxX <= 145.001f && b.pos().x <= 145.001f && pushed,
             "boundary push/clamp keeps x within +/-145m", "maxX=" + std::to_string(maxX));
    }

    // 9. 近地按住 C 自动落地收帚。
    {
        BroomRuntime b;
        b.requestMount(glm::vec3(0.0f));
        for (int i = 0; i < 10; ++i) b.tick(0.05f, BroomInput{}, flat, true, false);
        BroomInput in;
        in.descendHeld = true;
        bool landed = false, autoLand = false;
        for (int i = 0; i < 120 && b.state() != BroomState::Dismounted; ++i) {
            BroomTickResult r = b.tick(1.0f / 60.0f, in, flat, true, false);
            landed = landed || r.landedOnGround;
            autoLand = autoLand || r.autoLanded;
        }
        emit(b.state() == BroomState::Dismounted && landed && autoLand && close(b.pos().z, 0.0f, 1.0e-4f),
             "near-ground C auto-lands and stows broom");
    }

    // 10. x=6 静态墙扫掠不穿墙。
    {
        BroomWorldQuery world = flat;
        world.sweepObstacles = [](const glm::vec3& a, const glm::vec3& b, float radius,
                                  glm::vec3& outPos, glm::vec3& outNormal) {
            const float plane = 6.0f - radius;
            if (a.x <= plane + 1.0e-4f && b.x > plane) {
                const float span = std::max(1.0e-6f, b.x - a.x);
                const float t = std::clamp((plane - a.x) / span, 0.0f, 1.0f);
                outPos = a + (b - a) * t;
                outNormal = glm::vec3(-1.0f, 0.0f, 0.0f);
                return true;
            }
            outPos = b;
            return false;
        };
        BroomRuntime b;
        b.requestMount(glm::vec3(0.0f));
        for (int i = 0; i < 10; ++i) b.tick(0.05f, BroomInput{}, world, true, false);
        BroomInput in;
        in.moveWorld = glm::vec2(1.0f, 0.0f);
        in.boostHeld = true;
        bool hit = false;
        for (int i = 0; i < 180; ++i) hit = b.tick(1.0f / 60.0f, in, world, true, false).hitObstacle || hit;
        emit(b.pos().x < 6.0f && b.pos().x <= 5.36f && hit, "sweepObstacles prevents crossing x=6 wall",
             "x=" + std::to_string(b.pos().x));
    }

    // 11. E 触发 Dismounting，0.3s 后 Dismounted。
    {
        BroomRuntime b;
        b.requestMount(glm::vec3(0.0f));
        for (int i = 0; i < 10; ++i) b.tick(0.05f, BroomInput{}, flat, true, false);
        BroomInput e;
        e.interactPressed = true;
        BroomTickResult r0 = b.tick(0.016f, e, flat, true, false);
        bool inTransition = b.state() == BroomState::Dismounting && r0.autoLanded;
        BroomTickResult rEnd;
        for (int i = 0; i < 6; ++i) rEnd = b.tick(0.05f, BroomInput{}, flat, true, false);
        emit(inTransition && b.state() == BroomState::Dismounted && rEnd.landedOnGround &&
                 close(b.pos().z, 0.0f, 1.0e-4f),
             "E enters Dismounting then lands after 0.3s");
    }

    // 12. Boss 缓冲圈立即落地且标记 autoLandByBoss。
    {
        BroomRuntime b;
        b.requestMount(glm::vec3(4.0f, 5.0f, 0.0f));
        for (int i = 0; i < 10; ++i) b.tick(0.05f, BroomInput{}, flat, true, false);
        BroomTickResult r = b.tick(1.0f / 60.0f, BroomInput{}, flat, true, true);
        emit(b.state() == BroomState::Dismounted && r.landedOnGround && r.autoLanded && r.autoLandByBoss,
             "bossBufferZone triggers immediate boss auto-land");
    }

    // 13. reset 后 Dismounted 且速度清零。
    {
        BroomRuntime b;
        b.requestMount(glm::vec3(0.0f));
        for (int i = 0; i < 10; ++i) b.tick(0.05f, BroomInput{}, flat, true, false);
        BroomInput in;
        in.moveWorld = glm::vec2(1.0f, 0.0f);
        b.tick(0.2f, in, flat, true, false);
        b.reset(glm::vec3(3.0f, 4.0f, 1.0f));
        emit(b.state() == BroomState::Dismounted && b.horizontalSpeed() == 0.0f &&
                 glm::length(b.velocity()) == 0.0f && b.pos() == glm::vec3(3.0f, 4.0f, 1.0f),
             "reset returns Dismounted with zero velocity");
    }

    // 14. Mounting 中再按 F 取消回地面。
    {
        BroomRuntime b;
        b.requestMount(glm::vec3(1.0f, 2.0f, 0.0f));
        b.tick(0.1f, BroomInput{}, flat, true, false);
        BroomInput f;
        f.summonPressed = true;
        BroomTickResult r = b.tick(0.016f, f, flat, true, false);
        emit(b.state() == BroomState::Dismounted && r.landedOnGround && close(b.pos().z, 0.0f, 1.0e-4f),
             "F during Mounting cancels back to ground");
    }

    // 15. 危险区自动收帚保护。
    {
        BroomWorldQuery haz = flat;
        haz.hazardousBelow = [](const glm::vec3& p) { return p.x > 2.0f; };
        BroomRuntime b;
        b.requestMount(glm::vec3(1.0f, 0.0f, 0.0f));
        for (int i = 0; i < 10; ++i) b.tick(0.05f, BroomInput{}, haz, true, false);
        BroomInput in;
        in.moveWorld = glm::vec2(1.0f, 0.0f);
        bool autoLand = false;
        for (int i = 0; i < 120 && b.state() != BroomState::Dismounted; ++i) {
            autoLand = b.tick(1.0f / 60.0f, in, haz, true, false).autoLanded || autoLand;
        }
        emit(b.state() == BroomState::Dismounted && autoLand && b.pos().z == 0.0f,
             "hazardousBelow auto-lands to safe ground");
    }
}

} // namespace game
