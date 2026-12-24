#include "game/village_data.h"

#include <algorithm>
#include <cstddef>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "json.h"

namespace game {

namespace {

// 错误信息统一带模块前缀，便于 GameSession 把「清单问题」与运行期日志区分开。
std::string tagged(const std::string& what)
{
    return "village_data: " + what;
}

std::string indexed(const std::string& what, std::size_t i)
{
    return tagged(what + "[" + std::to_string(i) + "]");
}

bool readNumberItem(const json::Value& item, float& out)
{
    if (!item.isNumber() || !std::isfinite(item.number)) return false;
    out = static_cast<float>(item.number);
    return true;
}

bool readName(const json::Value& obj, const char* key, std::string& out, bool required,
              std::string& error, const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!v->isString() || v->string.empty()) {
        error = ctx + ": '" + key + "' must be a non-empty string";
        return false;
    }
    out = v->string;
    return true;
}

bool readFloat(const json::Value& obj, const char* key, float& out, bool required,
               std::string& error, const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    float value = 0.0f;
    if (!readNumberItem(*v, value)) {
        error = ctx + ": '" + key + "' must be a finite number";
        return false;
    }
    out = value;
    return true;
}

bool readVec2(const json::Value& obj, const char* key, glm::vec2& out, bool required,
              std::string& error, const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!v->isArray() || v->array.size() != 2) {
        error = ctx + ": '" + key + "' must be [x, y]";
        return false;
    }
    float xy[2] = {0.0f, 0.0f};
    if (!readNumberItem(v->array[0], xy[0]) || !readNumberItem(v->array[1], xy[1])) {
        error = ctx + ": '" + key + "' items must be finite numbers";
        return false;
    }
    out = glm::vec2(xy[0], xy[1]);
    return true;
}

bool readVec3(const json::Value& obj, const char* key, glm::vec3& out, bool required,
              std::string& error, const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!v->isArray() || v->array.size() != 3) {
        error = ctx + ": '" + key + "' must be [x, y, z]";
        return false;
    }
    float xyz[3] = {0.0f, 0.0f, 0.0f};
    if (!readNumberItem(v->array[0], xyz[0]) || !readNumberItem(v->array[1], xyz[1]) ||
        !readNumberItem(v->array[2], xyz[2])) {
        error = ctx + ": '" + key + "' items must be finite numbers";
        return false;
    }
    out = glm::vec3(xyz[0], xyz[1], xyz[2]);
    return true;
}

bool readFloatArray(const json::Value& obj, const char* key, std::vector<float>& out, bool required,
                    std::string& error, const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!v->isArray()) {
        error = ctx + ": '" + key + "' must be an array";
        return false;
    }
    out.clear();
    for (const json::Value& item : v->array) {
        float value = 0.0f;
        if (!readNumberItem(item, value)) {
            error = ctx + ": '" + key + "' items must be finite numbers";
            return false;
        }
        out.push_back(value);
    }
    return true;
}

bool readNames(const json::Value& obj, const char* key, std::vector<std::string>& out, bool required,
               std::string& error, const std::string& ctx)
{
    const json::Value* v = obj.find(key);
    if (!v) {
        if (required) error = ctx + ": missing '" + key + "'";
        return !required;
    }
    if (!v->isArray()) {
        error = ctx + ": '" + key + "' must be an array";
        return false;
    }
    out.clear();
    for (const json::Value& item : v->array) {
        if (!item.isString() || item.string.empty()) {
            error = ctx + ": '" + key + "' items must be non-empty strings";
            return false;
        }
        out.push_back(item.string);
    }
    return true;
}

// 顶层段落必须存在且是对象；缺失时报错而不是静默跳过，避免半份清单被当成合法数据。
bool findSection(const json::Value& root, const char* key, const json::Value*& out,
                 std::string& error)
{
    const json::Value* v = root.find(key);
    if (!v || !v->isObject()) {
        error = tagged("'" + std::string(key) + "' section must be an object");
        return false;
    }
    out = v;
    return true;
}

// 数组段落必须存在且是数组，调用方按下标逐个解析。
bool findArray(const json::Value& obj, const char* key, const json::Value*& out, std::string& error)
{
    const json::Value* v = obj.find(key);
    if (!v || !v->isArray()) {
        error = tagged(std::string("village.") + key) + " must be an array";
        return false;
    }
    out = v;
    return true;
}

} // namespace

bool VillageAssetData::load(const std::filesystem::path& manifestPath, std::string& error)
{
    error.clear();
    *this = VillageAssetData{};   // 重复加载时不残留上一份清单的条目

    json::Value root;
    if (!json::parseFile(manifestPath, root, error)) {
        error = tagged(error);
        return false;
    }
    if (!root.isObject()) {
        error = tagged("manifest root must be an object");
        return false;
    }

    const json::Value* village = nullptr;
    const json::Value* s1Section = nullptr;
    if (!findSection(root, "village", village, error)) return false;
    if (!findSection(root, "s1", s1Section, error)) return false;

    const std::string vctx = tagged("village");
    if (!readFloat(*village, "interactRadius", interactRadius, false, error, vctx)) return false;

    const json::Value* housesVal = nullptr;
    if (!findArray(*village, "houses", housesVal, error)) return false;
    for (std::size_t i = 0; i < housesVal->array.size(); ++i) {
        const json::Value& hv = housesVal->array[i];
        if (!hv.isObject()) {
            error = indexed("houses", i) + " must be an object";
            return false;
        }
        VillageHouseDef d;
        std::string ctx = indexed("houses", i);
        if (!readName(hv, "id", d.id, true, error, ctx)) return false;
        ctx = tagged("house " + d.id);
        if (!readName(hv, "node", d.node, true, error, ctx)) return false;
        if (!readVec2(hv, "center", d.center, true, error, ctx)) return false;
        if (!readFloat(hv, "yaw", d.yaw, false, error, ctx)) return false;
        houses.push_back(std::move(d));
    }

    const json::Value* npcMap = village->find("npcs");
    if (!npcMap || !npcMap->isObject()) {
        error = tagged("village.npcs") + " must be an object map";
        return false;
    }
    for (const auto& kv : npcMap->object) {   // 按清单出现顺序写入，编号/对话顺序依赖它
        if (!kv.second.isObject()) {
            error = tagged("npc " + kv.first) + " must be an object";
            return false;
        }
        const std::string ctx = tagged("npc " + kv.first);
        const json::Value& nv = kv.second;
        VillageNpcDef d;
        if (!readName(nv, "id", d.id, true, error, ctx)) return false;
        if (!readName(nv, "nameKey", d.nameKey, true, error, ctx)) return false;
        if (!readName(nv, "model", d.model, false, error, ctx)) return false;
        if (!readName(nv, "idleClip", d.idleClip, false, error, ctx)) return false;
        // 旧刚体五部件 NPC 仍要求 partPrefix 与颈 / 肩锚点；蒙皮村民（model 非空）可省略。
        const bool rigid = d.model.empty();
        if (!readName(nv, "partPrefix", d.partPrefix, rigid, error, ctx)) return false;
        if (rigid) {
            if (!readName(nv, "neckAnchor", d.neckAnchor, true, error, ctx)) return false;
            if (!readName(nv, "shoulderLAnchor", d.shoulderLAnchor, true, error, ctx)) return false;
            if (!readName(nv, "shoulderRAnchor", d.shoulderRAnchor, true, error, ctx)) return false;
        } else {
            if (!readName(nv, "neckAnchor", d.neckAnchor, false, error, ctx)) return false;
            if (!readName(nv, "shoulderLAnchor", d.shoulderLAnchor, false, error, ctx)) return false;
            if (!readName(nv, "shoulderRAnchor", d.shoulderRAnchor, false, error, ctx)) return false;
            if (d.idleClip.empty()) d.idleClip = "idle_loop";
        }
        if (!readName(nv, "smileNode", d.smileNode, true, error, ctx)) return false;
        if (!readName(nv, "footAnchor", d.footAnchor, true, error, ctx)) return false;
        if (!readVec3(nv, "foot", d.foot, true, error, ctx)) return false;
        if (!readVec3(nv, "neck", d.neck, rigid, error, ctx)) return false;
        if (!readVec3(nv, "shoulderL", d.shoulderL, rigid, error, ctx)) return false;
        if (!readVec3(nv, "shoulderR", d.shoulderR, rigid, error, ctx)) return false;
        if (!readFloat(nv, "yaw", d.yaw, false, error, ctx)) return false;
        npcs.push_back(std::move(d));
    }

    const json::Value* chestsVal = nullptr;
    if (!findArray(*village, "chests", chestsVal, error)) return false;
    for (std::size_t i = 0; i < chestsVal->array.size(); ++i) {
        const json::Value& cv = chestsVal->array[i];
        if (!cv.isObject()) {
            error = indexed("chests", i) + " must be an object";
            return false;
        }
        VillageChestDef d;
        std::string ctx = indexed("chests", i);
        if (!readName(cv, "id", d.id, true, error, ctx)) return false;
        ctx = tagged("chest " + d.id);
        if (!readName(cv, "baseNode", d.baseNode, true, error, ctx)) return false;
        if (!readName(cv, "lidNode", d.lidNode, true, error, ctx)) return false;
        if (!readName(cv, "shardNode", d.shardNode, true, error, ctx)) return false;
        if (!readName(cv, "anchor", d.anchor, true, error, ctx)) return false;
        if (!readName(cv, "hingeAnchor", d.hingeAnchor, true, error, ctx)) return false;
        if (!readVec3(cv, "base", d.base, true, error, ctx)) return false;
        if (!readVec3(cv, "hinge", d.hinge, true, error, ctx)) return false;
        if (!readVec3(cv, "shardBase", d.shardBase, true, error, ctx)) return false;
        if (!readVec3(cv, "interactPos", d.interactPos, true, error, ctx)) return false;
        // 轴与角度有结构体默认值（铰链绕 +Y 开 1.92rad），清单省略时沿用默认。
        if (!readVec3(cv, "axis", d.axis, false, error, ctx)) return false;
        if (!readFloat(cv, "openAngleRad", d.openAngleRad, false, error, ctx)) return false;
        chests.push_back(std::move(d));
    }

    if (!readNames(*village, "flourBreadNodes", flourBreadNodes, true, error, vctx)) return false;
    if (!readNames(*village, "beaconReliefNodes", beaconReliefNodes, true, error, vctx)) return false;
    // manifest 用 beaconReliefNpcs 存这批 npc id，同时兼容 beaconReliefNpcIds 写法。
    if (village->find("beaconReliefNpcs")) {
        if (!readNames(*village, "beaconReliefNpcs", beaconReliefNpcIds, true, error, vctx)) return false;
    } else if (!readNames(*village, "beaconReliefNpcIds", beaconReliefNpcIds, false, error, vctx)) {
        return false;
    }
    // P4：烽火塔解放后随商队出现的蒙皮羊（可选段落；旧清单没有时为空）。
    if (const json::Value* sheepVal = village->find("beaconReliefSheep")) {
        if (!sheepVal->isArray()) {
            error = tagged("village.beaconReliefSheep") + " must be an array";
            return false;
        }
        for (std::size_t i = 0; i < sheepVal->array.size(); ++i) {
            const json::Value& sv = sheepVal->array[i];
            const std::string sctx = tagged("village.beaconReliefSheep[" + std::to_string(i) + "]");
            if (!sv.isObject()) {
                error = sctx + " must be an object";
                return false;
            }
            VillageSheepDef d;
            if (!readName(sv, "model", d.model, true, error, sctx)) return false;
            if (!readVec3(sv, "position", d.position, true, error, sctx)) return false;
            if (!readFloat(sv, "yaw", d.yaw, false, error, sctx)) return false;
            sheep.push_back(std::move(d));
        }
    }
    // signpostNodes / flagNodes 当前清单没有，留空即视为无该组道具。
    if (!readNames(*village, "signpostNodes", signpostNodes, false, error, vctx)) return false;
    if (!readNames(*village, "flagNodes", flagNodes, false, error, vctx)) return false;

    const json::Value* practiceSection = village->find("practice");
    if (!practiceSection || !practiceSection->isObject()) {
        error = tagged("village.practice") + " must be an object";
        return false;
    }
    {
        const std::string ctx = tagged("practice");
        if (!readName(*practiceSection, "fireAnchor", practice.fireAnchor, true, error, ctx)) return false;
        if (!readName(*practiceSection, "windAnchor", practice.windAnchor, true, error, ctx)) return false;
        if (!readName(*practiceSection, "waterAnchor", practice.waterAnchor, true, error, ctx)) return false;
        // fireNode 为练习靶的静态网格节点（可选）：给出时用于燃烧期间的烧焦着色。
        if (!readName(*practiceSection, "fireNode", practice.fireNode, false, error, ctx)) return false;
        if (!readName(*practiceSection, "bladesNode", practice.bladesNode, true, error, ctx)) return false;
        if (!readName(*practiceSection, "bladesHubAnchor", practice.bladesHubAnchor, true, error, ctx))
            return false;
        if (!readName(*practiceSection, "waterSurfaceNode", practice.waterSurfaceNode, true, error, ctx))
            return false;
        if (!readVec3(*practiceSection, "bladesAxis", practice.bladesAxis, false, error, ctx)) return false;
        if (!readFloat(*practiceSection, "waterRiseMeters", practice.waterRiseMeters, false, error, ctx))
            return false;
    }

    const json::Value* terraceSection = village->find("terraces");
    if (!terraceSection || !terraceSection->isObject()) {
        error = tagged("village.terraces") + " must be an object";
        return false;
    }
    {
        // terraces 用四个平行数组表达同一批台地，任何一处错位都会让水/苗/干苗对不上，故整段严格对齐。
        const std::string ctx = tagged("terraces");
        std::vector<std::string> waterNodes, dryNodes, greenNodes, anchorNodes, baseNodes;
        std::vector<float> lowOffsets;
        if (!readNames(*terraceSection, "waterNodes", waterNodes, true, error, ctx)) return false;
        if (!readNames(*terraceSection, "dryNodes", dryNodes, true, error, ctx)) return false;
        if (!readNames(*terraceSection, "greenNodes", greenNodes, true, error, ctx)) return false;
        if (!readFloatArray(*terraceSection, "waterLowOffsets", lowOffsets, true, error, ctx)) return false;
        // anchorNodes / baseNodes 为可选补充（旧清单没有）：给出时长度必须与其它数组一致。
        if (!readNames(*terraceSection, "anchorNodes", anchorNodes, false, error, ctx)) return false;
        if (!readNames(*terraceSection, "baseNodes", baseNodes, false, error, ctx)) return false;
        const std::size_t count = waterNodes.size();
        if (count < 3 || dryNodes.size() != count || greenNodes.size() != count ||
            lowOffsets.size() != count || (!anchorNodes.empty() && anchorNodes.size() != count) ||
            (!baseNodes.empty() && baseNodes.size() != count)) {
            error = ctx + ": waterNodes/dryNodes/greenNodes/waterLowOffsets must be equal length (>= 3)";
            return false;
        }
        for (std::size_t i = 0; i < count; ++i) {
            VillageTerraceDef d;
            d.waterNode = std::move(waterNodes[i]);
            d.dryNode = std::move(dryNodes[i]);
            d.greenNode = std::move(greenNodes[i]);
            if (i < anchorNodes.size()) d.anchor = std::move(anchorNodes[i]);
            if (i < baseNodes.size()) d.baseNode = std::move(baseNodes[i]);
            d.waterLowOffset = lowOffsets[i];
            terraces.push_back(std::move(d));
        }
    }

    const json::Value* ignitablesVal = nullptr;
    if (!findArray(*village, "ignitablesOutdoor", ignitablesVal, error)) return false;
    for (std::size_t i = 0; i < ignitablesVal->array.size(); ++i) {
        const json::Value& iv = ignitablesVal->array[i];
        if (!iv.isObject()) {
            error = indexed("ignitablesOutdoor", i) + " must be an object";
            return false;
        }
        VillageIgnitableDef d;
        std::string ctx = indexed("ignitablesOutdoor", i);
        if (!readName(iv, "id", d.id, true, error, ctx)) return false;
        ctx = tagged("ignitable " + d.id);
        if (!readName(iv, "type", d.type, true, error, ctx)) return false;
        if (!readName(iv, "node", d.node, true, error, ctx)) return false;
        if (!readVec3(iv, "position", d.position, true, error, ctx)) return false;
        if (!readFloat(iv, "radius", d.radius, false, error, ctx)) return false;
        ignitables.push_back(std::move(d));
    }

    {
        const std::string ctx = tagged("s1");
        if (!readName(*s1Section, "thickVineNode", s1.thickVineNode, true, error, ctx)) return false;
        if (!readName(*s1Section, "thickVineAnchor", s1.thickVineAnchor, true, error, ctx)) return false;
        if (!readName(*s1Section, "thickVineColPart", s1.thickVineColPart, true, error, ctx)) return false;
        if (!readVec3(*s1Section, "chestAlcovePos", s1.chestAlcovePos, false, error, ctx)) return false;
        s1.hasChestAlcove = s1Section->find("chestAlcovePos") != nullptr;
    }

    loaded_ = true;
    return true;
}

bool VillageAssetData::validate(const std::function<bool(const std::string&)>& nodeExists,
                                const std::function<bool(const std::string&)>& anchorExists,
                                std::string& error) const
{
    error.clear();
    if (!loaded_) {
        error = tagged("manifest not loaded");
        return false;
    }
    if (!nodeExists || !anchorExists) {
        error = tagged("node/anchor validators must be bound");
        return false;
    }

    auto need = [](const std::function<bool(const std::string&)>& exists, const std::string& ctx,
                   const std::string& name, std::string& err) {
        // 名字为空只可能来自可选清单（signpost / flag），留空即跳过。
        if (name.empty() || exists(name)) return true;
        err = "village_data: " + ctx + " '" + name + "' missing";
        return false;
    };

    for (const VillageHouseDef& h : houses) {
        if (!need(nodeExists, "house " + h.id + " node", h.node, error)) return false;
    }
    for (const VillageNpcDef& n : npcs) {
        if (!need(nodeExists, "npc " + n.id + " smileNode", n.smileNode, error)) return false;
        if (!need(anchorExists, "npc " + n.id + " footAnchor", n.footAnchor, error)) return false;
        // 蒙皮村民的 glb 在 Gameplay/villagers/ 独立校验，不参与场景 glb 的节点 / 锚点检查。
        if (!n.model.empty()) continue;
        if (!need(nodeExists, "npc " + n.id + " partPrefix", n.partPrefix, error)) return false;
        if (!need(anchorExists, "npc " + n.id + " neckAnchor", n.neckAnchor, error)) return false;
        if (!need(anchorExists, "npc " + n.id + " shoulderLAnchor", n.shoulderLAnchor, error)) return false;
        if (!need(anchorExists, "npc " + n.id + " shoulderRAnchor", n.shoulderRAnchor, error)) return false;
    }
    for (const VillageChestDef& c : chests) {
        if (!need(nodeExists, "chest " + c.id + " baseNode", c.baseNode, error)) return false;
        if (!need(nodeExists, "chest " + c.id + " lidNode", c.lidNode, error)) return false;
        if (!need(nodeExists, "chest " + c.id + " shardNode", c.shardNode, error)) return false;
        if (!need(anchorExists, "chest " + c.id + " anchor", c.anchor, error)) return false;
        if (!need(anchorExists, "chest " + c.id + " hingeAnchor", c.hingeAnchor, error)) return false;
    }
    for (const std::string& node : flourBreadNodes) {
        if (!need(nodeExists, "flourBreadNodes item", node, error)) return false;
    }
    for (const std::string& node : beaconReliefNodes) {
        if (!need(nodeExists, "beaconReliefNodes item", node, error)) return false;
    }
    for (std::size_t i = 0; i < terraces.size(); ++i) {
        const VillageTerraceDef& t = terraces[i];
        const std::string label = "terrace[" + std::to_string(i) + "]";
        if (!need(nodeExists, label + " waterNode", t.waterNode, error)) return false;
        if (!need(nodeExists, label + " dryNode", t.dryNode, error)) return false;
        if (!need(nodeExists, label + " greenNode", t.greenNode, error)) return false;
        if (!need(nodeExists, label + " baseNode", t.baseNode, error)) return false;
        if (!need(anchorExists, label + " anchor", t.anchor, error)) return false;
    }
    if (!need(nodeExists, "practice bladesNode", practice.bladesNode, error)) return false;
    if (!need(nodeExists, "practice fireNode", practice.fireNode, error)) return false;
    if (!need(nodeExists, "practice waterSurfaceNode", practice.waterSurfaceNode, error)) return false;
    if (!need(anchorExists, "practice fireAnchor", practice.fireAnchor, error)) return false;
    if (!need(anchorExists, "practice windAnchor", practice.windAnchor, error)) return false;
    if (!need(anchorExists, "practice waterAnchor", practice.waterAnchor, error)) return false;
    if (!need(anchorExists, "practice bladesHubAnchor", practice.bladesHubAnchor, error)) return false;
    for (const VillageIgnitableDef& ig : ignitables) {
        if (!need(nodeExists, "ignitable " + ig.id + " node", ig.node, error)) return false;
    }
    for (const std::string& node : signpostNodes) {
        if (!need(nodeExists, "signpostNodes item", node, error)) return false;
    }
    for (const std::string& node : flagNodes) {
        if (!need(nodeExists, "flagNodes item", node, error)) return false;
    }
    if (!need(nodeExists, "s1 thickVineNode", s1.thickVineNode, error)) return false;
    if (!need(nodeExists, "s1 thickVineColPart", s1.thickVineColPart, error)) return false;
    if (!need(anchorExists, "s1 thickVineAnchor", s1.thickVineAnchor, error)) return false;
    return true;
}

const VillageChestDef* VillageAssetData::findChest(const std::string& id) const
{
    const auto it = std::find_if(chests.begin(), chests.end(),
                                 [&id](const VillageChestDef& c) { return c.id == id; });
    return it == chests.end() ? nullptr : &*it;
}

const VillageNpcDef* VillageAssetData::findNpc(const std::string& id) const
{
    const auto it = std::find_if(npcs.begin(), npcs.end(),
                                 [&id](const VillageNpcDef& n) { return n.id == id; });
    return it == npcs.end() ? nullptr : &*it;
}

} // namespace game
