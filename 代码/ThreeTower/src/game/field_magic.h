// 三系脱手元素法术场与双招牌融合（纯逻辑，无 GL / GLFW 依赖，60Hz 固定步长）。
// 规格：docs/游玩体验优化方案.md §5。
#pragma once

#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "game/magic.h"

namespace game {

struct FieldMagicElementParams {
    float radius = 3.0f;
    float height = 5.0f;
    float duration = 5.0f;
    float cooldown = 4.0f;
    float chargeTime = 1.0f;
    float maxOverhold = 1.5f;
    float tickInterval = 0.1f;
    float damagePerSecond = 1.4f;
    float range = 12.0f;
    float discreteConeDeg = 3.0f;
};

struct FieldMagicConfig {
    // 索引 0=Wind, 1=Water, 2=Fire
    FieldMagicElementParams elements[3] = {
        {3.0f, 5.0f, 5.0f, 4.0f, 1.0f, 1.5f, 0.1f, 1.2f, 12.0f, 3.0f},
        {3.2f, 4.0f, 5.0f, 4.0f, 1.0f, 1.5f, 0.1f, 1.4f, 14.0f, 3.0f},
        {3.0f, 4.0f, 5.0f, 4.0f, 1.0f, 1.5f, 0.1f, 1.6f, 14.0f, 3.0f},
    };
    float firenadoMinDuration = 7.0f;
    float firenadoDps = 2.2f;
    float firenadoPullSpeed = 2.0f;
    float firenadoBurstRadius = 2.5f;
    float firenadoBurstDamage = 0.8f;
    float overlapRatioFirenado = 0.7f;
    float steamRadius = 4.0f;
    float steamDamage = 2.0f;
    float steamCloudDuration = 4.0f;
    float overlapRatioSteam = 0.65f;
    float lampBindMaxHorizontalDist = 2.5f;
    int maxFields = 2;
};

struct ElementField {
    int id = 0;
    Element baseElement = Element::Wind;     // 机关反应元素（融合后也不改）
    Element visualElement = Element::Wind;   // 融合后视觉元素
    bool fusedFirenado = false;
    glm::vec3 center{0.0f};                  // 贴地底点
    float radius = 3.0f;
    float height = 5.0f;
    float remaining = 5.0f;
    float tickAccum = 0.0f;
    int ownerCastSerial = 0;
    int boundLampIndex = -1;                 // S3 灯座专用：-1 非灯场或尚未绑定
};

struct SteamCloud {
    int id = 0;
    glm::vec3 center{0.0f};
    float radius = 4.0f;
    float remaining = 4.0f;
};

struct FieldTargetInfo {
    std::string id;
    std::string reactionId;
    std::string part;
    glm::vec3 center{0.0f};
    glm::vec3 halfExtents{0.5f};
    bool continuous = false;
    bool ashLamp = false;       // S3_lamp_* 特殊灯座
    int lampIndex = -1;         // ashLamp 时为 0..3
};

struct FieldEnemyInfo {
    int index = -1;
    glm::vec3 pos{0.0f};        // 脚底或中心（配合 centerZOffset 使用）
    float centerZOffset = 0.8f;
    float radius = 0.5f;
    bool boss = false;          // Boss/队长免疫推拉
    bool shade = false;         // 轻型 Shade 受炎旋牵引
    bool alive = true;
};

struct FieldReactionRequest {
    std::string targetId;
    Element element = Element::Wind;   // 机关反应元素（field.baseElement）
    bool discreteDirect = false;       // true = 释放瞬间直瞄单次；false = 持续 tick
    int targetIndex = -1;              // 在传入 targets 数组中的下标
    float dt = 0.0f;                   // 持续作用秒数（供 onShieldProgress 秒数制）
    bool lampBound = false;            // true = 对 S3 灯座的火/水场作用
    int lampIndex = -1;
};

struct FieldEnemyEffect {
    int enemyIndex = -1;
    Element element = Element::Wind;
    float damage = 0.0f;
    bool applyBurn = false;
    bool applyWet = false;
    float pushX = 0.0f;                 // 水平推力速度 m/s
    float pushY = 0.0f;
};

// 释放瞬间直瞄离散目标查询：session 传入相机射线 (rayOrigin, rayDir) 与已命中距离上限。
struct FieldDirectAimQuery {
    glm::vec3 rayOrigin{0.0f};
    glm::vec3 rayDir{0.0f, 1.0f, 0.0f};
    bool segmentClear = true;           // 由 session 用 collision_.segmentHit 判断目标是否被墙挡
};

struct FieldTickResult {
    std::vector<FieldReactionRequest> reactions;
    std::vector<FieldEnemyEffect> enemyEffects;
    struct Burst {
        glm::vec3 pos{0.0f};
        float radius = 2.5f;
        float damage = 0.8f;
        bool steam = false;
    };
    std::vector<Burst> bursts;           // 需要结算伤害/特效的爆发（蒸汽爆对普通敌人致盲由 session 读 steamClouds）
    std::vector<int> ignitedLampIndices; // 仅视觉/事件提示用（真实 lit 由 boss 判定）
};

enum class FieldChargePhase : unsigned char { Idle, Charging, ChargeReady };
enum class FieldChargeEvent : unsigned char { None, Started, CancelledEarly, Released, AutoReleased, CancelledNoCooldown };

// 右键蓄力状态机（纯逻辑）：
// - RMB 按下（有宝珠且该元素场 CD 就绪、地面、非骑帚）→ Charging
// - 累计 < chargeTime 松开 → CancelledEarly（无 CD、不产场）
// - 满蓄后松开 → Released；满蓄继续握满 maxOverhold（总 2.5s）→ AutoReleased
// - 左 Ctrl 闪避或模态取消 → CancelledNoCooldown
class FieldChargeController {
public:
    void configure(const FieldMagicConfig& cfg) { cfg_ = cfg; }
    void reset();   // 清回 Idle（不发事件）
    // canBegin 由调用方判断（宝珠、CD、地面、非骑帚等）；rbPressed/rbReleased 为边沿，rbHeld 为按住。
    // outElement 在 Released/AutoReleased 时给出要释放的元素。
    FieldChargeEvent tick(float dt, Element element, bool rbPressed, bool rbReleased, bool rbHeld,
                          bool canBegin, bool cancelRequested, Element& outElement);
    FieldChargePhase phase() const { return phase_; }
    float heldTime() const { return heldTime_; }
    float ratio() const;              // 0..1 蓄力进度
    Element element() const { return element_; }
    void setBufferedPress(bool on) { bufferedPress_ = on; }
    bool bufferedPress() const { return bufferedPress_; }
    void clearBuffer() { bufferedPress_ = false; }

private:
    FieldMagicConfig cfg_;
    FieldChargePhase phase_ = FieldChargePhase::Idle;
    float heldTime_ = 0.0f;
    Element element_ = Element::Wind;
    bool bufferedPress_ = false;       // 左键基础前摇期间按下 RMB 的 0.25s 缓冲
    float bufferTime_ = 0.0f;
};

class FieldMagicSystem {
public:
    void configure(const FieldMagicConfig& cfg) { cfg_ = cfg; }
    const FieldMagicConfig& config() const { return cfg_; }
    void clearAll();

    // 释放一个脱手元素场（center 已贴地）。返回新生成场 id（若立即触发融合被消耗则返回触发融合后的场 id 或 0）。
    // 规则：同元素最多 1 个；总数超 maxFields 挤掉最旧场；水火/风火新场重叠触发融合。
    int spawnField(Element element, const glm::vec3& center);

    // 每固定步长推进（暂停/模态时 session 不调用即自然冻结）。
    // targets 为当前场景反应目标；enemies 为当前场景敌情（仅用于伤害与推拉计算）；
    // canAffectTarget(targetId/index) 由 session 注入 LOS 判定（场心抬高 1m 到目标中心无遮挡），返回 false 表示墙后不吃场。
    FieldTickResult tick(float dt, const std::vector<FieldTargetInfo>& targets,
                         const std::vector<FieldEnemyInfo>& enemies,
                         const std::function<bool(int, const glm::vec3&, const glm::vec3&)>& hasLineOfSight);

    // 释放场瞬间的离散目标精准直瞄：在 coneDeg 内找最近、距离 <= range、无遮挡的离散非灯目标（含 S5 阀门）。
    // 找到则写入 result.reactions（discreteDirect=true）并返回 true。
    bool applyDirectAimOnRelease(Element element, const FieldDirectAimQuery& aim, float range,
                                 const std::vector<FieldTargetInfo>& targets,
                                 const std::function<bool(int)>& targetLosClear,
                                 FieldTickResult& result) const;

    // 左键基础弹与现有场重叠检测（每次弹体移动后调用）：
    // - 火弹进未融合风场 → 风场转炎旋（不消耗弹体），返回 1
    // - 火弹进水场 / 水弹进火场 → 蒸汽爆并消耗对应场（弹体应由调用方销毁），返回 2
    // - 其它（含炎旋中再进火弹）→ 返回 0
    int onBasicProjectileOverlap(Element projElement, const glm::vec3& projPos, float projRadius,
                                 std::vector<FieldTickResult::Burst>& outBursts);

    // 蒸汽云雾：返回所有活跃云雾（供 AI 视线遮挡判定）；steamSightObscured(a,b) 判断线段中点或任一端是否位于某云雾圆柱内。
    const std::vector<ElementField>& fields() const { return fields_; }
    std::vector<ElementField>& mutableFields() { return fields_; }
    const std::vector<SteamCloud>& steamClouds() const { return clouds_; }
    bool sightObscuredBySteam(const glm::vec3& a, const glm::vec3& b) const;

    // 计算某元素场 CD（session 也可自行存 CD；这里提供纯数组工具供自检测用）。
    static int elementIndex(Element e) { return static_cast<int>(e); }
    bool hasWindFieldUnfused() const;

private:
    FieldMagicConfig cfg_;
    std::vector<ElementField> fields_;
    std::vector<SteamCloud> clouds_;
    int nextId_ = 1;
    int nextSerial_ = 1;
    // 触发蒸汽融合过的「场对实例编号对」防重复（蒸汽爆即销毁场，本来也只爆一次；记录供断言）。
    int steamComboCount_ = 0;
    int firenadoComboCount_ = 0;

public:
    int steamComboCount() const { return steamComboCount_; }
    int firenadoComboCount() const { return firenadoComboCount_; }
};

// 脱手场落点纯函数：从相机射线命中点 surfacePoint 水平距离相对 handOrigin 夹紧到 maxRange，
// 取 groundZ(x,y,refZ)，再用 overlapsAt(candidate, 0.5f) 检查与墙体重叠：重叠则沿「落点→玩家」每次退 0.5m 直到无阻挡
// （最多退到距 handOrigin 1.5m）。返回最终贴地中心。
glm::vec3 resolveFieldLanding(const glm::vec3& handOrigin, const glm::vec3& surfacePoint, float maxRange,
                              const std::function<float(float, float, float)>& groundZ,
                              const std::function<bool(const glm::vec3&, float)>& overlapsAt);

// 蒸汽云雾遮挡纯函数（AiQuery.sightObscured 可直接绑定）：线段 ab 采样/中点判定与云雾圆柱相交。
bool segmentIntersectsCylinder(const glm::vec3& a, const glm::vec3& b, const glm::vec3& center,
                               float radius, float height);

// 无头自检入口（断言由主 Agent 自检框架回调 check(bool, name, detail)）。
void runFieldMagicSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check);

} // namespace game
