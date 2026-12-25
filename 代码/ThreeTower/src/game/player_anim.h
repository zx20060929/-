// 主角分层动画运行时（阶段 B）：数据驱动的 clip 映射 / 基础层状态机 / 上半身叠加层 / 次级摆动配置。
// 纯逻辑、无 GL 依赖：headless 自检直接驱动 PlayerAnimator；GameSession 每帧把输出写入 SkinnedInstance。
#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <vector>

#include "game/magic.h"

namespace game {

// 次级摆动分组（按 J_Sec_* 节点名字段分类；Default = 其余）。
enum class SecondaryGroup : int { Default = 0, Hair, Sleeve, Hakama, Skirt, SashTail, Ribbon, Charm, Count };
const char* secondaryGroupName(SecondaryGroup group);
SecondaryGroup classifySecondaryBone(const std::string& nodeName);

struct SecondaryGroupCfg {
    float stiffness = 70.0f;
    float damping = 11.0f;
    float maxAngleDeg = 20.0f;
};

struct SecondarySwayCfg {
    bool enabled = true;
    SecondaryGroupCfg groups[static_cast<int>(SecondaryGroup::Count)];
};

struct PlayerAnimClipCfg {
    std::string clip;
    bool loop = false;
    float speed = 1.0f;
    float start = 0.0f;
    float end = -1.0f;       // <0 = 由 clip 时长决定
    float refSpeed = 0.0f;   // >0 = 移动 clip 的自然速度（m/s）
};

struct PlayerAnimElementCfg {
    std::string castClip;
    float basicStart = 0.0f;   // 基础施法在 clip 内的起始时间
    float releaseMark = 0.0f;  // clip 内的释放帧时间
    float quickSpeed = 1.0f;   // 基础播放速率
    float castSpeed = 1.0f;    // 强化播放速率
};

struct PlayerAnimFadeCfg {
    float locomotion = 0.20f;
    float oneshot = 0.08f;
    float castIn = 0.06f;
    float castOut = 0.12f;
};

struct PlayerAnimFidgetCfg {
    float idleDelay = 9.0f;
    float cooldown = 14.0f;
};

struct PlayerAnimConfig {
    int schemaVersion = 1;
    // 按 PlayerAnimClipCfg 语义命名的固定槽位。
    PlayerAnimClipCfg idle, jog, sprint, jumpStart, fall, land, hit, death, charge, chargeEnd, idleFidget;
    std::array<PlayerAnimElementCfg, 3> elements;   // 索引 = Element（Wind/Water/Fire）
    PlayerAnimFadeCfg fade;
    PlayerAnimFidgetCfg fidget;
    SecondarySwayCfg secondary;

    // 派生时间（加载器统一计算）：基础前摇与强化前摇（秒）。
    float basicWindup(Element element) const;
    float chargedWindup(Element element) const;
};

bool loadPlayerAnimConfig(const std::filesystem::path& path, PlayerAnimConfig& out, std::string& error);

// 每帧动画状态输入（由会话或自检填写）。
struct PlayerAnimInput {
    float speed = 0.0f;       // 水平速度 m/s
    bool sprinting = false;   // 按住 Shift 冲刺
    bool grounded = true;
    float velZ = 0.0f;
    bool landed = false;      // 本步落地边沿
};

// 写给 SkinnedInstance 的采样参数。
struct PlayerAnimFrame {
    int baseClip = -1;
    float baseTime = 0.0f;
    float baseSpeed = 1.0f;
    int prevClip = -1;
    float prevTime = 0.0f;
    float prevSpeed = 1.0f;
    float fade01 = 1.0f;
    int overlayClip = -1;
    float overlayTime = 0.0f;
    float overlaySpeed = 1.0f;
    float overlayWeight = 0.0f;
};

class PlayerAnimator {
public:
    // clipNames / clipDurations 与加载后的 AnimClip 顺序一一对应（缺失 clip 名报错拒绝）。
    bool init(const PlayerAnimConfig& config, const std::vector<std::string>& clipNames,
              const std::vector<float>& clipDurations, std::string& error);
    bool initialized() const { return baseClip_ >= 0; }
    const PlayerAnimConfig& config() const { return *config_; }

    // 事件入口（由会话在边沿 / 自检直接调用）。
    void onBasicCast(Element element);
    void onChargeStarted(Element element);
    void onChargedReleaseStarted(Element element);
    void onChannelStarted();
    void onChannelEnded();
    void onHurt();
    void onDied();
    void onRespawn();

    // 每帧推进并输出。dt = 0 只做状态判定与输出（不推进时间）。
    void update(float dt, const PlayerAnimInput& state, PlayerAnimFrame& out);

    // 只读观测（自检 / 调试）。
    int baseClip() const { return baseClip_; }
    int overlayClip() const { return overlay_.kind == OverlayKind::None ? -1 : overlay_.clip; }
    float overlayWeight() const { return overlay_.kind == OverlayKind::None ? 0.0f : overlay_.weight; }
    float fade01() const { return fade01_; }
    bool dead() const { return baseState_ == BaseState::Death; }
    float idleTime() const { return idleTime_; }
    float fidgetCooldown() const { return fidgetCooldown_; }
    bool channelActive() const { return channelActive_; }
    // 叠加层语义标签（自检用）："none" / "cast_basic" / "cast_charged" / "charge_loop" / "charge_release" / "hit" / "fidget"
    const char* overlayTag() const;
    // 基础层语义标签："idle" / "jog" / "sprint" / "jump_start" / "fall" / "land" / "death"
    const char* baseTag() const;

private:
    enum class BaseState { Locomotion, JumpStart, Fall, Land, Death };
    enum class OverlayKind { None, CastBasic, CastCharged, ChargeLoop, ChargeRelease, Hit, Fidget };

    struct OverlayState {
        OverlayKind kind = OverlayKind::None;
        int clip = -1;
        float time = 0.0f;
        float speed = 1.0f;
        float weight = 0.0f;
        float fadeIn = 0.06f;
        float fadeOut = 0.12f;
        float endTime = 0.0f;   // 到达后结束（非循环）
        bool loop = false;
        bool finishing = false; // 权重目标为 0
    };

    void resetState();
    void setBase(int clip, float time, float speed, float fadeDur, BaseState state);
    void advanceBase(float dt, const PlayerAnimInput& state);
    void updateLocomotion(float dt, const PlayerAnimInput& state);
    void updateOverlay(float dt, const PlayerAnimInput& state);
    bool startOverlay(OverlayKind kind, int clip, float time, float speed, float endTime, bool loop,
                      float fadeIn, float fadeOut);
    void clearOverlay();
    void fallbackToChargeLoop();
    float clipDuration(int clip) const;
    static int overlayPriority(OverlayKind kind);

    const PlayerAnimConfig* config_ = nullptr;
    std::vector<float> durations_;

    int idleClip_ = -1, jogClip_ = -1, sprintClip_ = -1, jumpStartClip_ = -1, fallClip_ = -1;
    int landClip_ = -1, hitClip_ = -1, deathClip_ = -1, chargeClip_ = -1, chargeEndClip_ = -1;
    int fidgetClip_ = -1;
    int castClip_[3] = {-1, -1, -1};

    BaseState baseState_ = BaseState::Locomotion;
    int baseClip_ = -1;
    float baseTime_ = 0.0f;
    float baseSpeed_ = 1.0f;
    float baseFadeDur_ = 0.2f;
    int prevClip_ = -1;
    float prevTime_ = 0.0f;
    float prevSpeed_ = 1.0f;
    float fade01_ = 1.0f;
    bool wasGrounded_ = true;
    bool jumpStartUsed_ = false;

    OverlayState overlay_;
    bool channelActive_ = false;
    float idleTime_ = 0.0f;
    float fidgetCooldown_ = 0.0f;
};

} // namespace game
