#include "game/boss.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kPi = 3.14159265358979323846f;

float horizDist(const glm::vec3& a, const glm::vec3& b)
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

float yawToward(const glm::vec3& from, const glm::vec3& to, float fallback)
{
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    if (dx * dx + dy * dy < 1.0e-8f) return fallback;
    return std::atan2(dx, -dy);
}

} // namespace

void BossRuntime::configure(const BossConfig& config)
{
    cfg_ = config;
    events_.clear();
    defeated_ = config.preDefeated;
    phase_ = defeated_ ? BossPhase::Done : BossPhase::Dormant;
    phase2_ = false;
    cinematicWait_ = false;
    waitCinematic_.clear();
    clip_ = "Idle_loop";
    clipOnce_ = false;
    moving_ = false;
    action_ = Action::None;
    actionTime_ = 0.0f;
    actionHitDone_ = false;
    dashTargetsHit_ = 0;
    attackCooldown_ = 0.0f;
    chargeCooldown_ = 0.0f;
    summonCooldown_ = 0.0f;
}

void BossRuntime::resetAfterRespawn()
{
    events_.clear();
    phase2_ = false;
    cinematicWait_ = false;
    waitCinematic_.clear();
    clip_ = "Idle_loop";
    clipOnce_ = false;
    moving_ = false;
    action_ = Action::None;
    actionTime_ = 0.0f;
    actionHitDone_ = false;
    dashTargetsHit_ = 0;
    attackCooldown_ = 0.0f;
    chargeCooldown_ = 0.0f;
    summonCooldown_ = 0.0f;
    phase_ = defeated_ ? BossPhase::Done : BossPhase::Dormant;
}

bool BossRuntime::managesActor(const std::string& actorId) const
{
    return cfg_.actorIndex >= 0 && cfg_.actorId == actorId;
}

float BossRuntime::hpFraction(const CombatRuntime& combat) const
{
    if (cfg_.actorIndex < 0) return 0.0f;
    const EnemyDef* def = combat.actors().def(cfg_.actorIndex);
    const float maxHp = def ? def->hp : 1.0f;
    if (maxHp <= 0.0f) return 0.0f;
    return std::clamp(combat.actors().hp(cfg_.actorIndex) / maxHp, 0.0f, 1.0f);
}

void BossRuntime::notifyCinematicFinished(const std::string& cinematicId)
{
    if (!cinematicWait_) return;
    if (!waitCinematic_.empty() && cinematicId != waitCinematic_) return;
    cinematicWait_ = false;
    waitCinematic_.clear();
    if (phase_ == BossPhase::Intro) phase_ = BossPhase::Combat;
    else if (phase_ == BossPhase::Outro) phase_ = BossPhase::Done;
}

void BossRuntime::emit(BossEvent::Type type, const std::string& text, int index)
{
    BossEvent e;
    e.type = type;
    e.text = text;
    e.index = index;
    events_.push_back(std::move(e));
}

void BossRuntime::enterDefeated()
{
    if (defeated_) return;
    defeated_ = true;
    moving_ = false;
    action_ = Action::None;
    BossEvent def;
    def.type = BossEvent::Type::Defeat;
    def.text = !cfg_.def.defeatCaptain.empty() ? cfg_.def.defeatCaptain : cfg_.def.defeatFlag;
    events_.push_back(std::move(def));
    if (!cfg_.def.endCinematic.empty()) {
        emit(BossEvent::Type::StartCinematic, cfg_.def.endCinematic);
        cinematicWait_ = true;
        waitCinematic_ = cfg_.def.endCinematic;
        phase_ = BossPhase::Outro;
    } else {
        phase_ = BossPhase::Done;
    }
}

bool BossRuntime::hasDormantSummon(const ActorRuntime& actors) const
{
    for (int idx : cfg_.summonIndices) {
        if (idx >= 0 && idx < actors.count() && actors.dormant(idx)) return true;
    }
    return false;
}

glm::vec3 BossRuntime::dirTo(const glm::vec3& from, const glm::vec3& to) const
{
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1.0e-5f) return glm::vec3(0.0f, -1.0f, 0.0f);
    return glm::vec3(dx / len, dy / len, 0.0f);
}

std::vector<BossEvent> BossRuntime::drainEvents()
{
    std::vector<BossEvent> out;
    out.swap(events_);
    return out;
}

void BossRuntime::tick(float dt, CombatRuntime& combat, const glm::vec3& playerPos, bool playerAlive,
                       const AiQuery& query)
{
    events_.clear();
    if (!configured() || !(dt > 0.0f)) return;
    if (defeated_) {
        phase_ = BossPhase::Done;
        return;
    }
    ActorRuntime& actors = combat.actors();
    if (cfg_.actorIndex < 0 || cfg_.actorIndex >= actors.count()) return;
    if (!actors.alive(cfg_.actorIndex)) {
        if (phase_ != BossPhase::Dormant && phase_ != BossPhase::Intro) enterDefeated();
        return;
    }
    const BossDef& d = cfg_.def;
    const ActorSpawn& sp = actors.spawn(cfg_.actorIndex);
    const glm::vec3 pos = sp.pos;

    switch (phase_) {
        case BossPhase::Dormant: {
            clip_ = "Idle_loop";
            clipOnce_ = false;
            moving_ = false;
            if (cfg_.hasTrigger && playerAlive &&
                horizDist(playerPos, cfg_.triggerPos) <= d.triggerRadius) {
                phase_ = BossPhase::Intro;
                if (!d.introCinematic.empty()) {
                    emit(BossEvent::Type::StartCinematic, d.introCinematic);
                    cinematicWait_ = true;
                    waitCinematic_ = d.introCinematic;
                } else {
                    phase_ = d.templateType == "millstone" ? BossPhase::Shield : BossPhase::Combat;
                }
            }
            break;
        }
        case BossPhase::Intro:
            clip_ = "Idle_loop";
            clipOnce_ = false;
            moving_ = false;
            break;
        case BossPhase::Combat:
        case BossPhase::Phase2:
            if (d.templateType == "millstone") {
                // 守护者根须 / 窗口机制在 M3b 步骤接入。
                clip_ = "Idle_loop";
                clipOnce_ = false;
                break;
            }
            tickCaptain(dt, combat, playerPos, playerAlive, query);
            break;
        case BossPhase::Defeated:
        case BossPhase::Outro:
            moving_ = false;
            break;
        case BossPhase::Shield:
        case BossPhase::Window:
        case BossPhase::Window2:
        case BossPhase::Done:
            moving_ = false;
            break;
    }
}

void BossRuntime::tickCaptain(float dt, CombatRuntime& combat, const glm::vec3& playerPos,
                              bool playerAlive, const AiQuery& query)
{
    const BossDef& d = cfg_.def;
    ActorRuntime& actors = combat.actors();
    const int idx = cfg_.actorIndex;
    const ActorSpawn& sp = actors.spawn(idx);
    const glm::vec3 pos = sp.pos;
    const float dist = horizDist(pos, playerPos);

    attackCooldown_ = std::max(0.0f, attackCooldown_ - dt);
    chargeCooldown_ = std::max(0.0f, chargeCooldown_ - dt);
    summonCooldown_ = std::max(0.0f, summonCooldown_ - dt);

    // 二阶段：HP <= 阈值 → 破甲 + 立刻可召唤。
    if (!phase2_ && hpFraction(combat) <= d.phaseThreshold) {
        phase2_ = true;
        phase_ = BossPhase::Phase2;
        attackCooldown_ = 0.0f;
        chargeCooldown_ = 0.0f;
        summonCooldown_ = 0.0f;
        emit(BossEvent::Type::ArmorOff, cfg_.actorId);
        emit(BossEvent::Type::Toast, "toast.captain_armor_off");
    }

    // 动作状态机
    if (action_ != Action::None) {
        actionTime_ += dt;
        switch (action_) {
            case Action::AttackWindup: {
                // 前摇锁定朝向，命中帧检查扇形。
                const glm::vec3 toPlayer = dirTo(pos, playerPos);
                actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
                clip_ = "Attack_Slash";
                clipOnce_ = true;
                if (actionTime_ >= d.attackWindup) {
                    if (!actionHitDone_) {
                        actionHitDone_ = true;
                        const glm::vec3 facing(std::sin(sp.yaw), -std::cos(sp.yaw), 0.0f);
                        const float cosHalf = std::cos(std::min(180.0f, d.attackArcDeg) * 0.5f * kPi / 180.0f);
                        const bool inArc = glm::dot(facing, toPlayer) >= cosHalf;
                        if (playerAlive && dist <= d.attackRange + 0.5f && inArc) {
                            combat.tryEnemyHitPlayer(d.attackDamageHalf, toPlayer, 0.0f);
                        }
                    }
                    action_ = Action::AttackRecover;
                    actionTime_ = 0.0f;
                }
                break;
            }
            case Action::AttackRecover: {
                clip_ = "Attack_Slash";
                clipOnce_ = true;
                if (actionTime_ >= d.attackRecover) {
                    action_ = Action::None;
                    attackCooldown_ = d.attackCooldown;
                }
                break;
            }
            case Action::ChargeWindup: {
                // 前摇 1s：沿冲刺方向蓄力（地面光带预警已在起手发出）。
                actors.setPose(idx, pos, std::atan2(actionDir_.x, -actionDir_.y));
                clip_ = "Skill_Charge";
                clipOnce_ = true;
                if (actionTime_ >= d.chargeWindup) {
                    action_ = Action::ChargeDash;
                    actionTime_ = 0.0f;
                    dashTargetsHit_ = 0;
                }
                break;
            }
            case Action::ChargeDash: {
                clip_ = "Skill_Charge";
                clipOnce_ = true;
                moving_ = true;
                const float step = d.chargeSpeed * dt;
                glm::vec3 next(pos.x + actionDir_.x * step, pos.y + actionDir_.y * step, pos.z);
                bool blocked = query.blocked && query.blocked(pos, next);
                if (!blocked && query.ground) {
                    float gz = next.z;
                    if (query.ground(next.x, next.y, gz)) next.z = gz;
                }
                if (!blocked) {
                    actors.setPose(idx, next, std::atan2(actionDir_.x, -actionDir_.y));
                }
                // 冲刺命中：每次冲刺只结算一次有效命中。
                if (dashTargetsHit_ == 0 && playerAlive &&
                    horizDist(next, playerPos) <= d.chargeHitRadius) {
                    if (combat.tryEnemyHitPlayer(d.chargeDamageHalf, actionDir_, 0.0f)) {
                        dashTargetsHit_ = 1;
                    }
                }
                if (blocked || actionTime_ >= d.chargeDuration) {
                    action_ = Action::ChargeRecover;
                    actionTime_ = 0.0f;
                    moving_ = false;
                }
                break;
            }
            case Action::ChargeRecover: {
                clip_ = "Idle_loop";
                clipOnce_ = false;
                if (actionTime_ >= 0.4f) {
                    action_ = Action::None;
                    chargeCooldown_ = d.chargeCooldown;
                }
                break;
            }
            case Action::SummonWindup: {
                clip_ = "Skill_Summon";
                clipOnce_ = true;
                if (actionTime_ >= d.summonWindup) {
                    int activated = 0;
                    for (std::size_t k = 0; k < cfg_.summonIndices.size() && activated < d.summonCount; ++k) {
                        const int sidx = cfg_.summonIndices[k];
                        if (sidx < 0 || sidx >= actors.count() || !actors.dormant(sidx)) continue;
                        const glm::vec3 spawnPos =
                            k < cfg_.summonSpawn.size() ? cfg_.summonSpawn[k] : pos;
                        actors.setPose(sidx, spawnPos, 0.0f);
                        actors.setDormant(sidx, false);
                        emit(BossEvent::Type::ActivateSummon, "", sidx);
                        ++activated;
                    }
                    summonCooldown_ = d.summonCooldown;
                    action_ = Action::None;
                    clip_ = "Idle_loop";
                    clipOnce_ = false;
                }
                break;
            }
            case Action::None:
                break;
        }
        return;
    }

    moving_ = false;
    if (!playerAlive) {
        clip_ = "Idle_loop";
        clipOnce_ = false;
        return;
    }

    // 1) 二阶段召唤预备蚀影
    if (phase2_ && d.summonEnabled && summonCooldown_ <= 0.0f && hasDormantSummon(actors)) {
        action_ = Action::SummonWindup;
        actionTime_ = 0.0f;
        clip_ = "Skill_Summon";
        clipOnce_ = true;
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
        return;
    }
    // 2) 冲刺（中距离）
    if (d.chargeEnabled && chargeCooldown_ <= 0.0f && dist > d.attackRange && dist <= d.chargeTriggerDist) {
        action_ = Action::ChargeWindup;
        actionTime_ = 0.0f;
        actionDir_ = dirTo(pos, playerPos);
        clip_ = "Skill_Charge";
        clipOnce_ = true;
        actors.setPose(idx, pos, std::atan2(actionDir_.x, -actionDir_.y));
        BossEvent tele;
        tele.type = BossEvent::Type::ChargeTelegraph;
        tele.pos = pos;
        tele.dir = actionDir_;
        tele.value = d.chargeSpeed * d.chargeDuration;
        events_.push_back(std::move(tele));
        return;
    }
    // 3) 近战弧
    if (dist <= d.attackRange && attackCooldown_ <= 0.0f) {
        action_ = Action::AttackWindup;
        actionTime_ = 0.0f;
        actionHitDone_ = false;
        clip_ = "Attack_Slash";
        clipOnce_ = true;
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
        return;
    }

    // 4) 追击 / 转向
    const float speedMul = std::max(0.0f, actors.speedMultiplier(idx));
    const float speed = d.moveSpeed * speedMul;
    if (dist > d.attackRange * 0.85f && speed > 0.0f) {
        const float step = std::min(speed * dt, dist - d.attackRange * 0.8f);
        if (step > 1.0e-5f) {
            const glm::vec3 dir = dirTo(pos, playerPos);
            glm::vec3 next(pos.x + dir.x * step, pos.y + dir.y * step, pos.z);
            const bool blocked = query.blocked && query.blocked(pos, next);
            if (!blocked) {
                if (query.ground) {
                    float gz = next.z;
                    if (query.ground(next.x, next.y, gz)) next.z = gz;
                }
                actors.setPose(idx, next, std::atan2(dir.x, -dir.y));
                moving_ = true;
            }
        }
    } else {
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
    }
    clip_ = moving_ ? "Move_loop" : "Idle_loop";
    clipOnce_ = false;
}

} // namespace game
