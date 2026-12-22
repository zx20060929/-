#include "game/ai.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kArriveRadius = 0.35f;   // 巡逻点到达判定（水平距离）

glm::vec2 horizontal(const glm::vec3& a, const glm::vec3& b)
{
    return glm::vec2(a.x - b.x, a.y - b.y);
}

float horizontalDist(const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec2 d = horizontal(a, b);
    return std::sqrt(d.x * d.x + d.y * d.y);
}

// yaw 约定：0 = 面向 -Y；朝向向量 (sin(yaw), -cos(yaw), 0)。
float yawToward(const glm::vec3& from, const glm::vec3& to, float fallback)
{
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    if (dx * dx + dy * dy < 1.0e-8f) return fallback;
    return std::atan2(dx, -dy);
}

// 水平朝目标移动（B2：委托 slideMoveToward 做滑动 / 绕行 / 无地面拒绝）；返回是否实际移动。
bool moveToward(AiRuntime::Entry& e, ActorRuntime& actors, const glm::vec3& target, float speed,
                float stopDist, const AiQuery& query, float dt)
{
    const int i = e.actorIndex;
    const ActorSpawn& sp = actors.spawn(i);
    const glm::vec3 pos = sp.pos;
    const float dx = target.x - pos.x;
    const float dy = target.y - pos.y;
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (dist <= stopDist + 1.0e-4f) return false;
    const float step = std::min(speed * dt, dist - stopDist);
    if (!(step > 1.0e-5f)) return false;
    const bool flying = e.def && e.def->ai.flying;
    glm::vec3 next;
    if (!slideMoveToward(pos, target, step, flying, query, i, dt, e.blockedTime, e.detourSide,
                         e.detourTime, next)) {
        return false;
    }
    actors.setPose(i, next, yawToward(pos, target, sp.yaw));
    return true;
}

} // namespace

bool meleeHitTest(const glm::vec3& attackerPos, const glm::vec3& facing, const glm::vec3& targetPos,
                  float range, float arcDeg, float extraRange, float maxHeightDiff)
{
    const float dx = targetPos.x - attackerPos.x;
    const float dy = targetPos.y - attackerPos.y;
    if (std::fabs(targetPos.z - attackerPos.z) >= maxHeightDiff) return false;
    const float hd = std::sqrt(dx * dx + dy * dy);
    if (hd > range + extraRange) return false;
    if (hd < 1.0e-4f) return true;
    glm::vec3 f(facing.x, facing.y, 0.0f);
    const float fl = glm::length(f);
    if (fl < 1.0e-5f) f = glm::vec3(0.0f, -1.0f, 0.0f);
    else f /= fl;
    const float halfDeg = std::clamp(arcDeg, 0.0f, 360.0f) * 0.5f;
    const float cosHalf = std::cos(halfDeg * 3.14159265358979323846f / 180.0f);
    return ((dx * f.x + dy * f.y) / hd) >= cosHalf;
}

bool slideMoveToward(const glm::vec3& pos, const glm::vec3& target, float step, bool flying,
                     const AiQuery& query, int seed, float dt, float& blockedTime, int& detourSide,
                     float& detourTime, glm::vec3& outPos)
{
    if (!(step > 1.0e-5f)) return false;
    const float dx = target.x - pos.x;
    const float dy = target.y - pos.y;
    const float dist = std::sqrt(dx * dx + dy * dy);
    if (dist < 1.0e-4f) return false;
    const glm::vec2 dir(dx / dist, dy / dist);

    auto tryStep = [&](const glm::vec2& d, float len, glm::vec3& out) -> bool {
        glm::vec3 next(pos.x + d.x * len, pos.y + d.y * len, pos.z);
        if (query.blocked && query.blocked(pos, next)) return false;
        if (query.ground) {
            float gz = next.z;
            if (query.ground(next.x, next.y, gz)) {
                next.z = gz;
            } else if (!flying) {
                return false;   // B4：非飞行单位不走进无地面区域（水池 / 深沟上空）
            }
        }
        out = next;
        return true;
    };

    // 1) 直接朝目标走
    glm::vec3 next;
    const float directLen = std::min(step, dist);
    if (tryStep(dir, directLen, next)) {
        outPos = next;
        blockedTime = 0.0f;
        detourTime = 0.0f;
        return true;
    }
    blockedTime += dt;
    // 2) 持续被挡 > 0.3s：进入 1.2s 绕行，按 seed 稳定选边（同一 actor 始终同侧，避免来回抖动）。
    if (blockedTime > 0.3f && detourTime <= 0.0f) {
        detourSide = ((std::abs(seed) % 2) == 0) ? 1 : -1;
        detourTime = 1.2f;
    }
    if (detourTime > 0.0f) detourTime = std::max(0.0f, detourTime - dt);
    const int firstSide = (detourTime > 0.0f && detourSide != 0) ? detourSide : (((std::abs(seed) % 2) == 0) ? 1 : -1);
    // 3) 扇形滑动：绕期望方向 ±30°..±150° 依次试探（先绕行侧、再反侧），取第一个可走方向。
    //    比固定 ±90° 切向更稳：任意墙角的朝向都能找到沿墙滑动的分量，且不会在墙角来回抖动。
    constexpr float kFanStep = 0.52359878f;   // 30°
    // 先完整试探绕行侧（±30°..±150°），都不可走再试探反侧；避免 +90° 受阻时过早反向抖动。
    for (int s = 0; s < 2; ++s) {
        const int sign = (s == 0) ? firstSide : -firstSide;
        for (int k = 1; k <= 5; ++k) {
            const float ang = static_cast<float>(sign) * static_cast<float>(k) * kFanStep;
            const float cs = std::cos(ang);
            const float sn = std::sin(ang);
            const glm::vec2 d(dir.x * cs - dir.y * sn, dir.x * sn + dir.y * cs);
            if (tryStep(d, directLen, next)) {
                outPos = next;
                return true;
            }
        }
    }
    return false;
}

void AiRuntime::loadScene(const std::vector<AiActorInit>& init, const CombatData& data)
{
    entries_.clear();
    entries_.reserve(init.size());
    attackEvents_.clear();
    for (const AiActorInit& in : init) {
        Entry e;
        e.actorIndex = in.actorIndex;
        e.def = data.findEnemy(in.kind);
        e.home = in.home;
        e.patrol = in.patrol;
        e.patrolIndex = 0;
        e.state = AiState::Idle;
        e.stateTime = 0.0f;
        e.attackCooldown = 0.0f;
        e.attackHitDone = false;
        e.moving = false;
        e.blockedTime = 0.0f;
        e.detourSide = 0;
        e.detourTime = 0.0f;
        entries_.push_back(std::move(e));
    }
}

void AiRuntime::resetAfterRespawn()
{
    attackEvents_.clear();
    for (Entry& e : entries_) {
        e.patrolIndex = 0;
        e.state = AiState::Idle;
        e.stateTime = 0.0f;
        e.attackCooldown = 0.0f;
        e.attackHitDone = false;
        e.moving = false;
        e.blockedTime = 0.0f;
        e.detourSide = 0;
        e.detourTime = 0.0f;
    }
}

void AiRuntime::tick(float dt, ActorRuntime& actors, const glm::vec3& playerPos, bool playerAlive,
                     const AiQuery& query)
{
    if (!(dt > 0.0f)) return;

    for (Entry& e : entries_) {
        const int i = e.actorIndex;
        e.moving = false;
        if (i < 0 || i >= actors.count()) {
            e.state = AiState::Dead;
            continue;
        }
        // 休眠（召唤预备）：不行动；保留最高优先级。
        if (actors.dormant(i)) {
            e.state = AiState::Idle;
            e.stateTime = 0.0f;
            e.attackHitDone = false;
            continue;
        }
        if (!actors.alive(i)) {
            e.state = AiState::Dead;
            continue;
        }
        if (const EnemyDef* d = e.def) {
            if (d->ai.attackCooldown > 0.0f) {
                e.attackCooldown = std::max(0.0f, e.attackCooldown - dt);
            }
            // 硬直（风破盾）：打断攻击前摇，站桩直到硬直结束。
            // B3：若处于受击警觉期，状态直接记为 Chase（仍不移动），硬直结束立即追击。
            if (actors.staggered(i)) {
                e.state = actors.hitAlerted(i) ? AiState::Chase : AiState::Hurt;
                e.stateTime = 0.0f;
                e.attackHitDone = false;
                continue;
            }
            if (e.state == AiState::Hurt) {
                e.state = AiState::Idle;
                e.stateTime = 0.0f;
            }
            e.stateTime += dt;

            const ActorSpawn& sp = actors.spawn(i);
            const glm::vec3 pos = sp.pos;
            const float dist = horizontalDist(pos, playerPos);
            const float homeDist = horizontalDist(pos, e.home);
            const float speedMul = std::max(0.0f, actors.speedMultiplier(i));
            const float moveSpeed = d->ai.moveSpeed * speedMul;
            const float patrolSpeed = d->ai.patrolSpeed * speedMul;
            // B3：受击警觉（2s 内）强制进入追击，并把 leash 放宽到 1.5×。
            const bool alerted = actors.hitAlerted(i);
            const bool canDetect = playerAlive && (dist <= d->ai.detectRadius || alerted);
            const float leash = alerted ? d->ai.leashRadius * 1.5f : d->ai.leashRadius;

            // 脱战（离出生点超 leash）：放弃追击回巡逻（先回出生点方向）。
            if (e.state != AiState::Patrol && e.state != AiState::Attack &&
                homeDist > leash) {
                e.state = AiState::Patrol;
                e.stateTime = 0.0f;
                e.patrolIndex = 0;
            }

            switch (e.state) {
                case AiState::Idle: {
                    if (canDetect) {
                        e.state = AiState::Chase;
                        e.stateTime = 0.0f;
                    } else if (!e.patrol.empty()) {
                        e.state = AiState::Patrol;
                        e.stateTime = 0.0f;
                        e.patrolIndex = 0;
                    }
                    break;
                }
                case AiState::Patrol: {
                    if (canDetect && homeDist <= leash) {
                        e.state = AiState::Chase;
                        e.stateTime = 0.0f;
                        break;
                    }
                    //  leash 外：先向 home 走；回到 leash 内再沿巡逻点循环。
                    if (homeDist > leash * 0.9f) {
                        e.moving = moveToward(e, actors, e.home, patrolSpeed, 0.5f, query, dt);
                        break;
                    }
                    if (e.patrol.empty()) {
                        e.moving = moveToward(e, actors, e.home, patrolSpeed, 0.5f, query, dt);
                        break;
                    }
                    const glm::vec3& target = e.patrol[static_cast<size_t>(e.patrolIndex) % e.patrol.size()];
                    if (horizontalDist(pos, target) <= kArriveRadius) {
                        e.patrolIndex = (e.patrolIndex + 1) % static_cast<int>(e.patrol.size());
                    } else {
                        e.moving = moveToward(e, actors, target, patrolSpeed, kArriveRadius, query, dt);
                    }
                    break;
                }
                case AiState::Chase: {
                    if (!playerAlive) {
                        e.state = AiState::Patrol;
                        e.stateTime = 0.0f;
                        break;
                    }
                    const bool hasMelee = d->ai.attackDamageHalf > 0.0f;
                    if (hasMelee && dist <= d->ai.attackRange && e.attackCooldown <= 0.0f) {
                        e.state = AiState::Attack;
                        e.stateTime = 0.0f;
                        e.attackHitDone = false;
                        // 起手面向玩家
                        actors.setPose(i, pos, yawToward(pos, playerPos, sp.yaw));
                        break;
                    }
                    if (!hasMelee && dist <= d->ai.attackRange) {
                        // 无主动近战（Shade）：继续贴近到接触距离内，靠接触伤害结算。
                    }
                    // 有近战：停在攻击距离内；无近战：贴到接触距离。
                    const float stopDist = hasMelee ? d->ai.attackRange * 0.8f : 0.35f;
                    e.moving = moveToward(e, actors, playerPos, moveSpeed, stopDist, query, dt);
                    if (!e.moving) {
                        const ActorSpawn& cur = actors.spawn(i);
                        actors.setPose(i, cur.pos, yawToward(cur.pos, playerPos, cur.yaw));
                    }
                    break;
                }
                case AiState::Attack: {
                    const ActorSpawn& cur = actors.spawn(i);
                    // 前摇期间锁定朝向，命中帧发出一次攻击事件。
                    if (!e.attackHitDone) {
                        actors.setPose(i, cur.pos, yawToward(cur.pos, playerPos, cur.yaw));
                    }
                    if (!e.attackHitDone && e.stateTime >= d->ai.attackWindup) {
                        AiAttackEvent ev;
                        ev.actorIndex = i;
                        ev.damageHalf = d->ai.attackDamageHalf;
                        ev.range = d->ai.attackRange;
                        ev.arcDeg = d->ai.attackArcDeg;
                        ev.facing = glm::vec3(std::sin(cur.yaw), -std::cos(cur.yaw), 0.0f);
                        const glm::vec2 d2 = horizontal(playerPos, cur.pos);
                        const float len = std::sqrt(d2.x * d2.x + d2.y * d2.y);
                        if (len > 1.0e-4f) ev.dir = glm::vec3(d2.x / len, d2.y / len, 0.0f);
                        ev.pos = cur.pos;
                        attackEvents_.push_back(ev);
                        e.attackHitDone = true;
                    }
                    if (e.stateTime >= d->ai.attackWindup + d->ai.attackRecover) {
                        e.state = AiState::Chase;
                        e.stateTime = 0.0f;
                        e.attackCooldown = d->ai.attackCooldown;
                        e.attackHitDone = false;
                    }
                    break;
                }
                case AiState::Hurt:
                    break;
                case AiState::Dead:
                    break;
            }
            continue;
        }
        // 没有定义（def=nullptr）的 actor：保持原地。
    }
}

AiRuntime::Entry* AiRuntime::find(int actorIndex)
{
    for (Entry& e : entries_)
        if (e.actorIndex == actorIndex) return &e;
    return nullptr;
}

const AiRuntime::Entry* AiRuntime::find(int actorIndex) const
{
    for (const Entry& e : entries_)
        if (e.actorIndex == actorIndex) return &e;
    return nullptr;
}

std::vector<AiAttackEvent> AiRuntime::drainAttackEvents()
{
    std::vector<AiAttackEvent> out;
    out.swap(attackEvents_);
    return out;
}

bool AiRuntime::managed(int actorIndex) const
{
    return find(actorIndex) != nullptr;
}

AiState AiRuntime::state(int actorIndex) const
{
    const Entry* e = find(actorIndex);
    return e ? e->state : AiState::Dead;
}

bool AiRuntime::moving(int actorIndex) const
{
    const Entry* e = find(actorIndex);
    return e ? e->moving : false;
}

} // namespace game
