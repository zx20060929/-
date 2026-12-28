#include "game/actor.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace game {

namespace {

// Fallback definition for unknown enemy kinds (keeps def() valid and harmless).
const EnemyDef& fallbackEnemyDef()
{
    static const EnemyDef kFallback = [] {
        EnemyDef def;
        def.kind = "";
        def.hp = 1.0f;
        def.hitsMode = false;
        def.sameElementHits = 1;
        def.otherElementHits = 2;
        def.radius = 0.5f;
        def.contactDamageHalf = 0.0f;
        def.contactCooldown = 1.0f;
        def.knockback = 0.0f;
        return def;
    }();
    return kFallback;
}

bool fortressElement(const ActorSpawn& spawn, Element& out)
{
    return parseElement(spawn.element, out);
}

void stepTimer(float& value, float dt)
{
    if (value > 0.0f) {
        value = std::max(0.0f, value - dt);
    }
}

} // namespace

void ActorRuntime::loadScene(const std::vector<ActorSpawn>& spawns, const CombatData& data)
{
    actors_.clear();
    actors_.reserve(spawns.size());
    for (const ActorSpawn& s : spawns) {
        Actor a;
        a.spawn = s;
        const EnemyDef* found = data.findEnemy(s.kind);
        a.def = found ? found : &fallbackEnemyDef();
        a.hp = a.def->hp;
        a.alive = true;
        a.dormant = s.dormant;
        a.initialDormant = s.dormant;
        a.initialPos = s.pos;
        a.initialYaw = s.yaw;
        a.sameHitsTaken = 0;
        a.otherHitsTaken = 0;
        a.status = ActorStatus{};
        a.contactCooldown = 0.0f;
        a.hitAlertTime = 0.0f;
        a.knockbackVel = glm::vec3(0.0f);
        a.knockbackTime = 0.0f;
        a.invulnerable = false;
        a.contactDamageDisabled = false;
        a.variantNode.clear();
        if (a.def->hitsMode) {
            Element fort = Element::Wind;
            if (!fortressElement(s, fort)) fort = Element::Wind;
            switch (fort) {
            case Element::Wind: a.variantNode = a.def->variantWind; break;
            case Element::Water: a.variantNode = a.def->variantWater; break;
            case Element::Fire: a.variantNode = a.def->variantFire; break;
            }
        }
        actors_.push_back(std::move(a));
    }
}

void ActorRuntime::resetAfterRespawn()
{
    for (Actor& a : actors_) {
        a.alive = true;
        a.dormant = a.initialDormant;
        a.spawn.pos = a.initialPos;
        a.spawn.yaw = a.initialYaw;
        a.hp = a.def ? a.def->hp : fallbackEnemyDef().hp;
        a.sameHitsTaken = 0;
        a.otherHitsTaken = 0;
        a.status = ActorStatus{};
        a.contactCooldown = 0.0f;
        a.hitAlertTime = 0.0f;
        a.knockbackVel = glm::vec3(0.0f);
        a.knockbackTime = 0.0f;
        a.invulnerable = false;
        a.contactDamageDisabled = false;
    }
}

void ActorRuntime::setPose(int index, const glm::vec3& pos, float yaw)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    actors_[index].spawn.pos = pos;
    actors_[index].spawn.yaw = yaw;
}

void ActorRuntime::setDormant(int index, bool dormant)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    Actor& a = actors_[index];
    a.dormant = dormant;
    if (dormant) {
        a.alive = true;
        a.hp = a.def ? a.def->hp : fallbackEnemyDef().hp;
        a.sameHitsTaken = 0;
        a.otherHitsTaken = 0;
        a.status = ActorStatus{};
        a.contactCooldown = 0.0f;
        a.hitAlertTime = 0.0f;
        a.knockbackVel = glm::vec3(0.0f);
        a.knockbackTime = 0.0f;
        a.spawn.pos = a.initialPos;
        a.spawn.yaw = a.initialYaw;
    }
    a.contactDamageDisabled = false;
}

bool ActorRuntime::dormant(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return false;
    return actors_[index].dormant;
}

void ActorRuntime::setInvulnerable(int index, bool invulnerable)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    actors_[index].invulnerable = invulnerable;
}

bool ActorRuntime::invulnerable(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return false;
    return actors_[index].invulnerable;
}

int ActorRuntime::aliveCount() const
{
    int n = 0;
    for (const Actor& a : actors_) {
        if (a.alive && !a.dormant) ++n;
    }
    return n;
}

ActorDamageResult ActorRuntime::applyHit(int index, Element element, float damage)
{
    ActorDamageResult result;
    if (index < 0 || index >= static_cast<int>(actors_.size())) return result;
    Actor& a = actors_[index];
    if (!a.alive || a.dormant || a.invulnerable) return result;

    result.hit = true;
    a.hitAlertTime = 2.0f;   // B3：受击警觉 2s
    const EnemyDef& d = a.def ? *a.def : fallbackEnemyDef();

    if (d.hitsMode) {
        Element fort;
        const bool same = fortressElement(a.spawn, fort) && element == fort;
        if (same) {
            ++a.sameHitsTaken;
            if (a.sameHitsTaken >= d.sameElementHits) {
                a.alive = false;
                a.contactDamageDisabled = false;
                result.died = true;
            }
        } else {
            ++a.otherHitsTaken;
            if (a.otherHitsTaken >= d.otherElementHits) {
                a.alive = false;
                a.contactDamageDisabled = false;
                result.died = true;
            }
        }
        result.damageDealt = 0.0f;
        return result;
    }

    if (damage > 0.0f) {
        const float dealt = std::min(damage, std::max(a.hp, 0.0f));
        a.hp = std::max(0.0f, a.hp - damage);
        result.damageDealt = dealt;
        if (a.hp <= 0.0f) {
            a.alive = false;
            a.contactDamageDisabled = false;
            result.died = true;
        }
    }
    return result;
}

void ActorRuntime::applyStatus(int index, const ElementStatusDef& status)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    Actor& a = actors_[index];
    if (!a.alive || a.dormant) return;

    // 硬直（wind_stagger）：已处于硬直或刚结束的短暂免疫期内不再刷新/重新施加，
    // 避免连续风弹把杂兵无限锁在硬直里（B3 审查修复）。
    if (status.stagger) {
        if (a.status.staggerTime <= 0.0f && a.status.staggerImmunity <= 0.0f) {
            a.status.staggerTime = status.duration;
        }
    }

    // 水湿减速（wet）
    if (status.slowPercent > 0.0f) {
        a.status.wetTime = status.duration;
        a.status.wetSlowMul = 1.0f - status.slowPercent / 100.0f;
        if (status.extinguishesBurning) {
            a.status.burnTime = 0.0f;
            a.status.burnTickAccum = 0.0f;
        }
    }

    // 灼烧（burn）：被激活的 blockedByStatus 拒绝；否则刷新时长，不重置累积器
    if (status.damagePerSecond > 0.0f) {
        bool blocked = false;
        if (!status.blockedByStatus.empty() && status.blockedByStatus == "wet" && a.status.wetTime > 0.0f) {
            blocked = true;
        }
        if (!blocked) {
            a.status.burnTime = status.duration;
        }
    }
}

std::vector<int> ActorRuntime::tick(float dt, const MagicData& magic, float dotCap, float* dotConsumed)
{
    std::vector<int> diedByDot;
    if (dt <= 0.0f) return diedByDot;

    const ElementStatusDef* burnDef = magic.findStatus("burn");
    const float burnDps = burnDef ? burnDef->damagePerSecond : 0.0f;
    // 60Hz 固定步长下 60 * (1/60) 存在浮点误差，用 epsilon 保证整秒恰好结算。
    const float kTickEps = 1e-4f;
    // 伤害门剩余额度（dotCap >= 0 时启用；跨 actor 共享，Boss 窗口内由 CombatRuntime 递减）。
    float capRemaining = dotCap;

    for (int i = 0; i < static_cast<int>(actors_.size()); ++i) {
        Actor& a = actors_[i];

        if (a.contactCooldown > 0.0f) {
            a.contactCooldown = std::max(0.0f, a.contactCooldown - dt);
        }
        if (a.hitAlertTime > 0.0f) {
            a.hitAlertTime = std::max(0.0f, a.hitAlertTime - dt);
        }

        if (a.status.staggerImmunity > 0.0f) {
            a.status.staggerImmunity = std::max(0.0f, a.status.staggerImmunity - dt);
        }
        if (a.status.staggerTime > 0.0f) {
            a.status.staggerTime = std::max(0.0f, a.status.staggerTime - dt);
            if (a.status.staggerTime <= 0.0f) a.status.staggerImmunity = 0.35f;
        }

        if (a.status.wetTime > 0.0f) {
            a.status.wetTime = std::max(0.0f, a.status.wetTime - dt);
            if (a.status.wetTime <= 0.0f) {
                a.status.wetTime = 0.0f;
                a.status.wetSlowMul = 1.0f;
            }
        }

        if (a.status.burnTime > 0.0f) {
            a.status.burnTime = std::max(0.0f, a.status.burnTime - dt);
            a.status.burnTickAccum += dt;

            const EnemyDef& d = a.def ? *a.def : fallbackEnemyDef();
            // hitsMode（Shade）不折算 DoT 伤害，仅计时（保持原行为）。
            if (!d.hitsMode) {
                // 先按累积时间结算满 1s 的 DoT tick（stepTimer 之后结算，3s 灼烧恰好 3 次）。
                // 无敌期间照常消耗累积器（不结算伤害），避免解除无敌后一次性补扣多秒灼烧。
                while (a.status.burnTickAccum >= 1.0f - kTickEps) {
                    a.status.burnTickAccum = std::max(0.0f, a.status.burnTickAccum - 1.0f);
                    if (!a.alive) break;
                    if (a.invulnerable) continue;
                    // DoT 与直接命中同样受伤害门约束（否则护盾阶段可被灼烧磨死）。
                    float dmg = burnDps;
                    if (capRemaining >= 0.0f) dmg = std::min(dmg, std::max(0.0f, capRemaining));
                    if (dmg > 1.0e-5f) {
                        a.hp = std::max(0.0f, a.hp - dmg);
                        if (capRemaining >= 0.0f) capRemaining = std::max(0.0f, capRemaining - dmg);
                        if (dotConsumed) *dotConsumed += dmg;
                        if (a.hp <= 0.0f) {
                            a.alive = false;
                            diedByDot.push_back(i);
                            break;
                        }
                    }
                }
            }

            // 灼烧结束：清除残留累积，防止下次点燃立即结算。
            if (a.status.burnTime <= 0.0f) {
                a.status.burnTime = 0.0f;
                a.status.burnTickAccum = 0.0f;
            }
        }
    }

    return diedByDot;
}

bool ActorRuntime::hitAlerted(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return false;
    return actors_[index].hitAlertTime > 0.0f;
}

bool ActorRuntime::consumeContactHit(int index)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return false;
    Actor& a = actors_[index];
    if (!a.alive || a.dormant || a.contactDamageDisabled) return false;
    const EnemyDef& d = a.def ? *a.def : fallbackEnemyDef();
    if (d.contactDamageHalf <= 0.0f) return false;
    if (a.contactCooldown > 0.0f) return false;
    a.contactCooldown = d.contactCooldown;
    return true;
}

void ActorRuntime::applyKnockback(int index, const glm::vec3& dir, float speed, float duration)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    Actor& a = actors_[index];
    if (!a.alive || a.dormant || a.invulnerable) return;
    if (speed <= 0.0f || duration <= 0.0f) return;
    glm::vec2 h(dir.x, dir.y);
    const float len = glm::length(h);
    if (len < 1.0e-5f) return;
    h /= len;
    a.knockbackVel = glm::vec3(h.x, h.y, 0.0f) * speed;
    a.knockbackTime = std::max(a.knockbackTime, duration);
}

void ActorRuntime::tickKnockback(float dt)
{
    if (!(dt > 0.0f)) return;
    for (Actor& a : actors_) {
        if (a.knockbackTime <= 0.0f) continue;
        if (!a.alive || a.dormant) {
            a.knockbackTime = 0.0f;
            a.knockbackVel = glm::vec3(0.0f);
            continue;
        }
        const float step = std::min(dt, a.knockbackTime);
        a.spawn.pos += a.knockbackVel * step;
        a.knockbackTime = std::max(0.0f, a.knockbackTime - dt);
        if (a.knockbackTime <= 0.0f) a.knockbackVel = glm::vec3(0.0f);
    }
}

bool ActorRuntime::alive(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return false;
    return actors_[index].alive && !actors_[index].dormant;
}

float ActorRuntime::hp(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return 0.0f;
    const Actor& a = actors_[index];
    if (a.def && a.def->hitsMode) return 0.0f;
    return a.hp;
}

int ActorRuntime::sameHitsTaken(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return 0;
    return actors_[index].sameHitsTaken;
}

int ActorRuntime::otherHitsTaken(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return 0;
    return actors_[index].otherHitsTaken;
}

float ActorRuntime::speedMultiplier(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return 1.0f;
    const Actor& a = actors_[index];
    if (a.status.staggerTime > 0.0f) return 0.0f;
    if (a.status.wetTime > 0.0f) return a.status.wetSlowMul;
    return 1.0f;
}

bool ActorRuntime::staggered(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return false;
    return actors_[index].status.staggerTime > 0.0f;
}

bool ActorRuntime::wet(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return false;
    return actors_[index].status.wetTime > 0.0f;
}

bool ActorRuntime::burning(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return false;
    return actors_[index].status.burnTime > 0.0f;
}

void ActorRuntime::clearWet(int index)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    actors_[index].status.wetTime = 0.0f;
    actors_[index].status.wetSlowMul = 1.0f;
}

void ActorRuntime::clearBurn(int index)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    actors_[index].status.burnTime = 0.0f;
    actors_[index].status.burnTickAccum = 0.0f;
}

const ActorSpawn& ActorRuntime::spawn(int index) const
{
    static const ActorSpawn kEmpty;
    if (index < 0 || index >= static_cast<int>(actors_.size())) return kEmpty;
    return actors_[index].spawn;
}

const EnemyDef* ActorRuntime::def(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return nullptr;
    return actors_[index].def;
}

const std::string& ActorRuntime::variantNode(int index) const
{
    static const std::string kEmpty;
    if (index < 0 || index >= static_cast<int>(actors_.size())) return kEmpty;
    return actors_[index].variantNode;
}

void ActorRuntime::applyStunSeconds(int index, float seconds, float immunity)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    Actor& a = actors_[index];
    if (!a.alive || a.dormant) return;
    if (seconds > 0.0f) a.status.staggerTime = std::max(a.status.staggerTime, seconds);
    if (immunity > 0.0f) a.status.staggerImmunity = std::max(a.status.staggerImmunity, immunity);
}

void ActorRuntime::applyWetCustom(int index, float seconds, float slowMul)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    Actor& a = actors_[index];
    if (!a.alive || a.dormant) return;
    if (seconds > 0.0f) a.status.wetTime = std::max(a.status.wetTime, seconds);
    a.status.wetSlowMul = std::min(a.status.wetSlowMul, slowMul);
    a.status.burnTime = 0.0f;
    a.status.burnTickAccum = 0.0f;
}

void ActorRuntime::forceKill(int index)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    Actor& a = actors_[index];
    a.alive = false;
    a.status = ActorStatus{};
    a.contactCooldown = 0.0f;
    a.hitAlertTime = 0.0f;
    a.knockbackVel = glm::vec3(0.0f);
    a.knockbackTime = 0.0f;
    a.contactDamageDisabled = false;
}

void ActorRuntime::setContactDamageDisabled(int index, bool disabled)
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return;
    actors_[index].contactDamageDisabled = disabled;
}

bool ActorRuntime::contactDamageDisabled(int index) const
{
    if (index < 0 || index >= static_cast<int>(actors_.size())) return false;
    return actors_[index].contactDamageDisabled;
}

} // namespace game
