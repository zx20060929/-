// Pure-logic combat runtime (M2): player casting / roll / hurt / death, basic projectiles,
// charged channel, elemental statuses and reaction dispatch. No rendering or GL dependencies.
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "game/actor.h"
#include "game/combat_data.h"
#include "game/ignitable.h"
#include "game/input.h"
#include "game/magic.h"

namespace game {

enum class CastPhase : unsigned char { Idle, Charging, Channeling };

struct PlayerCombatState {
    int hpHalf = 10;
    int maxHpHalf = 10;
    float invulnerable = 0.0f;     // 剩余受击无敌时间
    glm::vec3 knockbackVel{0.0f};  // 当前击退速度（会话叠加到玩家位移）
    bool sprinting = false;        // 按住 Shift 且存在移动输入（无无敌帧）
    bool dead = false;
    Element element = Element::Wind;   // 当前选中元素
    CastPhase castPhase = CastPhase::Idle;
    float chargeTime = 0.0f;           // Charging 已蓄力时间
    float channelTime = 0.0f;          // Channeling 已持续喷射秒数（松开右键结束）
    float cooldown = 0.0f;             // 左键基础弹共享剩余冷却（切元素不清零）
    float cooldownTotal = 0.0f;        // 本次冷却总时长（HUD 冷却环）
    float hurtFlash = 0.0f;            // 受击闪白/红边剩余时间（0.25s）
    bool dodging = false;              // 左 Ctrl 闪避位移中
    float dodgeRemaining = 0.0f;
    // 阶段 C：施法前摇只读快照（未开启 CastWindupConfig 时恒为 false / 0；castPhase 枚举与取值不变）。
    bool windingUp = false;
    float windupTime = 0.0f;
    float windupDuration = 0.0f;
    std::uint8_t windupTier = 0;       // 0 基础 / 1 强化
    std::uint8_t windupElement = 0;    // Element 索引
};

// 阶段 C：可选施法前摇（默认关闭，旧 headless 断言保持原行为；GameSession 从 player_anim.json 派生后开启）。
struct CastWindupConfig {
    bool enabled = false;
    float basic[3] = {0.0f, 0.0f, 0.0f};     // 索引 = Element（Wind / Water / Fire）
    float charged[3] = {0.0f, 0.0f, 0.0f};
};

struct Projectile {
    Element element = Element::Wind;
    glm::vec3 pos{0.0f};
    glm::vec3 dir{0.0f, 0.0f, 0.0f};
    float speed = 0.0f;
    float radius = 0.0f;
    float impactRadius = 0.0f;
    float traveled = 0.0f;
    float maxRange = 0.0f;
    float damage = 0.0f;
    bool hasDamage = false;
    std::string appliesStatus;
    // P4：自动追踪（仅基础弹体；使用稳定 kind/id，不保留裸指针）。
    bool homing = false;
    int homingKind = 0;            // 1 敌人 actor / 2 可燃点 ignitable
    std::string homingId;
    float homingTurnRadPerSec = 0.0f;
    glm::vec3 homingLastPos{0.0f}; // 最后已知目标位置（调试 / 观测用）
};

struct CombatHit {
    float t = 0.0f;
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
};
// G5 S4 导风口：风弹进入弯管入口半径时从出口沿 outletDir 重定向射出（绕过石柱遮挡）。
struct DuctRedirectDef {
    glm::vec3 inlet{0.0f};
    glm::vec3 outlet{0.0f};
    glm::vec3 outletDir{0.0f, 1.0f, 0.0f};
    float inletRadius = 1.15f;
    float rangeEfficiency = 0.9f;
    bool enabled = false;
};

struct CombatQuery {
    std::function<std::optional<CombatHit>(const glm::vec3& a, const glm::vec3& b)> worldSweep;
    std::function<std::optional<CombatHit>(const glm::vec3& a, const glm::vec3& b)> terrainSweep;
    std::vector<DuctRedirectDef> ducts;
};

struct ReactionTarget {
    std::string id;
    std::string reaction;   // reactions.json reaction id
    std::string part;       // 可选 PART_* 节点名
    glm::vec3 center{0.0f};
    glm::vec3 halfExtents{0.5f};
    bool continuous = false;   // M3: 强化通道每 0.1s tick 都发出反应事件（不去重）
};

struct ReactionEvent {
    std::string targetId;
    std::string reactionId;
    std::string action;     // reactions.json 动作词
    std::string part;
    Element element = Element::Wind;
    CastTier tier = CastTier::Basic;
};

// 基础弹体终结事件（命中世界 / 地形 / 敌人 / 反应目标，或射程耗尽）：会话据此播放命中 VFX。
struct ProjectileImpactEvent {
    Element element = Element::Wind;
    CastTier tier = CastTier::Basic;
    glm::vec3 pos{0.0f};
    glm::vec3 dir{0.0f, 1.0f, 0.0f};
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
    int kind = 0;   // 0 射程耗尽 / 1 世界 / 2 地形 / 3 敌人 / 4 反应目标 / 5 可燃点
};

struct EnemyHitEvent {
    int actorIndex = -1;
    Element element = Element::Wind;
    CastTier tier = CastTier::Basic;
    float damage = 0.0f;
    bool died = false;
    bool staggered = false;
    bool wet = false;
    bool burning = false;
    bool blocked = false;   // M3: 被 Knight 正面盾挡下（免伤免状态，供火花 VFX）
    bool gated = false;     // A2: 被 Boss 护盾伤害门拦截（0 伤害；会话显示「护盾」而非「命中」）
    // M6 元素连携：0 无 / 1 蒸发（水火，附带 bonusDamage）/ 2 扩散（风助火势，灼烧蔓延）
    int combo = 0;
    int spreadTargets = 0;  // combo==2 时被蔓延点燃的邻近敌人数
    glm::vec3 pos{0.0f};
};

// C4：数字键 1/2/3 直接切换元素（slot 1..3 → Wind/Water/Fire）；返回是否有效。
bool elementFromHotkeySlot(int slot, Element& out);

struct CombatSnapshot {
    PlayerCombatState player;
    std::vector<Projectile> projectiles;
};

struct CombatTickInput {
    glm::vec3 playerPos{0.0f};
    float playerYaw = 0.0f;             // yaw: 0 朝 -Y；朝向向量 (sin(yaw), -cos(yaw), 0)
    glm::vec3 aimOrigin{0.0f};          // 施法起点
    glm::vec3 aimDir{0.0f, 1.0f, 0.0f}; // 单位瞄准方向
    glm::vec2 moveDir{0.0f};            // 世界 XY 移动意图（未归一化）
    const InputState* input = nullptr;  // 可为空（headless 测试时用 debug 接口）
    unsigned orbMask = 0;               // bit0 wind, bit1 water, bit2 fire
    bool blockBasicInput = false;       // P0-08：模态关闭/重捕光标后 0.15s 内屏蔽左键误发弹
    bool playerGrounded = true;         // §6.1 闪避空中次数限制用
};

class CombatRuntime {
public:
    void loadScene(const std::vector<ReactionTarget>& targets, const std::vector<ActorSpawn>& actorSpawns,
                   const CombatData& data, const MagicData& magic,
                   const std::vector<IgnitableDef>& ignitables = {},
                   const IgnitableData* ignitableData = nullptr);
    void resetAfterRespawn(const CombatData& data, const MagicData& magic);
    void tick(float dt, const CombatTickInput& in, const CombatQuery& query);
    const CombatSnapshot& snapshot() const { return snapshot_; }
    const ActorRuntime& actors() const { return actors_; }
    ActorRuntime& actors() { return actors_; }
    const std::vector<ReactionTarget>& targets() const { return targets_; }
    // G4：移动中的轨道木箱等反应目标位置实时跟随部件，保证后续风弹/风柱命中当前位置而非初始锚点。
    bool moveReactionTargetCenter(const std::string& id, const glm::vec3& center) {
        for (ReactionTarget& t : targets_) {
            if (t.id == id) { t.center = center; return true; }
        }
        return false;
    }
    const std::vector<Projectile>& projectiles() const { return projectiles_; }
    std::vector<ReactionEvent> drainReactionEvents();
    std::vector<EnemyHitEvent> drainEnemyHitEvents();
    std::vector<ProjectileImpactEvent> drainProjectileImpactEvents();
    // P3：环境可燃点运行时与事件（独立于 ReactionEvent；状态不写入存档）。
    IgnitableRuntime& ignitables() { return ignitables_; }
    const IgnitableRuntime& ignitables() const { return ignitables_; }
    std::vector<IgnitableEvent> drainIgnitableEvents() { return ignitables_.drainEvents(); }
    // ---- §5 / §6 体验优化：场模式、三元素独立右键 CD、闪避无敌与水减速 ----
    void setFieldMode(bool on) { fieldMode_ = on; }
    bool fieldMode() const { return fieldMode_; }
    float chargedCooldownRemaining(Element e) const { return chargedCooldown_[static_cast<int>(e)]; }
    float chargedCooldownDuration(Element e) const { return chargedCooldownDur_[static_cast<int>(e)]; }
    float chargedCooldownRatio(Element e) const {
        const float d = chargedCooldownDur_[static_cast<int>(e)];
        return d > 1.0e-4f ? std::max(0.0f, chargedCooldown_[static_cast<int>(e)] / d) : 0.0f;
    }
    void startChargedCooldown(Element e, float duration);
    // 外部元素场 / 融合爆发伤害与状态入口（走 damageGate 护盾门/窗口上限；对 hitsMode 蚀影只上状态不刷命中次数）。
    void applyExternalEnemyDamage(int actorIndex, Element element, CastTier tier, float damage,
                                  const std::string& statusId, float pushX, float pushY, float dt);
    void removeProjectilesByIndices(const std::vector<int>& indices);
    void clearAllChargedCooldowns();
    bool tryDodge(const glm::vec2& moveDirWorld, bool grounded, float playerYaw);
    bool dodgeInvulnerable() const { return dodgeInvulnRemaining_ > 0.0f; }
    float dodgeCooldownRemaining() const { return dodgeCooldownRemaining_; }
    float dodgeCooldownRatio() const {
        float d = data_ ? data_->player().dodgeCooldown : 0.65f;
        return d > 1.0e-4f ? std::clamp(dodgeCooldownRemaining_ / d, 0.0f, 1.0f) : 0.0f;
    }
    glm::vec2 dodgeStepDisplacement() const { return dodgeStepDisp_; }
    float dodgeGravityMultiplier() const { return dodgeGravityMul_; }
    bool consumeJustDodged() { bool v = justDodged_; justDodged_ = false; return v; }
    void cancelDodge();
    void applyPlayerWetSlow(float seconds, float slowMul) {
        playerWetSlowTimer_ = std::max(playerWetSlowTimer_, seconds);
        playerWetSlowMul_ = std::clamp(slowMul, 0.2f, 1.0f);
    }
    float playerWetSlowMul() const { return playerWetSlowTimer_ > 0.0f ? playerWetSlowMul_ : 1.0f; }

    // 是否正处于蓄力、强化喷射或施法前摇中（轮盘 / 排队元素 / 朝向据此判断）。
    bool magicGesturePending() const {
        return player_.castPhase != CastPhase::Idle || windupKind_ != WindupKind::None;
    }
    // 阶段 C：施法前摇配置（默认关闭；只影响真实输入路径，debug 接口永远绕过前摇）。
    void setCastWindupConfig(const CastWindupConfig& cfg) { windupCfg_ = cfg; }
    const CastWindupConfig& castWindupConfig() const { return windupCfg_; }
    // 中断当前施法：蓄力中直接取消，喷射中结束喷射并进入强化冷却。
    void cancelPendingGesture();

    // M3 敌人 AI 命中入口：走玩家受击无敌 / 击退 / 死亡判定；返回是否实际造成伤害。
    // halfDamage 为半心单位（四舍五入）；dir 为击退方向（水平）；knockbackSpeed<=0 用 player.json 默认值。
    bool tryEnemyHitPlayer(float halfDamage, const glm::vec3& dir, float knockbackSpeed = 0.0f);

    // M3 Boss 伤害门：cap >= 0 启用（当前窗口内对普通 HP 敌人最多允许造成 cap 心伤害；0 = 无敌）；
    // cap < 0 关闭（默认）。Shade 等 hitsMode 敌人不受伤害门限制；状态施加（硬直 / 水湿 / 灼烧）不受限。
    void setDamageGate(float cap);
    float damageGateRemaining() const { return damageGateRemaining_; }

    // 调试 / 自检入口（不经过 InputState）：
    // 走完整受击逻辑（受受击无敌帧限制）；测试死亡请用 debugSetHp，或多次间隔调用。
    void debugDamagePlayerHalf(int half);   // 直接扣半心（走受击无敌/死亡判定，可测受击与死亡）
    // F1 调试无敌：开启后所有玩家伤害（接触 / 技能 / 环波 / 燃烧地面）一律不生效。
    void setInvincible(bool on) { invincible_ = on; }
    bool invincible() const { return invincible_; }
    // 设置调试宝珠位掩码（与 tick 入参 orbMask 按位或）；resetAfterRespawn 保留。
    void debugGrantOrbs(unsigned mask);     // 设置 orbMask（测试用；会话正常走 tick 输入 orbMask）
    // 绕过无敌直接设置血量（夹紧 0..max，<=0 标记 dead；不会解除已有的 dead）。
    void debugSetHp(int hpHalf);            // 直接设置血量（夹紧 0..max，<=0 标记 dead）
    // G7：心之碎片兑换提升生命上限（half 为正偶数；抬高 maxHpHalf 并把当前血量按新上限补齐）。
    void setMaxHpHalf(int half);
    // P2：轮盘提交选择元素（仅存活且 CastPhase::Idle 时生效）。
    bool selectElement(Element element);
    // 测试用：手动请求一次基础施法 / 开始蓄力 / 释放蓄力（等价于输入边沿；供 headless 测试）。
    // debugCastBasic 等价于切换到 element 并按下一次 Basic（需存活、Idle、冷却结束、basic.hasDamage）。
    void debugCastBasic(Element element, const glm::vec3& origin, const glm::vec3& dir);
    // P4 自检：带碰撞/地形查询的基础施法（用于 LOS 追踪候选过滤验证）。
    void debugCastBasicWithQuery(Element element, const glm::vec3& origin, const glm::vec3& dir,
                                 const CombatQuery& query);
    // debugBeginCharge 等价于右键按下并持续按住（需存活、Idle、冷却结束、对应宝珠已解锁）；
    // headless 下传 input=nullptr 的 tick 会自动推进蓄力并在满蓄后持续喷射。
    void debugBeginCharge(Element element);
    // debugReleaseCharge 等价于松开右键：蓄力未满直接取消，Channeling 结束喷射并进入冷却。
    void debugReleaseCharge();

public:
    // 纯函数：闪避累计距离曲线 S(u)（u∈[0,1]，前 70% 匀速、后 30% 二次平滑减速，F(1)=1 严格归一）。
    static float dodgeCurveFraction(float u) {
        u = std::clamp(u, 0.0f, 1.0f);
        if (u <= 0.7f) return u / 0.9f;
        const float w = (u - 0.7f) / 0.3f;
        return (0.7f + 0.3f * (w - w * w * w / 3.0f)) / 0.9f;
    }

private:
    enum class WindupKind : unsigned char { None, Basic, Charged };
    void clearWindup() {
        windupKind_ = WindupKind::None;
        windupTime_ = 0.0f;
        windupDuration_ = 0.0f;
        windupElement_ = Element::Wind;
    }
    void syncSnapshot();
    const SpellDef* currentSpell() const;
    bool orbUnlocked(Element element) const;
    bool tryBasicCast(Element element, const glm::vec3& origin, const glm::vec3& dir,
                      const CombatQuery& query);
    void spawnBasicProjectile(Element element, const SpellCastDef& basic, const glm::vec3& origin,
                              const glm::vec3& dir, const CombatQuery& query);
    bool aimRayHitsReactionTarget(const glm::vec3& origin, const glm::vec3& dir, float range,
                                  const CombatQuery& query, float projectileRadius) const;
    bool findHomingTarget(Element element, const SpellCastDef& basic, const glm::vec3& origin,
                          const glm::vec3& dir, const CombatQuery& query, int& outKind,
                          std::string& outId, glm::vec3& outPos) const;
    bool tryBeginCharge(Element element);
    void startCharge(Element element);
    void beginStreamFromCharge();
    void finishChannelStream();
    void cancelCasting();
    // 右键按住蓄力 → 满蓄持续喷射 → 松开结束并冷却；左键基础连发在 tick 中处理。
    void processMagicGesture(float dt, const CombatTickInput& in, const CombatQuery& query);
    void updateChannel(float dt, const CombatTickInput& in, const CombatQuery& query);
    void settleChannelTick(const SpellCastDef& charged, const glm::vec3& origin, const glm::vec3& dir,
                           const CombatQuery& query);
    bool damagePlayer(int half);
    void onPlayerDied();
    void processContactDamage(const glm::vec3& playerPos, float playerYaw);
    void updateProjectiles(float dt, const CombatQuery& query);
    void hitActorWithSpell(int index, Element element, CastTier tier, float damage, bool hasDamage,
                           const std::string& statusId, const glm::vec3& attackDir);
    void applyProjectileSplash(const Projectile& projectile, const glm::vec3& hitPoint,
                               const CombatQuery* query = nullptr);
    void emitReaction(const ReactionTarget& target, Element element, CastTier tier);

    const CombatData* data_ = nullptr;
    const MagicData* magic_ = nullptr;
    const IgnitableData* ignitableData_ = nullptr;
    IgnitableRuntime ignitables_;
    ActorRuntime actors_;
    std::vector<ReactionTarget> targets_;

    PlayerCombatState player_;
    std::vector<Projectile> projectiles_;
    CombatSnapshot snapshot_;

    float hurtInvuln_ = 0.0f;

    float knockbackTime_ = 0.0f;
    float channelTickAccum_ = 0.0f;
    std::vector<std::string> channelTriggered_;   // 本次通道已触发过的反应目标 id
    unsigned lastOrbMask_ = 0;                    // 最近一次 tick 的有效宝珠掩码
    unsigned debugOrbMask_ = 0;                   // debugGrantOrbs 设置的掩码
    float damageGateRemaining_ = -1.0f;           // <0 = 伤害门关闭

    std::vector<ReactionEvent> reactionEvents_;
    std::vector<EnemyHitEvent> enemyHitEvents_;
    std::vector<ProjectileImpactEvent> projectileImpactEvents_;
    // headless debugBeginCharge 的持续按住标记（真实输入路径看 input->held(ChargedMagic)）。
    bool debugChargeHold_ = false;
    bool invincible_ = false;   // F1 调试无敌（damagePlayer 统一拦截）
    bool fieldMode_ = false;    // true = RMB 由 session 的 FieldChargeController 管，CombatRuntime 只管左键基础弹
    float chargedCooldown_[3] = {0.0f, 0.0f, 0.0f};
    float chargedCooldownDur_[3] = {4.0f, 4.0f, 4.0f};
    float dodgeCooldownRemaining_ = 0.0f;
    float dodgeInvulnRemaining_ = 0.0f;
    float dodgeElapsed_ = 0.0f;
    glm::vec2 dodgeDir_{0.0f, -1.0f};
    glm::vec2 dodgeStepDisp_{0.0f};
    float dodgeGravityMul_ = 1.0f;
    bool dodgeAirUsed_ = false;
    bool justDodged_ = false;
    float playerWetSlowTimer_ = 0.0f;
    float playerWetSlowMul_ = 1.0f;

    // 阶段 C：施法前摇状态（默认关闭；真实输入路径在释放帧才生成弹体 / 进入 Channeling）。
    CastWindupConfig windupCfg_;
    WindupKind windupKind_ = WindupKind::None;
    float windupTime_ = 0.0f;
    float windupDuration_ = 0.0f;
    Element windupElement_ = Element::Wind;
};

} // namespace game
