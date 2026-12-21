// Data-driven combat definitions (M2): enemies.json / player.json / targets.json.
#pragma once

#include "game/magic.h"

#include <filesystem>
#include <string>
#include <vector>

namespace game {

struct TargetDef {
    std::string id;        // 唯一
    std::string scene;     // 场景 id（如 scene_wind_outpost）
    std::string anchor;    // 触发锚点名（ANCHOR_*）
    std::string reaction;  // reactions.json 中的 reaction id
    std::string part;      // 可选：要驱动的 PART_* 节点名，空=无
};

struct EnemyDef {
    std::string kind;            // "Knight" | "Shade" | "CaptainMessenger" | ...
    float hp = 1.0f;             // 心单位（hitsMode=true 时忽略）
    bool hitsMode = false;       // true: 按命中次数结算（Shade）
    int sameElementHits = 1;     // 本堡垒元素命中次数
    int otherElementHits = 2;    // 其他元素命中次数
    float radius = 0.5f;         // 受击球半径 m
    float contactDamageHalf = 0.0f; // 接触伤害（半心，0=无接触伤害）
    float contactCooldown = 1.0f;   // 同一敌人接触伤害间隔 s
    float knockback = 2.0f;      // 击退强度
    std::string variantWind, variantWater, variantFire; // Shade 三变体节点名（其他敌人为空）
};

struct PlayerDef {
    int maxHpHalf = 10;          // 10 = 5 心（必须为正偶数）
    float rollDistance = 4.0f;
    float rollDuration = 0.4f;
    float rollInvulnerable = 0.4f;
    float rollCooldown = 0.8f;
    float hurtInvulnerable = 1.0f;
    float knockbackSpeed = 6.0f;
    float knockbackDuration = 0.2f;
};

// Transactional loader for enemies.json / player.json / targets.json.
// Validation also checks targets[].reaction against MagicData.
class CombatData {
public:
    bool load(const std::filesystem::path& dataDir, const MagicData& magic, std::string& error);

    const EnemyDef* findEnemy(const std::string& kind) const;
    const PlayerDef& player() const { return player_; }
    const std::vector<TargetDef>& targets() const { return targets_; }
    const std::vector<EnemyDef>& enemies() const { return enemies_; }
    // 该敌人类型定义的全部非空变体节点名（Shade 三变体；其他类型返回空）。
    std::vector<std::string> variantsOf(const std::string& kind) const;

private:
    bool loadInternal(const std::filesystem::path& dataDir, const MagicData& magic, std::string& error);

    std::vector<EnemyDef> enemies_;
    PlayerDef player_;
    std::vector<TargetDef> targets_;
};

} // namespace game
