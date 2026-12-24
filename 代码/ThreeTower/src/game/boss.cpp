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
    for (float& e : lampExposure_) e = 0.0f;
    ashExtinguishPending_ = false;
    ashExtinguishTimer_ = 0.0f;
    lastLitLampIndex_ = -1;
    extinguishTargetIndex_ = -1;
    pendingRings_ = 0;
    chargeRecoverExtra_ = 0.0f;
    mudPoolTimer_ = cfg_.def.mudSlingCooldown;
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
    if (!configured() || !guardian() || defeated_ || enrage_ || pendingWindow_) return;
    if (!(phase_ == BossPhase::Shield || phase_ == BossPhase::Phase2)) return;
    if (rootIndex < 0 || rootIndex >= shieldCount_ || rootIndex >= kMaxShieldPoints) return;
    if (rootsBroken_[rootIndex]) return;
    // G6：老磨盘 3 根须依次吹散；泥沼怪 3 发光点与灰烬守卫 4 灯座支持任意顺序点亮/冲刷（不按游标卡死）。
    const bool anyOrder = (cfg_.def.templateType == "ashguard" || cfg_.def.templateType == "sludge");
    if (!anyOrder && rootIndex != rootIndex_) return;
    if (anyOrder) {
        lampExposure_[rootIndex] += dt;
        rootExposure_ = lampExposure_[rootIndex];
    } else {
        rootExposure_ += dt;
    }
    rootEventHold_ = 0.25f;
    const float curExp = anyOrder ? lampExposure_[rootIndex] : rootExposure_;
    if (curExp + 1.0e-4f >= cfg_.def.rootExposureNeeded) {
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
        if (allRootsBroken()) {
            pendingWindow_ = true;
            ashExtinguishPending_ = false;   // 抢满 4 盏同亮：立即破盾并取消该次黑雾灭灯！
        } else if (anyOrder && phase2_ && cfg_.def.templateType == "ashguard") {
            // 二阶段「点 1 灭 1」：每次点亮一盏都重排黑雾准备延迟；在延迟前凑齐 4 盏同亮即可取消灭灯破盾。
            ashExtinguishPending_ = true;
            ashExtinguishTimer_ = cfg_.def.ashCounterDelay;
        }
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
    const float chargeSpeed = guardian ? ((phase2_ && d.rollSpeedPhase2 > 0.0f) ? d.rollSpeedPhase2 : d.rollSpeed)
                                       : d.chargeSpeed;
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
                if (!guardian && (d.chargeStyle == "ring_wave" || d.chargeStyle == "fire_ring")) {
                    // G6 治水官扩散水圈（跳/滚可躲）/ 守夜长火圈外扩：以 RingWaveSpawn 发出真扩散环，不再瞬发圆盘 AoE。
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
                    if (phase2_) {
                        // 二阶段场地表面区：水圈留减速水洼、火圈留燃烧地面。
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
                    // G6 泥沼怪二阶段跃砸落点形成更大减速淤泥池。
                    BossEvent mz;
                    mz.type = BossEvent::Type::SurfaceZoneSpawn;
                    mz.text = "mud";
                    mz.pos = land;
                    mz.value = d.zoneRadiusPhase2;
                    mz.duration = d.zoneDuration;
                    mz.speedMul = d.zoneSlowMul;
                    events_.push_back(std::move(mz));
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
            if (actionTime_ >= (wallStun_ ? 0.6f : 0.4f) + (wallStun_ ? 0.0f : chargeRecoverExtra_)) {
                wallStun_ = false;
                action_ = Action::None;
                chargeRecoverExtra_ = 0.0f;
                chargeCooldown_ = (phase2_ && d.chargeCooldownPhase2 > 0.0f) ? d.chargeCooldownPhase2 : d.chargeCooldown;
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
                if (cfg_.def.templateType == "millstone") {
                    // G6 老磨盘拍地冲击波：发出环形扩散波（玩家跳起 ≥0.35m 或翻滚无敌躲避），不再原地瞬发扣血。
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
            actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
            if (actionTime_ >= d.extinguishWindup) {
                // 吹灭编号最大的已亮灯座；保留其余已亮灯，rootIndex 指向最靠前的未亮灯座，
                // 玩家重新点亮它即可恢复（顺序 01→02→… 的已亮状态不丢失）。
                int target = -1;
                if (extinguishTargetIndex_ >= 0 && extinguishTargetIndex_ < shieldCount_ &&
                    rootsBroken_[extinguishTargetIndex_]) {
                    target = extinguishTargetIndex_;   // 点 1 灭 1：熄灭指定的「另一盏」已亮灯
                } else {
                    for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i) {
                        if (rootsBroken_[i]) target = i;
                    }
                }
                extinguishTargetIndex_ = -1;
                if (target >= 0) {
                    rootsBroken_[target] = false;
                    lampExposure_[target] = 0.0f;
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

    // G6：多环连发剩余环波按间隔依次发出（同一圆心同心扩散）。
    if (pendingRings_ > 0) {
        pendingRingTimer_ -= dt;
        while (pendingRings_ > 0 && pendingRingTimer_ <= 0.0f) {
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
        if (d.chargeStyle == "ring" || d.chargeStyle == "ring_wave" || d.chargeStyle == "fire_ring") {
            // G6 环技：玩家在环波/火圈威胁距离内时前摇施放（扩散环可跳可滚，二阶段火环外扩半径更大）。
            const float ringThreatR = (d.chargeStyle == "ring_wave")
                ? d.ringWaveMaxRadius
                : (phase2_ ? d.ringWaveMaxRadius : d.ringRadius);
            if (dist > d.attackRange && dist <= ringThreatR) {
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
    ashExtinguishPending_ = false;   // 破盾开窗立即取消待执行黑雾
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
    mudPoolTimer_ = cfg_.def.mudSlingCooldown;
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
    if (((cfg_.def.templateType == "ashguard" || cfg_.def.templateType == "sludge")) && rootEventHold_ <= 0.0f) {
        for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i) {
            if (!rootsBroken_[i] && lampExposure_[i] > 0.0f)
                lampExposure_[i] = std::max(0.0f, lampExposure_[i] - d.rootExposureDecay * dt);
        }
        if (rootIndex_ < shieldCount_) rootExposure_ = lampExposure_[rootIndex_];
    }
    // 护盾点未全破（非 enrage）：无敌（伤害门 0）。
    if (!enrage_) combat.setDamageGate(0.0f);

    // G6 泥沼怪：一阶段起持续泼洒淤泥在地面留下减速淤泥池（二阶段池更大，尺寸随 phase2_ 切换）。
    if ((cfg_.def.templateType == "sludge") && playerAlive && !enrage_ && !pendingWindow_ && !windowOpen()) {
        mudPoolTimer_ -= dt;
        if (mudPoolTimer_ <= 0.0f) {
            mudPoolTimer_ = d.mudSlingCooldown;
            const float r = phase2_ ? d.zoneRadiusPhase2 : d.zoneRadius;
            BossEvent mz;
            mz.type = BossEvent::Type::SurfaceZoneSpawn;
            mz.text = "mud";
            mz.pos = playerPos;
            mz.value = r;
            mz.duration = d.zoneDuration;
            mz.speedMul = d.zoneSlowMul;
            events_.push_back(std::move(mz));
        }
    }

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

    // G6 灰烬守卫：一阶段低频周期黑雾灭灯（冷却 5.5s，任意已亮灯可灭、玩家可任意序重燃）。
    if (!phase2_ && d.extinguishEnabled && !enrage_ && extinguishCooldown_ <= 0.0f &&
        !pendingWindow_ && !windowOpen() && litShieldCount() > 0) {
        extinguishTargetIndex_ = -1;
        action_ = Action::ExtinguishWindup;
        actionTime_ = 0.0f;
        clip_ = d.extinguishClip;
        clipOnce_ = true;
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
        return;
    }
    // G6 灰烬守卫二阶段「点 1 灭 1」：倒计时结束仍未凑满 4 盏同亮，则熄灭另一盏已亮灯（点 1 灭 1）；
    // 若倒计时内 4 盏同亮，上面 openGuardianWindow 已破盾并清掉 ashExtinguishPending_。
    if (phase2_ && ashExtinguishPending_ && !enrage_ && !pendingWindow_) {
        ashExtinguishTimer_ -= dt;
        if (ashExtinguishTimer_ <= 0.0f) {
            ashExtinguishPending_ = false;
            int otherLit = -1;
            for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i)
                if (i != lastLitLampIndex_ && rootsBroken_[i]) otherLit = i;
            if (otherLit >= 0) {
                extinguishTargetIndex_ = otherLit;
                action_ = Action::ExtinguishWindup;
                actionTime_ = 0.0f;
                clip_ = d.extinguishClip;
                clipOnce_ = true;
                actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
                return;
            }
        }
    }
    // 老磨盘拍地冲击波（一、二轮都有；二轮频率/冲撞更快）。
    if ((phase2_ || (cfg_.def.templateType == "millstone")) && d.slamEnabled && !d.rollAoE &&
        slamCooldown_ <= 0.0f && dist <= d.slamRadius) {
        action_ = Action::SlamWindup;
        actionTime_ = 0.0f;
        clip_ = "Attack_Slam";
        clipOnce_ = true;
        actors.setPose(idx, pos, yawToward(pos, playerPos, sp.yaw));
        return;
    }
    // 位移（Roll 冲撞 / Leap 跃砸）：泥沼怪跃砸按设计为二轮加入；老磨盘滚动冲撞是一阶段主要攻击
    // （二轮仅加快冲撞速度，见 rollSpeedPhase2）。泥沼怪落点自带更大淤泥池。
    if (d.chargeEnabled && (phase2_ || cfg_.def.templateType == "millstone") &&
        chargeCooldown_ <= 0.0f && dist > d.attackRange && dist <= d.chargeTriggerDist) {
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
