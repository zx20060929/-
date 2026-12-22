// P3：环境可燃点全局规则（ignitables.json）与纯逻辑瞬时状态机（IgnitableRuntime）。
// 不修改 GLB / 存档 schema；状态仅存在于当前场景运行时。无 GL / GLFW / ImGui 依赖。
#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "game/actor.h"
#include "game/magic.h"
#include "game/world.h"

namespace game {

struct IgnitableData {
    float burningSeconds = 8.0f;
    float emberSeconds = 4.0f;
    float scorchFadeSeconds = 20.0f;
    float burnZoneRadius = 2.5f;
    float burnZoneRefreshSeconds = 1.0f;
    std::string burnStatus = "burn";

    // 事务式加载并校验 ignitables.json；burnStatus 必须引用 reactions.json 已有状态。
    bool load(const std::filesystem::path& dataDir, const MagicData& magic, std::string& error);
};

enum class IgnitableState : unsigned char { Unlit = 0, Burning, Ember, Scorched };

enum class IgnitableEventType : unsigned char {
    Ignited = 0,    // 火命中引燃（含重燃）
    Spread,         // 风助燃：由 sourceId 扩散点燃邻点
    Doused,         // 水命中 Burning/Ember：熄灭并进入 Scorched（蒸汽）
    Ember,          // 燃烧结束进入余烬
    Scorched,       // 余烬结束进入焦痕
    Cleared,        // 焦痕淡出回到 Unlit
};

struct IgnitableEvent {
    int index = -1;
    std::string id;
    IgnitableEventType type = IgnitableEventType::Ignited;
    Element element = Element::Fire;
    glm::vec3 pos{0.0f};
    glm::vec3 sourcePos{0.0f};   // Spread 时的源点位置
    std::string sourceId;
};

// 纯逻辑运行时：每个点保存状态与计时；由 CombatRuntime 拥有/驱动。
class IgnitableRuntime {
public:
    // 载入当前场景静态定义（清空旧状态与事件）；spreadTo 在本场景内解析为邻接索引。
    void load(const std::vector<IgnitableDef>& defs);
    // 回到全部 Unlit（切场景 / 重生时由 CombatRuntime 调用；保留定义）。
    void resetStates();

    int count() const { return static_cast<int>(points_.size()); }
    IgnitableState state(int index) const;
    float timer(int index) const;
    const IgnitableDef* def(int index) const;
    const std::vector<IgnitableDef>& defs() const { return defs_; }
    // 该燃烧点是否存在至少一个尚未燃烧的 spreadTo 邻点（风扩散有效目标）。
    bool hasUnburningSpreadTarget(int index) const;
    int indexOf(const std::string& id) const;

    // 元素命中（基础弹体 / 强化通道 tick）：只按状态迁移产生事件；返回本次是否点燃/改变。
    void applyHit(int index, Element element, const IgnitableData& data);

    // 推进计时（Burning→Ember→Scorched→Unlit）并按刷新间隔对燃烧区敌人施加 burn 状态。
    // 玩家不在 ActorRuntime 中，天然免疫。
    void tick(float dt, const IgnitableData& data, const MagicData& magic, ActorRuntime& actors);

    std::vector<IgnitableEvent> drainEvents();

private:
    struct Point {
        IgnitableDef def;
        std::vector<int> spread;
        IgnitableState state = IgnitableState::Unlit;
        float timer = 0.0f;
        float zoneRefresh = 0.0f;
    };
    void ignite(int index, const IgnitableData& data, const glm::vec3& sourcePos,
                const std::string& sourceId, bool spread);
    void applyBurnZone(const Point& p, float radius, const ElementStatusDef& burn, ActorRuntime& actors);

    std::vector<IgnitableDef> defs_;
    std::vector<Point> points_;
    std::vector<IgnitableEvent> events_;
};

} // namespace game
