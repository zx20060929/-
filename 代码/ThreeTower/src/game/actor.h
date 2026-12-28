// Pure-CPU enemy runtime (M2): per-actor HP / hits-mode counts, elemental status timers,
// burn DoT and contact-hit cooldown. No GL / GLFW / ImGui dependencies (headless testable).
#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "game/combat_data.h"
#include "game/magic.h"

namespace game {

// 敌人元素状态计时（M2）：wind=破盾硬直、wet=水湿减速、burn=灼烧 DoT。
struct ActorStatus {
    float staggerTime = 0.0f;    // 剩余硬直（wind_stagger）
    float staggerImmunity = 0.0f; // 硬直结束后的短暂免疫（防止连续风弹无限硬直）
    float wetTime = 0.0f;        // 剩余水湿
    float wetSlowMul = 1.0f;     // 水湿期间速度倍率（1 - slowPercent/100）
    float burnTime = 0.0f;       // 剩余灼烧
    float burnTickAccum = 0.0f;  // 灼烧 DoT 累加（每满 1s 结算一次 damagePerSecond）
};

struct ActorSpawn {
    std::string id;        // 稳定 actor id（如 "S4_knight_01"）
    std::string kind;      // Knight / Shade / CaptainMessenger / ...
    std::string element;   // 堡垒元素 "wind" | "water" | "fire" | ""（Shade 命中次数与变体用）
    glm::vec3 pos{0.0f};
    float yaw = 0.0f;
    bool dormant = false;  // M3 召唤预备：初始休眠（不参与战斗，可由 Boss 激活）
};

struct ActorDamageResult {
    bool hit = false;      // 目标存活并命中
    bool died = false;     // 本次命中导致死亡 / 消散
    float damageDealt = 0.0f;
};

// 纯 CPU 敌人运行时（不依赖 GL / GLFW / ImGui），可 headless 自检。
class ActorRuntime {
public:
    // 载入一个场景的敌人出生列表（def 指针指向 data 内数据，调用方保证 data 生命周期更长）。
    void loadScene(const std::vector<ActorSpawn>& spawns, const CombatData& data);
    // 死亡重生：全部恢复存活、满血 / 命中计数清零、清状态与接触冷却；
    // dormant 回到初始值，位置 / 朝吹回到出生值（M3：AI 会写 pos）。
    void resetAfterRespawn();

    // 写回位置 / 朝吹（M3 AI 唯一写入入口；战斗判定均以 spawn.pos 为准）。
    void setPose(int index, const glm::vec3& pos, float yaw);
    // 休眠（M3 召唤预备 actor）：休眠期间不算存活（不参与命中 / 接触 / 祭坛），可被 activate。
    void setDormant(int index, bool dormant);
    bool dormant(int index) const;
    // 无敌（M3 Boss 未开战 / 演出中）：不结算直接命中与灼烧 DoT，状态计时照常推进。
    void setInvulnerable(int index, bool invulnerable);
    bool invulnerable(int index) const;

    int count() const { return static_cast<int>(actors_.size()); }
    int aliveCount() const;

    // 直接命中结算：
    // - hitsMode（Shade）：本系（命中元素 == 堡垒元素）累计 sameHitsTaken，达到 sameElementHits 消散；
    //   非本系累计 otherHitsTaken，达到 otherElementHits 消散；不走 HP、damageDealt=0。
    // - 普通敌人：hp -= damage（心单位），hp<=0 死亡；damageDealt 返回实际扣减量。
    // 目标已死亡返回 hit=false。
    ActorDamageResult applyHit(int index, Element element, float damage);

    // 施加元素状态（按 status 的 flags 分派，不按 id 硬编码）：
    // - status.stagger：staggerTime = status.duration（刷新）
    // - status.slowPercent > 0（wet）：wetTime = status.duration、wetSlowMul = 1 - slowPercent/100；
    //   若 status.extinguishesBurning：burnTime = 0、burnTickAccum = 0
    // - status.damagePerSecond > 0（burn）：若 !status.blockedByStatus.empty() 且对应状态激活
    //   （当前仅 "wet"：wetTime > 0）则拒绝；否则 burnTime = status.duration（刷新时长，不重置 burnTickAccum）
    void applyStatus(int index, const ElementStatusDef& status);

    // 推进状态计时 + 灼烧 DoT（固定步长 dt）：
    // - staggerTime / wetTime / burnTime 递减到 0；wetTime 归零时 wetSlowMul 复位 1
    // - 灼烧：仅对非 hitsMode 且存活的敌人每满 1s 结算一次 damagePerSecond 心伤害（dps 取自 magic.findStatus("burn")）；
    //   3s 灼烧应恰好结算 3 次（t=1,2,3s）；hp<=0 死亡。hitsMode（Shade）不折算 DoT 伤害（仅计时）。
    // - contactCooldown 递减到 0
    // dotCap >= 0 时 DoT 伤害受其上限约束（0 = 不造成伤害），实际造成量累加到 *dotConsumed（伤害门用）。
    // 返回本 tick 因 DoT 死亡的 actor 索引列表。
    std::vector<int> tick(float dt, const MagicData& magic, float dotCap = -1.0f,
                          float* dotConsumed = nullptr);

    // 接触伤害：若 index 存活、def->contactDamageHalf > 0、contactCooldown <= 0，
    // 则把 contactCooldown 设为 def->contactCooldown 并返回 true（调用方据此扣玩家血与击退）。
    bool consumeContactHit(int index);

    // 击退：速度 m/s（水平方向），持续时间 s；由会话在 AI/Boss 写位姿后每帧 tickKnockback。
    void applyKnockback(int index, const glm::vec3& dir, float speed, float duration);
    void tickKnockback(float dt);

    // 查询
    bool alive(int index) const;
    float hp(int index) const;              // 普通敌人剩余心数；hitsMode 返回 0
    int sameHitsTaken(int index) const;     // hitsMode 累计
    int otherHitsTaken(int index) const;
    float speedMultiplier(int index) const; // 硬直(>0) 返回 0；否则 wet 返回 wetSlowMul；默认 1
    bool staggered(int index) const;
    bool wet(int index) const;
    bool burning(int index) const;
    // B3：最近 2s 内是否受击（供 AI 受击警觉：强制进入追击并放宽 leash）。
    bool hitAlerted(int index) const;
    // 元素连携消耗：蒸干水湿（火蒸发）/ 熄灭灼烧（水蒸发）。
    void clearWet(int index);
    void clearBurn(int index);
    const ActorSpawn& spawn(int index) const;
    const EnemyDef* def(int index) const;
    // 变体节点名：hitsMode（Shade）按 spawn.element 返回 def->variantWind/Water/Fire 之一，非 Shade 返回空串。
    const std::string& variantNode(int index) const;

    // ---- 四原型 AI 辅助接口 ----
    // 直接写入最大硬直时长（不受 staggerImmunity 拒绝），可同时设置硬直免疫；秒数 <=0 时只保证不缩短现有硬直。
    void applyStunSeconds(int index, float seconds, float immunity = 0.0f);
    // 自定义水湿减速：刷新湿时长与最小倍率并灭火。
    void applyWetCustom(int index, float seconds, float slowMul);
    // 无视 hitsMode 立即死亡并清理状态计时。
    void forceKill(int index);
    // 临时禁用接触伤害（如风蚀影扑袭滞空阶段），死亡/重生/休眠会重置为 false。
    void setContactDamageDisabled(int index, bool disabled);
    bool contactDamageDisabled(int index) const;

private:
    struct Actor {
        ActorSpawn spawn;
        const EnemyDef* def = nullptr;
        float hp = 0.0f;
        int sameHitsTaken = 0;
        int otherHitsTaken = 0;
        ActorStatus status;
        bool alive = true;
        bool dormant = false;       // M3 召唤预备休眠
        bool invulnerable = false;  // M3 Boss 未开战 / 演出中无敌
        bool initialDormant = false;
        glm::vec3 initialPos{0.0f};
        float initialYaw = 0.0f;
        float contactCooldown = 0.0f;
        float hitAlertTime = 0.0f;   // B3：受击警觉剩余时间（s）
        glm::vec3 knockbackVel{0.0f};
        float knockbackTime = 0.0f;
        bool contactDamageDisabled = false;
        std::string variantNode;
    };
    std::vector<Actor> actors_;
};

} // namespace game
