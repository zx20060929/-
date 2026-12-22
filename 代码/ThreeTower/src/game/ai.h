// Pure-logic enemy FSM (M3): Idle / Patrol / Chase / Attack / Hurt / Dead.
// AI 只写 ActorRuntime 的位置与朝向（setPose），所有战斗判定自动跟随 spawn.pos。
// 无 GL / GLFW / ImGui 依赖（headless 可自检）。
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "game/actor.h"
#include "game/combat_data.h"

namespace game {

enum class AiState : unsigned char { Idle, Patrol, Chase, Attack, Hurt, Dead };

// AI 移动查询（由会话绑定 CollisionWorld / Terrain；headless 测试可留空）。
struct AiQuery {
    // 水平移动 from -> to 是否被墙 / 障碍阻挡（true = 本 tick 不移动）。
    std::function<bool(const glm::vec3& from, const glm::vec3& to)> blocked;
    // 地面高度解析：给定 x/y 与当前 z，返回支撑地面高度（true = 有结果，写 outZ）。
    std::function<bool(float x, float y, float& outZ)> ground;
};

// 每个 AI actor 的初始化数据（与 ActorRuntime 的 actorIndex 对应）。
struct AiActorInit {
    int actorIndex = -1;
    std::string kind;
    glm::vec3 home{0.0f};              // 出生点（leash 基准）
    std::vector<glm::vec3> patrol;     // 巡逻点（scenes.json patrol 锚点解析结果）
};

// AI 攻击命中请求（前摇结束那一帧发出一次），由会话转交 CombatRuntime::tryEnemyHitPlayer。
struct AiAttackEvent {
    int actorIndex = -1;
    float damageHalf = 0.0f;
    glm::vec3 dir{0.0f, -1.0f, 0.0f};  // 水平击退方向（单位向量）
    glm::vec3 pos{0.0f};
    // B1：命中帧判定参数（与 Boss 共用 meleeHitTest）。
    float range = 0.0f;
    float arcDeg = 120.0f;
    glm::vec3 facing{0.0f, -1.0f, 0.0f};
};

// B1 公共近战命中判定：水平距离 <= range + extraRange、目标在朝向扇形 arcDeg 内、高度差 < maxHeightDiff。
// 会话（杂兵）与 BossRuntime（队长 / 守护者）共用同一实现，保证同一游戏内判定规则一致。
bool meleeHitTest(const glm::vec3& attackerPos, const glm::vec3& facing, const glm::vec3& targetPos,
                  float range, float arcDeg, float extraRange = 0.35f, float maxHeightDiff = 1.8f);

// B2/B4 带滑动与绕行的水平移动一步：
// - 直接朝 target 走；被 blocked 或（非飞行）脚下无地面时尝试切向滑动（±90° 与 45° 混合）；
// - 持续被挡 > 0.3s 进入 1.2s 绕行子状态，按 seed 稳定选择绕行方向；
// - flying=true 时允许 ground 返回 false（Shade 悬空）；
// - 返回是否移动，outPos 为移动后的位置（z 按 ground 更新或保持）。
bool slideMoveToward(const glm::vec3& pos, const glm::vec3& target, float step, bool flying,
                     const AiQuery& query, int seed, float dt, float& blockedTime, int& detourSide,
                     float& detourTime, glm::vec3& outPos);

class AiRuntime {
public:
    // 载入一个场景的可控敌人（普通杂兵与已激活的召唤预备 actor）。
    // 非可控 actor（Boss / 队长）不在此列，其行为由 BossRuntime 负责。
    void loadScene(const std::vector<AiActorInit>& init, const CombatData& data);
    // 重生：状态 / 计时 / 巡逻点复位（位置复位由 ActorRuntime::resetAfterRespawn 完成）。
    void resetAfterRespawn();

    // 固定步长推进（须在 combat_.tick 之后、玩家 step 之前调用）。
    // actors 必须就是 loadScene 时使用的那份 ActorRuntime（actorIndex 对应）。
    void tick(float dt, ActorRuntime& actors, const glm::vec3& playerPos, bool playerAlive,
              const AiQuery& query);

    std::vector<AiAttackEvent> drainAttackEvents();

    // 查询（index = ActorRuntime actorIndex；未托管返回 Dead / 默认值）
    bool managed(int actorIndex) const;
    AiState state(int actorIndex) const;
    bool moving(int actorIndex) const;

    // 每个 AI actor 的运行时条目（供匿名命名空间的移动助手使用）。
    struct Entry {
        int actorIndex = -1;
        const EnemyDef* def = nullptr;
        glm::vec3 home{0.0f};
        std::vector<glm::vec3> patrol;
        int patrolIndex = 0;
        AiState state = AiState::Idle;
        float stateTime = 0.0f;
        float attackCooldown = 0.0f;
        bool attackHitDone = false;
        bool moving = false;
        // B2：滑动 / 绕行状态
        float blockedTime = 0.0f;
        int detourSide = 0;
        float detourTime = 0.0f;
    };

private:
    Entry* find(int actorIndex);
    const Entry* find(int actorIndex) const;

    std::vector<Entry> entries_;
    std::vector<AiAttackEvent> attackEvents_;
};

} // namespace game
