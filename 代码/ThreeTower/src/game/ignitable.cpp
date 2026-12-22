#include "game/ignitable.h"

#include "game/json.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace game {

namespace {

bool readStr(const json::Value& obj, const char* key, std::string& out, bool required,
             std::string& error, const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!v->isString()) {
        error = ctx + ": '" + key + "' must be a string";
        return false;
    }
    out = v->string;
    if (required && out.empty()) {
        error = ctx + ": '" + key + "' must not be empty";
        return false;
    }
    return true;
}

bool readPositive(const json::Value& obj, const char* key, float& out, std::string& error,
                  const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        error = ctx + ": missing '" + key + "'";
        return false;
    }
    if (!v->isNumber()) {
        error = ctx + ": '" + key + "' must be a number";
        return false;
    }
    out = static_cast<float>(v->number);
    if (!std::isfinite(out) || out <= 0.0f) {
        error = ctx + ": '" + key + "' must be a positive finite number";
        return false;
    }
    return true;
}

} // namespace

bool IgnitableData::load(const std::filesystem::path& dataDir, const MagicData& magic, std::string& error)
{
    error.clear();
    json::Value root;
    if (!json::parseFile(dataDir / "ignitables.json", root, error)) {
        error = "ignitables.json: " + error;
        return false;
    }
    if (!root.isObject()) {
        error = "ignitables.json: root must be an object";
        return false;
    }
    const json::Value* version = root.find("schema_version");
    if (!version || !version->isNumber() || std::fabs(version->number - 1.0) > 1.0e-6) {
        error = "ignitables.json: schema_version must be 1";
        return false;
    }
    const json::Value* id = root.find("id");
    if (!id || !id->isString() || id->string != "ignitables") {
        error = "ignitables.json: id must be 'ignitables'";
        return false;
    }
    IgnitableData candidate;
    const std::string ctx = "ignitables.json";
    if (!readPositive(root, "burningSeconds", candidate.burningSeconds, error, ctx) ||
        !readPositive(root, "emberSeconds", candidate.emberSeconds, error, ctx) ||
        !readPositive(root, "scorchFadeSeconds", candidate.scorchFadeSeconds, error, ctx) ||
        !readPositive(root, "burnZoneRadius", candidate.burnZoneRadius, error, ctx) ||
        !readPositive(root, "burnZoneRefreshSeconds", candidate.burnZoneRefreshSeconds, error, ctx) ||
        !readStr(root, "burnStatus", candidate.burnStatus, true, error, ctx)) {
        return false;
    }
    const ElementStatusDef* burn = magic.findStatus(candidate.burnStatus);
    if (!burn || burn->damagePerSecond <= 0.0f) {
        error = ctx + ": burnStatus '" + candidate.burnStatus +
                "' must reference a reactions.json status with damagePerSecond > 0";
        return false;
    }
    // 刷新间隔不应比燃烧时长更长（否则无法在燃烧期间重施状态）。
    if (candidate.burnZoneRefreshSeconds > candidate.burningSeconds) {
        error = ctx + ": burnZoneRefreshSeconds must not exceed burningSeconds";
        return false;
    }
    *this = std::move(candidate);
    return true;
}

void IgnitableRuntime::load(const std::vector<IgnitableDef>& defs)
{
    defs_ = defs;
    points_.clear();
    events_.clear();
    points_.reserve(defs_.size());
    std::unordered_map<std::string, int> indexById;
    for (int i = 0; i < static_cast<int>(defs_.size()); ++i) indexById[defs_[static_cast<size_t>(i)].id] = i;
    for (const IgnitableDef& d : defs_) {
        Point p;
        p.def = d;
        for (const std::string& ref : d.spreadTo) {
            auto it = indexById.find(ref);
            if (it != indexById.end() && it->second != static_cast<int>(&d - defs_.data()))
                p.spread.push_back(it->second);
        }
        points_.push_back(std::move(p));
    }
}

void IgnitableRuntime::resetStates()
{
    for (Point& p : points_) {
        p.state = IgnitableState::Unlit;
        p.timer = 0.0f;
        p.zoneRefresh = 0.0f;
    }
    events_.clear();
}

IgnitableState IgnitableRuntime::state(int index) const
{
    if (index < 0 || index >= count()) return IgnitableState::Unlit;
    return points_[static_cast<size_t>(index)].state;
}

float IgnitableRuntime::timer(int index) const
{
    if (index < 0 || index >= count()) return 0.0f;
    return points_[static_cast<size_t>(index)].timer;
}

const IgnitableDef* IgnitableRuntime::def(int index) const
{
    if (index < 0 || index >= count()) return nullptr;
    return &points_[static_cast<size_t>(index)].def;
}

bool IgnitableRuntime::hasUnburningSpreadTarget(int index) const
{
    if (index < 0 || index >= count()) return false;
    const Point& p = points_[static_cast<size_t>(index)];
    for (int ni : p.spread) {
        if (ni < 0 || ni >= count() || ni == index) continue;
        if (points_[static_cast<size_t>(ni)].state != IgnitableState::Burning) return true;
    }
    return false;
}

int IgnitableRuntime::indexOf(const std::string& id) const
{
    for (int i = 0; i < count(); ++i)
        if (points_[static_cast<size_t>(i)].def.id == id) return i;
    return -1;
}

void IgnitableRuntime::ignite(int index, const IgnitableData& data, const glm::vec3& sourcePos,
                              const std::string& sourceId, bool spread)
{
    if (index < 0 || index >= count()) return;
    Point& p = points_[static_cast<size_t>(index)];
    const bool wasBurning = p.state == IgnitableState::Burning;
    p.state = IgnitableState::Burning;
    p.timer = data.burningSeconds;
    if (!wasBurning) p.zoneRefresh = 0.0f;   // 首次点燃立即施一次燃烧区
    if (wasBurning && !spread) {
        // 火命中已燃点：仅刷新时长（不重置 zoneRefresh，避免通道 tick 每帧重施）。
        return;
    }
    if (wasBurning && spread) return;   // 邻点已燃：不重复扩散事件
    IgnitableEvent ev;
    ev.index = index;
    ev.id = p.def.id;
    ev.type = spread ? IgnitableEventType::Spread : IgnitableEventType::Ignited;
    ev.element = Element::Fire;
    ev.pos = p.def.position;
    ev.sourcePos = sourcePos;
    ev.sourceId = sourceId;
    events_.push_back(std::move(ev));
}

void IgnitableRuntime::applyHit(int index, Element element, const IgnitableData& data)
{
    if (index < 0 || index >= count()) return;
    Point& p = points_[static_cast<size_t>(index)];
    if (element == Element::Fire) {
        ignite(index, data, glm::vec3(0.0f), std::string(), false);
    } else if (element == Element::Water) {
        if (p.state == IgnitableState::Burning || p.state == IgnitableState::Ember) {
            p.state = IgnitableState::Scorched;
            p.timer = data.scorchFadeSeconds;
            p.zoneRefresh = 0.0f;
            IgnitableEvent ev;
            ev.index = index;
            ev.id = p.def.id;
            ev.type = IgnitableEventType::Doused;
            ev.element = Element::Water;
            ev.pos = p.def.position;
            events_.push_back(std::move(ev));
        }
    } else if (element == Element::Wind) {
        if (p.state == IgnitableState::Burning) {
            for (int ni : p.spread) {
                if (ni < 0 || ni >= count() || ni == index) continue;
                Point& q = points_[static_cast<size_t>(ni)];
                if (q.state == IgnitableState::Burning) continue;   // 只点燃未燃邻点
                ignite(ni, data, p.def.position, p.def.id, true);
            }
        }
    }
}

void IgnitableRuntime::applyBurnZone(const Point& p, float radius, const ElementStatusDef& burn,
                                     ActorRuntime& actors)
{
    const int n = actors.count();
    const float r2 = radius * radius;
    for (int i = 0; i < n; ++i) {
        if (!actors.alive(i)) continue;          // alive 已含非 dormant
        if (actors.invulnerable(i)) continue;    // Boss 未开战 / 演出中不吃状态
        const ActorSpawn& sp = actors.spawn(i);
        const float dx = sp.pos.x - p.def.position.x;
        const float dy = sp.pos.y - p.def.position.y;
        if (dx * dx + dy * dy > r2) continue;
        if (std::fabs(sp.pos.z - p.def.position.z) > 2.5f) continue;
        actors.applyStatus(i, burn);
    }
}

void IgnitableRuntime::tick(float dt, const IgnitableData& data, const MagicData& magic,
                            ActorRuntime& actors)
{
    if (!(dt > 0.0f)) return;
    const ElementStatusDef* burn = magic.findStatus(data.burnStatus);
    if (!burn) return;
    for (Point& p : points_) {
        if (p.state == IgnitableState::Unlit) continue;
        if (p.state == IgnitableState::Burning) {
            p.zoneRefresh -= dt;
            if (p.zoneRefresh <= 0.0f) {
                applyBurnZone(p, data.burnZoneRadius, *burn, actors);
                p.zoneRefresh = data.burnZoneRefreshSeconds;
            }
        }
        float rem = dt;
        while (rem > 0.0f && p.state != IgnitableState::Unlit) {
            if (rem >= p.timer) {
                rem -= p.timer;
                p.timer = 0.0f;
                if (p.state == IgnitableState::Burning) {
                    p.state = IgnitableState::Ember;
                    p.timer = data.emberSeconds;
                    IgnitableEvent ev;
                    ev.index = static_cast<int>(&p - points_.data());
                    ev.id = p.def.id;
                    ev.type = IgnitableEventType::Ember;
                    ev.pos = p.def.position;
                    events_.push_back(std::move(ev));
                } else if (p.state == IgnitableState::Ember) {
                    p.state = IgnitableState::Scorched;
                    p.timer = data.scorchFadeSeconds;
                    IgnitableEvent ev;
                    ev.index = static_cast<int>(&p - points_.data());
                    ev.id = p.def.id;
                    ev.type = IgnitableEventType::Scorched;
                    ev.pos = p.def.position;
                    events_.push_back(std::move(ev));
                } else {
                    p.state = IgnitableState::Unlit;
                    p.timer = 0.0f;
                    p.zoneRefresh = 0.0f;
                    IgnitableEvent ev;
                    ev.index = static_cast<int>(&p - points_.data());
                    ev.id = p.def.id;
                    ev.type = IgnitableEventType::Cleared;
                    ev.pos = p.def.position;
                    events_.push_back(std::move(ev));
                }
            } else {
                p.timer -= rem;
                rem = 0.0f;
            }
        }
    }
}

std::vector<IgnitableEvent> IgnitableRuntime::drainEvents()
{
    std::vector<IgnitableEvent> out;
    out.swap(events_);
    return out;
}

} // namespace game
