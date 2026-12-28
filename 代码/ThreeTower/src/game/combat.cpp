#include "game/combat.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace game {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kEnemyCenterZ = 0.9f;          // 敌人受击球心相对脚底的高度
constexpr float kContactExtraRadius = 0.2f;    // B5：接触判定在敌人半径外的额外水平距离（0.5 -> 0.2）
constexpr float kContactMaxHeightDiff = 1.8f;  // 接触判定允许的最大高度差
constexpr float kHurtFlashDuration = 0.25f;
constexpr float kChargeEps = 1.0e-4f;          // 蓄力达标比较的浮点容差
constexpr float kTickEps = 1.0e-4f;            // 通道 tick 累积比较的浮点容差

glm::vec3 normalizeOr(const glm::vec3& v, const glm::vec3& fallback)
{
    const float len = glm::length(v);
    if (len < 1.0e-6f) return fallback;
    return v / len;
}

// 点是否位于以 origin 为顶点、dir 为中轴、半角余弦 cosHalf、射程 range 的锥形内。
// extraRange 用于把目标半径计入射程（角度仍按点方向判定）。
bool pointInCone(const glm::vec3& origin, const glm::vec3& dir, float range, float cosHalf,
                 const glm::vec3& point, float extraRange)
{
    const glm::vec3 v = point - origin;
    const float dist = glm::length(v);
    if (dist > range + extraRange) return false;
    if (dist < 1.0e-4f) return true;
    return glm::dot(v / dist, dir) >= cosHalf;
}

// B11：带目标半径的锥形判定（球近似：目标球与射线锥相交即命中，避免必须中心点入锥）。
bool pointInConeRadius(const glm::vec3& origin, const glm::vec3& dir, float range, float cosHalf,
                       const glm::vec3& point, float radius)
{
    const glm::vec3 v = point - origin;
    const float dist = glm::length(v);
    if (dist < 1.0e-4f) return true;
    if (cosHalf <= -1.5f) return dist <= range + radius;   // 360° 锥
    if (radius < 0.0f) radius = 0.0f;
    const float along = glm::dot(v, dir);
    const glm::vec3 perpVec = v - dir * along;
    const float radial = glm::length(perpVec);
    if (along < 0.0f) return dist <= radius;   // 顶点端
    const float half = std::acos(std::clamp(cosHalf, -1.0f, 1.0f));
    const float sinH = std::sin(half);
    const float cosH = std::max(std::cos(half), 1.0e-4f);
    const float tanH = sinH / cosH;
    // 1) 点位于有限锥内部（0 <= along <= range 且径向 <= along*tan(half)）
    if (along <= range && radial <= along * tanH + 1.0e-6f) return true;
    // 2) 端盖（z = range 的圆盘）相交
    if (along > range) {
        const float radEnd = range * tanH;
        const float da = along - range;
        const float dr = std::max(0.0f, radial - radEnd);
        if (std::sqrt(da * da + dr * dr) <= radius) return true;
    }
    // 3) 侧面（0..range 的有限锥面）相交：点到母线线段距离 <= radius
    const float sideLen = range / cosH;
    const float proj = along * cosH + radial * sinH;
    const float sideDist = std::fabs(radial * cosH - along * sinH);
    if (proj >= 0.0f && proj <= sideLen && sideDist <= radius) return true;
    return false;
}

bool channelPathClear(const glm::vec3& origin, const glm::vec3& target, float targetRadius,
                      const CombatQuery& query)
{
    const glm::vec3 delta = target - origin;
    const float distance = glm::length(delta);
    const float checkDistance = distance - std::max(0.0f, targetRadius);
    if (checkDistance <= 0.05f) return true;

    const glm::vec3 end = origin + (delta / distance) * checkDistance;
    return (!query.worldSweep || !query.worldSweep(origin, end)) &&
           (!query.terrainSweep || !query.terrainSweep(origin, end));
}

float coneCosHalf(const SpellCastDef& charged)
{
    if (charged.coneAngleDeg >= 359.0f) return -2.0f;
    const float halfDeg = std::max(0.0f, charged.coneAngleDeg * 0.5f);
    return std::cos(halfDeg * kPi / 180.0f);
}

struct ResolvedSweep {
    bool hit = false;
    float dist = 0.0f;
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
};

// 统一 worldSweep / terrainSweep 返回值：优先采用 point；若 point 明显不在线段附近
// （提供者只填了 t），按 t 反推（t∈[0,1] 视为沿段比例，否则视为沿段距离）。
ResolvedSweep resolveSweep(const std::optional<CombatHit>& opt, const glm::vec3& a, const glm::vec3& b,
                           const glm::vec3& segDir, float segLen)
{
    ResolvedSweep out;
    if (!opt || segLen <= 1.0e-7f) return out;
    glm::vec3 p = opt->point;
    const float along = glm::dot(p - a, segDir);
    const float clamped = std::clamp(along, 0.0f, segLen);
    const float perp = glm::length((p - a) - segDir * clamped);
    if (along < -1.0e-3f || along > segLen + 1.0e-3f || perp > 1.0e-2f) {
        const float t = opt->t;
        if (t <= 1.0f) {
            p = a + (b - a) * t;
        } else {
            p = a + segDir * std::min(t, segLen);
        }
    }
    out.hit = true;
    out.point = p;
    out.dist = std::clamp(glm::dot(p - a, segDir), 0.0f, segLen);
    const float nlen = glm::length(opt->normal);
    out.normal = nlen > 1.0e-5f ? (opt->normal / nlen) : glm::vec3(0.0f, 0.0f, 1.0f);
    return out;
}

// 线段 a->b 与球（center, radius）的首次相交参数 t∈[0,1]；起点在球内时 t=0。
bool sweepSphere(const glm::vec3& a, const glm::vec3& b, const glm::vec3& center, float radius, float& outT)
{
    const glm::vec3 d = b - a;
    const glm::vec3 m = a - center;
    const float r2 = radius * radius;
    const float mm = glm::dot(m, m);
    if (mm <= r2) {
        outT = 0.0f;
        return true;
    }
    const float dd = glm::dot(d, d);
    if (dd < 1.0e-12f) return false;
    const float md = glm::dot(m, d);
    const float c = mm - r2;
    const float disc = md * md - dd * c;
    if (disc < 0.0f) return false;
    const float t = (-md - std::sqrt(disc)) / dd;
    if (t < 0.0f || t > 1.0f) return false;
    outT = t;
    return true;
}

// 线段 a->b 与 AABB [mn, mx] 的 slab 求交，outT 为进入参数 t∈[0,1]（起点在盒内时 t=0）。
bool sweepAabb(const glm::vec3& a, const glm::vec3& b, const glm::vec3& mn, const glm::vec3& mx, float& outT)
{
    const glm::vec3 d = b - a;
    float tmin = 0.0f;
    float tmax = 1.0f;
    for (int axis = 0; axis < 3; ++axis) {
        const float da = d[axis];
        if (std::fabs(da) < 1.0e-8f) {
            if (a[axis] < mn[axis] || a[axis] > mx[axis]) return false;
            continue;
        }
        float t1 = (mn[axis] - a[axis]) / da;
        float t2 = (mx[axis] - a[axis]) / da;
        if (t1 > t2) std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    outT = tmin;
    return true;
}

// P4：当前元素对该可燃点状态是否构成有效动作（供自动追踪候选 / 失效筛选）。
bool ignitableTargetable(Element element, IgnitableState state, const IgnitableDef& def,
                         bool hasUnburningNeighbor = true)
{
    switch (element) {
    case Element::Fire:
        return state != IgnitableState::Burning;   // 未燃 / 余烬 / 焦痕可重燃
    case Element::Water:
        return state == IgnitableState::Burning || state == IgnitableState::Ember;  // 可熄灭
    case Element::Wind:
        // 燃烧且有 spreadTo 邻点可扩散（邻点全部已燃时不选，避免无效锁定）。
        return state == IgnitableState::Burning && !def.spreadTo.empty() && hasUnburningNeighbor;
    }
    return false;
}

} // namespace

// ---------------------------------------------------------------------------
// 场景装载 / 复活重置
// ---------------------------------------------------------------------------

void CombatRuntime::loadScene(const std::vector<ReactionTarget>& targets,
                              const std::vector<ActorSpawn>& actorSpawns, const CombatData& data,
                              const MagicData& magic, const std::vector<IgnitableDef>& ignitables,
                              const IgnitableData* ignitableData)
{
    static const IgnitableData kDefaultIgnitableData;
    data_ = &data;
    magic_ = &magic;
    ignitableData_ = ignitableData ? ignitableData : &kDefaultIgnitableData;
    ignitables_.load(ignitables);
    targets_ = targets;
    actors_.loadScene(actorSpawns, data);

    projectiles_.clear();
    cancelCasting();   // 清蓄力 / 持续喷射状态与通道已触发记录
    reactionEvents_.clear();
    enemyHitEvents_.clear();
    projectileImpactEvents_.clear();
    damageGateRemaining_ = -1.0f;

    // 保留玩家状态（血 / 冷却 / 元素 / 宝珠 / 无敌与翻滚计时），仅按新数据校正上限。
    const int dataMaxHp = data.player().maxHpHalf;
    if (dataMaxHp > 0) player_.maxHpHalf = dataMaxHp;
    if (player_.maxHpHalf <= 0) player_.maxHpHalf = 10;
    player_.hpHalf = std::clamp(player_.hpHalf, 0, player_.maxHpHalf);
    if (player_.hpHalf <= 0) {
        player_.hpHalf = 0;
        onPlayerDied();
    }
    syncSnapshot();
}

void CombatRuntime::resetAfterRespawn(const CombatData& data, const MagicData& magic)
{
    data_ = &data;
    magic_ = &magic;

    const PlayerDef& pd = data.player();
    player_.maxHpHalf = pd.maxHpHalf > 0 ? pd.maxHpHalf : 10;
    player_.hpHalf = player_.maxHpHalf;
    player_.dead = false;
    player_.invulnerable = 0.0f;
    player_.sprinting = false;
    player_.knockbackVel = glm::vec3(0.0f);
    player_.hurtFlash = 0.0f;
    player_.cooldown = 0.0f;
    clearAllChargedCooldowns();
    cancelDodge();
    dodgeCooldownRemaining_ = 0.0f;
    dodgeAirUsed_ = false;
    playerWetSlowTimer_ = 0.0f;
    player_.cooldownTotal = 0.0f;
    hurtInvuln_ = 0.0f;
    knockbackTime_ = 0.0f;
    cancelCasting();
    projectiles_.clear();
    damageGateRemaining_ = -1.0f;

    actors_.resetAfterRespawn();
    ignitables_.resetStates();
    // 保留 player_.element、lastOrbMask_、debugOrbMask_（复活不丢当前元素与调试宝珠）。
    syncSnapshot();
}

// ---------------------------------------------------------------------------
// 主循环
// ---------------------------------------------------------------------------

void CombatRuntime::tick(float dt, const CombatTickInput& in, const CombatQuery& query)
{
    if (!(dt > 0.0f)) dt = 0.0f;
    if (!data_ || !magic_) {
        syncSnapshot();
        return;
    }

    lastOrbMask_ = in.orbMask | debugOrbMask_;

    // ---- 1a. 玩家计时递减 ----
    player_.hurtFlash = std::max(0.0f, player_.hurtFlash - dt);
    player_.cooldown = std::max(0.0f, player_.cooldown - dt);
    for (int ci = 0; ci < 3; ++ci)
        chargedCooldown_[ci] = std::max(0.0f, chargedCooldown_[ci] - dt);
    hurtInvuln_ = std::max(0.0f, hurtInvuln_ - dt);
    dodgeInvulnRemaining_ = std::max(0.0f, dodgeInvulnRemaining_ - dt);
    dodgeCooldownRemaining_ = std::max(0.0f, dodgeCooldownRemaining_ - dt);
    playerWetSlowTimer_ = std::max(0.0f, playerWetSlowTimer_ - dt);
    if (in.playerGrounded) dodgeAirUsed_ = false;

    // §6.1 闪避推进：位移走 externalDisplacement 曲线（总积分严格等于 dodgeDistance）。
    dodgeStepDisp_ = glm::vec2(0.0f);
    dodgeGravityMul_ = 1.0f;
    if (player_.dodging) {
        const PlayerDef pd = data_->player();
        const float dur = std::max(0.05f, pd.dodgeDuration);
        const float prevT = dodgeElapsed_;
        const float nextT = std::min(dur, prevT + dt);
        const float dFrac = dodgeCurveFraction(nextT / dur) - dodgeCurveFraction(prevT / dur);
        dodgeStepDisp_ = dodgeDir_ * (pd.dodgeDistance * dFrac);
        dodgeElapsed_ = nextT;
        if (nextT <= 0.25f + 1.0e-5f && !in.playerGrounded) dodgeGravityMul_ = 0.25f;
        player_.dodgeRemaining = std::max(0.0f, dur - nextT);
        if (nextT >= dur - 1.0e-5f) {
            player_.dodging = false;
            player_.dodgeRemaining = 0.0f;
        }
    }
    player_.sprinting = false;
    if (knockbackTime_ > 0.0f) {
        knockbackTime_ = std::max(0.0f, knockbackTime_ - dt);
        if (knockbackTime_ <= 0.0f) {
            knockbackTime_ = 0.0f;
            player_.knockbackVel = glm::vec3(0.0f);
        }
    }

    // ---- 1b. 输入处理（死后不响应）----
    if (!player_.dead) {
        const InputState* input = in.input;

        // 冲刺：按住 Shift 且有移动输入（只加速，无无敌帧）。
        player_.sprinting = input != nullptr && input->held(Action::Sprint) &&
                            glm::length(in.moveDir) > 1.0e-4f;

        // §6.1 左 Ctrl 闪避：取消蓄力/前摇无 CD；触发当 tick 立即算第一段位移。
        if (input != nullptr && input->pressed(Action::Dodge) && !in.blockBasicInput && !player_.dodging) {
            if (tryDodge(in.moveDir, in.playerGrounded, in.playerYaw)) {
                const PlayerDef pd = data_->player();
                const float u1 = std::min(1.0f, dt / pd.dodgeDuration);
                dodgeStepDisp_ = dodgeDir_ * (pd.dodgeDistance * (dodgeCurveFraction(u1) - dodgeCurveFraction(0.0f)));
                dodgeElapsed_ = std::min(pd.dodgeDuration, dt);
                if (dodgeElapsed_ <= 0.25f + 1.0e-5f && !in.playerGrounded) dodgeGravityMul_ = 0.25f;
            }
        }

        // 左键基础魔法：按下或按住均可连发（受 Idle 与冷却限制；闪避期间不发基础弹）。
        if (input != nullptr && input->held(Action::BasicMagic) && !in.blockBasicInput &&
            !player_.dodging && player_.castPhase == CastPhase::Idle) {
            const int ei = static_cast<int>(player_.element);
            const bool windupOn = windupCfg_.enabled && ei >= 0 && ei < 3 && windupCfg_.basic[ei] > 0.0f;
            if (windupOn) {
                if (windupKind_ == WindupKind::None && player_.cooldown <= 1.0e-4f) {
                    windupKind_ = WindupKind::Basic;
                    windupTime_ = 0.0f;
                    windupDuration_ = windupCfg_.basic[ei];
                    windupElement_ = player_.element;
                    player_.element = windupElement_;
                }
            } else if (windupKind_ == WindupKind::None) {
                tryBasicCast(player_.element, in.aimOrigin, in.aimDir, query);
            }
        }
        // 基础前摇推进：达到时长后在释放帧生成弹体（冷却从此刻开始计时）。
        if (windupKind_ == WindupKind::Basic) {
            windupTime_ += dt;
            if (windupTime_ + 1.0e-5f >= windupDuration_) {
                const Element el = windupElement_;
                clearWindup();
                if (!player_.dead && player_.castPhase == CastPhase::Idle)
                    tryBasicCast(el, in.aimOrigin, in.aimDir, query);
            }
        }

        // 右键手势：fieldMode_ 下由 session 的 FieldChargeController 驱动脱手场，CombatRuntime 不跑旧通道。
        if (!fieldMode_ && !player_.dodging) {
            const CastPhase phaseBefore = player_.castPhase;
            processMagicGesture(dt, in, query);
            if (player_.castPhase == CastPhase::Channeling) {
                const float streamDt = (phaseBefore == CastPhase::Channeling) ? dt : 0.0f;
                updateChannel(streamDt, in, query);
            }
        }
    }

    // ---- 2. 弹体推进与命中 ----
    updateProjectiles(dt, query);

    // ---- 3. 敌人状态 tick（DoT 死亡事件）----
    {
        // DoT 与直接命中共享同一伤害门额度（否则 Boss 护盾阶段可被灼烧磨死）。
        float dotConsumed = 0.0f;
        std::vector<int> dotDeaths = actors_.tick(dt, *magic_, damageGateRemaining_, &dotConsumed);
        if (damageGateRemaining_ >= 0.0f) {
            damageGateRemaining_ = std::max(0.0f, damageGateRemaining_ - dotConsumed);
        }
        for (int index : dotDeaths) {
            if (index < 0 || index >= actors_.count()) continue;
            EnemyHitEvent ev;
            ev.actorIndex = index;
            ev.element = Element::Fire;   // 灼烧 DoT
            ev.tier = CastTier::Basic;
            ev.damage = 0.0f;
            ev.died = true;
            ev.staggered = actors_.staggered(index);
            ev.wet = actors_.wet(index);
            ev.burning = actors_.burning(index);
            ev.pos = actors_.spawn(index).pos;
            enemyHitEvents_.push_back(std::move(ev));
        }
    }

    // ---- 4. 接触伤害 ----
    if (!player_.dead) processContactDamage(in.playerPos, in.playerYaw);

    // ---- 5. P3 环境可燃点：状态计时 / 燃烧区刷 burn（仅敌人）----
    if (ignitableData_) ignitables_.tick(dt, *ignitableData_, *magic_, actors_);

    // ---- 6. 快照 ----
    syncSnapshot();
}

// ---------------------------------------------------------------------------
// 玩家：受击 / 死亡 / 接触伤害
// ---------------------------------------------------------------------------

bool CombatRuntime::damagePlayer(int half)
{
    if (player_.dead) return false;
    if (invincible_) return false;   // F1 调试无敌：所有玩家伤害统一在此拦截
    if (hurtInvuln_ > 0.0f || dodgeInvulnRemaining_ > 0.0f) return false;
    if (half <= 0) return false;

    player_.hpHalf = std::max(0, player_.hpHalf - half);
    PlayerDef defaults;
    const float hurtInvuln = data_ ? data_->player().hurtInvulnerable : defaults.hurtInvulnerable;
    hurtInvuln_ = std::max(hurtInvuln_, hurtInvuln);
    player_.hurtFlash = kHurtFlashDuration;
    if (player_.hpHalf <= 0) {
        player_.hpHalf = 0;
        onPlayerDied();
    }
    return true;
}

void CombatRuntime::onPlayerDied()
{
    player_.dead = true;
    player_.sprinting = false;
    cancelCasting();
    player_.knockbackVel = glm::vec3(0.0f);
    knockbackTime_ = 0.0f;
}

void CombatRuntime::processContactDamage(const glm::vec3& playerPos, float playerYaw)
{
    if (player_.dead) return;
    // 受击无敌期间不扣血也不消耗敌人的接触冷却。
    if (hurtInvuln_ > 0.0f || dodgeInvulnRemaining_ > 0.0f) return;

    const PlayerDef& pd = data_->player();
    const int actorCount = actors_.count();
    for (int i = 0; i < actorCount; ++i) {
        if (!actors_.alive(i)) continue;
        if (actors_.dormant(i)) continue;   // 休眠的召唤预备 / 已击败 Boss 不造成接触伤害
        const EnemyDef* def = actors_.def(i);
        if (!def) continue;
        if (actors_.contactDamageDisabled(i)) continue;   // 风蚀影扑袭飞行途中不擦碰即伤
        const int half = static_cast<int>(std::lround(def->contactDamageHalf));
        if (half <= 0) continue;

        const ActorSpawn& sp = actors_.spawn(i);
        const float dx = playerPos.x - sp.pos.x;
        const float dy = playerPos.y - sp.pos.y;
        const float horiz = std::sqrt(dx * dx + dy * dy);
        if (!(horiz < def->radius + kContactExtraRadius)) continue;
        if (!(std::fabs(playerPos.z - sp.pos.z) < kContactMaxHeightDiff)) continue;
        if (!actors_.consumeContactHit(i)) continue;

        if (!damagePlayer(half)) continue;
        if (!player_.dead) {
            glm::vec3 push(0.0f);
            if (horiz > 1.0e-5f) {
                push = glm::vec3(dx / horiz, dy / horiz, 0.0f);
            } else {
                push = glm::vec3(std::sin(playerYaw), -std::cos(playerYaw), 0.0f);
            }
            player_.knockbackVel = normalizeOr(push, glm::vec3(0.0f, -1.0f, 0.0f)) * pd.knockbackSpeed;
            knockbackTime_ = pd.knockbackDuration;
        }
        break;   // 本 tick 只结算一次接触受击（随后进入受击无敌）
    }
}

// ---------------------------------------------------------------------------
// 施法：基础 / 蓄力 / 通道
// ---------------------------------------------------------------------------

const SpellDef* CombatRuntime::currentSpell() const
{
    if (!magic_) return nullptr;
    return magic_->findSpell(std::string(elementName(player_.element)));
}

bool CombatRuntime::orbUnlocked(Element element) const
{
    const unsigned mask = lastOrbMask_ | debugOrbMask_;
    return (mask & (1u << static_cast<unsigned>(element))) != 0u;
}

bool CombatRuntime::tryBasicCast(Element element, const glm::vec3& origin, const glm::vec3& dir,
                                 const CombatQuery& query)
{
    if (player_.dead || player_.castPhase != CastPhase::Idle || player_.cooldown > 1.0e-4f) return false;
    player_.element = element;
    const SpellDef* spell = currentSpell();
    if (!spell || !spell->basic.hasDamage) return false;
    spawnBasicProjectile(element, spell->basic, origin, dir, query);
    return true;
}

bool CombatRuntime::aimRayHitsReactionTarget(const glm::vec3& origin, const glm::vec3& dir,
                                             float range, const CombatQuery& query,
                                             float projectileRadius) const
{
    // P4 审查修复：只有 ReactionTarget 是瞄准射线上的实际首个命中（未被世界/地形遮挡）才优先。
    const glm::vec3 end = origin + dir * range;
    float limit = range;
    auto considerBlock = [&](const std::optional<CombatHit>& opt) {
        if (!opt) return;
        const ResolvedSweep r = resolveSweep(opt, origin, end, dir, range);
        if (r.hit) limit = std::min(limit, r.dist);
    };
    if (query.worldSweep) considerBlock(query.worldSweep(origin, end));
    if (query.terrainSweep) considerBlock(query.terrainSweep(origin, end));
    // 弹体实际还会与敌人/可燃点竞争最近命中：它们挡在前面时 ReactionTarget 不是首命中。
    for (int i = 0; i < actors_.count(); ++i) {
        if (!actors_.alive(i)) continue;
        const EnemyDef* def = actors_.def(i);
        if (!def) continue;
        float t = 0.0f;
        if (sweepSphere(origin, end, actors_.spawn(i).pos + glm::vec3(0.0f, 0.0f, kEnemyCenterZ),
                        def->radius + projectileRadius, t))
            limit = std::min(limit, t * range);
    }
    for (int k = 0; k < ignitables_.count(); ++k) {
        const IgnitableDef* ig = ignitables_.def(k);
        if (!ig) continue;
        float t = 0.0f;
        if (sweepSphere(origin, end, ig->position, ig->radius, t)) limit = std::min(limit, t * range);
    }
    for (const ReactionTarget& target : targets_) {
        const glm::vec3 mn = target.center - target.halfExtents;
        const glm::vec3 mx = target.center + target.halfExtents;
        float t = 0.0f;
        if (!sweepAabb(origin, end, mn, mx, t)) continue;
        if (t * range <= limit + 1.0e-4f) return true;
    }
    return false;
}

bool CombatRuntime::findHomingTarget(Element element, const SpellCastDef& basic, const glm::vec3& origin,
                                     const glm::vec3& dir, const CombatQuery& query, int& outKind,
                                     std::string& outId, glm::vec3& outPos) const
{
    const glm::vec3 dirN = normalizeOr(dir, glm::vec3(0.0f, 1.0f, 0.0f));
    const float range = basic.range;
    const float coneDeg = std::clamp(basic.homingConeDeg, 0.0f, 180.0f);
    const float cosCone = std::cos(coneDeg * kPi / 180.0f);   // 180° 时 cos=-1：完整球面
    bool have = false;
    float bestScore = -1.0e9f;
    std::string bestKey;
    auto consider = [&](int kind, const std::string& id, const glm::vec3& center, float radius) {
        const glm::vec3 delta = center - origin;
        const float d = glm::length(delta);
        if (d <= 1.0e-4f) return;
        if (d > range + radius) return;   // 基础弹射程内
        const float c = glm::dot(delta / d, dirN);
        if (c < cosCone) return;   // 初始方向 ±homingConeDeg 锥内
        if (!channelPathClear(origin, center, radius, query)) return;   // 无碰撞/地形遮挡
        // 评分：s = c - d / (range * 4)；同分按稳定 actor/id 顺序。
        const float score = c - d / std::max(0.001f, range * 4.0f);
        const std::string key = (kind == 1 ? "actor:" : "ignitable:") + id;
        if (!have || score > bestScore + 1.0e-6f ||
            (std::fabs(score - bestScore) <= 1.0e-6f && key < bestKey)) {
            have = true;
            bestScore = score;
            bestKey = key;
            outKind = kind;
            outId = id;
            outPos = center;
        }
    };
    for (int i = 0; i < actors_.count(); ++i) {
        if (!actors_.alive(i) || actors_.invulnerable(i)) continue;
        const EnemyDef* def = actors_.def(i);
        if (!def) continue;
        const ActorSpawn& sp = actors_.spawn(i);
        consider(1, sp.id, sp.pos + glm::vec3(0.0f, 0.0f, kEnemyCenterZ), def->radius);
    }
    if (ignitableData_) {
        for (int k = 0; k < ignitables_.count(); ++k) {
            const IgnitableDef* ig = ignitables_.def(k);
            if (!ig) continue;
            if (!ignitableTargetable(element, ignitables_.state(k), *ig,
                                     ignitables_.hasUnburningSpreadTarget(k)))
                continue;
            consider(2, ig->id, ig->position, ig->radius);
        }
    }
    return have;
}

void CombatRuntime::spawnBasicProjectile(Element element, const SpellCastDef& basic, const glm::vec3& origin,
                                         const glm::vec3& dir, const CombatQuery& query)
{
    Projectile p;
    p.element = element;
    p.pos = origin;
    p.dir = normalizeOr(dir, glm::vec3(0.0f, 1.0f, 0.0f));
    p.speed = basic.projectileSpeed;
    p.radius = basic.projectileRadius;
    p.impactRadius = basic.impactRadius;
    p.traveled = 0.0f;
    p.maxRange = basic.range;
    p.damage = basic.damage;
    p.hasDamage = basic.hasDamage;
    p.appliesStatus = basic.appliesStatus;
    p.homingTurnRadPerSec = basic.homingTurnRadPerSec;
    // P4：基础弹体自动追踪；原始瞄准射线直接命中 ReactionTarget 时手动目标优先，不抢瞄。
    if (basic.homing && basic.homingTurnRadPerSec > 0.0f &&
        !aimRayHitsReactionTarget(origin, p.dir, basic.range, query, basic.projectileRadius)) {
        int kind = 0;
        std::string id;
        glm::vec3 tpos(0.0f);
        if (findHomingTarget(element, basic, origin, p.dir, query, kind, id, tpos)) {
            p.homing = true;
            p.homingKind = kind;
            p.homingId = std::move(id);
            p.homingLastPos = tpos;
        }
    }
    projectiles_.push_back(std::move(p));

    player_.cooldown = basic.cooldown;
    player_.cooldownTotal = basic.cooldown;
}

bool CombatRuntime::tryBeginCharge(Element element)
{
    if (player_.dead || player_.castPhase != CastPhase::Idle || player_.cooldown > 1.0e-4f) return false;
    if (!orbUnlocked(element)) return false;
    if (!magic_ || magic_->findSpell(std::string(elementName(element))) == nullptr) return false;
    startCharge(element);
    return true;
}

void CombatRuntime::startCharge(Element element)
{
    player_.element = element;
    player_.castPhase = CastPhase::Charging;
    player_.chargeTime = 0.0f;
    player_.channelTime = 0.0f;
    player_.cooldown = 0.0f;
    player_.cooldownTotal = 0.0f;
    channelTickAccum_ = 0.0f;
    channelTriggered_.clear();
    // 强化冷却在停止喷射时才开始计时（玩法设计 §3.4 / §8.1）。
}

void CombatRuntime::beginStreamFromCharge()
{
    if (player_.castPhase != CastPhase::Charging) return;
    player_.castPhase = CastPhase::Channeling;
    player_.chargeTime = 0.0f;
    player_.channelTime = 0.0f;
    channelTickAccum_ = 0.0f;
    channelTriggered_.clear();
}

void CombatRuntime::finishChannelStream()
{
    if (player_.castPhase != CastPhase::Channeling) return;
    const SpellDef* spell = currentSpell();
    player_.castPhase = CastPhase::Idle;
    player_.chargeTime = 0.0f;
    player_.channelTime = 0.0f;
    channelTickAccum_ = 0.0f;
    channelTriggered_.clear();
    debugChargeHold_ = false;
    if (spell && spell->charged.cooldown > 0.0f) {
        player_.cooldown = spell->charged.cooldown;
        player_.cooldownTotal = spell->charged.cooldown;
    }
}

void CombatRuntime::cancelCasting()
{
    player_.castPhase = CastPhase::Idle;
    player_.chargeTime = 0.0f;
    player_.channelTime = 0.0f;
    channelTickAccum_ = 0.0f;
    channelTriggered_.clear();
    debugChargeHold_ = false;
    clearWindup();
}

void CombatRuntime::cancelPendingGesture()
{
    clearWindup();
    if (player_.castPhase == CastPhase::Channeling) finishChannelStream();
    else if (player_.castPhase == CastPhase::Charging) cancelCasting();
    syncSnapshot();
}

void CombatRuntime::processMagicGesture(float dt, const CombatTickInput& in, const CombatQuery& /*query*/)
{
    if (player_.dead) {
        cancelCasting();
        return;
    }
    const InputState* input = in.input;
    if (input == nullptr) {
        // headless debugBeginCharge 路径：debugChargeHold_ 视为右键持续按住。
        if (player_.castPhase == CastPhase::Charging && debugChargeHold_) {
            const SpellDef* sp = currentSpell();
            if (!sp) {
                cancelCasting();
                return;
            }
            player_.chargeTime += dt;
            if (player_.chargeTime + kChargeEps >= sp->charged.chargeTime) beginStreamFromCharge();
        }
        return;
    }

    if (player_.castPhase == CastPhase::Idle) {
        // 右键按下边沿开始蓄力（需冷却就绪且有对应宝珠；无宝珠由会话给提示）。
        if (input->pressed(Action::ChargedMagic)) tryBeginCharge(player_.element);
        return;
    }
    if (player_.castPhase == CastPhase::Charging) {
        if (input->released(Action::ChargedMagic) || !input->held(Action::ChargedMagic)) {
            cancelCasting();   // 未满 1.2s 提前松开：不释放、无冷却
            return;
        }
        const SpellDef* sp = currentSpell();
        if (!sp || !orbUnlocked(player_.element)) {
            cancelCasting();
            return;
        }
        // 阶段 C：满蓄后先进入强化前摇（保持 Charging，蓄力条夹在满值），
        // 期间仍须按住右键；松开 / 死亡 / 取消则不喷射且无冷却；到释放帧才进入 Channeling。
        if (windupKind_ == WindupKind::Charged) {
            windupTime_ += dt;
            if (windupTime_ + 1.0e-5f >= windupDuration_) {
                clearWindup();
                beginStreamFromCharge();
            }
            return;
        }
        player_.chargeTime += dt;
        if (player_.chargeTime + kChargeEps >= sp->charged.chargeTime) {
            const int ei = static_cast<int>(player_.element);
            const bool windupOn = windupCfg_.enabled && ei >= 0 && ei < 3 && windupCfg_.charged[ei] > 0.0f;
            if (windupOn) {
                player_.chargeTime = sp->charged.chargeTime;   // 蓄力条保持满值
                windupKind_ = WindupKind::Charged;
                windupTime_ = 0.0f;
                windupDuration_ = windupCfg_.charged[ei];
                windupElement_ = player_.element;
            } else {
                beginStreamFromCharge();
            }
        }
        return;
    }
    if (player_.castPhase == CastPhase::Channeling) {
        // 保持按住持续喷射；松开右键或按键状态丢失时结束喷射并进入强化冷却。
        if (input->released(Action::ChargedMagic) || !input->held(Action::ChargedMagic))
            finishChannelStream();
    }
}

void CombatRuntime::updateChannel(float dt, const CombatTickInput& in, const CombatQuery& query)
{
    const SpellDef* spell = currentSpell();
    if (!spell) {
        cancelCasting();
        return;
    }
    const SpellCastDef& charged = spell->charged;
    const glm::vec3 aimDir = normalizeOr(in.aimDir, glm::vec3(0.0f, 1.0f, 0.0f));

    player_.channelTime += dt;   // 已持续喷射秒数（递增）
    channelTickAccum_ += dt;

    const float interval = charged.tickInterval;
    if (interval > 1.0e-5f) {
        int guard = 0;
        while (channelTickAccum_ + kTickEps >= interval && guard < 4096) {
            channelTickAccum_ -= interval;
            if (channelTickAccum_ < 0.0f) channelTickAccum_ = 0.0f;
            settleChannelTick(charged, in.aimOrigin, aimDir, query);
            ++guard;
        }
    }

    // 仅当达到单次持续喷射安全上限（activeDuration）时自动收束；正常由松开右键触发 finishChannelStream。
    if (player_.channelTime >= charged.activeDuration - 1.0e-5f) {
        finishChannelStream();
        channelTriggered_.clear();
    }
}

void CombatRuntime::settleChannelTick(const SpellCastDef& charged, const glm::vec3& origin,
                                      const glm::vec3& dir, const CombatQuery& query)
{
    const Element element = player_.element;
    const float cosHalf = coneCosHalf(charged);
    const bool hasDmg = charged.hasDamagePerTick || charged.damagePerTick > 0.0f;
    // B11：强化通道目标吸附——若反应目标在严格锥外但处于 +10° 扩展锥内，取最近者方向作为本 tick 方向。
    glm::vec3 useDir = dir;
    if (!targets_.empty()) {
        const float assistHalfDeg = std::min(180.0f, charged.coneAngleDeg * 0.5f + 10.0f);
        const float cosAssist = std::cos(assistHalfDeg * kPi / 180.0f);
        bool found = false;
        float bestDot = -2.0f;
        for (const ReactionTarget& t : targets_) {
            const glm::vec3 v = t.center - origin;
            const float d = glm::length(v);
            const float tr = glm::dot(glm::abs(dir), glm::max(t.halfExtents, glm::vec3(0.0f)));
            if (d > charged.range + tr || d < 1.0e-4f) continue;
            const glm::vec3 td = v / d;
            const float dot = glm::dot(td, dir);
            if (dot >= cosHalf) continue;
            if (dot < cosAssist) continue;
            if (!channelPathClear(origin, t.center, tr, query)) continue;
            if (!found || dot > bestDot) {
                found = true;
                bestDot = dot;
                useDir = td;
            }
        }
    }

    // 锥形内敌人：每 tick 结算一次 damagePerTick + 状态
    const int actorCount = actors_.count();
    for (int i = 0; i < actorCount; ++i) {
        if (!actors_.alive(i)) continue;
        const EnemyDef* def = actors_.def(i);
        if (!def) continue;
        const ActorSpawn& sp = actors_.spawn(i);
        const glm::vec3 center = sp.pos + glm::vec3(0.0f, 0.0f, kEnemyCenterZ);
        // 同时以敌人中心与脚底基准点判定，避免施法原点高度与敌人基准不一致时漏判。
        const bool centerInCone = pointInCone(origin, useDir, charged.range, cosHalf, center, def->radius);
        const bool feetInCone = pointInCone(origin, useDir, charged.range, cosHalf, sp.pos, def->radius);
        const bool inCone = (centerInCone && channelPathClear(origin, center, def->radius, query)) ||
                            (feetInCone && channelPathClear(origin, sp.pos, def->radius, query));
        if (!inCone) continue;
        hitActorWithSpell(i, element, CastTier::Charged, charged.damagePerTick, hasDmg,
                          charged.appliesStatus, useDir);
    }

    // 锥形内反应目标：非 continuous 目标单次通道只触发一次；continuous 目标每 tick 都发出（不去重）。
    for (const ReactionTarget& target : targets_) {
        if (!target.continuous &&
            std::find(channelTriggered_.begin(), channelTriggered_.end(), target.id) !=
                channelTriggered_.end()) {
            continue;
        }
        const glm::vec3 extents = glm::max(target.halfExtents, glm::vec3(0.0f));
        const float targetRadius = glm::dot(glm::abs(useDir), extents);
        if (!pointInConeRadius(origin, useDir, charged.range, cosHalf, target.center, targetRadius)) continue;
        if (!channelPathClear(origin, target.center, targetRadius, query)) continue;
        emitReaction(target, element, CastTier::Charged);
        if (!target.continuous) channelTriggered_.push_back(target.id);
    }

    // P3：锥内可燃点逐个结算（保留多目标 + 各自 LOS；不做最近命中独占）。
    if (ignitableData_) {
        const int igCount = ignitables_.count();
        for (int k = 0; k < igCount; ++k) {
            const IgnitableDef* ig = ignitables_.def(k);
            if (!ig) continue;
            if (!pointInConeRadius(origin, useDir, charged.range, cosHalf, ig->position, ig->radius)) continue;
            if (!channelPathClear(origin, ig->position, ig->radius, query)) continue;
            ignitables_.applyHit(k, element, *ignitableData_);
        }
    }
}

// ---------------------------------------------------------------------------
// 弹体推进与命中
// ---------------------------------------------------------------------------

void CombatRuntime::updateProjectiles(float dt, const CombatQuery& query)
{
    if (projectiles_.empty() || dt <= 0.0f) return;

    std::vector<Projectile> kept;
    kept.reserve(projectiles_.size());

    for (Projectile p : projectiles_) {
        if (p.maxRange <= 0.0f) continue;
        const float remaining = p.maxRange - p.traveled;
        if (remaining <= 1.0e-6f) continue;

        // P4：自动追踪转向（每 tick 最大角速度 homingTurnRadPerSec*dt；速度 / 射程不变）。
        // 目标失效（死亡 / 休眠 / 无敌 / 熄灭 / 卸载）时仅取消追踪，保留最后方向直飞，不重选目标。
        if (p.homing) {
            bool valid = false;
            glm::vec3 targetPos = p.homingLastPos;
            if (p.homingKind == 1) {
                for (int i = 0; i < actors_.count(); ++i) {
                    if (actors_.spawn(i).id != p.homingId) continue;
                    if (actors_.alive(i) && !actors_.invulnerable(i)) {
                        valid = true;
                        targetPos = actors_.spawn(i).pos + glm::vec3(0.0f, 0.0f, kEnemyCenterZ);
                    }
                    break;
                }
            } else if (p.homingKind == 2 && ignitableData_) {
                for (int k = 0; k < ignitables_.count(); ++k) {
                    const IgnitableDef* ig = ignitables_.def(k);
                    if (!ig || ig->id != p.homingId) continue;
                    if (ignitableTargetable(p.element, ignitables_.state(k), *ig,
                                            ignitables_.hasUnburningSpreadTarget(k))) {
                        valid = true;
                        targetPos = ig->position;
                    }
                    break;
                }
            }
            if (valid) {
                p.homingLastPos = targetPos;
                const glm::vec3 cur = normalizeOr(p.dir, glm::vec3(0.0f, 1.0f, 0.0f));
                const glm::vec3 desired = normalizeOr(targetPos - p.pos, cur);
                const float maxTurn = p.homingTurnRadPerSec * dt;
                const float dot = std::clamp(glm::dot(cur, desired), -1.0f, 1.0f);
                const float angle = std::acos(dot);
                if (angle <= 1.0e-5f) {
                    p.dir = desired;
                } else if (angle <= maxTurn) {
                    p.dir = desired;
                } else {
                    const glm::vec3 axis = glm::cross(cur, desired);
                    const float al = glm::length(axis);
                    glm::vec3 n(0.0f);
                    if (al > 1.0e-6f) {
                        n = axis / al;
                    } else {
                        // 共线：同向已在 angle 分支处理；反向（如 180° 锥正后方目标）选稳定正交轴。
                        const glm::vec3 ref = std::fabs(cur.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f)
                                                                       : glm::vec3(1.0f, 0.0f, 0.0f);
                        n = glm::normalize(glm::cross(cur, ref));
                    }
                    const float s = std::sin(maxTurn);
                    const float c = std::cos(maxTurn);
                    const glm::vec3 nd = cur * c + glm::cross(n, cur) * s + n * glm::dot(n, cur) * (1.0f - c);
                    p.dir = normalizeOr(nd, cur);
                }
            } else {
                p.homing = false;
            }
        }

        const glm::vec3 dir = normalizeOr(p.dir, glm::vec3(0.0f, 1.0f, 0.0f));
        float step = p.speed * dt;
        if (step > remaining) step = remaining;
        if (step < 0.0f) step = 0.0f;
        if (step <= 1.0e-7f) {
            kept.push_back(std::move(p));   // 速度为 0 / dt 极小：保留弹体
            continue;
        }

        const glm::vec3 a = p.pos;
        const glm::vec3 b = a + dir * step;

        // G5 导风口：风弹线段进入入口球内且入口前无遮挡时，从弯管出口沿 outletDir 吹出。
        if (p.element == Element::Wind && !query.ducts.empty()) {
            bool warped = false;
            for (const DuctRedirectDef& d : query.ducts) {
                if (!d.enabled || d.inletRadius <= 0.1f) continue;
                const glm::vec3 ab = b - a;
                const float abLen2 = glm::dot(ab, ab);
                float u = abLen2 > 1.0e-8f ? glm::dot(d.inlet - a, ab) / abLen2 : 0.0f;
                u = std::clamp(u, 0.0f, 1.0f);
                const glm::vec3 closest = a + ab * u;
                if (glm::length(closest - d.inlet) > d.inletRadius) continue;
                // 入口接触点（沿行进方向球面交点近似），用于检查入口前是否被墙/柱挡住
                const glm::vec3 mouthPt = a + ab * std::max(0.0f, u - 0.15f);
                if (query.worldSweep) {
                    if (auto wh = query.worldSweep(a, mouthPt); wh.has_value()) continue;
                }
                const glm::vec3 outDir = glm::length(d.outletDir) > 1.0e-5f
                    ? glm::normalize(d.outletDir) : glm::vec3(0.0f, 1.0f, 0.0f);
                p.pos = d.outlet + outDir * 0.35f;
                p.dir = outDir;
                p.homing = false;   // 出管后沿弯管方向直飞，不被追踪拉回柱前
                p.traveled = p.maxRange - std::max(0.0f, p.maxRange - p.traveled) * d.rangeEfficiency;
                kept.push_back(std::move(p));
                warped = true;
                break;
            }
            if (warped) continue;
        }

        struct BestHit {
            bool valid = false;
            int kind = 0;   // 1 world, 2 terrain, 3 enemy, 4 reaction target
            float dist = 0.0f;
            glm::vec3 point{0.0f};
            glm::vec3 normal{0.0f, 0.0f, 1.0f};
            int target = -1;
        } best;

        auto consider = [&best](int kind, float dist, const glm::vec3& point, const glm::vec3& normal, int target) {
            if (!best.valid || dist < best.dist) {
                best.valid = true;
                best.kind = kind;
                best.dist = dist;
                best.point = point;
                best.normal = normal;
                best.target = target;
            }
        };

        // 1) 世界碰撞
        if (query.worldSweep) {
            const ResolvedSweep r = resolveSweep(query.worldSweep(a, b), a, b, dir, step);
            if (r.hit) consider(1, r.dist, r.point, r.normal, -1);
        }
        // 2) 地形碰撞
        if (query.terrainSweep) {
            const ResolvedSweep r = resolveSweep(query.terrainSweep(a, b), a, b, dir, step);
            if (r.hit) consider(2, r.dist, r.point, r.normal, -1);
        }
        // 3) 敌人球体（球心 = spawn.pos + (0,0,0.9)，半径 = def->radius + 弹体半径）
        const int actorCount = actors_.count();
        for (int i = 0; i < actorCount; ++i) {
            if (!actors_.alive(i)) continue;
            const EnemyDef* def = actors_.def(i);
            if (!def) continue;
            const glm::vec3 center = actors_.spawn(i).pos + glm::vec3(0.0f, 0.0f, kEnemyCenterZ);
            float t = 0.0f;
            if (!sweepSphere(a, b, center, def->radius + p.radius, t)) continue;
            consider(3, t * step, center, -dir, -1);   // 敌人命中点 = 敌人球心
        }
        // 4) 反应目标 AABB（slab 求交）
        for (int k = 0; k < static_cast<int>(targets_.size()); ++k) {
            const ReactionTarget& target = targets_[static_cast<std::size_t>(k)];
            const glm::vec3 mn = target.center - target.halfExtents;
            const glm::vec3 mx = target.center + target.halfExtents;
            float t = 0.0f;
            if (!sweepAabb(a, b, mn, mx, t)) continue;
            const glm::vec3 point = a + (b - a) * t;
            consider(4, t * step, point, -dir, k);
        }
        // 5) P3：可燃点球体（与上述候选共同竞争同一段飞行的最近命中）
        for (int k = 0; k < ignitables_.count(); ++k) {
            const IgnitableDef* ig = ignitables_.def(k);
            if (!ig) continue;
            float t = 0.0f;
            if (!sweepSphere(a, b, ig->position, ig->radius, t)) continue;
            const glm::vec3 point = a + (b - a) * t;
            consider(5, t * step, point, -dir, k);
        }

        p.traveled += step;
        if (!best.valid) {
            p.pos = b;
            if (p.traveled >= p.maxRange - 1.0e-5f) {
                // 射程耗尽：仍发出终结事件（用于末端消散特效）。
                ProjectileImpactEvent ev;
                ev.element = p.element;
                ev.tier = CastTier::Basic;
                ev.pos = p.pos;
                ev.dir = dir;
                ev.normal = -dir;
                ev.kind = 0;
                projectileImpactEvents_.push_back(std::move(ev));
                continue;   // 射程耗尽，移除
            }
            kept.push_back(std::move(p));
            continue;
        }

        // 命中处理（最近命中）：命中即移除弹体
        p.pos = best.point;
        {
            ProjectileImpactEvent ev;
            ev.element = p.element;
            ev.tier = CastTier::Basic;
            ev.pos = best.point;
            ev.dir = dir;
            ev.normal = best.normal;
            ev.kind = best.kind;
            projectileImpactEvents_.push_back(std::move(ev));
        }
        if (best.kind == 4 && best.target >= 0 && best.target < static_cast<int>(targets_.size())) {
            emitReaction(targets_[static_cast<std::size_t>(best.target)], p.element, CastTier::Basic);
        }
        if (best.kind == 5 && ignitableData_) {
            // P3：可燃点命中（基础弹体）：火点燃 / 水熄灭 / 风扩散；弹体在命中点终止。
            ignitables_.applyHit(best.target, p.element, *ignitableData_);
        }
        // 世界 / 地形 / 敌人 / 反应目标 / 可燃点：在命中点按 impactRadius 结算敌人（主目标 + 溅射，每敌一次）
        applyProjectileSplash(p, best.point, &query);
    }

    projectiles_.swap(kept);
}

void CombatRuntime::applyProjectileSplash(const Projectile& projectile, const glm::vec3& hitPoint,
                                           const CombatQuery* query)
{
    const int actorCount = actors_.count();
    const glm::vec3 splashEye = hitPoint + glm::vec3(0.0f, 0.0f, 0.12f);
    for (int i = 0; i < actorCount; ++i) {
        if (!actors_.alive(i)) continue;
        const EnemyDef* def = actors_.def(i);
        if (!def) continue;
        const glm::vec3 center = actors_.spawn(i).pos + glm::vec3(0.0f, 0.0f, kEnemyCenterZ);
        if (glm::distance(hitPoint, center) > projectile.impactRadius + def->radius) continue;
        if (query) {
            if (query->worldSweep && query->worldSweep(splashEye, center).has_value()) continue;
            if (query->terrainSweep && query->terrainSweep(splashEye, center).has_value()) continue;
        }
        hitActorWithSpell(i, projectile.element, CastTier::Basic, projectile.damage, projectile.hasDamage,
                          projectile.appliesStatus, projectile.dir);
    }
}

void CombatRuntime::hitActorWithSpell(int index, Element element, CastTier tier, float damage,
                                      bool hasDamage, const std::string& statusId,
                                      const glm::vec3& attackDir)
{
    // 无敌目标（Boss 未开战 / 演出中）：免伤免状态，不产生命中事件（含灼烧状态不被施加）。
    if (actors_.invulnerable(index)) return;
    // M3 Knight 正面盾：未硬直（未破盾）时，正面（入射方向与朝向夹角 < frontAngleDeg）
    // 的水/火命中被挡下：免伤免状态，仅发出 blocked 事件。风不在 blocks 列表内，照常命中并破盾硬直。
    const EnemyDef* def = actors_.def(index);
    if (def && def->shield.enabled && actors_.alive(index) && !actors_.staggered(index)) {
        const unsigned bit = 1u << static_cast<unsigned>(element);
        if ((def->shield.blocksMask & bit) != 0u) {
            const ActorSpawn& sp = actors_.spawn(index);
            glm::vec3 facing(std::sin(sp.yaw), -std::cos(sp.yaw), 0.0f);
            glm::vec3 toAttacker = normalizeOr(glm::vec3(-attackDir.x, -attackDir.y, 0.0f),
                                               glm::vec3(0.0f, -1.0f, 0.0f));
            const float cosLim = std::cos(def->shield.frontAngleDeg * kPi / 180.0f);
            if (glm::dot(facing, toAttacker) >= cosLim) {
                EnemyHitEvent ev;
                ev.actorIndex = index;
                ev.element = element;
                ev.tier = tier;
                ev.damage = 0.0f;
                ev.blocked = true;
                ev.died = false;
                ev.staggered = actors_.staggered(index);
                ev.wet = actors_.wet(index);
                ev.burning = actors_.burning(index);
                ev.pos = sp.pos;
                enemyHitEvents_.push_back(std::move(ev));
                return;
            }
        }
    }

    // M6 元素连携（reactions.json combos，参考魔女之旅的元素反应）：
    // - 水火蒸发（water_fire_douse.bonusDamage）：水命中灼烧 / 火命中水湿 → 清除状态 + 追加蒸发伤害；
    // - 风助火势（wind_fire_downwind.spreadRadius）：风命中灼烧 → 刷新灼烧并蔓延到附近敌人。
    const bool wasWet = actors_.wet(index);
    const bool wasBurning = actors_.burning(index);
    int combo = 0;
    if (element == Element::Water && wasBurning) combo = 1;
    else if (element == Element::Fire && wasWet) combo = 1;
    else if (element == Element::Wind && wasBurning) combo = 2;
    float bonusDamage = 0.0f;
    float spreadRadius = 0.0f;
    if (magic_) {
        for (const ComboDef& c : magic_->combos()) {
            if (combo == 1 && c.id == "water_fire_douse" && c.hasBonusDamage) bonusDamage = c.bonusDamage;
            if (combo == 2 && c.id == "wind_fire_downwind" && c.hasSpreadRadius) spreadRadius = c.spreadRadius;
        }
    }
    const bool hitsMode = def && def->hitsMode;

    ActorDamageResult res;
    // M3 伤害门：窗口内对普通 HP 敌人限制伤害总量；hitsMode（Shade）不受限。
    float damageToApply = hasDamage ? (damage + (hitsMode ? 0.0f : bonusDamage)) : 0.0f;
    bool applyDamage = hasDamage && damageToApply > 0.0f;
    const bool gated = damageGateRemaining_ >= 0.0f && !hitsMode;
    bool gatedBlocked = false;
    if (applyDamage && gated) {
        damageToApply = std::min(damageToApply, std::max(0.0f, damageGateRemaining_));
        if (damageToApply <= 1.0e-5f) {
            applyDamage = false;
            damageToApply = 0.0f;
            gatedBlocked = true;   // A2：本次命中被护盾伤害门完全拦截
        }
    }
    if (applyDamage) {
        res = actors_.applyHit(index, element, damageToApply);
        if (res.hit && gated) damageGateRemaining_ = std::max(0.0f, damageGateRemaining_ - res.damageDealt);
    }
    if (!statusId.empty() && magic_) {
        if (const ElementStatusDef* status = magic_->findStatus(statusId)) actors_.applyStatus(index, *status);
    }
    int spreadTargets = 0;
    if (combo == 1) {
        // 蒸发：吸收掉水湿与灼烧两种状态（水汽散尽，目标恢复干燥）。
        actors_.clearWet(index);
        actors_.clearBurn(index);
    } else if (combo == 2 && magic_) {
        if (const ElementStatusDef* burn = magic_->findStatus("burn")) {
            actors_.applyStatus(index, *burn);   // 风助火势：刷新主目标灼烧
            if (spreadRadius > 0.0f) {
                const glm::vec3 origin = actors_.spawn(index).pos;
                const int count = actors_.count();
                for (int j = 0; j < count; ++j) {
                    if (j == index || !actors_.alive(j) || actors_.invulnerable(j)) continue;
                    const glm::vec3 d = actors_.spawn(j).pos - origin;
                    if (d.x * d.x + d.y * d.y > spreadRadius * spreadRadius) continue;
                    if (actors_.wet(j)) continue;   // 水湿目标不可燃
                    actors_.applyStatus(j, *burn);
                    ++spreadTargets;
                }
            }
        }
    }

    EnemyHitEvent ev;
    ev.actorIndex = index;
    ev.element = element;
    ev.tier = tier;
    ev.damage = (applyDamage && !hitsMode) ? damageToApply : 0.0f;
    ev.died = res.died;
    ev.staggered = actors_.staggered(index);
    ev.wet = actors_.wet(index);
    ev.burning = actors_.burning(index);
    ev.combo = combo;
    ev.spreadTargets = spreadTargets;
    ev.pos = actors_.spawn(index).pos;
    ev.gated = gatedBlocked;
    enemyHitEvents_.push_back(std::move(ev));
}

void CombatRuntime::emitReaction(const ReactionTarget& target, Element element, CastTier tier)
{
    if (!magic_) return;
    const ReactionDef* reaction = magic_->findReaction(target.reaction);
    if (!reaction) return;

    ReactionEvent ev;
    ev.targetId = target.id;
    ev.reactionId = target.reaction;
    ev.action = reaction->action(element, tier);
    ev.part = target.part;
    ev.element = element;
    ev.tier = tier;
    reactionEvents_.push_back(std::move(ev));
}

// ---------------------------------------------------------------------------
// 调试 / 自检入口
// ---------------------------------------------------------------------------

void CombatRuntime::debugDamagePlayerHalf(int half)
{
    // 走完整受击逻辑：受无敌帧限制（连续扣血请间隔 > hurtInvulnerable，或用 debugSetHp）。
    damagePlayer(half);
    syncSnapshot();
}

void CombatRuntime::setDamageGate(float cap)
{
    damageGateRemaining_ = cap;
}

bool CombatRuntime::tryEnemyHitPlayer(float halfDamage, const glm::vec3& dir, float knockbackSpeed)
{
    if (player_.dead) return false;
    const int half = static_cast<int>(std::lround(halfDamage));
    if (half <= 0) return false;
    if (!damagePlayer(half)) return false;
    if (!player_.dead && data_) {
        const PlayerDef& pd = data_->player();
        const float speed = knockbackSpeed > 0.0f ? knockbackSpeed : pd.knockbackSpeed;
        player_.knockbackVel = normalizeOr(glm::vec3(dir.x, dir.y, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f)) * speed;
        knockbackTime_ = pd.knockbackDuration;
    }
    syncSnapshot();
    return true;
}

void CombatRuntime::debugGrantOrbs(unsigned mask)
{
    debugOrbMask_ = mask;
    lastOrbMask_ = mask;   // 同步清除上一次 tick 遗留的有效掩码，避免 debug 路径读到过期宝珠
}

bool elementFromHotkeySlot(int slot, Element& out)
{
    switch (slot) {
    case 1: out = Element::Wind; return true;
    case 2: out = Element::Water; return true;
    case 3: out = Element::Fire; return true;
    default: return false;
    }
}

void CombatRuntime::applyExternalEnemyDamage(int actorIndex, Element element, CastTier tier,
                                             float damage, const std::string& statusId,
                                             float pushX, float pushY, float dt)
{
    if (actorIndex < 0 || actorIndex >= actors_.count() || !actors_.alive(actorIndex)) return;
    const EnemyDef* def = actors_.def(actorIndex);
    if (actors_.invulnerable(actorIndex)) return;
    const bool hitsMode = def && def->hitsMode;
    // 对 Shade（hitsMode 按次数消散）：场 tick 不刷命中次数，只施加状态（如火 status 不烧伤 Shade 属现有规则）。
    const bool applyDmg = !hitsMode && damage > 1.0e-5f;
    const glm::vec3 push(pushX, pushY, 0.0f);
    glm::vec3 atkDir = push;
    if (glm::length(atkDir) < 1.0e-4f) atkDir = glm::vec3(0.0f, -1.0f, 0.0f);
    else atkDir = glm::normalize(atkDir);
    hitActorWithSpell(actorIndex, element, tier, applyDmg ? damage : 0.0f, applyDmg, statusId, atkDir);
    const float pl = std::sqrt(pushX * pushX + pushY * pushY);
    if (pl > 1.0e-3f && !(def && def->boss.defined) && !actors_.invulnerable(actorIndex)) {
        actors_.applyKnockback(actorIndex, push / pl, pl, std::max(dt, 0.1f));
    }
}

void CombatRuntime::removeProjectilesByIndices(const std::vector<int>& indices)
{
    if (indices.empty() || projectiles_.empty()) return;
    std::vector<char> kill(projectiles_.size(), 0);
    for (int idx : indices)
        if (idx >= 0 && idx < static_cast<int>(projectiles_.size())) kill[static_cast<size_t>(idx)] = 1;
    std::vector<Projectile> keep;
    keep.reserve(projectiles_.size());
    for (size_t i = 0; i < projectiles_.size(); ++i)
        if (!kill[i]) keep.push_back(std::move(projectiles_[i]));
    projectiles_.swap(keep);
}

void CombatRuntime::startChargedCooldown(Element e, float duration)
{
    const int ei = static_cast<int>(e);
    if (ei < 0 || ei >= 3 || !(duration > 0.0f)) return;
    chargedCooldownDur_[ei] = duration;
    chargedCooldown_[ei] = duration;
}

void CombatRuntime::clearAllChargedCooldowns()
{
    for (int i = 0; i < 3; ++i) chargedCooldown_[i] = 0.0f;
}

bool CombatRuntime::tryDodge(const glm::vec2& moveDirWorld, bool grounded, float playerYaw)
{
    const PlayerDef pd = data_ ? data_->player() : PlayerDef{};
    if (player_.dead || dodgeCooldownRemaining_ > 1.0e-4f || player_.dodging) return false;
    if (!grounded && dodgeAirUsed_) return false;
    glm::vec2 dir = moveDirWorld;
    if (glm::length(dir) < 1.0e-4f) dir = glm::vec2(std::sin(playerYaw), -std::cos(playerYaw));
    if (glm::length(dir) < 1.0e-4f) dir = glm::vec2(0.0f, -1.0f);
    dodgeDir_ = glm::normalize(dir);
    dodgeCooldownRemaining_ = pd.dodgeCooldown;
    dodgeInvulnRemaining_ = pd.dodgeInvuln;
    dodgeElapsed_ = 0.0f;
    player_.dodging = true;
    player_.dodgeRemaining = pd.dodgeDuration;
    if (!grounded) dodgeAirUsed_ = true;
    clearWindup();
    if (player_.castPhase != CastPhase::Idle) cancelCasting();
    debugChargeHold_ = false;
    justDodged_ = true;
    return true;
}

void CombatRuntime::cancelDodge()
{
    player_.dodging = false;
    player_.dodgeRemaining = 0.0f;
    dodgeElapsed_ = 0.0f;
    dodgeStepDisp_ = glm::vec2(0.0f);
    dodgeGravityMul_ = 1.0f;
    dodgeInvulnRemaining_ = 0.0f;
}

bool CombatRuntime::selectElement(Element element)
{
    if (player_.dead || player_.castPhase != CastPhase::Idle ||
        windupKind_ != WindupKind::None)
        return false;
    player_.element = element;
    syncSnapshot();
    return true;
}

void CombatRuntime::debugSetHp(int hpHalf)
{
    const int maxHp = player_.maxHpHalf > 0 ? player_.maxHpHalf : 10;
    player_.hpHalf = std::clamp(hpHalf, 0, maxHp);
    if (player_.hpHalf <= 0) {
        player_.hpHalf = 0;
        if (!player_.dead) onPlayerDied();
    }
    syncSnapshot();
}

void CombatRuntime::setMaxHpHalf(int half)
{
    if (half < 2) half = 2;
    const int raised = (half % 2) ? half + 1 : half;
    if (raised <= player_.maxHpHalf) return;
    // 上限提升即视为一次奖励：把新增的半心一并回满，避免「多一颗心但是空的」的观感。
    player_.maxHpHalf = raised;
    player_.hpHalf = raised;
    if (player_.hpHalf > 0) player_.dead = false;
    syncSnapshot();
}

void CombatRuntime::debugCastBasic(Element element, const glm::vec3& origin, const glm::vec3& dir)
{
    debugCastBasicWithQuery(element, origin, dir, CombatQuery{});
    syncSnapshot();
}

void CombatRuntime::debugCastBasicWithQuery(Element element, const glm::vec3& origin,
                                            const glm::vec3& dir, const CombatQuery& query)
{
    if (player_.dead || player_.castPhase != CastPhase::Idle) return;
    player_.element = element;
    tryBasicCast(element, origin, dir, query);
    syncSnapshot();
}

void CombatRuntime::debugBeginCharge(Element element)
{
    if (player_.dead) return;
    if (tryBeginCharge(element)) debugChargeHold_ = true;
    syncSnapshot();
}

void CombatRuntime::debugReleaseCharge()
{
    debugChargeHold_ = false;
    if (player_.castPhase == CastPhase::Charging) cancelCasting();
    else if (player_.castPhase == CastPhase::Channeling) finishChannelStream();
    syncSnapshot();
}

// ---------------------------------------------------------------------------
// 事件队列 / 快照
// ---------------------------------------------------------------------------

std::vector<ReactionEvent> CombatRuntime::drainReactionEvents()
{
    std::vector<ReactionEvent> out;
    out.swap(reactionEvents_);
    return out;
}

std::vector<EnemyHitEvent> CombatRuntime::drainEnemyHitEvents()
{
    std::vector<EnemyHitEvent> out;
    out.swap(enemyHitEvents_);
    return out;
}

std::vector<ProjectileImpactEvent> CombatRuntime::drainProjectileImpactEvents()
{
    std::vector<ProjectileImpactEvent> out;
    out.swap(projectileImpactEvents_);
    return out;
}

void CombatRuntime::syncSnapshot()
{
    player_.invulnerable = hurtInvuln_;
    player_.windingUp = windupKind_ != WindupKind::None;
    player_.windupTime = windupTime_;
    player_.windupDuration = windupDuration_;
    player_.windupTier = windupKind_ == WindupKind::Charged ? 1 : 0;
    player_.windupElement = static_cast<std::uint8_t>(windupElement_);
    snapshot_.player = player_;
    snapshot_.projectiles = projectiles_;
}

} // namespace game
