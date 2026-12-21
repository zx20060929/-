// Boss / 队长战运行时（M3）：Dormant → Intro → 战斗阶段 → Defeated → Outro → Done。
// 队长（CaptainMessenger）：近战弧 / 直线冲刺（前摇预警 + 0.6s 位移）/ 50% 破甲 + 召唤预备 Shade。
// 守护者（Millstone 等）预留 Shield / Window / Phase2 / Window2 阶段模板（M3b 接入根须与伤害门）。
// 纯逻辑：读写 CombatRuntime / ActorRuntime，输出事件供会话应用（演出 / 破甲 / 存档 / VFX）。
#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "game/ai.h"
#include "game/combat.h"
#include "game/combat_data.h"

namespace game {

enum class BossPhase : unsigned char {
    Dormant, Intro, Combat, Shield, Window, Phase2, Window2, Defeated, Outro, Done
};

struct BossConfig {
    std::string actorId;
    std::string kind;
    int actorIndex = -1;
    BossDef def;
    glm::vec3 home{0.0f};
    bool hasTrigger = false;
    glm::vec3 triggerPos{0.0f};
    std::vector<int> summonIndices;     // 预备休眠 summon actor 的 ActorRuntime 下标
    std::vector<glm::vec3> summonSpawn; // 对应激活站位
    bool preDefeated = false;
};

struct BossEvent {
    enum class Type {
        StartCinematic,   // text = cinematic id
        ArmorOff,         // 破甲（隐藏该 actor 的 OVERLAY_*）
        Defeat,           // text = defeatCaptain / defeatFlag
        Toast,            // text = text key
        ActivateSummon,   // index = actor index
        ChargeTelegraph   // pos/dir/value(距离) 地面光带预警
    };
    Type type = Type::Toast;
    std::string text;
    int index = -1;
    glm::vec3 pos{0.0f};
    glm::vec3 dir{0.0f};
    float value = 0.0f;
};

class BossRuntime {
public:
    void configure(const BossConfig& config);
    void resetAfterRespawn();

    bool configured() const { return cfg_.actorIndex >= 0; }
    bool managesActor(const std::string& actorId) const;
    const std::string& actorId() const { return cfg_.actorId; }
    int actorIndex() const { return cfg_.actorIndex; }
    const BossDef& def() const { return cfg_.def; }
    const std::string& currentClip() const { return clip_; }
    bool clipOnce() const { return clipOnce_; }
    bool moving() const { return moving_; }
    BossPhase phase() const { return phase_; }
    bool phase2() const { return phase2_; }
    bool defeated() const { return defeated_; }
    float hpFraction(const CombatRuntime& combat) const;

    // 演出结束时由会话通知（Intro / Outro 推进）。
    void notifyCinematicFinished(const std::string& cinematicId);

    // 固定步长推进（在 combat_.tick 与 ai_.tick 之后调用）。
    void tick(float dt, CombatRuntime& combat, const glm::vec3& playerPos, bool playerAlive,
              const AiQuery& query);
    std::vector<BossEvent> drainEvents();

private:
    enum class Action { None, AttackWindup, AttackRecover, ChargeWindup, ChargeDash, ChargeRecover, SummonWindup };

    void enterDefeated();
    void emit(BossEvent::Type type, const std::string& text = {}, int index = -1);
    void tickCaptain(float dt, CombatRuntime& combat, const glm::vec3& playerPos, bool playerAlive,
                     const AiQuery& query);
    bool hasDormantSummon(const ActorRuntime& actors) const;
    glm::vec3 dirTo(const glm::vec3& from, const glm::vec3& to) const;

    BossConfig cfg_;
    BossPhase phase_ = BossPhase::Dormant;
    bool defeated_ = false;
    bool phase2_ = false;
    bool cinematicWait_ = false;
    std::string waitCinematic_;
    std::string clip_ = "Idle_loop";
    bool clipOnce_ = false;
    bool moving_ = false;

    Action action_ = Action::None;
    float actionTime_ = 0.0f;
    glm::vec3 actionDir_{0.0f, -1.0f, 0.0f};
    bool actionHitDone_ = false;
    int dashTargetsHit_ = 0;
    float attackCooldown_ = 0.0f;
    float chargeCooldown_ = 0.0f;
    float summonCooldown_ = 0.0f;

    std::vector<BossEvent> events_;
};

} // namespace game
