#include "game/corrupt_fog.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

bool coneHitsSphere(const glm::vec3& origin, const glm::vec3& dir, float range,
                    const glm::vec3& center, float radius)
{
    const glm::vec3 seg = dir * std::max(0.0f, range);
    const glm::vec3 toC = center - origin;
    const float segLenSq = glm::dot(seg, seg);
    float t = segLenSq > 1.0e-6f ? glm::dot(toC, seg) / segLenSq : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const glm::vec3 closest = origin + seg * t;
    const glm::vec3 d = center - closest;
    // 雾体积不要求贴面中心对准，宽松到半径范围即可吹动。
    return glm::dot(d, d) <= (radius + 0.5f) * (radius + 0.5f);
}

} // namespace

void CorruptFogSystem::clear()
{
    zones_.clear();
}

void CorruptFogSystem::addZone(const CorruptFogZone& zone)
{
    zones_.push_back(zone);
}

void CorruptFogSystem::setDispelledInstant(const std::string& id)
{
    for (CorruptFogZone& z : zones_) {
        if (z.id != id) continue;
        z.dispelled = true;
        z.exposure = z.dispelSeconds;
        z.fadeRemaining = 0.0f;
    }
}

bool CorruptFogSystem::isDispelled(const std::string& id) const
{
    for (const CorruptFogZone& z : zones_) {
        if (z.id == id) return z.dispelled;
    }
    return false;
}

std::vector<std::string> CorruptFogSystem::dispelledIds() const
{
    std::vector<std::string> out;
    for (const CorruptFogZone& z : zones_) {
        if (z.dispelled) out.push_back(z.id);
    }
    return out;
}

CorruptFogEvents CorruptFogSystem::tick(float dt, bool windActive, const glm::vec3& windOrigin,
                                       const glm::vec3& windDir, float windRange, bool chargedWind,
                                       int activeSceneGroup)
{
    CorruptFogEvents ev;
    if (!(dt > 0.0f)) return ev;
    const glm::vec3 dLen = glm::length(windDir) > 1.0e-5f ? glm::normalize(windDir)
                                                          : glm::vec3(0.0f, 1.0f, 0.0f);
    for (CorruptFogZone& z : zones_) {
        if (z.dispelled) {
            if (z.fadeRemaining > 0.0f) z.fadeRemaining = std::max(0.0f, z.fadeRemaining - dt);
            continue;
        }
        if (z.sceneGroup != activeSceneGroup) continue;
        if (!windActive || !coneHitsSphere(windOrigin, dLen, windRange, z.center, z.radius)) continue;
        if (!chargedWind) {
            ev.basicWindTriedIds.push_back(z.id);
            continue;
        }
        z.exposure += dt;
        if (z.exposure + 1.0e-4f >= z.dispelSeconds) {
            z.dispelled = true;
            z.fadeRemaining = std::max(0.0f, z.fadeSeconds);
            ev.dispelledIds.push_back(z.id);
        }
    }
    return ev;
}

float CorruptFogSystem::visibility(const CorruptFogZone& zone) const
{
    if (!zone.dispelled) return 1.0f;
    if (zone.fadeSeconds <= 1.0e-4f) return 0.0f;
    return std::clamp(zone.fadeRemaining / zone.fadeSeconds, 0.0f, 1.0f);
}

} // namespace game
