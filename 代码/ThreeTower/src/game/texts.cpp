#include "game/texts.h"

#include "game/json.h"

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

bool readNum(const json::Value& obj, const char* key, float& out, bool required, std::string& error,
             const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!v->isNumber()) {
        error = ctx + ": '" + key + "' must be a number";
        return false;
    }
    out = static_cast<float>(v->number);
    if (!std::isfinite(out)) {
        error = ctx + ": '" + key + "' must be a finite float";
        return false;
    }
    return true;
}

bool readFlag(const json::Value& obj, const char* key, bool& out, bool required, std::string& error,
              const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!v->isBool()) {
        error = ctx + ": '" + key + "' must be a boolean";
        return false;
    }
    out = v->boolean;
    return true;
}

} // namespace

bool TextData::load(const std::filesystem::path& dataDir, std::string& error)
{
    error.clear();
    TextData candidate;
    json::Value root;
    if (!json::parseFile(dataDir / "texts.json", root, error)) {
        error = "texts.json: " + error;
        return false;
    }
    if (!root.isObject()) {
        error = "texts.json: root must be an object";
        return false;
    }
    const json::Value* version = root.find("schema_version");
    if (!version || !version->isNumber() || std::fabs(version->number - 1.0) > 1.0e-6) {
        error = "texts.json: schema_version must be 1";
        return false;
    }
    const json::Value* id = root.find("id");
    if (!id || !id->isString() || id->string != "texts") {
        error = "texts.json: id must be 'texts'";
        return false;
    }
    const json::Value* strings = root.find("strings");
    if (!strings || !strings->isObject()) {
        error = "texts.json: missing 'strings' object";
        return false;
    }
    for (const auto& kv : strings->object) {
        if (kv.first.empty()) {
            error = "texts.json: empty string key";
            return false;
        }
        if (!kv.second.isString()) {
            error = "texts.json: string value for '" + kv.first + "' must be a string";
            return false;
        }
        candidate.strings_[kv.first] = kv.second.string;
    }
    if (candidate.strings_.empty()) {
        error = "texts.json: 'strings' must not be empty";
        return false;
    }

    // ---- cinematics（可选）：演出时间线 ----
    if (const json::Value* cines = root.find("cinematics")) {
        if (!cines->isArray()) {
            error = "texts.json: 'cinematics' must be an array";
            return false;
        }
        std::unordered_set<std::string> ids;
        int ci = 0;
        for (const json::Value& cv : cines->array) {
            const std::string ctx = "texts.json.cinematics[" + std::to_string(ci++) + "]";
            if (!cv.isObject()) {
                error = ctx + ": must be an object";
                return false;
            }
            CinematicDef def;
            if (!readStr(cv, "id", def.id, true, error, ctx) ||
                !readStr(cv, "scene", def.scene, true, error, ctx) ||
                !readFlag(cv, "skippable", def.skippable, false, error, ctx) ||
                !readFlag(cv, "letterbox", def.letterbox, false, error, ctx)) {
                return false;
            }
            if (!ids.insert(def.id).second) {
                error = ctx + ": duplicate cinematic id '" + def.id + "'";
                return false;
            }
            const json::Value* shots = cv.find("shots");
            if (!shots || !shots->isArray() || shots->array.empty()) {
                error = ctx + ": missing non-empty 'shots' array";
                return false;
            }
            int si = 0;
            for (const json::Value& sv : shots->array) {
                const std::string sctx = ctx + ".shots[" + std::to_string(si++) + "]";
                if (!sv.isObject()) {
                    error = sctx + ": must be an object";
                    return false;
                }
                CinematicShotDef shot;
                if (!readStr(sv, "posAnchor", shot.posAnchor, true, error, sctx) ||
                    !readStr(sv, "lookAtAnchor", shot.lookAtAnchor, true, error, sctx) ||
                    !readNum(sv, "moveIn", shot.moveIn, false, error, sctx) ||
                    !readNum(sv, "hold", shot.hold, true, error, sctx) ||
                    !readStr(sv, "textKey", shot.textKey, false, error, sctx) ||
                    !readNum(sv, "textDelay", shot.textDelay, false, error, sctx)) {
                    return false;
                }
                if (shot.hold <= 0.0f || shot.moveIn < 0.0f || shot.textDelay < 0.0f) {
                    error = sctx + ": hold must be positive; moveIn / textDelay non-negative";
                    return false;
                }
                if (!shot.textKey.empty() && candidate.strings_.find(shot.textKey) == candidate.strings_.end()) {
                    error = sctx + ": textKey '" + shot.textKey + "' not found in strings";
                    return false;
                }
                def.shots.push_back(std::move(shot));
            }
            if (const json::Value* endFx = cv.find("endEffects")) {
                if (!endFx->isArray()) {
                    error = ctx + ": 'endEffects' must be an array";
                    return false;
                }
                int ei = 0;
                for (const json::Value& ev : endFx->array) {
                    const std::string ectx = ctx + ".endEffects[" + std::to_string(ei++) + "]";
                    if (!ev.isObject()) {
                        error = ectx + ": must be an object";
                        return false;
                    }
                    PuzzleEffectDef fx;
                    if (!readStr(ev, "op", fx.op, true, error, ectx) ||
                        !readStr(ev, "target", fx.target, true, error, ectx) ||
                        !readNum(ev, "value", fx.value, false, error, ectx) ||
                        !readNum(ev, "duration", fx.duration, false, error, ectx)) {
                        return false;
                    }
                    if ((fx.op == "toast" || fx.op == "diary") &&
                        candidate.strings_.find(fx.target) == candidate.strings_.end()) {
                        error = ectx + ": text key '" + fx.target + "' not found in strings";
                        return false;
                    }
                    def.endEffects.push_back(std::move(fx));
                }
            }
            candidate.cinematics_.push_back(std::move(def));
        }
    }

    *this = std::move(candidate);
    return true;
}

bool TextData::has(const std::string& key) const
{
    return strings_.find(key) != strings_.end();
}

const std::string& TextData::get(const std::string& key) const
{
    auto it = strings_.find(key);
    if (it != strings_.end()) return it->second;
    return key;
}

const CinematicDef* TextData::findCinematic(const std::string& id) const
{
    for (const CinematicDef& c : cinematics_)
        if (c.id == id) return &c;
    return nullptr;
}

} // namespace game
