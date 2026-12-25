#include "game/player_anim.h"

#include "game/json.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace game {

namespace {

bool readString(const json::Value& obj, const char* key, std::string& out, const std::string& ctx,
                std::string& error)
{
    const json::Value* v = obj.find(key);
    if (!v || !v->isString() || v->string.empty()) {
        error = ctx + ": '" + key + "' must be a non-empty string";
        return false;
    }
    out = v->string;
    return true;
}

bool readNumber(const json::Value& obj, const char* key, float& out, bool required,
                const std::string& ctx, std::string& error)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) {
            error = ctx + ": missing '" + key + "'";
            return false;
        }
        return true;
    }
    if (!v->isNumber() || !std::isfinite(static_cast<float>(v->number))) {
        error = ctx + ": '" + key + "' must be a finite number";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}

bool readBool(const json::Value& obj, const char* key, bool& out, const std::string& ctx,
              std::string& error)
{
    const json::Value* v = obj.find(key);
    if (!v || !v->isBool()) {
        error = ctx + ": '" + key + "' must be a bool";
        return false;
    }
    out = v->boolean;
    return true;
}

bool checkKeys(const json::Value& obj, const std::unordered_set<std::string>& allowed,
               const std::string& ctx, std::string& error)
{
    for (const auto& kv : obj.object) {
        if (allowed.find(kv.first) == allowed.end()) {
            error = ctx + ": unknown key '" + kv.first + "'";
            return false;
        }
    }
    return true;
}

bool readClipSlot(const json::Value& clips, const char* key, PlayerAnimClipCfg& out,
                  bool requireRefSpeed, std::string& error)
{
    const std::string ctx = std::string("player_anim.json: clips.") + key;
    const json::Value* obj = clips.find(key);
    if (!obj || !obj->isObject()) {
        error = ctx + ": missing or not an object";
        return false;
    }
    if (!checkKeys(*obj, {"clip", "loop", "speed", "start", "end", "refSpeed"}, ctx, error)) return false;
    if (!readString(*obj, "clip", out.clip, ctx, error)) return false;
    if (!readBool(*obj, "loop", out.loop, ctx, error)) return false;
    out.speed = 1.0f;
    out.start = 0.0f;
    out.end = -1.0f;
    out.refSpeed = 0.0f;
    if (!readNumber(*obj, "speed", out.speed, false, ctx, error) || out.speed <= 0.0f) {
        if (out.speed <= 0.0f) error = ctx + ": 'speed' must be > 0";
        return false;
    }
    if (!readNumber(*obj, "start", out.start, false, ctx, error) || out.start < 0.0f) {
        if (out.start < 0.0f) error = ctx + ": 'start' must be >= 0";
        return false;
    }
    if (!readNumber(*obj, "end", out.end, false, ctx, error)) return false;
    if (out.end >= 0.0f && out.end <= out.start) {
        error = ctx + ": 'end' must be > 'start'";
        return false;
    }
    if (!readNumber(*obj, "refSpeed", out.refSpeed, false, ctx, error) || out.refSpeed < 0.0f) {
        if (out.refSpeed < 0.0f) error = ctx + ": 'refSpeed' must be >= 0";
        return false;
    }
    if (requireRefSpeed && out.refSpeed <= 0.0f) {
        error = ctx + ": 'refSpeed' must be > 0";
        return false;
    }
    return true;
}

} // namespace

const char* secondaryGroupName(SecondaryGroup group)
{
    switch (group) {
        case SecondaryGroup::Hair: return "Hair";
        case SecondaryGroup::Sleeve: return "Sleeve";
        case SecondaryGroup::Hakama: return "Hakama";
        case SecondaryGroup::Skirt: return "Skirt";
        case SecondaryGroup::SashTail: return "SashTail";
        case SecondaryGroup::Ribbon: return "Ribbon";
        case SecondaryGroup::Charm: return "Charm";
        default: return "Default";
    }
}

SecondaryGroup classifySecondaryBone(const std::string& nodeName)
{
    static const char* kPrefix = "J_Sec_";
    if (nodeName.rfind(kPrefix, 0) != 0) return SecondaryGroup::Default;
    const std::string rest = nodeName.substr(6);   // strip "J_Sec_"
    const size_t us = rest.find('_');
    const std::string first = rest.substr(0, us);
    const std::string second = us == std::string::npos ? std::string() : rest.substr(us + 1);
    if (first.rfind("HairBack", 0) == 0 || first.rfind("HairSide", 0) == 0) return SecondaryGroup::Hair;
    if (first.rfind("Sleeve", 0) == 0) return SecondaryGroup::Sleeve;
    if (first.rfind("Hakama", 0) == 0) return SecondaryGroup::Hakama;
    if (first.rfind("SashTail", 0) == 0) return SecondaryGroup::SashTail;
    if (first.rfind("Ribbon", 0) == 0) return SecondaryGroup::Ribbon;
    if (first.rfind("Charm", 0) == 0) return SecondaryGroup::Charm;
    if (first == "L" || first == "R") {
        if (second.rfind("Skirt", 0) == 0) return SecondaryGroup::Skirt;
        if (second.find("Sleeve") != std::string::npos) return SecondaryGroup::Sleeve;
        return SecondaryGroup::Default;   // Bust 等
    }
    return SecondaryGroup::Default;
}

float PlayerAnimConfig::basicWindup(Element element) const
{
    const PlayerAnimElementCfg& e = elements[static_cast<int>(element)];
    return e.quickSpeed > 1e-5f ? (e.releaseMark - e.basicStart) / e.quickSpeed : 0.0f;
}

float PlayerAnimConfig::chargedWindup(Element element) const
{
    const PlayerAnimElementCfg& e = elements[static_cast<int>(element)];
    return e.castSpeed > 1e-5f ? e.releaseMark / e.castSpeed : 0.0f;
}

bool loadPlayerAnimConfig(const std::filesystem::path& path, PlayerAnimConfig& out, std::string& error)
{
    error.clear();
    json::Value root;
    if (!json::parseFile(path, root, error)) {
        error = "player_anim.json: " + error;
        return false;
    }
    if (!root.isObject()) {
        error = "player_anim.json: root must be an object";
        return false;
    }
    if (!checkKeys(root, {"schema_version", "clips", "elements", "fade", "fidget", "secondary"},
                   "player_anim.json", error))
        return false;
    const json::Value* version = root.find("schema_version");
    if (!version || !version->isNumber() || std::fabs(version->number - 1.0) > 1.0e-6) {
        error = "player_anim.json: schema_version must be 1";
        return false;
    }

    PlayerAnimConfig cfg;
    const json::Value* clips = root.find("clips");
    if (!clips || !clips->isObject()) {
        error = "player_anim.json: 'clips' must be an object";
        return false;
    }
    if (!checkKeys(*clips, {"idle", "jog", "sprint", "jump_start", "fall", "land", "hit", "death",
                            "charge", "charge_end", "idle_fidget"},
                   "player_anim.json: clips", error))
        return false;
    if (!readClipSlot(*clips, "idle", cfg.idle, false, error)) return false;
    if (!readClipSlot(*clips, "jog", cfg.jog, true, error)) return false;
    if (!readClipSlot(*clips, "sprint", cfg.sprint, true, error)) return false;
    if (!readClipSlot(*clips, "jump_start", cfg.jumpStart, false, error)) return false;
    if (!readClipSlot(*clips, "fall", cfg.fall, false, error)) return false;
    if (!readClipSlot(*clips, "land", cfg.land, false, error)) return false;
    if (!readClipSlot(*clips, "hit", cfg.hit, false, error)) return false;
    if (!readClipSlot(*clips, "death", cfg.death, false, error)) return false;
    if (!readClipSlot(*clips, "charge", cfg.charge, false, error)) return false;
    if (!readClipSlot(*clips, "charge_end", cfg.chargeEnd, false, error)) return false;
    if (!readClipSlot(*clips, "idle_fidget", cfg.idleFidget, false, error)) return false;

    const json::Value* elements = root.find("elements");
    if (!elements || !elements->isObject()) {
        error = "player_anim.json: 'elements' must be an object";
        return false;
    }
    if (!checkKeys(*elements, {"fire", "water", "wind"}, "player_anim.json: elements", error))
        return false;
    for (const char* key : {"wind", "water", "fire"}) {
        const std::string ctx = std::string("player_anim.json: elements.") + key;
        const json::Value* obj = elements->find(key);
        Element el = Element::Wind;
        if (!obj || !obj->isObject() || !parseElement(key, el)) {
            error = ctx + ": missing or not an object";
            return false;
        }
        if (!checkKeys(*obj, {"castClip", "basicStart", "releaseMark", "quickSpeed", "castSpeed"}, ctx, error))
            return false;
        PlayerAnimElementCfg ec;
        if (!readString(*obj, "castClip", ec.castClip, ctx, error)) return false;
        if (!readNumber(*obj, "basicStart", ec.basicStart, true, ctx, error)) return false;
        if (!readNumber(*obj, "releaseMark", ec.releaseMark, true, ctx, error)) return false;
        if (!readNumber(*obj, "quickSpeed", ec.quickSpeed, true, ctx, error)) return false;
        if (!readNumber(*obj, "castSpeed", ec.castSpeed, true, ctx, error)) return false;
        if (ec.basicStart < 0.0f) {
            error = ctx + ": 'basicStart' must be >= 0";
            return false;
        }
        if (ec.releaseMark <= ec.basicStart) {
            error = ctx + ": 'releaseMark' must be > 'basicStart'";
            return false;
        }
        if (ec.quickSpeed <= 0.0f || ec.castSpeed <= 0.0f) {
            error = ctx + ": speeds must be > 0";
            return false;
        }
        cfg.elements[static_cast<int>(el)] = ec;
    }

    const json::Value* fade = root.find("fade");
    if (!fade || !fade->isObject()) {
        error = "player_anim.json: 'fade' must be an object";
        return false;
    }
    if (!checkKeys(*fade, {"locomotion", "oneshot", "castIn", "castOut"}, "player_anim.json: fade", error))
        return false;
    if (!readNumber(*fade, "locomotion", cfg.fade.locomotion, true, "player_anim.json: fade", error)) return false;
    if (!readNumber(*fade, "oneshot", cfg.fade.oneshot, true, "player_anim.json: fade", error)) return false;
    if (!readNumber(*fade, "castIn", cfg.fade.castIn, true, "player_anim.json: fade", error)) return false;
    if (!readNumber(*fade, "castOut", cfg.fade.castOut, true, "player_anim.json: fade", error)) return false;
    if (cfg.fade.locomotion < 0.0f || cfg.fade.oneshot < 0.0f || cfg.fade.castIn < 0.0f || cfg.fade.castOut <= 0.0f) {
        error = "player_anim.json: fade durations must be >= 0 (castOut > 0)";
        return false;
    }

    const json::Value* fidget = root.find("fidget");
    if (!fidget || !fidget->isObject()) {
        error = "player_anim.json: 'fidget' must be an object";
        return false;
    }
    if (!checkKeys(*fidget, {"idleDelay", "cooldown"}, "player_anim.json: fidget", error)) return false;
    if (!readNumber(*fidget, "idleDelay", cfg.fidget.idleDelay, true, "player_anim.json: fidget", error)) return false;
    if (!readNumber(*fidget, "cooldown", cfg.fidget.cooldown, true, "player_anim.json: fidget", error)) return false;
    if (cfg.fidget.idleDelay < 0.0f || cfg.fidget.cooldown < 0.0f) {
        error = "player_anim.json: fidget durations must be >= 0";
        return false;
    }

    const json::Value* sec = root.find("secondary");
    if (!sec || !sec->isObject()) {
        error = "player_anim.json: 'secondary' must be an object";
        return false;
    }
    if (!checkKeys(*sec, {"enabled", "maxAngleDeg", "stiffness", "damping", "groups"},
                   "player_anim.json: secondary", error))
        return false;
    if (!readBool(*sec, "enabled", cfg.secondary.enabled, "player_anim.json: secondary", error)) return false;
    SecondaryGroupCfg defaults;
    if (!readNumber(*sec, "maxAngleDeg", defaults.maxAngleDeg, true, "player_anim.json: secondary", error)) return false;
    if (!readNumber(*sec, "stiffness", defaults.stiffness, true, "player_anim.json: secondary", error)) return false;
    if (!readNumber(*sec, "damping", defaults.damping, true, "player_anim.json: secondary", error)) return false;
    if (defaults.maxAngleDeg <= 0.0f || defaults.stiffness <= 0.0f || defaults.damping <= 0.0f) {
        error = "player_anim.json: secondary defaults must be > 0";
        return false;
    }
    cfg.secondary.groups[0] = defaults;
    const json::Value* groups = sec->find("groups");
    if (!groups || !groups->isObject()) {
        error = "player_anim.json: secondary.groups must be an object";
        return false;
    }
    if (!checkKeys(*groups, {"Hair", "Sleeve", "Hakama", "Skirt", "SashTail", "Ribbon", "Charm"},
                   "player_anim.json: secondary.groups", error))
        return false;
    for (int gi = 1; gi < static_cast<int>(SecondaryGroup::Count); ++gi) {
        const char* name = secondaryGroupName(static_cast<SecondaryGroup>(gi));
        const std::string ctx = std::string("player_anim.json: secondary.groups.") + name;
        const json::Value* g = groups->find(name);
        if (!g || !g->isObject()) {
            error = ctx + ": missing or not an object";
            return false;
        }
        if (!checkKeys(*g, {"stiffness", "damping", "maxAngleDeg"}, ctx, error)) return false;
        SecondaryGroupCfg gc;
        if (!readNumber(*g, "stiffness", gc.stiffness, true, ctx, error)) return false;
        if (!readNumber(*g, "damping", gc.damping, true, ctx, error)) return false;
        if (!readNumber(*g, "maxAngleDeg", gc.maxAngleDeg, true, ctx, error)) return false;
        if (gc.stiffness <= 0.0f || gc.damping <= 0.0f || gc.maxAngleDeg <= 0.0f) {
            error = ctx + ": values must be > 0";
            return false;
        }
        cfg.secondary.groups[gi] = gc;
    }

    out = cfg;
    return true;
}

// ---------------------------------------------------------------------------
// PlayerAnimator
// ---------------------------------------------------------------------------
int PlayerAnimator::overlayPriority(OverlayKind kind)
{
    switch (kind) {
        case OverlayKind::Hit: return 3;
        case OverlayKind::CastBasic:
        case OverlayKind::CastCharged:
        case OverlayKind::ChargeLoop:
        case OverlayKind::ChargeRelease: return 2;
        case OverlayKind::Fidget: return 1;
        default: return 0;
    }
}

float PlayerAnimator::clipDuration(int clip) const
{
    if (clip < 0 || clip >= static_cast<int>(durations_.size())) return 1.0f;
    const float d = durations_[static_cast<size_t>(clip)];
    return d > 1e-5f ? d : 1.0f;
}

void PlayerAnimator::resetState()
{
    const PlayerAnimConfig& c = *config_;
    baseState_ = BaseState::Locomotion;
    baseClip_ = idleClip_;
    baseTime_ = 0.0f;
    baseSpeed_ = c.idle.speed;
    baseFadeDur_ = std::max(c.fade.locomotion, 1e-4f);
    prevClip_ = -1;
    prevTime_ = 0.0f;
    prevSpeed_ = 1.0f;
    fade01_ = 1.0f;
    wasGrounded_ = true;
    overlay_ = OverlayState{};
    channelActive_ = false;
    idleTime_ = 0.0f;
    fidgetCooldown_ = 0.0f;
}

bool PlayerAnimator::init(const PlayerAnimConfig& config, const std::vector<std::string>& clipNames,
                          const std::vector<float>& clipDurations, std::string& error)
{
    error.clear();
    config_ = &config;
    durations_ = clipDurations;
    if (durations_.size() < clipNames.size()) durations_.resize(clipNames.size(), 1.0f);
    auto resolve = [&](const std::string& name, int& out, const char* label) -> bool {
        for (size_t i = 0; i < clipNames.size(); ++i) {
            if (clipNames[i] == name) {
                out = static_cast<int>(i);
                return true;
            }
        }
        error = std::string("player_anim: clip '") + name + "' for " + label + " not found";
        out = -1;
        return false;
    };
    if (!resolve(config.idle.clip, idleClip_, "idle")) return false;
    if (!resolve(config.jog.clip, jogClip_, "jog")) return false;
    if (!resolve(config.sprint.clip, sprintClip_, "sprint")) return false;
    if (!resolve(config.jumpStart.clip, jumpStartClip_, "jump_start")) return false;
    if (!resolve(config.fall.clip, fallClip_, "fall")) return false;
    if (!resolve(config.land.clip, landClip_, "land")) return false;
    if (!resolve(config.hit.clip, hitClip_, "hit")) return false;
    if (!resolve(config.death.clip, deathClip_, "death")) return false;
    if (!resolve(config.charge.clip, chargeClip_, "charge")) return false;
    if (!resolve(config.chargeEnd.clip, chargeEndClip_, "charge_end")) return false;
    if (!resolve(config.idleFidget.clip, fidgetClip_, "idle_fidget")) return false;
    for (int i = 0; i < 3; ++i) {
        if (!resolve(config.elements[i].castClip, castClip_[i], "cast element")) return false;
    }
    resetState();
    return true;
}

void PlayerAnimator::setBase(int clip, float time, float speed, float fadeDur, BaseState state)
{
    if (clip < 0) return;
    if (baseClip_ >= 0 && fadeDur > 1e-5f) {
        prevClip_ = baseClip_;
        prevTime_ = baseTime_;
        prevSpeed_ = baseSpeed_;
        fade01_ = 0.0f;
        baseFadeDur_ = fadeDur;
    } else {
        prevClip_ = -1;
        fade01_ = 1.0f;
        baseFadeDur_ = 0.2f;
    }
    baseClip_ = clip;
    baseTime_ = time;
    baseSpeed_ = speed > 1e-5f ? speed : 1.0f;
    baseState_ = state;
}

void PlayerAnimator::clearOverlay()
{
    overlay_ = OverlayState{};
}

void PlayerAnimator::fallbackToChargeLoop()
{
    if (chargeClip_ < 0) return;
    const PlayerAnimConfig& c = *config_;
    const float keepWeight = overlay_.kind != OverlayKind::None ? overlay_.weight : 0.0f;
    overlay_ = OverlayState{};
    overlay_.kind = OverlayKind::ChargeLoop;
    overlay_.clip = chargeClip_;
    overlay_.time = 0.0f;
    overlay_.speed = c.charge.speed;
    overlay_.weight = keepWeight;
    overlay_.fadeIn = std::max(c.fade.castIn, 1e-4f);
    overlay_.fadeOut = std::max(c.fade.castOut, 1e-4f);
    overlay_.endTime = clipDuration(chargeClip_);
    overlay_.loop = true;
}

bool PlayerAnimator::startOverlay(OverlayKind kind, int clip, float time, float speed, float endTime,
                                  bool loop, float fadeIn, float fadeOut)
{
    if (clip < 0) return false;
    const int prio = overlayPriority(kind);
    const int cur = overlayPriority(overlay_.kind);
    if (overlay_.kind != OverlayKind::None && cur > prio) return false;
    const float keepWeight = overlay_.kind != OverlayKind::None ? overlay_.weight : 0.0f;
    overlay_ = OverlayState{};
    overlay_.kind = kind;
    overlay_.clip = clip;
    overlay_.time = time;
    overlay_.speed = speed > 1e-5f ? speed : 1.0f;
    overlay_.weight = keepWeight;
    overlay_.fadeIn = std::max(fadeIn, 1e-4f);
    overlay_.fadeOut = std::max(fadeOut, 1e-4f);
    overlay_.endTime = endTime > 0.0f ? endTime : clipDuration(clip);
    overlay_.loop = loop;
    return true;
}

void PlayerAnimator::onBasicCast(Element element)
{
    if (!config_ || baseClip_ < 0 || baseState_ == BaseState::Death) return;
    const int ei = static_cast<int>(element);
    if (ei < 0 || ei > 2) return;
    const PlayerAnimElementCfg& e = config_->elements[ei];
    const int clip = castClip_[ei];
    if (clip < 0) return;
    startOverlay(OverlayKind::CastBasic, clip, e.basicStart, e.quickSpeed, clipDuration(clip), false,
                 config_->fade.castIn, config_->fade.castOut);
}

void PlayerAnimator::onChargeStarted(Element element)
{
    (void)element;
    if (!config_ || baseClip_ < 0 || baseState_ == BaseState::Death) return;
    if (chargeClip_ < 0) return;
    startOverlay(OverlayKind::ChargeLoop, chargeClip_, 0.0f, config_->charge.speed,
                 clipDuration(chargeClip_), true, config_->fade.castIn, config_->fade.castOut);
}

void PlayerAnimator::onChargedReleaseStarted(Element element)
{
    if (!config_ || baseClip_ < 0 || baseState_ == BaseState::Death) return;
    const int ei = static_cast<int>(element);
    if (ei < 0 || ei > 2) return;
    const PlayerAnimElementCfg& e = config_->elements[ei];
    const int clip = castClip_[ei];
    if (clip < 0) return;
    startOverlay(OverlayKind::CastCharged, clip, 0.0f, e.castSpeed, clipDuration(clip), false,
                 config_->fade.castIn, config_->fade.castOut);
}

void PlayerAnimator::onChannelStarted()
{
    channelActive_ = true;
    if (!config_ || baseClip_ < 0 || baseState_ == BaseState::Death) return;
    if (chargeClip_ < 0) return;
    if (overlay_.kind == OverlayKind::None || overlay_.kind == OverlayKind::ChargeLoop) {
        startOverlay(OverlayKind::ChargeLoop, chargeClip_, 0.0f, config_->charge.speed,
                     clipDuration(chargeClip_), true, config_->fade.castIn, config_->fade.castOut);
        if (overlay_.kind == OverlayKind::ChargeLoop) overlay_.weight = 1.0f;
    }
}

void PlayerAnimator::onChannelEnded()
{
    channelActive_ = false;
    if (!config_ || baseClip_ < 0 || baseState_ == BaseState::Death) return;
    if (chargeEndClip_ < 0) return;
    startOverlay(OverlayKind::ChargeRelease, chargeEndClip_, 0.0f, config_->chargeEnd.speed,
                 clipDuration(chargeEndClip_), false, config_->fade.castIn, config_->fade.castOut);
}

void PlayerAnimator::onHurt()
{
    if (!config_ || baseClip_ < 0 || baseState_ == BaseState::Death) return;
    if (hitClip_ < 0) return;
    startOverlay(OverlayKind::Hit, hitClip_, 0.0f, config_->hit.speed, clipDuration(hitClip_), false,
                 0.04f, config_->fade.castOut);
}

void PlayerAnimator::onDied()
{
    if (!config_ || baseClip_ < 0) return;
    if (deathClip_ < 0) return;
    setBase(deathClip_, 0.0f, config_->death.speed, config_->fade.oneshot, BaseState::Death);
    clearOverlay();
    channelActive_ = false;
    idleTime_ = 0.0f;
}

void PlayerAnimator::onRespawn()
{
    if (!config_ || baseClip_ < 0) return;
    resetState();
}

void PlayerAnimator::advanceBase(float dt, const PlayerAnimInput& state)
{
    const PlayerAnimConfig& c = *config_;
    if (baseState_ == BaseState::Death) {
        if (dt > 0.0f) {
            baseTime_ = std::min(clipDuration(baseClip_), baseTime_ + dt * baseSpeed_);
        }
        return;
    }
    if (dt > 0.0f) baseTime_ += dt * baseSpeed_;
    if (baseState_ == BaseState::Locomotion || baseState_ == BaseState::Fall) {
        const float d = clipDuration(baseClip_);
        if (d > 1e-5f) {
            baseTime_ = std::fmod(baseTime_, d);
            if (baseTime_ < 0.0f) baseTime_ += d;
        }
        return;
    }
    if (baseState_ == BaseState::JumpStart) {
        const float d = clipDuration(baseClip_);
        if (baseTime_ >= d) {
            setBase(fallClip_, 0.0f, c.fall.speed, c.fade.oneshot, BaseState::Fall);
        }
        return;
    }
    if (baseState_ == BaseState::Land) {
        const float end = c.land.end >= 0.0f ? c.land.end : clipDuration(baseClip_);
        if (baseTime_ >= end) {
            // 落地动作结束后回到移动 / 静止（以落地末帧为 prev 交叉淡入）。
            int want = idleClip_;
            float spd = c.idle.speed;
            if (state.speed > 0.1f) {
                if (state.sprinting) {
                    want = sprintClip_;
                    spd = std::clamp(state.speed / std::max(c.sprint.refSpeed, 0.1f), 0.55f, 1.45f) * c.sprint.speed;
                } else {
                    want = jogClip_;
                    spd = std::clamp(state.speed / std::max(c.jog.refSpeed, 0.1f), 0.55f, 1.45f) * c.jog.speed;
                }
            }
            setBase(want, 0.0f, spd, c.fade.oneshot, BaseState::Locomotion);
        } else {
            baseTime_ = std::max(c.land.start, baseTime_);
        }
    }
}

void PlayerAnimator::update(float dt, const PlayerAnimInput& state, PlayerAnimFrame& out)
{
    if (!config_ || baseClip_ < 0) return;
    const PlayerAnimConfig& c = *config_;
    if (dt < 0.0f) dt = 0.0f;
    if (fidgetCooldown_ > 0.0f) fidgetCooldown_ = std::max(0.0f, fidgetCooldown_ - dt);

    if (baseState_ != BaseState::Death) {
        const bool landedNow = state.landed || (!wasGrounded_ && state.grounded);
        if (landedNow) {
            if (baseState_ != BaseState::Land) {
                setBase(landClip_, c.land.start, c.land.speed, c.fade.oneshot, BaseState::Land);
            }
        } else if (!state.grounded) {
            if (baseState_ == BaseState::Locomotion || baseState_ == BaseState::Land) {
                setBase(jumpStartClip_, 0.0f, c.jumpStart.speed, c.fade.oneshot, BaseState::JumpStart);
            }
        } else if (baseState_ == BaseState::JumpStart || baseState_ == BaseState::Fall) {
            // 没有显式落地边沿（出生 / 传送 / 读档）：按落地处理。
            setBase(landClip_, c.land.start, c.land.speed, c.fade.oneshot, BaseState::Land);
        }
    }
    wasGrounded_ = state.grounded;

    advanceBase(dt, state);

    if (baseState_ == BaseState::Locomotion) {
        int want = idleClip_;
        float spd = c.idle.speed;
        if (state.speed > 0.1f) {
            if (state.sprinting) {
                want = sprintClip_;
                spd = std::clamp(state.speed / std::max(c.sprint.refSpeed, 0.1f), 0.55f, 1.45f) * c.sprint.speed;
            } else {
                want = jogClip_;
                spd = std::clamp(state.speed / std::max(c.jog.refSpeed, 0.1f), 0.55f, 1.45f) * c.jog.speed;
            }
        }
        if (want != baseClip_) {
            setBase(want, 0.0f, spd, c.fade.locomotion, BaseState::Locomotion);
        } else {
            baseSpeed_ = spd;
            // 原地移动时 base 为 Idle；若从其他 clip 切到 Idle 保持 0 帧起。
            if (want == idleClip_ && baseState_ == BaseState::Locomotion) baseTime_ = std::fmod(baseTime_, clipDuration(baseClip_));
        }
    }

    if (prevClip_ >= 0) {
        if (dt > 0.0f) fade01_ = std::min(1.0f, fade01_ + dt / std::max(baseFadeDur_, 1e-4f));
        if (fade01_ >= 1.0f) {
            prevClip_ = -1;
            prevTime_ = 0.0f;
            prevSpeed_ = 1.0f;
            fade01_ = 1.0f;
        }
    }

    // ---- 上半身叠加层 ----
    if (overlay_.kind == OverlayKind::None) {
        const bool idleNow = baseState_ == BaseState::Locomotion && baseClip_ == idleClip_ &&
                             state.grounded && state.speed <= 0.1f;
        if (!idleNow) idleTime_ = 0.0f;
        else if (dt > 0.0f) idleTime_ += dt;
        if (idleNow && idleTime_ >= c.fidget.idleDelay && fidgetCooldown_ <= 0.0f && fidgetClip_ >= 0) {
            startOverlay(OverlayKind::Fidget, fidgetClip_, 0.0f, c.idleFidget.speed,
                         clipDuration(fidgetClip_), false, c.fade.locomotion, c.fade.locomotion);
            idleTime_ = 0.0f;
        }
    } else {
        idleTime_ = 0.0f;
        if (dt > 0.0f) {
            if (overlay_.loop) {
                const float d = clipDuration(overlay_.clip);
                overlay_.time += dt * overlay_.speed;
                if (d > 1e-5f) {
                    overlay_.time = std::fmod(overlay_.time, d);
                    if (overlay_.time < 0.0f) overlay_.time += d;
                }
            } else if (!overlay_.finishing) {
                overlay_.time += dt * overlay_.speed;
                if (overlay_.time >= overlay_.endTime) {
                    overlay_.time = overlay_.endTime;
                    if (overlay_.kind == OverlayKind::CastCharged && channelActive_) {
                        fallbackToChargeLoop();
                    } else {
                        overlay_.finishing = true;
                    }
                }
            }
            if (overlay_.kind != OverlayKind::None) {
                if (overlay_.finishing) {
                    overlay_.weight -= dt / overlay_.fadeOut;
                    if (overlay_.weight <= 0.0f) {
                        const OverlayKind old = overlay_.kind;
                        clearOverlay();
                        if (old == OverlayKind::Fidget) fidgetCooldown_ = c.fidget.cooldown;
                        if (channelActive_) fallbackToChargeLoop();
                    }
                } else {
                    overlay_.weight = std::min(1.0f, overlay_.weight + dt / overlay_.fadeIn);
                }
            }
        }
    }

    out.baseClip = baseClip_;
    out.baseTime = baseTime_;
    out.baseSpeed = baseSpeed_;
    out.prevClip = prevClip_;
    out.prevTime = prevTime_;
    out.prevSpeed = prevSpeed_;
    out.fade01 = fade01_;
    out.overlayClip = overlay_.kind == OverlayKind::None ? -1 : overlay_.clip;
    out.overlayTime = overlay_.time;
    out.overlaySpeed = overlay_.speed;
    out.overlayWeight = overlay_.kind == OverlayKind::None ? 0.0f : overlay_.weight;
}

const char* PlayerAnimator::overlayTag() const
{
    switch (overlay_.kind) {
        case OverlayKind::CastBasic: return "cast_basic";
        case OverlayKind::CastCharged: return "cast_charged";
        case OverlayKind::ChargeLoop: return "charge_loop";
        case OverlayKind::ChargeRelease: return "charge_release";
        case OverlayKind::Hit: return "hit";
        case OverlayKind::Fidget: return "fidget";
        default: return "none";
    }
}

const char* PlayerAnimator::baseTag() const
{
    switch (baseState_) {
        case BaseState::JumpStart: return "jump_start";
        case BaseState::Fall: return "fall";
        case BaseState::Land: return "land";
        case BaseState::Death: return "death";
        default: break;
    }
    if (baseClip_ == idleClip_) return "idle";
    if (baseClip_ == jogClip_) return "jog";
    if (baseClip_ == sprintClip_) return "sprint";
    return "idle";
}

} // namespace game
