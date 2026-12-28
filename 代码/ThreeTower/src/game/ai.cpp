// 普通怪四原型 FSM（§7）：骑士重劈/盾冲、风蚀影扑袭、水蚀影水泡、火蚀影自爆、进攻令牌与蒸汽致盲。
// 纯逻辑，只写 ActorRuntime pos/yaw 与状态接口，不依赖 GL/GLFW/ImGui。
#include "game/ai.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kArriveRadius = 0.35f;
constexpr float kPi = 3.14159265358979323846f;

glm::vec2 horizontal(const glm::vec3& a, const glm::vec3& b)
{
    return glm::vec2(a.x - b.x, a.y - b.y);
}

float horizontalDist(const glm::vec3& a, const glm::vec3& b)
{
    const glm::vec2 d = horizontal(a, b);
    return std::sqrt(d.x * d.x + d.y * d.y);
}

float yawToward(const glm::vec3& from, const glm::vec3& to, float fallback)
{
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    if (dx * dx + dy * dy < 1.0e-8f) return fallback;
    return std::atan2(dx, -dy);
}

glm::vec3 facingVec(float yaw)
{
    return glm::vec3(std::sin(yaw), -std::cos(yaw), 0.0f);
}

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

bool circleStrafe(AiRuntime::Entry& e, ActorRuntime& actors, const glm::vec3& playerPos,
                  float idealDist, float speed, const AiQuery& query, float dt)
{
    const int i = e.actorIndex;
    const glm::vec3 pos = actors.spawn(i).pos;
    const glm::vec2 away = horizontal(pos, playerPos);
    const float len = glm::length(away);
    glm::vec2 radial = len > 1.0e-4f ? away / len : glm::vec2(1.0f, 0.0f);
    const float side = ((std::abs(i) % 2) == 0) ? 1.0f : -1.0f;
    const glm::vec2 tangent(-radial.y * side, radial.x * side);
    float radialCorr = 0.0f;
    if (len > idealDist + 0.8f) radialCorr = -1.0f;
    else if (len < idealDist - 0.8f) radialCorr = 1.0f;
    glm::vec2 moveDir = tangent * 0.8f + radial * radialCorr;
    const float ml = glm::length(moveDir);
    if (ml < 1.0e-4f) return false;
    moveDir /= ml;
    const glm::vec3 target(pos.x + moveDir.x * 3.0f, pos.y + moveDir.y * 3.0f, pos.z);
    glm::vec3 next;
    if (!slideMoveToward(pos, target, speed * dt, e.def && e.def->ai.flying, query, i, dt, e.blockedTime,
                         e.detourSide, e.detourTime, next))
        return false;
    actors.setPose(i, next, yawToward(pos, playerPos, actors.spawn(i).yaw));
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
    return ((dx * f.x + dy * f.y) / hd) >= cosHalf - 1.0e-5f;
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
            if (query.ground(next.x, next.y, gz)) next.z = gz;
            else if (!flying) return false;
        }
        out = next;
        return true;
    };

    glm::vec3 next;
    const float directLen = std::min(step, dist);
    if (tryStep(dir, directLen, next)) {
        outPos = next;
        blockedTime = 0.0f;
        detourTime = 0.0f;
        return true;
    }
    blockedTime += dt;
    if (blockedTime > 0.3f && detourTime <= 0.0f) {
        detourSide = ((std::abs(seed) % 2) == 0) ? 1 : -1;
        detourTime = 1.2f;
    }
    if (detourTime > 0.0f) detourTime = std::max(0.0f, detourTime - dt);
    const int firstSide = (detourTime > 0.0f && detourSide != 0) ? detourSide
                        : (((std::abs(seed) % 2) == 0) ? 1 : -1);
    constexpr float kFanStep = 0.52359878f;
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
    projSys_.clear();
    actors_ = nullptr;
    for (const AiActorInit& in : init) {
        Entry e;
        e.actorIndex = in.actorIndex;
        e.def = data.findEnemy(in.kind);
        e.home = in.home;
        e.patrol = in.patrol;
        e.patrolIndex = 0;
        e.state = AiState::Idle;
        e.lastPos = in.home;
        if (in.kind == "Knight") e.archetype = "knight";
        else if (in.element == "water") e.archetype = "spitter";
        else if (in.element == "fire") e.archetype = "bomber";
        else e.archetype = "pounce";
        if (e.def && e.def->ai.bomberFuse > 0.1f) e.bomberFuseDuration = e.def->ai.bomberFuse;
        entries_.push_back(std::move(e));
    }
}

void AiRuntime::resetAfterRespawn()
{
    attackEvents_.clear();
    projSys_.clear();
    for (Entry& e : entries_) {
        e.patrolIndex = 0;
        e.state = AiState::Idle;
        e.stateTime = 0.0f;
        e.attackCooldown = 0.0f;
        e.attackYaw = 0.0f;
        e.attackHitDone = false;
        e.moving = false;
        e.blockedTime = 0.0f;
        e.detourSide = 0;
        e.detourTime = 0.0f;
        e.sub = Entry::SubMode::None;
        e.bashCooldownTimer = 0.0f;
        e.bashSlowTimer = 0.0f;
        e.pounceCooldownTimer = 0.0f;
        e.spitCooldownTimer = 0.0f;
        e.bomberDouseCd = 0.0f;
        e.bomberFuse = 0.0f;
        e.recoverTimer = 0.0f;
        e.recoverDuration = 0.0f;
        e.spitShotsFired = 0;
        e.subHitDone = false;
        e.hasAttackToken = false;
        e.tokenHeldTime = 0.0f;
        e.tokenBudget = 0.0f;
        e.hasLastSeen = false;
        e.wallStunState = false;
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

void AiRuntime::setMaxAttackTokens(int n)
{
    maxAttackTokens_ = std::clamp(n, 1, 4);
}

int AiRuntime::maxAttackTokens() const { return maxAttackTokens_; }

int AiRuntime::activeAttackTokens() const
{
    int n = 0;
    for (const Entry& e : entries_) if (e.hasAttackToken) ++n;
    return n;
}

bool AiRuntime::tryAcquireToken(Entry& e, float expectedDuration)
{
    if (e.hasAttackToken) return true;
    if (activeAttackTokens() >= maxAttackTokens_) return false;
    e.hasAttackToken = true;
    e.tokenHeldTime = 0.0f;
    e.tokenBudget = std::max(0.5f, expectedDuration);
    return true;
}

void AiRuntime::releaseToken(Entry& e)
{
    e.hasAttackToken = false;
    e.tokenHeldTime = 0.0f;
}

bool AiRuntime::onWindProjectileHit(int actorIndex)
{
    Entry* e = find(actorIndex);
    if (!e || e->sub == Entry::SubMode::BomberPrimed) return false;
    const EnemyDef* d = e->def;
    if (e->sub == Entry::SubMode::BashWindup) {
        releaseToken(*e);
        e->sub = Entry::SubMode::RecoverStun;
        e->recoverDuration = d ? d->ai.bashInterruptStun : 1.0f;
        e->recoverTimer = e->recoverDuration;
        e->bashCooldownTimer = d ? d->ai.bashCooldown : 6.5f;
        e->state = AiState::Hurt;
        e->stateTime = 0.0f;
        e->wallStunState = false;
        if (actors_) actors_->applyStunSeconds(actorIndex, e->recoverDuration);
        return true;
    }
    if (e->sub == Entry::SubMode::BashDash) {
        e->bashSlowTimer = 0.6f;
        return false;
    }
    return false;
}

bool AiRuntime::onWaterProjectileHit(int actorIndex)
{
    Entry* e = find(actorIndex);
    if (!e || e->archetype != "bomber") return false;
    if (e->sub != Entry::SubMode::BomberPrimed) return false;
    const EnemyDef* d = e->def;
    releaseToken(*e);
    e->sub = Entry::SubMode::RecoverStun;
    e->recoverDuration = d ? d->ai.bomberDouseStun : 1.5f;
    e->recoverTimer = e->recoverDuration;
    e->bomberDouseCd = d ? d->ai.bomberRetryCooldown : 4.0f;
    e->bomberFuse = 0.0f;
    e->wallStunState = false;
    e->state = AiState::Hurt;
    e->stateTime = 0.0f;
    if (actors_) {
        actors_->applyWetCustom(actorIndex, e->recoverDuration, d ? d->ai.spitSlowMul : 0.8f);
        actors_->applyStunSeconds(actorIndex, e->recoverDuration);
        actors_->setContactDamageDisabled(actorIndex, false);
    }
    return true;
}

bool AiRuntime::isPrimedBomber(int actorIndex) const
{
    const Entry* e = find(actorIndex);
    return e && e->sub == Entry::SubMode::BomberPrimed;
}

std::string AiRuntime::behaviorArchetype(int actorIndex) const
{
    const Entry* e = find(actorIndex);
    return e ? e->archetype : std::string();
}

EnemyProjectileSystem& AiRuntime::enemyProjectiles() { return projSys_; }
const EnemyProjectileSystem& AiRuntime::enemyProjectiles() const { return projSys_; }

AiTelegraph AiRuntime::telegraph(int actorIndex) const
{
    AiTelegraph t;
    const Entry* e = find(actorIndex);
    if (!e || !e->def) return t;
    const EnemyAiDef& ai = e->def->ai;
    const glm::vec3 pos = actors_ ? actors_->spawn(actorIndex).pos : e->lastPos;
    auto ratio = [](float elapsed, float total) {
        return total > 1.0e-4f ? std::clamp(1.0f - elapsed / total, 0.0f, 1.0f) : 0.0f;
    };
    if (e->sub == Entry::SubMode::BomberPrimed) {
        t.active = true; t.kind = "primed_circle"; t.center = pos;
        t.radius = ai.bomberRadius; t.remaining01 = ratio(ai.bomberFuse - e->bomberFuse, ai.bomberFuse);
        if (e->bomberFuseDuration > 0.1f) t.remaining01 = std::clamp(e->bomberFuse / e->bomberFuseDuration, 0.0f, 1.0f);
        return t;
    }
    if (e->sub == Entry::SubMode::Slash && !e->attackHitDone) {
        t.active = true; t.kind = "sector"; t.center = pos; t.radius = ai.attackRange;
        t.arcDeg = ai.attackArcDeg; t.dirYaw = e->attackYaw;
        t.remaining01 = ratio(e->stateTime, ai.attackWindup);
        return t;
    }
    if (e->sub == Entry::SubMode::BashWindup) {
        t.active = true; t.kind = "bash_line"; t.center = pos; t.dirYaw = e->attackYaw;
        t.length = 6.0f; t.width = ai.bashWidth; t.radius = ai.bashWidth * 0.5f;
        t.remaining01 = ratio(e->stateTime, ai.bashWindup);
        return t;
    }
    if (e->sub == Entry::SubMode::BashDash) {
        t.active = true; t.kind = "bash_line"; t.center = pos; t.dirYaw = e->attackYaw;
        t.length = ai.bashSpeed * ai.bashDuration * 0.4f; t.width = ai.bashWidth; t.radius = ai.bashWidth * 0.5f;
        t.remaining01 = ratio(e->stateTime, ai.bashDuration);
        return t;
    }
    if (e->sub == Entry::SubMode::RecoverStun && e->wallStunState) {
        t.active = true; t.kind = "wall_stun"; t.center = pos; t.radius = 1.0f;
        t.remaining01 = e->recoverDuration > 1.0e-4f ? std::clamp(e->recoverTimer / e->recoverDuration, 0.0f, 1.0f) : 1.0f;
        return t;
    }
    if (e->sub == Entry::SubMode::PounceWindup || e->sub == Entry::SubMode::PounceAir) {
        t.active = true; t.kind = "pounce_circle"; t.center = e->landingPos;
        t.radius = ai.pounceRadius;
        t.remaining01 = (e->sub == Entry::SubMode::PounceAir)
                            ? 0.15f
                            : ratio(e->stateTime, ai.pounceWindup);
        return t;
    }
    if (e->sub == Entry::SubMode::SpitWindup) {
        t.active = true; t.kind = "spit_ring"; t.center = pos; t.radius = 0.9f;
        t.remaining01 = ratio(e->stateTime, ai.spitWindup);
        return t;
    }
    return t;
}

void AiRuntime::tick(float dt, ActorRuntime& actors, const glm::vec3& playerPos, bool playerAlive,
                     const AiQuery& query)
{
    if (!(dt > 0.0f)) return;
    simTime_ += dt;
    actors_ = &actors;
    const glm::vec3 playerEye = playerPos + glm::vec3(0.0f, 0.0f, 1.1f);

    for (Entry& e : entries_) {
        const int i = e.actorIndex;
        e.moving = false;
        if (i < 0 || i >= actors.count()) { e.state = AiState::Dead; continue; }
        if (actors.dormant(i)) {
            releaseToken(e);
            actors.setContactDamageDisabled(i, false);
            e.sub = Entry::SubMode::None;
            e.state = AiState::Idle;
            e.stateTime = 0.0f;
            continue;
        }
        if (!actors.alive(i)) {
            releaseToken(e);
            actors.setContactDamageDisabled(i, false);
            e.state = AiState::Dead;
            if (e.sub != Entry::SubMode::BomberDead) e.sub = Entry::SubMode::None;
            continue;
        }

        const EnemyDef* d = e.def;
        if (!d) { e.state = AiState::Idle; continue; }
        const EnemyAiDef& ai = d->ai;

        // 同步原型（确保 variantElement 修改 spawn.element 后行为同步）
        if (d->kind == "Knight") e.archetype = "knight";
        else {
            std::string el = actors.spawn(i).element;
            if (el == "water") e.archetype = "spitter";
            else if (el == "fire") e.archetype = "bomber";
            else e.archetype = "pounce";
        }

        e.bashCooldownTimer = std::max(0.0f, e.bashCooldownTimer - dt);
        e.bashSlowTimer = std::max(0.0f, e.bashSlowTimer - dt);
        e.pounceCooldownTimer = std::max(0.0f, e.pounceCooldownTimer - dt);
        e.spitCooldownTimer = std::max(0.0f, e.spitCooldownTimer - dt);
        e.bomberDouseCd = std::max(0.0f, e.bomberDouseCd - dt);
        e.attackCooldown = std::max(0.0f, e.attackCooldown - dt);
        e.stateTime += dt;
        if (e.hasAttackToken) {
            e.tokenHeldTime += dt;
            if (e.tokenHeldTime > e.tokenBudget + 1.0f) releaseToken(e);
        }
        e.lastPos = actors.spawn(i).pos;

        // 1) 硬直恢复子状态（撞墙失盾 1.2s、盾冲被风弹打断 1.0s、自爆被水浇灭 1.5s）
        if (e.sub == Entry::SubMode::RecoverStun) {
            releaseToken(e);
            e.recoverTimer -= dt;
            e.state = AiState::Hurt;
            if (e.recoverTimer <= 0.0f) {
                e.sub = Entry::SubMode::None;
                e.wallStunState = false;
                e.state = AiState::Chase;
                e.stateTime = 0.0f;
            }
            continue;
        }
        if (e.sub == Entry::SubMode::BashRecover) {
            e.recoverTimer -= dt;
            e.state = AiState::Attack;
            if (e.recoverTimer <= 0.0f) {
                e.sub = Entry::SubMode::None;
                e.state = AiState::Chase;
                e.stateTime = 0.0f;
            }
            continue;
        }

        // 2) 火蚀影膨胀自爆（风硬直/风击退不打断自爆，只移动位置；水浇灭走 onWaterProjectileHit）
        if (e.sub == Entry::SubMode::BomberPrimed) {
            e.state = AiState::Chase;
            e.bomberFuse -= dt;
            const glm::vec3 ppos = actors.spawn(i).pos;
            if (e.bomberFuse <= 0.0f) {
                AiAttackEvent ev;
                ev.actorIndex = i;
                ev.damageHalf = static_cast<float>(ai.bomberDamageHalf);
                ev.pos = ppos;
                ev.range = ai.bomberRadius;
                ev.arcDeg = 360.0f;
                ev.facing = facingVec(actors.spawn(i).yaw);
                ev.extraRange = 0.0f;
                ev.maxHeightDiff = 2.0f;
                ev.dir = facingVec(actors.spawn(i).yaw);
                attackEvents_.push_back(ev);
                for (int j = 0; j < actors.count(); ++j) {
                    if (j == i || !actors.alive(j) || actors.dormant(j)) continue;
                    if (actors.def(j) && actors.def(j)->boss.defined) continue;   // Boss/队长不吃自爆群伤
                    const glm::vec3 op = actors.spawn(j).pos;
                    if (horizontalDist(ppos, op) <= ai.bomberRadius && std::fabs(op.z - ppos.z) < 2.0f) {
                        if (!query.blocked ||
                            !query.blocked(ppos + glm::vec3(0, 0, 0.6f), op + glm::vec3(0, 0, 0.6f)))
                            actors.applyHit(j, Element::Fire, ai.bomberEnemyDamage);
                    }
                }
                actors.forceKill(i);
                e.sub = Entry::SubMode::BomberDead;
                e.state = AiState::Dead;
                e.bomberDouseCd = ai.bomberRetryCooldown;
            }
            continue;
        }

        // 3) 通用风破盾硬直（打断普通攻击与蓄力前摇）
        if (actors.staggered(i)) {
            releaseToken(e);
            if (e.sub == Entry::SubMode::PounceAir) actors.setContactDamageDisabled(i, false);
            e.sub = Entry::SubMode::None;
            e.state = actors.hitAlerted(i) ? AiState::Chase : AiState::Hurt;
            e.stateTime = 0.0f;
            continue;
        }

        const ActorSpawn& sp = actors.spawn(i);
        const glm::vec3 pos = sp.pos;
        const float dist = horizontalDist(pos, playerPos);
        const float homeDist = horizontalDist(pos, e.home);
        const float speedMul = std::max(0.0f, actors.speedMultiplier(i));
        const float moveSpeed = ai.moveSpeed * speedMul;
        const float patrolSpeed = ai.patrolSpeed * speedMul;
        const bool obscured = query.sightObscured && dist > 1.5f &&
                              query.sightObscured(pos + glm::vec3(0, 0, 1.0f), playerEye);
        const bool alerted = actors.hitAlerted(i) && !obscured;
        const bool canDetect = playerAlive && !obscured && (dist <= ai.detectRadius || alerted || dist <= 3.5f);
        if (canDetect) {
            e.lastSeenPos = playerPos;
            e.hasLastSeen = true;
        }
        const float leash = alerted ? ai.leashRadius * 1.5f : ai.leashRadius;
        // 蒸汽云内迷失精确位置：去最后目击点 ±2.5m 搜索
        glm::vec3 chaseTarget = obscured && e.hasLastSeen ? e.lastSeenPos : playerPos;
        if (obscured && horizontalDist(pos, e.lastSeenPos) < 3.0f) {
            const float ph = simTime_ * 0.8f + static_cast<float>(i);
            chaseTarget = e.lastSeenPos + glm::vec3(std::cos(ph) * 2.5f, std::sin(ph) * 2.5f, 0.0f);
        }

        // 脱战回出生点（蒸汽遮挡或攻击中不强制脱战）
        if (e.sub == Entry::SubMode::None && e.state != AiState::Patrol &&
            homeDist > leash && !e.hasAttackToken) {
            e.state = AiState::Patrol;
            e.stateTime = 0.0f;
            e.patrolIndex = 0;
        }

        // ---- 4) 子状态机（Attack 下各原型招式）----
        if (e.sub != Entry::SubMode::None) {
            switch (e.sub) {
                case Entry::SubMode::Slash: {
                    actors.setPose(i, pos, e.attackYaw);
                    if (!e.attackHitDone && e.stateTime >= ai.attackWindup) {
                        AiAttackEvent ev;
                        ev.actorIndex = i;
                        ev.damageHalf = ai.attackDamageHalf;
                        ev.range = ai.attackRange;
                        ev.arcDeg = ai.attackArcDeg;
                        ev.facing = facingVec(e.attackYaw);
                        ev.extraRange = 0.0f;
                        ev.maxHeightDiff = 1.8f;
                        ev.pos = pos;
                        ev.dir = facingVec(e.attackYaw);
                        attackEvents_.push_back(ev);
                        e.attackHitDone = true;
                    }
                    if (e.stateTime >= ai.attackWindup + ai.attackRecover) {
                        e.sub = Entry::SubMode::None;
                        e.state = AiState::Chase;
                        e.stateTime = 0.0f;
                        e.attackCooldown = ai.attackCooldown;
                        e.attackHitDone = false;
                        releaseToken(e);
                    }
                    break;
                }
                case Entry::SubMode::BashWindup: {
                    actors.setPose(i, pos, e.attackYaw);
                    if (e.stateTime >= ai.bashWindup) {
                        e.sub = Entry::SubMode::BashDash;
                        e.stateTime = 0.0f;
                        e.subHitDone = false;
                    }
                    break;
                }
                case Entry::SubMode::BashDash: {
                    const float spd = ai.bashSpeed * (e.bashSlowTimer > 0.0f ? 0.6f : 1.0f);
                    const glm::vec2 hd(e.chargeDir.x, e.chargeDir.y);
                    const float hl = glm::length(hd) > 1.0e-5f ? glm::length(hd) : 1.0f;
                    glm::vec3 next(pos.x + (hd.x / hl) * spd * dt, pos.y + (hd.y / hl) * spd * dt, pos.z);
                    bool wall = query.blocked && query.blocked(pos, next);
                    if (!wall && query.ground) {
                        float gz = next.z;
                        if (query.ground(next.x, next.y, gz)) next.z = gz;
                        else wall = true;
                    }
                    if (wall) {
                        e.wallStunState = true;
                        e.sub = Entry::SubMode::RecoverStun;
                        e.recoverDuration = ai.wallStunSeconds;
                        e.recoverTimer = ai.wallStunSeconds;
                        e.bashCooldownTimer = ai.bashCooldown;
                        actors.applyStunSeconds(i, ai.wallStunSeconds);
                        releaseToken(e);
                        e.state = AiState::Hurt;
                        e.stateTime = 0.0f;
                        break;
                    }
                    e.moving = true;
                    actors.setPose(i, next, std::atan2(hd.x, -hd.y));
                    if (!e.subHitDone && playerAlive && horizontalDist(next, playerPos) <= 1.4f &&
                        std::fabs(next.z - playerPos.z) < 1.8f) {
                        AiAttackEvent ev;
                        ev.actorIndex = i;
                        ev.damageHalf = 2.0f;   // 1 心 + 击退
                        ev.range = 1.4f;
                        ev.arcDeg = 360.0f;
                        ev.facing = e.chargeDir;
                        ev.extraRange = 0.0f;
                        ev.maxHeightDiff = 1.8f;
                        ev.pos = next;
                        ev.dir = e.chargeDir;
                        attackEvents_.push_back(ev);
                        e.subHitDone = true;
                    }
                    if (e.stateTime >= ai.bashDuration) {
                        e.sub = Entry::SubMode::BashRecover;
                        e.recoverDuration = ai.attackRecover;
                        e.recoverTimer = ai.attackRecover;
                        e.bashCooldownTimer = ai.bashCooldown;
                        releaseToken(e);
                        e.stateTime = 0.0f;
                    }
                    break;
                }
                case Entry::SubMode::PounceWindup: {
                    actors.setPose(i, pos, e.attackYaw);
                    if (e.stateTime >= ai.pounceWindup) {
                        e.startPos = pos;
                        e.sub = Entry::SubMode::PounceAir;
                        e.stateTime = 0.0f;
                        actors.setContactDamageDisabled(i, true);   // 飞行途中不擦碰即伤
                    }
                    break;
                }
                case Entry::SubMode::PounceAir: {
                    const float u = std::clamp(e.stateTime / std::max(0.05f, ai.pounceFlight), 0.0f, 1.0f);
                    glm::vec3 p = glm::mix(e.startPos, e.landingPos, u);
                    p.z += ai.pounceArcHeight * 4.0f * u * (1.0f - u);
                    actors.setPose(i, p, e.attackYaw);
                    e.moving = true;
                    if (u >= 1.0f - 1.0e-4f) {
                        actors.setPose(i, e.landingPos, e.attackYaw);
                        actors.setContactDamageDisabled(i, false);
                        AiAttackEvent ev;
                        ev.actorIndex = i;
                        ev.damageHalf = static_cast<float>(ai.pounceDamageHalf);
                        ev.range = ai.pounceRadius;
                        ev.arcDeg = 360.0f;
                        ev.facing = facingVec(e.attackYaw);
                        ev.extraRange = 0.0f;
                        ev.maxHeightDiff = 1.2f;
                        ev.pos = e.landingPos;
                        ev.dir = facingVec(e.attackYaw);
                        attackEvents_.push_back(ev);
                        e.sub = Entry::SubMode::BashRecover;   // 落地硬直复用后摇计时器
                        e.recoverDuration = ai.pounceRecover;
                        e.recoverTimer = ai.pounceRecover;
                        e.pounceCooldownTimer = ai.pounceCooldown;
                        releaseToken(e);
                        e.moving = false;
                    }
                    break;
                }
                case Entry::SubMode::SpitWindup: {
                    const float yaw = std::atan2(e.aimDir.x, -e.aimDir.y);
                    actors.setPose(i, pos, yaw);
                    if (e.stateTime >= ai.spitWindup) {
                        e.sub = Entry::SubMode::SpitVolley;
                        e.stateTime = 0.0f;
                        e.spitShotsFired = 0;
                    }
                    break;
                }
                case Entry::SubMode::SpitVolley: {
                    const glm::vec3 hdir = glm::normalize(glm::vec3(e.aimDir.x, e.aimDir.y, 0.0f));
                    while (e.spitShotsFired < ai.spitCount &&
                           e.stateTime + 1.0e-5f >= static_cast<float>(e.spitShotsFired) * ai.spitInterval) {
                        const glm::vec3 muzzle = pos + glm::vec3(0, 0, 0.95f) + hdir * 0.45f;
                        projSys_.spawn(muzzle, e.aimDir * ai.spitSpeed, Element::Water, ai.spitRadius,
                                       ai.spitLife, ai.spitDamageHalf, i, ai.spitSlowDuration, ai.spitSlowMul);
                        ++e.spitShotsFired;
                    }
                    if (e.spitShotsFired >= ai.spitCount &&
                        e.stateTime >= static_cast<float>(ai.spitCount - 1) * ai.spitInterval + 0.25f) {
                        e.sub = Entry::SubMode::None;
                        e.state = AiState::Chase;
                        e.spitCooldownTimer = ai.spitCooldown;
                        releaseToken(e);
                    }
                    break;
                }
                default:
                    e.sub = Entry::SubMode::None;
                    break;
            }
            continue;
        }

        // ---- 5) Idle / Patrol / Chase 常态 ----
        switch (e.state) {
            case AiState::Idle: {
                if (canDetect) { e.state = AiState::Chase; e.stateTime = 0.0f; }
                else if (!e.patrol.empty()) { e.state = AiState::Patrol; e.stateTime = 0.0f; }
                break;
            }
            case AiState::Patrol: {
                if (canDetect && homeDist <= leash) { e.state = AiState::Chase; e.stateTime = 0.0f; break; }
                if (homeDist > leash * 0.9f) {
                    e.moving = moveToward(e, actors, e.home, patrolSpeed, 0.5f, query, dt);
                    break;
                }
                if (e.patrol.empty()) {
                    e.moving = moveToward(e, actors, e.home, patrolSpeed, 0.5f, query, dt);
                    break;
                }
                const glm::vec3& tp = e.patrol[static_cast<size_t>(e.patrolIndex) % e.patrol.size()];
                if (horizontalDist(pos, tp) <= kArriveRadius)
                    e.patrolIndex = (e.patrolIndex + 1) % static_cast<int>(e.patrol.size());
                else
                    e.moving = moveToward(e, actors, tp, patrolSpeed, kArriveRadius, query, dt);
                break;
            }
            case AiState::Chase: {
                if (!playerAlive) { e.state = AiState::Patrol; e.stateTime = 0.0f; break; }
                if (e.archetype == "knight") {
                    const float midCheck = (!query.blocked || (!query.blocked(pos, glm::mix(pos, playerPos, 0.5f)) &&
                                                               !query.blocked(glm::mix(pos, playerPos, 0.5f), playerPos)));
                    if (!obscured && dist <= ai.attackRange && std::fabs(pos.z - playerPos.z) < 1.8f &&
                        e.attackCooldown <= 0.0f &&
                        tryAcquireToken(e, ai.attackWindup + ai.attackRecover + 0.3f)) {
                        e.state = AiState::Attack;
                        e.sub = Entry::SubMode::Slash;
                        e.stateTime = 0.0f;
                        e.attackHitDone = false;
                        e.attackYaw = yawToward(pos, playerPos, sp.yaw);
                        actors.setPose(i, pos, e.attackYaw);
                        break;
                    }
                    if (!obscured && midCheck && e.bashCooldownTimer <= 0.0f &&
                        dist >= ai.bashRangeMin && dist <= ai.bashRangeMax &&
                        tryAcquireToken(e, ai.bashWindup + ai.bashDuration + ai.attackRecover + 0.5f)) {
                        e.state = AiState::Attack;
                        e.sub = Entry::SubMode::BashWindup;
                        e.stateTime = 0.0f;
                        e.attackYaw = yawToward(pos, playerPos, sp.yaw);
                        e.chargeDir = glm::normalize(glm::vec3(playerPos.x - pos.x, playerPos.y - pos.y, 0.0f));
                        e.bashCooldownTimer = ai.bashCooldown;   // 起手即进 CD，打断后也不会立刻重冲
                        actors.setPose(i, pos, e.attackYaw);
                        break;
                    }
                    // 只有「别的敌人已占满进攻令牌且距离 4–6m」时才环形游走；否则正常贴近到攻击距离
                    if (dist <= 6.5f && dist > ai.attackRange && !obscured &&
                        activeAttackTokens() >= maxAttackTokens_)
                        e.moving = circleStrafe(e, actors, playerPos, 5.0f, moveSpeed, query, dt);
                    else
                        e.moving = moveToward(e, actors, chaseTarget, moveSpeed, ai.attackRange * 0.8f, query, dt);
                    if (!e.moving)
                        actors.setPose(i, pos, yawToward(pos, chaseTarget, sp.yaw));
                } else if (e.archetype == "pounce") {
                    if (!obscured && dist >= ai.pounceRangeMin && dist <= ai.pounceRangeMax &&
                        e.pounceCooldownTimer <= 0.0f &&
                        tryAcquireToken(e, ai.pounceWindup + ai.pounceFlight + ai.pounceRecover + 0.3f)) {
                        glm::vec2 d2(playerPos.x - pos.x, playerPos.y - pos.y);
                        const float dl = glm::length(d2);
                        glm::vec2 dir = dl > 1.0e-4f ? d2 / dl : glm::vec2(0.0f, -1.0f);
                        glm::vec3 cand(pos.x + dir.x * ai.pounceDistance, pos.y + dir.y * ai.pounceDistance, pos.z);
                        if (query.ground) {
                            float gz = cand.z;
                            if (query.ground(cand.x, cand.y, gz)) cand.z = gz;
                        }
                        e.landingPos = cand;
                        e.startPos = pos;
                        e.state = AiState::Attack;
                        e.sub = Entry::SubMode::PounceWindup;
                        e.stateTime = 0.0f;
                        e.attackYaw = yawToward(pos, cand, sp.yaw);
                        actors.setPose(i, pos, e.attackYaw);
                        break;
                    }
                    e.moving = moveToward(e, actors, chaseTarget, moveSpeed, 0.4f, query, dt);
                } else if (e.archetype == "spitter") {
                    if (!obscured && e.spitCooldownTimer <= 0.0f && dist <= 13.0f &&
                        tryAcquireToken(e, ai.spitWindup + static_cast<float>(ai.spitCount) * ai.spitInterval + 0.5f)) {
                        glm::vec3 muzzle = pos + glm::vec3(0, 0, 0.95f);
                        glm::vec3 aim = playerPos + glm::vec3(0, 0, 0.9f) - muzzle;
                        e.aimDir = glm::length(aim) > 1.0e-4f ? glm::normalize(aim) : glm::vec3(0, -1, 0);
                        e.state = AiState::Attack;
                        e.sub = Entry::SubMode::SpitWindup;
                        e.stateTime = 0.0f;
                        e.attackYaw = std::atan2(e.aimDir.x, -e.aimDir.y);
                        actors.setPose(i, pos, e.attackYaw);
                        break;
                    }
                    if (dist < ai.spitRetreatRange && !obscured) {
                        glm::vec2 away(playerPos.x - pos.x, playerPos.y - pos.y);
                        const float al = glm::length(away);
                        glm::vec2 dir = al > 1.0e-4f ? away / al : glm::vec2(1, 0);
                        glm::vec3 dest(pos.x - dir.x * 6.0f, pos.y - dir.y * 6.0f, pos.z);
                        e.moving = moveToward(e, actors, dest, moveSpeed, 0.0f, query, dt);
                    } else if (dist > ai.spitIdealRange + 3.0f || obscured) {
                        e.moving = moveToward(e, actors, chaseTarget, moveSpeed, ai.spitIdealRange * 0.8f, query, dt);
                    } else {
                        e.moving = circleStrafe(e, actors, playerPos, ai.spitIdealRange, moveSpeed * 0.7f, query, dt);
                    }
                    if (!e.moving)
                        actors.setPose(i, pos, yawToward(pos, playerPos, sp.yaw));
                } else {   // bomber 常态接近
                    if (!obscured && dist <= ai.bomberTriggerRange && e.bomberDouseCd <= 0.0f) {
                        e.sub = Entry::SubMode::BomberPrimed;
                        e.bomberFuseDuration = ai.bomberFuse;
                        e.bomberFuse = ai.bomberFuse;
                        e.stateTime = 0.0f;
                        actors.setPose(i, pos, yawToward(pos, playerPos, sp.yaw));
                        break;
                    }
                    e.moving = moveToward(e, actors, chaseTarget, moveSpeed, 0.5f, query, dt);
                }
                break;
            }
            case AiState::Hurt:
                e.state = AiState::Idle;
                e.stateTime = 0.0f;
                break;
            case AiState::Attack:
            case AiState::Dead:
                e.state = AiState::Chase;
                break;
        }
    }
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
