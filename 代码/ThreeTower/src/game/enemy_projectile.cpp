#include "game/enemy_projectile.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace game {

namespace {

constexpr float kEps = 1.0e-8f;

// 计算两线段最近点：s 在 [a0,a1]、t 在 [b0,b1] 的参数，返回距离平方。
float closestSegments(const glm::vec3& a0, const glm::vec3& a1,
                      const glm::vec3& b0, const glm::vec3& b1,
                      float& outS, float& outT, glm::vec3& pa, glm::vec3& pb)
{
    const glm::vec3 u = a1 - a0;
    const glm::vec3 v = b1 - b0;
    const glm::vec3 w = a0 - b0;
    const float a = glm::dot(u, u);
    const float b = glm::dot(u, v);
    const float c = glm::dot(v, v);
    const float d = glm::dot(u, w);
    const float e = glm::dot(v, w);

    float s = 0.0f;
    float t = 0.0f;
    if (a < kEps && c < kEps) {
        s = 0.0f;
        t = 0.0f;
    } else if (a < kEps) {
        s = 0.0f;
        t = std::clamp(e / c, 0.0f, 1.0f);
    } else if (c < kEps) {
        t = 0.0f;
        s = std::clamp(-d / a, 0.0f, 1.0f);
    } else {
        const float D = a * c - b * b;
        float sN = 0.0f, sD = D;
        float tN = 0.0f, tD = D;
        if (D < kEps) {
            sN = 0.0f;
            sD = 1.0f;
            tN = e;
            tD = c;
        } else {
            sN = b * e - c * d;
            tN = a * e - b * d;
            if (sN < 0.0f) {
                sN = 0.0f;
                tN = e;
                tD = c;
            } else if (sN > sD) {
                sN = sD;
                tN = e + b;
                tD = c;
            }
        }
        if (tN < 0.0f) {
            tN = 0.0f;
            if (-d < 0.0f) sN = 0.0f;
            else if (-d > a) sN = sD;
            else { sN = -d; sD = a; }
        } else if (tN > tD) {
            tN = tD;
            if ((-d + b) < 0.0f) sN = 0.0f;
            else if ((-d + b) > a) sN = sD;
            else { sN = -d + b; sD = a; }
        }
        s = sD > kEps ? std::clamp(sN / sD, 0.0f, 1.0f) : 0.0f;
        t = tD > kEps ? std::clamp(tN / tD, 0.0f, 1.0f) : 0.0f;
    }

    outS = s;
    outT = t;
    pa = a0 + u * s;
    pb = b0 + v * t;
    const glm::vec3 diff = pa - pb;
    return glm::dot(diff, diff);
}

glm::vec3 horizontalDir(const glm::vec3& vel, const glm::vec3& fallback = glm::vec3(0.0f, -1.0f, 0.0f))
{
    const glm::vec2 h(vel.x, vel.y);
    const float len = glm::length(h);
    if (len < 1.0e-5f) return fallback;
    return glm::vec3(h.x / len, h.y / len, 0.0f);
}

} // namespace

float segmentSegmentDistSq(const glm::vec3& a0, const glm::vec3& a1,
                           const glm::vec3& b0, const glm::vec3& b1)
{
    float s = 0.0f, t = 0.0f;
    glm::vec3 pa, pb;
    return closestSegments(a0, a1, b0, b1, s, t, pa, pb);
}

int EnemyProjectileSystem::spawn(const glm::vec3& pos, const glm::vec3& vel, Element element,
                                 float radius, float life, int damageHalf, int ownerActorIndex,
                                 float wetSlowDuration, float wetSlowMul)
{
    // items_ 保持生成先后顺序（erase 不移序，front 即最老弹体）。
    // 头文件没有 Boss 标记字段，满 32 时按任务约定回收最先生成的 items_.front()。
    while (static_cast<int>(items_.size()) >= kMaxProjectiles) {
        items_.erase(items_.begin());
    }
    EnemyProjectile p;
    p.id = nextId_++;
    p.element = element;
    p.pos = pos;
    p.vel = vel;
    p.radius = std::max(0.001f, radius);
    p.lifeRemaining = std::max(0.001f, life);
    p.damageHalf = damageHalf;
    p.wetSlowDuration = wetSlowDuration;
    p.wetSlowMul = wetSlowMul;
    p.ownerActorIndex = ownerActorIndex;
    items_.push_back(p);
    return p.id;
}

EnemyProjTickOut EnemyProjectileSystem::tick(float dt, const glm::vec3& playerPos, float playerRadius,
                                             float playerHeight, bool playerInvulnerable,
                                             const EnemyProjWorldQuery& world,
                                             const std::vector<EnemyProjPlayerShotView>& playerShots)
{
    EnemyProjTickOut out;
    std::unordered_set<int> cancelledShotIndices;
    std::vector<EnemyProjectile> survivors;
    survivors.reserve(items_.size());

    const float safePlayerH = std::max(0.05f, playerHeight);
    const float safePlayerR = std::max(0.0f, playerRadius);
    // 竖直胶囊轴线端点（球形端心），与玩家脚底 playerPos.z 到 playerPos.z + playerHeight 对应。
    const float axisHalf = std::max(0.0f, (safePlayerH - 2.0f * safePlayerR) * 0.5f);
    const glm::vec3 axisA(playerPos.x, playerPos.y, playerPos.z + safePlayerH * 0.5f - axisHalf);
    const glm::vec3 axisB(playerPos.x, playerPos.y, playerPos.z + safePlayerH * 0.5f + axisHalf);

    for (EnemyProjectile p : items_) {
        const glm::vec3 prev = p.pos;
        const glm::vec3 next = prev + p.vel * dt;
        p.pos = next;
        p.lifeRemaining -= dt;

        // 寿命耗尽直接移除，不爆伤害也不产生水花。
        if (p.lifeRemaining <= 0.0f) continue;

        // ① 世界碰撞（优先于对消与玩家命中）。
        glm::vec3 hitPos(0.0f);
        if (world.hitWorld && world.hitWorld(prev, next, hitPos)) {
            out.impactPoints.push_back(hitPos);
            continue;
        }

        // ② 与我方弹体扫掠对消（不受玩家无敌影响，双方销毁）。
        bool cancelled = false;
        for (const EnemyProjPlayerShotView& shot : playerShots) {
            if (!shot.active) continue;
            if (cancelledShotIndices.find(shot.index) != cancelledShotIndices.end()) continue;
            const float maxDist = p.radius + std::max(0.0f, shot.radius) + 0.15f;
            if (segmentSegmentDistSq(prev, next, shot.prevPos, shot.pos) <= maxDist * maxDist) {
                cancelled = true;
                cancelledShotIndices.insert(shot.index);
                out.cancelledPlayerShots.push_back(shot.index);
                const glm::vec3 enemyMid = (prev + next) * 0.5f;
                const glm::vec3 shotMid = (shot.prevPos + shot.pos) * 0.5f;
                out.cancelPoints.push_back((enemyMid + shotMid) * 0.5f);
                break;  // 本颗敌方弹已销毁，不再对消第二颗我方弹
            }
        }
        if (cancelled) continue;

        // ③ 玩家竖直胶囊命中：运动球（p 线段扫掠）与静止竖直胶囊距离 <= 半径和。
        const float hitRadius = p.radius + safePlayerR;
        float s = 0.0f, t = 0.0f;
        glm::vec3 onPath, onAxis;
        const float distSq = closestSegments(prev, next, axisA, axisB, s, t, onPath, onAxis);
        if (distSq <= hitRadius * hitRadius) {
            if (!playerInvulnerable) {
                EnemyProjPlayerHit hit;
                hit.pos = (onPath + onAxis) * 0.5f;
                hit.damageHalf = p.damageHalf;
                hit.element = p.element;
                hit.ownerActorIndex = p.ownerActorIndex;
                hit.wetSlowDuration = p.wetSlowDuration;
                hit.wetSlowMul = p.wetSlowMul;
                hit.dir = horizontalDir(p.vel);
                out.playerHits.push_back(hit);
            }
            continue;
        }

        survivors.push_back(std::move(p));
    }

    items_.swap(survivors);
    return out;
}

void EnemyProjectileSystem::deflectByWindField(const glm::vec3& center, float radius,
                                               float maxTurnRadPerSec, float dt)
{
    if (!(radius > 0.0f) || !(maxTurnRadPerSec > 0.0f) || !(dt > 0.0f)) return;
    const float maxStep = maxTurnRadPerSec * dt;
    constexpr float kPi = 3.14159265358979323846f;

    for (EnemyProjectile& p : items_) {
        const float dx = p.pos.x - center.x;
        const float dy = p.pos.y - center.y;
        const float distSq = dx * dx + dy * dy;
        if (distSq > radius * radius) continue;

        const float horizSpeed = std::sqrt(p.vel.x * p.vel.x + p.vel.y * p.vel.y);
        if (horizSpeed < 1.0e-5f) continue;   // 纯竖直速度无法按水平方向偏转

        const float curAng = std::atan2(p.vel.y, p.vel.x);
        float targetAng = 0.0f;
        if (distSq > 1.0e-6f) {
            targetAng = std::atan2(dy, dx);   // 从场心水平向外
        } else {
            targetAng = curAng + 0.5f;       // 恰在场心时给一个确定侧向
        }
        float diff = targetAng - curAng;
        while (diff > kPi) diff -= 2.0f * kPi;
        while (diff < -kPi) diff += 2.0f * kPi;
        const float step = std::clamp(diff, -maxStep, maxStep);
        const float newAng = curAng + step;
        p.vel.x = std::cos(newAng) * horizSpeed;
        p.vel.y = std::sin(newAng) * horizSpeed;
    }
}

void EnemyProjectileSystem::removeById(int id)
{
    items_.erase(std::remove_if(items_.begin(), items_.end(),
                                [id](const EnemyProjectile& p) { return p.id == id; }),
                 items_.end());
}

} // namespace game
