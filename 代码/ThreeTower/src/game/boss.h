// Boss / 队长战运行时（M3）：Dormant → Intro → 战斗阶段 → Defeated → Outro → Done。
// 队长（CaptainMessenger）：近战弧 / 直线冲刺（前摇预警 + 0.6s 位移）/ 50% 破甲 + 召唤预备 Shade。
// 守护者（Millstone）：破 3 根须护盾（连续强化风 exposure，逐根隐藏）→ 10s 输出窗口（伤害门上限 10）
//   → 二轮根须重置（Roll 前摇缩短 + Slam AoE + 召唤 2 Shade）→ 10s 窗口 → Liberate 4.5s → 击败。
// 纯逻辑：读写 CombatRuntime / ActorRuntime，输出事件供会话应用（演出 / 破甲 / 存档 / VFX / OVERLAY）。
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
    std::vector<glm::vec3> shieldPositions; // 守护者护盾点世界坐标（按 shieldTargetPrefix 从 targets 解析）
    bool preDefeated = false;
};

struct BossEvent {
    enum class Type {
        StartCinematic,   // text = cinematic id
        ArmorOff,         // 破甲（隐藏该 actor 的 OVERLAY_*）
        Defeat,           // text = defeatCaptain / defeatFlag
        Toast,            // text = text key
        ActivateSummon,   // index = actor index
        ChargeTelegraph,  // pos/dir/value(距离) 地面光带预警
        RootBroken,       // index = 护盾点序号 0..N-1, pos = 护盾点坐标（守护者通用）
        RootReset,        // 二轮护盾点重置（全部恢复显示）
        WindowStart,      // value = 窗口时长 s
        RingBurst,        // pos = 中心, value = 半径（队长水环 / 守夜长火环）
        LeapSplash,       // pos = 落点（守护者 leap 落地淤泥池）
        ExtinguishLamp,    // index = 被吹灭的灯座序号, pos = 灯座位置（AshGuard 二阶段）
        RingWaveSpawn,     // G6 扩散环波：pos 中心 / value 最大半径 / speed 扩散速度 / damageHalf 伤害 / text 元素(water|fire|wind)
        SurfaceZoneSpawn   // G6 场地表面区：text 类型(water|mud|fire) / value 半径 / duration / speedMul / damagePerSecond
    };
    Type type = Type::Toast;
    std::string text;
    int index = -1;
    glm::vec3 pos{0.0f};
    glm::vec3 dir{0.0f};
    float value = 0.0f;
    // G6 扩展参数：RingWaveSpawn（speed 扩散速度、damageHalf 伤害、text 元素）；
    // SurfaceZoneSpawn（text 类型 water/mud/fire、duration 秒、speedMul 减速倍率、damagePerSecond 半心/秒）。
    float speed = 5.0f;
    float damageHalf = 2.0f;
    float duration = 12.0f;
    float speedMul = 1.0f;
    float damagePerSecond = 0.0f;
};

class BossRuntime {
public:
    void configure(const BossConfig& config);
    void resetAfterRespawn();

    bool configured() const { return cfg_.actorIndex >= 0; }
    bool managesActor(const std::string& actorId) const;
    const std::string& actorId() const { return cfg_.actorId; }
    int actorIndex() const { return cfg_.actorIndex; }
    glm::vec3 home() const { return cfg_.home; }
    const BossDef& def() const { return cfg_.def; }
    const std::string& currentClip() const { return clip_; }
    bool clipOnce() const { return clipOnce_; }
    bool moving() const { return moving_; }
    BossPhase phase() const { return phase_; }
    bool phase2() const { return phase2_; }
    bool defeated() const { return defeated_; }
    float hpFraction(const CombatRuntime& combat) const;
    // 守护者模板（millstone / sludge 共用破 N 点 → 窗口 → 二轮 → Liberate 流程）。
    bool guardian() const { return configured() && (cfg_.def.templateType == "millstone" ||
                                                    cfg_.def.templateType == "sludge" ||
                                                    cfg_.def.templateType == "ashguard"); }

    // ---- 守护者护盾点（原 Millstone 根须，M4 泛化）----
    // 连续强化反应事件（每次通道 tick 调用）：仅当前顺序护盾点累积 exposure，满则破点。
    void onRootReaction(int rootIndex, float dt);
    bool rootHidden(int index) const;
    // 所有护盾点是否已破（击败后视为全破；供壳/整体护盾覆盖层显隐，避免依赖 rootIndex 被狂怒清零）。
    bool allRootsBroken() const;
    int shieldCount() const { return shieldCount_; }
    int rootIndex() const { return rootIndex_; }
    float rootExposure() const { return rootExposure_; }
    float windowRemaining() const { return windowTime_; }
    bool windowOpen() const { return phase_ == BossPhase::Window || phase_ == BossPhase::Window2; }
    bool enraged() const { return enrage_; }
    // G6：已点亮/破除护盾点数（任意序统计）、灰烬二阶段点 1 灭 1 待执行标记（自检与 HUD 用）。
    int litShieldCount() const {
        int n = 0;
        for (int i = 0; i < shieldCount_ && i < kMaxShieldPoints; ++i) if (rootsBroken_[i]) ++n;
        return n;
    }
    bool ashExtinguishPending() const { return ashExtinguishPending_; }
    // 护盾阶段（Shield / Phase2 且窗口未开）：护盾点可被冲刷、光点可见（狂怒后不可再破）。
    bool shieldWashing() const { return !enrage_ && (phase_ == BossPhase::Shield || phase_ == BossPhase::Phase2); }

    // 演出结束时由会话通知（Intro / Outro 推进）。
    void notifyCinematicFinished(const std::string& cinematicId);

    // 固定步长推进（在 combat_.tick 与 ai_.tick 之后调用）。
    void tick(float dt, CombatRuntime& combat, const glm::vec3& playerPos, bool playerAlive,
              const AiQuery& query);
    std::vector<BossEvent> drainEvents();

private:
    enum class Action {
        None, AttackWindup, AttackRecover, ChargeWindup, ChargeDash, ChargeRecover,
        SummonWindup, SlamWindup, ExtinguishWindup, ExtinguishRecover
    };

    void enterDefeated();
    void emit(BossEvent::Type type, const std::string& text = {}, int index = -1);
    void tickCaptain(float dt, CombatRuntime& combat, const glm::vec3& playerPos, bool playerAlive,
                     const AiQuery& query);
    void tickGuardian(float dt, CombatRuntime& combat, const glm::vec3& playerPos, bool playerAlive,
                      const AiQuery& query);
    void tickGuardianWindow(float dt, CombatRuntime& combat, const glm::vec3& playerPos, bool playerAlive);
    void enterGuardianPhase2(CombatRuntime& combat);
    void openGuardianWindow(CombatRuntime& combat);
    void resetShieldPoints();
    // 共享动作状态机（Attack / Charge|Roll|Leap / Summon / Slam）；返回 true = 本 tick 被动作占用。
    bool advanceAction(float dt, CombatRuntime& combat, const glm::vec3& playerPos, bool playerAlive,
                       const AiQuery& query, bool guardian);
    bool hasDormantSummon(const ActorRuntime& actors) const;
    void activateSummons(CombatRuntime& combat, int maxCount);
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
    float slamCooldown_ = 0.0f;
    float extinguishCooldown_ = 0.0f;
    // B2：滑动 / 绕行状态与冲刺撞墙硬直
    float blockedTime_ = 0.0f;
    int detourSide_ = 0;
    float detourTime_ = 0.0f;
    bool wallStun_ = false;

    // 守护者护盾点 / 窗口 / Liberate（点数由 BossDef.rootsCount 数据驱动，上限 4）
    static constexpr int kMaxShieldPoints = 4;
    int shieldCount_ = 3;
    int rootIndex_ = 0;
    float rootExposure_ = 0.0f;
    float rootEventHold_ = 0.0f;
    bool rootsBroken_[kMaxShieldPoints] = {false, false, false, false};
    bool pendingWindow_ = false;
    float windowTime_ = 0.0f;
    float windowAttackTimer_ = 0.0f;   // B7：窗口期低频反击计时（每 4s 一次小范围砸地）
    bool enrage_ = false;
    float liberateTime_ = 0.0f;
    bool liberateCinematicStarted_ = false;

    // G6：任意序护盾点独立曝光（ashguard / sludge 按点索引）、灰烬点 1 灭 1 调度、多环连发与泥池计时
    float lampExposure_[kMaxShieldPoints] = {0.0f, 0.0f, 0.0f, 0.0f};
    bool ashExtinguishPending_ = false;
    float ashExtinguishTimer_ = 0.0f;
    int lastLitLampIndex_ = -1;
    int extinguishTargetIndex_ = -1;
    int pendingRings_ = 0;
    float pendingRingTimer_ = 0.0f;
    glm::vec3 pendingRingCenter_{0.0f};
    float pendingRingMaxR_ = 6.0f;
    float pendingRingSpeed_ = 5.0f;
    float pendingRingDamageHalf_ = 2.0f;
    std::string pendingRingText_{"water"};
    float chargeRecoverExtra_ = 0.0f;
    float mudPoolTimer_ = 3.4f;

    std::vector<BossEvent> events_;
};

} // namespace game
