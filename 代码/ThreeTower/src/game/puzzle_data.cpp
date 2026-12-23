#include "game/puzzle_data.h"

#include "game/glbscan.h"
#include "game/json.h"
#include "game/texts.h"

#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace game {

namespace {

bool readString(const json::Value& obj, const char* key, std::string& out, bool required,
                std::string& error, const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isString()) {
        error = ctx + ": '" + key + "' must be a string";
        return false;
    }
    out = value->string;
    if (required && out.empty()) {
        error = ctx + ": '" + key + "' must not be empty";
        return false;
    }
    return true;
}

bool readNumber(const json::Value& obj, const char* key, float& out, bool required,
                std::string& error, const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isNumber()) {
        error = ctx + ": '" + key + "' must be a number";
        return false;
    }
    out = static_cast<float>(value->number);
    if (!std::isfinite(out)) {
        error = ctx + ": '" + key + "' must be a finite float";
        return false;
    }
    return true;
}

bool readInt(const json::Value& obj, const char* key, int& out, bool required, std::string& error,
             const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isNumber()) {
        error = ctx + ": '" + key + "' must be an integer";
        return false;
    }
    const double n = value->number;
    if (!std::isfinite(n) || std::floor(n) != n ||
        n < static_cast<double>(std::numeric_limits<int>::min()) ||
        n > static_cast<double>(std::numeric_limits<int>::max())) {
        error = ctx + ": '" + key + "' must be an integer";
        return false;
    }
    out = static_cast<int>(n);
    return true;
}

bool readBool(const json::Value& obj, const char* key, bool& out, bool required, std::string& error,
              const std::string& ctx)
{
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isBool()) {
        error = ctx + ": '" + key + "' must be a boolean";
        return false;
    }
    out = value->boolean;
    return true;
}

bool readStringArray(const json::Value& obj, const char* key, std::vector<std::string>& out,
                     bool required, std::string& error, const std::string& ctx)
{
    out.clear();
    const json::Value* value = obj.find(key);
    if (!value) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!value->isArray()) {
        error = ctx + ": '" + key + "' must be an array";
        return false;
    }
    for (const json::Value& v : value->array) {
        if (!v.isString() || v.string.empty()) {
            error = ctx + ": '" + key + "' entries must be non-empty strings";
            return false;
        }
        out.push_back(v.string);
    }
    return true;
}

bool parseEffect(const json::Value& v, PuzzleEffectDef& out, std::string& error,
                 const std::string& ctx)
{
    if (!v.isObject()) {
        error = ctx + ": effect must be an object";
        return false;
    }
    if (!readString(v, "op", out.op, true, error, ctx) ||
        !readString(v, "target", out.target, true, error, ctx) ||
        !readNumber(v, "value", out.value, false, error, ctx) ||
        !readNumber(v, "duration", out.duration, false, error, ctx)) {
        return false;
    }
    if (out.duration < 0.0f) {
        error = ctx + ": effect 'duration' must be non-negative";
        return false;
    }
    return true;
}

bool parseEffects(const json::Value& obj, const char* key, std::vector<PuzzleEffectDef>& out,
                  std::string& error, const std::string& ctx)
{
    out.clear();
    const json::Value* value = obj.find(key);
    if (!value) return true;
    if (!value->isArray()) {
        error = ctx + ": '" + key + "' must be an array";
        return false;
    }
    int index = 0;
    for (const json::Value& v : value->array) {
        PuzzleEffectDef e;
        if (!parseEffect(v, e, error, ctx + "." + key + "[" + std::to_string(index) + "]")) return false;
        out.push_back(std::move(e));
        ++index;
    }
    return true;
}

} // namespace

bool PuzzleData::load(const std::filesystem::path& dataDir, const std::filesystem::path& exportDir,
                      const World& world, const CombatData& combat, const MagicData& magic,
                      const TextData* texts, std::string& error)
{
    error.clear();
    PuzzleData candidate;

    json::Value root;
    if (!json::parseFile(dataDir / "puzzles.json", root, error)) {
        error = "puzzles.json: " + error;
        return false;
    }
    if (!root.isObject()) {
        error = "puzzles.json: root must be an object";
        return false;
    }
    const json::Value* version = root.find("schema_version");
    if (!version || !version->isNumber() || std::fabs(version->number - 1.0) > 1.0e-6) {
        error = "puzzles.json: schema_version must be 1";
        return false;
    }
    const json::Value* idValue = root.find("id");
    if (!idValue || !idValue->isString() || idValue->string != "puzzles") {
        error = "puzzles.json: id must be 'puzzles'";
        return false;
    }

    // glb 扫描缓存（锚点 / OVERLAY / PART / COL 引用校验）。
    struct SceneScan {
        GlbStaticInfo info;
        std::unordered_set<std::string> anchors;
        std::unordered_set<std::string> overlays;
        std::unordered_set<std::string> colNames;
    };
    std::unordered_map<std::string, SceneScan> scans;
    auto getScan = [&](const std::string& sceneId, SceneScan*& out) -> bool {
        auto it = scans.find(sceneId);
        if (it != scans.end()) {
            out = &it->second;
            return true;
        }
        const SceneDef* def = world.findScene(sceneId);
        if (!def || def->isOutdoor()) {
            error = "puzzles.json: unknown or non-indoor scene '" + sceneId + "'";
            return false;
        }
        SceneScan s;
        std::string serr;
        if (!scanStaticGlb(exportDir / def->file, def->id, def->sceneGroup, glm::vec3(0.0f), s.info,
                           serr)) {
            error = "puzzles.json: scan " + def->file + " failed: " + serr;
            return false;
        }
        for (const GlbAnchorInfo& a : s.info.anchors) s.anchors.insert(a.name);
        for (const std::string& o : s.info.overlayNodes) s.overlays.insert(o);
        for (const ColMesh& cm : s.info.colMeshes) s.colNames.insert(cm.nodeName);
        auto inserted = scans.emplace(sceneId, std::move(s));
        out = &inserted.first->second;
        return true;
    };

    auto orbKnown = [&magic](const std::string& orb) {
        for (const SpellDef& s : magic.spells())
            if (s.orb == orb) return true;
        return false;
    };

    auto validateScene = [&](const std::string& sceneId, const std::string& ctx,
                             SceneScan*& scanOut) -> bool {
        const SceneDef* def = world.findScene(sceneId);
        if (!def || def->isOutdoor()) {
            error = ctx + ": unknown or non-indoor scene '" + sceneId + "'";
            return false;
        }
        if (!getScan(sceneId, scanOut)) return false;
        return true;
    };

    auto validateEffects = [&](const std::vector<PuzzleEffectDef>& effects, const std::string& sceneId,
                               SceneScan* scan, const std::string& ctx) -> bool {
        static const std::unordered_set<std::string> kOps = {
            "partMove", "hideOverlay", "showOverlay", "disableCol", "enableCol",
            "hidePart", "showPart", "grantOrb", "diary", "toast", "cinematic", "flag"};
        for (std::size_t i = 0; i < effects.size(); ++i) {
            const PuzzleEffectDef& e = effects[i];
            const std::string ectx = ctx + "[" + std::to_string(i) + "](" + e.op + ":" + e.target + ")";
            if (kOps.find(e.op) == kOps.end()) {
                error = ectx + ": unknown effect op '" + e.op + "'";
                return false;
            }
            if (e.op == "partMove" || e.op == "disableCol" || e.op == "enableCol" ||
                e.op == "hidePart" || e.op == "showPart") {
                const PartDef* pd = world.findPart(e.target);
                if (!pd || pd->scene != sceneId) {
                    error = ectx + ": unknown PART in scene '" + sceneId + "'";
                    return false;
                }
                if (e.op == "partMove" && (e.value < -1.0e-4f || e.value > 1.0f + 1.0e-4f)) {
                    error = ectx + ": partMove value must be in [0,1]";
                    return false;
                }
                if (e.op == "disableCol" || e.op == "enableCol") {
                    if (pd->col.empty()) {
                        error = ectx + ": PART has no COL_PART_* collider";
                        return false;
                    }
                    if (scan && scan->colNames.find(pd->col) == scan->colNames.end()) {
                        error = ectx + ": missing collision node " + pd->col;
                        return false;
                    }
                }
            } else if (e.op == "hideOverlay" || e.op == "showOverlay") {
                if (scan && scan->overlays.find(e.target) == scan->overlays.end()) {
                    error = ectx + ": OVERLAY node not found in scene glb";
                    return false;
                }
            } else if (e.op == "grantOrb") {
                if (!orbKnown(e.target)) {
                    error = ectx + ": unknown orb '" + e.target + "'";
                    return false;
                }
            } else if (e.op == "toast" || e.op == "diary") {
                if (texts && !texts->has(e.target)) {
                    error = ectx + ": text key not found in texts.json";
                    return false;
                }
            } else if (e.op == "cinematic") {
                if (texts && !texts->findCinematic(e.target)) {
                    error = ectx + ": cinematic id '" + e.target + "' not found in texts.json";
                    return false;
                }
            } else if (e.op == "flag") {
                if (e.target.empty()) {
                    error = ectx + ": empty flag";
                    return false;
                }
            }
        }
        return true;
    };

    std::unordered_set<std::string> puzzleIds;
    const json::Value* puzzleValues = root.find("puzzles");
    if (!puzzleValues || !puzzleValues->isArray()) {
        error = "puzzles.json: missing 'puzzles' array";
        return false;
    }
    for (const json::Value& value : puzzleValues->array) {
        if (!value.isObject()) {
            error = "puzzles.json: puzzle entry must be an object";
            return false;
        }
        PuzzleDef p;
        const std::string base = "puzzles.json.puzzles";
        if (!readString(value, "id", p.id, true, error, base) ||
            !readString(value, "scene", p.scene, true, error, base)) {
            return false;
        }
        const std::string ctx = base + "[" + p.id + "]";
        if (!puzzleIds.insert(p.id).second) {
            error = ctx + ": duplicate puzzle id";
            return false;
        }
        if (!readString(value, "type", p.type, true, error, ctx)) return false;
        if (p.type != "sequence" && p.type != "counter" && p.type != "progress" &&
            p.type != "interact" && p.type != "chain") {
            error = ctx + ": unknown puzzle type '" + p.type + "'";
            return false;
        }
        SceneScan* scan = nullptr;
        if (!validateScene(p.scene, ctx, scan)) return false;
        if (!readString(value, "stepAction", p.stepAction, false, error, ctx) ||
            !readBool(value, "resetOnWrong", p.resetOnWrong, false, error, ctx)) {
            return false;
        }
        if (p.stepAction.empty()) {
            error = ctx + ": 'stepAction' must not be empty";
            return false;
        }
        // stepAction 必须在 reactions.json 动作词表内（避免拼写错误静默失效）。
        {
            bool actionKnown = false;
            for (const std::string& a : magic.actionVocabulary())
                if (a == p.stepAction) { actionKnown = true; break; }
            if (!actionKnown) {
                error = ctx + ": stepAction '" + p.stepAction + "' not in reactions.json actionVocabulary";
                return false;
            }
        }
        if (!readStringArray(value, "steps", p.steps, false, error, ctx) ||
            !readStringArray(value, "requires", p.requiresPuzzles, false, error, ctx)) {
            return false;
        }
        if (!readNumber(value, "stepDelta", p.stepDelta, false, error, ctx) ||
            !readNumber(value, "channelDelta", p.channelDelta, false, error, ctx) ||
            !readInt(value, "counterValue", p.counterValue, false, error, ctx) ||
            !readInt(value, "counterMin", p.counterMin, false, error, ctx) ||
            !readInt(value, "counterMax", p.counterMax, false, error, ctx)) {
            return false;
        }
        if (!readString(value, "counterTarget", p.counterTarget, false, error, ctx) ||
            !readInt(value, "counterGoal", p.counterGoal, false, error, ctx) ||
            !readBool(value, "drivesTide", p.drivesTide, false, error, ctx) ||
            !readString(value, "resetTextKey", p.resetTextKey, false, error, ctx) ||
            !readString(value, "completeTextKey", p.completeTextKey, false, error, ctx) ||
            !readString(value, "progressLabelKey", p.progressLabelKey, false, error, ctx)) {
            return false;
        }
        if (const json::Value* lk = value.find("lockAfterSolvedTargets")) {
            if (!lk->isArray()) {
                error = ctx + ": 'lockAfterSolvedTargets' must be an array";
                return false;
            }
            for (const json::Value& v : lk->array) {
                if (!v.isString() || v.string.empty()) {
                    error = ctx + ": 'lockAfterSolvedTargets' entries must be non-empty strings";
                    return false;
                }
                p.lockAfterSolvedTargets.push_back(v.string);
            }
        }
        if (p.stepDelta < 0.0f || p.channelDelta < 0.0f) {
            error = ctx + ": stepDelta / channelDelta must be non-negative";
            return false;
        }
        if (p.counterMax < p.counterMin) {
            error = ctx + ": counterMax must be >= counterMin";
            return false;
        }
        if (p.counterGoal > 0 && (p.counterGoal < p.counterMin || p.counterGoal > p.counterMax)) {
            error = ctx + ": counterGoal must be within [counterMin, counterMax]";
            return false;
        }
        // counterSteps：多目标 ± 步进（目标须在 targets.json 且属于本场景）。
        if (const json::Value* steps = value.find("counterSteps")) {
            if (!steps->isArray()) {
                error = ctx + ": 'counterSteps' must be an array";
                return false;
            }
            int si = 0;
            for (const json::Value& sv : steps->array) {
                const std::string sctx = ctx + ".counterSteps[" + std::to_string(si++) + "]";
                if (!sv.isObject()) {
                    error = sctx + ": must be an object";
                    return false;
                }
                CounterStepDef cs;
                if (!readString(sv, "target", cs.target, true, error, sctx) ||
                    !readInt(sv, "value", cs.value, true, error, sctx)) {
                    return false;
                }
                if (cs.value == 0) {
                    error = sctx + ": value must be non-zero";
                    return false;
                }
                const TargetDef* t = nullptr;
                for (const TargetDef& td : combat.targets())
                    if (td.id == cs.target) t = &td;
                if (!t) {
                    error = sctx + ": target '" + cs.target + "' not found in targets.json";
                    return false;
                }
                if (t->scene != p.scene) {
                    error = sctx + ": target '" + cs.target + "' belongs to scene '" + t->scene + "'";
                    return false;
                }
                p.counterSteps.push_back(std::move(cs));
            }
        }
        if (p.type == "sequence" && p.steps.empty()) {
            error = ctx + ": sequence puzzle requires non-empty 'steps'";
            return false;
        }
        // steps 引用反应目标（targets.json）且属于同一场景。
        for (const std::string& step : p.steps) {
            const TargetDef* t = nullptr;
            for (const TargetDef& td : combat.targets())
                if (td.id == step) t = &td;
            if (!t) {
                error = ctx + ": step target '" + step + "' not found in targets.json";
                return false;
            }
            if (t->scene != p.scene) {
                error = ctx + ": step target '" + step + "' belongs to scene '" + t->scene + "'";
                return false;
            }
        }
        if (p.type == "counter" && !p.counterTarget.empty()) {
            bool found = false;
            for (const TargetDef& td : combat.targets())
                if (td.id == p.counterTarget) found = true;
            if (!found) {
                error = ctx + ": counterTarget '" + p.counterTarget + "' not found in targets.json";
                return false;
            }
        }
        if (p.type == "progress" && p.steps.empty()) {
            // progress 谜题允许无 steps（目标由 targets.json 同名 target 驱动），不做强制校验。
        }
        if (p.type == "chain" && p.requiresPuzzles.empty()) {
            error = ctx + ": chain puzzle requires non-empty 'requires'";
            return false;
        }
        // linkedParts：部件必须属于本场景。
        if (const json::Value* linked = value.find("linkedParts")) {
            if (!linked->isArray()) {
                error = ctx + ": 'linkedParts' must be an array";
                return false;
            }
            int li = 0;
            for (const json::Value& lv : linked->array) {
                const std::string lctx = ctx + ".linkedParts[" + std::to_string(li++) + "]";
                if (!lv.isObject()) {
                    error = lctx + ": must be an object";
                    return false;
                }
                LinkedPartDef lp;
                if (!readString(lv, "node", lp.node, true, error, lctx) ||
                    !readNumber(lv, "ratio", lp.ratio, false, error, lctx) ||
                    !readBool(lv, "reverse", lp.reverse, false, error, lctx)) {
                    return false;
                }
                const PartDef* pd = world.findPart(lp.node);
                if (!pd || pd->scene != p.scene) {
                    error = lctx + ": unknown PART '" + lp.node + "' in scene '" + p.scene + "'";
                    return false;
                }
                p.linkedParts.push_back(std::move(lp));
            }
        }
        if (!parseEffects(value, "effects", p.effects, error, ctx) ||
            !parseEffects(value, "resetEffects", p.resetEffects, error, ctx)) {
            return false;
        }
        if (!validateEffects(p.effects, p.scene, scan, ctx + ".effects") ||
            !validateEffects(p.resetEffects, p.scene, scan, ctx + ".resetEffects")) {
            return false;
        }
        if (texts) {
            if (!p.resetTextKey.empty() && !texts->has(p.resetTextKey)) {
                error = ctx + ": resetTextKey '" + p.resetTextKey + "' not found in texts.json";
                return false;
            }
            if (!p.completeTextKey.empty() && !texts->has(p.completeTextKey)) {
                error = ctx + ": completeTextKey '" + p.completeTextKey + "' not found in texts.json";
                return false;
            }
            if (!p.progressLabelKey.empty() && !texts->has(p.progressLabelKey)) {
                error = ctx + ": progressLabelKey '" + p.progressLabelKey + "' not found in texts.json";
                return false;
            }
        }
        candidate.puzzles_.push_back(std::move(p));
    }
    // requires 依赖校验（需在全部 id 收集后）。
    for (const PuzzleDef& p : candidate.puzzles_) {
        for (const std::string& req : p.requiresPuzzles) {
            if (puzzleIds.find(req) == puzzleIds.end()) {
                error = "puzzles.json.puzzles[" + p.id + "]: unknown requires puzzle '" + req + "'";
                return false;
            }
        }
    }

    // 演出 endEffects 同样按场景 glb 校验引用（避免无效 OVERLAY / PART 静默通过）。
    if (texts) {
        for (const CinematicDef& cd : texts->cinematics()) {
            SceneScan* scan = nullptr;
            const std::string cctx = "texts.json.cinematics[" + cd.id + "]";
            if (!validateScene(cd.scene, cctx, scan)) return false;
            if (!validateEffects(cd.endEffects, cd.scene, scan, cctx + ".endEffects")) return false;
        }
    }

    // flag 来源收集（供 requiresFlag 校验）：Boss defeatFlag / 谜题与交互的 flag 效果 / 演出 endEffects flag。
    std::unordered_set<std::string> knownFlags;
    for (const EnemyDef& ed : combat.enemies())
        if (ed.boss.defined && !ed.boss.defeatFlag.empty()) knownFlags.insert(ed.boss.defeatFlag);
    for (const CinematicDef& cd : (texts ? texts->cinematics() : std::vector<CinematicDef>{}))
        for (const PuzzleEffectDef& fx : cd.endEffects)
            if (fx.op == "flag") knownFlags.insert(fx.target);
    for (const PuzzleDef& p : candidate.puzzles_)
        for (const PuzzleEffectDef& fx : p.effects)
            if (fx.op == "flag") knownFlags.insert(fx.target);

    // ---- interactions ----
    std::unordered_set<std::string> interactionIds;
    if (const json::Value* interValues = root.find("interactions")) {
        if (!interValues->isArray()) {
            error = "puzzles.json: 'interactions' must be an array";
            return false;
        }
        for (const json::Value& value : interValues->array) {
            if (!value.isObject()) {
                error = "puzzles.json: interaction entry must be an object";
                return false;
            }
            InteractionDef in;
            const std::string base = "puzzles.json.interactions";
            if (!readString(value, "id", in.id, true, error, base) ||
                !readString(value, "scene", in.scene, true, error, base) ||
                !readString(value, "anchor", in.anchor, false, error, base) ||
                !readNumber(value, "radius", in.radius, false, error, base) ||
                !readString(value, "promptKey", in.promptKey, true, error, base)) {
                return false;
            }
            const std::string ctx = base + "[" + in.id + "]";
            if (!interactionIds.insert(in.id).second) {
                error = ctx + ": duplicate interaction id";
                return false;
            }
            if (in.radius <= 0.0f) {
                error = ctx + ": radius must be positive";
                return false;
            }
            // M6：可选数据化世界坐标 position = [x, y, z]（村庄 NPC 等无锚点交互点）。
            if (const json::Value* posv = value.find("position")) {
                if (!posv->isArray() || posv->array.size() != 3 || !posv->array[0].isNumber() ||
                    !posv->array[1].isNumber() || !posv->array[2].isNumber()) {
                    error = ctx + ": 'position' must be [x, y, z] numbers";
                    return false;
                }
                in.position = glm::vec3(static_cast<float>(posv->array[0].number),
                                        static_cast<float>(posv->array[1].number),
                                        static_cast<float>(posv->array[2].number));
                if (!std::isfinite(in.position.x) || !std::isfinite(in.position.y) ||
                    !std::isfinite(in.position.z)) {
                    error = ctx + ": position entries must be finite";
                    return false;
                }
                in.hasPosition = true;
            }
            if (in.anchor.empty() && !in.hasPosition) {
                error = ctx + ": requires 'anchor' or 'position'";
                return false;
            }
            if (const json::Value* off = value.find("offset")) {
                if (!off->isArray() || off->array.size() != 3) {
                    error = ctx + ": 'offset' must be an array of 3 numbers";
                    return false;
                }
                for (int k = 0; k < 3; ++k) {
                    if (!off->array[static_cast<size_t>(k)].isNumber()) {
                        error = ctx + ": 'offset' entries must be numbers";
                        return false;
                    }
                    in.offset[k] = static_cast<float>(off->array[static_cast<size_t>(k)].number);
                }
            }
            SceneScan* scan = nullptr;
            const bool outdoorInteraction = (in.scene == world.outdoorSceneId());
            if (outdoorInteraction) {
                if (!in.hasPosition) {
                    error = ctx + ": outdoor interaction requires 'position' (no glb anchors outdoors)";
                    return false;
                }
                if (!in.anchor.empty()) {
                    error = ctx + ": outdoor interaction cannot use 'anchor' together with 'position'";
                    return false;
                }
                if (std::fabs(in.position.x) > 149.0f || std::fabs(in.position.y) > 149.0f) {
                    error = ctx + ": outdoor position outside ±149m safe bounds";
                    return false;
                }
                if (!in.teleportAnchor.empty()) {
                    error = ctx + ": outdoor interaction cannot use teleportAnchor";
                    return false;
                }
            } else {
                if (!validateScene(in.scene, ctx, scan)) return false;
                if (!in.anchor.empty() && scan->anchors.find(in.anchor) == scan->anchors.end()) {
                    error = ctx + ": anchor '" + in.anchor + "' not found in scene glb";
                    return false;
                }
            }
            if (!readString(value, "requiresPuzzle", in.requiresPuzzle, false, error, ctx) ||
                !readString(value, "requiresFlag", in.requiresFlag, false, error, ctx) ||
                !readString(value, "solvePuzzle", in.solvePuzzle, false, error, ctx) ||
                !readString(value, "grantOrb", in.grantOrb, false, error, ctx) ||
                !readString(value, "diaryKey", in.diaryKey, false, error, ctx) ||
                !readString(value, "dialogueKey", in.dialogueKey, false, error, ctx) ||
                !readString(value, "teleportAnchor", in.teleportAnchor, false, error, ctx) ||
                !readBool(value, "returnToEntry", in.returnToEntry, false, error, ctx)) {
                return false;
            }
            if (const json::Value* toff = value.find("teleportOffset")) {
                if (!toff->isArray() || toff->array.size() != 3) {
                    error = ctx + ": 'teleportOffset' must be an array of 3 numbers";
                    return false;
                }
                for (int k = 0; k < 3; ++k) {
                    if (!toff->array[static_cast<size_t>(k)].isNumber()) {
                        error = ctx + ": 'teleportOffset' entries must be numbers";
                        return false;
                    }
                    in.teleportOffset[k] = static_cast<float>(toff->array[static_cast<size_t>(k)].number);
                }
            }
            if (!in.teleportAnchor.empty() && scan && scan->anchors.find(in.teleportAnchor) == scan->anchors.end()) {
                error = ctx + ": teleportAnchor '" + in.teleportAnchor + "' not found in scene glb";
                return false;
            }
            if (!in.requiresPuzzle.empty() && puzzleIds.find(in.requiresPuzzle) == puzzleIds.end()) {
                error = ctx + ": unknown requiresPuzzle '" + in.requiresPuzzle + "'";
                return false;
            }
            if (!in.solvePuzzle.empty() && puzzleIds.find(in.solvePuzzle) == puzzleIds.end()) {
                error = ctx + ": unknown solvePuzzle '" + in.solvePuzzle + "'";
                return false;
            }
            if (!in.requiresFlag.empty() && knownFlags.find(in.requiresFlag) == knownFlags.end()) {
                error = ctx + ": requiresFlag '" + in.requiresFlag +
                        "' has no source (boss defeatFlag / puzzle or cinematic flag effect)";
                return false;
            }
            if (!in.grantOrb.empty() && !orbKnown(in.grantOrb)) {
                error = ctx + ": unknown orb '" + in.grantOrb + "'";
                return false;
            }
            if (texts) {
                if (!texts->has(in.promptKey)) {
                    error = ctx + ": promptKey '" + in.promptKey + "' not found in texts.json";
                    return false;
                }
                if (!in.diaryKey.empty() && !texts->has(in.diaryKey)) {
                    error = ctx + ": diaryKey '" + in.diaryKey + "' not found in texts.json";
                    return false;
                }
                if (!in.dialogueKey.empty() && !texts->findDialogue(in.dialogueKey)) {
                    error = ctx + ": dialogueKey '" + in.dialogueKey + "' not found in texts.json";
                    return false;
                }
            }
            if (!parseEffects(value, "effects", in.effects, error, ctx) ||
                !validateEffects(in.effects, in.scene, scan, ctx + ".effects")) {
                return false;
            }
            // 交互自身的 flag 效果计入来源（后续交互可依赖）。
            for (const PuzzleEffectDef& fx : in.effects)
                if (fx.op == "flag") knownFlags.insert(fx.target);
            candidate.interactions_.push_back(std::move(in));
        }
    }

    *this = std::move(candidate);
    return true;
}

const PuzzleDef* PuzzleData::findPuzzle(const std::string& id) const
{
    for (const PuzzleDef& p : puzzles_)
        if (p.id == id) return &p;
    return nullptr;
}

const InteractionDef* PuzzleData::findInteraction(const std::string& id) const
{
    for (const InteractionDef& i : interactions_)
        if (i.id == id) return &i;
    return nullptr;
}

} // namespace game
