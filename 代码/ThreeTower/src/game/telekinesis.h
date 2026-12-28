// 牵星线克制版纯逻辑模型（白名单道具抓取/搬运/回收/压板奖励）。
// 规格：docs/游玩体验优化方案.md §10。
#pragma once

#include <functional>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

enum class TkPropState : unsigned char { Free, Held, Falling, Locked };

struct TkPropDef {
    std::string id;
    std::string kind = "crate";          // crate | barrel
    float radius = 0.42f;
    float height = 0.8f;
    glm::vec3 homePos{0.0f};
};

struct TkPropRuntime {
    TkPropDef def;
    glm::vec3 pos{0.0f};
    glm::vec3 lastSafePos{0.0f};
    TkPropState state = TkPropState::Free;
    float verticalVel = 0.0f;
    float fallTime = 0.0f;
    bool playerCollisionEnabled = true;
};

struct TkSocketDef {
    std::string id;
    glm::vec3 pos{0.0f};
    float radius = 0.95f;
    std::string acceptKind = "any";     // any | crate | barrel
    std::string rewardFlag;             // 存档 flag：一次性奖励幂等
    std::string journalKey;             // 补充日记 key（如 tk_diary_1 或 diary.xxx）
    float confirmSeconds = 0.4f;
    float holdHeightOffset = 0.0f;      // 压板顶面相对地面高度（支线 B 可为 0.6m）
};

struct TkCylinderObstacle {
    glm::vec3 center{0.0f};             // 底部中心
    float radius = 0.42f;
    float halfHeight = 0.4f;            // center.z 为底，顶为 center.z + 2*halfHeight
    std::string propId;
};

struct TkWorldQuery {
    // 球体从 a 到 b 扫掠（含地形高度夹紧）：写 outPos 为最远安全位置；返回是否提前被墙挡住。
    std::function<bool(const glm::vec3& a, const glm::vec3& b, float radius, glm::vec3& outPos)> sweepSphere;
    // 支撑面高度：given (x,y,refZ) 返回支撑 z（false 表示悬空无支撑）。
    std::function<bool(float x, float y, float refZ, float& outZ)> supportZ;
    // 危险品判定：深沟 / 水 hazard 边缘 0.8m 内 / 门触发半径+1.5m 内 / 低于 killZ+1.5m → true 不可放置。
    std::function<bool(const glm::vec3& bottomCenter)> invalidDropSpot;
    // 手部到道具视线是否畅通（无遮挡 true）。
    std::function<bool(const glm::vec3& a, const glm::vec3& b)> lineOfSightClear;
};

struct TkInput {
    bool toggleModePressed = false;     // G
    bool cancelModePressed = false;     // Esc（由 session 在 Esc 栈中调用 setMode(false) 也可）
    bool grabOrDropPressed = false;     // 模式内左键
    bool cancelGrabPressed = false;     // 模式内右键：取消抓取原地安全放下
    float wheelDelta = 0.0f;            // 模式内滚轮（>0 拉近，<0 推远）
    bool jumpPressed = false;           // 牵物跳跃：先安全放箱
};

struct TkStepEvents {
    bool grabbed = false;
    bool dropped = false;
    bool recoveredToSafe = false;       // 掉深沟/门边/3s无支撑自动回收
    std::string lockedSocketId;         // 本 tick 完成锁定的压板 id
    std::string rewardFlag;             // 若非空且首次达成：发一次奖励
    std::string journalKey;
};

class TelekinesisSystem {
public:
    void configure(const std::vector<TkPropDef>& props, const std::vector<TkSocketDef>& sockets);
    void clearSceneRuntime();   // 切场景/重置时清抓取与模式（不重置 Locked 与已存奖励）

    // 根据存档 flags 恢复已锁定压板与道具 Locked 状态（幂等奖励不重复发）。
    void restoreFromSaveFlags(const std::set<std::string>& flags);

    bool enabled() const { return enabled_; }
    void setEnabled(bool on, const glm::vec3& playerPos = glm::vec3(0.0f));
    // 切换场景/进入模态时强制收线原地安全放下。
    void forceReleaseToSafe();

    std::string heldPropId() const { return heldId_; }
    const std::string& highlightedPropId() const { return highlightedId_; }
    float holdDistance() const { return holdDistance_; }
    float holdDistanceMin() const { return 2.5f; }
    float holdDistanceMax() const { return 10.0f; }

    const std::vector<TkPropRuntime>& props() const { return props_; }
    const std::vector<TkSocketDef>& sockets() const { return sockets_; }
    bool socketSolved(const std::string& socketId) const;
    int solvedSocketCount() const;

    // 固定步长推进。handOrigin 为手部世界坐标，camEye/aimDir 为准星射线（用于目标点与候选拾取）。
    TkStepEvents tick(float dt, const TkInput& in, const glm::vec3& playerPos, const glm::vec3& handOrigin,
                      const glm::vec3& camEye, const glm::vec3& aimDir, const TkWorldQuery& query);

    // 非抓取中道具对玩家的解析圆柱障碍（O(n)，最多 8 个，忽略 Held）。
    void collectPlayerObstacles(std::vector<TkCylinderObstacle>& out) const;

    // 纯函数：给定压板与道具状态，判断是否满足吸附确认几何条件。
    static bool socketGeometryMatch(const TkSocketDef& s, const TkPropRuntime& p);

private:
    int findProp(const std::string& id);
    int findSocket(const std::string& id);
    void releaseHeld(bool safeDrop, const glm::vec3& handOrigin, const glm::vec3& camEye,
                     const glm::vec3& aimDir, const TkWorldQuery& query, TkStepEvents& ev);
    bool tryGrab(const glm::vec3& handOrigin, const glm::vec3& camEye, const glm::vec3& aimDir,
                 const glm::vec3& playerPos, const TkWorldQuery& query);

    std::vector<TkPropRuntime> props_;
    std::vector<TkSocketDef> sockets_;
    std::vector<bool> socketSolved_;
    std::vector<float> socketTimers_;
    std::vector<bool> rewardGranted_;
    bool enabled_ = false;
    std::string heldId_;
    std::string highlightedId_;
    float holdDistance_ = 4.5f;
};

void runTelekinesisSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check);

} // namespace game
