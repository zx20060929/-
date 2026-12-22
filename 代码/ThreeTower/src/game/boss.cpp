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
    slamCooldown_ = 0.0f;
    extinguishCooldown_ = 0.0f;
    blockedTime_ = 0.0f;
    detourSide_ = 0;
    detourTime_ = 0.0f;
    wallStun_ = false;
    shieldCount_ = std::clamp(config.def.rootsCount, 1, kMaxShieldPoints);
    resetShieldPoints();
    pendingWindow_ = false;
    windowTime_ = 0.0f;
    windowAttackTimer_ = 0.0f;
    enrage_ = false;
    liberateTime_ = 0.0f;
    liberateCinematicStarted_ = false;
}

void BossRuntime::resetShieldPoints()
{
    rootIndex_ = 0;
    rootExposure_ = 0.0f;
    rootEventHold_ = 0.0f;
    for (bool& b : rootsBroken_) b = false;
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
    slamCooldown_ = 0.0f;
    extinguishCooldown_ = 0.0f;
    blockedTime_ = 0.0f;
    detourSide_ = 0;
    detourTime_ = 0.0f;
    wallStun_ = false;
    resetShieldPoints();
    pendingWindow_ = false;
    windowTime_ = 0.0f;
    windowAttackTimer_ = 0.0f;
    enrage_ = false;
    liberateTime_ = 0.0f;
    liberateCinematicStarted_ = false;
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

bool BossRuntime::rootHidden(int index) const
{
    if (defeated_) return true;
    if (index < 0 || index >= kMaxShieldPoints) return false;
    return rootsBroken_[index];
}

bool BossRuntime::allRootsBroken() const
{
    if (defeated_) return true;
    for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i) {
        if (!rootsBroken_[i]) return false;
    }
    return shieldCount_ > 0;
}

void BossRuntime::onRootReaction(int rootIndex, float dt)
{
    if (!configured() || !guardian() || defeated_ || enrage_) return;
    if (!(phase_ == BossPhase::Shield || phase_ == BossPhase::Phase2)) return;
    if (rootIndex != rootIndex_) return;   // 只能按 01 → 02 → … 顺序破点
    rootExposure_ += dt;
    rootEventHold_ = 0.25f;
    if (rootExposure_ + 1.0e-4f >= cfg_.def.rootExposureNeeded) {
        if (rootIndex >= 0 && rootIndex < kMaxShieldPoints) rootsBroken_[rootIndex] = true;
        BossEvent ev;
        ev.type = BossEvent::Type::RootBroken;
        ev.index = rootIndex;
        if (rootIndex >= 0 && rootIndex < static_cast<int>(cfg_.shieldPositions.size()))
            ev.pos = cfg_.shieldPositions[static_cast<size_t>(rootIndex)];
        events_.push_back(ev);
        ++rootIndex_;
        rootExposure_ = 0.0f;
        if (rootIndex_ >= shieldCount_) pendingWindow_ = true;
    }
}

void BossRuntime::notifyCinematicFinished(const std::string& cinematicId)
{
    if (!cinematicWait_) return;
    if (!waitCinematic_.empty() && cinematicId != waitCinematic_) return;
    cinematicWait_ = false;
    waitCinematic_.clear();
    if (phase_ == BossPhase::Intro) {
        phase_ = guardian() ? BossPhase::Shield : BossPhase::Combat;
    } else if (phase_ == BossPhase::Outro) {
        phase_ = BossPhase::Done;
    }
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
    if (guardian()) {
        // 守护者：先播 Liberate（时长数据外置：磨盘 4.5s / 泥沼怪 4.0s），再播 end 演出（末镜头），结束才 Done。
        phase_ = BossPhase::Outro;
        liberateTime_ = cfg_.def.liberateDuration;
        liberateCinematicStarted_ = false;
        clip_ = "Liberate";
        clipOnce_ = true;
        return;
    }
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

void BossRuntime::activateSummons(CombatRuntime& combat, int maxCount)
{
    ActorRuntime& actors = combat.actors();
    int activated = 0;
    const glm::vec3 home = cfg_.home;
    for (std::size_t k = 0; k < cfg_.summonIndices.size() && activated < maxCount; ++k) {
        const int sidx = cfg_.summonIndices[k];
        if (sidx < 0 || sidx >= actors.count() || !actors.dormant(sidx)) continue;
        const glm::vec3 spawnPos = k < cfg_.summonSpawn.size() ? cfg_.summonSpawn[k] : home;
        actors.setPose(sidx, spawnPos, 0.0f);
        actors.setDormant(sidx, false);
        emit(BossEvent::Type::ActivateSummon, "", sidx);
        ++activated;
    }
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
        // 守护者 Outro：Liberate（def.liberateDuration）→ end 演出 → Done。
        if (guardian() && phase_ == BossPhase::Outro) {
            clip_ = "Liberate";
            clipOnce_ = true;
            liberateTime_ -= dt;
            if (liberateTime_ <= 0.0f && !liberateCinematicStarted_) {
                liberateCinematicStarted_ = true;
                if (!cfg_.def.endCinematic.empty()) {
                    emit(BossEvent::Type::StartCinematic, cfg_.def.endCinematic);
                    cinematicWait_ = true;
                    waitCinematic_ = cfg_.def.endCinematic;
                } else {
                    phase_ = BossPhase::Done;
                }
            }
        } else {
            phase_ = guardian() ? phase_ : BossPhase::Done;
        }
        return;
    }
    ActorRuntime& actors = combat.actors();
    if (cfg_.actorIndex < 0 || cfg_.actorIndex >= actors.count()) return;
    if (!actors.alive(cfg_.actorIndex)) {
        // 任何阶段死亡都算击败（含数据异常导致的未开战死亡），保证流程不软锁。
        enterDefeated();
        return;
    }
    const BossDef& d = cfg_.def;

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
                    phase_ = guardian() ? BossPhase::Shield : BossPhase::Combat;
                    if (guardian()) combat.setDamageGate(0.0f);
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
            if (guardian()) tickGuardian(dt, combat, playerPos, playerAlive, query);
            else tickCaptain(dt, combat, playerPos, playerAlive, query);
            break;
        case BossPhase::Shield:
            // 守护者一轮护盾点阶段（窗口之外）。
            if (guardian()) tickGuardian(dt, combat, playerPos, playerAlive, query);
            break;
        case BossPhase::Window:
        case BossPhase::Window2:
            tickGuardianWindow(dt, combat, playerPos, playerAlive);
            break;
        case BossPhase::Defeated:
        case BossPhase::Outro:
        case BossPhase::Done:
            moving_ = false;
            break;
    }

    // 未开战（Dormant / Intro 演出中）Boss 无敌：否则玩家可在触发半径外远程击杀，
    // 导致 Defeat 事件永不发出、后续 flag / 宝珠交互永久卡死。
    // 按本 tick 结束后的阶段设置，使「触发即开战」的那一 tick 后立刻可受伤。
    actors.setInvulnerable(cfg_.actorIndex,
                           phase_ == BossPhase::Dormant || phase_ == BossPhase::Intro);
    // 守护者未开战/演出/护盾阶段关闭伤害门（包括刚切阶段的这一 tick，避免下一 tick
    // combat 先于 boss 执行时出现一帧可被伤害 / DoT 绕过的窗口）。输出窗口阶段不覆盖上限。
    if (guardian() && !defeated_ &&
        (phase_ == BossPhase::Dormant || phase_ == BossPhase::Intro ||
         phase_ == BossPhase::Shield || (phase_ == BossPhase::Phase2 && !enrage_))) {
        combat.setDamageGate(0.0f);
    }
}

// ---------------------------------------------------------------------------
// 共享动作状态机
// ---------------------------------------------------------------------------

bool BossRuntime::advanceAction(float dt, CombatRuntime& combat, const glm::vec3& playerPos,
                                bool playerAlive, const AiQuery& query, bool guardian)
{
    if (action_ == Action::None) return false;
    const BossDef& d = cfg_.def;
    ActorRuntime& actors = combat.actors();
    const int idx = cfg_.actorIndex;
    const ActorSpawn& sp = actors.spawn(idx);
    const glm::vec3 pos = sp.pos;
    const float dist = horizDist(pos, playerPos);
    actionTime_ += dt;

    // 守护者二轮位移（Roll / Leap）与队长冲刺共用同一动作槽，参数按模板取自数据。
    const float chargeWindup = guardian ? d.rollWindup : d.chargeWindup;
    const float chargeSpeed = guardian ? d.rollSpeed : d.chargeSpeed;
    const float chargeDuration = guardian ? d.rollDuration : d.chargeDuration;
    const std::string& chargeClip = guardian ? d.rollClip : d.chargeClip;

    switch (action_) {
        case Action::AttackWindup: {
            const glm::vec3 toPlayer = dirTo(pos, playerPos);
            actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
            clip_ = d.meleeClip;
            clipOnce_ = true;
            if (actionTime_ >= d.attackWindup) {
                if (!actionHitDone_) {
                    actionHitDone_ = true;
                    const glm::vec3 facing(std::sin(sp.yaw), -std::cos(sp.yaw), 0.0f);
                    // B1：与杂兵共用 meleeHitTest（Boss 保留 0.5m 额外容差与 1.8m 高度差）。
                    if (playerAlive && meleeHitTest(pos, facing, playerPos, d.attackRange, d.attackArcDeg,
                                                    0.5f, 1.8f)) {
                        combat.tryEnemyHitPlayer(d.attackDamageHalf, toPlayer, 0.0f);
                    }
                }
                action_ = Action::AttackRecover;
                actionTime_ = 0.0f;
            }
            break;
        }
        case Action::AttackRecover: {
            clip_ = d.meleeClip;
            clipOnce_ = true;
            if (actionTime_ >= d.attackRecover) {
                action_ = Action::None;
                attackCooldown_ = d.attackCooldown;
            }
            break;
        }
        case Action::ChargeWindup: {
            actors.setPose(idx, pos, std::atan2(actionDir_.x, -actionDir_.y));
            clip_ = chargeClip;
            clipOnce_ = true;
            if (actionTime_ >= chargeWindup) {
                if (!guardian && d.chargeStyle == "ring") {
                    // 治水官水环：环身 AoE（伤害 + 水环特效），不位移。
                    if (playerAlive && dist <= d.ringRadius) {
                        combat.tryEnemyHitPlayer(d.chargeDamageHalf, dirTo(pos, playerPos), 0.0f);
                    }
                    emit(BossEvent::Type::RingBurst, "", -1);
                    events_.back().pos = pos;
                    events_.back().value = d.ringRadius;
                    action_ = Action::ChargeRecover;
                    actionTime_ = 0.0f;
                } else {
                    action_ = Action::ChargeDash;
                    actionTime_ = 0.0f;
                    dashTargetsHit_ = 0;
                }
            }
            break;
        }
        case Action::ChargeDash: {
            clip_ = chargeClip;
            clipOnce_ = true;
            moving_ = true;
            const float step = chargeSpeed * dt;
            glm::vec3 next(pos.x + actionDir_.x * step, pos.y + actionDir_.y * step, pos.z);
            bool blocked = query.blocked && query.blocked(pos, next);
            if (!blocked && query.ground) {
                float gz = next.z;
                if (query.ground(next.x, next.y, gz)) next.z = gz;
                else blocked = true;   // B4：冲刺不进入无地面区域
            }
            if (blocked) {
                // B2：撞墙硬直 0.6s（不再在墙边结算落地 AoE / 命中）。
                wallStun_ = true;
                action_ = Action::ChargeRecover;
                actionTime_ = 0.0f;
                moving_ = false;
                break;
            }
            actors.setPose(idx, next, std::atan2(actionDir_.x, -actionDir_.y));
            if (dashTargetsHit_ == 0 && playerAlive && horizDist(next, playerPos) <= d.chargeHitRadius) {
                if (combat.tryEnemyHitPlayer(d.chargeDamageHalf, actionDir_, 0.0f)) dashTargetsHit_ = 1;
            }
            if (actionTime_ >= chargeDuration) {
                // leap（泥沼怪跃砸）：位移结束在落点放淤泥池 AoE（用本 tick 移动后的落点）。
                const glm::vec3 land = next;
                if (guardian && d.rollAoE) {
                    if (playerAlive && horizDist(land, playerPos) <= d.slamRadius) {
                        combat.tryEnemyHitPlayer(d.slamDamageHalf, dirTo(land, playerPos), 0.0f);
                    }
                    emit(BossEvent::Type::LeapSplash, "", -1);
                    events_.back().pos = land;
                    events_.back().value = d.slamRadius;
                }
                action_ = Action::ChargeRecover;
                actionTime_ = 0.0f;
                moving_ = false;
            }
            break;
        }
        case Action::ChargeRecover: {
            clip_ = "Idle_loop";
            clipOnce_ = false;
            if (actionTime_ >= (wallStun_ ? 0.6f : 0.4f)) {
                wallStun_ = false;
                action_ = Action::None;
                chargeCooldown_ = d.chargeCooldown;
            }
            break;
        }
        case Action::SummonWindup: {
            clip_ = "Skill_Summon";
            clipOnce_ = true;
            if (actionTime_ >= d.summonWindup) {
                activateSummons(combat, d.summonCount);
                summonCooldown_ = d.summonCooldown;
                action_ = Action::None;
                clip_ = "Idle_loop";
                clipOnce_ = false;
            }
            break;
        }
        case Action::SlamWindup: {
            clip_ = "Attack_Slam";
            clipOnce_ = true;
            actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
            if (actionTime_ >= d.slamWindup) {
                if (playerAlive && dist <= d.slamRadius) {
                    combat.tryEnemyHitPlayer(d.slamDamageHalf, dirTo(pos, playerPos), 0.0f);
                }
                slamCooldown_ = d.slamCooldown;
                action_ = Action::None;
                clip_ = "Idle_loop";
                clipOnce_ = false;
            }
            break;
        }
        case Action::ExtinguishWindup: {
            clip_ = d.extinguishClip;
            clipOnce_ = true;
            actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
            if (actionTime_ >= d.extinguishWindup) {
                // 吹灭编号最大的已亮灯座；保留其余已亮灯，rootIndex 指向最靠前的未亮灯座，
                // 玩家重新点亮它即可恢复（顺序 01→02→… 的已亮状态不丢失）。
                int target = -1;
                for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i) {
                    if (rootsBroken_[i]) target = i;
                }
                if (target >= 0) {
                    rootsBroken_[target] = false;
                    rootIndex_ = 0;
                    while (rootIndex_ < shieldCount_ && rootsBroken_[rootIndex_]) ++rootIndex_;
                    rootExposure_ = 0.0f;
                    rootEventHold_ = 0.0f;
                    BossEvent ev;
                    ev.type = BossEvent::Type::ExtinguishLamp;
                    ev.index = target;
                    if (target < static_cast<int>(cfg_.shieldPositions.size()))
                        ev.pos = cfg_.shieldPositions[static_cast<size_t>(target)];
                    events_.push_back(std::move(ev));
                }
                extinguishCooldown_ = d.extinguishCooldown;
                action_ = Action::ExtinguishRecover;
                actionTime_ = 0.0f;
                clip_ = "Idle_loop";
                clipOnce_ = false;
                moving_ = false;
            }
            break;
        }
        case Action::ExtinguishRecover: {
            clip_ = "Idle_loop";
            clipOnce_ = false;
            if (actionTime_ >= d.extinguishRecover) action_ = Action::None;
            break;
        }
        case Action::None:
            break;
    }
    return true;
}

// ---------------------------------------------------------------------------
// 队长（CaptainMessenger）
// ---------------------------------------------------------------------------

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

    if (!phase2_ && hpFraction(combat) <= d.phaseThreshold) {
        phase2_ = true;
        phase_ = BossPhase::Phase2;
        attackCooldown_ = 0.0f;
        chargeCooldown_ = 0.0f;
        summonCooldown_ = 0.0f;
        emit(BossEvent::Type::ArmorOff, cfg_.actorId);
        emit(BossEvent::Type::Toast, "toast.captain_armor_off");
    }

    if (advanceAction(dt, combat, playerPos, playerAlive, query, false)) return;

    moving_ = false;
    if (!playerAlive) {
        clip_ = "Idle_loop";
        clipOnce_ = false;
        return;
    }

    // 二阶段技能优先级：召唤 → 水环（环身 AoE，近战圈外）→ 直线冲刺 → 近战弧。
    if (phase2_ && d.summonEnabled && summonCooldown_ <= 0.0f && hasDormantSummon(actors)) {
        action_ = Action::SummonWindup;
        actionTime_ = 0.0f;
        clip_ = "Skill_Summon";
        clipOnce_ = true;
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
        return;
    }
    if (d.chargeEnabled && chargeCooldown_ <= 0.0f) {
        if (d.chargeStyle == "ring") {
            // 水环：玩家在近战圈外、环半径内时环身 AoE。
            if (dist > d.attackRange && dist <= d.ringRadius) {
                action_ = Action::ChargeWindup;
                actionTime_ = 0.0f;
                actionDir_ = dirTo(pos, playerPos);
                clip_ = d.chargeClip;
                clipOnce_ = true;
                actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
                return;
            }
        } else if (dist > d.attackRange && dist <= d.chargeTriggerDist) {
            action_ = Action::ChargeWindup;
            actionTime_ = 0.0f;
            wallStun_ = false;
            actionDir_ = dirTo(pos, playerPos);
            clip_ = d.chargeClip;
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
    }
    if (dist <= d.attackRange && attackCooldown_ <= 0.0f) {
        action_ = Action::AttackWindup;
        actionTime_ = 0.0f;
        actionHitDone_ = false;
        clip_ = d.meleeClip;
        clipOnce_ = true;
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
        return;
    }

    const float speedMul = std::max(0.0f, actors.speedMultiplier(idx));
    const float speed = d.moveSpeed * speedMul;
    if (dist > d.attackRange * 0.85f && speed > 0.0f) {
        const float step = std::min(speed * dt, dist - d.attackRange * 0.8f);
        if (step > 1.0e-5f) {
            const glm::vec3 dir = dirTo(pos, playerPos);
            glm::vec3 next;
            if (slideMoveToward(pos, playerPos, step, false, query, cfg_.actorIndex, dt, blockedTime_,
                                detourSide_, detourTime_, next)) {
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

// ---------------------------------------------------------------------------
// 守护者（Millstone / Sludge 共用：破 N 个护盾点 → 输出窗口 → 二轮 → Liberate）
// ---------------------------------------------------------------------------

void BossRuntime::openGuardianWindow(CombatRuntime& combat)
{
    pendingWindow_ = false;
    windowTime_ = cfg_.def.windowDuration;
    windowAttackTimer_ = 0.0f;
    phase_ = (phase_ == BossPhase::Phase2) ? BossPhase::Window2 : BossPhase::Window;
    combat.setDamageGate(cfg_.def.windowDamageCap);
    BossEvent ev;
    ev.type = BossEvent::Type::WindowStart;
    ev.value = cfg_.def.windowDuration;
    events_.push_back(std::move(ev));
    clip_ = "Idle_loop";
    clipOnce_ = false;
    moving_ = false;
    action_ = Action::None;
}

void BossRuntime::enterGuardianPhase2(CombatRuntime& combat)
{
    phase2_ = true;
    phase_ = BossPhase::Phase2;
    windowAttackTimer_ = 0.0f;
    resetShieldPoints();
    attackCooldown_ = 0.0f;
    chargeCooldown_ = 0.0f;
    slamCooldown_ = 0.0f;
    extinguishCooldown_ = cfg_.def.extinguishEnabled ? cfg_.def.extinguishCooldown : 0.0f;
    action_ = Action::None;
    combat.setDamageGate(0.0f);
    BossEvent reset;
    reset.type = BossEvent::Type::RootReset;
    events_.push_back(std::move(reset));
    // 二轮召唤（数量数据外置：磨盘 2 / 泥沼怪 2；未配置 summon 块则不召唤）。
    if (cfg_.def.summonEnabled) activateSummons(combat, cfg_.def.summonCount);
}

void BossRuntime::tickGuardian(float dt, CombatRuntime& combat, const glm::vec3& playerPos,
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
    slamCooldown_ = std::max(0.0f, slamCooldown_ - dt);
    extinguishCooldown_ = std::max(0.0f, extinguishCooldown_ - dt);

    // 护盾点 exposure 未命中衰减（rootExposureDecay / s）。
    rootEventHold_ = std::max(0.0f, rootEventHold_ - dt);
    if (rootEventHold_ <= 0.0f && rootExposure_ > 0.0f) {
        rootExposure_ = std::max(0.0f, rootExposure_ - d.rootExposureDecay * dt);
    }
    // 护盾点未全破（非 enrage）：无敌（伤害门 0）。
    if (!enrage_) combat.setDamageGate(0.0f);

    // 全破 → 打开输出窗口。
    if (pendingWindow_) openGuardianWindow(combat);
    if (windowOpen()) return;

    if (advanceAction(dt, combat, playerPos, playerAlive, query, true)) return;

    moving_ = false;
    if (!playerAlive) {
        clip_ = "Idle_loop";
        clipOnce_ = false;
        return;
    }

    // 二阶段灯座守护者（AshGuard）：只要还有已点亮灯座且冷却结束，就优先挥黑雾熄灭一盏。
    if (phase2_ && d.extinguishEnabled && !enrage_ && extinguishCooldown_ <= 0.0f &&
        !pendingWindow_ && !windowOpen()) {
        bool anyLit = false;
        for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i)
            if (rootsBroken_[i]) anyLit = true;
        if (anyLit) {
            action_ = Action::ExtinguishWindup;
            actionTime_ = 0.0f;
            clip_ = d.extinguishClip;
            clipOnce_ = true;
            actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
            return;
        }
    }
    // 二轮：近身砸地 AoE（磨盘 Attack_Slam；跃砸型守护者由 leap 落地 AoE 覆盖，不再触发）。
    if (phase2_ && d.slamEnabled && !d.rollAoE && slamCooldown_ <= 0.0f && dist <= d.slamRadius) {
        action_ = Action::SlamWindup;
        actionTime_ = 0.0f;
        clip_ = "Attack_Slam";
        clipOnce_ = true;
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
        return;
    }
    // 二轮：位移（Roll / Leap，前摇缩短；leap 落地附带淤泥池 AoE）。
    if (phase2_ && d.chargeEnabled && chargeCooldown_ <= 0.0f && dist > d.attackRange &&
        dist <= d.chargeTriggerDist) {
        action_ = Action::ChargeWindup;
        actionTime_ = 0.0f;
        wallStun_ = false;
        actionDir_ = dirTo(pos, playerPos);
        clip_ = d.rollClip;
        clipOnce_ = true;
        actors.setPose(idx, pos, std::atan2(actionDir_.x, -actionDir_.y));
        BossEvent tele;
        tele.type = BossEvent::Type::ChargeTelegraph;
        tele.pos = pos;
        tele.dir = actionDir_;
        tele.value = d.rollSpeed * d.rollDuration;
        events_.push_back(std::move(tele));
        return;
    }
    // 近战弧
    if (dist <= d.attackRange && attackCooldown_ <= 0.0f) {
        action_ = Action::AttackWindup;
        actionTime_ = 0.0f;
        actionHitDone_ = false;
        clip_ = d.meleeClip;
        clipOnce_ = true;
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
        return;
    }

    // 缓慢逼近（B2：带滑动 / 绕行；B4：不进入无地面区域）
    const float speedMul = std::max(0.0f, actors.speedMultiplier(idx));
    const float speed = d.moveSpeed * speedMul;
    if (dist > d.attackRange * 0.85f && speed > 0.0f) {
        const float step = std::min(speed * dt, dist - d.attackRange * 0.8f);
        if (step > 1.0e-5f) {
            const glm::vec3 dir = dirTo(pos, playerPos);
            glm::vec3 next;
            if (slideMoveToward(pos, playerPos, step, false, query, cfg_.actorIndex, dt, blockedTime_,
                                detourSide_, detourTime_, next)) {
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

void BossRuntime::tickGuardianWindow(float dt, CombatRuntime& combat, const glm::vec3& playerPos,
                                     bool playerAlive)
{
    moving_ = false;
    clip_ = "Idle_loop";
    clipOnce_ = false;
    windowTime_ = std::max(0.0f, windowTime_ - dt);
    // B7：窗口期保留低频反击（每 4s 一次小范围砸地，给免费输出期一点压力）。
    if (windowTime_ > 0.0f) {
        windowAttackTimer_ += dt;
        if (windowAttackTimer_ >= 4.0f) {
            windowAttackTimer_ = 0.0f;
            const int idx = cfg_.actorIndex;
            if (playerAlive && idx >= 0 && idx < combat.actors().count() && combat.actors().alive(idx)) {
                const glm::vec3 bp = combat.actors().spawn(idx).pos;
                if (horizDist(bp, playerPos) <= cfg_.def.slamRadius) {
                    combat.tryEnemyHitPlayer(cfg_.def.slamDamageHalf, dirTo(bp, playerPos), 0.0f);
                }
                BossEvent ev;
                ev.type = BossEvent::Type::RingBurst;
                ev.pos = bp;
                ev.value = cfg_.def.slamRadius;
                events_.push_back(std::move(ev));
            }
        }
        return;
    }
    if (phase_ == BossPhase::Window) {
        enterGuardianPhase2(combat);
    } else {
        // 二轮窗口也结束仍未击败：狂怒，移除伤害门（可正常击杀）。
        // 保留已破护盾点（rootsBroken_）：否则模型壳/根须与发光点会重新出现却已无法再破。
        enrage_ = true;
        combat.setDamageGate(-1.0f);
        phase_ = BossPhase::Phase2;
        rootIndex_ = 0;
        rootExposure_ = 0.0f;
        rootEventHold_ = 0.0f;
    }
}

} // namespace game
