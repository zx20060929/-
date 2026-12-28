#include "game/telekinesis.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace game {

namespace {

constexpr float kMaxPlayerDistance = 10.0f;
constexpr float kHighlightRayRange = 12.0f;
constexpr float kGravity = 15.0f;
constexpr float kMaxFallWithoutSupport = 3.0f;

float horizontalDistance(const glm::vec3& a, const glm::vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

bool raySphereIntersection(const glm::vec3& origin, const glm::vec3& unitDir,
                           const glm::vec3& center, float radius, float& outT)
{
    const glm::vec3 oc = origin - center;
    const float b = glm::dot(oc, unitDir);
    const float c = glm::dot(oc, oc) - radius * radius;
    const float disc = b * b - c;
    if (disc < 0.0f) return false;
    const float root = std::sqrt(disc);
    const float t0 = -b - root;
    const float t1 = -b + root;
    if (t1 < 0.0f) return false;
    outT = t0 >= 0.0f ? t0 : t1;
    return outT >= 0.0f;
}

bool kindMatches(const std::string& acceptKind, const std::string& propKind)
{
    return acceptKind == "any" || acceptKind == propKind;
}

glm::vec3 propBottomCenter(const TkPropRuntime& p)
{
    return glm::vec3(p.pos.x, p.pos.y, p.pos.z - p.def.height * 0.5f);
}

glm::vec3 socketPropCenter(const TkSocketDef& s, const TkPropDef& def)
{
    return glm::vec3(s.pos.x, s.pos.y,
                     s.pos.z + s.holdHeightOffset + def.height * 0.5f);
}

glm::vec3 safeUnitDir(const glm::vec3& v, const glm::vec3& fallback)
{
    const float len = glm::length(v);
    return len > 1.0e-6f ? v / len : fallback;
}

} // namespace

void TelekinesisSystem::configure(const std::vector<TkPropDef>& props,
                                  const std::vector<TkSocketDef>& sockets)
{
    props_.clear();
    sockets_ = sockets;
    props_.reserve(props.size());
    for (const TkPropDef& def : props) {
        TkPropRuntime r;
        r.def = def;
        r.pos = def.homePos;
        r.lastSafePos = def.homePos;
        r.state = TkPropState::Free;
        r.verticalVel = 0.0f;
        r.fallTime = 0.0f;
        r.playerCollisionEnabled = true;
        props_.push_back(r);
    }
    socketSolved_.assign(sockets_.size(), false);
    socketTimers_.assign(sockets_.size(), 0.0f);
    rewardGranted_.assign(sockets_.size(), false);
    enabled_ = false;
    heldId_.clear();
    highlightedId_.clear();
    holdDistance_ = 4.5f;
}

void TelekinesisSystem::clearSceneRuntime()
{
    if (!heldId_.empty()) {
        const int idx = findProp(heldId_);
        if (idx >= 0) {
            TkPropRuntime& p = props_[static_cast<size_t>(idx)];
            if (p.state == TkPropState::Held) p.state = TkPropState::Falling;
            p.verticalVel = 0.0f;
            p.fallTime = 0.0f;
            p.playerCollisionEnabled = true;
        }
    }
    heldId_.clear();
    highlightedId_.clear();
    enabled_ = false;
    for (size_t i = 0; i < socketTimers_.size(); ++i) {
        if (!socketSolved_[i]) socketTimers_[i] = 0.0f;
    }
}

void TelekinesisSystem::restoreFromSaveFlags(const std::set<std::string>& flags)
{
    for (size_t i = 0; i < sockets_.size(); ++i) {
        const TkSocketDef& s = sockets_[i];
        if (s.rewardFlag.empty() || flags.count(s.rewardFlag) == 0) continue;
        socketSolved_[i] = true;
        rewardGranted_[i] = true;
        socketTimers_[i] = s.confirmSeconds;

        for (TkPropRuntime& p : props_) {
            if (p.state == TkPropState::Locked || !kindMatches(s.acceptKind, p.def.kind)) continue;
            p.pos = socketPropCenter(s, p.def);
            p.lastSafePos = p.pos;
            p.state = TkPropState::Locked;
            p.verticalVel = 0.0f;
            p.fallTime = 0.0f;
            p.playerCollisionEnabled = true;
            break;
        }
    }
}

void TelekinesisSystem::setEnabled(bool on, const glm::vec3& playerPos)
{
    (void)playerPos;
    if (!on && !heldId_.empty()) {
        const int idx = findProp(heldId_);
        if (idx >= 0) {
            TkPropRuntime& p = props_[static_cast<size_t>(idx)];
            p.state = TkPropState::Falling;
            p.verticalVel = 0.0f;
            p.fallTime = 0.0f;
            p.playerCollisionEnabled = true;
        }
        heldId_.clear();
    }
    enabled_ = on;
    highlightedId_.clear();
}

void TelekinesisSystem::forceReleaseToSafe()
{
    enabled_ = false;
    highlightedId_.clear();
    if (!heldId_.empty()) {
        const int idx = findProp(heldId_);
        if (idx >= 0) {
            TkPropRuntime& p = props_[static_cast<size_t>(idx)];
            if (glm::dot(p.lastSafePos, p.lastSafePos) > 1.0e-10f) p.pos = p.lastSafePos;
            p.state = TkPropState::Falling;
            p.verticalVel = 0.0f;
            p.fallTime = 0.0f;
            p.playerCollisionEnabled = true;
        }
        heldId_.clear();
    }
}

int TelekinesisSystem::findProp(const std::string& id)
{
    for (size_t i = 0; i < props_.size(); ++i) {
        if (props_[i].def.id == id) return static_cast<int>(i);
    }
    return -1;
}

int TelekinesisSystem::findSocket(const std::string& id)
{
    for (size_t i = 0; i < sockets_.size(); ++i) {
        if (sockets_[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

bool TelekinesisSystem::socketSolved(const std::string& socketId) const
{
    for (size_t i = 0; i < sockets_.size(); ++i) {
        if (sockets_[i].id == socketId) return socketSolved_[i];
    }
    return false;
}

int TelekinesisSystem::solvedSocketCount() const
{
    return static_cast<int>(std::count(socketSolved_.begin(), socketSolved_.end(), true));
}

bool TelekinesisSystem::socketGeometryMatch(const TkSocketDef& s, const TkPropRuntime& p)
{
    if (!kindMatches(s.acceptKind, p.def.kind)) return false;
    const float dx = p.pos.x - s.pos.x;
    const float dy = p.pos.y - s.pos.y;
    if (std::sqrt(dx * dx + dy * dy) > 0.85f) return false;
    const float bottomZ = p.pos.z - p.def.height * 0.5f;
    if (std::abs(bottomZ - (s.pos.z + s.holdHeightOffset)) > 0.35f) return false;
    return std::abs(p.verticalVel) < 0.5f;
}

void TelekinesisSystem::releaseHeld(bool safeDrop, const glm::vec3& handOrigin,
                                    const glm::vec3& camEye, const glm::vec3& aimDir,
                                    const TkWorldQuery& query, TkStepEvents& ev)
{
    (void)safeDrop;
    (void)handOrigin;
    (void)camEye;
    (void)aimDir;
    const int idx = findProp(heldId_);
    heldId_.clear();
    if (idx < 0) return;

    TkPropRuntime& p = props_[static_cast<size_t>(idx)];
    p.state = TkPropState::Falling;
    p.verticalVel = 0.0f;
    p.fallTime = 0.0f;
    p.playerCollisionEnabled = true;

    float groundZ = 0.0f;
    if (query.supportZ && query.supportZ(p.pos.x, p.pos.y, p.pos.z, groundZ)) {
        const float restCenterZ = groundZ + p.def.height * 0.5f;
        if (p.pos.z <= restCenterZ + 0.02f) {
            p.pos.z = restCenterZ;
            p.state = TkPropState::Free;
        }
    }
    ev.dropped = true;
}

bool TelekinesisSystem::tryGrab(const glm::vec3& handOrigin, const glm::vec3& camEye,
                               const glm::vec3& aimDir, const glm::vec3& playerPos,
                               const TkWorldQuery& query)
{
    if (!heldId_.empty()) return false;
    const float aimLen = glm::length(aimDir);
    if (aimLen <= 1.0e-6f) return false;
    const glm::vec3 unitAim = aimDir / aimLen;

    auto basicAllowed = [&](const TkPropRuntime& p) {
        if (p.state != TkPropState::Free && p.state != TkPropState::Falling) return false;
        if (horizontalDistance(p.pos, playerPos) > kMaxPlayerDistance) return false;
        if (query.lineOfSightClear && !query.lineOfSightClear(handOrigin, p.pos)) return false;
        return true;
    };

    int best = -1;
    float bestT = std::numeric_limits<float>::infinity();
    bool bestHighlighted = false;
    for (size_t i = 0; i < props_.size(); ++i) {
        const TkPropRuntime& p = props_[i];
        if (!basicAllowed(p)) continue;
        float t = 0.0f;
        const float pickRadius = std::max(p.def.radius, p.def.height * 0.5f);
        if (!raySphereIntersection(camEye, unitAim, p.pos, pickRadius, t)) continue;
        const bool isHighlighted = !highlightedId_.empty() && p.def.id == highlightedId_;
        if ((isHighlighted && !bestHighlighted) ||
            (isHighlighted == bestHighlighted && t < bestT)) {
            best = static_cast<int>(i);
            bestT = t;
            bestHighlighted = isHighlighted;
        }
    }
    if (best < 0) return false;

    TkPropRuntime& p = props_[static_cast<size_t>(best)];
    p.lastSafePos = p.pos;
    p.state = TkPropState::Held;
    p.verticalVel = 0.0f;
    p.fallTime = 0.0f;
    p.playerCollisionEnabled = false;
    heldId_ = p.def.id;
    highlightedId_.clear();
    holdDistance_ = std::clamp(glm::length(p.pos - handOrigin), holdDistanceMin(), holdDistanceMax());
    return true;
}

TkStepEvents TelekinesisSystem::tick(float dt, const TkInput& in, const glm::vec3& playerPos,
                                     const glm::vec3& handOrigin, const glm::vec3& camEye,
                                     const glm::vec3& aimDir, const TkWorldQuery& query)
{
    TkStepEvents ev;
    dt = (dt > 0.0f && std::isfinite(dt)) ? dt : 0.0f;

    if (in.toggleModePressed) setEnabled(!enabled_, playerPos);

    if (enabled_ && in.cancelModePressed) {
        releaseHeld(true, handOrigin, camEye, aimDir, query, ev);
        setEnabled(false, playerPos);
    }

    if (enabled_) {
        if (in.wheelDelta != 0.0f) {
            const float sign = in.wheelDelta > 0.0f ? 1.0f : -1.0f;
            const float steps = std::max(1.0f, std::floor(std::abs(in.wheelDelta) + 0.01f));
            holdDistance_ = std::clamp(holdDistance_ - sign * 0.6f * steps,
                                       holdDistanceMin(), holdDistanceMax());
        }

        if (!heldId_.empty()) {
            highlightedId_.clear();
        } else {
            // 牵星模式未持物：准星射线高亮最近且符合距离/LOS 的白名单道具。
            const float aimLen = glm::length(aimDir);
            highlightedId_.clear();
            if (aimLen > 1.0e-6f) {
                const glm::vec3 unitAim = aimDir / aimLen;
                float bestT = kHighlightRayRange;
                for (const TkPropRuntime& p : props_) {
                    if (p.state == TkPropState::Locked || p.state == TkPropState::Held) continue;
                    if (horizontalDistance(p.pos, playerPos) > kMaxPlayerDistance) continue;
                    if (query.lineOfSightClear && !query.lineOfSightClear(handOrigin, p.pos)) continue;
                    float t = 0.0f;
                    const float pickRadius = std::max(p.def.radius, p.def.height * 0.5f);
                    if (raySphereIntersection(camEye, unitAim, p.pos, pickRadius, t) && t <= bestT) {
                        bestT = t;
                        highlightedId_ = p.def.id;
                    }
                }
            }
        }

        if (!heldId_.empty()) {
            if (in.cancelGrabPressed || in.jumpPressed || in.grabOrDropPressed) {
                releaseHeld(true, handOrigin, camEye, aimDir, query, ev);
            }
        } else if (in.grabOrDropPressed) {
            if (tryGrab(handOrigin, camEye, aimDir, playerPos, query)) ev.grabbed = true;
        }

        // Held 平滑跟随准星目标点，并受玩家距离、球体扫掠、离地高度范围约束。
        const glm::vec3 dir = safeUnitDir(aimDir, glm::vec3(0.0f, -1.0f, 0.0f));
        const float followAlpha = dt > 0.0f ? std::clamp(1.0f - std::exp(-14.0f * dt), 0.0f, 1.0f) : 0.0f;
        for (TkPropRuntime& p : props_) {
            if (p.state != TkPropState::Held) continue;
            glm::vec3 desired = camEye + dir * holdDistance_;
            const float dx = desired.x - playerPos.x;
            const float dy = desired.y - playerPos.y;
            const float distXY = std::sqrt(dx * dx + dy * dy);
            if (distXY > kMaxPlayerDistance) {
                desired.x = playerPos.x + dx / distXY * kMaxPlayerDistance;
                desired.y = playerPos.y + dy / distXY * kMaxPlayerDistance;
            }

            glm::vec3 swept = desired;
            if (query.sweepSphere) {
                const bool blocked = query.sweepSphere(p.pos, desired, p.def.radius, swept);
                if (!blocked) swept = desired;
            }
            glm::vec3 target = swept;
            float groundZ = 0.0f;
            if (query.supportZ && query.supportZ(target.x, target.y, target.z, groundZ)) {
                target.z = std::clamp(target.z, groundZ + p.def.height * 0.5f, groundZ + 3.5f);
            }

            glm::vec3 next = glm::mix(p.pos, target, followAlpha);
            float nextGroundZ = 0.0f;
            if (query.supportZ && query.supportZ(next.x, next.y, next.z, nextGroundZ)) {
                next.z = std::clamp(next.z, nextGroundZ + p.def.height * 0.5f, nextGroundZ + 3.5f);
                // lastSafePos 只记录贴近支撑面且非危险品区的地面可放置中心点。
                const float bottomZ = next.z - p.def.height * 0.5f;
                const glm::vec3 bottomCenter(next.x, next.y, bottomZ);
                const bool invalid = query.invalidDropSpot && query.invalidDropSpot(bottomCenter);
                if (bottomZ <= nextGroundZ + 0.25f && !invalid) p.lastSafePos = next;
            }
            p.pos = next;
        }
    }

    // Falling / Free 重力与危险点回收（关模式时同样推进，使放下的箱子自然落地）。
    auto invalidSpot = [&](const TkPropRuntime& p) {
        return query.invalidDropSpot && query.invalidDropSpot(propBottomCenter(p));
    };
    auto recoverProp = [&](TkPropRuntime& p) {
        glm::vec3 target = p.lastSafePos;
        const bool lastSafeInvalid =
            query.invalidDropSpot &&
            query.invalidDropSpot(glm::vec3(target.x, target.y, target.z - p.def.height * 0.5f));
        if (glm::dot(target, target) <= 1.0e-10f || lastSafeInvalid) target = p.def.homePos;
        p.pos = target;
        p.state = TkPropState::Free;
        p.verticalVel = 0.0f;
        p.fallTime = 0.0f;
        p.playerCollisionEnabled = true;
        ev.recoveredToSafe = true;
    };

    for (TkPropRuntime& p : props_) {
        if (p.state == TkPropState::Held || p.state == TkPropState::Locked) continue;
        const float halfH = p.def.height * 0.5f;
        float groundZ = 0.0f;
        const bool hasSupport = query.supportZ ? query.supportZ(p.pos.x, p.pos.y, p.pos.z, groundZ) : true;
        if (!query.supportZ) groundZ = p.pos.z - halfH;
        const float bottomZ = p.pos.z - halfH;

        if (p.state == TkPropState::Free) {
            if (hasSupport && bottomZ <= groundZ + 0.02f) {
                p.verticalVel = 0.0f;
                p.fallTime = 0.0f;
                if (invalidSpot(p)) recoverProp(p);
                continue;
            }
            p.state = TkPropState::Falling;
            p.verticalVel = std::min(p.verticalVel, 0.0f);
            p.fallTime = 0.0f;
        }

        if (p.state == TkPropState::Falling) {
            p.verticalVel -= kGravity * dt;
            const float nextZ = p.pos.z + p.verticalVel * dt;
            const float nextBottom = nextZ - halfH;
            const bool landed = hasSupport &&
                                (nextBottom <= groundZ + 0.01f ||
                                 (bottomZ <= groundZ + 0.01f && p.verticalVel <= 0.0f));
            if (landed) {
                p.pos.z = groundZ + halfH;
                p.verticalVel = 0.0f;
                p.fallTime = 0.0f;
                p.state = TkPropState::Free;
                p.playerCollisionEnabled = true;
                if (invalidSpot(p)) recoverProp(p);
            } else {
                p.pos.z = nextZ;
                if (hasSupport) p.fallTime = 0.0f;
                else p.fallTime += dt;
                if (p.fallTime >= kMaxFallWithoutSupport) recoverProp(p);
            }
        }
    }

    // 压板确认与一次性奖励（Locked 道具不再参与，只有 Free 且低速匹配才累计）。
    for (size_t i = 0; i < sockets_.size(); ++i) {
        if (socketSolved_[i]) continue;
        const TkSocketDef& s = sockets_[i];
        int matchProp = -1;
        for (size_t j = 0; j < props_.size(); ++j) {
            if (props_[j].state == TkPropState::Free && socketGeometryMatch(s, props_[j])) {
                matchProp = static_cast<int>(j);
                break;
            }
        }
        if (matchProp >= 0) socketTimers_[i] += dt;
        else socketTimers_[i] = std::max(0.0f, socketTimers_[i] - dt * 2.0f);

        if (socketTimers_[i] + 1.0e-4f >= s.confirmSeconds) {
            socketSolved_[i] = true;
            socketTimers_[i] = s.confirmSeconds;
            if (matchProp >= 0) {
                TkPropRuntime& p = props_[static_cast<size_t>(matchProp)];
                p.pos = socketPropCenter(s, p.def);
                p.state = TkPropState::Locked;
                p.verticalVel = 0.0f;
                p.fallTime = 0.0f;
                p.playerCollisionEnabled = true;
            }
            ev.lockedSocketId = s.id;
            if (!rewardGranted_[i]) {
                rewardGranted_[i] = true;
                ev.rewardFlag = s.rewardFlag;
                ev.journalKey = s.journalKey;
            }
        }
    }

    return ev;
}

void TelekinesisSystem::collectPlayerObstacles(std::vector<TkCylinderObstacle>& out) const
{
    for (const TkPropRuntime& p : props_) {
        if (p.state == TkPropState::Held || !p.playerCollisionEnabled) continue;
        TkCylinderObstacle obs;
        obs.center = glm::vec3(p.pos.x, p.pos.y, p.pos.z - p.def.height * 0.5f);
        obs.radius = p.def.radius;
        obs.halfHeight = p.def.height * 0.5f;
        obs.propId = p.def.id;
        out.push_back(obs);
    }
}

void runTelekinesisSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check)
{
    auto emit = [&](bool ok, const std::string& name, const std::string& detail = std::string()) {
        if (check) check(ok, "EXP/TK: " + name, detail);
    };

    const glm::vec3 player(0.0f, 0.0f, 0.0f);
    const glm::vec3 hand(0.0f, 0.0f, 1.4f);
    const glm::vec3 eye(0.0f, 0.0f, 1.6f);
    auto aimAt = [](const glm::vec3& from, const glm::vec3& to) { return glm::normalize(to - from); };
    auto flatSupport = [](float, float, float, float& outZ) {
        outZ = 0.0f;
        return true;
    };
    auto propById = [](const TelekinesisSystem& sys, const std::string& id) -> const TkPropRuntime* {
        for (const TkPropRuntime& p : sys.props()) {
            if (p.def.id == id) return &p;
        }
        return nullptr;
    };

    // 1. 白名单外位置（未配置道具）抓不到。
    {
        TelekinesisSystem sys;
        sys.configure({{"in_list", "crate", 0.42f, 0.8f, glm::vec3(0.0f, -4.0f, 0.4f)}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        TkInput in;
        in.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, in, player, hand, eye, aimAt(eye, glm::vec3(20.0f, -4.0f, 0.4f)), q);
        emit(sys.heldPropId().empty() && propById(sys, "in_list")->state == TkPropState::Free,
             "prop outside whitelist cannot be grabbed");
    }

    // 2. 距玩家 15m 超过 10m 上限抓不到。
    {
        TelekinesisSystem sys;
        sys.configure({{"far", "crate", 0.42f, 0.8f, glm::vec3(0.0f, -15.0f, 0.4f)}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        TkInput in;
        in.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, in, player, hand, eye, aimAt(eye, glm::vec3(0.0f, -15.0f, 0.4f)), q);
        emit(sys.heldPropId().empty() && sys.highlightedPropId().empty(), "prop at 15m cannot be grabbed");
    }

    // 3. lineOfSightClear=false 抓不到也不高亮。
    {
        TelekinesisSystem sys;
        sys.configure({{"blocked", "crate", 0.42f, 0.8f, glm::vec3(0.0f, -4.0f, 0.4f)}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        q.lineOfSightClear = [](const glm::vec3&, const glm::vec3&) { return false; };
        sys.tick(1.0f / 60.0f, TkInput{}, player, hand, eye, aimAt(eye, glm::vec3(0.0f, -4.0f, 0.4f)), q);
        TkInput grab;
        grab.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, grab, player, hand, eye, aimAt(eye, glm::vec3(0.0f, -4.0f, 0.4f)), q);
        emit(sys.heldPropId().empty() && sys.highlightedPropId().empty(), "LOS blocked prevents highlight and grab");
    }

    // 4. 正常左键抓取 Held，关闭对玩家碰撞障碍。
    {
        TelekinesisSystem sys;
        sys.configure({{"box", "crate", 0.42f, 0.8f, glm::vec3(0.0f, -4.0f, 0.4f)}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        TkInput grab;
        grab.grabOrDropPressed = true;
        const glm::vec3 home(0.0f, -4.0f, 0.4f);
        TkStepEvents ev = sys.tick(1.0f / 60.0f, grab, player, hand, eye, aimAt(eye, home), q);
        std::vector<TkCylinderObstacle> obs;
        sys.collectPlayerObstacles(obs);
        emit(ev.grabbed && sys.heldPropId() == "box" && propById(sys, "box")->state == TkPropState::Held &&
                 obs.empty(),
             "left click grabs whitelist prop into Held and removes player obstacle");

        // 5. 放下后转 Falling/Free、恢复障碍并最终落稳。
        TkInput drop;
        drop.grabOrDropPressed = true;
        TkStepEvents dev = sys.tick(1.0f / 60.0f, drop, player, hand, eye, aimAt(eye, home), q);
        const TkPropState stateAfterDrop = propById(sys, "box")->state;
        sys.collectPlayerObstacles(obs);
        for (int i = 0; i < 120; ++i) sys.tick(1.0f / 60.0f, TkInput{}, player, hand, eye, aimAt(eye, home), q);
        const TkPropRuntime* p = propById(sys, "box");
        emit(dev.dropped && sys.heldPropId().empty() &&
                 (stateAfterDrop == TkPropState::Falling || stateAfterDrop == TkPropState::Free) &&
                 obs.size() == 1 && p->state == TkPropState::Free &&
                 std::abs((p->pos.z - p->def.height * 0.5f)) < 1.0e-3f,
             "drop enters Falling/Free, restores collision and settles on ground");
    }

    // 6. sweepSphere 墙约束下抓取移动 30 tick 不穿墙。
    {
        TelekinesisSystem sys;
        sys.configure({{"wallbox", "crate", 0.42f, 0.8f, glm::vec3(0.0f, -4.0f, 0.4f)}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        q.sweepSphere = [](const glm::vec3&, const glm::vec3& b, float, glm::vec3& outPos) {
            outPos = b;
            if (b.x > 4.5f) {
                outPos.x = 4.5f;
                return true;
            }
            return false;
        };
        TkInput grab;
        grab.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, grab, player, hand, eye, aimAt(eye, glm::vec3(0.0f, -4.0f, 0.4f)), q);
        TkInput moveIn;
        moveIn.wheelDelta = -5.0f; // 推远 holdDistance，使期望目标越过 x=4.5
        sys.tick(1.0f / 60.0f, moveIn, player, hand, eye, glm::vec3(1.0f, 0.0f, 0.2f), q);
        moveIn.wheelDelta = 0.0f;
        float maxX = -1.0e9f;
        for (int i = 0; i < 30; ++i) {
            sys.tick(1.0f / 60.0f, moveIn, player, hand, eye, glm::vec3(1.0f, 0.0f, 0.2f), q);
            maxX = std::max(maxX, propById(sys, "wallbox")->pos.x);
        }
        emit(maxX <= 5.0f, "sweepSphere prevents Held prop from crossing wall", "maxX=" + std::to_string(maxX));
    }

    // 7. 深沟无支撑 3s 回收到 lastSafePos，并发出 recoveredToSafe。
    {
        TelekinesisSystem sys;
        const glm::vec3 home(3.5f, -4.0f, 0.4f);
        sys.configure({{"pitbox", "crate", 0.42f, 0.8f, home}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = [](float x, float, float, float& outZ) {
            if (x > 5.0f) return false; // x>5 为深沟无支撑区
            outZ = 0.0f;
            return true;
        };
        const glm::vec3 pitEye(3.5f, 0.0f, 1.6f);
        const glm::vec3 pitHand(3.5f, 0.0f, 1.4f);
        const glm::vec3 pitPlayer(3.5f, 0.0f, 0.0f);
        TkInput grab;
        grab.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, grab, pitPlayer, pitHand, pitEye, aimAt(pitEye, home), q);
        const glm::vec3 savedLast = propById(sys, "pitbox")->lastSafePos;
        TkInput holdIn;
        for (int i = 0; i < 60; ++i) {
            sys.tick(1.0f / 60.0f, holdIn, pitPlayer, pitHand, pitEye, glm::vec3(1.0f, 0.0f, 0.1f), q);
        }
        TkInput drop;
        drop.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, drop, pitPlayer, pitHand, pitEye, glm::vec3(1.0f, 0.0f, 0.1f), q);
        bool recovered = false;
        for (int i = 0; i < 195; ++i) {
            recovered = sys.tick(1.0f / 60.0f, TkInput{}, pitPlayer, pitHand, pitEye,
                                 glm::vec3(1.0f, 0.0f, 0.1f), q).recoveredToSafe || recovered;
        }
        const TkPropRuntime* p = propById(sys, "pitbox");
        emit(recovered && p->state == TkPropState::Free && glm::length(p->pos - savedLast) < 0.05f,
             "3s unsupported fall recovers to lastSafePos with recoveredToSafe");
    }

    // 8. 落点位于 invalidDropSpot 区域时落地立即回 lastSafePos。
    {
        TelekinesisSystem sys;
        const glm::vec3 home(0.0f, -4.0f, 0.4f);
        sys.configure({{"doorbox", "crate", 0.42f, 0.8f, home}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        q.invalidDropSpot = [](const glm::vec3& bottomCenter) { return bottomCenter.x > 4.5f; };
        TkInput grab;
        grab.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, grab, player, hand, eye, aimAt(eye, home), q);
        const glm::vec3 savedLast = propById(sys, "doorbox")->lastSafePos;
        TkInput wheel;
        wheel.wheelDelta = -2.0f;
        sys.tick(1.0f / 60.0f, wheel, player, hand, eye, glm::vec3(1.0f, 0.0f, 0.15f), q);
        wheel.wheelDelta = 0.0f;
        for (int i = 0; i < 60; ++i) {
            sys.tick(1.0f / 60.0f, wheel, player, hand, eye, glm::vec3(1.0f, 0.0f, 0.15f), q);
        }
        TkInput drop;
        drop.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, drop, player, hand, eye, glm::vec3(1.0f, 0.0f, 0.15f), q);
        bool recovered = false;
        for (int i = 0; i < 180; ++i) {
            recovered = sys.tick(1.0f / 60.0f, TkInput{}, player, hand, eye,
                                 glm::vec3(1.0f, 0.0f, 0.15f), q).recoveredToSafe || recovered;
        }
        const TkPropRuntime* p = propById(sys, "doorbox");
        emit(recovered && p->state == TkPropState::Free && glm::length(p->pos - savedLast) < 0.05f,
             "invalidDropSpot landing immediately recovers to lastSafePos");
    }

    // 9. jumpPressed 自动安全放箱。
    {
        TelekinesisSystem sys;
        const glm::vec3 home(0.0f, -4.0f, 0.4f);
        sys.configure({{"jumpbox", "crate", 0.42f, 0.8f, home}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        TkInput grab;
        grab.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, grab, player, hand, eye, aimAt(eye, home), q);
        TkInput jump;
        jump.jumpPressed = true;
        TkStepEvents ev = sys.tick(1.0f / 60.0f, jump, player, hand, eye, aimAt(eye, home), q);
        emit(ev.dropped && sys.heldPropId().empty() && propById(sys, "jumpbox")->state != TkPropState::Held,
             "jumpPressed safely releases held crate");
    }

    // 10. 右键 cancelGrabPressed 取消抓且道具不丢失。
    {
        TelekinesisSystem sys;
        const glm::vec3 home(0.0f, -4.0f, 0.4f);
        sys.configure({{"rmbbox", "crate", 0.42f, 0.8f, home}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        TkInput grab;
        grab.grabOrDropPressed = true;
        sys.tick(1.0f / 60.0f, grab, player, hand, eye, aimAt(eye, home), q);
        TkInput cancel;
        cancel.cancelGrabPressed = true;
        TkStepEvents ev = sys.tick(1.0f / 60.0f, cancel, player, hand, eye, aimAt(eye, home), q);
        for (int i = 0; i < 90; ++i) sys.tick(1.0f / 60.0f, TkInput{}, player, hand, eye, aimAt(eye, home), q);
        const TkPropRuntime* p = propById(sys, "rmbbox");
        emit(ev.dropped && sys.heldPropId().empty() && sys.props().size() == 1 && p != nullptr &&
                 p->state == TkPropState::Free && p->pos.z >= 0.3f,
             "cancelGrabPressed safely drops without losing prop");
    }

    // 11-12. 压板确认时间 0.4s 与奖励只发一次。
    {
        TelekinesisSystem sys;
        TkPropDef def{"platebox", "crate", 0.42f, 0.8f, glm::vec3(0.0f, 0.0f, 0.4f)};
        TkSocketDef socket;
        socket.id = "s1";
        socket.pos = glm::vec3(0.0f);
        socket.acceptKind = "crate";
        socket.rewardFlag = "flag_tk_test";
        socket.journalKey = "tk_diary_1";
        socket.confirmSeconds = 0.4f;
        sys.configure({def}, {socket});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;

        sys.tick(0.2f, TkInput{}, player, hand, eye, glm::vec3(0.0f, -1.0f, 0.0f), q);
        const bool earlyNotSolved = !sys.socketSolved("s1");
        sys.tick(0.19f, TkInput{}, player, hand, eye, glm::vec3(0.0f, -1.0f, 0.0f), q);
        const bool before040NotSolved = !sys.socketSolved("s1");
        TkStepEvents solveEv = sys.tick(0.02f, TkInput{}, player, hand, eye, glm::vec3(0.0f, -1.0f, 0.0f), q);
        emit(earlyNotSolved && before040NotSolved && sys.socketSolved("s1") &&
                 solveEv.lockedSocketId == "s1" && solveEv.rewardFlag == "flag_tk_test" &&
                 solveEv.journalKey == "tk_diary_1" && propById(sys, "platebox")->state == TkPropState::Locked,
             "socket confirms after 0.4s and emits reward/journal once");

        bool repeatReward = false;
        for (int i = 0; i < 5; ++i) {
            TkStepEvents ev = sys.tick(0.2f, TkInput{}, player, hand, eye, glm::vec3(0.0f, -1.0f, 0.0f), q);
            repeatReward = repeatReward || !ev.rewardFlag.empty() || !ev.journalKey.empty() || !ev.lockedSocketId.empty();
        }
        emit(!repeatReward && sys.socketSolved("s1") && sys.solvedSocketCount() == 1,
             "solved socket never re-emits rewardFlag on later ticks");
    }

    // 13. restoreFromSaveFlags 恢复 Locked 且不再发奖励。
    {
        TelekinesisSystem sys;
        TkPropDef def{"savebox", "crate", 0.42f, 0.8f, glm::vec3(5.0f, 0.0f, 0.4f)};
        TkSocketDef socket;
        socket.id = "save_socket";
        socket.pos = glm::vec3(0.0f);
        socket.acceptKind = "crate";
        socket.rewardFlag = "flag_tk_saved";
        socket.journalKey = "tk_diary_saved";
        sys.configure({def}, {socket});
        sys.restoreFromSaveFlags({"flag_tk_saved"});
        TkWorldQuery q;
        q.supportZ = flatSupport;
        sys.setEnabled(true);
        TkStepEvents ev = sys.tick(0.5f, TkInput{}, player, hand, eye, glm::vec3(0.0f, -1.0f, 0.0f), q);
        emit(sys.socketSolved("save_socket") && sys.solvedSocketCount() == 1 &&
                 propById(sys, "savebox")->state == TkPropState::Locked && ev.rewardFlag.empty() &&
                 ev.journalKey.empty() && ev.lockedSocketId.empty(),
             "restoreFromSaveFlags restores Locked socket without reward");
    }

    // 14. 滚轮缩放夹在 [2.5, 10]。
    {
        TelekinesisSystem sys;
        sys.configure({{"wheelbox", "crate", 0.42f, 0.8f, glm::vec3(0.0f, -4.0f, 0.4f)}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        TkInput wheel;
        wheel.wheelDelta = 1.0f;
        for (int i = 0; i < 20; ++i) sys.tick(0.016f, wheel, player, hand, eye, glm::vec3(1.0f, 0.0f, 0.0f), q);
        const float minD = sys.holdDistance();
        wheel.wheelDelta = -1.0f;
        for (int i = 0; i < 20; ++i) sys.tick(0.016f, wheel, player, hand, eye, glm::vec3(1.0f, 0.0f, 0.0f), q);
        const float maxD = sys.holdDistance();
        emit(minD >= 2.5f && maxD <= 10.0f && std::abs(minD - 2.5f) < 1.0e-4f &&
                 std::abs(maxD - 10.0f) < 1.0e-4f,
             "mouse wheel clamps holdDistance to [2.5,10]");
    }

    // 15. 支线 B holdHeightOffset=0.6m 抬高垫可触发锁定。
    {
        TelekinesisSystem sys;
        TkPropDef def{"highbox", "crate", 0.42f, 0.8f, glm::vec3(0.0f, 0.0f, 1.0f)};
        TkSocketDef socket;
        socket.id = "raised_socket";
        socket.pos = glm::vec3(0.0f);
        socket.acceptKind = "crate";
        socket.rewardFlag = "flag_tk_high";
        socket.holdHeightOffset = 0.6f;
        sys.configure({def}, {socket});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = [](float x, float y, float, float& outZ) {
            outZ = (x * x + y * y <= 1.0f) ? 0.6f : 0.0f;
            return true;
        };
        sys.tick(0.2f, TkInput{}, player, hand, eye, glm::vec3(0.0f, -1.0f, 0.0f), q);
        sys.tick(0.21f, TkInput{}, player, hand, eye, glm::vec3(0.0f, -1.0f, 0.0f), q);
        const TkPropRuntime* p = propById(sys, "highbox");
        const float bottomZ = p->pos.z - p->def.height * 0.5f;
        emit(sys.socketSolved("raised_socket") && p->state == TkPropState::Locked &&
                 std::abs(bottomZ - 0.6f) < 1.0e-4f,
             "holdHeightOffset=0.6 locks prop with bottom at 0.6m");
    }

    // 16. 正常高亮与 forceReleaseToSafe 收线归位。
    {
        TelekinesisSystem sys;
        const glm::vec3 home(0.0f, -4.0f, 0.4f);
        sys.configure({{"hlbox", "crate", 0.42f, 0.8f, home}}, {});
        sys.setEnabled(true);
        TkWorldQuery q;
        q.supportZ = flatSupport;
        sys.tick(0.016f, TkInput{}, player, hand, eye, aimAt(eye, home), q);
        const bool highlighted = sys.highlightedPropId() == "hlbox";
        TkInput grab;
        grab.grabOrDropPressed = true;
        sys.tick(0.016f, grab, player, hand, eye, aimAt(eye, home), q);
        const glm::vec3 expectedSafe = propById(sys, "hlbox")->lastSafePos;
        sys.forceReleaseToSafe();
        const TkPropRuntime* p = propById(sys, "hlbox");
        emit(highlighted && !sys.enabled() && sys.heldPropId().empty() && sys.highlightedPropId().empty() &&
                 p->state != TkPropState::Held && glm::length(p->pos - expectedSafe) < 1.0e-4f,
             "highlight works and forceReleaseToSafe returns held prop to lastSafePos");
    }
}

} // namespace game
