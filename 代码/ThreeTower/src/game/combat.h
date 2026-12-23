// Pure-logic combat runtime (M2): player casting / roll / hurt / death, basic projectiles,
// charged channel, elemental statuses and reaction dispatch. No rendering or GL dependencies.
#pragma once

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
    float invulnerable = 0.0f;     // 剩余无敌时间（受击无敌 / 翻滚无敌取较大者）
    float rollTime = 0.0f;         // 剩余翻滚时间
    float rollCooldown = 0.0f;     // 剩余翻滚冷却
    glm::vec3 rollDir{0.0f};       // 翻滚方向（世界空间单位向量，含 Z=0）
    float rollSpeed = 0.0f;        // 翻滚速度 m/s（= rollDistance / rollDuration）
    glm::vec3 knockbackVel{0.0f};  // 当前击退速度（会话叠加到玩家位移）
    bool rolling = false;
    bool dead = false;
    Element element = Element::Wind;   // 当前选中元素
    CastPhase castPhase = CastPhase::Idle;
    float chargeTime = 0.0f;           // Charging 已蓄力时间
    float channelTime = 0.0f;          // Channeling 剩余时间
    float cooldown = 0.0f;             // 剩余冷却（基础冷却或强化 3s）
    float cooldownTotal = 0.0f;        // 本次冷却总时长（HUD 冷却环）
    float hurtFlash = 0.0f;            // 受击闪白/红边剩余时间（0.25s）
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
struct CombatQuery {
    std::function<std::optional<CombatHit>(const glm::vec3& a, const glm::vec3& b)> worldSweep;
    std::function<std::optional<CombatHit>(const glm::vec3& a, const glm::vec3& b)> terrainSweep;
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
    // P1：无元素物理普攻（左边三段）——不施加元素状态；Shade 计 otherHits；命中/格挡事件供会话反馈。
    bool physical = false;
    int meleeStage = 0;     // 1..3；非近战为 0
    // M6 元素连携：0 无 / 1 蒸发（水火，附带 bonusDamage）/ 2 扩散（风助火势，灼烧蔓延）
    int combo = 0;
    int spreadTargets = 0;  // combo==2 时被蔓延点燃的邻近敌人数
    glm::vec3 pos{0.0f};
};

// P1：左键近战每次挥击产生一个事件（命中 / 格挡 / 挥空均发）供会话播 VFX/音效/顿帧。
struct MeleeSwingEvent {
    int stage = 1;             // 1..3
    bool finisher = false;     // stage == 3
    int hitCount = 0;          // 造成伤害/计数的敌人数量
    int blockedCount = 0;      // 被正面盾挡下的数量
    float knockbackSpeed = 0.0f; // 本次命中使用的最大击退速度（0 = 未击退）
    glm::vec3 origin{0.0f};    // 玩家脚底位置
    float yaw = 0.0f;          // 实际挥击朝向 yaw（0 = 面向 -Y）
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
    glm::vec2 moveDir{0.0f};            // 世界 XY 移动意图（未归一化；翻滚方向）
    const InputState* input = nullptr;  // 可为空（headless 测试时用 debug 接口）
    unsigned orbMask = 0;               // bit0 wind, bit1 water, bit2 fire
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
    std::vector<ReactionEvent> drainReactionEvents();
    std::vector<EnemyHitEvent> drainEnemyHitEvents();
    std::vector<ProjectileImpactEvent> drainProjectileImpactEvents();
    std::vector<MeleeSwingEvent> drainMeleeSwingEvents();
    // P3：环境可燃点运行时与事件（独立于 ReactionEvent；状态不写入存档）。
    IgnitableRuntime& ignitables() { return ignitables_; }
    const IgnitableRuntime& ignitables() const { return ignitables_; }
    std::vector<IgnitableEvent> drainIgnitableEvents() { return ignitables_.drainEvents(); }
    // P1：右键手势状态（轻按释放基础 / 按住达标且有宝珠进入蓄力）；取消不补发。
    bool magicGesturePending() const { return rmbPending_; }
    Element magicGestureElement() const { return rmbElement_; }
    void cancelPendingGesture();

    // M3 敌人 AI 命中入口：走玩家受击无敌 / 击退 / 死亡判定；返回是否实际造成伤害。
    // halfDamage 为半心单位（四舍五入）；dir 为击退方向（水平）；knockbackSpeed<=0 用 player.json 默认值。
    bool tryEnemyHitPlayer(float halfDamage, const glm::vec3& dir, float knockbackSpeed = 0.0f);

    // M3 Boss 伤害门：cap >= 0 启用（当前窗口内对普通 HP 敌人最多允许造成 cap 心伤害；0 = 无敌）；
    // cap < 0 关闭（默认）。Shade 等 hitsMode 敌人不受伤害门限制；状态施加（硬直 / 水湿 / 灼烧）不受限。
    void setDamageGate(float cap);
    float damageGateRemaining() const { return damageGateRemaining_; }

    // 调试 / 自检入口（不经过 InputState）：
    // 走完整受击逻辑（受受击/翻滚无敌帧限制）；测试死亡请用 debugSetHp，或多次间隔调用。
    void debugDamagePlayerHalf(int half);   // 直接扣半心（走受击无敌/死亡判定，可测受击与死亡）
    // 设置调试宝珠位掩码（与 tick 入参 orbMask 按位或）；resetAfterRespawn 保留。
    void debugGrantOrbs(unsigned mask);     // 设置 orbMask（测试用；会话正常走 tick 输入 orbMask）
    // 绕过无敌直接设置血量（夹紧 0..max，<=0 标记 dead；不会解除已有的 dead）。
    void debugSetHp(int hpHalf);            // 直接设置血量（夹紧 0..max，<=0 标记 dead）
    // P2：轮盘提交选择元素（仅存活且 CastPhase::Idle 时生效）。
    bool selectElement(Element element);
    // 测试用：手动请求一次基础施法 / 开始蓄力 / 释放蓄力（等价于输入边沿；供 headless 测试）。
    // debugCastBasic 等价于切换到 element 并按下一次 Basic（需存活、Idle、冷却结束、basic.hasDamage）。
    void debugCastBasic(Element element, const glm::vec3& origin, const glm::vec3& dir);
    // P4 自检：带碰撞/地形查询的基础施法（用于 LOS 追踪候选过滤验证）。
    void debugCastBasicWithQuery(Element element, const glm::vec3& origin, const glm::vec3& dir,
                                 const CombatQuery& query);
    // debugBeginCharge 等价于切换到 element 并按下一次 Charge（需存活、Idle、冷却结束、对应宝珠已解锁）。
    void debugBeginCharge(Element element);
    // debugReleaseCharge 等价于释放 Charge 边沿（蓄力达标进入 Channeling，否则回 Idle）。
    void debugReleaseCharge();

private:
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
    void releaseCharge();
    void cancelCasting();
    // P1：左键三段无元素近战与右键手势。
    float meleeBaseDamage() const;
    void tryMeleeSwing(const CombatTickInput& in, const CombatQuery& query);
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
    void applyProjectileSplash(const Projectile& projectile, const glm::vec3& hitPoint);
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
    float rollInvuln_ = 0.0f;
    float knockbackTime_ = 0.0f;
    float channelTickAccum_ = 0.0f;
    std::vector<std::string> channelTriggered_;   // 本次通道已触发过的反应目标 id
    unsigned lastOrbMask_ = 0;                    // 最近一次 tick 的有效宝珠掩码
    unsigned debugOrbMask_ = 0;                   // debugGrantOrbs 设置的掩码
    float damageGateRemaining_ = -1.0f;           // <0 = 伤害门关闭

    std::vector<ReactionEvent> reactionEvents_;
    std::vector<EnemyHitEvent> enemyHitEvents_;
    std::vector<ProjectileImpactEvent> projectileImpactEvents_;
    std::vector<MeleeSwingEvent> meleeSwingEvents_;
    // P1：右键 pending gesture 与左键连击状态。
    bool rmbPending_ = false;
    Element rmbElement_ = Element::Wind;
    float rmbHoldTime_ = 0.0f;
    int meleeStage_ = 0;        // 上一段 1..3（0 = 无连击记录）
    float meleeComboTimer_ = 0.0f; // 剩余连击窗口秒数
};

} // namespace game
