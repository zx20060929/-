// 黯蚀雾体积纯逻辑：由强化风持续吹散（dispelSeconds），吹散后渐隐并可写存档 flag。
// 只放置在可选奖励凹地/近路，不阻挡无宝珠的主线流程。
#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct CorruptFogZone {
    std::string id;
    glm::vec3 center{0.0f};
    float radius = 2.5f;
    float dispelSeconds = 1.5f;   // 强化风持续吹散所需秒数
    float fadeSeconds = 0.8f;     // 吹散后烟雾渐隐时间
    int sceneGroup = 0;           // 所属场景组（0 室外，1..6 对应室内）

    // 运行时（不入档，靠 dispelled 存档恢复）
    float exposure = 0.0f;
    bool dispelled = false;
    float fadeRemaining = 0.0f;
};

struct CorruptFogEvents {
    std::vector<std::string> dispelledIds; // 本帧刚吹散的雾 id
    std::vector<std::string> basicWindTriedIds; // 本帧基础风尝试吹散（会话节流提示）
};

class CorruptFogSystem {
public:
    void clear();
    void addZone(const CorruptFogZone& zone);
    void setDispelledInstant(const std::string& id);
    bool isDispelled(const std::string& id) const;
    std::vector<std::string> dispelledIds() const;

    // windActive=false 时仅推进渐隐与曝光微衰减；windActive=true 且锥线命中雾球时结算风等级。
    CorruptFogEvents tick(float dt, bool windActive, const glm::vec3& windOrigin,
                          const glm::vec3& windDir, float windRange, bool chargedWind,
                          int activeSceneGroup);

    // 当前残留可见度（1 正常 → 0 完全消散），供粒子浓度/渲染透明度使用。
    float visibility(const CorruptFogZone& zone) const;
    const std::vector<CorruptFogZone>& zones() const { return zones_; }
    std::vector<CorruptFogZone>& zonesMutable() { return zones_; }

private:
    std::vector<CorruptFogZone> zones_;
};

} // namespace game
