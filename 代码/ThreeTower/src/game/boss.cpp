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

glm::vec3 rotateHoriz(const glm::vec3& dir, float deg)
{
    const float rad = deg * (kPi / 180.0f);
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    const float x = dir.x * c - dir.y * s;
    const float y = dir.x * s + dir.y * c;
    const float len = std::sqrt(x * x + y * y);
    if (len < 1.0e-6f) return glm::vec3(0.0f, -1.0f, 0.0f);
    return glm::vec3(x / len, y / len, 0.0f);
}

float segmentPointDistXY(const glm::vec3& a, const glm::vec3& b, const glm::vec3& p)
{
    const float abx = b.x - a.x;
    const float aby = b.y - a.y;
    const float len2 = abx * abx + aby * aby;
    float t = 0.0f;
    if (len2 > 1.0e-8f) t = std::clamp(((p.x - a.x) * abx + (p.y - a.y) * aby) / len2, 0.0f, 1.0f);
    const float cx = a.x + abx * t;
    const float cy = a.y + aby * t;
    const float dx = p.x - cx;
    const float dy = p.y - cy;
    return std::sqrt(dx * dx + dy * dy);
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
    actionDir_ = glm::vec3(0.0f, -1.0f, 0.0f);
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
    lastShieldProgressDt_ = 0.0f;
    lockedActionYaw_ = 0.0f;
    enrage_ = false;
    liberateTime_ = 0.0f;
    liberateCinematicStarted_ = false;

    windFieldCenters_.clear();
    windFieldRadius_ = 0.0f;
    chargeDeflected_ = false;
    chargeDurationOverride_ = 0.0f;
    leapStartPos_ = config.home;
    leapLandingPos_ = config.home;
    lastKnownPos_ = config.home;
    actionDurationOverride_ = 0.0f;

    tripleBoltTimer_ = 2.0f;
    boltShotsRemaining_ = 0;
    boltShotGapTimer_ = 0.0f;
    fireBreathTimer_ = 0.0f;
    fireRingSuppressTimer_ = 0.0f;
    fireBreathSuppressTimer_ = 0.0f;
    meteorTimer_ = config.def.meteorInterval > 0.0f ? config.def.meteorInterval : 7.0f;
    for (MeteorSlot& m : meteors_) m = MeteorSlot{};
}

void BossRuntime::resetShieldPoints()
{
    rootIndex_ = 0;
    rootExposure_ = 0.0f;
    rootEventHold_ = 0.0f;
    for (bool& b : rootsBroken_) b = false;
    for (float& e : lampExposure_) e = 0.0f;
    ashExtinguishPending_ = false;
    ashExtinguishTimer_ = 0.0f;
    lastLitLampIndex_ = -1;
    extinguishTargetIndex_ = -1;
    pendingRings_ = 0;
    pendingRingTimer_ = 0.0f;
    chargeRecoverExtra_ = 0.0f;
    const BossDef& d = cfg_.def;
    mudPoolTimer_ = (phase2_ && d.mudSlingCooldownPhase2 > 0.0f) ? d.mudSlingCooldownPhase2
                                                                  : d.mudSlingCooldown;

    for (float& v : lampLitAge_) v = 0.0f;
    for (float& v : lampGrace_) v = 0.0f;
    for (float& v : lampSinceGain_) v = 0.0f;
    holdTime_ = 0.0f;
    ashPhase1Timer_ = d.lampRules.phase1ExtinguishCooldown > 0.0f ? d.lampRules.phase1ExtinguishCooldown : 8.0f;
    ashCycleTimer_ = d.lampRules.phase2ExtinguishInterval > 0.0f ? d.lampRules.phase2ExtinguishInterval : 4.5f;
    extinguishWindupDuration_ = d.lampRules.extinguishWindupSeconds > 0.0f
                                    ? d.lampRules.extinguishWindupSeconds : 1.4f;
    windCoverAccum_ = 0.0f;
    waterToastCooldown_ = 0.0f;
    nextLampRotate_ = 0;
    shieldStallTimer_ = 0.0f;
    actionDurationOverride_ = 0.0f;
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
    actionDir_ = glm::vec3(0.0f, -1.0f, 0.0f);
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
    lastShieldProgressDt_ = 0.0f;
    lockedActionYaw_ = 0.0f;
    enrage_ = false;
    liberateTime_ = 0.0f;
    liberateCinematicStarted_ = false;

    windFieldCenters_.clear();
    windFieldRadius_ = 0.0f;
    chargeDeflected_ = false;
    chargeDurationOverride_ = 0.0f;
    leapStartPos_ = cfg_.home;
    leapLandingPos_ = cfg_.home;
    lastKnownPos_ = cfg_.home;
    actionDurationOverride_ = 0.0f;

    tripleBoltTimer_ = 2.0f;
    boltShotsRemaining_ = 0;
    boltShotGapTimer_ = 0.0f;
    fireBreathTimer_ = 0.0f;
    fireRingSuppressTimer_ = 0.0f;
    fireBreathSuppressTimer_ = 0.0f;
    meteorTimer_ = cfg_.def.meteorInterval > 0.0f ? cfg_.def.meteorInterval : 7.0f;
    for (MeteorSlot& m : meteors_) m = MeteorSlot{};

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
    onShieldProgress(rootIndex, dt, 1);
}

void BossRuntime::onShieldProgress(int rootIndex, float dt, int /*sourceKind*/)
{
    lastShieldProgressDt_ = (dt > 0.0f) ? dt : 0.0f;
    if (!(dt > 0.0f)) return;
    if (!configured() || !guardian() || defeated_ || pendingWindow_) return;
    if (cfg_.def.templateType == "ashguard") {
        // §8.4：灰烬守卫护盾进度统一走点灯—守灯规则（兼容仍调用旧接口的强化火反应）。
        onLampFieldProgress(rootIndex, Element::Fire, dt);
        return;
    }
    if (!shieldWashing() || enrage_) return;
    if (rootIndex < 0 || rootIndex >= shieldCount_ || rootIndex >= kMaxShieldPoints) return;
    if (rootsBroken_[rootIndex]) return;

    const BossDef& d = cfg_.def;
    const bool anyOrder = (d.templateType == "sludge");
    if (!anyOrder && rootIndex != rootIndex_) return;   // 老磨盘 3 根须依次破

    const float grace = d.exposureGraceSeconds > 0.0f ? d.exposureGraceSeconds : 0.4f;
    if (anyOrder) {
        lampExposure_[rootIndex] += dt;
        lampSinceGain_[rootIndex] = 0.0f;
        rootExposure_ = lampExposure_[rootIndex];
    } else {
        rootExposure_ += dt;
    }
    rootEventHold_ = grace;
    shieldStallTimer_ = 0.0f;

    const float curExp = anyOrder ? lampExposure_[rootIndex] : rootExposure_;
    if (curExp + 1.0e-4f >= d.rootExposureNeeded) {
        rootsBroken_[rootIndex] = true;
        lampExposure_[rootIndex] = 0.0f;
        lastLitLampIndex_ = rootIndex;
        BossEvent ev;
        ev.type = BossEvent::Type::RootBroken;
        ev.index = rootIndex;
        if (rootIndex < static_cast<int>(cfg_.shieldPositions.size()))
            ev.pos = cfg_.shieldPositions[static_cast<size_t>(rootIndex)];
        events_.push_back(ev);
        int nextUnlit = 0;
        while (nextUnlit < shieldCount_ && rootsBroken_[nextUnlit]) ++nextUnlit;
        rootIndex_ = nextUnlit;
        rootExposure_ = (anyOrder && nextUnlit < shieldCount_) ? lampExposure_[nextUnlit] : 0.0f;
        rootEventHold_ = 0.0f;
        if (allRootsBroken()) {
            pendingWindow_ = true;
            shieldStallTimer_ = 0.0f;
        }
    }
}

void BossRuntime::onLampBasicHit(int lampIndex, Element element)
{
    if (!configured() || !guardian() || cfg_.def.templateType != "ashguard" || defeated_) return;
    if (!shieldWashing() || enrage_ || pendingWindow_ || windowOpen()) return;
    if (lampIndex < 0 || lampIndex >= shieldCount_ || lampIndex >= kMaxShieldPoints) return;
    const LampRulesDef& L = cfg_.def.lampRules;
    if (element == Element::Water) {
        douseLampByWater(lampIndex);
        return;
    }
    if (element != Element::Fire) return;
    if (rootsBroken_[lampIndex]) return;   // 已亮灯只补焰，不叠加进度
    lampExposure_[lampIndex] = std::min(L.progressNeededSeconds,
                                        lampExposure_[lampIndex] + L.basicFireProgressSeconds);
    lampSinceGain_[lampIndex] = 0.0f;
    shieldStallTimer_ = 0.0f;
    checkLampLit(lampIndex);
}

void BossRuntime::onLampFieldProgress(int lampIndex, Element fieldElement, float dt)
{
    if (!configured() || !guardian() || cfg_.def.templateType != "ashguard" || defeated_) return;
    if (!shieldWashing() || enrage_ || pendingWindow_ || windowOpen()) return;
    if (lampIndex < 0 || lampIndex >= shieldCount_ || lampIndex >= kMaxShieldPoints) return;
    const LampRulesDef& L = cfg_.def.lampRules;
    if (fieldElement == Element::Water) {
        douseLampByWater(lampIndex);
        return;
    }
    if (fieldElement != Element::Fire || !(dt > 0.0f)) return;   // Wind 场对灯本身无作用
    if (rootsBroken_[lampIndex]) return;
    lampExposure_[lampIndex] = std::min(L.progressNeededSeconds, lampExposure_[lampIndex] + dt);
    lampSinceGain_[lampIndex] = 0.0f;
    shieldStallTimer_ = 0.0f;
    checkLampLit(lampIndex);
}

void BossRuntime::douseLampByWater(int lampIndex)
{
    if (lampIndex < 0 || lampIndex >= shieldCount_ || lampIndex >= kMaxShieldPoints) return;
    if (!rootsBroken_[lampIndex] && lampExposure_[lampIndex] <= 0.01f) return;
    rootsBroken_[lampIndex] = false;
    lampExposure_[lampIndex] = 0.0f;
    lampLitAge_[lampIndex] = 0.0f;
    lampGrace_[lampIndex] = 0.0f;
    lampSinceGain_[lampIndex] = 0.0f;

    int nextUnlit = 0;
    while (nextUnlit < shieldCount_ && rootsBroken_[nextUnlit]) ++nextUnlit;
    rootIndex_ = nextUnlit;
    rootExposure_ = 0.0f;

    BossEvent ev;
    ev.type = BossEvent::Type::ExtinguishLamp;
    ev.index = lampIndex;
    if (lampIndex < static_cast<int>(cfg_.shieldPositions.size()))
        ev.pos = cfg_.shieldPositions[static_cast<size_t>(lampIndex)];
    events_.push_back(std::move(ev));

    if (waterToastCooldown_ <= 0.0f) {
        emit(BossEvent::Type::Toast, "toast.lamp_doused");
        waterToastCooldown_ = 4.0f;
    }
    // holdTime_ 不在此处清零，由 tickAshLamps 按 litCount 以 0.5/s 缓慢回落。
}

void BossRuntime::checkLampLit(int lampIndex)
{
    if (lampIndex < 0 || lampIndex >= shieldCount_ || lampIndex >= kMaxShieldPoints) return;
    const LampRulesDef& L = cfg_.def.lampRules;
    if (rootsBroken_[lampIndex]) return;
    if (lampExposure_[lampIndex] + 1.0e-4f < L.progressNeededSeconds) return;

    rootsBroken_[lampIndex] = true;
    lampExposure_[lampIndex] = L.progressNeededSeconds;
    lampLitAge_[lampIndex] = 0.0f;
    lampGrace_[lampIndex] = L.newLitGraceSeconds;
    lampSinceGain_[lampIndex] = 0.0f;
    lastLitLampIndex_ = lampIndex;
    shieldStallTimer_ = 0.0f;

    int nextUnlit = 0;
    while (nextUnlit < shieldCount_ && rootsBroken_[nextUnlit]) ++nextUnlit;
    rootIndex_ = nextUnlit;
    rootExposure_ = nextUnlit < shieldCount_ ? lampExposure_[nextUnlit] : 0.0f;

    BossEvent ev;
    ev.type = BossEvent::Type::RootBroken;
    ev.index = lampIndex;
    if (lampIndex < static_cast<int>(cfg_.shieldPositions.size()))
        ev.pos = cfg_.shieldPositions[static_cast<size_t>(lampIndex)];
    events_.push_back(std::move(ev));

    // 一阶段 2 灯即破盾（不等 4 盏全亮）；本 tick 尾部或下一 tick openGuardianWindow 开窗。
    if (!phase2_ && litShieldCount() >= L.phase1LitGoal) pendingWindow_ = true;
}

void BossRuntime::startExtinguishWindup(int targetLamp, float windupSeconds)
{
    if (targetLamp < 0 || targetLamp >= shieldCount_ || targetLamp >= kMaxShieldPoints) return;
    action_ = Action::ExtinguishWindup;
    actionTime_ = 0.0f;
    actionHitDone_ = false;
    extinguishTargetIndex_ = targetLamp;
    extinguishWindupDuration_ = windupSeconds > 0.05f ? windupSeconds : 1.2f;
    windCoverAccum_ = 0.0f;
    ashExtinguishPending_ = true;
    actionDurationOverride_ = 0.0f;
    moving_ = false;

    glm::vec3 lampPos = cfg_.home;
    if (targetLamp < static_cast<int>(cfg_.shieldPositions.size()))
        lampPos = cfg_.shieldPositions[static_cast<size_t>(targetLamp)];
    lockedActionYaw_ = yawToward(lastKnownPos_, lampPos, lockedActionYaw_);
    clip_ = cfg_.def.extinguishClip;
    clipOnce_ = true;

    BossEvent ev;
    ev.type = BossEvent::Type::LampExtinguishWindup;
    ev.index = targetLamp;
    ev.pos = lampPos;
    ev.duration = extinguishWindupDuration_;
    events_.push_back(std::move(ev));

    const LampRulesDef& L = cfg_.def.lampRules;
    ashPhase1Timer_ = L.phase1ExtinguishCooldown > 0.0f ? L.phase1ExtinguishCooldown : 8.0f;
    ashCycleTimer_ = L.phase2ExtinguishInterval > 0.0f ? L.phase2ExtinguishInterval : 4.5f;
}

void BossRuntime::interruptExtinguish()
{
    if (action_ != Action::ExtinguishWindup) return;
    action_ = Action::ExtinguishRecover;
    actionTime_ = 0.0f;
    actionDurationOverride_ = 1.2f;   // 风吹散黑雾后的 1.2s 硬直
    extinguishTargetIndex_ = -1;
    ashExtinguishPending_ = false;
    windCoverAccum_ = 0.0f;
    moving_ = false;
    clip_ = "Hurt";
    clipOnce_ = true;

    const LampRulesDef& L = cfg_.def.lampRules;
    ashPhase1Timer_ = L.phase1ExtinguishCooldown > 0.0f ? L.phase1ExtinguishCooldown : 8.0f;
    ashCycleTimer_ = L.phase2ExtinguishInterval > 0.0f ? L.phase2ExtinguishInterval : 4.5f;

    BossEvent ev;
    ev.type = BossEvent::Type::LampInterrupted;
    ev.pos = lastKnownPos_;
    events_.push_back(std::move(ev));
}

void BossRuntime::onBossElementalHit(Element element, CastTier tier, float windFieldDt)
{
    if (action_ != Action::ExtinguishWindup) {
        windCoverAccum_ = 0.0f;
        return;
    }
    if (element != Element::Wind) return;
    const LampRulesDef& L = cfg_.def.lampRules;
    if (windFieldDt > 0.0f) {
        windCoverAccum_ += windFieldDt;
        if (windCoverAccum_ + 1.0e-4f >= L.windInterruptMinFieldSeconds) interruptExtinguish();
        return;
    }
    if (tier == CastTier::Basic) interruptExtinguish();
}

void BossRuntime::setWindFieldInfluence(const std::vector<glm::vec3>& centers, float radius)
{
    windFieldCenters_ = centers;
    windFieldRadius_ = radius;
}

LampStatus BossRuntime::lampStatus() const
{
    LampStatus s;
    const LampRulesDef& L = cfg_.def.lampRules;
    s.litCount = litShieldCount();
    s.requiredLit = phase2_ ? L.phase2RequiredLit : L.phase1LitGoal;
    s.holdTime = holdTime_;
    s.holdGoal = L.phase2HoldSeconds;
    for (int i = 0; i < kMaxShieldPoints; ++i) {
        s.lampProgress[i] = lampExposure_[i];
        s.lampLit[i] = (i < shieldCount_) && rootsBroken_[i];
        s.lampGrace[i] = lampGrace_[i];
    }
    s.extinguishTargetLamp = (action_ == Action::ExtinguishWindup) ? extinguishTargetIndex_ : -1;
    s.extinguishRemaining = s.extinguishTargetLamp >= 0
                                ? std::max(0.0f, extinguishWindupDuration_ - actionTime_) : 0.0f;
    s.extinguishTotal = extinguishWindupDuration_;
    s.holdPhase = phase2_;
    return s;
}

bool BossRuntime::wallStunned() const
{
    return wallStun_;
}

BossTelegraph BossRuntime::currentTelegraph() const
{
    BossTelegraph t;
    const BossDef& d = cfg_.def;
    const glm::vec3 pos = lastKnownPos_;
    const float yaw = std::atan2(actionDir_.x, -actionDir_.y);

    switch (action_) {
        case Action::AttackWindup:
            t.active = true;
            t.kind = "melee_arc";
            t.center = pos;
            t.yaw = yaw;
            t.arcDeg = d.attackArcDeg;
            t.radius = d.attackRange;
            t.total = d.attackWindup;
            t.remaining = std::max(0.0f, d.attackWindup - actionTime_);
            break;
        case Action::ChargeWindup: {
            const float windup = guardian() ? d.rollWindup : d.chargeWindup;
            const float speed = activeChargeSpeed(d, guardian());
            const float dur = activeChargeDuration(d, guardian());
            if (guardian() && d.rollAoE) {
                t.active = true;
                t.kind = "slam_circle";
                t.center = leapLandingPos_;
                t.radius = d.slamRadius;
                t.total = windup + dur;
                t.remaining = std::max(0.0f, t.total - actionTime_);
            } else if (!guardian() && (d.chargeStyle == "ring_wave" || d.chargeStyle == "fire_ring" ||
                                       d.chargeStyle == "ring")) {
                t.active = true;
                t.kind = "slam_circle";
                t.center = pos;
                t.radius = (d.chargeStyle == "ring_wave")
                               ? d.ringWaveMaxRadius
                               : (phase2_ ? d.ringWaveMaxRadius : d.ringRadius);
                t.total = windup;
                t.remaining = std::max(0.0f, windup - actionTime_);
            } else {
                t.active = true;
                t.kind = "charge_line";
                t.center = pos;
                t.yaw = yaw;
                t.length = speed * dur;
                t.width = d.chargeHitRadius * 2.0f;
                t.total = windup;
                t.remaining = std::max(0.0f, windup - actionTime_);
            }
            break;
        }
        case Action::ChargeDash:
            if (guardian() && d.rollAoE) {
                const float windup = d.rollWindup;
                const float dur = activeChargeDuration(d, true);
                t.active = true;
                t.kind = "slam_circle";
                t.center = leapLandingPos_;
                t.radius = d.slamRadius;
                t.total = windup + dur;
                t.remaining = std::max(0.0f, dur - actionTime_);
            }
            break;
        case Action::SlamWindup:
            t.active = true;
            t.kind = "slam_circle";
            t.center = pos;
            t.yaw = lockedActionYaw_;
            t.radius = (cfg_.def.templateType == "millstone") ? d.ringWaveMaxRadius : d.slamRadius;
            t.total = d.slamWindup;
            t.remaining = std::max(0.0f, d.slamWindup - actionTime_);
            break;
        case Action::ExtinguishWindup:
            t.active = true;
            t.kind = "extinguish_beam";
            t.center = pos;
            t.targetPos = (extinguishTargetIndex_ >= 0 &&
                           extinguishTargetIndex_ < static_cast<int>(cfg_.shieldPositions.size()))
                              ? cfg_.shieldPositions[static_cast<size_t>(extinguishTargetIndex_)]
                              : pos;
            t.total = extinguishWindupDuration_;
            t.remaining = std::max(0.0f, extinguishWindupDuration_ - actionTime_);
            break;
        case Action::SpinWindup: {
            const float dur = d.phase2SpinDelay > 0.0f ? d.phase2SpinDelay : 0.5f;
            t.active = true;
            t.kind = "slam_circle";
            t.center = pos;
            t.radius = d.phase2SpinRadius;
            t.total = dur;
            t.remaining = std::max(0.0f, dur - actionTime_);
            break;
        }
        case Action::BreathWindup: {
            const float windup = d.fireBreathWindup > 0.0f ? d.fireBreathWindup : 0.9f;
            t.active = true;
            t.kind = "breath_cone";
            t.center = pos;
            t.yaw = yaw;
            t.radius = d.fireBreathRange;
            t.arcDeg = d.fireBreathArcDeg;
            t.total = windup;
            t.remaining = std::max(0.0f, windup - actionTime_);
            break;
        }
        default:
            break;
    }
    return t;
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
    wallStun_ = false;
    BossEvent def;
    def.type = BossEvent::Type::Defeat;
    def.text = !cfg_.def.defeatCaptain.empty() ? cfg_.def.defeatCaptain : cfg_.def.defeatFlag;
    events_.push_back(std::move(def));
    if (guardian()) {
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

float BossRuntime::activeChargeSpeed(const BossDef& d, bool isGuardian) const
{
    return isGuardian ? ((phase2_ && d.rollSpeedPhase2 > 0.0f) ? d.rollSpeedPhase2 : d.rollSpeed)
                      : d.chargeSpeed;
}

float BossRuntime::activeChargeDuration(const BossDef& d, bool isGuardian) const
{
    const float base = isGuardian ? d.rollDuration : d.chargeDuration;
    return chargeDurationOverride_ > 0.0f ? chargeDurationOverride_ : base;
}

int BossRuntime::captainVariantIndex() const
{
    if (cfg_.def.fortressIndex >= 0) return cfg_.def.fortressIndex;
    if (cfg_.def.chargeStyle == "ring_wave") return 1;
    if (cfg_.def.chargeStyle == "fire_ring") return 2;
    return 0;
}

bool BossRuntime::tryWindDeflectCharge(const glm::vec3& pos, float segmentLength, float deflectDeg)
{
    if (chargeDeflected_ || windFieldRadius_ <= 0.0f || windFieldCenters_.empty() || deflectDeg <= 0.0f)
        return false;
    const glm::vec3 end(pos.x + actionDir_.x * segmentLength, pos.y + actionDir_.y * segmentLength, pos.z);
    const float limit = windFieldRadius_ + 1.0f;
    for (const glm::vec3& c : windFieldCenters_) {
        // 只用水平距离：风场 center.z 可能与 Boss 所在地面存在高差。
        if (segmentPointDistXY(pos, end, c) < limit) {
            actionDir_ = rotateHoriz(actionDir_, deflectDeg);
            chargeDeflected_ = true;
            if (guardian() && cfg_.def.templateType == "millstone") {
                chargeDurationOverride_ = std::min(cfg_.def.rollDuration, 0.5f);
            }
            BossEvent tele;
            tele.type = BossEvent::Type::ChargeTelegraph;
            tele.pos = pos;
            tele.dir = actionDir_;
            tele.value = activeChargeSpeed(cfg_.def, guardian()) * activeChargeDuration(cfg_.def, guardian());
            events_.push_back(std::move(tele));
            return true;
        }
    }
    return false;
}

void BossRuntime::tick(float dt, CombatRuntime& combat, const glm::vec3& playerPos, bool playerAlive,
                       const AiQuery& query)
{
    events_.clear();
    if (!configured() || !(dt > 0.0f)) return;
    if (defeated_) {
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
        enterDefeated();
        return;
    }
    lastKnownPos_ = actors.spawn(cfg_.actorIndex).pos;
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

    actors.setInvulnerable(cfg_.actorIndex,
                           phase_ == BossPhase::Dormant || phase_ == BossPhase::Intro);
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
                                bool playerAlive, const AiQuery& query, bool isGuardian)
{
    if (action_ == Action::None) return false;
    const BossDef& d = cfg_.def;
    ActorRuntime& actors = combat.actors();
    const int idx = cfg_.actorIndex;
    const ActorSpawn& sp = actors.spawn(idx);
    const glm::vec3 pos = sp.pos;
    const float dist = horizDist(pos, playerPos);

    actionTime_ += dt;
    const float chargeWindup = isGuardian ? d.rollWindup : d.chargeWindup;
    const float chargeSpeed = activeChargeSpeed(d, isGuardian);
    const float chargeDuration = activeChargeDuration(d, isGuardian);
    const std::string& chargeClip = isGuardian ? d.rollClip : d.chargeClip;

    switch (action_) {
        case Action::AttackWindup: {
            actors.setPose(idx, pos, std::atan2(actionDir_.x, -actionDir_.y));
            clip_ = d.meleeClip;
            clipOnce_ = true;
            if (actionTime_ >= d.attackWindup) {
                if (!actionHitDone_) {
                    actionHitDone_ = true;
                    const glm::vec3 facing = glm::length(glm::vec2(actionDir_.x, actionDir_.y)) > 1.0e-5f
                        ? actionDir_ : glm::vec3(std::sin(sp.yaw), -std::cos(sp.yaw), 0.0f);
                    if (playerAlive && meleeHitTest(pos, facing, playerPos, d.attackRange, d.attackArcDeg,
                                                    0.5f, 1.8f)) {
                        combat.tryEnemyHitPlayer(d.attackDamageHalf, facing, 0.0f);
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
            const bool straightDash = isGuardian
                                          ? !d.rollAoE
                                          : (d.chargeStyle != "ring" && d.chargeStyle != "ring_wave" &&
                                             d.chargeStyle != "fire_ring");
            if (straightDash && !chargeDeflected_ && d.chargeDeflectDeg > 0.0f) {
                tryWindDeflectCharge(pos, chargeSpeed * chargeDuration, d.chargeDeflectDeg);
            }
            actors.setPose(idx, pos, std::atan2(actionDir_.x, -actionDir_.y));
            clip_ = chargeClip;
            clipOnce_ = true;
            if (actionTime_ >= chargeWindup) {
                if (!isGuardian && (d.chargeStyle == "ring_wave" || d.chargeStyle == "fire_ring")) {
                    const bool waterWave = (d.chargeStyle == "ring_wave");
                    const float maxR = waterWave ? d.ringWaveMaxRadius
                                                 : (phase2_ ? d.ringWaveMaxRadius : d.ringRadius);
                    const float spd = d.ringWaveSpeed;
                    BossEvent e;
                    e.type = BossEvent::Type::RingWaveSpawn;
                    e.pos = pos;
                    e.value = maxR;
                    e.speed = spd;
                    e.damageHalf = d.chargeDamageHalf;
                    e.text = waterWave ? "water" : "fire";
                    events_.push_back(e);
                    emit(BossEvent::Type::RingBurst, "", -1);
                    events_.back().pos = pos;
                    events_.back().value = std::min(maxR, 3.2f);
                    const int totalRings = phase2_ ? std::max(1, d.ringCountPhase2) : 1;
                    pendingRings_ = totalRings - 1;
                    pendingRingTimer_ = d.ringIntervalSeconds;
                    pendingRingCenter_ = pos;
                    pendingRingMaxR_ = maxR;
                    pendingRingSpeed_ = spd;
                    pendingRingDamageHalf_ = d.chargeDamageHalf;
                    pendingRingText_ = e.text;
                    chargeRecoverExtra_ = static_cast<float>(pendingRings_) * d.ringIntervalSeconds;
                    if (!waterWave) fireBreathSuppressTimer_ = 1.0f;   // 火环后 1.0s 内不触发喷火
                    if (phase2_) {
                        BossEvent sz;
                        sz.type = BossEvent::Type::SurfaceZoneSpawn;
                        sz.pos = pos;
                        sz.text = waterWave ? "water" : "fire";
                        sz.value = d.zoneRadiusPhase2;
                        sz.duration = d.zoneDuration;
                        sz.speedMul = waterWave ? d.zoneSlowMul : 1.0f;
                        sz.damagePerSecond = waterWave ? 0.0f : d.zoneFireDamagePerSecond;
                        events_.push_back(std::move(sz));
                    }
                    action_ = Action::ChargeRecover;
                    actionTime_ = 0.0f;
                } else {
                    action_ = Action::ChargeDash;
                    actionTime_ = 0.0f;
                    dashTargetsHit_ = 0;
                    if (isGuardian && d.rollAoE) leapStartPos_ = pos;
                }
            }
            break;
        }
        case Action::ChargeDash: {
            clip_ = chargeClip;
            clipOnce_ = true;
            moving_ = true;
            if (isGuardian && d.rollAoE) {
                // 泥沼怪跃砸：固定抛物线从起跳点飞向锁定落点，途中不跟人、不擦碰即伤。
                const float dur = std::max(0.05f, activeChargeDuration(d, true));
                const float u = std::clamp(actionTime_ / dur, 0.0f, 1.0f);
                glm::vec3 next = leapStartPos_ + (leapLandingPos_ - leapStartPos_) * u;
                next.z = leapStartPos_.z + (leapLandingPos_.z - leapStartPos_.z) * u + 4.0f * 1.2f * u * (1.0f - u);
                if (actionTime_ < dur) {
                    actors.setPose(idx, next, std::atan2(actionDir_.x, -actionDir_.y));
                    break;
                }
                actors.setPose(idx, leapLandingPos_, std::atan2(actionDir_.x, -actionDir_.y));
                const glm::vec3 land = leapLandingPos_;
                if (playerAlive && horizDist(land, playerPos) <= d.slamRadius &&
                    std::fabs(playerPos.z - land.z) < 2.0f) {
                    combat.tryEnemyHitPlayer(d.slamDamageHalf, dirTo(land, playerPos), 0.0f);
                }
                emit(BossEvent::Type::LeapSplash, "", -1);
                events_.back().pos = land;
                events_.back().value = d.slamRadius;
                BossEvent mz;
                mz.type = BossEvent::Type::SurfaceZoneSpawn;
                mz.text = "mud";
                mz.pos = land;
                mz.value = d.zoneRadiusPhase2;
                mz.duration = d.zoneDuration;
                mz.speedMul = d.zoneSlowMul;
                mz.damagePerSecond = 0.0f;
                mz.armDelay = d.zoneArmDelay;
                events_.push_back(std::move(mz));
                action_ = Action::ChargeRecover;
                actionTime_ = 0.0f;
                moving_ = false;
                break;
            }

            const float step = chargeSpeed * dt;
            glm::vec3 next(pos.x + actionDir_.x * step, pos.y + actionDir_.y * step, pos.z);
            bool blocked = query.blocked && query.blocked(pos, next);
            if (!blocked && query.ground) {
                float gz = next.z;
                if (query.ground(next.x, next.y, gz)) next.z = gz;
                else blocked = true;
            }
            if (blocked) {
                wallStun_ = true;
                action_ = Action::ChargeRecover;
                actionTime_ = 0.0f;
                moving_ = false;
                if (isGuardian && chargeDeflected_ && shieldWashing()) {
                    onShieldProgress(rootIndex_, 0.6f, 3);
                    BossEvent rb;
                    rb.type = BossEvent::Type::RingBurst;
                    rb.pos = pos;
                    rb.value = 2.5f;
                    events_.push_back(std::move(rb));
                }
                break;
            }
            actors.setPose(idx, next, std::atan2(actionDir_.x, -actionDir_.y));
            if (dashTargetsHit_ == 0 && playerAlive && horizDist(next, playerPos) <= d.chargeHitRadius) {
                if (combat.tryEnemyHitPlayer(d.chargeDamageHalf, actionDir_, 0.0f)) dashTargetsHit_ = 1;
            }
            if (actionTime_ >= activeChargeDuration(d, isGuardian)) {
                moving_ = false;
                if (!isGuardian && phase2_ && captainVariantIndex() == 0 && !wallStun_ &&
                    playerAlive && horizDist(next, playerPos) <= d.phase2SpinRadius &&
                    std::fabs(playerPos.z - next.z) < 2.0f) {
                    action_ = Action::SpinWindup;
                    actionTime_ = 0.0f;
                    actionHitDone_ = false;
                    lockedActionYaw_ = std::atan2(actionDir_.x, -actionDir_.y);
                } else {
                    action_ = Action::ChargeRecover;
                    actionTime_ = 0.0f;
                }
            }
            break;
        }
        case Action::ChargeRecover: {
            clip_ = "Idle_loop";
            clipOnce_ = false;
            const float stunDur = d.wallStunSeconds > 0.0f ? d.wallStunSeconds : 1.2f;
            const float dur = wallStun_ ? stunDur : (0.4f + chargeRecoverExtra_);
            if (actionTime_ >= dur) {
                wallStun_ = false;
                action_ = Action::None;
                chargeRecoverExtra_ = 0.0f;
                chargeCooldown_ = (phase2_ && d.chargeCooldownPhase2 > 0.0f) ? d.chargeCooldownPhase2
                                                                            : d.chargeCooldown;
            }
            break;
        }
        case Action::SpinWindup: {
            clip_ = d.meleeClip;
            clipOnce_ = true;
            actors.setPose(idx, pos, lockedActionYaw_);
            const float dur = d.phase2SpinDelay > 0.0f ? d.phase2SpinDelay : 0.5f;
            if (actionTime_ >= dur) {
                if (!actionHitDone_) {
                    actionHitDone_ = true;
                    if (playerAlive && horizDist(pos, playerPos) <= d.phase2SpinRadius &&
                        std::fabs(playerPos.z - pos.z) < 2.0f) {
                        combat.tryEnemyHitPlayer(2.0f, dirTo(pos, playerPos), 0.0f);
                    }
                    BossEvent rb;
                    rb.type = BossEvent::Type::RingBurst;
                    rb.pos = pos;
                    rb.value = d.phase2SpinRadius;
                    events_.push_back(std::move(rb));
                }
                action_ = Action::ChargeRecover;
                actionTime_ = 0.0f;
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
            actors.setPose(idx, pos, lockedActionYaw_);
            if (actionTime_ >= d.slamWindup) {
                if (cfg_.def.templateType == "millstone") {
                    BossEvent wv;
                    wv.type = BossEvent::Type::RingWaveSpawn;
                    wv.pos = pos;
                    wv.value = d.ringWaveMaxRadius;
                    wv.speed = d.ringWaveSpeed;
                    wv.damageHalf = d.slamDamageHalf;
                    wv.text = "wind";
                    events_.push_back(std::move(wv));
                    emit(BossEvent::Type::RingBurst, "", -1);
                    events_.back().pos = pos;
                    events_.back().value = d.ringWaveMaxRadius * 0.5f;
                } else if (playerAlive && dist <= d.slamRadius) {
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
            actors.setPose(idx, pos, lockedActionYaw_);
            if (actionTime_ >= extinguishWindupDuration_) {
                // 只熄灭本次黑雾吸取选中的那一盏灯（未被风吹散反制才生效）。
                const int target = extinguishTargetIndex_;
                if (target >= 0 && target < shieldCount_ && target < kMaxShieldPoints &&
                    rootsBroken_[target]) {
                    rootsBroken_[target] = false;
                    lampExposure_[target] = 0.0f;
                    lampLitAge_[target] = 0.0f;
                    lampGrace_[target] = 0.0f;
                    lampSinceGain_[target] = 0.0f;
                    int nextUnlit = 0;
                    while (nextUnlit < shieldCount_ && rootsBroken_[nextUnlit]) ++nextUnlit;
                    rootIndex_ = nextUnlit;
                    rootExposure_ = 0.0f;

                    BossEvent ev;
                    ev.type = BossEvent::Type::ExtinguishLamp;
                    ev.index = target;
                    if (target < static_cast<int>(cfg_.shieldPositions.size()))
                        ev.pos = cfg_.shieldPositions[static_cast<size_t>(target)];
                    events_.push_back(std::move(ev));
                }
                extinguishTargetIndex_ = -1;
                ashExtinguishPending_ = false;
                windCoverAccum_ = 0.0f;
                const LampRulesDef& L = d.lampRules;
                ashPhase1Timer_ = L.phase1ExtinguishCooldown > 0.0f ? L.phase1ExtinguishCooldown : 8.0f;
                ashCycleTimer_ = L.phase2ExtinguishInterval > 0.0f ? L.phase2ExtinguishInterval : 4.5f;
                action_ = Action::ExtinguishRecover;
                actionTime_ = 0.0f;
                actionDurationOverride_ = 0.0f;
                clip_ = "Idle_loop";
                clipOnce_ = false;
                moving_ = false;
            }
            break;
        }
        case Action::ExtinguishRecover: {
            if (actionDurationOverride_ > 0.0f) {
                clip_ = "Hurt";
                clipOnce_ = true;
            } else {
                clip_ = "Idle_loop";
                clipOnce_ = false;
            }
            const float dur = actionDurationOverride_ > 0.0f
                                  ? actionDurationOverride_
                                  : (d.extinguishRecover > 0.0f ? d.extinguishRecover : 0.4f);
            if (actionTime_ >= dur) {
                action_ = Action::None;
                actionTime_ = 0.0f;
                actionDurationOverride_ = 0.0f;
            }
            break;
        }
        case Action::BreathWindup: {
            actors.setPose(idx, pos, std::atan2(actionDir_.x, -actionDir_.y));
            clip_ = d.meleeClip;
            clipOnce_ = true;
            const float windup = d.fireBreathWindup > 0.0f ? d.fireBreathWindup : 0.9f;
            if (actionTime_ >= windup) {
                if (playerAlive && meleeHitTest(pos, actionDir_, playerPos, d.fireBreathRange,
                                                d.fireBreathArcDeg, 0.0f, 2.0f)) {
                    combat.tryEnemyHitPlayer(2.0f, actionDir_, 0.0f);
                }
                BossEvent fb;
                fb.type = BossEvent::Type::FireBreath;
                fb.pos = pos;
                fb.dir = actionDir_;
                fb.value = d.fireBreathRange;
                fb.arcDeg = d.fireBreathArcDeg;
                fb.damageHalf = 0.0f;   // 纯火焰 VFX；伤害已在上方只判一次
                events_.push_back(std::move(fb));

                fireBreathTimer_ = d.fireBreathCooldown > 0.0f ? d.fireBreathCooldown : 5.0f;
                fireRingSuppressTimer_ = 1.5f;   // 喷火后 1.5s 内不触发火环
                action_ = Action::BreathRecover;
                actionTime_ = 0.0f;
            }
            break;
        }
        case Action::BreathRecover: {
            clip_ = "Idle_loop";
            clipOnce_ = false;
            if (actionTime_ >= 0.4f) {
                action_ = Action::None;
                actionTime_ = 0.0f;
            }
            break;
        }
        case Action::None:
            break;
    }
    return true;
}

// ---------------------------------------------------------------------------
// 队长（信使长 / 治水官 / 守夜长）
// ---------------------------------------------------------------------------

void BossRuntime::emitTripleBolt(CombatRuntime& combat, const glm::vec3& playerPos)
{
    const BossDef& d = cfg_.def;
    const glm::vec3 bossPos = combat.actors().spawn(cfg_.actorIndex).pos;
    const glm::vec3 origin = bossPos + glm::vec3(0.0f, 0.0f, 1.2f);
    BossEvent e;
    e.type = BossEvent::Type::TripleBolt;
    e.pos = origin;
    e.dir = dirTo(origin, playerPos);
    e.speed = d.tripleBoltSpeed > 0.0f ? d.tripleBoltSpeed : 11.0f;
    e.damageHalf = 1.0f;   // 0.5 心
    e.duration = 2.0f;
    events_.push_back(std::move(e));
}

void BossRuntime::tickNightwatchExtras(float dt, CombatRuntime& combat, const glm::vec3& playerPos,
                                       bool playerAlive, const AiQuery& query)
{
    const BossDef& d = cfg_.def;
    const int count = std::clamp(d.meteorCount, 1, 4);
    const float interval = d.meteorInterval > 0.0f ? d.meteorInterval : 7.0f;
    const float armDelay = d.meteorArmDelay > 0.0f ? d.meteorArmDelay : 1.2f;
    const float gap = std::max(0.0f, d.meteorGap);
    const float radius = d.meteorRadius > 0.0f ? d.meteorRadius : 2.2f;

    if (phase2_ && !enrage_ && playerAlive) {
        meteorTimer_ -= dt;
        if (meteorTimer_ <= 0.0f) {
            meteorTimer_ = interval;
            for (int k = 0; k < count; ++k) {
                meteors_[k].active = true;
                meteors_[k].locked = false;
                meteors_[k].lockDelay = static_cast<float>(k) * gap;
                meteors_[k].fuse = armDelay;
            }
        }
    }

    // 推进已调度 meteor 槽（即使玩家中途死亡也照常落地演出，只不结算玩家伤害）。
    for (int k = 0; k < 4; ++k) {
        MeteorSlot& m = meteors_[k];
        if (!m.active) continue;
        if (!m.locked) {
            m.lockDelay -= dt;
            if (m.lockDelay > 0.0f) continue;
            m.targetPos = playerPos;
            if (query.ground) {
                float gz = m.targetPos.z;
                if (query.ground(m.targetPos.x, m.targetPos.y, gz)) m.targetPos.z = gz;
            }
            m.locked = true;
            m.fuse = armDelay;
            BossEvent warn;
            warn.type = BossEvent::Type::MeteorWarn;
            warn.pos = m.targetPos;
            warn.value = radius;
            warn.duration = armDelay;
            events_.push_back(std::move(warn));
            // 锁点后本 tick 已推进过 lockDelay，不重复推进 fuse；下一 tick 起倒计时。
            continue;
        }
        m.fuse -= dt;
        if (m.fuse <= 0.0f) {
            m.active = false;
            m.locked = false;
            if (playerAlive && horizDist(playerPos, m.targetPos) <= radius &&
                std::fabs(playerPos.z - m.targetPos.z) < 2.0f) {
                combat.tryEnemyHitPlayer(2.0f, dirTo(m.targetPos, playerPos), 0.0f);
            }
            BossEvent impact;
            impact.type = BossEvent::Type::MeteorImpact;
            impact.pos = m.targetPos;
            impact.value = radius;
            impact.damageHalf = 0.0f;   // 伤害已在上方只判一次，事件纯落地 VFX
            events_.push_back(std::move(impact));

            BossEvent fz;
            fz.type = BossEvent::Type::SurfaceZoneSpawn;
            fz.text = "fire";
            fz.pos = m.targetPos;
            fz.value = std::min(2.0f, std::max(1.8f, d.zoneRadius));
            fz.duration = d.meteorZoneDuration > 0.0f ? d.meteorZoneDuration : 8.0f;
            fz.damagePerSecond = d.zoneFireDamagePerSecond;
            fz.speedMul = 1.0f;
            fz.armDelay = 0.0f;
            events_.push_back(std::move(fz));
        }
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
    const int variant = captainVariantIndex();

    attackCooldown_ = std::max(0.0f, attackCooldown_ - dt);
    chargeCooldown_ = std::max(0.0f, chargeCooldown_ - dt);
    summonCooldown_ = std::max(0.0f, summonCooldown_ - dt);
    fireBreathTimer_ = std::max(0.0f, fireBreathTimer_ - dt);
    fireRingSuppressTimer_ = std::max(0.0f, fireRingSuppressTimer_ - dt);
    fireBreathSuppressTimer_ = std::max(0.0f, fireBreathSuppressTimer_ - dt);

    // G6：多环连发剩余环波按间隔依次发出（持续执行，advanceAction 早退也不漏发）。
    if (pendingRings_ > 0) {
        pendingRingTimer_ -= dt;
        while (pendingRings_ > 0 && pendingRingTimer_ <= 1.0e-4f) {
            BossEvent e;
            e.type = BossEvent::Type::RingWaveSpawn;
            e.pos = pendingRingCenter_;
            e.value = pendingRingMaxR_;
            e.speed = pendingRingSpeed_;
            e.damageHalf = pendingRingDamageHalf_;
            e.text = pendingRingText_;
            events_.push_back(std::move(e));
            --pendingRings_;
            pendingRingTimer_ += d.ringIntervalSeconds;
        }
    }

    if (!phase2_ && hpFraction(combat) <= d.phaseThreshold) {
        phase2_ = true;
        phase_ = BossPhase::Phase2;
        attackCooldown_ = 0.0f;
        chargeCooldown_ = 0.0f;
        summonCooldown_ = 0.0f;
        tripleBoltTimer_ = 2.0f;
        boltShotsRemaining_ = 0;
        meteorTimer_ = d.meteorInterval > 0.0f ? d.meteorInterval : 7.0f;
        emit(BossEvent::Type::ArmorOff, cfg_.actorId);
        emit(BossEvent::Type::Toast, "toast.captain_armor_off");
    }

    // 治水官二阶段远距三连水弹：独立计时器，不打断 Boss 当前追击/出招动作。
    if (variant == 1 && phase2_) {
        const float gapSec = std::max(0.05f, d.tripleBoltInterval);
        if (boltShotsRemaining_ > 0) {
            boltShotGapTimer_ -= dt;
            while (boltShotsRemaining_ > 0 && boltShotGapTimer_ <= 1.0e-4f) {
                emitTripleBolt(combat, playerPos);
                --boltShotsRemaining_;
                boltShotGapTimer_ += gapSec;
            }
        } else if (!enrage_ && playerAlive) {
            tripleBoltTimer_ -= dt;
            if (tripleBoltTimer_ <= 0.0f) {
                boltShotsRemaining_ = std::max(1, d.tripleBoltCount);
                tripleBoltTimer_ = d.tripleBoltCooldown > 0.0f ? d.tripleBoltCooldown : 7.0f;
                emitTripleBolt(combat, playerPos);   // 冷却到点立即射出第 1 发
                --boltShotsRemaining_;
                boltShotGapTimer_ = gapSec;
            }
        }
    }

    // 守夜长二阶段落火点名：3 个槽各自延迟锁点，锁点后 1.2s 落地。
    if (variant == 2) tickNightwatchExtras(dt, combat, playerPos, playerAlive, query);

    if (advanceAction(dt, combat, playerPos, playerAlive, query, false)) return;

    moving_ = false;
    if (!playerAlive) {
        clip_ = "Idle_loop";
        clipOnce_ = false;
        return;
    }

    // 二阶段技能优先级：召唤 → 水环/火环 → 直线冲刺 → 近战弧。
    int aliveSummons = 0;
    for (int sidx : cfg_.summonIndices) {
        if (sidx >= 0 && sidx < actors.count() && actors.alive(sidx)) ++aliveSummons;
    }
    const int summonRoom = std::max(0, d.summonCount - aliveSummons);
    if (phase2_ && d.summonEnabled && summonRoom > 0 && summonCooldown_ <= 0.0f &&
        hasDormantSummon(actors)) {
        action_ = Action::SummonWindup;
        actionTime_ = 0.0f;
        clip_ = "Skill_Summon";
        clipOnce_ = true;
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
        return;
    }
    if (d.chargeEnabled && chargeCooldown_ <= 0.0f &&
        !(d.chargeStyle == "fire_ring" && fireRingSuppressTimer_ > 0.0f)) {
        if (d.chargeStyle == "ring" || d.chargeStyle == "ring_wave" || d.chargeStyle == "fire_ring") {
            const float ringThreatR = (d.chargeStyle == "ring_wave")
                ? d.ringWaveMaxRadius
                : (phase2_ ? d.ringWaveMaxRadius : d.ringRadius);
            if (dist > d.attackRange && dist <= ringThreatR) {
                action_ = Action::ChargeWindup;
                actionTime_ = 0.0f;
                chargeDeflected_ = false;
                chargeDurationOverride_ = 0.0f;
                actionDir_ = dirTo(pos, playerPos);
                clip_ = d.chargeClip;
                clipOnce_ = true;
                actors.setPose(idx, pos, std::atan2(actionDir_.x, -actionDir_.y));
                return;
            }
        } else if (dist > d.attackRange && dist <= d.chargeTriggerDist) {
            action_ = Action::ChargeWindup;
            actionTime_ = 0.0f;
            chargeDeflected_ = false;
            chargeDurationOverride_ = 0.0f;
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
    // 守夜长扇形喷火：冷却就绪且玩家在 6.5m 内、当前无动作时优先喷火。
    if (variant == 2 && fireBreathTimer_ <= 0.0f && fireBreathSuppressTimer_ <= 0.0f &&
        dist <= d.fireBreathRange && d.fireBreathRange > 0.0f) {
        action_ = Action::BreathWindup;
        actionTime_ = 0.0f;
        actionHitDone_ = false;
        actionDir_ = dirTo(pos, playerPos);
        lockedActionYaw_ = std::atan2(actionDir_.x, -actionDir_.y);
        clip_ = d.meleeClip;
        clipOnce_ = true;
        actors.setPose(idx, pos, lockedActionYaw_);
        return;
    }

    if (dist <= d.attackRange && attackCooldown_ <= 0.0f) {
        action_ = Action::AttackWindup;
        actionTime_ = 0.0f;
        actionHitDone_ = false;
        actionDir_ = dirTo(pos, playerPos);
        lockedActionYaw_ = std::atan2(actionDir_.x, -actionDir_.y);
        clip_ = d.meleeClip;
        clipOnce_ = true;
        actors.setPose(idx, pos, lockedActionYaw_);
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
// 守护者（老磨盘 / 泥沼怪 / 灰烬守卫）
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
    actionTime_ = 0.0f;
    ashExtinguishPending_ = false;
    extinguishTargetIndex_ = -1;
    actionDurationOverride_ = 0.0f;
    windCoverAccum_ = 0.0f;
    wallStun_ = false;
    chargeDurationOverride_ = 0.0f;
    shieldStallTimer_ = 0.0f;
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
    ashExtinguishPending_ = false;
    extinguishTargetIndex_ = -1;
    action_ = Action::None;
    combat.setDamageGate(0.0f);
    BossEvent reset;
    reset.type = BossEvent::Type::RootReset;
    events_.push_back(std::move(reset));
    if (cfg_.def.summonEnabled) activateSummons(combat, cfg_.def.summonCount);
}

void BossRuntime::tickAshLamps(float dt)
{
    // 窗口期/非护盾阶段/狂怒后灯状态与保护期冻结（不推进 litAge/grace、不 decay 灯进度、不推进 hold）。
    if (enrage_ || !shieldWashing() || pendingWindow_ || windowOpen()) return;

    const LampRulesDef& L = cfg_.def.lampRules;
    const float graceTime = L.progressGraceSeconds > 0.0f ? L.progressGraceSeconds : 1.5f;

    for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i) {
        if (rootsBroken_[i]) {
            lampLitAge_[i] += dt;
            lampGrace_[i] = std::max(0.0f, lampGrace_[i] - dt);
            lampExposure_[i] = L.progressNeededSeconds;
            lampSinceGain_[i] = 0.0f;
        } else {
            lampSinceGain_[i] += dt;
            if (lampExposure_[i] > 0.0f && lampSinceGain_[i] > graceTime) {
                lampExposure_[i] = std::max(0.0f,
                                            lampExposure_[i] - L.progressDecayPerSecond * dt);
            }
        }
    }

    if (!phase2_) {
        holdTime_ = 0.0f;
        // 一阶段：有灯亮时才倒计时；8s 到选一盏亮龄 >=4s 且过 6s 保护期的灯吸灯 1.2s。
        if (litShieldCount() > 0) {
            ashPhase1Timer_ -= dt;
            if (ashPhase1Timer_ <= 0.0f) {
                int target = -1;
                for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i) {
                    if (rootsBroken_[i] && lampLitAge_[i] >= 4.0f && lampGrace_[i] <= 0.0f) {
                        target = i;
                        break;
                    }
                }
                if (target >= 0) {
                    if (action_ == Action::None) startExtinguishWindup(target, 1.2f);
                } else {
                    ashPhase1Timer_ = 1.0f;   // 全在保护期：延后 1s 再试
                }
            }
        }
        return;
    }

    // 二阶段：维持 >=3 盏累计守满 10s 破盾。
    const int litCount = litShieldCount();
    if (litCount >= L.phase2RequiredLit) {
        holdTime_ += dt;
    } else {
        holdTime_ = std::max(0.0f, holdTime_ - L.phase2HoldDecayPerSecond * dt);
    }
    if (holdTime_ + 1.0e-5f >= L.phase2HoldSeconds) {
        pendingWindow_ = true;
        holdTime_ = 0.0f;
        if (action_ == Action::ExtinguishWindup) {
            action_ = Action::None;
            actionTime_ = 0.0f;
            extinguishTargetIndex_ = -1;
            ashExtinguishPending_ = false;
            windCoverAccum_ = 0.0f;
        }
        return;
    }

    // 二阶段吸取循环：无吸取进行时按 4.5s 周期、固定轮换顺序选非保护期亮灯。
    if (litCount > 0 && action_ != Action::ExtinguishWindup) {
        ashCycleTimer_ -= dt;
        if (ashCycleTimer_ <= 0.0f) {
            int target = -1;
            for (int k = 0; k < shieldCount_; ++k) {
                const int idx = (nextLampRotate_ + k) % shieldCount_;
                if (rootsBroken_[idx] && lampGrace_[idx] <= 0.0f) {
                    target = idx;
                    break;
                }
            }
            if (target >= 0) {
                if (action_ == Action::None) {
                    nextLampRotate_ = (target + 1) % std::max(1, shieldCount_);
                    startExtinguishWindup(target, L.extinguishWindupSeconds);
                }
            } else {
                ashCycleTimer_ = 0.5f;   // 亮灯都在 6s 保护期：0.5s 后重试
            }
        }
    }
}

void BossRuntime::enterShieldStallEnrage(CombatRuntime& combat)
{
    enrage_ = true;
    combat.setDamageGate(-1.0f);
    phase_ = BossPhase::Phase2;
    pendingWindow_ = false;
    windowTime_ = 0.0f;
    action_ = Action::None;
    actionTime_ = 0.0f;
    wallStun_ = false;
    extinguishTargetIndex_ = -1;
    ashExtinguishPending_ = false;
    windCoverAccum_ = 0.0f;
    pendingRings_ = 0;
    boltShotsRemaining_ = 0;
    chargeDurationOverride_ = 0.0f;
    actionDurationOverride_ = 0.0f;
    shieldStallTimer_ = 0.0f;

    emit(BossEvent::Type::Toast, "toast.boss_shield_enrage");
    emit(BossEvent::Type::ArmorOff, cfg_.actorId);
    BossEvent rb;
    rb.type = BossEvent::Type::RingBurst;
    rb.pos = lastKnownPos_;
    rb.value = 4.5f;
    events_.push_back(std::move(rb));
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
    const bool isAsh = (d.templateType == "ashguard");

    attackCooldown_ = std::max(0.0f, attackCooldown_ - dt);
    chargeCooldown_ = std::max(0.0f, chargeCooldown_ - dt);
    slamCooldown_ = std::max(0.0f, slamCooldown_ - dt);
    extinguishCooldown_ = std::max(0.0f, extinguishCooldown_ - dt);
    waterToastCooldown_ = std::max(0.0f, waterToastCooldown_ - dt);

    if (isAsh) {
        tickAshLamps(dt);
    } else {
        // 护盾点停止命中后的宽限（默认 0.4s）内不衰减，宽限过后才按 rootExposureDecay 衰减。
        const float grace = d.exposureGraceSeconds > 0.0f ? d.exposureGraceSeconds : 0.4f;
        rootEventHold_ = std::max(0.0f, rootEventHold_ - dt);
        if (rootEventHold_ <= 0.0f && rootExposure_ > 0.0f) {
            rootExposure_ = std::max(0.0f, rootExposure_ - d.rootExposureDecay * dt);
        }
        if (d.templateType == "sludge") {
            for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i) {
                if (rootsBroken_[i]) continue;
                lampSinceGain_[i] += dt;
                if (lampExposure_[i] > 0.0f && lampSinceGain_[i] > grace) {
                    lampExposure_[i] = std::max(0.0f, lampExposure_[i] - d.rootExposureDecay * dt);
                }
            }
            if (rootIndex_ < shieldCount_) rootExposure_ = lampExposure_[rootIndex_];
        }
    }

    // 护盾未破（非 enrage）：伤害门 0。
    if (!enrage_) combat.setDamageGate(0.0f);

    // 泥沼怪泼泥预警化：在触发时刻锁定 playerPos 为落点，armDelay=0.9s 内不减速不掉血。
    if (d.templateType == "sludge" && playerAlive && !enrage_ && !pendingWindow_ && !windowOpen()) {
        mudPoolTimer_ -= dt;
        if (mudPoolTimer_ <= 0.0f) {
            const float cd = phase2_
                ? (d.mudSlingCooldownPhase2 > 0.0f ? d.mudSlingCooldownPhase2 : d.mudSlingCooldown)
                : d.mudSlingCooldown;
            mudPoolTimer_ = cd > 0.0f ? cd : 3.4f;
            const float r = phase2_ ? d.zoneRadiusPhase2 : d.zoneRadius;
            BossEvent mz;
            mz.type = BossEvent::Type::SurfaceZoneSpawn;
            mz.text = "mud";
            mz.pos = playerPos;
            mz.value = r;
            mz.duration = d.zoneDuration;
            mz.speedMul = d.zoneSlowMul;
            mz.damagePerSecond = 0.0f;
            mz.armDelay = d.zoneArmDelay;
            events_.push_back(std::move(mz));
        }
    }

    // 破盾受阻 40s 狂怒兜底：有真实护盾进度增长时由 onShieldProgress / 点灯接口清零。
    if (shieldWashing() && !enrage_ && !windowOpen() && !pendingWindow_ && playerAlive) {
        shieldStallTimer_ += dt;
        const float timeout = d.shieldStallTimeout > 0.0f ? d.shieldStallTimeout : 40.0f;
        if (shieldStallTimer_ >= timeout) enterShieldStallEnrage(combat);
    } else if (!shieldWashing() || windowOpen()) {
        shieldStallTimer_ = 0.0f;
    }

    // 全破 / 灯目标达成 → 打开输出窗口。
    if (pendingWindow_) openGuardianWindow(combat);
    if (windowOpen()) return;

    if (advanceAction(dt, combat, playerPos, playerAlive, query, true)) return;

    moving_ = false;
    if (!playerAlive) {
        clip_ = "Idle_loop";
        clipOnce_ = false;
        return;
    }

    // 老磨盘拍地冲击波（一、二轮都有）。
    if ((phase2_ || d.templateType == "millstone") && d.slamEnabled && !d.rollAoE &&
        slamCooldown_ <= 0.0f && dist <= d.slamRadius) {
        action_ = Action::SlamWindup;
        actionTime_ = 0.0f;
        lockedActionYaw_ = yawToward(pos, playerPos, sp.yaw);
        clip_ = "Attack_Slam";
        clipOnce_ = true;
        actors.setPose(idx, pos, lockedActionYaw_);
        return;
    }
    // 位移（老磨盘 Roll 滚动冲撞 / 泥沼怪二阶段 Leap 跃砸）。狂怒后仍可冲撞/近战。
    if (d.chargeEnabled && (phase2_ || d.templateType == "millstone") &&
        chargeCooldown_ <= 0.0f && dist > d.attackRange && dist <= d.chargeTriggerDist) {
        action_ = Action::ChargeWindup;
        actionTime_ = 0.0f;
        wallStun_ = false;
        chargeDeflected_ = false;
        chargeDurationOverride_ = 0.0f;
        actionDir_ = dirTo(pos, playerPos);
        clip_ = d.rollClip;
        clipOnce_ = true;
        actors.setPose(idx, pos, std::atan2(actionDir_.x, -actionDir_.y));

        const float spd = activeChargeSpeed(d, true);
        BossEvent tele;
        tele.type = BossEvent::Type::ChargeTelegraph;
        tele.pos = pos;
        tele.dir = actionDir_;
        tele.value = spd * d.rollDuration;
        if (d.rollAoE) {
            leapStartPos_ = pos;
            const float maxRange = spd * d.rollDuration;
            glm::vec3 land = pos + actionDir_ * std::min(dist, maxRange);
            land.z = pos.z;
            if (query.ground) {
                float gz = land.z;
                if (query.ground(land.x, land.y, gz)) land.z = gz;
            }
            leapLandingPos_ = land;
            tele.value = horizDist(pos, land);
        }
        events_.push_back(std::move(tele));
        return;
    }
    // 近战弧（锁定朝向）
    if (dist <= d.attackRange && attackCooldown_ <= 0.0f) {
        action_ = Action::AttackWindup;
        actionTime_ = 0.0f;
        actionHitDone_ = false;
        actionDir_ = dirTo(pos, playerPos);
        lockedActionYaw_ = std::atan2(actionDir_.x, -actionDir_.y);
        clip_ = d.meleeClip;
        clipOnce_ = true;
        actors.setPose(idx, pos, lockedActionYaw_);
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

void BossRuntime::tickGuardianWindow(float dt, CombatRuntime& combat, const glm::vec3& playerPos,
                                     bool playerAlive)
{
    moving_ = false;
    clip_ = "Idle_loop";
    clipOnce_ = false;
    (void)combat;
    (void)playerPos;
    (void)playerAlive;
    windowTime_ = std::max(0.0f, windowTime_ - dt);
    // P0-06 / §8.1：输出窗口内不反击，纯粹是玩家的输出奖励窗口。
    if (windowTime_ > 0.0f) return;

    if (phase_ == BossPhase::Window) {
        enterGuardianPhase2(combat);
    } else {
        enrage_ = true;
        combat.setDamageGate(-1.0f);
        phase_ = BossPhase::Phase2;
        rootIndex_ = 0;
        rootExposure_ = 0.0f;
        rootEventHold_ = 0.0f;
        shieldStallTimer_ = 0.0f;
    }
}

} // namespace game
