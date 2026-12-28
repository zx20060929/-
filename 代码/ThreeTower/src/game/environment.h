// 环境纯逻辑：区域污染度 0..1 补间、风场（基础风 + 风魔法局部风向）、地表效果区
// （泥池/水洼减速、燃烧地面）、昼夜循环关键帧与晴/雨/雾天气状态机。无 GL 依赖，可 headless 自检。
#pragma once

#include <array>
#include <filesystem>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "game/combat.h"

namespace game {

enum class WeatherKind : unsigned char { Clear = 0, Rain = 1, Fog = 2 };

struct SurfaceZone {
    std::string id;
    glm::vec3 center{0.0f};       // 中心（地面点）
    float radius = 2.0f;          // 水平半径 m
    float remaining = 10.0f;      // 剩余存在秒数
    float duration = 10.0f;       // 初始持续秒数
    float speedMultiplier = 1.0f; // 重叠时取最小乘数（0.6 = 减速 40%）
    float damagePerSecond = 0.0f; // 火焰地面等持续伤害（HP/s），非火焰区为 0
    bool burningVisual = false;   // 供会话生成火焰/火星粒子
    // §8.1 预警阶段：armDelay > 0 时只画预警圈，不减速、不伤人、不扣寿命；归零后正式生效。
    float armDelay = 0.0f;
    float armDelayTotal = 0.0f;
};

struct SurfaceSample {
    float speedMultiplier = 1.0f; // 所有覆盖区域的乘数最小值
    float damagePerSecond = 0.0f; // 覆盖区域最高伤害率
    bool inFire = false;
};

struct WindSample {
    glm::vec2 direction{0.94f, 0.34f}; // 单位水平风向（风吹向的方向）
    float strength = 0.35f;            // 局部风魔法阵风 1.0，环境风 0.35
    bool localGust = false;
};

class WindField {
public:
    void configure(const glm::vec2& baseDir, float ambientRotateDegPerSec, float gustDuration, float gustRadius);
    void tick(float dt);
    // 风魔法命中：把命中区域附近的风向设为风的射出方向并持续一段时间。
    void addWindGust(const glm::vec3& worldPos, const glm::vec2& windDir, float radius = -1.0f, float duration = -1.0f);
    void clearGusts();

    WindSample sampleAt(const glm::vec3& worldPos) const;
    const glm::vec2& baseDirection() const { return baseDir_; }
    float gustAngleOffsetRad(const glm::vec3& worldPos) const; // 相对环境风的方向差（弧度）

private:
    struct Gust {
        glm::vec2 pos{0.0f};
        glm::vec2 dir{0.94f, 0.34f};
        float radius = 11.0f;
        float remaining = 6.0f;
        float duration = 6.0f;
        float weight = 1.0f;
    };
    glm::vec2 baseDir_{0.94f, 0.34f};
    float rotateDegPerSec_ = 0.0f;
    float defaultGustDuration_ = 6.0f;
    float defaultGustRadius_ = 11.0f;
    float angleRad_ = 0.0f;
    std::vector<Gust> gusts_;
};

class PollutionState {
public:
    // 三座建筑索引 0 风 / 1 水 / 2 火；堡垒污染 3..5（S4/S5/S6，供紫雾与氛围使用）。
    static constexpr int kCount = 6;
    static constexpr int kBuildingCount = 3;

    void configure(float cleanTweenSeconds);
    void setLiberatedInstant(int index); // 读档时已是净化状态：直接 0 并锁定解放标记
    void resetPolluted(int index);
    void startLiberationTween(int index); // 开始 cleanTweenSeconds 补间 1→0，并立即锁定 liberated
    void tick(float dt);

    float level(int index) const;        // 1.0 污染 → 0.0 洁净
    bool liberated(int index) const;     // 解放标记（开始解放即置 true，兼容 clean[i] 布尔语义）
    float cleanTweenSeconds() const { return tweenSeconds_; }

private:
    struct Channel {
        float level = 1.0f;
        float from = 1.0f;
        float t = 0.0f;
        bool tweening = false;
        bool liberated = false;
    };
    float tweenSeconds_ = 3.0f;
    std::array<Channel, kCount> channels_{};
};

class EnvironmentData {
public:
    bool load(const std::filesystem::path& jsonPath, std::string& error);

    float cleanTweenSeconds = 3.0f;
    glm::vec2 baseWindDir{0.94f, 0.34f};
    float ambientWindRotateDegPerSec = 1.5f;
    float localGustDuration = 6.0f;
    float localGustRadius = 11.0f;

    float fireSpreadInterval = 0.5f;
    float fireBurnDuration = 6.0f;
    float fireWetDuration = 8.0f;
    float fireDownwindChance = 0.62f;
    float fireCrosswindChance = 0.26f;
    float fireUpwindChance = 0.04f;
    float fireLocalGustBoost = 0.22f;
    float fireRainDrySeconds = 12.0f;

    float corruptFogDispelSeconds = 1.5f;
    float corruptFogFadeSeconds = 0.8f;
    float corruptFogToastCooldown = 2.0f;

    float clearWeatherSeconds = 110.0f;
    float rainWeatherSeconds = 42.0f;
    float fogWeatherSeconds = 50.0f;
    float rainFogDensity = 0.0035f;
    float fogFogDensity = 0.016f;
    float rainGroundDouseSeconds = 1.0f;

    float dayNightCycleSeconds = 600.0f;
    float startHours = 8.0f;
    float beaconLiberationHours = 22.0f;
    float beaconNightHoldSeconds = 120.0f;

    float mudPoolDuration = 14.0f;
    float mudSpeedMultiplier = 0.6f;
    float puddleDuration = 12.0f;
    float puddleSpeedMultiplier = 0.6f;
    float fireGroundDuration = 10.0f;
    float fireGroundDamagePerSecond = 1.0f;

    float wetPropSeconds = 8.0f;
    float thickBurnSeconds = 1.2f;
    float crateRespawnSeconds = 3.0f;

    struct FogZoneDef {
        std::string id;
        std::string sceneId;
        std::string anchor;
        glm::vec3 offset{0.0f};
        float radius = 2.2f;
        float dispelSeconds = 1.5f;
    };
    std::vector<FogZoneDef> fogZones;

    // G3：S3 分层藤蔓目标（运行时装入战斗反应，不进静态 targets.json 冻结锚点白名单）与四层网格火蔓延配置。
    struct VineTargetDef {
        std::string id;
        std::string part;
        std::string overlay;
        glm::vec3 center{0.0f};
        glm::vec3 halfExtents{1.7f, 1.35f, 1.3f};
        std::string brazierPuzzle;
        std::string burnedFlag;
    };
    std::vector<VineTargetDef> beaconVines = {
        {"S3_vine_01", "PART_BeaconInt_Vine_01", "OVERLAY_BeaconInt_Vines_Wall_01",
         {5.545f, 3.2f, 4.27f}, {1.7f, 1.35f, 1.3f}, "S3_brazier_01", "S3:vineBurned1"},
        {"S3_vine_02", "PART_BeaconInt_Vine_02", "OVERLAY_BeaconInt_Vines_Wall_02",
         {5.545f, 3.2f, 13.27f}, {1.7f, 1.35f, 1.3f}, "S3_brazier_02", "S3:vineBurned2"},
        {"S3_vine_03", "PART_BeaconInt_Vine_03", "OVERLAY_BeaconInt_Vines_Wall_03",
         {5.545f, 3.2f, 22.27f}, {1.7f, 1.35f, 1.3f}, "S3_brazier_03", "S3:vineBurned3"},
    };
    glm::vec3 beaconHayOrigin{-7.5f, -1.5f, 32.9f};
    int beaconHayGridW = 16;
    int beaconHayGridH = 16;
    glm::vec3 beaconHayCenter{3.34f, 5.13f, 32.9f};
    float beaconHayRadius = 2.0f;
    glm::vec3 beaconRopeFrom{2.2f, 6.0f, 32.9f};
    glm::vec3 beaconRopeTo{-5.4f, 1.5f, 32.9f};
    float beaconRopeHalfWidth = 0.95f;
    glm::vec3 beaconFarBrazier{-5.59f, -0.29f, 32.9f};
    float beaconFarIgniteRadius = 1.8f;
    float beaconWindGustRadius = 13.0f;
    float beaconWindGustDuration = 5.0f;
    float beaconRetrySeconds = 2.0f;

    // G3：室外一块可真实蔓延/焦化的草地样区（避开房屋、练习场与主路）。
    glm::vec2 outdoorGrassCenter{-2.0f, -25.0f};
    float outdoorGrassRadius = 6.0f;
    float outdoorGrassRegrowSeconds = 14.0f;

    // G5：S4 导风口弯管（与 Gameplay manifest.json s4 坐标一致，引擎 Z-up）。
    DuctRedirectDef s4WindDuct{{-2.8f, 49.0f, 3.4f}, {-2.6f, 55.0f, 4.8f},
                               {0.92798f, 0.356915f, 0.107074f}, 1.15f, 0.9f, true};
    // G5：S5 副水道 / 排水阀迁到出发南岸 / 奖励区（与 manifest.json s5 一致，引擎 Z-up）。
    bool s5SideWaterEnabled = true;
    glm::vec3 s5SideBridgeHinge{6.6f, 43.8f, 0.88f};
    float s5SideBridgeRaisedDeg = 65.0f;
    glm::vec3 s5LevelBPivot{9.4f, 41.6f, 0.9f};
    glm::vec3 s5DrainNativePos{9.58f, 52.9f, 2.05f};
    glm::vec3 s5DrainSouthPos{-5.5f, 42.8f, 2.05f};
    glm::vec3 s5BonusRewardPos{6.6f, 56.0f, 1.8f};
    float s5BonusRewardRadius = 2.0f;
};

struct SkyPalette {
    glm::vec3 sunDir{0.0f, 0.0f, 1.0f};      // 指向太阳/月亮的单位向量
    glm::vec3 sunColor{1.0f};                // 平行光颜色（夜晚为冷蓝月光、强度低）
    glm::vec3 skyColor{0.75f, 0.85f, 1.0f};  // 环境天光
    glm::vec3 groundColor{0.30f, 0.28f, 0.25f};
    glm::vec3 fogColor{0.72f, 0.80f, 0.92f};
    glm::vec3 skyTop{0.32f, 0.58f, 0.92f};
    glm::vec3 skyHorizon{0.78f, 0.86f, 0.98f};
    float fogDensity = 0.0045f;
};

class DayNightClock {
public:
    void configure(float cycleSeconds, float startHours, float beaconHours, float nightHoldSeconds);
    void tick(float dt);
    void setHours(float hours);              // 立即设定时刻（0..24 循环）
    void setRunning(bool running) { running_ = running; } // 暂停菜单时间流速
    bool running() const { return running_; }
    // 触发某时刻并保持一段时间（例如烽火解放后进入夜晚展示山顶火光）
    void holdAtHours(float hours, float holdSeconds);
    void clearHold() { holdRemaining_ = 0.0f; }

    float phase() const;                     // 0..1，其中 0 = 06:00
    float hours() const;                     // 当前时刻 0..24（6 点日出、18 点日落）
    float nightFactor() const;               // 0 白昼 → 1 深夜（供星点/火光亮度和烟柱判断）
    SkyPalette palette() const;
    static SkyPalette paletteAtHours(float hours);
    static SkyPalette paletteAtPhase(float phase01);

private:
    float cycleSeconds_ = 600.0f;
    float phase_ = (8.0f - 6.0f) / 24.0f;
    bool running_ = true;
    float holdHours_ = 22.0f;
    float holdRemaining_ = 0.0f;
    float beaconHours_ = 22.0f;
    float defaultNightHoldSeconds_ = 120.0f;
};

class WeatherState {
public:
    void configure(float clearSec, float rainSec, float fogSec, float rainFog, float fogFog, float douseSec);
    void tick(float dt);
    // 手动切换；lockManual=true 时停止自动轮换直到解锁
    void setKind(WeatherKind kind, float durationSeconds = -1.0f, bool lockManual = false);
    void setAutoMode();                      // 恢复自动轮换
    WeatherKind kind() const { return kind_; }
    bool isManualLocked() const { return manualLocked_; }
    bool rainWet() const { return kind_ == WeatherKind::Rain; } // 露天雨湿：草地阻燃/灭火
    float fogDensityBoost(float rainBase, float fogBase) const;
    const char* kindName() const;
    static WeatherKind kindFromName(const std::string& name, bool* ok = nullptr);

private:
    float durationFor(WeatherKind kind) const;
    WeatherKind nextAutoKind() const;
    float clearSec_ = 110.0f;
    float rainSec_ = 42.0f;
    float fogSec_ = 50.0f;
    float rainFog_ = 0.0035f;
    float fogFog_ = 0.016f;
    float douseSec_ = 1.0f;
    WeatherKind kind_ = WeatherKind::Clear;
    WeatherKind lastNonClear_ = WeatherKind::Fog; // 初始下次进雨天：晴→雨→晴→雾→晴（通过 lastNonClear 交错）
    float remaining_ = 110.0f;
    bool manualLocked_ = false;
};

class SurfaceZoneSystem {
public:
    void clear() { zones_.clear(); halfHeartDamageAccum_ = 0.0f; }
    void addZone(const SurfaceZone& zone);
    bool removeZone(const std::string& id);
    void tick(float dt, bool rainWet, float rainDouseSeconds);
    // 在 tick 后调用：把玩家脚下燃烧地面的伤害按 dt 累加为半心伤害队列。
    void accumulatePlayerFireDamage(float dt, const glm::vec3& feetPos, float bodyRadius = 0.35f);
    SurfaceSample sampleAt(const glm::vec3& feetPos, float bodyRadius = 0.35f) const;

    const std::vector<SurfaceZone>& zones() const { return zones_; }
    std::vector<SurfaceZone>& mutableZones() { return zones_; }
    // §8.1 场地互动：水弹/水场削减燃烧地面剩余时间（-4s/发 或 -4s/s），火弹/火场蒸发非燃烧水/泥减速池（-3s/发 或 -3s/s）。
    // 返回本次被彻底熄灭/蒸发消除的区域数量，便于会话播蒸汽 VFX。
    int applyElementToZones(int element /*0 wind 1 water 2 fire*/, bool isField, const glm::vec3& center, float radius, float dt);
    // 玩家站在燃烧地面受到的持续扣血：以半心为单位累积，可取出整数半心伤害（其余保留小数进度）。
    int consumePendingHalfHeartDamage();

private:
    std::vector<SurfaceZone> zones_;
    float halfHeartDamageAccum_ = 0.0f; // 1 HP = 2 半心，每 1.0 半心扣一次半心
};

} // namespace game
