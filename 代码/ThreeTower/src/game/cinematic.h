// 演出时间线运行时（M3）：多镜头机位 + 推近（moveIn）+ 字幕时序 + 可跳过 + 黑边。
// 纯逻辑输出帧数据 {camPos, lookAt, subtitle, letterbox}；由会话应用相机 / 冻结世界 / HUD 绘制。
#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct CinematicFrame {
    bool active = false;
    glm::vec3 camPos{0.0f};
    glm::vec3 lookAt{0.0f};
    std::string subtitle;
    bool letterbox = false;
};

class CinematicRuntime {
public:
    struct Shot {
        glm::vec3 pos{0.0f};        // 机位锚点世界坐标（镜头末端）
        glm::vec3 lookAt{0.0f};     // 注视锚点世界坐标
        float moveIn = 0.0f;        // 推近距离：起始位置沿 lookAt->pos 方向再后退 moveIn
        float hold = 2.0f;          // 镜头时长 s
        std::string subtitle;       // 字幕文本（空 = 无）
        float textDelay = 0.0f;     // 字幕延迟出现 s
    };

    // shot 时间线开始（shots 必须非空）。
    void start(const std::string& id, const std::vector<Shot>& shots, bool skippable, bool letterbox);
    // 推进时间线；返回 true 表示自然结束（已置 active=false）。
    bool tick(float dt);
    // 跳过：立即结束（返回 true 表示本次确实跳过）。结束效果由会话在结束后应用。
    bool skip();

    bool active() const { return active_; }
    const std::string& id() const { return id_; }
    bool skippable() const { return skippable_; }
    int shotIndex() const { return shotIndex_; }
    int shotCount() const { return static_cast<int>(shots_.size()); }
    float shotTime() const { return shotTime_; }
    CinematicFrame frame() const;

private:
    bool active_ = false;
    std::string id_;
    bool skippable_ = true;
    bool letterbox_ = true;
    std::vector<Shot> shots_;
    int shotIndex_ = 0;
    float shotTime_ = 0.0f;
};

} // namespace game
