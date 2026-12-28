// 敌方投射物系统（水蚀影水泡、治水官远距水弹等）与我方弹体对消（纯逻辑，无 GL 依赖）。
// 规格：docs/游玩体验优化方案.md §7.3。由 AI Worker 实现 .cpp，主 Agent 在 session 接入。
#pragma once

#include <functional>
#include <vector>

#include <glm/glm.hpp>

#include "game/magic.h"

namespace game {

struct EnemyProjectile {
    int id = 0;
    Element element = Element::Water;
    glm::vec3 pos{0.0f};
    glm::vec3 vel{0.0f};
    float radius = 0.28f;
    float lifeRemaining = 1.8f;
    int damageHalf = 1;
    float wetSlowDuration = 2.0f;     // 0 表示无减速
    float wetSlowMul = 0.8f;
    int ownerActorIndex = -1;
};

// 我方弹体只读视图（session 从 CombatRuntime::projectiles() 构造；prevPos 用于线段扫掠对消）。
struct EnemyProjPlayerShotView {
    int index = -1;                   // 在 session 我方弹体数组中的下标（用于销毁）
    glm::vec3 prevPos{0.0f};
    glm::vec3 pos{0.0f};
    float radius = 0.35f;
    bool active = true;
};

struct EnemyProjWorldQuery {
    // 线段 from->to 与世界静态结构（COL 墙/门/地形）相交：返回 true 写 outHitPos 为最近交点。
    std::function<bool(const glm::vec3& from, const glm::vec3& to, glm::vec3& outHitPos)> hitWorld;
};

struct EnemyProjPlayerHit {
    glm::vec3 pos{0.0f};
    int damageHalf = 1;
    Element element = Element::Water;
    int ownerActorIndex = -1;
    float wetSlowDuration = 2.0f;
    float wetSlowMul = 0.8f;
    glm::vec3 dir{0.0f, -1.0f, 0.0f};
};

struct EnemyProjTickOut {
    std::vector<EnemyProjPlayerHit> playerHits;
    std::vector<int> cancelledPlayerShots;  // 与我方弹体对消后应销毁的 playerShots 下标（session 调 combat 接口移除）
    std::vector<glm::vec3> impactPoints;    // 撞墙/地形销毁位置（水花/火星 VFX）
    std::vector<glm::vec3> cancelPoints;    // 弹体对消位置（火花/蒸汽 VFX + 节流音效）
};

// 两线段最短距离平方（3D），供弹体扫掠对消纯函数使用。
float segmentSegmentDistSq(const glm::vec3& a0, const glm::vec3& a1,
                           const glm::vec3& b0, const glm::vec3& b1);

class EnemyProjectileSystem {
public:
    static constexpr int kMaxProjectiles = 32;

    void clear() { items_.clear(); }
    int count() const { return static_cast<int>(items_.size()); }
    const std::vector<EnemyProjectile>& projectiles() const { return items_; }
    std::vector<EnemyProjectile>& mutableProjectiles() { return items_; }

    // 生成一颗敌方弹体：max 32，超出时回收最老一颗非 Boss 弹（ownerActorIndex 为负或调用方标记）再发射；返回新弹 id。
    int spawn(const glm::vec3& pos, const glm::vec3& vel, Element element, float radius, float life,
              int damageHalf, int ownerActorIndex, float wetSlowDuration = 2.0f, float wetSlowMul = 0.8f);

    // 固定步长推进：先按线段扫掠检测 ①撞世界 ②与玩家胶囊（脚底 playerPos，半径 playerRadius，高 playerHeight）
    // ③与我方弹体线段对消（最小距离 <= 两半径和 + 0.15m，两颗弹都销毁）。玩家无敌拦截由 session 的 tryEnemyHitPlayer 处理，
    // 命中玩家时本函数也先返回 hit 条目（若 session 需要无敌挡下，可在 playerInvulnerable 参数为 true 时仍销毁弹体但不写 playerHits）。
    EnemyProjTickOut tick(float dt, const glm::vec3& playerPos, float playerRadius, float playerHeight,
                          bool playerInvulnerable, const EnemyProjWorldQuery& world,
                          const std::vector<EnemyProjPlayerShotView>& playerShots);

    // 风场吹偏慢速水泡：位于 center 半径 radius 内的水泡速度方向向外/侧向偏转（每 tick 角速度上限 maxTurnRadPerSec）。
    void deflectByWindField(const glm::vec3& center, float radius, float maxTurnRadPerSec, float dt);

    // 移除指定 id 集合的弹体（我方对消后若需精确移除可调；普通 tick 已内部处理）。
    void removeById(int id);

private:
    std::vector<EnemyProjectile> items_;
    int nextId_ = 1;
};

} // namespace game
