// Data-driven combat definitions (M2): enemies.json / player.json / targets.json.
#pragma once

#include "game/magic.h"

#include <filesystem>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct TargetDef {
    std::string id;        // 唯一
    std::string scene;     // 场景 id（如 scene_wind_outpost）
    std::string anchor;    // 触发锚点名（ANCHOR_*）
    glm::vec3 offset{0.0f}; // 可选：相对锚点的世界偏移（引擎 Z-up；如 S2_tank_l 移到水箱外侧可被基础水球命中）
    std::string reaction;  // reactions.json 中的 reaction id
    std::string part;      // 可选：要驱动的 PART_* 节点名，空=无
    std::string auxPart;   // 可选：同时点亮的附带部件（S3 火盆燃料 / 远端火盆）
    std::string flameAnchor; // 可选：点亮时的火焰/光效锚点（点光 VFX）
    bool continuous = false; // M3: 强化通道每 tick（0.1s）持续发出反应事件（不去重）
    bool thick = false;      // G2：厚藤蔓/厚木闸变体（基础火不可烧毁，仅强化火持续烧穿）
};

struct EnemyAiDef {
    float moveSpeed = 2.5f;         // 追击速度 m/s
    float patrolSpeed = 1.2f;       // 巡逻速度 m/s
    float detectRadius = 8.0f;      // 发现玩家水平半径 m
    float attackRange = 1.8f;       // 近战触发距离 m
    float attackWindup = 0.8f;      // 攻击前摇 s（命中帧）
    float attackRecover = 0.6f;     // 攻击后摇 s
    float attackCooldown = 1.2f;    // 攻击冷却 s
    float attackDamageHalf = 0.0f;  // 近战伤害（半心，0 = 无主动近战，仅接触伤害）
    float leashRadius = 12.0f;      // 离出生点超过此水平距离则脱战回巡逻
    float attackArcDeg = 120.0f;    // B1：近战扇形角度（度）；命中帧按距离 + 扇形判定
    bool flying = false;            // B4：飞行单位（Shade）允许在无地面区域悬空移动
};

struct EnemyShieldDef {
    bool enabled = false;          // Knight 正面盾：非破盾状态下正面挡水火
    float frontAngleDeg = 60.0f;   // 入射方向与朝向夹角 < 此角度判正面
    unsigned blocksMask = 0;       // 被盾挡的元素位掩码（bit = Element 枚举值）
};

// Boss / 队长参数（enemies.json "boss" 块，可选）。
struct BossDef {
    bool defined = false;
    std::string templateType = "captain";   // captain | millstone | sludge | ashguard
    std::string triggerAnchor;
    float triggerRadius = 6.0f;
    std::string introCinematic;
    std::string endCinematic;
    float phaseThreshold = 0.5f;   // 仅队长模板使用（HP 比例进入二阶段）；守护者按窗口轮次切换
    std::string defeatCaptain;    // 写 save.defeatedCaptains（队长）
    std::string defeatFlag;       // 或写 save.flags（守护者 / 队长）
    int fortressIndex = -1;       // D4：击败后净化对应堡垒外景（0=风语哨垒 1=潮闸堡 2=余烬岗）
    float moveSpeed = 2.4f;
    // 近战
    float attackRange = 2.8f;
    float attackArcDeg = 130.0f;
    float attackWindup = 0.7f;
    float attackRecover = 0.5f;
    float attackCooldown = 1.6f;
    float attackDamageHalf = 2.0f;
    // 冲刺
    bool chargeEnabled = false;
    float chargeWindup = 1.0f;
    float chargeSpeed = 12.0f;
    float chargeDuration = 0.6f;
    float chargeDamageHalf = 2.0f;
    float chargeTriggerDist = 9.0f;
    float chargeCooldown = 6.0f;
    float chargeHitRadius = 1.4f;
    // 召唤
    bool summonEnabled = false;
    int summonCount = 2;
    float summonCooldown = 12.0f;
    float summonWindup = 0.6f;
    // Millstone / 守护者：根须暴露 + 输出窗口 + 二轮技能
    int rootsCount = 3;
    float rootExposureNeeded = 2.0f;
    float rootExposureDecay = 1.5f;
    float windowDuration = 10.0f;
    float windowDamageCap = 10.0f;
    bool slamEnabled = false;                 // "slam" 块存在时启用（AshGuard 无砸地）
    float slamRadius = 3.5f;
    float slamWindup = 1.0f;
    float slamDamageHalf = 2.0f;
    float slamCooldown = 3.0f;
    float rollWindup = 0.5f;
    float rollSpeed = 7.0f;
    float rollDuration = 0.5f;
    // M4：动作 clip 数据化（不同敌人 clip 名不同：信使长 Attack_Slash，治水官 Attack_Swing 等）
    std::string meleeClip = "Attack_Slash";   // 近战弧 clip
    std::string chargeStyle = "dash";         // 冲刺槽位行为：dash 直线冲锋 | ring 环身 AoE | leap 跃砸（守护者）
    std::string chargeClip = "Skill_Charge";  // 队长冲刺/技能 clip
    float ringRadius = 3.8f;                  // ring：环身 AoE 半径
    std::string rollClip = "Attack_Roll";     // 守护者二轮位移 clip（泥沼怪 Attack_Leap）
    bool rollAoE = false;                     // 位移结束落地 AoE（leap 落点淤泥池）
    // 击败时解放的外景建筑索引（0 风车 / 1 水车 / 2 烽火塔；-1 = 不直接解放建筑）。
    int cleanBuilding = -1;
    // M4：守护者护盾点视觉挂钩（每点覆盖层前缀 / 反应目标 id 前缀 / 破盾整体壳）
    // 守护者模板必须显式配置 shieldTargetPrefix；不再提供跨守护者的默认前缀，
    // 避免漏配时静默指向其他场景目标（如 S1 根须 / 错误的覆盖层前缀）。
    std::string shieldOverlayPrefix;   // 每点隐藏节点前缀（空=无逐点覆盖层）
    std::string shieldTargetPrefix;    // targets.json 目标 id 前缀（VFX 定位，守护者必填）
    // 护盾点反应动作门控（reactions.json action）：仅该 action 的命中才累积 exposure。
    // 磨盘 break_roots（强化风）/ 泥沼怪 flush_mud（强化水）；空 = 不接受任何命中。
    std::string shieldAction;
    std::string shellOverlay;                                  // 护盾整体覆盖层（泥沼怪 OVERLAY_SludgeShell）
    float liberateDuration = 4.5f;            // Liberate 演出时长（磨盘 4.5s / 泥沼怪 4.0s / 灰烬守卫 4.0s）
    // M5：AshGuard 二阶段吹灭已点亮灯座（Attack_Extinguish，可重新点亮）
    bool extinguishEnabled = false;
    float extinguishCooldown = 5.0f;
    float extinguishWindup = 0.6f;
    float extinguishRecover = 0.4f;
    std::string extinguishClip = "Attack_Extinguish";
    // G6：队长/守护者区分机制数值（数据外置）
    float chargeCooldownPhase2 = 0.0f;    // 二阶段冲刺/冲撞冷却秒（0 = 用基础冷却；信使长 2.8s）
    int ringCountPhase2 = 1;              // 二阶段环波连发数量（治水官 3 道水圈、守夜长 2 道火环）
    float ringWaveSpeed = 5.0f;           // RingWave 扩散速度 m/s
    float ringWaveMaxRadius = 6.5f;       // RingWave 最大半径 m
    float ringIntervalSeconds = 0.38f;    // 多环连发间隔秒
    float zoneRadius = 2.4f;              // 一阶段场地水洼/泥池/火区半径
    float zoneRadiusPhase2 = 3.6f;        // 二阶段场地水洼/泥池/燃烧地面半径（变大）
    float zoneDuration = 12.0f;           // 场地表面区持续秒数
    float zoneSlowMul = 0.55f;            // 水洼/泥池减速倍率
    float zoneFireDamagePerSecond = 1.0f; // 燃烧地面伤害（半心/秒；1.0 = 每秒半心）
    float ashCounterDelay = 1.25f;        // 灰烬守卫二阶段点 1 灭 1 黑雾准备延迟秒（抢 4 盏同亮窗口）
    float mudSlingCooldown = 3.4f;        // 泥沼怪一阶段淤泥甩击落泥池间隔秒
    float rollSpeedPhase2 = 9.5f;         // 老磨盘二轮滚动冲撞速度 m/s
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
    EnemyAiDef ai;               // 通用敌人 FSM 参数（enemies.json "ai" 块）
    EnemyShieldDef shield;       // 正面盾（enemies.json "shield" 块，如 Knight）
    BossDef boss;                // 队长 / Boss 参数（enemies.json "boss" 块）
};

struct PlayerDef {
    int maxHpHalf = 10;          // 10 = 5 心（必须为正偶数）
    float moveSpeed = 6.0f;      // 跑速 m/s（玩法设计 §4.1 初始值）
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
