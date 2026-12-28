#include "game/field_magic.h"

#include <algorithm>
#include <cmath>

namespace game {
namespace {

constexpr float kEpsilon = 1e-4f;
constexpr float kSteamSightHeight = 3.5f;

int configIndex(Element e) {
    return std::clamp(static_cast<int>(e), 0, 2);
}

float horizontalDistance(const glm::vec3& a, const glm::vec3& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

glm::vec2 towardFieldAxis(const glm::vec3& from, const glm::vec3& fieldCenter) {
    const float dx = fieldCenter.x - from.x;
    const float dy = fieldCenter.y - from.y;
    const float len = std::hypot(dx, dy);
    if (len <= 1e-6f) {
        return {0.0f, 0.0f};
    }
    return {dx / len, dy / len};
}

bool fieldOverlapsTarget(const ElementField& field, const FieldTargetInfo& target) {
    const float dx = std::max(std::abs(field.center.x - target.center.x) - target.halfExtents.x, 0.0f);
    const float dy = std::max(std::abs(field.center.y - target.center.y) - target.halfExtents.y, 0.0f);
    if (dx * dx + dy * dy > field.radius * field.radius) {
        return false;
    }
    const float targetBottom = target.center.z - target.halfExtents.z;
    const float targetTop = target.center.z + target.halfExtents.z;
    const float fieldBottom = field.center.z;
    const float fieldTop = field.center.z + field.height;
    return targetTop >= fieldBottom && targetBottom <= fieldTop;
}

bool pointInFieldCylinder(const ElementField& field, const glm::vec3& point, float extraRadius) {
    const float r = field.radius + std::max(0.0f, extraRadius);
    if (horizontalDistance(point, field.center) > r) {
        return false;
    }
    return point.z >= field.center.z - extraRadius &&
           point.z <= field.center.z + field.height + extraRadius;
}

int lampKey(const FieldTargetInfo& target, std::size_t targetIndex) {
    return target.lampIndex >= 0 ? target.lampIndex : static_cast<int>(targetIndex);
}

void resetChargeState(FieldChargePhase& phase, float& heldTime, bool& bufferedPress,
                      float& bufferTime) {
    phase = FieldChargePhase::Idle;
    heldTime = 0.0f;
    bufferedPress = false;
    bufferTime = 0.0f;
}

} // namespace

void FieldChargeController::reset() {
    resetChargeState(phase_, heldTime_, bufferedPress_, bufferTime_);
}

float FieldChargeController::ratio() const {
    const float chargeTime = cfg_.elements[configIndex(element_)].chargeTime;
    if (chargeTime <= 0.0f) {
        return 1.0f;
    }
    return std::clamp(heldTime_ / chargeTime, 0.0f, 1.0f);
}

FieldChargeEvent FieldChargeController::tick(float dt, Element element, bool rbPressed,
                                             bool rbReleased, bool rbHeld, bool canBegin,
                                             bool cancelRequested, Element& outElement) {
    dt = std::max(0.0f, dt);
    if (phase_ == FieldChargePhase::Idle) {
        if (!bufferedPress_) {
            bufferTime_ = 0.0f;
        } else {
            bufferTime_ += dt;
            if (bufferTime_ > 0.25f) {
                bufferedPress_ = false;
                bufferTime_ = 0.0f;
            }
        }

        const bool bufferedStart = bufferedPress_ && canBegin && rbHeld;
        if (canBegin && (rbPressed || bufferedStart)) {
            phase_ = FieldChargePhase::Charging;
            heldTime_ = 0.0f;
            element_ = element;
            bufferedPress_ = false;
            bufferTime_ = 0.0f;
            return FieldChargeEvent::Started;
        }
        return FieldChargeEvent::None;
    }

    if (cancelRequested) {
        reset();
        return FieldChargeEvent::CancelledNoCooldown;
    }

    heldTime_ += dt;
    const auto& params = cfg_.elements[configIndex(element_)];
    if (heldTime_ + kEpsilon >= params.chargeTime) {
        phase_ = FieldChargePhase::ChargeReady;
    }

    if (rbReleased || !rbHeld) {
        const bool tooEarly = heldTime_ + kEpsilon < params.chargeTime;
        reset();
        if (tooEarly) {
            return FieldChargeEvent::CancelledEarly;
        }
        outElement = element_;
        return FieldChargeEvent::Released;
    }

    if (heldTime_ + kEpsilon >= params.chargeTime + params.maxOverhold) {
        reset();
        outElement = element_;
        return FieldChargeEvent::AutoReleased;
    }

    return FieldChargeEvent::None;
}

void FieldMagicSystem::clearAll() {
    fields_.clear();
    clouds_.clear();
    nextId_ = 1;
    nextSerial_ = 1;
    steamComboCount_ = 0;
    firenadoComboCount_ = 0;
}

int FieldMagicSystem::spawnField(Element element, const glm::vec3& center) {
    const auto& params = cfg_.elements[configIndex(element)];

    if (element == Element::Fire) {
        for (auto& field : fields_) {
            if (field.baseElement != Element::Wind || field.fusedFirenado) {
                continue;
            }
            const float overlapLimit = (field.radius + params.radius) * cfg_.overlapRatioFirenado;
            if (horizontalDistance(field.center, center) < overlapLimit) {
                field.fusedFirenado = true;
                field.visualElement = Element::Fire;
                field.remaining = std::max(field.remaining, cfg_.firenadoMinDuration);
                ++firenadoComboCount_;
                return field.id;
            }
        }
    }

    if (element == Element::Fire || element == Element::Water) {
        const Element opposite = element == Element::Fire ? Element::Water : Element::Fire;
        for (auto it = fields_.begin(); it != fields_.end(); ++it) {
            if (it->baseElement != opposite) {
                continue;
            }
            const float overlapLimit = (it->radius + params.radius) * cfg_.overlapRatioSteam;
            if (horizontalDistance(it->center, center) < overlapLimit) {
                glm::vec3 cloudCenter = (it->center + center) * 0.5f;
                cloudCenter.z = it->center.z;
                SteamCloud cloud;
                cloud.id = nextId_++;
                cloud.center = cloudCenter;
                cloud.radius = cfg_.steamRadius;
                cloud.remaining = cfg_.steamCloudDuration;
                clouds_.push_back(cloud);
                fields_.erase(it);
                ++steamComboCount_;
                return 0;
            }
        }
    }

    fields_.erase(std::remove_if(fields_.begin(), fields_.end(),
                                 [element](const ElementField& field) {
                                     return field.baseElement == element;
                                 }),
                  fields_.end());

    if (cfg_.maxFields <= 0) {
        return 0;
    }
    if (static_cast<int>(fields_.size()) >= cfg_.maxFields) {
        auto oldest = fields_.end();
        for (auto it = fields_.begin(); it != fields_.end(); ++it) {
            if (oldest == fields_.end()) {
                oldest = it;
                continue;
            }
            const bool sameFusionClass = it->fusedFirenado == oldest->fusedFirenado;
            if ((!it->fusedFirenado && oldest->fusedFirenado) ||
                (sameFusionClass && it->id < oldest->id)) {
                oldest = it;
            }
        }
        if (oldest != fields_.end()) {
            fields_.erase(oldest);
        }
    }

    ElementField field;
    field.id = nextId_++;
    field.baseElement = element;
    field.visualElement = element;
    field.center = center;
    field.radius = params.radius;
    field.height = params.height;
    field.remaining = params.duration;
    field.ownerCastSerial = nextSerial_++;
    fields_.push_back(field);
    return field.id;
}

FieldTickResult FieldMagicSystem::tick(
    float dt, const std::vector<FieldTargetInfo>& targets,
    const std::vector<FieldEnemyInfo>& enemies,
    const std::function<bool(int, const glm::vec3&, const glm::vec3&)>& hasLineOfSight) {
    FieldTickResult result;
    dt = std::max(0.0f, dt);

    for (auto it = clouds_.begin(); it != clouds_.end();) {
        it->remaining -= dt;
        if (it->remaining <= kEpsilon) {
            it = clouds_.erase(it);
        } else {
            ++it;
        }
    }

    for (auto& field : fields_) {
        const auto& params = cfg_.elements[configIndex(field.baseElement)];
        const float interval = params.tickInterval > 0.0f ? params.tickInterval : 0.1f;
        field.remaining -= dt;
        field.tickAccum += dt;

        int guard = 0;
        while (field.tickAccum + kEpsilon >= interval && guard < 1000) {
            field.tickAccum -= interval;
            if (field.tickAccum < 0.0f && field.tickAccum > -kEpsilon) {
                field.tickAccum = 0.0f;
            }
            ++guard;

            for (std::size_t i = 0; i < targets.size(); ++i) {
                const auto& target = targets[i];
                if (!target.continuous || target.ashLamp) {
                    continue;
                }
                if (!fieldOverlapsTarget(field, target)) {
                    continue;
                }
                const glm::vec3 fieldEye = field.center + glm::vec3(0.0f, 0.0f, 1.0f);
                if (hasLineOfSight && !hasLineOfSight(static_cast<int>(i), fieldEye, target.center)) {
                    continue;
                }
                FieldReactionRequest request;
                request.targetId = target.id;
                request.element = field.baseElement;
                request.discreteDirect = false;
                request.targetIndex = static_cast<int>(i);
                request.dt = interval;
                result.reactions.push_back(request);
            }

            if (field.baseElement == Element::Fire || field.baseElement == Element::Water) {
                int boundTargetIndex = -1;
                if (field.boundLampIndex >= 0) {
                    for (std::size_t i = 0; i < targets.size(); ++i) {
                        if (targets[i].ashLamp && lampKey(targets[i], i) == field.boundLampIndex) {
                            boundTargetIndex = static_cast<int>(i);
                            break;
                        }
                    }
                    if (boundTargetIndex < 0) {
                        field.boundLampIndex = -1;
                    }
                }

                if (field.boundLampIndex < 0) {
                    float bestDistance = cfg_.lampBindMaxHorizontalDist;
                    int bestIndex = -1;
                    for (std::size_t i = 0; i < targets.size(); ++i) {
                        if (!targets[i].ashLamp) {
                            continue;
                        }
                        const float dist = horizontalDistance(field.center, targets[i].center);
                        if (dist <= bestDistance + kEpsilon) {
                            if (bestIndex < 0 || dist < bestDistance - kEpsilon) {
                                bestDistance = dist;
                                bestIndex = static_cast<int>(i);
                            }
                        }
                    }
                    if (bestIndex >= 0) {
                        field.boundLampIndex = lampKey(targets[bestIndex],
                                                       static_cast<std::size_t>(bestIndex));
                        boundTargetIndex = bestIndex;
                    }
                }

                if (boundTargetIndex >= 0 && field.boundLampIndex >= 0) {
                    const auto& lamp = targets[boundTargetIndex];
                    FieldReactionRequest request;
                    request.targetId = lamp.id;
                    request.element = field.baseElement;
                    request.discreteDirect = false;
                    request.targetIndex = boundTargetIndex;
                    request.dt = interval;
                    request.lampBound = true;
                    request.lampIndex = field.boundLampIndex;
                    result.reactions.push_back(request);
                }
            }

            for (const auto& enemy : enemies) {
                if (!enemy.alive) {
                    continue;
                }
                if (horizontalDistance(field.center, enemy.pos) > field.radius + enemy.radius * 0.5f) {
                    continue;
                }
                const float enemyCenterZ = enemy.pos.z + enemy.centerZOffset;
                if (enemyCenterZ < field.center.z - 0.3f || enemyCenterZ > field.center.z + field.height) {
                    continue;
                }
                const glm::vec3 fieldEye = field.center + glm::vec3(0.0f, 0.0f, 1.0f);
                const glm::vec3 enemyCenter(enemy.pos.x, enemy.pos.y, enemyCenterZ);
                if (hasLineOfSight && !hasLineOfSight(enemy.index, fieldEye, enemyCenter)) {
                    continue;
                }

                FieldEnemyEffect effect;
                effect.enemyIndex = enemy.index;
                if (field.fusedFirenado) {
                    effect.element = Element::Fire;
                    effect.damage = cfg_.firenadoDps * interval;
                    effect.applyBurn = true;
                    if (!enemy.boss) {
                        const float pullSpeed = std::max(0.0f, std::min(cfg_.firenadoPullSpeed, 2.0f));
                        const glm::vec2 pull = towardFieldAxis(enemy.pos, field.center) * pullSpeed;
                        effect.pushX = pull.x;
                        effect.pushY = pull.y;
                    }
                } else {
                    effect.element = field.baseElement;
                    effect.damage = params.damagePerSecond * interval;
                    if (field.baseElement == Element::Wind && !enemy.boss) {
                        const glm::vec2 push = towardFieldAxis(enemy.pos, field.center) * 2.0f;
                        effect.pushX = push.x;
                        effect.pushY = push.y;
                    } else if (field.baseElement == Element::Water) {
                        effect.applyWet = true;
                    } else if (field.baseElement == Element::Fire) {
                        effect.applyBurn = true;
                    }
                }
                result.enemyEffects.push_back(effect);
            }
        }
    }

    fields_.erase(std::remove_if(fields_.begin(), fields_.end(),
                                 [](const ElementField& field) { return field.remaining <= kEpsilon; }),
                  fields_.end());
    return result;
}

bool FieldMagicSystem::applyDirectAimOnRelease(
    Element element, const FieldDirectAimQuery& aim, float range,
    const std::vector<FieldTargetInfo>& targets,
    const std::function<bool(int)>& targetLosClear, FieldTickResult& result) const {
    const float dirLen = glm::length(aim.rayDir);
    if (dirLen <= 1e-6f || range <= 0.0f || !aim.segmentClear) {
        return false;
    }
    const glm::vec3 dir = aim.rayDir / dirLen;
    const float coneCos = std::cos(glm::radians(
        cfg_.elements[configIndex(element)].discreteConeDeg));

    int bestIndex = -1;
    float bestAngle = 0.0f;
    float bestDistance = 0.0f;
    for (std::size_t i = 0; i < targets.size(); ++i) {
        const auto& target = targets[i];
        if (target.continuous || target.ashLamp) {
            continue;
        }
        const glm::vec3 toTarget = target.center - aim.rayOrigin;
        const float distance = glm::length(toTarget);
        if (distance <= 1e-6f || distance > range) {
            continue;
        }
        const float rayT = glm::dot(toTarget, dir);
        if (rayT <= 0.0f || rayT > range + kEpsilon) {
            continue;
        }
        const float cosAngle = std::clamp(glm::dot(dir, toTarget / distance), -1.0f, 1.0f);
        if (cosAngle < coneCos - 1e-6f) {
            continue;
        }
        const float angle = std::acos(cosAngle);
        if (targetLosClear && !targetLosClear(static_cast<int>(i))) {
            continue;
        }
        if (bestIndex < 0 || angle < bestAngle - 1e-5f ||
            (std::abs(angle - bestAngle) <= 1e-5f && distance < bestDistance)) {
            bestIndex = static_cast<int>(i);
            bestAngle = angle;
            bestDistance = distance;
        }
    }

    if (bestIndex < 0) {
        return false;
    }
    FieldReactionRequest request;
    request.targetId = targets[bestIndex].id;
    request.element = element;
    request.discreteDirect = true;
    request.targetIndex = bestIndex;
    request.dt = 0.0f;
    result.reactions.push_back(request);
    return true;
}

int FieldMagicSystem::onBasicProjectileOverlap(
    Element projElement, const glm::vec3& projPos, float projRadius,
    std::vector<FieldTickResult::Burst>& outBursts) {
    for (auto it = fields_.begin(); it != fields_.end(); ++it) {
        if (!pointInFieldCylinder(*it, projPos, projRadius)) {
            continue;
        }
        const bool steamPair = (projElement == Element::Fire && it->baseElement == Element::Water) ||
                               (projElement == Element::Water && it->baseElement == Element::Fire);
        if (steamPair) {
            glm::vec3 burstPos = (projPos + it->center) * 0.5f;
            burstPos.z = std::clamp(projPos.z, it->center.z, it->center.z + it->height);

            SteamCloud cloud;
            cloud.id = nextId_++;
            cloud.center = glm::vec3(burstPos.x, burstPos.y, it->center.z);
            cloud.radius = cfg_.steamRadius;
            cloud.remaining = cfg_.steamCloudDuration;

            outBursts.push_back({burstPos, cfg_.steamRadius, cfg_.steamDamage, true});
            clouds_.push_back(cloud);
            fields_.erase(it);
            ++steamComboCount_;
            return 2;
        }

        if (projElement == Element::Fire && !it->fusedFirenado &&
            it->baseElement == Element::Wind) {
            it->fusedFirenado = true;
            it->visualElement = Element::Fire;
            it->remaining = std::max(it->remaining, cfg_.firenadoMinDuration);
            ++firenadoComboCount_;
            outBursts.push_back({it->center, cfg_.firenadoBurstRadius,
                                 cfg_.firenadoBurstDamage, false});
            return 1;
        }
    }
    return 0;
}

bool FieldMagicSystem::sightObscuredBySteam(const glm::vec3& a, const glm::vec3& b) const {
    for (const auto& cloud : clouds_) {
        if (segmentIntersectsCylinder(a, b, cloud.center, cloud.radius, kSteamSightHeight)) {
            return true;
        }
    }
    return false;
}

bool FieldMagicSystem::hasWindFieldUnfused() const {
    for (const auto& field : fields_) {
        if (field.baseElement == Element::Wind && !field.fusedFirenado) {
            return true;
        }
    }
    return false;
}

glm::vec3 resolveFieldLanding(
    const glm::vec3& handOrigin, const glm::vec3& surfacePoint, float maxRange,
    const std::function<float(float, float, float)>& groundZ,
    const std::function<bool(const glm::vec3&, float)>& overlapsAt) {
    maxRange = std::max(0.0f, maxRange);
    glm::vec2 offset(surfacePoint.x - handOrigin.x, surfacePoint.y - handOrigin.y);
    const float offsetLen = glm::length(offset);
    if (offsetLen > maxRange && offsetLen > 1e-6f) {
        offset *= maxRange / offsetLen;
    }

    glm::vec2 candidate(handOrigin.x + offset.x, handOrigin.y + offset.y);
    const auto sampleGround = [&](const glm::vec2& p) {
        const float z = groundZ ? groundZ(p.x, p.y, handOrigin.z) : handOrigin.z;
        return glm::vec3(p.x, p.y, z);
    };
    const auto horizontalDistFromHand = [&](const glm::vec2& p) {
        return std::hypot(p.x - handOrigin.x, p.y - handOrigin.y);
    };

    glm::vec3 resolved = sampleGround(candidate);
    const float initialDist = horizontalDistFromHand(candidate);
    const int maxSteps = std::max(1, static_cast<int>(std::ceil(std::max(0.0f, initialDist - 1.5f) / 0.5f)) + 2);
    for (int iteration = 0; iteration < maxSteps && overlapsAt && overlapsAt(resolved, 0.5f); ++iteration) {
        const float currentDist = horizontalDistFromHand(candidate);
        if (currentDist <= 1.5f + kEpsilon) {
            break;
        }
        const glm::vec2 fromHand = candidate - glm::vec2(handOrigin.x, handOrigin.y);
        const float dirLen = glm::length(fromHand);
        const glm::vec2 unit = dirLen > 1e-6f ? fromHand / dirLen : glm::vec2(1.0f, 0.0f);
        const float nextDist = std::max(1.5f, currentDist - 0.5f);
        candidate = glm::vec2(handOrigin.x, handOrigin.y) + unit * nextDist;
        resolved = sampleGround(candidate);
    }
    return resolved;
}

bool segmentIntersectsCylinder(const glm::vec3& a, const glm::vec3& b, const glm::vec3& center,
                               float radius, float height) {
    radius = std::max(0.0f, radius);
    height = std::max(0.0f, height);
    const glm::vec3 p(a.x - center.x, a.y - center.y, a.z - center.z);
    const glm::vec3 d(b.x - a.x, b.y - a.y, b.z - a.z);
    const float radiusSq = radius * radius;

    const auto inside = [&](float s) {
        const glm::vec3 q = p + d * s;
        return q.z >= -kEpsilon && q.z <= height + kEpsilon &&
               q.x * q.x + q.y * q.y <= radiusSq + kEpsilon;
    };
    if (inside(0.0f) || inside(1.0f)) {
        return true;
    }

    const float qa = d.x * d.x + d.y * d.y;
    const float qb = 2.0f * (p.x * d.x + p.y * d.y);
    const float qc = p.x * p.x + p.y * p.y - radiusSq;
    if (qa > 1e-10f) {
        const float discriminant = qb * qb - 4.0f * qa * qc;
        if (discriminant >= 0.0f) {
            const float root = std::sqrt(discriminant);
            const float s1 = (-qb - root) / (2.0f * qa);
            const float s2 = (-qb + root) / (2.0f * qa);
            if ((s1 >= -kEpsilon && s1 <= 1.0f + kEpsilon && inside(std::clamp(s1, 0.0f, 1.0f))) ||
                (s2 >= -kEpsilon && s2 <= 1.0f + kEpsilon && inside(std::clamp(s2, 0.0f, 1.0f)))) {
                return true;
            }
        }
    }

    if (std::abs(d.z) > 1e-10f) {
        for (float capZ : {0.0f, height}) {
            const float s = (capZ - p.z) / d.z;
            if (s >= -kEpsilon && s <= 1.0f + kEpsilon && inside(std::clamp(s, 0.0f, 1.0f))) {
                return true;
            }
        }
    }
    return false;
}

void runFieldMagicSelfTests(
    const std::function<void(bool, const std::string&, const std::string&)>& check) {
    const auto run = [&check](bool ok, const std::string& name) {
        check(ok, "EXP/Field", name);
    };
    const auto noLosBlock = [](int, const glm::vec3&, const glm::vec3&) { return true; };
    const auto allLosClear = [](int) { return true; };

    {
        FieldChargeController charge;
        Element out = Element::Wind;
        run(charge.phase() == FieldChargePhase::Idle && charge.ratio() == 0.0f,
            "charge initial idle");
        run(charge.tick(0.016f, Element::Fire, true, false, true, false, false, out) ==
                FieldChargeEvent::None && charge.phase() == FieldChargePhase::Idle,
            "charge canBegin false does not start");

        FieldChargeController early;
        early.tick(0.016f, Element::Water, true, false, true, true, false, out);
        FieldChargeEvent earlyEvent = FieldChargeEvent::None;
        for (int i = 0; i < 4; ++i) {
            early.tick(0.1f, Element::Water, false, false, true, true, false, out);
        }
        earlyEvent = early.tick(0.1f, Element::Water, false, true, false, true, false, out);
        run(earlyEvent == FieldChargeEvent::CancelledEarly && early.phase() == FieldChargePhase::Idle,
            "charge early release 0.5s cancelled early");

        FieldChargeController full;
        full.tick(0.0f, Element::Fire, true, false, true, true, false, out);
        for (int i = 0; i < 10; ++i) {
            full.tick(0.1f, Element::Fire, false, false, true, true, false, out);
        }
        const bool readyPhase = full.phase() == FieldChargePhase::ChargeReady &&
                                std::abs(full.ratio() - 1.0f) < 1e-4f;
        const FieldChargeEvent releaseEvent =
            full.tick(0.0f, Element::Fire, false, true, false, true, false, out);
        run(readyPhase && releaseEvent == FieldChargeEvent::Released &&
                out == Element::Fire && full.phase() == FieldChargePhase::Idle,
            "charge 1.0s full release");

        FieldChargeController overhold;
        overhold.tick(0.0f, Element::Wind, true, false, true, true, false, out);
        FieldChargeEvent autoEvent = FieldChargeEvent::None;
        for (int i = 0; i < 24; ++i) {
            autoEvent = overhold.tick(0.1f, Element::Wind, false, false, true, true, false, out);
        }
        run(autoEvent == FieldChargeEvent::None &&
                overhold.phase() == FieldChargePhase::ChargeReady,
            "charge still held before 2.5s not auto released");
        autoEvent = overhold.tick(0.1f, Element::Wind, false, false, true, true, false, out);
        run(autoEvent == FieldChargeEvent::AutoReleased && out == Element::Wind &&
                overhold.phase() == FieldChargePhase::Idle,
            "charge 2.5s auto released to idle");

        FieldChargeController dodge;
        dodge.tick(0.1f, Element::Fire, true, false, true, true, false, out);
        dodge.tick(0.5f, Element::Fire, false, false, true, true, false, out);
        out = Element::Water;
        const FieldChargeEvent cancelEvent =
            dodge.tick(0.016f, Element::Fire, false, false, true, true, true, out);
        run(cancelEvent == FieldChargeEvent::CancelledNoCooldown &&
                dodge.phase() == FieldChargePhase::Idle && out == Element::Water,
            "charge dodge cancel no cooldown no field");

        FieldChargeController modal;
        modal.tick(0.1f, Element::Fire, true, false, true, true, false, out);
        for (int i = 0; i < 10; ++i) {
            modal.tick(0.1f, Element::Fire, false, false, true, true, false, out);
        }
        run(modal.tick(0.016f, Element::Fire, false, false, true, true, true, out) ==
                FieldChargeEvent::CancelledNoCooldown && modal.phase() == FieldChargePhase::Idle,
            "charge modal cancel at ready no cooldown");

        FieldChargeController buffered;
        buffered.setBufferedPress(true);
        const FieldChargeEvent bufferStart =
            buffered.tick(0.016f, Element::Wind, false, false, true, true, false, out);
        run(bufferStart == FieldChargeEvent::Started && !buffered.bufferedPress() &&
                buffered.phase() == FieldChargePhase::Charging,
            "charge buffered rmb press starts when canBegin");

        FieldChargeController bufferTimeout;
        bufferTimeout.setBufferedPress(true);
        const FieldChargeEvent timeoutEvent =
            bufferTimeout.tick(0.26f, Element::Wind, false, false, false, false, false, out);
        run(timeoutEvent == FieldChargeEvent::None && !bufferTimeout.bufferedPress() &&
                bufferTimeout.phase() == FieldChargePhase::Idle,
            "charge input buffer expires after 0.25s");

        buffered.reset();
        run(buffered.phase() == FieldChargePhase::Idle && !buffered.bufferedPress() &&
                buffered.heldTime() == 0.0f,
            "charge reset clears phase heldTime and buffer");
    }

    {
        const glm::vec3 landing = resolveFieldLanding(
            {0.0f, 0.0f, 2.0f}, {30.0f, 0.0f, 0.0f}, 12.0f,
            [](float x, float, float) { return x * 0.1f; },
            [](const glm::vec3&, float) { return false; });
        run(std::hypot(landing.x, landing.y) <= 12.01f &&
                std::abs(landing.z - landing.x * 0.1f) < 1e-4f,
            "landing clamps horizontal range and samples groundZ");

        const glm::vec3 retreated = resolveFieldLanding(
            {0.0f, 0.0f, 1.0f}, {8.0f, 0.0f, 0.0f}, 12.0f,
            [](float, float, float refZ) { return refZ; },
            [](const glm::vec3& p, float) { return p.x > 5.0f; });
        run(retreated.x <= 5.0f && retreated.x >= 1.49f &&
                std::abs(retreated.z - 1.0f) < 1e-4f,
            "landing retreats from wall overlap in 0.5m steps");
    }

    {
        FieldMagicSystem sys;
        sys.spawnField(Element::Water, {0.0f, 0.0f, 0.0f});
        const int firstId = sys.fields().front().id;
        sys.spawnField(Element::Water, {5.0f, 0.0f, 0.0f});
        run(sys.fields().size() == 1 && sys.fields()[0].baseElement == Element::Water &&
                sys.fields()[0].center.x == 5.0f && sys.fields()[0].id != firstId,
            "same base element replaces old field");

        sys.clearAll();
        sys.spawnField(Element::Wind, {0.0f, 0.0f, 0.0f});
        sys.spawnField(Element::Fire, {30.0f, 0.0f, 0.0f});
        sys.spawnField(Element::Water, {60.0f, 0.0f, 0.0f});
        run(sys.fields().size() == 2 && sys.fields()[0].baseElement == Element::Fire &&
                sys.fields()[1].baseElement == Element::Water,
            "max two fields evicts oldest when three elements far apart");

        sys.clearAll();
        sys.spawnField(Element::Wind, {0.0f, 0.0f, 0.0f});
        run(sys.hasWindFieldUnfused(), "unfused wind field query true");
        sys.spawnField(Element::Wind, {2.0f, 0.0f, 0.0f});
        run(sys.hasWindFieldUnfused() && sys.fields().size() == 1,
            "wind field replacement keeps unfused query true");
    }

    {
        FieldMagicSystem sys;
        FieldTargetInfo target;
        target.id = "roots";
        target.center = {1.0f, 0.0f, 1.0f};
        target.halfExtents = {0.5f, 0.5f, 1.0f};
        target.continuous = true;
        std::vector<FieldTargetInfo> targets{target};
        sys.spawnField(Element::Wind, {0.0f, 0.0f, 0.0f});
        float totalDt = 0.0f;
        int reactionCount = 0;
        for (int i = 0; i < 50; ++i) {
            const auto tickResult = sys.tick(0.1f, targets, {}, noLosBlock);
            for (const auto& r : tickResult.reactions) {
                totalDt += r.dt;
                ++reactionCount;
                if (r.element != Element::Wind || r.discreteDirect || r.lampBound) {
                    totalDt = -100.0f;
                }
            }
        }
        run(reactionCount == 50 && std::abs(totalDt - 5.0f) < 0.02f && sys.fields().empty(),
            "continuous target receives 5s coverage dt and field expires");

        sys.spawnField(Element::Wind, {0.0f, 0.0f, 0.0f});
        const auto wallResult = sys.tick(1.0f, targets, {},
                                         [](int, const glm::vec3&, const glm::vec3&) { return false; });
        run(wallResult.reactions.empty(), "wall behind target blocks continuous field reaction");

        sys.clearAll();
        sys.spawnField(Element::Wind, {0.0f, 0.0f, 0.0f});
        FieldEnemyInfo hiddenEnemy;
        hiddenEnemy.index = 7;
        hiddenEnemy.pos = {1.0f, 0.0f, 0.0f};
        const auto enemyWall = sys.tick(0.1f, {}, {hiddenEnemy},
                                        [](int, const glm::vec3&, const glm::vec3&) { return false; });
        run(enemyWall.enemyEffects.empty(), "wall behind enemy blocks field enemy damage");
    }

    {
        FieldMagicSystem sys;
        std::vector<FieldTargetInfo> braziers;
        for (int i = 0; i < 4; ++i) {
            FieldTargetInfo b;
            b.id = "brazier_" + std::to_string(i);
            b.center = {-1.0f + 0.6f * i, 0.5f, 0.8f};
            b.halfExtents = {0.2f, 0.2f, 0.5f};
            b.continuous = false;
            braziers.push_back(b);
        }
        sys.spawnField(Element::Fire, {0.0f, 0.0f, 0.0f});
        int discreteInAoe = 0;
        for (int i = 0; i < 100; ++i) {
            const auto tr = sys.tick(0.02f, braziers, {}, noLosBlock);
            for (const auto& r : tr.reactions) {
                if (!r.discreteDirect || r.targetId.rfind("brazier_", 0) == 0) {
                    ++discreteInAoe;
                }
            }
        }
        run(discreteInAoe == 0, "S6 four discrete braziers never triggered by AoE ticks");

        FieldDirectAimQuery aim;
        aim.rayOrigin = {0.0f, -10.0f, 0.8f};
        aim.rayDir = glm::normalize(braziers[2].center - aim.rayOrigin);
        FieldTickResult directResult;
        const bool aimed = sys.applyDirectAimOnRelease(Element::Fire, aim, 14.0f, braziers,
                                                        allLosClear, directResult);
        run(aimed && directResult.reactions.size() == 1 &&
                directResult.reactions[0].targetId == braziers[2].id &&
                directResult.reactions[0].discreteDirect && directResult.reactions[0].dt == 0.0f,
            "S6 direct aim emits exactly one discreteDirect on aimed brazier");

        aim.rayDir = glm::normalize(glm::vec3(4.0f, 0.0f, 0.0f));
        FieldTickResult missResult;
        run(!sys.applyDirectAimOnRelease(Element::Fire, aim, 14.0f, braziers, allLosClear, missResult) &&
                missResult.reactions.empty(),
            "direct aim outside 3 degree cone misses discrete target");
        run(!sys.applyDirectAimOnRelease(Element::Fire, aim, 14.0f, braziers,
                                         [](int) { return false; }, missResult) &&
                missResult.reactions.empty(),
            "direct aim respects target LOS callback");
    }

    {
        FieldMagicSystem sys;
        FieldTargetInfo valve;
        valve.id = "S5_valve";
        valve.center = {0.0f, 1.0f, 1.0f};
        valve.halfExtents = {0.3f, 0.3f, 0.5f};
        valve.continuous = false;
        sys.spawnField(Element::Water, {0.0f, 0.0f, 0.0f});
        const auto aoe = sys.tick(0.1f, {valve}, {}, noLosBlock);
        FieldDirectAimQuery aim;
        aim.rayOrigin = {0.0f, 0.0f, 1.0f};
        aim.rayDir = {0.0f, 1.0f, 0.0f};
        FieldTickResult direct;
        const bool ok = sys.applyDirectAimOnRelease(Element::Water, aim, 14.0f, {valve},
                                                     allLosClear, direct);
        run(aoe.reactions.empty() && ok && direct.reactions.size() == 1 &&
                direct.reactions[0].targetId == "S5_valve",
            "S5 discrete valve AoE ignored and direct aim hits once");
    }

    {
        FieldMagicSystem sys;
        FieldTargetInfo lampA;
        lampA.id = "S3_lamp_A";
        lampA.center = {1.0f, 0.0f, 1.0f};
        lampA.halfExtents = {0.3f, 0.3f, 0.8f};
        lampA.continuous = true;
        lampA.ashLamp = true;
        lampA.lampIndex = 0;
        FieldTargetInfo lampB = lampA;
        lampB.id = "S3_lamp_B";
        lampB.center = {12.0f, 0.0f, 1.0f};
        lampB.lampIndex = 1;
        std::vector<FieldTargetInfo> lamps{lampA, lampB};

        sys.spawnField(Element::Fire, {0.0f, 0.0f, 0.0f});
        int lampTicks = 0;
        bool onlyA = true;
        for (int i = 0; i < 20; ++i) {
            const auto tr = sys.tick(0.1f, lamps, {}, noLosBlock);
            for (const auto& r : tr.reactions) {
                if (!r.lampBound || r.lampIndex != 0 || r.targetId != lampA.id) {
                    onlyA = false;
                } else {
                    ++lampTicks;
                }
            }
        }
        run(onlyA && lampTicks == 20 && sys.fields()[0].boundLampIndex == 0,
            "lamp binding locks nearest lamp A and never progresses lamp B");

        sys.clearAll();
        sys.spawnField(Element::Fire, {-2.5f, 0.0f, 0.0f});
        const auto farLamp = sys.tick(0.5f, lamps, {}, noLosBlock);
        bool anyLamp = false;
        for (const auto& r : farLamp.reactions) {
            anyLamp = anyLamp || r.lampBound;
        }
        run(!anyLamp && sys.fields()[0].boundLampIndex == -1,
            "field beyond 2.5m from all lamps stays unbound");

        sys.clearAll();
        sys.spawnField(Element::Water, {11.0f, 0.0f, 0.0f});
        const auto waterLamp = sys.tick(0.2f, lamps, {}, noLosBlock);
        bool waterOnB = false;
        for (const auto& r : waterLamp.reactions) {
            if (r.lampBound && r.lampIndex == 1 && r.element == Element::Water) {
                waterOnB = true;
            }
        }
        run(waterOnB, "water field binds lamp and emits lampBound water request");
    }

    {
        FieldMagicSystem sys;
        sys.spawnField(Element::Wind, {0.0f, 0.0f, 0.0f});
        sys.mutableFields()[0].remaining = 3.0f;
        std::vector<FieldTickResult::Burst> bursts;
        const int first = sys.onBasicProjectileOverlap(Element::Fire, {0.5f, 0.0f, 1.0f}, 0.2f, bursts);
        const bool converted = first == 1 && sys.firenadoComboCount() == 1 &&
                               sys.fields().size() == 1 && sys.fields()[0].fusedFirenado &&
                               sys.fields()[0].baseElement == Element::Wind &&
                               sys.fields()[0].visualElement == Element::Fire &&
                               sys.fields()[0].remaining >= 7.0f && bursts.size() == 1 &&
                               !bursts[0].steam && std::abs(bursts[0].damage - 0.8f) < 1e-5f &&
                               !sys.hasWindFieldUnfused();
        run(converted, "fire projectile converts wind to firenado once with burst");

        const int second = sys.onBasicProjectileOverlap(Element::Fire, {0.5f, 0.0f, 1.0f}, 0.2f, bursts);
        run(second == 0 && sys.firenadoComboCount() == 1 && bursts.size() == 1,
            "fire projectile inside active firenado does not retrigger burst");

        FieldEnemyInfo light;
        light.index = 3;
        light.pos = {2.0f, 0.0f, 0.0f};
        light.shade = true;
        FieldEnemyInfo boss = light;
        boss.index = 4;
        boss.pos = {-2.0f, 0.0f, 0.0f};
        boss.boss = true;
        FieldTargetInfo box;
        box.id = "S1_crate";
        box.center = {0.0f, 1.0f, 1.0f};
        box.halfExtents = {0.5f, 0.5f, 0.5f};
        box.continuous = true;

        float totalDamage = 0.0f;
        bool pullOk = true;
        bool bossStill = true;
        bool reactionWind = true;
        for (int i = 0; i < 10; ++i) {
            const auto tr = sys.tick(0.1f, {box}, {light, boss}, noLosBlock);
            for (const auto& e : tr.enemyEffects) {
                totalDamage += e.damage;
                if (e.element != Element::Fire || !e.applyBurn) {
                    pullOk = false;
                }
                if (e.enemyIndex == light.index) {
                    const float mag = std::hypot(e.pushX, e.pushY);
                    if (mag <= 0.0f || mag > 2.0001f || e.pushX >= 0.0f) {
                        pullOk = false;
                    }
                } else if (e.enemyIndex == boss.index) {
                    if (e.pushX != 0.0f || e.pushY != 0.0f) {
                        bossStill = false;
                    }
                }
            }
            for (const auto& r : tr.reactions) {
                if (r.element != Element::Wind) {
                    reactionWind = false;
                }
            }
        }
        run(std::abs(totalDamage - 4.4f) < 1e-3f && pullOk && bossStill && reactionWind,
            "firenado uses 2.2dps pulls non-boss not boss and keeps wind mechanism element");

        FieldMagicSystem spawnFusion;
        spawnFusion.spawnField(Element::Wind, {0.0f, 0.0f, 0.0f});
        const int windId = spawnFusion.fields()[0].id;
        const int ret = spawnFusion.spawnField(Element::Fire, {2.5f, 0.0f, 0.0f});
        run(ret == windId && spawnFusion.fields().size() == 1 &&
                spawnFusion.fields()[0].fusedFirenado &&
                spawnFusion.fields()[0].baseElement == Element::Wind &&
                spawnFusion.firenadoComboCount() == 1,
            "spawnField Fire overlapping wind converts to firenado and consumes fire");
    }

    {
        FieldMagicSystem sys;
        sys.spawnField(Element::Water, {0.0f, 0.0f, 0.0f});
        std::vector<FieldTickResult::Burst> bursts;
        const std::size_t beforeClouds = sys.steamClouds().size();
        const int result = sys.onBasicProjectileOverlap(Element::Fire, {0.2f, 0.0f, 1.0f}, 0.2f, bursts);
        run(result == 2 && sys.fields().empty() && sys.steamClouds().size() == beforeClouds + 1 &&
                bursts.size() == 1 && bursts[0].steam &&
                std::abs(bursts[0].damage - 2.0f) < 1e-5f &&
                std::abs(bursts[0].radius - 4.0f) < 1e-5f && sys.steamComboCount() == 1,
            "fire projectile into water causes steam burst cloud and consumes water field");

        const glm::vec3 cloudBase = sys.steamClouds().front().center;
        const bool obscuredThrough = sys.sightObscuredBySteam(
            cloudBase + glm::vec3(-6.0f, 0.0f, 1.2f),
            cloudBase + glm::vec3(6.0f, 0.0f, 1.2f));
        const bool obscuredInside = sys.sightObscuredBySteam(
            cloudBase + glm::vec3(0.0f, 0.0f, 1.0f),
            cloudBase + glm::vec3(8.0f, 0.0f, 1.0f));
        const bool clearOutside = !sys.sightObscuredBySteam(
            cloudBase + glm::vec3(-8.0f, 6.0f, 1.0f),
            cloudBase + glm::vec3(8.0f, 6.0f, 1.0f));
        run(obscuredThrough && obscuredInside && clearOutside,
            "steam cloud cylinder obscures sight line through or inside cloud");

        for (int i = 0; i < 41; ++i) {
            sys.tick(0.1f, {}, {}, noLosBlock);
        }
        run(sys.steamClouds().empty() && !sys.sightObscuredBySteam(
                cloudBase + glm::vec3(-6.0f, 0.0f, 1.2f),
                cloudBase + glm::vec3(6.0f, 0.0f, 1.2f)),
            "steam cloud expires after 4.1s and stops obscuring sight");

        sys.spawnField(Element::Fire, {20.0f, 0.0f, 0.0f});
        const int reverse = sys.onBasicProjectileOverlap(
            Element::Water, {20.2f, 0.0f, 1.0f}, 0.2f, bursts);
        run(reverse == 2 && sys.fields().empty() && sys.steamComboCount() == 2 &&
                sys.steamClouds().size() == 1,
            "water projectile into fire also triggers steam");

        sys.clearAll();
        sys.spawnField(Element::Water, {0.0f, 0.0f, 0.0f});
        const int ret = sys.spawnField(Element::Fire, {2.0f, 0.0f, 0.0f});
        run(ret == 0 && sys.fields().empty() && sys.steamClouds().size() == 1 &&
                sys.steamComboCount() == 1,
            "spawnField Fire overlapping Water consumes both and creates one steam cloud");
    }

    {
        run(segmentIntersectsCylinder({0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, 5.0f},
                                      {0.0f, 0.0f, 0.0f}, 2.0f, 3.5f) &&
                !segmentIntersectsCylinder({5.0f, 0.0f, 1.0f}, {5.0f, 0.0f, 2.0f},
                                           {0.0f, 0.0f, 0.0f}, 2.0f, 3.5f) &&
                !segmentIntersectsCylinder({-4.0f, 0.0f, 5.0f}, {4.0f, 0.0f, 5.0f},
                                           {0.0f, 0.0f, 0.0f}, 2.0f, 3.5f),
            "segmentIntersectsCylinder analytic side cap and miss cases");
    }

    {
        const auto runScenario = [&]() {
            FieldMagicSystem sys;
            sys.spawnField(Element::Wind, {0.0f, 0.0f, 0.0f});
            sys.spawnField(Element::Water, {20.0f, 0.0f, 0.0f});
            std::vector<FieldTargetInfo> targets(1);
            targets[0].id = "wind_roots";
            targets[0].center = {1.0f, 0.0f, 1.0f};
            targets[0].halfExtents = {0.4f, 0.4f, 0.8f};
            targets[0].continuous = true;
            std::vector<FieldEnemyInfo> enemies(2);
            enemies[0].index = 10;
            enemies[0].pos = {1.5f, 0.0f, 0.0f};
            enemies[1].index = 11;
            enemies[1].pos = {-1.5f, 0.0f, 0.0f};
            enemies[1].boss = true;

            std::vector<FieldReactionRequest> reactions;
            std::vector<FieldEnemyEffect> effects;
            for (int i = 0; i < 40; ++i) {
                const auto tr = sys.tick(0.05f, targets, enemies, noLosBlock);
                reactions.insert(reactions.end(), tr.reactions.begin(), tr.reactions.end());
                effects.insert(effects.end(), tr.enemyEffects.begin(), tr.enemyEffects.end());
            }
            return std::make_pair(reactions, effects);
        };
        const auto a = runScenario();
        const auto b = runScenario();
        bool same = a.first.size() == b.first.size() && a.second.size() == b.second.size();
        for (std::size_t i = 0; same && i < a.first.size(); ++i) {
            same = a.first[i].targetId == b.first[i].targetId &&
                   a.first[i].element == b.first[i].element &&
                   a.first[i].targetIndex == b.first[i].targetIndex &&
                   a.first[i].dt == b.first[i].dt &&
                   a.first[i].lampIndex == b.first[i].lampIndex;
        }
        for (std::size_t i = 0; same && i < a.second.size(); ++i) {
            same = a.second[i].enemyIndex == b.second[i].enemyIndex &&
                   a.second[i].element == b.second[i].element &&
                   a.second[i].damage == b.second[i].damage &&
                   a.second[i].pushX == b.second[i].pushX &&
                   a.second[i].pushY == b.second[i].pushY;
        }
        run(same && !a.first.empty() && !a.second.empty(),
            "two independent instances produce deterministic reactions and enemy effects");
    }

    {
        FieldMagicSystem sys;
        sys.spawnField(Element::Wind, {0.0f, 0.0f, 0.0f});
        sys.spawnField(Element::Fire, {0.0f, 0.0f, 0.0f});
        sys.spawnField(Element::Water, {0.0f, 40.0f, 0.0f});
        const bool hasFirenado = sys.fields().size() == 2 && sys.fields()[0].fusedFirenado;
        sys.spawnField(Element::Fire, {40.0f, 0.0f, 0.0f});
        run(hasFirenado && sys.fields().size() == 2 &&
                sys.fields()[0].fusedFirenado && sys.fields()[1].baseElement == Element::Fire,
            "field cap prefers evicting oldest unfused field over older fused firenado");

        std::vector<FieldTargetInfo> targets(2);
        targets[0].id = "near_angle";
        targets[0].center = {0.0f, 12.0f, 1.0f};
        targets[1].id = "off_angle";
        targets[1].center = {0.25f, 6.0f, 1.0f};
        FieldDirectAimQuery aim;
        aim.rayOrigin = {0.0f, 0.0f, 1.0f};
        aim.rayDir = {0.0f, 1.0f, 0.0f};
        FieldTickResult result;
        const bool found = sys.applyDirectAimOnRelease(Element::Wind, aim, 12.0f, targets,
                                                       allLosClear, result);
        run(found && result.reactions.size() == 1 &&
                result.reactions[0].targetId == "near_angle",
            "direct aim chooses smallest ray angle within cone");
    }
}

} // namespace game
