#include "game/world.h"

#include "game/json.h"
#include "game/glbscan.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace game {

const std::vector<GameplayPackDef>& gameplayPacks()
{
    static const std::vector<GameplayPackDef> kPacks = {
        {"GP:village_outdoor", "village_outdoor.glb", "outdoor", 0, "GP_VillageOutdoor"},
        {"GP:extra_s1_props", "extra_s1_props.glb", "scene_windmill", 1, "GP_ExtraS1"},
        {"GP:extra_s4_wind", "extra_s4_wind.glb", "scene_wind_outpost", 4, "GP_ExtraS4Wind"},
        {"GP:extra_s5_water", "extra_s5_water.glb", "scene_tide_fort", 5, "GP_ExtraS5Water"},
    };
    return kPacks;
}

std::vector<GameplayPackDef> gameplayPacksForScene(const std::string& sceneId)
{
    std::vector<GameplayPackDef> out;
    for (const GameplayPackDef& p : gameplayPacks())
        if (sceneId == p.scene) out.push_back(p);
    return out;
}

std::filesystem::path gameplayModelDir(const std::filesystem::path& exportDir)
{
    return exportDir.parent_path().parent_path() / "Gameplay";
}

bool scanSceneWithGameplayPacks(const std::filesystem::path& exportDir, const SceneDef& def,
                                GlbStaticInfo& out, std::string& error)
{
    GlbStaticInfo base;
    // 外景（outdoor）没有对应的原生 glb（file 为空），全部静态几何来自 terrain + 独立玩法道具包。
    if (!def.file.empty() &&
        !scanStaticGlb(exportDir / def.file, def.id, def.sceneGroup, glm::vec3(0.0f), base, error))
        return false;
    error.clear();
    for (const GameplayPackDef& gp : gameplayPacksForScene(def.id)) {
        GlbStaticInfo extra;
        const std::filesystem::path gpPath = gameplayModelDir(exportDir) / gp.file;
        std::error_code ec;
        if (!std::filesystem::exists(gpPath, ec)) {
            error = std::string("gameplay pack missing: ") + gp.file;
            return false;
        }
        if (!scanStaticGlb(gpPath, gp.assetId, gp.sceneGroup, glm::vec3(0.0f), extra, error)) return false;
        base.anchors.insert(base.anchors.end(), extra.anchors.begin(), extra.anchors.end());
        base.colMeshes.insert(base.colMeshes.end(), extra.colMeshes.begin(), extra.colMeshes.end());
        base.partNodes.insert(base.partNodes.end(), extra.partNodes.begin(), extra.partNodes.end());
        base.overlayNodes.insert(base.overlayNodes.end(), extra.overlayNodes.begin(), extra.overlayNodes.end());
        base.meshNodes.insert(base.meshNodes.end(), extra.meshNodes.begin(), extra.meshNodes.end());
        base.nodeAssetIds.insert(base.nodeAssetIds.end(), extra.nodeAssetIds.begin(),
                                 extra.nodeAssetIds.end());
        base.blendNodes += extra.blendNodes;
        base.blendOverlayNodes += extra.blendOverlayNodes;
    }
    out = std::move(base);
    return true;
}

namespace {

bool readString(const json::Value& obj, const char* key, std::string& out, bool required,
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
    return true;
}

bool readNumber(const json::Value& obj, const char* key, double& out, bool required, std::string& error,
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
    out = v->number;
    return true;
}

bool readBool(const json::Value& obj, const char* key, bool fallback)
{
    const json::Value* v = obj.find(key);
    return v && v->isBool() ? v->boolean : fallback;
}

bool readStringArray(const json::Value& obj, const char* key, std::vector<std::string>& out,
                     std::string& error, const std::string& ctx)
{
    out.clear();
    const json::Value* v = obj.find(key);
    if (!v) return true;
    if (!v->isArray()) {
        error = ctx + ": '" + key + "' must be an array";
        return false;
    }
    for (const json::Value& item : v->array) {
        if (!item.isString()) {
            error = ctx + ": '" + key + "' items must be strings";
            return false;
        }
        out.push_back(item.string);
    }
    return true;
}

bool readVec3(const json::Value& obj, const char* key, glm::vec3& out, std::string& error,
              const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) return true;
    if (!v->isArray() || v->array.size() != 3 || !v->array[0].isNumber() || !v->array[1].isNumber() ||
        !v->array[2].isNumber()) {
        error = ctx + ": '" + key + "' must be [x, y, z] numbers";
        return false;
    }
    out = glm::vec3(static_cast<float>(v->array[0].number), static_cast<float>(v->array[1].number),
                    static_cast<float>(v->array[2].number));
    return true;
}

} // namespace

bool World::load(const std::filesystem::path& dataDir, std::string& error)
{
    error.clear();
    scenes_.clear();
    parts_.clear();
    sceneIndex_.clear();
    partIndex_.clear();
    actorOverlay_.clear();

    // ---- scenes.json ----
    const std::filesystem::path scenesPath = dataDir / "scenes.json";
    json::Value root;
    if (!json::parseFile(scenesPath, root, error)) return false;
    if (!root.isObject()) {
        error = "scenes.json: root must be an object";
        return false;
    }
    const json::Value* outdoorId = root.find("outdoorScene");
    if (outdoorId && outdoorId->isString() && !outdoorId->string.empty()) outdoorSceneId_ = outdoorId->string;
    const json::Value* scenesValue = root.find("scenes");
    if (!scenesValue || !scenesValue->isArray() || scenesValue->array.empty()) {
        error = "scenes.json: missing non-empty 'scenes' array";
        return false;
    }

    std::unordered_set<std::string> actorIds;
    for (const json::Value& sv : scenesValue->array) {
        if (!sv.isObject()) {
            error = "scenes.json: scene entry must be an object";
            return false;
        }
        SceneDef def;
        if (!readString(sv, "id", def.id, true, error, "scenes.json")) return false;
        const std::string ctx = "scenes.json[" + def.id + "]";
        if (!readString(sv, "name", def.name, true, error, ctx)) return false;
        if (!readString(sv, "kind", def.kind, true, error, ctx)) return false;
        if (def.kind != "outdoor" && def.kind != "indoor") {
            error = ctx + ": kind must be 'outdoor' or 'indoor'";
            return false;
        }
        if (!readString(sv, "file", def.file, false, error, ctx)) return false;
        if (!readString(sv, "element", def.element, false, error, ctx)) return false;
        if (!def.element.empty() && def.element != "wind" && def.element != "water" &&
            def.element != "fire") {
            error = ctx + ": element must be 'wind', 'water', 'fire', or empty";
            return false;
        }
        double group = 0.0;
        if (!readNumber(sv, "sceneGroup", group, true, error, ctx)) return false;
        // 先校验有限性、范围与整数性再转 int，避免极端值转换的未定义行为。
        if (!std::isfinite(group) || group < 0.0 || group > 6.0 || std::floor(group) != group) {
            error = ctx + ": sceneGroup must be an integer in 0..6";
            return false;
        }
        def.sceneGroup = static_cast<int>(group);
        if (!readString(sv, "entryAnchor", def.entryAnchor, false, error, ctx)) return false;
        if (!readString(sv, "exitAnchor", def.exitAnchor, false, error, ctx)) return false;
        double exitRadius = 0.7;
        if (!readNumber(sv, "exitRadius", exitRadius, false, error, ctx)) return false;
        def.exitRadius = static_cast<float>(exitRadius);
        if (const json::Value* kz = sv.find("killZ")) {
            double kzv = 0.0;
            if (!readNumber(sv, "killZ", kzv, false, error, ctx)) return false;
            def.hasKillZ = true;
            def.killZ = static_cast<float>(kzv);
        }
        // 可选：楼板碰撞开口（升降台/浮台穿越楼板）。每项 { col, x:[x0,x1], y:[y0,y1] }。
        if (const json::Value* opv = sv.find("openings")) {
            if (!opv->isArray()) {
                error = ctx + ": openings must be an array";
                return false;
            }
            int oi = 0;
            for (const json::Value& ov : opv->array) {
                const std::string octx = ctx + ".openings[" + std::to_string(oi++) + "]";
                if (!ov.isObject()) {
                    error = octx + ": must be an object";
                    return false;
                }
                ColOpening op;
                if (!readString(ov, "col", op.colNode, true, error, octx)) return false;
                const json::Value* xr = ov.find("x");
                const json::Value* yr = ov.find("y");
                if (!xr || !xr->isArray() || xr->array.size() != 2 || !xr->array[0].isNumber() ||
                    !xr->array[1].isNumber() || !yr || !yr->isArray() || yr->array.size() != 2 ||
                    !yr->array[0].isNumber() || !yr->array[1].isNumber()) {
                    error = octx + ": x / y must each be an array of 2 numbers";
                    return false;
                }
                op.x0 = static_cast<float>(xr->array[0].number);
                op.x1 = static_cast<float>(xr->array[1].number);
                op.y0 = static_cast<float>(yr->array[0].number);
                op.y1 = static_cast<float>(yr->array[1].number);
                if (!(op.x0 < op.x1) || !(op.y0 < op.y1)) {
                    error = octx + ": x0<x1 and y0<y1 required";
                    return false;
                }
                def.openings.push_back(std::move(op));
            }
        }
        // 可选：碰撞补片（视觉存在但 glb COL 缺失的水平支撑面）。每项 { x:[x0,x1], y:[y0,y1], z }。
        if (const json::Value* cpv = sv.find("colPatches")) {
            if (!cpv->isArray()) {
                error = ctx + ": colPatches must be an array";
                return false;
            }
            int pi = 0;
            for (const json::Value& pv : cpv->array) {
                const std::string pctx = ctx + ".colPatches[" + std::to_string(pi++) + "]";
                if (!pv.isObject()) {
                    error = pctx + ": must be an object";
                    return false;
                }
                const json::Value* xr = pv.find("x");
                const json::Value* yr = pv.find("y");
                const json::Value* zv = pv.find("z");
                if (!xr || !xr->isArray() || xr->array.size() != 2 || !xr->array[0].isNumber() ||
                    !xr->array[1].isNumber() || !yr || !yr->isArray() || yr->array.size() != 2 ||
                    !yr->array[0].isNumber() || !yr->array[1].isNumber() || !zv || !zv->isNumber()) {
                    error = pctx + ": x / y must each be an array of 2 numbers and z a number";
                    return false;
                }
                ColPatch cp;
                cp.x0 = static_cast<float>(xr->array[0].number);
                cp.x1 = static_cast<float>(xr->array[1].number);
                cp.y0 = static_cast<float>(yr->array[0].number);
                cp.y1 = static_cast<float>(yr->array[1].number);
                cp.z = static_cast<float>(zv->number);
                if (!std::isfinite(cp.x0) || !std::isfinite(cp.x1) || !std::isfinite(cp.y0) ||
                    !std::isfinite(cp.y1) || !std::isfinite(cp.z) || !(cp.x0 < cp.x1) || !(cp.y0 < cp.y1)) {
                    error = pctx + ": x0<x1, y0<y1 and finite x/y/z required";
                    return false;
                }
                def.colPatches.push_back(cp);
            }
        }
        // 可选：水域危险区（落水触发重生）。每项 { id, type:"water", x:[x0,x1], y:[y0,y1],
        //  z 或 zByTide:[5 个数字], submerge? }。
        if (const json::Value* hzv = sv.find("hazards")) {
            if (!hzv->isArray()) {
                error = ctx + ": hazards must be an array";
                return false;
            }
            int hi = 0;
            for (const json::Value& hv : hzv->array) {
                const std::string hctx = ctx + ".hazards[" + std::to_string(hi++) + "]";
                if (!hv.isObject()) {
                    error = hctx + ": must be an object";
                    return false;
                }
                WaterHazard hz;
                if (!readString(hv, "id", hz.id, true, error, hctx)) return false;
                if (!readString(hv, "type", hz.type, true, error, hctx)) return false;
                if (hz.type != "water") {
                    error = hctx + ": hazard type must be 'water'";
                    return false;
                }
                const json::Value* xr = hv.find("x");
                const json::Value* yr = hv.find("y");
                if (!xr || !xr->isArray() || xr->array.size() != 2 || !xr->array[0].isNumber() ||
                    !xr->array[1].isNumber() || !yr || !yr->isArray() || yr->array.size() != 2 ||
                    !yr->array[0].isNumber() || !yr->array[1].isNumber()) {
                    error = hctx + ": x / y must each be an array of 2 numbers";
                    return false;
                }
                hz.x0 = static_cast<float>(xr->array[0].number);
                hz.x1 = static_cast<float>(xr->array[1].number);
                hz.y0 = static_cast<float>(yr->array[0].number);
                hz.y1 = static_cast<float>(yr->array[1].number);
                if (!std::isfinite(hz.x0) || !std::isfinite(hz.x1) || !std::isfinite(hz.y0) ||
                    !std::isfinite(hz.y1) || !(hz.x0 < hz.x1) || !(hz.y0 < hz.y1)) {
                    error = hctx + ": x0<x1, y0<y1 and finite x/y required";
                    return false;
                }
                const json::Value* zt = hv.find("zByTide");
                const json::Value* zf = hv.find("z");
                if (zt) {
                    if (!zt->isArray() || zt->array.size() != 5) {
                        error = hctx + ": zByTide must be an array of 5 numbers (tide level 0..4)";
                        return false;
                    }
                    hz.byTide = true;
                    for (size_t k = 0; k < 5; ++k) {
                        if (!zt->array[k].isNumber() || !std::isfinite(zt->array[k].number)) {
                            error = hctx + ": zByTide entries must be finite numbers";
                            return false;
                        }
                        hz.zByTide[k] = static_cast<float>(zt->array[k].number);
                    }
                } else if (zf && zf->isNumber() && std::isfinite(zf->number)) {
                    hz.byTide = false;
                    hz.z = static_cast<float>(zf->number);
                } else {
                    error = hctx + ": requires finite z or zByTide[5]";
                    return false;
                }
                double sub = 0.35;
                if (!readNumber(hv, "submerge", sub, false, error, hctx)) return false;
                if (!(sub > 0.0 && sub < 5.0)) {
                    error = hctx + ": submerge must be in (0, 5)";
                    return false;
                }
                hz.submerge = static_cast<float>(sub);
                def.hazards.push_back(std::move(hz));
            }
        }
        // P3：可选环境可燃点 ignitables（场景局部 ID 唯一；位置有限；radius>0；type ∈ tree/wood/hay；
        // spreadTo 引用同场景已定义 ID 且无自引用；outdoor 坐标需在 ±149m 安全边界与合理高度内）。
        if (const json::Value* igv = sv.find("ignitables")) {
            if (!igv->isArray()) {
                error = ctx + ": ignitables must be an array";
                return false;
            }
            std::unordered_set<std::string> igIds;
            int gi = 0;
            for (const json::Value& gv : igv->array) {
                const std::string gctx = ctx + ".ignitables[" + std::to_string(gi++) + "]";
                if (!gv.isObject()) {
                    error = gctx + ": must be an object";
                    return false;
                }
                IgnitableDef ig;
                if (!readString(gv, "id", ig.id, true, error, gctx)) return false;
                if (!igIds.insert(ig.id).second) {
                    error = gctx + ": duplicate ignitable id '" + ig.id + "' in scene";
                    return false;
                }
                if (gv.find("position") == nullptr) {
                    error = gctx + ": missing 'position'";
                    return false;
                }
                if (!readVec3(gv, "position", ig.position, error, gctx)) return false;
                double radius = 1.0;
                if (!readNumber(gv, "radius", radius, true, error, gctx)) return false;
                ig.radius = static_cast<float>(radius);
                if (!std::isfinite(ig.radius) || ig.radius <= 0.0f || ig.radius > 20.0f) {
                    error = gctx + ": radius must be finite in (0, 20]";
                    return false;
                }
                if (!readString(gv, "type", ig.type, true, error, gctx)) return false;
                if (ig.type != "tree" && ig.type != "wood" && ig.type != "hay") {
                    error = gctx + ": type must be tree / wood / hay";
                    return false;
                }
                if (!std::isfinite(ig.position.x) || !std::isfinite(ig.position.y) ||
                    !std::isfinite(ig.position.z)) {
                    error = gctx + ": position must be finite";
                    return false;
                }
                if (def.kind == "outdoor") {
                    if (std::fabs(ig.position.x) > 149.0f || std::fabs(ig.position.y) > 149.0f) {
                        error = gctx + ": outdoor position outside ±149m safe bounds";
                        return false;
                    }
                    if (ig.position.z < -8.0f || ig.position.z > 84.0f) {
                        error = gctx + ": outdoor position z unreasonable vs terrain range [-4,76]";
                        return false;
                    }
                } else if (std::fabs(ig.position.x) > 200.0f || std::fabs(ig.position.y) > 200.0f ||
                           std::fabs(ig.position.z) > 200.0f) {
                    error = gctx + ": indoor local position out of plausible scene bounds (±200m)";
                    return false;
                }
                if (!readStringArray(gv, "spreadTo", ig.spreadTo, error, gctx)) return false;
                for (const std::string& ref : ig.spreadTo) {
                    if (ref == ig.id) {
                        error = gctx + ": spreadTo must not self-reference '" + ig.id + "'";
                        return false;
                    }
                }
                def.ignitables.push_back(std::move(ig));
            }
            // 同场景引用校验（在全部点读入后）。
            for (const IgnitableDef& ig : def.ignitables) {
                for (const std::string& ref : ig.spreadTo) {
                    if (igIds.find(ref) == igIds.end()) {
                        error = ctx + ".ignitables[" + ig.id + "]: spreadTo references unknown id '" +
                                ref + "'";
                        return false;
                    }
                }
            }
        }
        if (!readStringArray(sv, "checkpoints", def.checkpoints, error, ctx)) return false;
        if (!readStringArray(sv, "diaries", def.diaries, error, ctx)) return false;

        const json::Value* actorsValue = sv.find("actors");
        if (actorsValue) {
            if (!actorsValue->isArray()) {
                error = ctx + ": actors must be an array";
                return false;
            }
            for (const json::Value& av : actorsValue->array) {
                if (!av.isObject()) {
                    error = ctx + ": actor must be an object";
                    return false;
                }
                SceneActorDef ad;
                if (!readString(av, "id", ad.id, true, error, ctx + ".actor")) return false;
                const std::string actx = ctx + ".actor[" + ad.id + "]";
                if (!actorIds.insert(ad.id).second) {
                    error = "scenes.json: duplicate actor id: " + ad.id;
                    return false;
                }
                if (!readString(av, "kind", ad.kind, true, error, actx)) return false;
                if (!readString(av, "display", ad.display, false, error, actx)) return false;
                if (!readString(av, "glb", ad.glb, false, error, actx)) return false;
                if (const json::Value* pv = av.find("position")) {
                    if (!pv->isArray() || pv->array.size() != 3 || !pv->array[0].isNumber() ||
                        !pv->array[1].isNumber() || !pv->array[2].isNumber()) {
                        error = actx + ": 'position' must be an array of 3 numbers";
                        return false;
                    }
                    ad.position = glm::vec3(static_cast<float>(pv->array[0].number),
                                           static_cast<float>(pv->array[1].number),
                                           static_cast<float>(pv->array[2].number));
                    if (!std::isfinite(ad.position.x) || !std::isfinite(ad.position.y) ||
                        !std::isfinite(ad.position.z)) {
                        error = actx + ": 'position' entries must be finite";
                        return false;
                    }
                    if (def.isOutdoor() && (std::fabs(ad.position.x) > 149.0f ||
                                            std::fabs(ad.position.y) > 149.0f ||
                                            ad.position.z < -8.0f || ad.position.z > 84.0f)) {
                        error = actx + ": outdoor 'position' out of safe bounds (±149m, z -8..84)";
                        return false;
                    }
                    ad.hasPosition = true;
                }
                if (ad.hasPosition) {
                    if (!readString(av, "anchor", ad.anchor, false, error, actx)) return false;
                } else if (!readString(av, "anchor", ad.anchor, true, error, actx)) {
                    return false;
                }
                if (!readString(av, "role", ad.role, false, error, actx)) return false;
                if (!readString(av, "variantElement", ad.variantElement, false, error, actx)) return false;
                if (!ad.variantElement.empty() && ad.variantElement != "wind" &&
                    ad.variantElement != "water" && ad.variantElement != "fire") {
                    error = actx + ": variantElement must be wind|water|fire";
                    return false;
                }
                if (ad.role.empty()) ad.role = "minion";
                if (ad.role != "minion" && ad.role != "captain" && ad.role != "boss" &&
                    ad.role != "summon") {
                    error = actx + ": role must be minion/captain/boss/summon";
                    return false;
                }
                if (!readStringArray(av, "patrol", ad.patrol, error, actx)) return false;
                def.actors.push_back(std::move(ad));
            }
        }

        const json::Value* doorsValue = sv.find("doors");
        if (doorsValue) {
            if (!doorsValue->isArray()) {
                error = ctx + ": doors must be an array";
                return false;
            }
            for (const json::Value& dv : doorsValue->array) {
                if (!dv.isObject()) {
                    error = ctx + ": door must be an object";
                    return false;
                }
                DoorDef dd;
                if (!readString(dv, "id", dd.id, true, error, ctx + ".door")) return false;
                const std::string dctx = ctx + ".door[" + dd.id + "]";
                if (!readString(dv, "anchor", dd.anchor, true, error, dctx)) return false;
                if (!readString(dv, "to", dd.toScene, true, error, dctx)) return false;
                if (!readString(dv, "toEntry", dd.toEntryAnchor, true, error, dctx)) return false;
                if (!readString(dv, "returnAnchor", dd.returnAnchor, true, error, dctx)) return false;
                if (!readVec3(dv, "returnOffset", dd.returnOffset, error, dctx)) return false;
                double radius = 1.2;
                if (!readNumber(dv, "radius", radius, false, error, dctx)) return false;
                dd.radius = static_cast<float>(radius);
                // A1：可选宝珠门控 requiresOrb（"wind" / "water" / "fire"）。
                if (dv.find("requiresOrb")) {
                    if (!readString(dv, "requiresOrb", dd.requiresOrb, false, error, dctx)) return false;
                    if (!dd.requiresOrb.empty() && dd.requiresOrb != "wind" && dd.requiresOrb != "water" &&
                        dd.requiresOrb != "fire") {
                        error = dctx + ": requiresOrb must be wind / water / fire";
                        return false;
                    }
                }
                def.doors.push_back(std::move(dd));
            }
        }

        // Optional per-scene lighting preset (M1c): indoor scenes lower sun/ambient/fog.
        const json::Value* lighting = sv.find("lighting");
        if (lighting) {
            if (!lighting->isObject()) {
                error = ctx + ": lighting must be an object";
                return false;
            }
            double num = 1.0;
            if (!readNumber(*lighting, "sunScale", num, false, error, ctx + ".lighting")) return false;
            def.env.sunScale = static_cast<float>(num);
            num = 1.0;
            if (!readNumber(*lighting, "skyScale", num, false, error, ctx + ".lighting")) return false;
            def.env.skyScale = static_cast<float>(num);
            num = 1.0;
            if (!readNumber(*lighting, "groundScale", num, false, error, ctx + ".lighting")) return false;
            def.env.groundScale = static_cast<float>(num);
            num = 1.0;
            if (!readNumber(*lighting, "fogScale", num, false, error, ctx + ".lighting")) return false;
            def.env.fogScale = static_cast<float>(num);
            num = 0.00048;
            if (!readNumber(*lighting, "fogDensity", num, false, error, ctx + ".lighting")) return false;
            def.env.fogDensity = static_cast<float>(num);
            if (const json::Value* sh = lighting->find("shadows")) {
                if (!sh->isBool()) {
                    error = ctx + ".lighting: shadows must be a bool";
                    return false;
                }
                def.env.shadows = sh->boolean;
            }
        }

        if (sceneIndex_.count(def.id)) {
            error = "scenes.json: duplicate scene id: " + def.id;
            return false;
        }
        sceneIndex_[def.id] = static_cast<int>(scenes_.size());
        scenes_.push_back(std::move(def));
    }

    if (findScene(outdoorSceneId_) == nullptr) {
        error = "scenes.json: outdoorScene '" + outdoorSceneId_ + "' not found";
        return false;
    }
    if (outdoor()->kind != "outdoor") {
        error = "scenes.json: outdoorScene must have kind 'outdoor'";
        return false;
    }
    for (const SceneDef& def : scenes_) {
        if (def.isOutdoor()) continue;
        if (def.file.empty()) {
            error = "scenes.json: indoor scene '" + def.id + "' missing file";
            return false;
        }
        if (def.entryAnchor.empty() || def.exitAnchor.empty()) {
            error = "scenes.json: indoor scene '" + def.id + "' needs entryAnchor and exitAnchor";
            return false;
        }
    }
    for (const DoorDef& door : outdoor()->doors) {
        const SceneDef* target = findScene(door.toScene);
        if (!target || target->isOutdoor()) {
            error = "scenes.json: door '" + door.id + "' targets unknown indoor scene '" + door.toScene + "'";
            return false;
        }
        if (target->entryAnchor != door.toEntryAnchor) {
            error = "scenes.json: door '" + door.id + "' toEntry does not match target entryAnchor";
            return false;
        }
    }

    // ---- parts.json ----
    const std::filesystem::path partsPath = dataDir / "parts.json";
    json::Value proot;
    if (!json::parseFile(partsPath, proot, error)) return false;
    if (!proot.isObject()) {
        error = "parts.json: root must be an object";
        return false;
    }
    const json::Value* partsValue = proot.find("parts");
    if (!partsValue || !partsValue->isArray()) {
        error = "parts.json: missing 'parts' array";
        return false;
    }
    for (const json::Value& pv : partsValue->array) {
        if (!pv.isObject()) {
            error = "parts.json: part entry must be an object";
            return false;
        }
        PartDef pd;
        if (!readString(pv, "scene", pd.scene, true, error, "parts.json")) return false;
        if (!readString(pv, "node", pd.node, true, error, "parts.json")) return false;
        const std::string pctx = "parts.json[" + pd.node + "]";
        if (!readString(pv, "motion", pd.motion, true, error, pctx)) return false;
        if (pd.motion != "static" && pd.motion != "rotate" && pd.motion != "translate" && pd.motion != "arc") {
            error = pctx + ": motion must be static/rotate/translate/arc";
            return false;
        }
        if (findScene(pd.scene) == nullptr) {
            error = pctx + ": unknown scene '" + pd.scene + "'";
            return false;
        }
        if (!readVec3(pv, "axis", pd.axis, error, pctx)) return false;
        double num = 0.0;
        if (!readNumber(pv, "maxDeg", num, false, error, pctx)) return false;
        pd.maxDeg = static_cast<float>(num);
        num = 0.0;
        if (!readNumber(pv, "maxDist", num, false, error, pctx)) return false;
        pd.maxDist = static_cast<float>(num);
        num = 0.0;
        if (!readNumber(pv, "radius", num, false, error, pctx)) return false;
        pd.radius = static_cast<float>(num);
        num = 0.0;
        if (!readNumber(pv, "fromDeg", num, false, error, pctx)) return false;
        pd.fromDeg = static_cast<float>(num);
        num = 0.0;
        if (!readNumber(pv, "toDeg", num, false, error, pctx)) return false;
        pd.toDeg = static_cast<float>(num);
        if (!readString(pv, "col", pd.col, false, error, pctx)) return false;
        pd.removable = readBool(pv, "removable", false);
        if (pd.node.rfind("PART_", 0) != 0) {
            error = pctx + ": node must start with PART_";
            return false;
        }
        if (partIndex_.count(pd.node)) {
            error = "parts.json: duplicate node: " + pd.node;
            return false;
        }
        partIndex_[pd.node] = static_cast<int>(parts_.size());
        parts_.push_back(std::move(pd));
    }

    return true;
}

const SceneDef* World::findScene(const std::string& id) const
{
    auto it = sceneIndex_.find(id);
    if (it == sceneIndex_.end()) return nullptr;
    return &scenes_[static_cast<size_t>(it->second)];
}

bool waterHazardContains(const SceneDef& def, const glm::vec3& feetPos, int tideLevel)
{
    for (const WaterHazard& h : def.hazards) {
        if (h.type != "water") continue;
        if (feetPos.x < h.x0 || feetPos.x > h.x1 || feetPos.y < h.y0 || feetPos.y > h.y1) continue;
        if (feetPos.z < h.waterZ(tideLevel) - h.submerge) return true;
    }
    return false;
}

const SceneDef* World::outdoor() const
{
    return findScene(outdoorSceneId_);
}

const DoorDef* World::findDoorTo(const std::string& sceneId) const
{
    const SceneDef* out = outdoor();
    if (!out) return nullptr;
    for (const DoorDef& door : out->doors)
        if (door.toScene == sceneId) return &door;
    return nullptr;
}

bool doorOrbGateOpen(const DoorDef& door, bool hasWind, bool hasWater, bool hasFire)
{
    if (door.requiresOrb.empty()) return true;
    if (door.requiresOrb == "wind") return hasWind;
    if (door.requiresOrb == "water") return hasWater;
    if (door.requiresOrb == "fire") return hasFire;
    return false;   // 未知 requiresOrb：保守拒绝（数据校验已拒绝非法值）
}

std::string orbForFortressScene(const std::string& toScene)
{
    if (toScene == "scene_wind_outpost") return "wind";
    if (toScene == "scene_tide_fort") return "water";
    if (toScene == "scene_cinder_ridge") return "fire";
    return std::string();
}

DoorTriggerHit resolveOutdoorDoorTrigger(
    const SceneDef& outdoor, const glm::vec3& pos, const std::string& disarmDoorId, bool hasWind,
    bool hasWater, bool hasFire, const std::function<bool(const DoorDef&, glm::vec3&)>& resolveAnchor)
{
    DoorTriggerHit hit;
    for (const DoorDef& door : outdoor.doors) {
        if (door.id == disarmDoorId) continue;
        glm::vec3 anchor(0.0f);
        if (!resolveAnchor || !resolveAnchor(door, anchor)) continue;
        const float dx = pos.x - anchor.x;
        const float dy = pos.y - anchor.y;
        if (std::sqrt(dx * dx + dy * dy) > door.radius) continue;
        if (std::fabs(pos.z - anchor.z) > 3.5f) continue;
        if (!doorOrbGateOpen(door, hasWind, hasWater, hasFire)) {
            if (!hit.lockedDoor) hit.lockedDoor = &door;
            continue;
        }
        if (!hit.door) hit.door = &door;
    }
    return hit;
}

std::vector<const PartDef*> World::partsForScene(const std::string& sceneId) const
{
    std::vector<const PartDef*> out;
    for (const PartDef& pd : parts_)
        if (pd.scene == sceneId) out.push_back(&pd);
    return out;
}

const PartDef* World::findPart(const std::string& node) const
{
    auto it = partIndex_.find(node);
    return it == partIndex_.end() ? nullptr : &parts_[static_cast<size_t>(it->second)];
}

const SceneActorDef* World::findActor(const std::string& actorId) const
{
    for (const SceneDef& def : scenes_) {
        for (const SceneActorDef& actor : def.actors)
            if (actor.id == actorId) return &actor;
    }
    return nullptr;
}

const SceneDef* World::sceneOfActor(const std::string& actorId) const
{
    for (const SceneDef& def : scenes_) {
        for (const SceneActorDef& actor : def.actors)
            if (actor.id == actorId) return &def;
    }
    return nullptr;
}

void World::setActorOverlay(const std::string& actorId, bool visible)
{
    if (visible)
        actorOverlay_.erase(actorId);
    else
        actorOverlay_[actorId] = false;
}

bool World::actorOverlay(const std::string& actorId) const
{
    auto it = actorOverlay_.find(actorId);
    return it == actorOverlay_.end() ? true : it->second;
}

bool World::validateAnchors(const std::string& sceneId, const std::function<bool(const std::string&)>& exists,
                            std::string& error) const
{
    error.clear();
    const SceneDef* def = findScene(sceneId);
    if (!def) {
        error = "unknown scene: " + sceneId;
        return false;
    }
    std::vector<std::string> required;
    if (def->isOutdoor()) {
        for (const DoorDef& door : def->doors) {
            required.push_back(door.anchor);
            required.push_back(door.returnAnchor);
        }
    } else {
        required.push_back(def->entryAnchor);
        required.push_back(def->exitAnchor);
        required.insert(required.end(), def->checkpoints.begin(), def->checkpoints.end());
        required.insert(required.end(), def->diaries.begin(), def->diaries.end());
        for (const SceneActorDef& actor : def->actors) {
            if (!actor.hasPosition) required.push_back(actor.anchor);
            required.insert(required.end(), actor.patrol.begin(), actor.patrol.end());
        }
    }
    std::string missing;
    for (const std::string& name : required) {
        if (name.empty() || exists(name)) continue;
        if (!missing.empty()) missing += ", ";
        missing += name;
    }
    if (!missing.empty()) {
        error = "scene '" + sceneId + "' missing anchors: " + missing;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// PartStates
// ---------------------------------------------------------------------------
void PartStates::init(const World& world)
{
    values_.clear();
    for (const PartDef& pd : world.parts()) values_[pd.node] = 0.0f;
}

void PartStates::reset()
{
    for (auto& kv : values_) kv.second = 0.0f;
}

float PartStates::value(const std::string& node) const
{
    auto it = values_.find(node);
    return it == values_.end() ? 0.0f : it->second;
}

bool PartStates::setValue(const std::string& node, float v)
{
    auto it = values_.find(node);
    if (it == values_.end()) return false;
    // 进度值统一夹紧到 [0,1]，避免越界值产生异常角度/位移。
    it->second = std::clamp(v, 0.0f, 1.0f);
    return true;
}

bool PartStates::has(const std::string& node) const
{
    return values_.find(node) != values_.end();
}

glm::mat4 PartStates::computeDelta(const PartDef& def, const glm::vec3& pivot, float value)
{
    if (def.motion == "rotate") {
        const float angle = glm::radians(def.maxDeg * value);
        const glm::vec3 axis = glm::length(def.axis) > 1.0e-6f ? glm::normalize(def.axis) : glm::vec3(0, 0, 1);
        const glm::mat4 rot = glm::rotate(glm::mat4(1.0f), angle, axis);
        return glm::translate(glm::mat4(1.0f), pivot) * rot * glm::translate(glm::mat4(1.0f), -pivot);
    }
    if (def.motion == "translate") {
        return glm::translate(glm::mat4(1.0f), def.axis * (def.maxDist * value));
    }
    if (def.motion == "arc") {
        // 约定：圆弧圆心在场景原点 XY（当前唯一 arc 部件 PART_Crate 的轨道圆心恰为 (0,0)，
        // 由资产布局保证；若后续资产圆心不同，需在 PartDef 增加 center 字段）。
        const float a = glm::radians(def.fromDeg + (def.toDeg - def.fromDeg) * value);
        const float a0 = glm::radians(def.fromDeg);
        const glm::vec3 target(def.radius * std::cos(a), def.radius * std::sin(a), 0.0f);
        const glm::vec3 start(def.radius * std::cos(a0), def.radius * std::sin(a0), 0.0f);
        return glm::translate(glm::mat4(1.0f), target - start);
    }
    return glm::mat4(1.0f);
}

// ---------------------------------------------------------------------------
// FadeController
// ---------------------------------------------------------------------------
void FadeController::begin(const TransitionRequest& request)
{
    request_ = request;
    phase_ = Phase::Out;
    timer_ = 0.0f;
    alpha_ = 0.0f;
}

void FadeController::reset()
{
    phase_ = Phase::Idle;
    timer_ = 0.0f;
    alpha_ = 0.0f;
    request_ = TransitionRequest{};
}

bool FadeController::advance(float dt)
{
    if (phase_ == Phase::Idle) return false;
    if (dt < 0.0f) dt = 0.0f;
    timer_ += dt;
    bool switched = false;
    if (phase_ == Phase::Out) {
        alpha_ = std::min(timer_ / kDuration, 1.0f);
        if (timer_ >= kDuration) {
            phase_ = Phase::In;
            timer_ = 0.0f;
            alpha_ = 1.0f;
            switched = true;
        }
    } else {
        alpha_ = 1.0f - std::min(timer_ / kDuration, 1.0f);
        if (timer_ >= kDuration) {
            phase_ = Phase::Idle;
            timer_ = 0.0f;
            alpha_ = 0.0f;
        }
    }
    return switched;
}

// ---------------------------------------------------------------------------
// OverlayState (M1c per-node / per-prefix OVERLAY_* opacity)
// ---------------------------------------------------------------------------
void OverlayState::clear()
{
    exact_.clear();
    prefixes_.clear();
}

void OverlayState::setHidden(const std::string& node, bool hidden)
{
    setAlpha(node, hidden ? 0.0f : 1.0f);
}

void OverlayState::setAlpha(const std::string& node, float alpha)
{
    exact_[node] = std::clamp(alpha, 0.0f, 1.0f);
}

void OverlayState::setGroupHidden(const std::string& prefix, bool hidden)
{
    setGroupAlpha(prefix, hidden ? 0.0f : 1.0f);
}

void OverlayState::setGroupAlpha(const std::string& prefix, float alpha)
{
    prefixes_[prefix] = std::clamp(alpha, 0.0f, 1.0f);
}

float OverlayState::alphaFor(const std::string& node) const
{
    auto exact = exact_.find(node);
    if (exact != exact_.end()) return exact->second;
    float best = 1.0f;
    size_t bestLen = 0;
    for (const auto& kv : prefixes_) {
        if (kv.first.size() < bestLen) continue;
        if (node.rfind(kv.first, 0) == 0 && kv.first.size() >= bestLen) {
            bestLen = kv.first.size();
            best = kv.second;
        }
    }
    return best;
}

void OverlayState::apply(const std::vector<std::string>& overlayNodes, std::vector<float>& out) const
{
    out.resize(overlayNodes.size());
    for (size_t i = 0; i < overlayNodes.size(); ++i) out[i] = alphaFor(overlayNodes[i]);
}

} // namespace game
