#include "game/environment.h"

#include <algorithm>
#include <cmath>

#include "json.h"

namespace game {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

glm::vec2 safeDir2(const glm::vec2& v, const glm::vec2& fallback)
{
    const float len = glm::length(v);
    if (len < 1.0e-5f || !std::isfinite(len)) return fallback;
    return v / len;
}

float readNum(const json::Value& obj, const char* key, float fallback)
{
    const json::Value* v = obj.find(key);
    if (!v || !v->isNumber() || !std::isfinite(v->number)) return fallback;
    return static_cast<float>(v->number);
}

bool readRequiredPos(const json::Value& obj, const char* key, float& out, std::string& error,
                     const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v || !v->isNumber() || !std::isfinite(v->number) || v->number <= 0.0) {
        error = ctx + ": '" + key + "' must be a positive finite number";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}

glm::vec3 lerp3(const glm::vec3& a, const glm::vec3& b, float t)
{
    return a + (b - a) * t;
}

} // namespace

// ---------------------------------------------------------------------------
// WindField
// ---------------------------------------------------------------------------

void WindField::configure(const glm::vec2& baseDir, float ambientRotateDegPerSec,
                          float gustDuration, float gustRadius)
{
    baseDir_ = safeDir2(baseDir, glm::vec2(0.94f, 0.34f));
    rotateDegPerSec_ = ambientRotateDegPerSec;
    defaultGustDuration_ = std::max(0.5f, gustDuration);
    defaultGustRadius_ = std::max(1.0f, gustRadius);
    gusts_.clear();
    angleRad_ = 0.0f;
}

void WindField::tick(float dt)
{
    if (!(dt > 0.0f)) return;
    angleRad_ += glm::radians(rotateDegPerSec_ * dt);
    if (std::fabs(angleRad_) > kTwoPi * 64.0f) angleRad_ = std::fmod(angleRad_, kTwoPi);
    for (Gust& g : gusts_) g.remaining -= dt;
    gusts_.erase(std::remove_if(gusts_.begin(), gusts_.end(),
                                [](const Gust& g) { return g.remaining <= 0.0f; }),
                 gusts_.end());
}

void WindField::addWindGust(const glm::vec3& worldPos, const glm::vec2& windDir,
                           float radius, float duration)
{
    const glm::vec2 d = safeDir2(windDir, baseDir_);
    const float r = radius > 0.0f ? radius : defaultGustRadius_;
    const float life = duration > 0.0f ? duration : defaultGustDuration_;
    Gust g;
    g.pos = glm::vec2(worldPos.x, worldPos.y);
    g.dir = d;
    g.radius = r;
    g.remaining = life;
    g.duration = life;
    g.weight = 1.0f + 0.2f * life;   // 新吹出的风覆盖旧阵风方向
    gusts_.push_back(g);
}

void WindField::clearGusts()
{
    gusts_.clear();
}

WindSample WindField::sampleAt(const glm::vec3& worldPos) const
{
    WindSample s;
    const float ca = std::cos(angleRad_), sa = std::sin(angleRad_);
    const glm::vec2 ambient(baseDir_.x * ca - baseDir_.y * sa, baseDir_.x * sa + baseDir_.y * ca);
    s.direction = safeDir2(ambient, baseDir_);
    s.strength = 0.35f;
    s.localGust = false;

    float bestWeight = -1.0f;
    glm::vec2 bestDir = s.direction;
    for (const Gust& g : gusts_) {
        const glm::vec2 delta(worldPos.x - g.pos.x, worldPos.y - g.pos.y);
        const float d = glm::length(delta);
        if (d > g.radius) continue;
        const float lifeFrac = std::clamp(g.remaining / std::max(0.1f, g.duration), 0.0f, 1.0f);
        const float fade = std::min(1.0f, lifeFrac * 3.0f); // 末 1/3 渐弱但方向保持
        const float w = g.weight * fade;
        if (w >= bestWeight) {   // 权重相同时新吹出的阵风优先（后添加的 g 覆盖同强度旧阵风方向）
            bestWeight = w;
            bestDir = g.dir;
        }
    }
    if (bestWeight >= 0.0f) {
        s.direction = safeDir2(bestDir, s.direction);
        s.strength = 1.0f;
        s.localGust = true;
    }
    return s;
}

float WindField::gustAngleOffsetRad(const glm::vec3& worldPos) const
{
    const WindSample s = sampleAt(worldPos);
    const glm::vec2 ambient = safeDir2(baseDir_, glm::vec2(1.0f, 0.0f));
    const float ca = std::cos(angleRad_), sa = std::sin(angleRad_);
    const glm::vec2 rot(ambient.x * ca - ambient.y * sa, ambient.x * sa + ambient.y * ca);
    const float a0 = std::atan2(rot.y, rot.x);
    const float a1 = std::atan2(s.direction.y, s.direction.x);
    float d = std::fmod(a1 - a0 + kPi, kTwoPi);
    if (d < 0.0f) d += kTwoPi;
    return d - kPi;
}

// ---------------------------------------------------------------------------
// PollutionState
// ---------------------------------------------------------------------------

void PollutionState::configure(float cleanTweenSeconds)
{
    tweenSeconds_ = std::max(0.05f, cleanTweenSeconds);
    for (Channel& c : channels_) c = Channel{};
}

void PollutionState::setLiberatedInstant(int index)
{
    if (index < 0 || index >= kCount) return;
    Channel& c = channels_[static_cast<size_t>(index)];
    c.level = 0.0f;
    c.from = 0.0f;
    c.t = 1.0f;
    c.tweening = false;
    c.liberated = true;
}

void PollutionState::resetPolluted(int index)
{
    if (index < 0 || index >= kCount) return;
    Channel& c = channels_[static_cast<size_t>(index)];
    c.level = 1.0f;
    c.from = 1.0f;
    c.t = 0.0f;
    c.tweening = false;
    c.liberated = false;
}

void PollutionState::startLiberationTween(int index)
{
    if (index < 0 || index >= kCount) return;
    Channel& c = channels_[static_cast<size_t>(index)];
    if (c.liberated && !c.tweening && c.level <= 0.0f) return;
    c.from = c.level;
    c.t = 0.0f;
    c.tweening = true;
    c.liberated = true;
}

void PollutionState::tick(float dt)
{
    if (!(dt > 0.0f)) return;
    for (Channel& c : channels_) {
        if (!c.tweening) continue;
        c.t = std::min(1.0f, c.t + dt / tweenSeconds_);
        const float u = c.t * c.t * (3.0f - 2.0f * c.t); // smoothstep
        c.level = c.from * (1.0f - u);
        if (c.t >= 1.0f) {
            c.level = 0.0f;
            c.tweening = false;
        }
    }
}

float PollutionState::level(int index) const
{
    if (index < 0 || index >= kCount) return 0.0f;
    return channels_[static_cast<size_t>(index)].level;
}

bool PollutionState::liberated(int index) const
{
    if (index < 0 || index >= kCount) return false;
    return channels_[static_cast<size_t>(index)].liberated;
}

// ---------------------------------------------------------------------------
// DayNightClock
// ---------------------------------------------------------------------------

void DayNightClock::configure(float cycleSeconds, float startHours, float beaconHours,
                              float nightHoldSeconds)
{
    cycleSeconds_ = std::max(10.0f, cycleSeconds);
    beaconHours_ = beaconHours;
    defaultNightHoldSeconds_ = std::max(1.0f, nightHoldSeconds);
    setHours(startHours);
    running_ = true;
    holdRemaining_ = 0.0f;
}

void DayNightClock::setHours(float hours)
{
    float h = std::fmod(hours, 24.0f);
    if (h < 0.0f) h += 24.0f;
    // phase 定义：0 = 06:00
    phase_ = std::fmod((h - 6.0f) / 24.0f + 1.0f, 1.0f);
}

void DayNightClock::holdAtHours(float hours, float holdSeconds)
{
    setHours(hours);
    holdHours_ = hours;
    holdRemaining_ = holdSeconds > 0.0f ? holdSeconds : defaultNightHoldSeconds_;
}

void DayNightClock::tick(float dt)
{
    if (!(dt > 0.0f) || !running_) return;
    if (holdRemaining_ > 0.0f) {
        holdRemaining_ = std::max(0.0f, holdRemaining_ - dt);
        setHours(holdHours_);
        return;
    }
    phase_ = std::fmod(phase_ + dt / cycleSeconds_, 1.0f);
}

float DayNightClock::phase() const
{
    float p = std::fmod(phase_, 1.0f);
    if (p < 0.0f) p += 1.0f;
    return p;
}

float DayNightClock::hours() const
{
    float h = std::fmod(phase_ * 24.0f + 6.0f, 24.0f);
    if (h < 0.0f) h += 24.0f;
    return h;
}

float DayNightClock::nightFactor() const
{
    const float h = hours();
    if (h >= 7.0f && h <= 17.0f) return 0.0f;
    if (h > 17.0f && h < 20.0f) return (h - 17.0f) / 3.0f;
    if (h > 5.0f && h < 7.0f) return (7.0f - h) / 2.0f;
    return 1.0f;
}

SkyPalette DayNightClock::palette() const
{
    return paletteAtPhase(phase());
}

SkyPalette DayNightClock::paletteAtPhase(float phase01)
{
    float h = std::fmod(phase01, 1.0f) * 24.0f + 6.0f;
    if (h >= 24.0f) h -= 24.0f;
    return paletteAtHours(h);
}

SkyPalette DayNightClock::paletteAtHours(float hours)
{
    // 关键帧：5:00 黎明前、7:00 清晨、12:00 正午、17:30 黄昏、19:30 入夜、23:00 深夜、5:00(+24) 回环
    struct Key {
        float hour;
        glm::vec3 sunCol;
        glm::vec3 skyCol;
        glm::vec3 groundCol;
        glm::vec3 fogCol;
        glm::vec3 top;
        glm::vec3 horizon;
        float fogDensity;
        float elevDeg;
        float azimDeg;
    };
    static const Key keys[] = {
        {0.0f,  glm::vec3(0.20f, 0.28f, 0.48f), glm::vec3(0.12f, 0.16f, 0.28f), glm::vec3(0.05f, 0.06f, 0.09f),
         glm::vec3(0.07f, 0.10f, 0.18f), glm::vec3(0.025f, 0.045f, 0.11f), glm::vec3(0.09f, 0.13f, 0.25f), 0.0052f, 42.0f, 80.0f},
        {5.0f,  glm::vec3(0.22f, 0.28f, 0.48f), glm::vec3(0.14f, 0.17f, 0.30f), glm::vec3(0.05f, 0.06f, 0.09f),
         glm::vec3(0.10f, 0.12f, 0.20f), glm::vec3(0.04f, 0.07f, 0.16f), glm::vec3(0.18f, 0.16f, 0.28f), 0.0050f, 36.0f, 95.0f},
        {6.5f,  glm::vec3(0.95f, 0.66f, 0.44f), glm::vec3(0.45f, 0.48f, 0.62f), glm::vec3(0.18f, 0.17f, 0.18f),
         glm::vec3(0.68f, 0.58f, 0.58f), glm::vec3(0.28f, 0.42f, 0.72f), glm::vec3(0.88f, 0.68f, 0.56f), 0.0056f, 18.0f, 110.0f},
        {12.0f, glm::vec3(1.00f, 0.96f, 0.86f), glm::vec3(0.50f, 0.56f, 0.66f), glm::vec3(0.20f, 0.20f, 0.16f),
         glm::vec3(0.73f, 0.82f, 0.93f), glm::vec3(0.32f, 0.58f, 0.92f), glm::vec3(0.78f, 0.86f, 0.98f), 0.0042f, 64.0f, 190.0f},
        {17.3f, glm::vec3(1.00f, 0.64f, 0.36f), glm::vec3(0.52f, 0.44f, 0.44f), glm::vec3(0.19f, 0.14f, 0.12f),
         glm::vec3(0.82f, 0.56f, 0.42f), glm::vec3(0.36f, 0.40f, 0.68f), glm::vec3(0.98f, 0.62f, 0.38f), 0.0055f, 20.0f, 262.0f},
        {19.5f, glm::vec3(0.22f, 0.30f, 0.52f), glm::vec3(0.15f, 0.18f, 0.32f), glm::vec3(0.05f, 0.06f, 0.09f),
         glm::vec3(0.10f, 0.13f, 0.23f), glm::vec3(0.035f, 0.06f, 0.15f), glm::vec3(0.13f, 0.16f, 0.30f), 0.0052f, 38.0f, 280.0f},
        {24.0f, glm::vec3(0.20f, 0.28f, 0.48f), glm::vec3(0.12f, 0.16f, 0.28f), glm::vec3(0.05f, 0.06f, 0.09f),
         glm::vec3(0.07f, 0.10f, 0.18f), glm::vec3(0.025f, 0.045f, 0.11f), glm::vec3(0.09f, 0.13f, 0.25f), 0.0052f, 42.0f, 440.0f},
    };
    float h = std::fmod(hours, 24.0f);
    if (h < 0.0f) h += 24.0f;
    int i0 = 0;
    while (i0 + 1 < static_cast<int>(sizeof(keys) / sizeof(keys[0])) - 1 && keys[i0 + 1].hour <= h) ++i0;
    const Key& a = keys[i0];
    const Key& b = keys[i0 + 1];
    const float t = std::clamp((h - a.hour) / std::max(1.0e-4f, b.hour - a.hour), 0.0f, 1.0f);
    const float s = t * t * (3.0f - 2.0f * t);
    const float elev = glm::radians(a.elevDeg + (b.elevDeg - a.elevDeg) * s);
    const float az = glm::radians(a.azimDeg + (b.azimDeg - a.azimDeg) * s);
    SkyPalette p;
    // 方向向量：水平方向按方位角，Z 向上；夜晚 z 为正（月光从上方照下）。
    p.sunDir = glm::normalize(glm::vec3(std::cos(elev) * std::cos(az),
                                        std::cos(elev) * std::sin(az), std::sin(elev)));
    p.sunColor = lerp3(a.sunCol, b.sunCol, s);
    p.skyColor = lerp3(a.skyCol, b.skyCol, s);
    p.groundColor = lerp3(a.groundCol, b.groundCol, s);
    p.fogColor = lerp3(a.fogCol, b.fogCol, s);
    p.skyTop = lerp3(a.top, b.top, s);
    p.skyHorizon = lerp3(a.horizon, b.horizon, s);
    p.fogDensity = a.fogDensity + (b.fogDensity - a.fogDensity) * s;
    return p;
}

// ---------------------------------------------------------------------------
// WeatherState
// ---------------------------------------------------------------------------

void WeatherState::configure(float clearSec, float rainSec, float fogSec,
                             float rainFog, float fogFog, float douseSec)
{
    clearSec_ = std::max(1.0f, clearSec);
    rainSec_ = std::max(1.0f, rainSec);
    fogSec_ = std::max(1.0f, fogSec);
    rainFog_ = std::max(0.0f, rainFog);
    fogFog_ = std::max(0.0f, fogFog);
    douseSec_ = std::max(0.1f, douseSec);
    kind_ = WeatherKind::Clear;
    remaining_ = clearSec_;
    manualLocked_ = false;
}

void WeatherState::tick(float dt)
{
    if (!(dt > 0.0f) || manualLocked_) return;
    remaining_ -= dt;
    if (remaining_ <= 0.0f) setKind(nextAutoKind(), -1.0f, false);
}

float WeatherState::durationFor(WeatherKind kind) const
{
    if (kind == WeatherKind::Rain) return rainSec_;
    if (kind == WeatherKind::Fog) return fogSec_;
    return clearSec_;
}

WeatherKind WeatherState::nextAutoKind() const
{
    // lastNonClear_ 记录“上一次发生过的非晴天天气”：初始为 Fog，故第一次由晴切换时进入 Rain；
    // 雨结束回晴后 lastNonClear_ = Rain，下一次由晴切换便进入 Fog，如此交错。
    if (kind_ == WeatherKind::Clear)
        return lastNonClear_ == WeatherKind::Rain ? WeatherKind::Fog : WeatherKind::Rain;
    return WeatherKind::Clear;
}

void WeatherState::setKind(WeatherKind kind, float durationSeconds, bool lockManual)
{
    kind_ = kind;
    if (kind != WeatherKind::Clear) lastNonClear_ = kind;
    remaining_ = durationSeconds > 0.0f ? durationSeconds : durationFor(kind);
    manualLocked_ = lockManual;
}

void WeatherState::setAutoMode()
{
    manualLocked_ = false;
    remaining_ = durationFor(kind_);
}

float WeatherState::fogDensityBoost(float rainBase, float fogBase) const
{
    if (kind_ == WeatherKind::Rain) return rainBase > 0.0f ? rainBase : rainFog_;
    if (kind_ == WeatherKind::Fog) return fogBase > 0.0f ? fogBase : fogFog_;
    return 0.0f;
}

const char* WeatherState::kindName() const
{
    if (kind_ == WeatherKind::Rain) return "雨";
    if (kind_ == WeatherKind::Fog) return "雾";
    return "晴";
}

WeatherKind WeatherState::kindFromName(const std::string& name, bool* ok)
{
    if (ok) *ok = true;
    if (name == "rain" || name == "雨") return WeatherKind::Rain;
    if (name == "fog" || name == "雾") return WeatherKind::Fog;
    if (name == "clear" || name == "晴") return WeatherKind::Clear;
    if (ok) *ok = false;
    return WeatherKind::Clear;
}

// ---------------------------------------------------------------------------
// SurfaceZoneSystem
// ---------------------------------------------------------------------------

void SurfaceZoneSystem::addZone(const SurfaceZone& zone)
{
    if (zone.radius <= 0.0f || zone.duration <= 0.0f) return;
    SurfaceZone copy = zone;
    copy.remaining = copy.duration; // 生命周期以 duration 为准
    if (copy.armDelay > 0.0f && copy.armDelayTotal <= 0.0f) copy.armDelayTotal = copy.armDelay;
    for (SurfaceZone& z : zones_) {
        if (!zone.id.empty() && z.id == zone.id) {
            z = copy;
            return;
        }
    }
    zones_.push_back(copy);
}

bool SurfaceZoneSystem::removeZone(const std::string& id)
{
    const std::size_t before = zones_.size();
    zones_.erase(std::remove_if(zones_.begin(), zones_.end(),
                                [&](const SurfaceZone& z) { return z.id == id; }),
                 zones_.end());
    return zones_.size() != before;
}

void SurfaceZoneSystem::tick(float dt, bool rainWet, float rainDouseSeconds)
{
    if (!(dt > 0.0f)) return;
    for (SurfaceZone& z : zones_) {
        if (z.armDelay > 0.0f) {
            z.armDelay = std::max(0.0f, z.armDelay - dt);
            continue;   // 预警期内不消耗持续时间
        }
        z.remaining -= dt;
    }
    zones_.erase(std::remove_if(zones_.begin(), zones_.end(),
                                [](const SurfaceZone& z) { return z.remaining <= 0.0f; }),
                 zones_.end());
    (void)rainWet;         // 燃烧地面是魔法火焰环余烬，室外雨只润湿草地，保留其短时存在
    (void)rainDouseSeconds;
}

SurfaceSample SurfaceZoneSystem::sampleAt(const glm::vec3& feetPos, float bodyRadius) const
{
    SurfaceSample out;
    for (const SurfaceZone& z : zones_) {
        if (z.armDelay > 0.0f) continue;   // 预警圈尚未生效
        const float dx = feetPos.x - z.center.x;
        const float dy = feetPos.y - z.center.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if (d > z.radius + bodyRadius * 0.5f) continue;
        if (std::fabs(feetPos.z - z.center.z) > 1.6f) continue; // 不在同一楼层不生效
        out.speedMultiplier = std::min(out.speedMultiplier, std::clamp(z.speedMultiplier, 0.05f, 1.0f));
        if (z.damagePerSecond > out.damagePerSecond) out.damagePerSecond = z.damagePerSecond;
        out.inFire = out.inFire || (z.damagePerSecond > 0.0f);
    }
    return out;
}

void SurfaceZoneSystem::accumulatePlayerFireDamage(float dt, const glm::vec3& feetPos, float bodyRadius)
{
    if (!(dt > 0.0f)) return;
    const SurfaceSample s = sampleAt(feetPos, bodyRadius);
    if (s.damagePerSecond <= 0.0f) return;
    // HP/s → 半心：1 HP = 2 半心。player.json 伤害 1 心/s 即 2 半心/s。
    halfHeartDamageAccum_ += s.damagePerSecond * dt * 2.0f;
}

int SurfaceZoneSystem::applyElementToZones(int element, bool isField, const glm::vec3& center,
                                           float radius, float dt)
{
    if (!(radius > 0.0f) || !(dt >= 0.0f)) return 0;
    const int before = static_cast<int>(zones_.size());
    for (SurfaceZone& z : zones_) {
        if (z.armDelay > 0.0f) continue;
        const float dx = center.x - z.center.x, dy = center.y - z.center.y;
        if (dx * dx + dy * dy > (radius + z.radius) * (radius + z.radius)) continue;
        if (std::fabs(center.z - z.center.z) > 2.5f) continue;
        if (element == 1 && z.damagePerSecond > 0.0f) {
            // 水浇灭燃烧地面：水弹 -4s，水场 -4s/s
            z.remaining -= isField ? (4.0f * dt) : 4.0f;
        } else if (element == 2 && z.damagePerSecond <= 0.0f) {
            // 火蒸发非燃烧水洼/泥池：火弹 -3s，火场 -3s/s
            z.remaining -= isField ? (3.0f * dt) : 3.0f;
        }
    }
    zones_.erase(std::remove_if(zones_.begin(), zones_.end(),
                                [](const SurfaceZone& z) { return z.remaining <= 0.0f; }),
                 zones_.end());
    return std::max(0, before - static_cast<int>(zones_.size()));
}

int SurfaceZoneSystem::consumePendingHalfHeartDamage()
{
    const int whole = static_cast<int>(std::floor(halfHeartDamageAccum_ + 1.0e-5f));
    if (whole <= 0) return 0;
    halfHeartDamageAccum_ -= static_cast<float>(whole);
    if (halfHeartDamageAccum_ < 0.0f) halfHeartDamageAccum_ = 0.0f;
    return whole;
}

// ---------------------------------------------------------------------------
// EnvironmentData::load
// ---------------------------------------------------------------------------

bool EnvironmentData::load(const std::filesystem::path& jsonPath, std::string& error)
{
    json::Value root;
    if (!json::parseFile(jsonPath, root, error)) {
        error = "environment.json: " + error;
        return false;
    }
    if (!root.isObject()) {
        error = "environment.json: root must be an object";
        return false;
    }
    const json::Value* id = root.find("id");
    if (!id || !id->isString() || id->string != "environment") {
        error = "environment.json: id must be 'environment'";
        return false;
    }
    auto section = [&](const char* name) -> const json::Value* {
        const json::Value* s = root.find(name);
        return (s && s->isObject()) ? s : nullptr;
    };
    const json::Value* pol = section("pollution");
    const json::Value* wind = section("wind");
    const json::Value* fire = section("fire");
    const json::Value* fog = section("corruptFog");
    const json::Value* weather = section("weather");
    const json::Value* day = section("dayNight");
    const json::Value* surf = section("surfaceDefaults");
    if (!pol || !wind || !fire || !fog || !weather || !day || !surf) {
        error = "environment.json: missing one of required object sections (pollution/wind/fire/corruptFog/weather/dayNight/surfaceDefaults)";
        return false;
    }
    cleanTweenSeconds = readNum(*pol, "cleanTweenSeconds", cleanTweenSeconds);
    if (const json::Value* bd = wind->find("baseDirection");
        bd && bd->isArray() && bd->array.size() == 2 && bd->array[0].isNumber() && bd->array[1].isNumber()) {
        baseWindDir = safeDir2(glm::vec2(static_cast<float>(bd->array[0].number),
                                         static_cast<float>(bd->array[1].number)), baseWindDir);
    } else {
        error = "environment.json.wind: baseDirection must be [x, y]";
        return false;
    }
    ambientWindRotateDegPerSec = readNum(*wind, "ambientRotateDegPerSec", ambientWindRotateDegPerSec);
    localGustDuration = readNum(*wind, "localGustDuration", localGustDuration);
    localGustRadius = readNum(*wind, "localGustRadius", localGustRadius);

    fireSpreadInterval = readNum(*fire, "spreadInterval", fireSpreadInterval);
    fireBurnDuration = readNum(*fire, "burnDuration", fireBurnDuration);
    fireWetDuration = readNum(*fire, "wetDuration", fireWetDuration);
    fireDownwindChance = readNum(*fire, "downwindChance", fireDownwindChance);
    fireCrosswindChance = readNum(*fire, "crosswindChance", fireCrosswindChance);
    fireUpwindChance = readNum(*fire, "upwindChance", fireUpwindChance);
    fireLocalGustBoost = readNum(*fire, "localGustBoost", fireLocalGustBoost);
    fireRainDrySeconds = readNum(*fire, "rainDrySeconds", fireRainDrySeconds);

    corruptFogDispelSeconds = readNum(*fog, "dispelSeconds", corruptFogDispelSeconds);
    corruptFogFadeSeconds = readNum(*fog, "fadeSeconds", corruptFogFadeSeconds);
    corruptFogToastCooldown = readNum(*fog, "toastCooldownSeconds", corruptFogToastCooldown);

    clearWeatherSeconds = readNum(*weather, "clearSeconds", clearWeatherSeconds);
    rainWeatherSeconds = readNum(*weather, "rainSeconds", rainWeatherSeconds);
    fogWeatherSeconds = readNum(*weather, "fogSeconds", fogWeatherSeconds);
    rainFogDensity = readNum(*weather, "rainFogDensity", rainFogDensity);
    fogFogDensity = readNum(*weather, "fogFogDensity", fogFogDensity);
    rainGroundDouseSeconds = readNum(*weather, "rainGroundDouseSeconds", rainGroundDouseSeconds);

    dayNightCycleSeconds = readNum(*day, "cycleSeconds", dayNightCycleSeconds);
    startHours = readNum(*day, "startHours", startHours);
    beaconLiberationHours = readNum(*day, "beaconLiberationHours", beaconLiberationHours);
    beaconNightHoldSeconds = readNum(*day, "beaconNightHoldSeconds", beaconNightHoldSeconds);

    mudPoolDuration = readNum(*surf, "mudPoolDuration", mudPoolDuration);
    mudSpeedMultiplier = readNum(*surf, "mudSpeedMultiplier", mudSpeedMultiplier);
    puddleDuration = readNum(*surf, "puddleDuration", puddleDuration);
    puddleSpeedMultiplier = readNum(*surf, "puddleSpeedMultiplier", puddleSpeedMultiplier);
    fireGroundDuration = readNum(*surf, "fireGroundDuration", fireGroundDuration);
    fireGroundDamagePerSecond = readNum(*surf, "fireGroundDamagePerSecond", fireGroundDamagePerSecond);

    const std::string ctx = "environment.json";
    float dummy = 0.0f;
    if (!readRequiredPos(*pol, "cleanTweenSeconds", dummy, error, ctx) || cleanTweenSeconds <= 0.0f ||
        cleanTweenSeconds > 60.0f) {
        error = ctx + ": cleanTweenSeconds out of range";
        return false;
    }
    if (fireSpreadInterval <= 0.0f || fireSpreadInterval > 5.0f || fireBurnDuration <= 0.5f ||
        fireWetDuration <= 0.0f || localGustDuration <= 0.0f || localGustRadius <= 1.0f) {
        error = ctx + ": fire/wind durations and radii out of range";
        return false;
    }
    auto probOk = [](float p) { return p >= 0.0f && p <= 1.0f; };
    if (!probOk(fireDownwindChance) || !probOk(fireCrosswindChance) || !probOk(fireUpwindChance)) {
        error = ctx + ": fire spread probabilities must be in [0, 1]";
        return false;
    }
    if (mudSpeedMultiplier <= 0.0f || mudSpeedMultiplier >= 1.0f ||
        puddleSpeedMultiplier <= 0.0f || puddleSpeedMultiplier >= 1.0f || dayNightCycleSeconds < 30.0f) {
        error = ctx + ": surface speed multiplier must be in (0,1) and dayNightCycleSeconds >= 30";
        return false;
    }

    if (const json::Value* gp = root.find("gameplay")) {
        if (!gp->isObject()) {
            error = ctx + ": gameplay must be an object";
            return false;
        }
        wetPropSeconds = readNum(*gp, "wetPropSeconds", wetPropSeconds);
        thickBurnSeconds = readNum(*gp, "thickBurnSeconds", thickBurnSeconds);
        crateRespawnSeconds = readNum(*gp, "crateRespawnSeconds", crateRespawnSeconds);
        if (wetPropSeconds <= 0.0f || thickBurnSeconds <= 0.1f || crateRespawnSeconds <= 0.2f) {
            error = ctx + ": gameplay wetPropSeconds/thickBurnSeconds/crateRespawnSeconds invalid";
            return false;
        }
    }
    if (const json::Value* fz = root.find("fogZones")) {
        if (!fz->isArray()) {
            error = ctx + ": fogZones must be an array";
            return false;
        }
        fogZones.clear();
        for (const json::Value& v : fz->array) {
            if (!v.isObject()) {
                error = ctx + ": fogZones item must be an object";
                return false;
            }
            FogZoneDef def;
            const json::Value* idv = v.find("id");
            const json::Value* sv = v.find("scene");
            const json::Value* av = v.find("anchor");
            if (!idv || !idv->isString() || idv->string.empty() ||
                !sv || !sv->isString() || sv->string.empty() ||
                !av || !av->isString() || av->string.empty()) {
                error = ctx + ": fogZones item requires non-empty id/scene/anchor strings";
                return false;
            }
            def.id = idv->string;
            def.sceneId = sv->string;
            def.anchor = av->string;
            def.radius = readNum(v, "radius", def.radius);
            def.dispelSeconds = readNum(v, "dispelSeconds", corruptFogDispelSeconds);
            if (def.radius <= 0.2f || def.dispelSeconds <= 0.1f) {
                error = ctx + ": fogZones radius/dispelSeconds out of range";
                return false;
            }
            if (const json::Value* off = v.find("offset")) {
                if (!off->isArray() || off->array.size() != 3) {
                    error = ctx + ": fogZones offset must be [x,y,z]";
                    return false;
                }
                for (int k = 0; k < 3; ++k)
                    def.offset[k] = static_cast<float>(off->array[static_cast<size_t>(k)].number);
            }
            for (const FogZoneDef& prev : fogZones)
                if (prev.id == def.id) {
                    error = ctx + ": duplicate fogZones id " + def.id;
                    return false;
                }
            fogZones.push_back(def);
        }
    }

    auto readVec3Field = [](const json::Value& obj, const char* key, glm::vec3& out) -> bool {
        const json::Value* v = obj.find(key);
        if (!v) return true;
        if (!v->isArray() || v->array.size() != 3) return false;
        for (int k = 0; k < 3; ++k) {
            if (!v->array[static_cast<size_t>(k)].isNumber()) return false;
            out[k] = static_cast<float>(v->array[static_cast<size_t>(k)].number);
        }
        return true;
    };

    if (const json::Value* bf = root.find("beaconFire")) {
        if (!bf->isObject() || !readVec3Field(*bf, "gridOrigin", beaconHayOrigin) ||
            !readVec3Field(*bf, "hayCenter", beaconHayCenter) ||
            !readVec3Field(*bf, "ropeFrom", beaconRopeFrom) ||
            !readVec3Field(*bf, "ropeTo", beaconRopeTo) ||
            !readVec3Field(*bf, "farBrazier", beaconFarBrazier)) {
            error = ctx + ": beaconFire vec3 fields must be [x,y,z]";
            return false;
        }
        beaconHayGridW = static_cast<int>(readNum(*bf, "gridWidth", static_cast<float>(beaconHayGridW)));
        beaconHayGridH = static_cast<int>(readNum(*bf, "gridHeight", static_cast<float>(beaconHayGridH)));
        beaconHayRadius = readNum(*bf, "hayRadius", beaconHayRadius);
        beaconRopeHalfWidth = readNum(*bf, "ropeHalfWidth", beaconRopeHalfWidth);
        beaconFarIgniteRadius = readNum(*bf, "farIgniteRadius", beaconFarIgniteRadius);
        beaconWindGustRadius = readNum(*bf, "windGustRadius", beaconWindGustRadius);
        beaconWindGustDuration = readNum(*bf, "windGustDuration", beaconWindGustDuration);
        beaconRetrySeconds = readNum(*bf, "retrySeconds", beaconRetrySeconds);
        if (beaconHayGridW < 4 || beaconHayGridH < 4 || beaconHayRadius <= 0.3f ||
            beaconRopeHalfWidth <= 0.2f || beaconFarIgniteRadius <= 0.3f || beaconWindGustRadius < 4.0f ||
            beaconWindGustDuration <= 0.2f || beaconRetrySeconds <= 0.2f) {
            error = ctx + ": beaconFire numeric ranges invalid";
            return false;
        }
    }
    if (const json::Value* og = root.find("outdoorGrassFire")) {
        if (!og->isObject()) {
            error = ctx + ": outdoorGrassFire must be an object";
            return false;
        }
        if (const json::Value* c = og->find("center")) {
            if (!c->isArray() || (c->array.size() != 2 && c->array.size() != 3)) {
                error = ctx + ": outdoorGrassFire.center must be [x,y] or [x,y,z]";
                return false;
            }
            outdoorGrassCenter.x = static_cast<float>(c->array[0].number);
            outdoorGrassCenter.y = static_cast<float>(c->array[1].number);
        }
        outdoorGrassRadius = readNum(*og, "radius", outdoorGrassRadius);
        outdoorGrassRegrowSeconds = readNum(*og, "regrowSeconds", outdoorGrassRegrowSeconds);
        if (outdoorGrassRadius < 1.0f || outdoorGrassRegrowSeconds <= 1.0f) {
            error = ctx + ": outdoorGrassFire radius/regrowSeconds invalid";
            return false;
        }
    }
    if (const json::Value* wd = root.find("s4WindDuct")) {
        if (!wd->isObject() || !readVec3Field(*wd, "inlet", s4WindDuct.inlet) ||
            !readVec3Field(*wd, "outlet", s4WindDuct.outlet) ||
            !readVec3Field(*wd, "outletDir", s4WindDuct.outletDir)) {
            error = ctx + ": s4WindDuct vec3 fields must be [x,y,z]";
            return false;
        }
        s4WindDuct.enabled = readNum(*wd, "enabled", 1.0f) > 0.5f;
        s4WindDuct.inletRadius = readNum(*wd, "inletRadius", s4WindDuct.inletRadius);
        s4WindDuct.rangeEfficiency = readNum(*wd, "rangeEfficiency", s4WindDuct.rangeEfficiency);
        if (s4WindDuct.inletRadius <= 0.2f || s4WindDuct.rangeEfficiency <= 0.1f ||
            s4WindDuct.rangeEfficiency > 1.0f || glm::length(s4WindDuct.outletDir) < 1.0e-4f) {
            error = ctx + ": s4WindDuct numeric ranges invalid";
            return false;
        }
    }
    if (const json::Value* sw = root.find("s5SideWater")) {
        if (!sw->isObject() || !readVec3Field(*sw, "bridgeHinge", s5SideBridgeHinge) ||
            !readVec3Field(*sw, "columnPivot", s5LevelBPivot) ||
            !readVec3Field(*sw, "drainNativePos", s5DrainNativePos) ||
            !readVec3Field(*sw, "drainSouthPos", s5DrainSouthPos) ||
            !readVec3Field(*sw, "bonusRewardPos", s5BonusRewardPos)) {
            error = ctx + ": s5SideWater vec3 fields must be [x,y,z]";
            return false;
        }
        s5SideWaterEnabled = readNum(*sw, "enabled", 1.0f) > 0.5f;
        s5SideBridgeRaisedDeg = readNum(*sw, "bridgeRaisedDeg", s5SideBridgeRaisedDeg);
        s5BonusRewardRadius = readNum(*sw, "bonusRewardRadius", s5BonusRewardRadius);
        if (s5SideBridgeRaisedDeg < 15.0f || s5SideBridgeRaisedDeg > 85.0f || s5BonusRewardRadius < 0.5f) {
            error = ctx + ": s5SideWater numeric ranges invalid";
            return false;
        }
    }
    if (const json::Value* bv = root.find("beaconVines")) {
        if (!bv->isArray()) {
            error = ctx + ": beaconVines must be an array";
            return false;
        }
        std::vector<VineTargetDef> parsed;
        for (const json::Value& v : bv->array) {
            VineTargetDef d;
            const json::Value* idv = v.find("id");
            const json::Value* pv = v.find("part");
            const json::Value* ov = v.find("overlay");
            const json::Value* bpv = v.find("brazierPuzzle");
            const json::Value* fv = v.find("burnedFlag");
            if (!v.isObject() || !idv || !idv->isString() || !pv || !pv->isString() ||
                !ov || !ov->isString() || !bpv || !bpv->isString() || !fv || !fv->isString() ||
                !readVec3Field(v, "center", d.center) || !readVec3Field(v, "halfExtents", d.halfExtents)) {
                error = ctx + ": beaconVines item fields invalid";
                return false;
            }
            d.id = idv->string;
            d.part = pv->string;
            d.overlay = ov->string;
            d.brazierPuzzle = bpv->string;
            d.burnedFlag = fv->string;
            if (d.id.empty() || d.part.empty() || d.burnedFlag.empty()) {
                error = ctx + ": beaconVines id/part/burnedFlag must be non-empty";
                return false;
            }
            parsed.push_back(d);
        }
        beaconVines = parsed;
    }
    return true;
}

} // namespace game
