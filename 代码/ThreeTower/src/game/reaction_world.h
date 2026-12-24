// G2 通用元素反应世界状态（纯逻辑、无 GL / 无场景依赖，可 headless 自检）：
// - 湿阻燃：水浇湿的藤蔓/木闸/干草/木箱在湿期间不被点燃（火命中冒水汽并提示），湿动作清零厚藤烧穿进度；
// - 厚藤蔓/木闸：基础火无效并提示；强化火持续累积 thickBurnSeconds 后一次性烧穿（锁定幂等，防持续流重复触发）；
// - 轻型木箱：火烧毁后炭化隐藏并停用碰撞，轨道木箱在 crateRespawnSeconds 后起点重生（由会话复原位置与进度防死局）；
// - 火盆/灯座：风 fan_flame 吹旺亮度与风向倾斜角随时间衰减；水 extinguish 熄灭并给出序列回退标记；火点亮清除湿标记。
#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "game/combat.h"

namespace game {

struct ReactionWorldConfig {
    float wetPropSeconds = 8.0f;         // 场景可燃物水湿阻燃持续秒数
    float thickBurnSeconds = 1.2f;       // 厚藤蔓被强化火持续烧穿所需秒数
    float crateRespawnSeconds = 3.0f;    // 轨道木箱烧毁后起点重生秒数
    float channelTickInterval = 0.1f;    // 强化通道单次反应事件对应的累计秒数
    float toastCooldownSeconds = 1.5f;   // 同一目标同类提示最短间隔
};

struct ReactionRulesTarget {
    bool thick = false;          // 厚藤蔓/厚木闸（仅强化火可烧穿）
    bool respawnOnBurn = false;  // 烧毁后自动倒计时重生（S1 轨道木箱防死局）
};

struct ReactionTargetState {
    float wetRemaining = 0.0f;
    float thickAccum = 0.0f;
    bool thickBurnedLatch = false;
    bool crateBurned = false;
    float crateRespawnRemaining = 0.0f;
    float fanBoost = 0.0f;        // 额外亮度系数 0..0.8（实际亮度 = 1 + fanBoost）
    float fanLeanRad = 0.0f;      // 火苗向风向倾斜角 0..0.38 rad
    glm::vec2 fanDir{0.94f, 0.34f};
    bool lit = false;             // 由会话按谜题 / Boss 状态回写同步
};

struct ReactionDecision {
    bool suppress = false;                // true：不进入 puzzles_ / 守护者护盾 / 通用染色分支
    bool showWetSteam = false;            // 浇水瞬间或火打湿地冒水汽特效
    bool showWetBlockedToast = false;     // 节流后的“湿不可燃”提示
    bool showThickBasicHint = false;      // 节流后的“厚藤需强化火”提示
    bool thickProgressTick = false;       // 强化火烧厚藤途中（供火花与进度显示）
    float thickProgress01 = 0.0f;
    bool crateJustBurned = false;         // 木箱本次刚烧毁（会话隐藏部件与禁用碰撞）
    bool fanFlameVisual = false;          // 火盆吹旺（亮度/倾斜参数已更新到 state）
    bool extinguishRollbackSequence = false; // 火盆被水熄灭，会话应同步序列进度与视觉
    bool brazierJustLit = false;          // 火盆点亮（清除会话“被水浇灭覆盖”记录）
};

class ReactionWorld {
public:
    void configure(const ReactionWorldConfig& cfg) { cfg_ = cfg; }
    void clear(); // 切场景/新游戏清空所有目标瞬时状态（保留目标 thick/重生规则配置）
    void setTargetRules(const std::string& targetId, const ReactionRulesTarget& rules);
    ReactionRulesTarget targetRules(const std::string& targetId) const;

    const ReactionTargetState* findState(const std::string& targetId) const;
    ReactionTargetState& mutableState(const std::string& targetId);
    void setTargetLit(const std::string& targetId, bool lit);

    ReactionDecision onReaction(const ReactionEvent& ev, const glm::vec2& windDirNow);
    // 推进湿倒计时、厚藤冷却、吹旺衰减与木箱重生倒计时；返回本次到期重生的木箱 targetId 列表。
    std::vector<std::string> tick(float dt);

private:
    struct Entry {
        ReactionRulesTarget rules;
        ReactionTargetState state;
        float toastCooldown = 0.0f;
    };
    Entry& ensure(const std::string& id);
    Entry* find(const std::string& id);
    bool consumeToast(Entry& e);

    ReactionWorldConfig cfg_;
    std::unordered_map<std::string, Entry> entries_;
};

} // namespace game
