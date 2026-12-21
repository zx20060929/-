#include "game/session.h"

#include "game/glbscan.h"
#include "game/hud.h"

#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "scene.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>
#include <vector>

namespace game {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kYawNorth = kPi;   // PlayerState yaw: 0 = facing -Y (south), pi = +Y (north)
constexpr float kYawSouth = 0.0f;
constexpr float kKillPlaneZ = -25.0f;
constexpr float kCheckpointRadius = 1.5f;

glm::vec2 horizontal2(const glm::vec3& a, const glm::vec3& b)
{
    return glm::vec2(a.x - b.x, a.y - b.y);
}

// 元素发光颜色（线性空间近似，HDR 加法精灵用）：风 #2E9C8B / 水 #3B7FC4 / 火 #D9742B。
glm::vec3 elementGlowColor(Element e)
{
    switch (e) {
        case Element::Wind: return glm::vec3(0.18f, 0.61f, 0.55f) * 1.8f;
        case Element::Water: return glm::vec3(0.23f, 0.50f, 0.77f) * 1.8f;
        case Element::Fire: return glm::vec3(0.85f, 0.45f, 0.17f) * 2.0f;
    }
    return glm::vec3(1.0f);
}

// 烽火塔封印/火焰参考色 #D9742B（线性 RGB：与 main.cpp kAssets beacon sealColor 一致）。
glm::vec3 linearFireColor()
{
    return glm::vec3(0.694f, 0.175f, 0.024f);
}

// 暖黄灯（AshGuard 解放后的灯芯 / 塔顶灯座）。
glm::vec3 warmLampColor()
{
    return glm::vec3(1.0f, 0.72f, 0.32f);
}

} // namespace

bool GameSession::init(const std::filesystem::path& assetRoot, const std::filesystem::path& savePath,
                       bool startNew, bool hasSpawn, float spawnX, float spawnY, std::string& error)
{
    error.clear();
    assetRoot_ = assetRoot;
    exportDir_ = assetRoot / L"资源" / L"模型" / L"ThreeTowers" / L"export";
    const std::filesystem::path terrainMeta =
        assetRoot / L"资源" / L"模型" / L"ThreeTowers" / L"terrain" / L"terrain_meta.json";
    const std::filesystem::path dataDir = assetRoot / L"资源" / L"玩法数据";
    savePathFs_ = savePath;

    if (!terrain_.load(terrainMeta, error)) return false;
    if (!world_.load(dataDir, error)) return false;
    if (!magicData_.load(dataDir, error)) return false;
    if (!combatData_.load(dataDir, magicData_, error)) return false;
    if (!texts_.load(dataDir, error)) return false;
    if (!puzzleData_.load(dataDir, exportDir_, world_, combatData_, magicData_, &texts_, error)) return false;
    maxHpHalf_ = combatData_.player().maxHpHalf;
    parts_.init(world_);
    save_ = defaultSave();
    saveNotice_.clear();
    saveToast_ = 0.0f;

    glm::vec3 village(0.0f, 0.0f, 0.0f);
    if (const Landmark* lm = terrain_.findLandmark("village")) {
        village = glm::vec3(lm->x, lm->y, terrain_.heightAt(lm->x, lm->y));
    } else {
        village = glm::vec3(0.0f, 0.0f, terrain_.heightAt(0.0f, 0.0f));
    }

    if (!player_.init(terrain_, village, error)) return false;

    initialScene_ = world_.outdoorSceneId();
    initialAnchor_.clear();
    initialSpawn_ = village;
    initialYaw_ = 0.0f;
    initialIndoor_ = false;

    if (!startNew && !hasSpawn) {
        SaveData loaded;
        std::string serr;
        const SaveLoadResult res = loadSave(savePathFs_, loaded, serr);
        if (res == SaveLoadResult::Ok) {
            const SceneDef* sd = world_.findScene(loaded.currentScene);
            if (!sd) {
                setSaveNotice("存档场景无效，已回退新游戏：" + loaded.currentScene);
            } else if (sd->isOutdoor()) {
                save_ = loaded;
                save_.currentScene = sd->id;
                save_.checkpointId.clear();
                initialScene_ = sd->id;
                initialSpawn_ = village;
                initialIndoor_ = false;
                setSaveNotice("已读取存档 · 户外");
            } else {
                std::string cp = loaded.checkpointId;
                bool cpOk = (cp == sd->entryAnchor);
                if (!cpOk) {
                    for (const std::string& c : sd->checkpoints)
                        if (c == cp) { cpOk = true; break; }
                }
                if (!cpOk) cp = sd->entryAnchor;
                save_ = loaded;
                save_.currentScene = sd->id;
                save_.checkpointId = cp;
                initialScene_ = sd->id;
                initialAnchor_ = cp;
                initialIndoor_ = true;
                setSaveNotice("已读取存档 · " + sd->name);
            }
        } else if (res == SaveLoadResult::Invalid) {
            save_ = defaultSave();
            setSaveNotice("存档损坏，已回退新游戏：" + serr);
        }
    }

    if (hasSpawn) {
        const float x = spawnX;
        const float y = spawnY;
        initialScene_ = world_.outdoorSceneId();
        initialAnchor_.clear();
        initialSpawn_ = glm::vec3(x, y, terrain_.heightAt(x, y));
        initialYaw_ = 0.0f;
        initialIndoor_ = false;
    }

    hpHalf_ = save_.hpHalf;
    if (hpHalf_ < 1) hpHalf_ = maxHpHalf_;
    if (hpHalf_ > maxHpHalf_) hpHalf_ = maxHpHalf_;
    // 潮闸堡水位（S5）：init 即从存档恢复（headless 自检不走 bind / applySceneSwitch）。
    tideLevel_ = std::clamp(save_.tideLevel, 0, 4);

    // B1 修复：--new / --spawn 立即原子覆盖旧存档。否则玩家在户外直接退出（不进门、不踩
    // checkpoint）时旧存档仍在，下次普通启动会读回旧进度，"新游戏"失效。
    if (startNew || hasSpawn) {
        save_ = defaultSave();
        save_.currentScene = world_.outdoorSceneId();
        save_.hpHalf = hpHalf_;
        std::string werr;
        if (!writeSaveAtomic(savePathFs_, save_, werr)) setSaveNotice("存档写入失败：" + werr);
    }
    applyOrbCleanState();
    return true;
}

bool GameSession::bind(Scene& scene, SceneRenderer& renderer, int charSkinIndex, std::string& error)
{
    error.clear();
    scene_ = &scene;
    renderer_ = &renderer;
    charSkin_ = charSkinIndex;
    if (charSkin_ < 0 || charSkin_ >= static_cast<int>(scene_->skins.size())) {
        error = "game session bind: character skin not loaded";
        return false;
    }
    scene_->skins[charSkin_].sceneGroup = -1;   // player is visible in every scene group
    scene_->skins[charSkin_].visible = true;

    // Startup reference check for outdoor doors / gates (indoor scenes validate when lazily loaded).
    std::string verr;
    if (!world_.validateAnchors(world_.outdoorSceneId(),
                                [&](const std::string& name) { return scene_->findAnchor(0, name) != nullptr; },
                                verr)) {
        error = "outdoor " + verr;
        return false;
    }

    loadedScenes_.clear();
    loadedScenes_[world_.outdoorSceneId()] = true;
    actorSkins_.clear();
    partPivots_.clear();
    partPoses_.clear();

    TransitionRequest request;
    if (initialIndoor_) {
        if (!ensureSceneLoaded(initialScene_, error)) return false;
        glm::vec3 pos;
        if (!anchorPosition(initialScene_, initialAnchor_, pos)) {
            const SceneDef* def = world_.findScene(initialScene_);
            if (!def || !anchorPosition(initialScene_, def->entryAnchor, pos)) {
                error = "initial checkpoint anchor missing: " + initialAnchor_;
                return false;
            }
            initialAnchor_ = def->entryAnchor;
        }
        request.sceneId = initialScene_;
        request.anchorName = initialAnchor_;
        request.spawn = pos;
        request.yaw = kYawNorth;
        request.indoor = true;
    } else {
        request.sceneId = world_.outdoorSceneId();
        request.anchorName.clear();
        request.spawn = initialSpawn_;
        request.yaw = initialYaw_;
        request.indoor = false;
    }

    std::string serr;
    if (!applySceneSwitch(request, false, serr)) {
        error = serr;
        return false;
    }
    fade_.reset();
    transitionCooldown_ = 0.8f;
    combat_.debugSetHp(hpHalf_);   // 读档血量同步到战斗运行时
    return true;
}

bool GameSession::anchorPosition(const std::string& sceneId, const std::string& anchorName,
                                 glm::vec3& out) const
{
    const SceneDef* def = world_.findScene(sceneId);
    if (!def || !scene_) return false;
    const Anchor* a = scene_->findAnchor(def->sceneGroup, anchorName);
    if (!a) return false;
    out = a->world;
    return true;
}

void GameSession::collectPartPivots(int group)
{
    if (!scene_) return;
    for (const DrawItem& it : scene_->items) {
        if (it.isPart && it.sceneGroup == group && !it.nodeName.empty())
            partPivots_[it.nodeName] = it.pivot;
    }
}

void GameSession::spawnActorsForScene(const SceneDef& def)
{
    if (!scene_ || !renderer_) return;
    for (const SceneActorDef& actor : def.actors) {
        if (actor.glb.empty()) continue;
        const Anchor* anchor = scene_->findAnchor(def.sceneGroup, actor.anchor);
        if (!anchor) {
            std::fprintf(stderr, "[game] actor %s: spawn anchor %s missing\n", actor.id.c_str(),
                         actor.anchor.c_str());
            continue;
        }
        const std::filesystem::path p = exportDir_ / actor.glb;
        std::string lerr;
        if (actor.kind == "Shade") {
            // Shade 是静态三变体 glb（无骨骼 / 无 clip）：一次 loadGlb 加载三个变体节点，
            // 由 applyFrameState 的 ItemVisual 只显示当前堡垒元素对应的那个变体。
            const std::string assetId = "actor_" + actor.id;
            if (!renderer_->loadGlb(*scene_, assetId, actor.display, narrowPathAcp(p), anchor->world,
                                    glm::vec3(1.0f), def.sceneGroup, lerr)) {
                std::fprintf(stderr, "[game] shade %s: load failed: %s\n", actor.id.c_str(), lerr.c_str());
            }
            continue;
        }
        const int idx = renderer_->loadSkinned(*scene_, "actor_" + actor.id, narrowPathAcp(p), anchor->world, false,
                                               lerr);
        if (idx < 0) {
            std::fprintf(stderr, "[game] actor %s: load failed: %s\n", actor.id.c_str(), lerr.c_str());
            continue;
        }
        SkinnedInstance& in = scene_->skins[idx];
        in.sceneGroup = def.sceneGroup;
        in.visible = true;
        in.overlayVisible = world_.actorOverlay(actor.id);
        in.place = anchor->world;
        in.yaw = 0.0f;
        SceneRenderer::play(in, "Idle_loop", true);
        in.playing = true;
        in.finished = false;
        renderer_->poseSkinned(in);
        actorSkins_[actor.id] = idx;
    }
}

bool GameSession::ensureSceneLoaded(const std::string& sceneId, std::string& error)
{
    error.clear();
    if (loadedScenes_.find(sceneId) != loadedScenes_.end()) return true;
    const SceneDef* def = world_.findScene(sceneId);
    if (!def || def->isOutdoor()) {
        error = "cannot load scene: " + sceneId;
        return false;
    }
    // B4 修复：加载失败进入重试冷却，避免玩家停在门触发半径内时每帧重复 loadGlb。
    auto fit = sceneLoadFailures_.find(sceneId);
    if (fit != sceneLoadFailures_.end() && fit->second > 0.0f) {
        error = "scene load recently failed, retry later: " + sceneId;
        return false;
    }
    const std::filesystem::path glb = exportDir_ / def->file;

    // B4 修复：先用无 GL 扫描做锚点预校验，校验失败不触碰 Scene（loadGlb 只追加不卸载，
    // 先 load 后校验会把同一场景的 items/anchors/COL/GPU 缓冲重复追加）。
    GlbStaticInfo scan;
    std::string serr;
    if (!scanStaticGlb(glb, def->id, def->sceneGroup, glm::vec3(0.0f), scan, serr)) {
        sceneLoadFailures_[sceneId] = 5.0f;
        error = "scan " + def->file + " failed: " + serr;
        return false;
    }
    std::unordered_set<std::string> anchorNames;
    anchorNames.reserve(scan.anchors.size());
    for (const GlbAnchorInfo& a : scan.anchors) anchorNames.insert(a.name);
    std::string verr;
    if (!world_.validateAnchors(def->id,
                                [&](const std::string& name) {
                                    return anchorNames.find(name) != anchorNames.end();
                                },
                                verr)) {
        sceneLoadFailures_[sceneId] = 5.0f;
        error = "scene data mismatch: " + verr;
        return false;
    }

    std::string lerr;
    if (!renderer_->loadGlb(*scene_, def->id, def->name, narrowPathAcp(glb), glm::vec3(0.0f), glm::vec3(0.0f),
                            def->sceneGroup, lerr)) {
        sceneLoadFailures_[sceneId] = 5.0f;
        error = "load " + def->file + " failed: " + lerr;
        return false;
    }
    collectPartPivots(def->sceneGroup);
    spawnActorsForScene(*def);
    loadedScenes_[def->id] = true;
    sceneLoadFailures_.erase(def->id);
    return true;
}

void GameSession::refreshPartPoses()
{
    partPoses_.clear();
    const SceneDef* def = world_.findScene(activeScene_);
    if (!def || def->isOutdoor()) return;
    for (const PartDef* pd : world_.partsForScene(activeScene_)) {
        float v = parts_.value(pd->node);
        if (reverseParts_.find(pd->node) != reverseParts_.end()) v = -v;
        glm::vec3 pivot(0.0f);
        auto pit = partPivots_.find(pd->node);
        if (pit != partPivots_.end()) pivot = pit->second;
        const glm::mat4 delta = PartStates::computeDelta(*pd, pivot, v);
        if (std::fabs(v) > 1.0e-6f) partPoses_.push_back(PartPose{pd->node, delta});
        if (!pd->col.empty()) collision_.setPartDelta(pd->node, delta);
    }
}

bool GameSession::applySceneSwitch(const TransitionRequest& request, bool autosave, std::string& error)
{
    error.clear();
    if (!scene_ || !renderer_ || charSkin_ < 0 || charSkin_ >= static_cast<int>(scene_->skins.size())) {
        error = "scene switch: session not bound";
        return false;
    }

    const SceneDef* def = world_.findScene(request.sceneId);
    if (!def) {
        error = "scene switch: unknown scene " + request.sceneId;
        return false;
    }
    const bool indoor = !def->isOutdoor();
    if (indoor && loadedScenes_.find(def->id) == loadedScenes_.end()) {
        if (!ensureSceneLoaded(def->id, error)) return false;
    }

    activeScene_ = def->id;
    activeSceneGroup_ = def->sceneGroup;

    collision_.clear();
    collision_.build(scene_->colMeshes, activeSceneGroup_, def->openings, def->colPatches);
    // PT-04：切场景后先锁住移动（直到松开方向键），并记录刚用过的门/出口触发锁存。
    moveGate_.lock();
    disarmDoorId_.clear();
    disarmExit_ = false;
    // 反向部件表须在首次 refreshPartPoses 之前建好，否则反向齿轮首帧方向错误。
    reverseParts_.clear();
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_) continue;
        for (const LinkedPartDef& lp : p.linkedParts) {
            if (lp.reverse) reverseParts_[lp.node] = true;
        }
    }
    refreshPartPoses();
    overlays_.clear();
    hiddenParts_.clear();
    partTweens_.clear();
    pendingColDisable_.clear();
    for (bool& shown : ashLampToastShown_) shown = false;

    if (indoor) {
        // B4 修复：入口锚点在场景加载后解析（外景进门时场景可能尚未加载，spawn 只是占位）。
        glm::vec3 spawn = request.spawn;
        if (!request.anchorName.empty()) {
            glm::vec3 anchored;
            if (anchorPosition(def->id, request.anchorName, anchored)) spawn = anchored;
        }
        player_.setCollision(&collision_, true);
        float groundZ = spawn.z;
        float supZ = groundZ;
        glm::vec3 supN(0.0f, 0.0f, 1.0f);
        if (collision_.groundAt(spawn.x, spawn.y, spawn.z - 1.2f,
                                spawn.z + 1.2f, supZ, supN)) {
            groundZ = supZ;
        }
        player_.resetAt(glm::vec3(spawn.x, spawn.y, groundZ), groundZ, request.yaw);
        checkpointId_ = request.anchorName;
        save_.currentScene = activeScene_;
        save_.checkpointId = checkpointId_;
    } else {
        player_.setCollision(&collision_, false);
        const float x = request.spawn.x;
        const float y = request.spawn.y;
        const float z = terrain_.heightAt(x, y);
        player_.resetAt(glm::vec3(x, y, z), z, request.yaw);
        checkpointId_.clear();
        save_.currentScene = activeScene_;
        save_.checkpointId.clear();
        // PT-04：若返回点恰好仍在某扇门的触发半径内（或很近），必须先离开该门才能再次进入，
        // 避免按住同一个键在外景/室内之间往返循环。
        for (const DoorDef& door : def->doors) {
            const Anchor* da = scene_->findAnchor(def->sceneGroup, door.anchor);
            if (!da) continue;
            if (glm::length(horizontal2(player_.state().pos, da->world)) <= door.radius + 0.6f) {
                disarmDoorId_ = door.id;
                break;
            }
        }
    }
    if (indoor) {
        // PT-04：室内出口触发通常紧邻出生点（如 S1 入口 (0,-8) 与出口 (0,-8.9)）。
        // 刚进入时先锁存出口，等玩家离开触发圈（前进/侧移）后恢复，防止冷却期内被整段跨过。
        const Anchor* ea = scene_->findAnchor(def->sceneGroup, def->exitAnchor);
        if (ea && glm::length(horizontal2(player_.state().pos, ea->world)) <= def->exitRadius + 0.45f)
            disarmExit_ = true;
    }
    save_.hpHalf = hpHalf_;
    applyOrbCleanState();

    // B2 修复：首次进入外景也按出生朝向初始化相机，不再由 hadSceneSwitch_ 门控，
    // 否则初始相机在角色正面、而切场景返回后在背面，行为不一致。
    camYaw_ = std::atan2(std::cos(request.yaw), -std::sin(request.yaw));
    camPitch_ = 0.28f;
    cameraInit_ = false;
    accumulator_ = 0.0f;

    if (autosave) {
        std::string werr;
        if (writeSaveAtomic(savePathFs_, save_, werr)) {
            showToast(indoor ? "检查点已保存" : "已保存", 2.2f, 1);
            setSaveNotice("");
        } else {
            setSaveNotice("存档写入失败：" + werr);
        }
    }
    transitionCooldown_ = 0.8f;

    // Position the character skinned instance immediately (safe: indices, no stored references).
    SkinnedInstance& ps = scene_->skins[charSkin_];
    ps.place = player_.state().pos;
    ps.yaw = player_.state().yaw;
    renderer_->poseSkinned(ps);
    resetPartPulses();
    vfxParticles_.clear();
    actorHitFlash_.clear();
    clearNodeStyles();
    syncCombatScene(*def);
    // M3 谜题：载入已解集合 + 幂等重放已解谜题效果（门保持开启 / OVERLAY 保持隐藏）。
    // counter 谜题（S5 水位）以存档 tideLevel 作为计数初值恢复。
    std::unordered_map<std::string, int> counterInit;
    for (const PuzzleDef& p : puzzleData_.puzzles())
        if (p.drivesTide && p.scene == activeScene_) counterInit[p.id] = save_.tideLevel;
    puzzles_.load(puzzleData_, save_.solvedPuzzles, counterInit.empty() ? nullptr : &counterInit);
    tideLevel_ = std::clamp(save_.tideLevel, 0, 4);
    puzzles_.restoreScene(activeScene_);
    applyPuzzleEffects(true);
    syncLinkedParts();
    syncTideLevel();
    syncSceneVisualState();
    // M3 E 交互点：解析当前场景交互锚点（含可选 offset）。
    sceneInteractions_.clear();
    for (const InteractionDef& in : puzzleData_.interactions()) {
        if (in.scene != activeScene_) continue;
        glm::vec3 ipos(0.0f);
        if (!anchorPosition(activeScene_, in.anchor, ipos)) continue;
        ipos += in.offset;
        sceneInteractions_.push_back(ActiveInteraction{&in, ipos});
    }
    promptText_.clear();
    diaryOpen_ = false;
    diaryKey_.clear();
    updateActiveActors(0.0f);
    return true;
}

void GameSession::beginTransition(const std::string& sceneId, const std::string& anchorName,
                                  glm::vec3 spawn, float yaw, bool indoor)
{
    TransitionRequest req;
    req.sceneId = sceneId;
    req.anchorName = anchorName;
    req.spawn = spawn;
    req.yaw = yaw;
    req.indoor = indoor;
    fade_.begin(req);
    input_.consumeEdges();   // 丢弃切换前的输入边沿
}

void GameSession::triggerRespawn(const std::string& toastText)
{
    moveGate_.lock();   // PT-05：重生后先松开方向键，避免按住 W 连续掉进同一个水池
    hpHalf_ = maxHpHalf_;
    save_.hpHalf = hpHalf_;
    resetPartPulses();
    vfxParticles_.clear();
    actorHitFlash_.clear();
    clearNodeStyles();
        combat_.resetAfterRespawn(combatData_, magicData_);
        ai_.resetAfterRespawn();
        boss_.resetAfterRespawn();
        if (boss_.configured() && boss_.actorIndex() >= 0) {
            // 已击败保持休眠隐藏；未击败回到 Dormant，立即恢复无敌（resetAfterRespawn 会清掉该标志，
            // 而 boss_.tick 要到下一固定步才重新设置，中间存在一帧可被击杀的窗口）。
            const bool defeated = boss_.defeated();
            if (defeated) combat_.actors().setDormant(boss_.actorIndex(), true);
            combat_.actors().setInvulnerable(boss_.actorIndex(), !defeated);
        }
    // 先清补间再应用谜题复位 / 已解恢复，避免半途补间残留覆盖恢复值。
    partTweens_.clear();
    pendingColDisable_.clear();
    for (bool& shown : ashLampToastShown_) shown = false;
    puzzles_.resetUnsolved(save_.solvedPuzzles);
    applyPuzzleEffects(true);
    syncTideLevel();   // 未解水位谜题复位到 counterMin（并写档），浮桥/水面同步回落
    syncSceneVisualState();
    // 当前场景敌人动画复位为待机（逻辑侧敌人已由 resetAfterRespawn 恢复）。
    const SceneDef* cur = world_.findScene(activeScene_);
    if (cur && scene_) {
        for (const SceneActorDef& actor : cur->actors) {
            auto it = actorSkins_.find(actor.id);
            if (it == actorSkins_.end()) continue;
            SkinnedInstance& in = scene_->skins[it->second];
            in.visible = true;
            SceneRenderer::play(in, "Idle_loop", true);
            actorAnimMode_[actor.id] = 0;
        }
    }
    const SceneDef* def = world_.findScene(activeScene_);
    if (def && !def->isOutdoor()) {
        std::string anchor = checkpointId_.empty() ? def->entryAnchor : checkpointId_;
        glm::vec3 spawn(0.0f);
        bool ok = anchorPosition(activeScene_, anchor, spawn);
        if (!ok) {
            anchor = def->entryAnchor;
            ok = anchorPosition(activeScene_, anchor, spawn);
        }
        if (!ok) spawn = glm::vec3(0.0f, 0.0f, 0.0f);
        beginTransition(activeScene_, anchor, spawn, kYawNorth, true);
    } else {
        glm::vec3 spawn(0.0f, 0.0f, terrain_.heightAt(0.0f, 0.0f));
        if (const Landmark* lm = terrain_.findLandmark("village"))
            spawn = glm::vec3(lm->x, lm->y, terrain_.heightAt(lm->x, lm->y));
        beginTransition(world_.outdoorSceneId(), std::string(), spawn, kYawSouth, false);
    }
    saveToastText_.clear();
    showToast(toastText.empty() ? std::string("倒下了 · 回到最近检查点") : toastText, 2.5f, 2);
}

void GameSession::handleWorldTriggers()
{
    if (!scene_) return;
    const SceneDef* def = world_.findScene(activeScene_);
    if (!def) return;
    const glm::vec3& pos = player_.state().pos;

    // ---- PT-04：先更新触发锁存（即使处于渐黑/冷却，也要能凭"离开触发圈"重新武装） ----
    if (def->isOutdoor()) {
        if (!disarmDoorId_.empty()) {
            for (const DoorDef& door : def->doors) {
                if (door.id != disarmDoorId_) continue;
                const Anchor* a = scene_->findAnchor(def->sceneGroup, door.anchor);
                if (!a || glm::length(horizontal2(pos, a->world)) > door.radius + 0.6f) disarmDoorId_.clear();
                break;
            }
        }
    } else if (disarmExit_ && !def->exitAnchor.empty()) {
        const Anchor* ea = scene_->findAnchor(def->sceneGroup, def->exitAnchor);
        if (!ea || glm::length(horizontal2(pos, ea->world)) > def->exitRadius + 0.45f) disarmExit_ = false;
    }

    if (transitionCooldown_ > 0.0f || fade_.active() || cinematic_.active()) return;

    if (def->isOutdoor()) {
        for (const DoorDef& door : def->doors) {
            if (door.id == disarmDoorId_) continue;
            const Anchor* a = scene_->findAnchor(def->sceneGroup, door.anchor);
            if (!a) continue;
            const float dist = glm::length(horizontal2(pos, a->world));
            if (dist > door.radius || std::fabs(pos.z - a->world.z) > 3.5f) continue;
            const SceneDef* target = world_.findScene(door.toScene);
            if (!target) continue;
            // B4 修复：首次加载推迟到渐黑中点（applySceneSwitch 内 ensureSceneLoaded），
            // 用渐黑遮盖 glb/蒙皮/GPU 上传卡顿；入口锚点由 applySceneSwitch 在加载后解析。
            beginTransition(target->id, door.toEntryAnchor, glm::vec3(0.0f), kYawNorth, true);
            return;
        }
        return;
    }

    // ---- indoor: water hazards (PT-03 / PT-05) ----
    // 脚底没入水面（按当前水位）即判定落水回检查点，避免站在水下低位浮桥上被两侧高墙卡死。
    if (waterHazardContains(*def, pos, tideLevel_)) {
        triggerRespawn("落水了 · 回到最近检查点");
        return;
    }
    // 室内可选 killZ：低于该高度（如 S2 水井竖井）坠落回最近检查点，防止卡死在井底。
    if (def->hasKillZ && pos.z < def->killZ) {
        triggerRespawn();
        return;
    }
    const Anchor* exitAnchor = scene_->findAnchor(def->sceneGroup, def->exitAnchor);
    if (exitAnchor && !disarmExit_) {
        const float dist = glm::length(horizontal2(pos, exitAnchor->world));
        if (dist <= def->exitRadius && std::fabs(pos.z - exitAnchor->world.z) <= 3.0f) {
            const DoorDef* door = world_.findDoorTo(def->id);
            if (door) {
                const Anchor* ret = scene_->findAnchor(0, door->returnAnchor);
                if (ret) {
                    const glm::vec3 spawn = ret->world + door->returnOffset;
                    beginTransition(world_.outdoorSceneId(), std::string(), spawn, kYawSouth, false);
                    return;
                }
            }
        }
    }

    // ---- indoor: checkpoint autosave ----
    for (const std::string& cp : def->checkpoints) {
        const Anchor* a = scene_->findAnchor(def->sceneGroup, cp);
        if (!a) continue;
        const float dist = glm::length(horizontal2(pos, a->world));
        if (dist > kCheckpointRadius || std::fabs(pos.z - a->world.z) > 2.2f) continue;
        if (checkpointId_ == cp) break;
        checkpointId_ = cp;
        save_.checkpointId = cp;
        save_.currentScene = activeScene_;
        save_.hpHalf = hpHalf_;
        std::string werr;
        if (writeSaveAtomic(savePathFs_, save_, werr)) {
            showToast("检查点已保存", 2.2f, 1);
            setSaveNotice("");
        } else {
            setSaveNotice("存档写入失败：" + werr);
        }
        break;
    }
}

void GameSession::updateActiveActors(float dt)
{
    if (!scene_ || !renderer_) return;
    const SceneDef* def = world_.findScene(activeScene_);
    if (!def) return;
    const ActorRuntime& actors = combat_.actors();
    for (int i = 0; i < actors.count(); ++i) {
        const ActorSpawn& sp = actors.spawn(i);
        const std::string& id = sp.id;
        auto it = actorSkins_.find(id);
        if (it == actorSkins_.end()) continue;
        SkinnedInstance& in = scene_->skins[it->second];
        in.sceneGroup = def->sceneGroup;
        in.overlayVisible = world_.actorOverlay(id);
        int mode = 0;
        auto mit = actorAnimMode_.find(id);
        if (mit != actorAnimMode_.end()) mode = mit->second;
        // 休眠（召唤预备 / 已击败预置）：隐藏。
        if (actors.dormant(i)) {
            in.visible = false;
            continue;
        }
        // 守护者击败后：Outro / Liberate 期间保持可见并播放 Liberate；Done 后隐藏模型。
        if (boss_.managesActor(id) && boss_.defeated() && boss_.guardian()) {
            if (boss_.phase() == BossPhase::Done) {
                in.visible = false;
                continue;
            }
            in.visible = true;
            in.place = sp.pos;
            in.yaw = sp.yaw;
            const std::string& want = boss_.currentClip();
            int clip = in.findClip(want.c_str());
            if (clip < 0) clip = in.findClip("Idle_loop");
            if (clip >= 0 && in.curClip != clip)
                SceneRenderer::play(in, in.animationClips()[static_cast<size_t>(clip)].name.c_str(), false);
            renderer_->updateSkinned(in, paused_ ? 0.0f : dt);
            continue;
        }
        // 已死亡：有 Death clip 则播完（mode 2），否则隐藏。
        if (!actors.alive(i)) {
            if (mode != 2 || in.findClip("Death") < 0) {
                in.visible = false;
                continue;
            }
            in.visible = true;
            in.place = sp.pos;
            in.yaw = sp.yaw;
            renderer_->updateSkinned(in, paused_ ? 0.0f : dt);
            continue;
        }
        if (mode == 2 && in.findClip("Death") < 0) {
            in.visible = false;
            continue;
        }
        in.visible = true;
        // M3：敌人位置 / 朝向以 ActorRuntime 为唯一位置源（AI / Boss 只写 spawn.pos）。
        in.place = sp.pos;
        in.yaw = sp.yaw;
        if (mode == 1 && in.finished) {
            SceneRenderer::play(in, "Idle_loop", true);   // Hurt 播完回待机
            actorAnimMode_[id] = 0;
            mode = 0;
        }
        if (mode == 0 && boss_.managesActor(id)) {
            const std::string& want = boss_.currentClip();
            int clip = in.findClip(want.c_str());
            if (clip < 0) clip = in.findClip("Idle_loop");
            if (clip >= 0 && in.curClip != clip) {
                SceneRenderer::play(in, in.animationClips()[static_cast<size_t>(clip)].name.c_str(),
                                    !boss_.clipOnce());
            }
        } else if (mode == 0) {
            const AiState st = ai_.state(i);
            const bool moving = ai_.moving(i);
            const char* want = "Idle_loop";
            bool once = false;
            if (st == AiState::Attack) {
                want = "Attack_Slash";
                once = true;
            } else if ((st == AiState::Patrol || st == AiState::Chase) && moving) {
                want = "Move_loop";
            }
            int clip = in.findClip(want);
            if (clip < 0) clip = in.findClip("Idle_loop");
            if (clip >= 0 && in.curClip != clip) {
                SceneRenderer::play(in, in.animationClips()[static_cast<size_t>(clip)].name.c_str(), !once);
            }
        }
        renderer_->updateSkinned(in, paused_ ? 0.0f : dt);
    }
}

void GameSession::syncAiScene(const SceneDef& def, const std::vector<ActorSpawn>& spawns)
{
    std::vector<AiActorInit> init;
    for (const SceneActorDef& actor : def.actors) {
        if (!scene_) continue;
        const Anchor* a = scene_->findAnchor(def.sceneGroup, actor.anchor);
        if (!a) continue;
        int index = -1;
        for (int i = 0; i < static_cast<int>(spawns.size()); ++i) {
            if (spawns[static_cast<size_t>(i)].id == actor.id) {
                index = i;
                break;
            }
        }
        if (index < 0) continue;
        if (actor.role != "minion" && actor.role != "summon") continue;
        AiActorInit ai;
        ai.actorIndex = index;
        ai.kind = actor.kind;
        ai.home = a->world;
        for (const std::string& pn : actor.patrol) {
            if (const Anchor* pa = scene_->findAnchor(def.sceneGroup, pn)) ai.patrol.push_back(pa->world);
        }
        init.push_back(std::move(ai));
    }
    ai_.loadScene(init, combatData_);
}

void GameSession::syncBossScene(const SceneDef& def, const std::vector<ActorSpawn>& spawns)
{
    const SceneActorDef* bossActor = nullptr;
    int bossIndex = -1;
    for (const SceneActorDef& actor : def.actors) {
        if (actor.role != "captain" && actor.role != "boss") continue;
        for (int i = 0; i < static_cast<int>(spawns.size()); ++i) {
            if (spawns[static_cast<size_t>(i)].id != actor.id) continue;
            bossActor = &actor;
            bossIndex = i;
            break;
        }
        if (bossActor) break;
    }
    const EnemyDef* ed = bossActor ? combatData_.findEnemy(bossActor->kind) : nullptr;
    cfgShieldPoints_.clear();
    if (!bossActor || bossIndex < 0 || !ed || !ed->boss.defined) {
        boss_.configure(BossConfig{});
        return;
    }
    BossConfig cfg;
    cfg.actorId = bossActor->id;
    cfg.kind = bossActor->kind;
    cfg.actorIndex = bossIndex;
    cfg.def = ed->boss;
    cfg.home = spawns[static_cast<size_t>(bossIndex)].pos;
    if (!cfg.def.triggerAnchor.empty() && scene_) {
        const Anchor* ta = scene_->findAnchor(def.sceneGroup, cfg.def.triggerAnchor);
        if (ta) {
            cfg.hasTrigger = true;
            cfg.triggerPos = ta->world;
        } else {
            std::fprintf(stderr, "[game] boss %s: trigger anchor %s missing\n", bossActor->id.c_str(),
                         cfg.def.triggerAnchor.c_str());
        }
    }
    // 召唤预备 actors（role=summon）：环形站位在 Boss 周围。
    int summonCount = 0;
    for (const SceneActorDef& actor : def.actors) {
        if (actor.role != "summon") continue;
        for (int i = 0; i < static_cast<int>(spawns.size()); ++i) {
            if (spawns[static_cast<size_t>(i)].id != actor.id) continue;
            cfg.summonIndices.push_back(i);
            const float side = (summonCount % 2 == 0) ? -1.0f : 1.0f;
            const float back = -2.6f - 0.6f * float(summonCount / 2);
            cfg.summonSpawn.push_back(glm::vec3(cfg.home.x + side * 2.8f, cfg.home.y + back, cfg.home.z));
            ++summonCount;
            break;
        }
    }
    // 守护者护盾点世界坐标：按 shieldTargetPrefix 从 targets.json 解析（如 S1_root_01..03 / S2_glow_01..03）。
    // 按编号数值排序，避免 targets.json 条目顺序影响护盾点与 VFX 的对应关系。
    if (!cfg.def.shieldTargetPrefix.empty()) {
        std::vector<std::pair<int, glm::vec3>> pts;
        for (const TargetDef& t : combatData_.targets()) {
            if (t.scene != def.id) continue;
            if (t.id.rfind(cfg.def.shieldTargetPrefix, 0) != 0) continue;
            const std::string rest = t.id.substr(cfg.def.shieldTargetPrefix.size());
            if (rest.empty() || rest.size() > 2 || rest.find_first_not_of("0123456789") != std::string::npos) continue;
            if (const Anchor* a = scene_ ? scene_->findAnchor(def.sceneGroup, t.anchor) : nullptr)
                pts.push_back({std::stoi(rest), a->world + t.offset});
        }
        std::sort(pts.begin(), pts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& p : pts) cfg.shieldPositions.push_back(p.second);
        cfgShieldPoints_ = cfg.shieldPositions;
    }
    // 破甲覆盖层按「未破甲」重置：ArmorOff 只在本次战斗内生效，重生 / 重进场景后应恢复显示。
    world_.setActorOverlay(bossActor->id, true);
    if (!cfg.def.defeatCaptain.empty() && save_.defeatedCaptains.count(cfg.def.defeatCaptain) > 0)
        cfg.preDefeated = true;
    if (!cfg.def.defeatFlag.empty() && save_.flags.count(cfg.def.defeatFlag) > 0) cfg.preDefeated = true;
    boss_.configure(cfg);
    // configure 后阶段为 Dormant：立即置无敌，避免首个 combat tick（早于 boss tick）被远程击杀。
    combat_.actors().setInvulnerable(bossIndex, !cfg.preDefeated);
    if (cfg.preDefeated) {
        combat_.actors().setDormant(bossIndex, true);
        // 重进场景 / 读档：幂等重放击败演出的 endEffects（隐藏晶簇 / 写 flag），
        // 否则 overlays_.clear() 后 OVERLAY_Crystals_Orb 会重新出现。
        if (!cfg.def.endCinematic.empty()) applyCinematicEndEffects(cfg.def.endCinematic, true);
        // 守护者：预置隐藏逐点护盾覆盖层（磨盘 OVERLAY_Roots_Boss_01..03 等，前缀数据外置）。
        if (!cfg.def.shieldOverlayPrefix.empty()) {
            const int count = std::clamp(cfg.def.rootsCount, 1, 4);
            for (int r = 1; r <= count; ++r)
                overlays_.setHidden(cfg.def.shieldOverlayPrefix + std::to_string(r), true);
        }
    }
}

void GameSession::applyBossEvents()
{
    bool visualChanged = false;
    for (const BossEvent& ev : boss_.drainEvents()) {
        switch (ev.type) {
            case BossEvent::Type::StartCinematic:
                startCinematic(ev.text);
                if (!cinematic_.active()) {
                    // 演出起不来（锚点缺失 / 场景不符 / 渐黑中）：仍须应用其 endEffects，
                    // 否则 flag 永不写入会让后续宝珠交互 / 净化永久卡死。
                    applyCinematicEndEffects(ev.text, false);
                    boss_.notifyCinematicFinished(ev.text);
                }
                break;
            case BossEvent::Type::ArmorOff:
                world_.setActorOverlay(ev.text, false);
                break;
            case BossEvent::Type::Defeat: {
                const BossDef& bd = boss_.def();
                bool changed = false;
                if (!bd.defeatCaptain.empty())
                    changed = save_.defeatedCaptains.insert(bd.defeatCaptain).second;
                else if (!bd.defeatFlag.empty())
                    changed = save_.flags.insert(bd.defeatFlag).second;
                if (changed) {
                    std::string werr;
                    saveNow(werr);
                }
                if (bd.cleanBuilding >= 0 && bd.cleanBuilding < kBuildings) {
                    clean_[bd.cleanBuilding] = true;
                    visualChanged = true;
                }
                break;
            }
            case BossEvent::Type::Toast:
                showToast(texts_.get(ev.text), 1.6f, 0);
                break;
            case BossEvent::Type::ActivateSummon:
                break;   // 已由 BossRuntime 激活 actors；AI 下一 tick 接管
            case BossEvent::Type::ChargeTelegraph: {
                // 地面光带预警：沿冲刺方向铺一串静止暖色光点（0.9s，无重力）。
                const int count = 8;
                for (int k = 0; k < count; ++k) {
                    VfxParticle p;
                    const float t = ev.value * (static_cast<float>(k) + 0.5f) / static_cast<float>(count);
                    p.pos = ev.pos + ev.dir * t + glm::vec3(0.0f, 0.0f, 0.08f);
                    p.vel = glm::vec3(0.0f);
                    p.gravity = 0.0f;
                    p.life = 0.9f;
                    p.maxLife = 0.9f;
                    p.color = glm::vec3(1.0f, 0.35f, 0.15f) * 1.6f;
                    p.size = 0.5f;
                    vfxParticles_.push_back(p);
                }
                break;
            }
            case BossEvent::Type::RootBroken: {
                // 守护者护盾点破碎：有逐点覆盖层前缀（磨盘）则隐藏 OVERLAY_<prefix><n>；
                // 无逐点覆盖层（泥沼怪 / 灰烬守卫）按 Boss 所属场景元素着色（水蓝 / 火橙），
                // 避免火系灯座破碎溅出水花或磨盘根须紫。
                const bool roots = boss_.configured() && !boss_.def().shieldOverlayPrefix.empty();
                if (roots)
                    overlays_.setHidden(boss_.def().shieldOverlayPrefix + std::to_string(ev.index + 1), true);
                const glm::vec3 c = ev.pos != glm::vec3(0.0f)
                                        ? ev.pos
                                        : (boss_.configured() ? boss_.home() : glm::vec3(0.0f));
                Element bossEl = Element::Water;
                if (boss_.configured() && boss_.actorIndex() >= 0 &&
                    boss_.actorIndex() < combat_.actors().count()) {
                    parseElement(combat_.actors().spawn(boss_.actorIndex()).element, bossEl);
                }
                const glm::vec3 col = roots ? glm::vec3(0.55f, 0.25f, 0.85f) * 1.8f
                                            : elementGlowColor(bossEl);
                visualChanged = true;
                for (int k = 0; k < 10; ++k) {
                    const float ang = static_cast<float>(k) * (6.2831853f / 10.0f);
                    VfxParticle p;
                    p.pos = c + glm::vec3(std::cos(ang) * 0.8f, std::sin(ang) * 0.8f, 0.4f);
                    p.vel = glm::vec3(std::cos(ang) * 2.0f, std::sin(ang) * 2.0f, 1.6f);
                    p.life = 0.5f;
                    p.maxLife = 0.5f;
                    p.color = col;
                    p.size = 0.35f;
                    vfxParticles_.push_back(p);
                }
                break;
            }
            case BossEvent::Type::RootReset:
                for (bool& shown : ashLampToastShown_) shown = false;
                if (boss_.configured() && !boss_.def().shieldOverlayPrefix.empty()) {
                    const int count = std::clamp(boss_.def().rootsCount, 1, 4);
                    for (int r = 1; r <= count; ++r)
                        overlays_.setHidden(boss_.def().shieldOverlayPrefix + std::to_string(r), false);
                }
                visualChanged = true;
                break;
            case BossEvent::Type::RingBurst: {
                // 队长环身 AoE：治水官水环蓝花 / 守夜长火环橙焰（按 Boss 所属场景元素）。
                Element ringEl = Element::Water;
                if (boss_.configured() && boss_.actorIndex() >= 0 &&
                    boss_.actorIndex() < combat_.actors().count()) {
                    parseElement(combat_.actors().spawn(boss_.actorIndex()).element, ringEl);
                }
                const glm::vec3 ringCol = ringEl == Element::Fire
                                              ? linearFireColor() * 4.0f
                                              : elementGlowColor(Element::Water);
                const int count = 14;
                for (int k = 0; k < count; ++k) {
                    const float ang = static_cast<float>(k) * (6.2831853f / static_cast<float>(count));
                    VfxParticle p;
                    p.pos = ev.pos + glm::vec3(std::cos(ang) * ev.value, std::sin(ang) * ev.value, 0.15f);
                    p.vel = glm::vec3(std::cos(ang) * 1.2f, std::sin(ang) * 1.2f,
                                      ringEl == Element::Fire ? 2.6f : 1.8f);
                    p.life = 0.45f;
                    p.maxLife = 0.45f;
                    p.color = ringCol;
                    p.size = 0.3f;
                    vfxParticles_.push_back(p);
                }
                break;
            }
            case BossEvent::Type::LeapSplash: {
                // 守护者跃砸落点淤泥池：深棕泥点飞溅。
                for (int k = 0; k < 12; ++k) {
                    const float ang = static_cast<float>(k) * (6.2831853f / 12.0f);
                    VfxParticle p;
                    p.pos = ev.pos + glm::vec3(std::cos(ang) * 0.6f, std::sin(ang) * 0.6f, 0.15f);
                    p.vel = glm::vec3(std::cos(ang) * 2.6f, std::sin(ang) * 2.6f, 2.2f);
                    p.life = 0.55f;
                    p.maxLife = 0.55f;
                    p.color = glm::vec3(0.32f, 0.22f, 0.12f) * 1.6f;
                    p.size = 0.38f;
                    vfxParticles_.push_back(p);
                }
                break;
            }
            case BossEvent::Type::ExtinguishLamp: {
                // AshGuard 吹灭灯座：在灯座位置溅出黑雾/火星，提示已点亮状态被熄灭一盏。
                const glm::vec3 c = ev.pos != glm::vec3(0.0f)
                                        ? ev.pos
                                        : (boss_.configured() && ev.index >= 0 &&
                                                   ev.index < static_cast<int>(cfgShieldPoints_.size())
                                               ? cfgShieldPoints_[static_cast<size_t>(ev.index)]
                                               : (boss_.configured() ? boss_.home() : glm::vec3(0.0f)));
                for (int k = 0; k < 10; ++k) {
                    const float ang = static_cast<float>(k) * (6.2831853f / 10.0f);
                    VfxParticle p;
                    p.pos = c + glm::vec3(std::cos(ang) * 0.45f, std::sin(ang) * 0.45f, 0.2f);
                    p.vel = glm::vec3(std::cos(ang) * 1.2f, std::sin(ang) * 1.2f, 1.2f);
                    p.life = 0.5f;
                    p.maxLife = 0.5f;
                    p.color = glm::vec3(0.18f, 0.12f, 0.24f) * 1.4f;
                    p.size = 0.3f;
                    vfxParticles_.push_back(p);
                }
                if (ev.index >= 0 && ev.index < 4) ashLampToastShown_[ev.index] = false;
                visualChanged = true;
                showToast(texts_.get("toast.ash_lamp_out"), 1.6f, 0);
                break;
            }
            case BossEvent::Type::WindowStart:
                break;
        }
    }
    if (visualChanged) syncSceneVisualState();
}

AiQuery GameSession::makeAiQuery() const
{
    AiQuery q;
    const bool outdoor = (activeSceneGroup_ == 0);
    q.blocked = [this, outdoor](const glm::vec3& a, const glm::vec3& b) -> bool {
        if (outdoor) return false;
        RayHit h;
        const glm::vec3 a2 = a + glm::vec3(0.0f, 0.0f, 0.9f);
        const glm::vec3 b2 = b + glm::vec3(0.0f, 0.0f, 0.9f);
        if (!collision_.segmentHit(a2, b2, h)) return false;
        return h.t < glm::length(b2 - a2) - 1.0e-3f;
    };
    q.ground = [this, outdoor](float x, float y, float& outZ) -> bool {
        if (outdoor) {
            outZ = terrain_.heightAt(x, y);
            return true;
        }
        // outZ 入参为调用方当前高度（AI / Boss 传入 next.z）：按相对窗口查询，
        // 避免多层室内（如 S1 二层 z=7）被固定 [-1,4] 窗口拉回下层。
        const float refZ = outZ;
        float sup = 0.0f;
        glm::vec3 n;
        if (collision_.groundAt(x, y, refZ - 1.5f, refZ + 1.5f, sup, n)) {
            outZ = sup;
            return true;
        }
        return false;
    };
    return q;
}

void GameSession::syncCombatScene(const SceneDef& def)
{
    std::vector<ActorSpawn> spawns;
    for (const SceneActorDef& actor : def.actors) {
        const Anchor* a = scene_ ? scene_->findAnchor(def.sceneGroup, actor.anchor) : nullptr;
        if (!a) continue;
        ActorSpawn sp{actor.id, actor.kind, def.element, a->world, 0.0f};
        sp.dormant = (actor.role == "summon");
        spawns.push_back(sp);
    }
    std::vector<ReactionTarget> targets;
    for (const TargetDef& t : combatData_.targets()) {
        if (t.scene != def.id) continue;
        const Anchor* a = scene_ ? scene_->findAnchor(def.sceneGroup, t.anchor) : nullptr;
        if (!a) continue;
        ReactionTarget rt;
        rt.id = t.id;
        rt.reaction = t.reaction;
        rt.part = t.part;
        rt.center = a->world + t.offset;
        rt.halfExtents = a->hasSize ? glm::max(a->extrasSize * 0.5f, glm::vec3(0.2f)) : glm::vec3(0.5f);
        rt.continuous = t.continuous;
        targets.push_back(rt);
    }
    combat_.loadScene(targets, spawns, combatData_, magicData_);
    syncAiScene(def, spawns);
    syncBossScene(def, spawns);
    // 重置当前场景敌人动画为待机（重进场景 / 重生后）。
    for (const SceneActorDef& actor : def.actors) {
        auto it = actorSkins_.find(actor.id);
        if (it == actorSkins_.end()) continue;
        SkinnedInstance& in = scene_->skins[it->second];
        in.visible = true;
        SceneRenderer::play(in, "Idle_loop", true);
        actorAnimMode_[actor.id] = 0;
    }
    // Shade 静态变体：按堡垒元素选择节点（一次 loadGlb 加载三个变体，ItemVisual 控制显隐）。
    shadeVisuals_.clear();
    for (const SceneActorDef& actor : def.actors) {
        if (actor.kind != "Shade") continue;
        if (!scene_ || scene_->assetById.find("actor_" + actor.id) == scene_->assetById.end()) continue;
        const EnemyDef* ed = combatData_.findEnemy("Shade");
        std::string variant;
        if (ed) {
            if (def.element == "wind") variant = ed->variantWind;
            else if (def.element == "water") variant = ed->variantWater;
            else if (def.element == "fire") variant = ed->variantFire;
        }
        shadeVisuals_.push_back(ShadeVisual{"actor_" + actor.id, variant, actor.id});
        actorAnimMode_[actor.id] = 0;
    }
}

void GameSession::handleCombatEvents()
{
    for (const EnemyHitEvent& e : combat_.drainEnemyHitEvents()) {
        if (!scene_ || e.actorIndex < 0 || e.actorIndex >= combat_.actors().count()) continue;
        const ActorSpawn& sp = combat_.actors().spawn(e.actorIndex);
        const std::string& aid = sp.id;
        if (e.blocked) {
            // M3 Knight 盾挡：在盾面/命中处逆入射方向溅火花（无受击闪白、无 Hurt 动画）。
            glm::vec3 facing(std::sin(sp.yaw), -std::cos(sp.yaw), 0.0f);
            const glm::vec3 tangent(-facing.y, facing.x, 0.0f);
            const glm::vec3 center = sp.pos + glm::vec3(0.0f, 0.0f, 1.0f) + facing * 0.5f;
            for (int k = 0; k < 7; ++k) {
                const float spread = (static_cast<float>(k) - 3.0f) * 0.55f;
                VfxParticle p;
                p.pos = center;
                p.vel = -facing * (2.0f + 0.4f * float(k % 2)) + tangent * spread +
                        glm::vec3(0.0f, 0.0f, 1.0f + 0.4f * float(k % 3));
                p.life = 0.28f;
                p.maxLife = 0.28f;
                p.color = glm::vec3(1.0f, 0.82f, 0.42f) * 1.9f;
                p.size = 0.22f;
                vfxParticles_.push_back(p);
            }
            continue;
        }
        // 受击闪白 + 命中粒子（最小 VFX；对 Shade 与蒙皮敌人生效）。
        actorHitFlash_[aid] = 0.15f;
        const glm::vec3 center = sp.pos + glm::vec3(0.0f, 0.0f, 0.9f);
        const glm::vec3 pcol = elementGlowColor(e.element);
        for (int k = 0; k < 6; ++k) {
            const float ang = (float(k) + 0.5f) * (6.2831853f / 6.0f);
            VfxParticle p;
            p.pos = center;
            p.vel = glm::vec3(std::cos(ang) * 2.2f, std::sin(ang) * 2.2f, 1.2f + 0.3f * float(k % 2));
            p.life = 0.35f;
            p.maxLife = 0.35f;
            p.color = pcol;
            p.size = 0.28f;
            vfxParticles_.push_back(p);
        }
        auto it = actorSkins_.find(aid);
        if (e.died) {
            if (it == actorSkins_.end()) {
                actorAnimMode_[aid] = 2;
                continue;   // Shade 静态资产由 shadeVisuals_ 隐藏
            }
            SkinnedInstance& in = scene_->skins[it->second];
            if (in.findClip("Death") >= 0) {
                actorAnimMode_[aid] = 2;
                SceneRenderer::play(in, "Death", true);
            } else if (boss_.managesActor(aid) && in.findClip("Liberate") >= 0) {
                actorAnimMode_[aid] = 0;   // 守护者：由 Boss Outro 播放 Liberate
            } else {
                actorAnimMode_[aid] = 2;
                in.visible = false;
            }
        } else if (it != actorSkins_.end()) {
            SkinnedInstance& in = scene_->skins[it->second];
            if (in.findClip("Hurt") >= 0) {
                SceneRenderer::play(in, "Hurt", true);
                actorAnimMode_[aid] = 1;
            }
        }
    }
    for (const ReactionEvent& e : combat_.drainReactionEvents()) handleReactionEvent(e);
}

void GameSession::handleReactionEvent(const ReactionEvent& e)
{
    const std::size_t visualHashBefore = sceneVisualStateHash();
    // M2 幂等演示：只驱动部件 / 着色，不解门、不记谜题序列（序列与开门归 M3 puzzles.json）。
    // M3：先交给谜题运行时（序列 / 进度 / 计数），再应用其效果（开门三效果等）。
    puzzles_.onReaction(e.targetId, e.action, activeScene_, e.tier == CastTier::Charged);
    applyPuzzleEffects(false);
    // M3/M4：守护者护盾点（S1_root_0x 强化风根须 / S2_glow_0x 强化水冲刷 / S3_lamp_0x 强化火灯座，
    // 事件在 applyBossEvents drain 前转发，M3 已验证此模式无吞事件）→ BossRuntime exposure 累积。
    // 反应动作门控（shieldAction）：仅强化对应动作累积 exposure；基础弹体的 action=none 不得破盾。
    if (boss_.guardian() && !boss_.def().shieldTargetPrefix.empty() &&
        !boss_.def().shieldAction.empty() && e.action == boss_.def().shieldAction &&
        e.targetId.rfind(boss_.def().shieldTargetPrefix, 0) == 0) {
        const std::string rest = e.targetId.substr(boss_.def().shieldTargetPrefix.size());
        if (!rest.empty() && rest.size() <= 2 && rest.find_first_not_of("0123456789") == std::string::npos) {
            const int ri = std::stoi(rest) - 1;   // 1..4 -> 0..3；越界（如 _00）忽略
            if (ri >= 0 && ri < 4) {
                boss_.onRootReaction(ri, 0.1f);
                applyBossEvents();
            }
        }
    }
    const bool hasPart = !e.part.empty() && world_.findPart(e.part) != nullptr;
    bool styleOverride = false;
    if (e.action == "ring") {
        if (hasPart) partPulses_[e.part] = PartPulse{0.35f, 0.35f};   // 摆动脉冲 0->1->0
        showToast(texts_.get("toast.bell_hit"), 1.2f, 0);
    } else if (e.action == "turn") {
        // 由进度谜题 linkedParts 驱动的部件（如风轮）不再走 M2 演示写入，
        // 否则每 tick 被 syncLinkedParts 按 progress 覆盖，造成单帧抖动。
        if (hasPart && !isLinkedPart(e.part)) {
            setPartValue(e.part, std::min(1.0f, parts_.value(e.part) + 0.25f));
        }
        showToast(texts_.get("toast.vane_turn"), 1.2f, 0);
    } else if (e.action == "burn") {
        if (hasPart) {
            setNodeStyle(e.part, glm::vec3(1.0f, 0.6f, 0.3f), glm::vec3(0.5f, 0.15f, 0.05f));
            styleOverride = true;
        }
        showToast(texts_.get("toast.hay_burn"), 1.2f, 0);
    } else if (e.action == "ignite_spread" || e.action == "ignite_downwind") {
        // S3 四层组合：火先点燃干草带；风再使火顺风沿干草绳蔓延到远端火盆。
        if (activeScene_ == "scene_beacon") {
            const PuzzleDef* step = findSceneProgressPuzzleByAction(e.action);
            if (step && puzzles_.isSolved(step->id))
                showToast(texts_.get(e.action == "ignite_spread" ? "toast.hay_burn" : "toast.hay_spread"),
                          1.6f, 0);
        } else if (hasPart) {
            setNodeStyle(e.part, glm::vec3(1.0f, 0.66f, 0.32f), glm::vec3(0.55f, 0.18f, 0.04f));
            styleOverride = true;
            showToast(texts_.get("toast.hay_burn"), 1.2f, 0);
        }
    } else if (e.action == "light") {
        bool handled = false;
        if (activeScene_ == "scene_cinder_ridge") {
            // S6 火盆序列：造型由 syncCinderBraziers 按序列进度统一驱动；错序不误亮。
            if (const PuzzleDef* p = findSceneSequencePuzzle()) {
                const bool belongs =
                    std::find(p->steps.begin(), p->steps.end(), e.targetId) != p->steps.end();
                if (belongs) {
                    bool litNow = false;
                    const int litCount = puzzles_.isSolved(p->id)
                                             ? static_cast<int>(p->steps.size())
                                             : puzzles_.sequenceIndex(p->id);
                    for (int i = 0; i < static_cast<int>(p->steps.size()); ++i)
                        if (p->steps[static_cast<size_t>(i)] == e.targetId)
                            litNow = i < litCount;
                    if (litNow && !puzzles_.isSolved(p->id))
                        showToast(texts_.get("toast.brazier_lit"), 1.2f, 0);
                    handled = true;
                }
            }
        } else if (activeScene_ == "scene_beacon") {
            if (boss_.guardian() && !boss_.def().shieldTargetPrefix.empty() &&
                e.targetId.rfind(boss_.def().shieldTargetPrefix, 0) == 0) {
                // S3 塔顶灯座：按 Boss 护盾点状态提示，仅在点亮瞬间弹一次 toast（熄灭后复位）。
                const std::string rest = e.targetId.substr(boss_.def().shieldTargetPrefix.size());
                int ri = -1;
                if (!rest.empty() && rest.size() <= 2 &&
                    rest.find_first_not_of("0123456789") == std::string::npos) {
                    ri = std::stoi(rest) - 1;
                }
                if (ri >= 0 && ri < 4) {
                    const bool litNow = boss_.rootHidden(ri);
                    if (litNow && !ashLampToastShown_[ri])
                        showToast(texts_.get("toast.lamp_lit"), 1.2f, 0);
                    ashLampToastShown_[ri] = litNow;
                }
                handled = true;
            } else if (const PuzzleDef* p = findScenePuzzleByTarget(e.targetId, e.action)) {
                // S3 各层火盆：requires 未满足或未解时不误亮。
                if (puzzles_.isSolved(p->id)) showToast(texts_.get("toast.brazier_lit"), 1.2f, 0);
                handled = true;
            }
        }
        if (!handled) {
            if (hasPart) {
                setNodeStyle(e.part, glm::vec3(1.0f, 0.8f, 0.5f), glm::vec3(0.6f, 0.25f, 0.05f));
                styleOverride = true;
            }
            showToast(texts_.get("toast.brazier_lit"), 1.2f, 0);
        }
    } else if (e.action == "extinguish") {
        bool protectedBrazier = findScenePuzzleByTarget(e.targetId) != nullptr;
        if (!protectedBrazier && activeScene_ == "scene_cinder_ridge") {
            if (const PuzzleDef* seq = findSceneSequencePuzzle()) {
                protectedBrazier =
                    std::find(seq->steps.begin(), seq->steps.end(), e.targetId) != seq->steps.end();
            }
        }
        if (!protectedBrazier) {
            if (hasPart) {
                clearNodeStyle(e.part);
                styleOverride = true;
            }
            showToast(texts_.get("toast.brazier_out"), 1.2f, 0);
        }
    } else if (e.action == "fan_flame") {
        if (hasPart) {
            setNodeStyle(e.part, glm::vec3(1.0f, 0.7f, 0.4f), glm::vec3(0.4f, 0.15f, 0.03f));
            styleOverride = true;
        }
        showToast(texts_.get("toast.fan_flame"), 1.2f, 0);
    } else if (e.action == "adjust_water_level" || e.action == "flush_mud") {
        // M4 水线：水反应最小反馈——目标处溅水花 + 阀门/水车部件转动积累。
        // 旋转件按 1.0=360° 循环累计（注水阀正转、排水阀反转），避免转到上限后不再转动。
        if (hasPart && !isLinkedPart(e.part)) {
            const float step = (e.part.find("Drain") != std::string::npos) ? -0.34f : 0.34f;
            float nv = std::fmod(parts_.value(e.part) + step + 1.0f, 1.0f);
            if (nv < 0.0f) nv += 1.0f;
            setPartValue(e.part, nv);
        }
        glm::vec3 center(0.0f);
        bool found = false;
        if (const TargetDef* t = findTargetDef(e.targetId)) {
            if (scene_) {
                if (const Anchor* a = scene_->findAnchor(activeSceneGroup_, t->anchor)) {
                    center = a->world;
                    found = true;
                }
            }
        }
        if (found) {
            for (int k = 0; k < 5; ++k) {
                const float ang = (float(k) + 0.5f) * (6.2831853f / 5.0f);
                VfxParticle p;
                p.pos = center;
                p.vel = glm::vec3(std::cos(ang) * 1.6f, std::sin(ang) * 1.6f, 1.4f);
                p.life = 0.3f;
                p.maxLife = 0.3f;
                p.color = elementGlowColor(Element::Water);
                p.size = 0.24f;
                vfxParticles_.push_back(p);
            }
        }
    }
    // 反应后的通用着色 / 提示不得覆盖谜题驱动的火盆 / 灯座 / AshGuard 状态；
    // 仅在谜题可视化状态变化或有通用着色写入时同步，避免持续通道每 tick 全量重刷。
    if (styleOverride || sceneVisualStateHash() != visualHashBefore) syncSceneVisualState();
}

void GameSession::setSaveNotice(const std::string& text)
{
    saveNotice_ = text;
    saveNoticeTime_ = text.empty() ? 0.0f : 6.0f;
}

void GameSession::showToast(const std::string& text, float duration, int priority)
{
    // 高优先级提示（如死亡重生）显示期间不被低优先级提示（自动存档）覆盖。
    if (saveToast_ > 0.0f && saveToastPriority_ > priority) return;
    saveToastText_ = text;
    saveToast_ = duration;
    saveToastPriority_ = priority;
}

void GameSession::setCursorCaptured(GLFWwindow* window, bool captured)
{
    cursorCaptured_ = captured;
    if (!window) return;
    if (captured) {
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
        if (glfwRawMouseMotionSupported() == GLFW_TRUE)
            glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
        int ww = 0, wh = 0;
        glfwGetWindowSize(window, &ww, &wh);
        if (ww > 0 && wh > 0) glfwSetCursorPos(window, ww * 0.5, wh * 0.5);
        skipMouse_ = true;
    } else {
        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
        if (glfwRawMouseMotionSupported() == GLFW_TRUE)
            glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_FALSE);
    }
}

float cameraDistanceBeforeHit(float hitT)
{
    return std::max(hitT - 0.25f, hitT * 0.5f);
}

void GameSession::updateCamera(float dt)
{
    const glm::vec3 head = player_.state().pos + glm::vec3(0.0f, 0.0f, 1.35f);
    if (!cameraInit_) {
        camTarget_ = head;
        cameraInit_ = true;
    } else {
        const float k = 1.0f - std::exp(-dt * 12.0f);
        camTarget_ = glm::mix(camTarget_, head, k);
    }

    const glm::vec3 dir(std::cos(camPitch_) * std::cos(camYaw_),
                        std::cos(camPitch_) * std::sin(camYaw_),
                        std::sin(camPitch_));
    float d = camDist_;
    bool indoorHit = false;
    if (activeSceneGroup_ == 0) {
        const int kSamples = 16;
        for (int i = 1; i <= kSamples; ++i) {
            const float t = camDist_ * float(i) / float(kSamples);
            const glm::vec3 p = camTarget_ + dir * t;
            if (p.z < terrain_.heightAt(p.x, p.y) + 0.35f) {
                d = camDist_ * float(i - 1) / float(kSamples);
                break;
            }
        }
    } else if (!collision_.empty()) {
        // Indoor follow camera: pull in before hitting walls / floors (COL_* triangles).
        float hitT = 0.0f;
        if (collision_.raycast(camTarget_, dir, camDist_, hitT)) {
            // Never clamp the camera back past a nearby wall; the helper keeps its distance
            // strictly before the hit even when the normal 0.8m minimum cannot be maintained.
            d = cameraDistanceBeforeHit(hitT);
            indoorHit = true;
        }
    }
    camEffDist_ = indoorHit ? d : std::clamp(d, 0.8f, camDist_);
}

void GameSession::update(GLFWwindow* window, SceneRenderer& /*renderer*/, float dt)
{
    // dt 钳制在 main.cpp 单一处完成（≤ 0.1s）；会话内不再二次钳制。
    if (!window || !scene_ || !renderer_) return;

    if (firstUpdate_) {
        firstUpdate_ = false;
        setCursorCaptured(window, true);
    }

    // ---- input sampling ----
    simTime_ += dt;
    input_.poll(window, true);

    // ---- pause toggle (Esc) ----
    if (input_.pressed(Action::Pause)) {
        paused_ = !paused_;
        setCursorCaptured(window, !paused_);
        input_.consumeEdges();
    }

    if (diaryOpen_) {
        // 日记纸张弹窗：世界冻结，E / Esc 关闭。
        if (input_.pressed(Action::Interact) || input_.pressed(Action::Pause)) {
            diaryOpen_ = false;
            diaryKey_.clear();
            promptText_.clear();
        }
        input_.consumeEdges();
    } else if (!paused_) {
        // F2 调试：获得全部宝珠（M2 尚无宝珠发放流程，验收强化通道用）。
        if (input_.pressed(Action::DebugOrbs)) {
            debugGrantAllOrbs();
            input_.consumeEdges();
        }
        // M3 外景建筑可动件角度（解放后持续转动）。
        if (clean_[0]) angleWindmill_ += dt * 0.65f;
        if (clean_[1]) angleWatermill_ += dt * 0.55f;
        angleVane_ += dt * 0.35f;
        // M4：S2 室内泵轮（联动水槽解开后）/ 水轮（净化后）持续转动。
        if (activeScene_ == "scene_watermill" &&
            (puzzles_.isSolved("S2_tank") || save_.flags.count("boss:S2_sludge") > 0))
            angleWatermillIndoor_ += dt * 0.8f;

        if (saveToast_ > 0.0f) {
            saveToast_ = std::max(0.0f, saveToast_ - dt);
            if (saveToast_ <= 0.0f) saveToastPriority_ = 0;
        }
        if (saveNoticeTime_ > 0.0f) {
            saveNoticeTime_ = std::max(0.0f, saveNoticeTime_ - dt);
            if (saveNoticeTime_ <= 0.0f) saveNotice_.clear();
        }
        for (auto& kv : sceneLoadFailures_) kv.second = std::max(0.0f, kv.second - dt);
        if (transitionCooldown_ > 0.0f) transitionCooldown_ = std::max(0.0f, transitionCooldown_ - dt);

        // ---- mouse look (kept active during fade so the captured cursor stays centered) ----
        if (cursorCaptured_) {
            int ww = 0, wh = 0;
            glfwGetWindowSize(window, &ww, &wh);
            const double cx = double(ww) * 0.5;
            const double cy = double(wh) * 0.5;
            double mx = 0.0, my = 0.0;
            glfwGetCursorPos(window, &mx, &my);
            if (skipMouse_) {
                skipMouse_ = false;
            } else {
                const float dx = static_cast<float>(mx - cx);
                const float dy = static_cast<float>(my - cy);
                camYaw_ -= dx * 0.0022f;
                camPitch_ += dy * 0.0022f;
                camPitch_ = std::clamp(camPitch_, -0.20f, 1.15f);
            }
            if (ww > 0 && wh > 0) glfwSetCursorPos(window, cx, cy);

            const float wheel = ImGui::GetIO().MouseWheel;
            if (wheel != 0.0f) camDist_ = std::clamp(camDist_ * std::exp(-wheel * 0.12f), 3.0f, 12.0f);
        }

        // ---- fade / scene switch -------------------------------------------------
        // ---- M3 演出：世界冻结；E / 空格 跳过（可跳时）；Esc 暂停冻结时间线（在上方处理） ----
        if (cinematic_.active()) {
            if (input_.pressed(Action::Interact) || input_.pressed(Action::Jump)) {
                if (cinematic_.skippable()) {
                    cinematic_.skip();
                    finishCinematic();
                }
            } else if (cinematic_.tick(dt)) {
                finishCinematic();
            }
            input_.consumeEdges();
            player_.state().speed = 0.0f;
            player_.state().vel = glm::vec3(0.0f);
            promptText_.clear();
            updateCamera(dt);
        } else if (fade_.active()) {
            const bool switched = fade_.advance(dt);
            if (switched) {
                std::string serr;
                if (!applySceneSwitch(fade_.request(), true, serr)) {
                    std::fprintf(stderr, "[game] scene switch failed: %s\n", serr.c_str());
                    setSaveNotice(serr);
                    transitionCooldown_ = 2.0f;
                }
            }
            input_.consumeEdges();   // 渐黑期间丢弃输入边沿
            player_.state().speed = 0.0f;
            player_.state().vel = glm::vec3(0.0f);
            updateCamera(dt);
        } else {
            // ---- movement input (camera-relative, held 语义) ----
            // PT-04/PT-05：切场景或重生后先锁住移动，直到方向键全部松开，避免按住同一个键
            // 在相机方向重定向后继续把人带出平台 / 穿回门口。
            const glm::vec2 axis = moveGate_.filter(input_.moveAxis());
            const glm::vec2 fwd(-std::cos(camYaw_), -std::sin(camYaw_));
            const glm::vec2 right(fwd.y, -fwd.x);
            const glm::vec2 move = right * axis.x + fwd * axis.y;

            // ---- fixed-step simulation (60 Hz): 玩家 / 战斗运行时统一在此推进 ----
            const unsigned orbMask = (hasOrb("wind") ? 1u : 0u) | (hasOrb("water") ? 2u : 0u) |
                                     (hasOrb("fire") ? 4u : 0u);
            // 瞄准方向 = 相机前向（相机位置在 target + dir*d，前向即 -dir）。
            const glm::vec3 aimDir(-std::cos(camPitch_) * std::cos(camYaw_),
                                   -std::cos(camPitch_) * std::sin(camYaw_), -std::sin(camPitch_));
            CombatQuery cquery;
            cquery.worldSweep = [this](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                RayHit h;
                if (!collision_.segmentHit(a, b, h)) return std::nullopt;
                return CombatHit{h.t, h.point, h.normal};
            };
            cquery.terrainSweep = [this, outdoor = (activeSceneGroup_ == 0)](
                                      const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                if (!outdoor) return std::nullopt;
                const glm::vec3 d = b - a;
                const float len = glm::length(d);
                if (len < 1.0e-5f) return std::nullopt;
                float t = 0.0f;
                if (!terrain_.raycast(a, d / len, len, t)) return std::nullopt;
                const glm::vec3 p = a + (d / len) * t;
                return CombatHit{t, p, terrain_.normalAt(p.x, p.y)};
            };
            accumulator_ += dt;
            const float kStep = 1.0f / 60.0f;
            int steps = 0;
            while (accumulator_ >= kStep && steps < 6) {
                CombatTickInput cin;
                cin.playerPos = player_.state().pos;
                cin.playerYaw = player_.state().yaw;
                cin.aimOrigin = player_.state().pos + glm::vec3(0.0f, 0.0f, 1.2f);
                cin.aimDir = aimDir;
                cin.moveDir = move;
                cin.input = &input_;
                cin.orbMask = orbMask;
                combat_.tick(kStep, cin, cquery);
                // ---- M3 谜题：推进 + 应用效果 + 部件补间 ----
                puzzles_.tick(kStep);
                applyPuzzleEffects(false);
                syncLinkedParts();
                syncTideLevel();
                advancePartTweens(kStep);
                // ---- M3 敌人 FSM：写回 pos/yaw，命中前摇结束时发出攻击请求 ----
                {
                    const AiQuery aq = makeAiQuery();
                    ai_.tick(kStep, combat_.actors(), player_.state().pos,
                             !combat_.snapshot().player.dead, aq);
                    for (const AiAttackEvent& aev : ai_.drainAttackEvents()) {
                        combat_.tryEnemyHitPlayer(aev.damageHalf, aev.dir, 0.0f);
                    }
                    // ---- M3 Boss / 队长战 ----
                    boss_.tick(kStep, combat_, player_.state().pos,
                               !combat_.snapshot().player.dead, aq);
                    applyBossEvents();
                }
                // 部件摆动脉冲（风铃 ring）：值随剩余时间线性衰减回 0。
                for (auto pit = partPulses_.begin(); pit != partPulses_.end();) {
                    pit->second.remaining = std::max(0.0f, pit->second.remaining - kStep);
                    const float pv = pit->second.duration > 1.0e-5f
                                         ? pit->second.remaining / pit->second.duration
                                         : 0.0f;
                    setPartValue(pit->first, pv);
                    if (pit->second.remaining <= 0.0f) pit = partPulses_.erase(pit);
                    else ++pit;
                }
                // 受击闪白计时 + 命中粒子（固定步长）。
                for (auto& kv : actorHitFlash_) kv.second = std::max(0.0f, kv.second - kStep);
                for (auto vit = vfxParticles_.begin(); vit != vfxParticles_.end();) {
                    vit->life -= kStep;
                    if (vit->life <= 0.0f) {
                        vit = vfxParticles_.erase(vit);
                        continue;
                    }
                    vit->pos += vit->vel * kStep;
                    vit->vel.z -= vit->gravity * kStep;
                    ++vit;
                }
                const PlayerCombatState& pcs = combat_.snapshot().player;

                PlayerInput in;
                in.move = move;
                in.jump = input_.pressed(Action::Jump);
                if (pcs.rolling) {
                    in.move = glm::vec2(pcs.rollDir.x, pcs.rollDir.y);
                    in.speedOverride = pcs.rollSpeed;   // 翻滚 4m / 0.4s = 10 m/s
                }
                if (glm::length(pcs.knockbackVel) > 1.0e-4f) {
                    in.externalDisplacement = glm::vec2(pcs.knockbackVel.x, pcs.knockbackVel.y) * kStep;
                }
                player_.step(kStep, in);
                hpHalf_ = pcs.hpHalf;
                handleCombatEvents();
                // M3 E 交互边沿：取最近可用交互点并执行。
                if (input_.pressed(Action::Interact)) {
                    const glm::vec3& pp = player_.state().pos;
                    const InteractionDef* best = nullptr;
                    float bestD = 1.0e9f;
                    for (const ActiveInteraction& ai : sceneInteractions_) {
                        if (!interactionAvailable(*ai.def)) continue;
                        const float d = glm::length(horizontal2(pp, ai.pos));
                        if (d > ai.def->radius || std::fabs(pp.z - ai.pos.z) > 2.6f) continue;
                        if (d < bestD) {
                            bestD = d;
                            best = ai.def;
                        }
                    }
                    if (best) runInteraction(*best);
                }
                input_.consumeEdges();   // 边沿只被第一个固定 tick 消费
                accumulator_ -= kStep;
                ++steps;
                if (cinematic_.active()) break;
            }
            // 保留未消费的 accumulator_ 余量（dt 已 clamp 0.1s，最多 6 步，不会无限累积）。

            updateCamera(dt);
            updateInteractionPrompt();

            // ---- world triggers: doors / exit / checkpoint / death ----
            // 演出刚启动（如 Boss 击败 end 演出）时本步不重生：重生会清掉 Boss 的演出等待状态。
            if (cinematic_.active()) {
                // 演出期间世界冻结，暂停死亡 / 切场景判定。
            } else if (combat_.snapshot().player.dead || player_.state().pos.z < kKillPlaneZ) {
                triggerRespawn();
            } else {
                handleWorldTriggers();
            }

            // ---- actors idle animation (active scene only) ----
            updateActiveActors(dt);
        }
    } else {
        input_.consumeEdges();   // 暂停期间丢弃输入边沿，恢复时不会误触发
    }

    // ---- character rendering state (Nexo) ----
    SkinnedInstance& player = scene_->skins[charSkin_];
    const PlayerState& ps = player_.state();
    player.place = ps.pos;
    player.yaw = ps.yaw;
    player.speed = 1.0f;
    int wantClip = player.findClip(ps.speed > 0.1f ? "Run" : "Idle");
    if (wantClip < 0) wantClip = 0;
    if (wantClip != player.curClip) {
        player.curClip = wantClip;
        player.curTime = 0.0f;
        player.finished = false;
    }
    player.playing = true;
    player.finished = false;
    const bool animFrozen = paused_ || fade_.active();
    renderer_->updateSkinned(player, animFrozen ? 0.0f : dt);
    if (!animFrozen && player.curClip >= 0 &&
        player.curClip < static_cast<int>(player.animationClips().size()) &&
        player.finished) {
        const float dur = player.animationClips()[static_cast<size_t>(player.curClip)].duration;
        player.curTime = dur > 1.0e-5f ? std::fmod(player.curTime, dur) : 0.0f;
        player.playing = true;
        player.finished = false;
        renderer_->poseSkinned(player);
    }

    // ---- 受击闪白：逐 actor nodeTint（key = skin id / Shade assetId "actor_<id>"） ----
    for (auto it = actorHitFlash_.begin(); it != actorHitFlash_.end();) {
        if (it->second > 0.0f) {
            setNodeStyle("actor_" + it->first, glm::vec3(1.6f, 1.6f, 1.6f), glm::vec3(0.5f, 0.5f, 0.5f));
            ++it;
        } else {
            clearNodeStyle("actor_" + it->first);
            it = actorHitFlash_.erase(it);
        }
    }
}

void GameSession::applyFrameState(FrameState& st) const
{
    st.activeSceneGroup = activeSceneGroup_;
    st.partPoses = partPoses_;
    // M4：S2 室内水轮（净化后）/ 泵轮（联动水槽解开后）持续转动（绕 X 轴，枢轴来自 PART_*）。
    if (activeScene_ == "scene_watermill") {
        auto addSpin = [&](const char* node, bool active) {
            if (!active) return;
            auto pit = partPivots_.find(node);
            if (pit == partPivots_.end()) return;
            const glm::mat4 delta = glm::translate(glm::mat4(1.0f), pit->second) *
                                    glm::rotate(glm::mat4(1.0f), angleWatermillIndoor_, glm::vec3(1.0f, 0.0f, 0.0f)) *
                                    glm::translate(glm::mat4(1.0f), -pit->second);
            for (PartPose& pp : st.partPoses) {
                if (pp.node == node) {
                    pp.delta = delta;
                    return;
                }
            }
            st.partPoses.push_back(PartPose{node, delta});
        };
        addSpin("PART_WatermillInt_Wheel", save_.flags.count("boss:S2_sludge") > 0);
        addSpin("PART_WatermillInt_PumpWheel", puzzles_.isSolved("S2_tank"));
    }
    st.showEnemies = true;
    st.showCharacter = true;
    // 游戏模式 FrameState 归属（S5）：建筑解放 / 堡垒污染 / 水位 / 外景角度由会话统一驱动，
    // 不再取自查看器 ViewerState。
    for (int i = 0; i < kBuildings; ++i) st.clean[i] = clean_[i];
    for (int i = 0; i < kFortresses; ++i) st.corrupt[i] = corrupt_[i];
    // 潮闸堡水位只驱动 S5 室内（避免外景 tidegate.glb 的 PART_Bridge 被室内水位误抬）。
    st.tideLevel = (activeScene_ == "scene_tide_fort") ? tideLevel_ : 1;
    // M4：S5 潮闸堡水面（模型不含水面，按 ANCHOR_water_* 锚点放置；深沟水面随水位 0..4）。
    st.waterPlanes.clear();
    if (activeScene_ == "scene_tide_fort" && scene_) {
        glm::vec3 wpos(0.0f);
        const std::string ditchAnchor =
            "ANCHOR_water_ditch_TideFort_" + std::to_string(std::clamp(tideLevel_, 0, 4));
        if (anchorPosition(activeScene_, ditchAnchor, wpos)) {
            WaterPlane wp;
            wp.center = wpos;
            wp.halfSize = glm::vec2(12.0f, 4.0f);
            wp.color = glm::vec3(0.16f, 0.42f, 0.66f);
            wp.alpha = 0.62f;
            st.waterPlanes.push_back(wp);
        }
        if (anchorPosition(activeScene_, "ANCHOR_water_pool_TideFort_01", wpos)) {
            WaterPlane wp;
            wp.center = wpos;
            wp.halfSize = glm::vec2(12.0f, 9.0f);
            wp.color = glm::vec3(0.16f, 0.42f, 0.66f);
            wp.alpha = 0.55f;
            st.waterPlanes.push_back(wp);
        }
    }
    st.angleWindmill = angleWindmill_;
    st.angleWatermill = angleWatermill_;
    st.angleVane = angleVane_;
    st.nodeTints = nodeTints_;
    if (scene_) overlays_.apply(scene_->overlayNodes, st.overlayAlpha);

    // M2 最小 VFX：弹体 + 拖尾 / 通道前端 / 命中粒子 → 独立 glow 点精灵（不占 16 灯槽）。
    st.glowSprites.clear();
    const CombatSnapshot& cs = combat_.snapshot();
    for (const Projectile& p : cs.projectiles) {
        const glm::vec3 col = elementGlowColor(p.element);
        st.glowSprites.push_back(GlowSprite{p.pos, col, 0.55f});
        st.glowSprites.push_back(GlowSprite{p.pos - p.dir * 0.45f, col * 0.5f, 0.32f});
        st.glowSprites.push_back(GlowSprite{p.pos - p.dir * 0.9f, col * 0.25f, 0.2f});
    }
    if (cs.player.castPhase == CastPhase::Channeling) {
        const glm::vec3 col = elementGlowColor(cs.player.element);
        const glm::vec3 aim(-std::cos(camPitch_) * std::cos(camYaw_),
                            -std::cos(camPitch_) * std::sin(camYaw_), -std::sin(camPitch_));
        const glm::vec3 origin = player_.state().pos + glm::vec3(0.0f, 0.0f, 1.2f);
        st.glowSprites.push_back(GlowSprite{origin + aim * 1.6f, col, 0.9f});
        st.glowSprites.push_back(GlowSprite{origin + aim * 3.0f, col * 0.6f, 0.6f});
    }
    for (const VfxParticle& p : vfxParticles_) {
        const float k = std::max(0.0f, p.life / p.maxLife);
        st.glowSprites.push_back(GlowSprite{p.pos, p.color * k, p.size * (0.4f + 0.6f * k)});
    }
    // Shade 静态变体显隐：三变体节点只显示当前堡垒元素对应者，死亡 / 休眠后全部隐藏；
    // M3：位置随 ActorRuntime::spawn.pos 移动（ItemVisual::usePlace），飘动为 z 正弦（仅视觉）。
    st.itemVisuals.clear();
    // M5：hidePart 效果（烧毁的藤蔓 / 干草绳等）通过 ItemVisual 隐藏对应渲染节点（与碰撞禁用同步）。
    for (const std::string& node : hiddenParts_) {
        ItemVisual iv;
        iv.assetId = activeScene_;
        iv.nodeName = node;
        iv.visible = false;
        st.itemVisuals.push_back(std::move(iv));
    }
    const ActorRuntime& shadeActors = combat_.actors();
    for (const ShadeVisual& sv : shadeVisuals_) {
        bool dead = false;
        auto mit = actorAnimMode_.find(sv.actorId);
        if (mit != actorAnimMode_.end() && mit->second == 2) dead = true;
        bool hidden = dead;
        glm::vec3 place(0.0f);
        float yaw = 0.0f;
        bool found = false;
        for (int i = 0; i < shadeActors.count(); ++i) {
            if (shadeActors.spawn(i).id != sv.actorId) continue;
            const ActorSpawn& sp = shadeActors.spawn(i);
            place = sp.pos;
            yaw = sp.yaw;
            if (shadeActors.dormant(i)) hidden = true;
            found = true;
            break;
        }
        if (found) place.z += 0.12f + 0.08f * std::sin(simTime_ * 2.0f + place.x * 0.7f);
        // 变体节点列表来自 enemies.json variants（不再在代码里硬编码）。
        for (const std::string& node : combatData_.variantsOf("Shade")) {
            ItemVisual iv;
            iv.assetId = sv.assetId;
            iv.nodeName = node;
            iv.visible = !hidden && sv.variant == node;
            if (found) {
                iv.usePlace = true;
                iv.place = place;
                iv.yaw = yaw;
            }
            st.itemVisuals.push_back(iv);
        }
    }
    // M3/M4：守护者模型侧逐点护盾覆盖层（磨盘 OVERLAY_Roots_01..03）逐点隐藏
    //（ItemVisual 优先于 skinned overlayVisible）；泥沼怪整体壳 OVERLAY_SludgeShell 全破或击败后隐藏。
    if (boss_.configured() && boss_.guardian()) {
        const std::string guardianAsset = "actor_" + boss_.actorId();
        const bool allBroken = boss_.allRootsBroken();
        if (!boss_.def().shellOverlay.empty()) {
            ItemVisual shell;
            shell.assetId = guardianAsset;
            shell.nodeName = boss_.def().shellOverlay;
            shell.visible = !allBroken;
            st.itemVisuals.push_back(shell);
        }
        if (boss_.def().templateType == "millstone") {
            for (int r = 0; r < boss_.shieldCount(); ++r) {
                ItemVisual iv;
                iv.assetId = guardianAsset;
                iv.nodeName = "OVERLAY_Roots_0" + std::to_string(r + 1);
                iv.visible = !boss_.rootHidden(r);
                st.itemVisuals.push_back(iv);
            }
        }
        // 泥沼怪：护盾阶段在未破的护盾点上方画蓝色呼吸光点（瞄准提示；护盾点坐标由 syncBossScene 解析）。
        if (boss_.def().templateType == "sludge" && boss_.shieldWashing() && !boss_.windowOpen()) {
            for (int r = 0; r < boss_.shieldCount() && r < static_cast<int>(cfgShieldPoints_.size()); ++r) {
                if (boss_.rootHidden(r)) continue;
                const glm::vec3 pos = cfgShieldPoints_[static_cast<size_t>(r)] +
                                      glm::vec3(0.0f, 0.0f, 0.35f + 0.1f * std::sin(simTime_ * 3.0f + r));
                st.glowSprites.push_back(GlowSprite{pos, elementGlowColor(Element::Water) * 0.8f, 0.45f});
            }
        }
    }

    auto addPointLight = [&](const glm::vec3& pos, const glm::vec3& col, float radius, float glow) {
        if (st.lightCount >= kMaxPointLights) return;
        const int i = st.lightCount++;
        st.lightPos[i] = pos;
        st.lightColor[i] = col;
        st.lightRadius[i] = radius;
        st.lightGlowSize[i] = glow;
    };
    // M5：烽火塔外景解放态（clean[2]）火焰点光（#D9742B 线性色，存档/重载由 clean_[2] 恢复）。
    if (activeSceneGroup_ == 0 && clean_[2] && scene_) {
        glm::vec3 flamePos(0.0f);
        if (anchorPosition(activeScene_, "ANCHOR_flame", flamePos)) {
            addPointLight(flamePos, linearFireColor() * 4.5f, 34.0f, 6.5f);
        }
    }
    const SceneDef* def = world_.findScene(activeScene_);
    if (def && !def->isOutdoor()) {
        // Per-scene lighting preset (M1c): indoor scenes lower sun / ambient / fog and may
        // disable sun shadows; 7 ANCHOR_light_* point lights carry the lit interior.
        const EnvironmentPreset& env = def->env;
        st.sunColor *= env.sunScale;
        st.skyColor *= env.skyScale;
        st.groundColor *= env.groundScale;
        st.fogColor *= env.fogScale;
        st.fogDensity = env.fogDensity;
        st.shadowsEnabled = env.shadows;
        if (scene_) {
            for (const Anchor& a : scene_->anchors) {
                if (a.sceneGroup != activeSceneGroup_) continue;
                if (a.name.rfind("ANCHOR_light_", 0) != 0 || !a.hasColor) continue;
                if (st.lightCount >= kMaxPointLights) break;
                const int i = st.lightCount++;
                st.lightPos[i] = a.world;
                st.lightColor[i] = a.extrasColor * a.extrasIntensity;
                st.lightRadius[i] = a.extrasRadius > 0.0f ? a.extrasRadius : 10.0f;
                st.lightGlowSize[i] = 0.0f;
            }
        }
        // M5：室内火盆 / 灯座点光与发光（S3 谜题 / AshGuard 灯座；节点与锚点来自 targets.json）。
        if (scene_) {
            glm::vec3 p(0.0f);
            if (activeScene_ == "scene_cinder_ridge" && puzzles_.loaded()) {
                if (const PuzzleDef* pdef = findSceneSequencePuzzle()) {
                    const int litCount = puzzles_.isSolved(pdef->id)
                                             ? static_cast<int>(pdef->steps.size())
                                             : puzzles_.sequenceIndex(pdef->id);
                    for (int i = 0; i < litCount && i < static_cast<int>(pdef->steps.size()); ++i) {
                        const TargetDef* t = findTargetDef(pdef->steps[static_cast<size_t>(i)]);
                        if (t && !t->flameAnchor.empty() &&
                            anchorPosition(activeScene_, t->flameAnchor, p))
                            addPointLight(p, linearFireColor() * 4.0f, 10.0f, 1.6f);
                    }
                }
            } else if (activeScene_ == "scene_beacon") {
                // 一至三圈火盆 / 第四圈干草带与远端火盆：按已解谜题与 targets.json 火焰锚点。
                if (puzzles_.loaded()) {
                    for (const PuzzleDef& pdef : puzzleData_.puzzles()) {
                        if (pdef.scene != activeScene_ || pdef.type != "progress" ||
                            pdef.stepAction != "light" || pdef.steps.empty() ||
                            !puzzles_.isSolved(pdef.id))
                            continue;
                        const TargetDef* t = findTargetDef(pdef.steps[0]);
                        if (t && !t->flameAnchor.empty() &&
                            anchorPosition(activeScene_, t->flameAnchor, p))
                            addPointLight(p, linearFireColor() * 3.8f, 8.0f, 1.4f);
                    }
                    const PuzzleDef* spread = findSceneProgressPuzzleByAction("ignite_downwind");
                    if (spread && puzzles_.isSolved(spread->id) && !spread->steps.empty()) {
                        const TargetDef* hay = findTargetDef(spread->steps[0]);
                        if (hay && !hay->flameAnchor.empty() &&
                            anchorPosition(activeScene_, hay->flameAnchor, p))
                            addPointLight(p, linearFireColor() * 3.8f, 9.0f, 1.6f);
                    }
                }
                if (boss_.configured() && boss_.def().templateType == "ashguard") {
                    for (int i = 0; i < 4 && i < boss_.shieldCount(); ++i) {
                        const TargetDef* lamp = findShieldTarget(i);
                        if (boss_.rootHidden(i) && lamp &&
                            anchorPosition(activeScene_, lamp->anchor, p)) {
                            addPointLight(p, warmLampColor() * 3.0f, 10.0f, 1.5f);
                        }
                    }
                    if (boss_.defeated() &&
                        anchorPosition(activeScene_, "ANCHOR_enemy_guardian_Beacon_01", p)) {
                        addPointLight(p + glm::vec3(0.0f, 0.0f, 1.2f), warmLampColor() * 3.2f, 12.0f, 2.0f);
                    }
                }
            }
        }
    }
}

void GameSession::setNodeStyle(const std::string& key, glm::vec3 tint, glm::vec3 emissive)
{
    for (NodeTint& nt : nodeTints_) {
        if (nt.key == key) {
            nt.tint = tint;
            nt.emissive = emissive;
            return;
        }
    }
    nodeTints_.push_back(NodeTint{key, tint, emissive});
}

void GameSession::clearNodeStyle(const std::string& key)
{
    for (auto it = nodeTints_.begin(); it != nodeTints_.end();) {
        if (it->key == key) it = nodeTints_.erase(it);
        else ++it;
    }
}

void GameSession::clearNodeStyles()
{
    nodeTints_.clear();
}

bool GameSession::grantOrb(const std::string& orb)
{
    if (orb.empty()) return false;
    if (save_.orbs.find(orb) != save_.orbs.end()) return false;   // 幂等：不重复发放
    save_.orbs.insert(orb);
    std::string werr;
    if (!saveNow(werr)) return false;
    applyOrbCleanState();
    const std::string key = "toast.orb_" + orb;
    showToast(texts_.has(key) ? texts_.get(key) : ("获得宝珠：" + orb), 2.4f, 1);
    return true;
}

void GameSession::applyOrbCleanState()
{
    // 拥有宝珠 → 对应外景建筑切解放态（OVERLAY_* 隐藏、SEAL 点亮、可动件启动）。
    if (hasOrb("wind")) clean_[0] = true;
    if (hasOrb("water")) clean_[1] = true;
    if (hasOrb("fire")) clean_[2] = true;
    // 守护者已净化（读档 / 重进场景）：按 enemies.json 的 cleanBuilding 恢复对应外景解放态
    // （老磨盘 → clean[0] / 灰烬守卫 → clean[2]），不再在代码里硬编码场景 flag。
    for (const EnemyDef& ed : combatData_.enemies()) {
        const BossDef& bd = ed.boss;
        if (!bd.defined || bd.cleanBuilding < 0 || bd.cleanBuilding >= kBuildings ||
            bd.defeatFlag.empty())
            continue;
        if (save_.flags.count(bd.defeatFlag) > 0) clean_[bd.cleanBuilding] = true;
    }
}

bool GameSession::hasOrb(const std::string& orb) const
{
    return save_.orbs.find(orb) != save_.orbs.end();
}

bool GameSession::saveNow(std::string& error)
{
    error.clear();
    save_.currentScene = activeScene_;
    save_.checkpointId = checkpointId_;
    save_.hpHalf = hpHalf_;
    if (writeSaveAtomic(savePathFs_, save_, error)) {
        setSaveNotice("");
        return true;
    }
    setSaveNotice("存档写入失败：" + error);
    return false;
}

void GameSession::debugGrantAllOrbs()
{
    for (const SpellDef& s : magicData_.spells()) save_.orbs.insert(s.orb);
    applyOrbCleanState();
    std::string werr;
    if (saveNow(werr)) showToast("调试：已获得全部宝珠", 2.0f, 1);
}

bool GameSession::setPartValue(const std::string& node, float value)
{
    if (!parts_.setValue(node, value)) return false;
    refreshPartPoses();   // 同步 partPoses_（渲染）与 COL_PART_*（碰撞）
    return true;
}

bool GameSession::setPartEnabled(const std::string& partName, bool enabled)
{
    return collision_.setPartEnabled(partName, enabled);
}

void GameSession::setBuildingClean(int index, bool clean)
{
    if (index >= 0 && index < kBuildings) clean_[index] = clean;
}

void GameSession::setFortressCorrupt(int index, bool corrupt)
{
    if (index >= 0 && index < kFortresses) corrupt_[index] = corrupt;
}

void GameSession::setTideLevel(int level)
{
    tideLevel_ = std::clamp(level, 0, 4);
}

void GameSession::applyPuzzleEffects(bool restore)
{
    // 先落「已解」再应用效果：效果里可能含 grantOrb / diary / flag（各自写档），
    // 反序会在中途崩溃时留下「宝珠已发但谜题未记」的存档。
    bool newlySolved = false;
    for (const std::string& id : puzzles_.drainSolved()) {
        // restore 时补解的 chain（如异常存档缺 chain id）也记入 solvedPuzzles（不立即写盘）。
        if (save_.solvedPuzzles.insert(id).second && !restore) newlySolved = true;
    }
    if (newlySolved) {
        std::string werr;
        saveNow(werr);
    }
    for (const PuzzleEffect& e : puzzles_.drainEffects()) applyPuzzleEffect(e, restore);
}

void GameSession::applyPuzzleEffect(const PuzzleEffect& e, bool restore)
{
    if (e.op == "partMove") {
        if (!world_.findPart(e.target)) return;
        if (restore || e.duration <= 1.0e-5f) {
            partTweens_.erase(e.target);
            partPulses_.erase(e.target);
            pendingColDisable_.erase(e.target);
            setPartValue(e.target, e.value);
        } else {
            PartTween tw;
            tw.from = parts_.value(e.target);
            tw.to = e.value;
            tw.elapsed = 0.0f;
            tw.duration = e.duration;
            partTweens_[e.target] = tw;
            partPulses_.erase(e.target);
        }
    } else if (e.op == "hideOverlay") {
        overlays_.setHidden(e.target, true);
    } else if (e.op == "showOverlay") {
        overlays_.setHidden(e.target, false);
    } else if (e.op == "disableCol") {
        // 门/闸门升起补间进行中：碰撞延迟到补间结束（完全升起）再禁用，避免穿过半开的门。
        if (partTweens_.find(e.target) != partTweens_.end()) {
            pendingColDisable_.insert(e.target);
        } else {
            pendingColDisable_.erase(e.target);
            setPartEnabled(e.target, false);
        }
    } else if (e.op == "enableCol") {
        pendingColDisable_.erase(e.target);
        setPartEnabled(e.target, true);
    } else if (e.op == "hidePart") {
        hiddenParts_.insert(e.target);
    } else if (e.op == "showPart") {
        hiddenParts_.erase(e.target);
    } else if (e.op == "grantOrb") {
        grantOrb(e.target);
    } else if (e.op == "diary") {
        if (save_.diaries.insert(e.target).second) {
            if (!restore) showToast(texts_.get("toast.diary_read"), 2.0f, 1);
            std::string werr;
            saveNow(werr);
        }
    } else if (e.op == "toast") {
        if (!restore) showToast(texts_.get(e.target), 1.6f, 0);
    } else if (e.op == "flag") {
        const bool added = save_.flags.insert(e.target).second;
        // Boss 击败 flag → 按数据里的 cleanBuilding 解锁外景建筑（薄雾/晶簇等显隐由
        // texts.json 演出 endEffects 驱动，不在这里重复特判具体场景节点）。
        for (const EnemyDef& ed : combatData_.enemies()) {
            const BossDef& bd = ed.boss;
            if (bd.defined && bd.cleanBuilding >= 0 && bd.cleanBuilding < kBuildings &&
                bd.defeatFlag == e.target) {
                clean_[bd.cleanBuilding] = true;
            }
        }
        if (added) {
            std::string werr;
            saveNow(werr);
        }
    } else if (e.op == "cinematic") {
        if (!restore) startCinematic(e.target);
    }
}

void GameSession::advancePartTweens(float dt)
{
    for (auto it = partTweens_.begin(); it != partTweens_.end();) {
        PartTween& tw = it->second;
        tw.elapsed += dt;
        const float k = tw.duration > 1.0e-5f ? std::clamp(tw.elapsed / tw.duration, 0.0f, 1.0f) : 1.0f;
        const float s = k * k * (3.0f - 2.0f * k);
        setPartValue(it->first, tw.from + (tw.to - tw.from) * s);
        if (k >= 1.0f) {
            if (pendingColDisable_.erase(it->first) > 0) setPartEnabled(it->first, false);
            it = partTweens_.erase(it);
        } else {
            ++it;
        }
    }
}

void GameSession::resetPartPulses()
{
    // 脉冲是 0→1→0 的瞬时摆动；直接清表会让部件停在半途角度，先归零再清。
    for (const auto& kv : partPulses_) setPartValue(kv.first, 0.0f);
    partPulses_.clear();
}

bool GameSession::isLinkedPart(const std::string& node) const
{
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_) continue;
        for (const LinkedPartDef& lp : p.linkedParts) {
            if (lp.node == node) return true;
        }
    }
    return false;
}

void GameSession::syncLinkedParts()
{
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_ || p.linkedParts.empty()) continue;
        float src = -1.0f;
        if (p.type == "progress") {
            src = puzzles_.progressOf(p.id);
        } else if (p.type == "counter" && p.counterMax > 0) {
            // 计数 / counterMax × ratio：S5 浮桥 ratio 2.0 → 水位 2 时桥升满、≥3 保持顶（被水面淹没）。
            src = static_cast<float>(puzzles_.counterOf(p.id)) / static_cast<float>(p.counterMax);
        }
        if (src < 0.0f) continue;
        for (const LinkedPartDef& lp : p.linkedParts) {
            const float target = std::clamp(src * lp.ratio, 0.0f, 1.0f);
            if (std::fabs(parts_.value(lp.node) - target) > 1.0e-4f) setPartValue(lp.node, target);
        }
    }
}

void GameSession::syncTideLevel()
{
    if (!puzzles_.loaded()) return;   // 谜题状态未载入（headless / 异常路径）时不动水位
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (!p.drivesTide || p.scene != activeScene_) continue;
        const int level = std::clamp(puzzles_.counterOf(p.id), 0, 4);
        // ≥3 格桥头被淹：禁用浮桥碰撞，玩家踩上去会落入深沟（由 killZ 触发重生）。
        if (activeScene_ == "scene_tide_fort") collision_.setPartEnabled("PART_TideFortInt_Bridge", level <= 2);
        if (level == tideLevel_) continue;
        const bool rising = level > tideLevel_;
        tideLevel_ = level;
        save_.tideLevel = level;
        if (rising && level >= 3) showToast(texts_.get("toast.tide_high"), 2.2f, 1);
        std::string werr;
        saveNow(werr);
    }
}

void GameSession::startCinematic(const std::string& id)
{
    if (fade_.active() || cinematic_.active()) return;
    const CinematicDef* def = texts_.findCinematic(id);
    if (!def) {
        std::fprintf(stderr, "[game] cinematic %s not found\n", id.c_str());
        return;
    }
    if (def->scene != activeScene_) {
        std::fprintf(stderr, "[game] cinematic %s scene mismatch (%s != %s)\n", id.c_str(),
                     def->scene.c_str(), activeScene_.c_str());
        return;
    }
    std::vector<CinematicRuntime::Shot> shots;
    shots.reserve(def->shots.size());
    for (const CinematicShotDef& s : def->shots) {
        glm::vec3 pos(0.0f), look(0.0f);
        if (!anchorPosition(activeScene_, s.posAnchor, pos) ||
            !anchorPosition(activeScene_, s.lookAtAnchor, look)) {
            std::fprintf(stderr, "[game] cinematic %s: anchor missing (%s / %s)\n", id.c_str(),
                         s.posAnchor.c_str(), s.lookAtAnchor.c_str());
            return;
        }
        CinematicRuntime::Shot shot;
        shot.pos = pos;
        shot.lookAt = look;
        shot.moveIn = s.moveIn;
        shot.hold = s.hold;
        shot.subtitle = s.textKey.empty() ? std::string() : texts_.get(s.textKey);
        shot.textDelay = s.textDelay;
        shots.push_back(std::move(shot));
    }
    cinematic_.start(def->id, shots, def->skippable, def->letterbox);
    cinematicEndEffects_ = def->endEffects;
    input_.consumeEdges();
    player_.state().speed = 0.0f;
    player_.state().vel = glm::vec3(0.0f);
    promptText_.clear();
}

void GameSession::applyCinematicEndEffects(const std::string& id, bool restore)
{
    const CinematicDef* def = texts_.findCinematic(id);
    if (!def) return;
    for (const PuzzleEffectDef& d : def->endEffects) {
        PuzzleEffect e{d.op, d.target, d.value, d.duration};
        applyPuzzleEffect(e, restore);
    }
}

void GameSession::finishCinematic()
{
    const std::string id = cinematic_.id();
    const std::vector<PuzzleEffectDef> fx = cinematicEndEffects_;
    cinematicEndEffects_.clear();
    for (const PuzzleEffectDef& d : fx) {
        PuzzleEffect e{d.op, d.target, d.value, d.duration};
        applyPuzzleEffect(e, false);
    }
    applyPuzzleEffects(false);
    boss_.notifyCinematicFinished(id);
}

void GameSession::debugApplyPuzzleEffect(const PuzzleEffect& e, bool restore)
{
    applyPuzzleEffect(e, restore);
    syncSceneVisualState();
}

bool GameSession::overlayHidden(const std::string& node) const
{
    return overlays_.alphaFor(node) <= 0.0005f;
}

bool GameSession::interactionAvailable(const InteractionDef& in) const
{
    if (!in.requiresPuzzle.empty() && !puzzles_.isSolved(in.requiresPuzzle)) return false;
    if (!in.requiresFlag.empty() && save_.flags.find(in.requiresFlag) == save_.flags.end()) return false;
    bool hasAny = false;
    bool allTaken = true;
    if (!in.grantOrb.empty()) {
        hasAny = true;
        allTaken = allTaken && hasOrb(in.grantOrb);
    }
    if (!in.diaryKey.empty()) {
        hasAny = true;
        allTaken = allTaken && save_.diaries.count(in.diaryKey) > 0;
    }
    if (!in.solvePuzzle.empty()) {
        hasAny = true;
        allTaken = allTaken && puzzles_.isSolved(in.solvePuzzle);
    }
    if (hasAny && allTaken) return false;
    return true;
}

bool GameSession::runInteraction(const InteractionDef& in)
{
    if (!interactionAvailable(in)) return false;
    for (const PuzzleEffectDef& d : in.effects) {
        PuzzleEffect e{d.op, d.target, d.value, d.duration};
        applyPuzzleEffect(e, false);
    }
    if (!in.grantOrb.empty()) grantOrb(in.grantOrb);   // 幂等：已持有不再发放
    if (!in.diaryKey.empty()) {
        if (save_.diaries.insert(in.diaryKey).second) {
            std::string werr;
            saveNow(werr);
            showToast(texts_.get("toast.diary_read"), 1.8f, 1);
        }
        diaryOpen_ = true;
        diaryKey_ = in.diaryKey;
        promptText_.clear();
    }
    if (!in.solvePuzzle.empty()) {
        if (puzzles_.onInteract(in.solvePuzzle)) applyPuzzleEffects(false);
    }
    if (!in.teleportAnchor.empty()) {
        glm::vec3 dst(0.0f);
        if (anchorPosition(activeScene_, in.teleportAnchor, dst)) {
            dst += in.teleportOffset;
            player_.resetAt(dst, dst.z, player_.state().yaw);
            cameraInit_ = false;
        }
    }
    return true;
}

bool GameSession::debugRunInteraction(const std::string& id)
{
    const InteractionDef* in = puzzleData_.findInteraction(id);
    if (!in) return false;
    return runInteraction(*in);
}

void GameSession::debugMarkSolved(const std::string& id)
{
    if (save_.solvedPuzzles.insert(id).second) {
        std::string werr;
        saveNow(werr);
    }
    puzzles_.load(puzzleData_, save_.solvedPuzzles);
}

void GameSession::debugDefeatCaptain(const std::string& name)
{
    if (name.empty()) return;
    if (save_.defeatedCaptains.insert(name).second) {
        std::string werr;
        saveNow(werr);
    }
}

void GameSession::debugReloadPuzzles()
{
    // 与 applySceneSwitch 一致：counter 谜题（S5 水位）以存档 tideLevel 作为计数初值恢复。
    std::unordered_map<std::string, int> counterInit;
    for (const PuzzleDef& p : puzzleData_.puzzles())
        if (p.drivesTide) counterInit[p.id] = save_.tideLevel;
    puzzles_.load(puzzleData_, save_.solvedPuzzles, counterInit.empty() ? nullptr : &counterInit);
}

void GameSession::debugSyncPuzzles(const std::string& sceneId)
{
    const std::string saved = activeScene_;
    if (!sceneId.empty()) activeScene_ = sceneId;
    syncLinkedParts();
    syncTideLevel();
    activeScene_ = saved;
    // syncTideLevel 写档时会把临时场景名写入 save_.currentScene：恢复真实会话字段并重写。
    if (save_.currentScene != activeScene_) {
        std::string werr;
        saveNow(werr);
    }
}

void GameSession::debugHandleReaction(const ReactionEvent& e)
{
    handleReactionEvent(e);
}

void GameSession::debugSetActiveScene(const std::string& sceneId)
{
    activeScene_ = sceneId;
    if (const SceneDef* def = world_.findScene(sceneId)) activeSceneGroup_ = def->sceneGroup;
    else activeSceneGroup_ = 0;
}

void GameSession::debugRestoreActiveScene()
{
    hiddenParts_.clear();
    overlays_.clear();
    partTweens_.clear();
    pendingColDisable_.clear();
    for (bool& shown : ashLampToastShown_) shown = false;
    debugReloadPuzzles();
    if (puzzles_.loaded()) puzzles_.restoreScene(activeScene_);
    applyPuzzleEffects(true);
    syncSceneVisualState();
}

const TargetDef* GameSession::findTargetDef(const std::string& id) const
{
    for (const TargetDef& t : combatData_.targets())
        if (t.id == id) return &t;
    return nullptr;
}

const TargetDef* GameSession::findShieldTarget(int index) const
{
    if (!boss_.configured() || index < 0) return nullptr;
    const std::string& prefix = boss_.def().shieldTargetPrefix;
    if (prefix.empty()) return nullptr;
    for (const TargetDef& t : combatData_.targets()) {
        if (t.scene != activeScene_) continue;
        if (t.id.rfind(prefix, 0) != 0) continue;
        const std::string rest = t.id.substr(prefix.size());
        if (rest.empty() || rest.size() > 2 || rest.find_first_not_of("0123456789") != std::string::npos)
            continue;
        if (std::stoi(rest) - 1 == index) return &t;
    }
    return nullptr;
}

const PuzzleDef* GameSession::findSceneSequencePuzzle() const
{
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene == activeScene_ && p.type == "sequence") return &p;
    }
    return nullptr;
}

const PuzzleDef* GameSession::findSceneProgressPuzzleByAction(const std::string& action) const
{
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene == activeScene_ && p.type == "progress" && p.stepAction == action) return &p;
    }
    return nullptr;
}

const PuzzleDef* GameSession::findScenePuzzleByTarget(const std::string& targetId,
                                                      const std::string& stepAction) const
{
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_) continue;
        if (!stepAction.empty() && p.stepAction != stepAction) continue;
        if (std::find(p.steps.begin(), p.steps.end(), targetId) != p.steps.end()) return &p;
    }
    return nullptr;
}

std::size_t GameSession::sceneVisualStateHash() const
{
    if (activeScene_ != "scene_cinder_ridge" && activeScene_ != "scene_beacon") return 0;
    std::size_t h = 1469598103934665603ull;
    if (!puzzles_.loaded()) return h;
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_) continue;
        h ^= puzzles_.isSolved(p.id) ? 1u : 0u;
        h *= 1099511628211ull;
        if (p.type == "sequence") {
            h ^= static_cast<std::size_t>(puzzles_.sequenceIndex(p.id));
            h *= 1099511628211ull;
        }
    }
    return h;
}

void GameSession::syncSceneVisualState()
{
    if (activeScene_ == "scene_cinder_ridge") syncCinderBraziers();
    if (activeScene_ == "scene_beacon") {
        syncBeaconPuzzleVisuals();
        syncAshGuardLamps();
    }
}

void GameSession::syncCinderBraziers()
{
    if (!puzzles_.loaded()) return;
    const PuzzleDef* def = findSceneSequencePuzzle();
    if (!def) return;
    const bool solved = puzzles_.isSolved(def->id);
    const int litCount = solved ? static_cast<int>(def->steps.size())
                                : std::clamp(puzzles_.sequenceIndex(def->id), 0,
                                             static_cast<int>(def->steps.size()));
    // 灰烬覆盖层顺序取自谜题 resetEffects 的 showOverlay（数据驱动，不在代码里拼节点名）。
    std::vector<std::string> ashOverlays;
    for (const PuzzleEffectDef& fx : def->resetEffects)
        if (fx.op == "showOverlay") ashOverlays.push_back(fx.target);
    const int count = std::min(4, static_cast<int>(def->steps.size()));
    for (int i = 0; i < count; ++i) {
        const TargetDef* t = findTargetDef(def->steps[static_cast<size_t>(i)]);
        const std::string part = t ? t->part : std::string();
        const bool lit = i < litCount;
        if (i < static_cast<int>(ashOverlays.size())) overlays_.setHidden(ashOverlays[static_cast<size_t>(i)], lit);
        if (!part.empty()) {
            if (lit)
                setNodeStyle(part, glm::vec3(1.0f, 0.72f, 0.42f), linearFireColor() * 2.4f);
            else
                clearNodeStyle(part);
        }
    }
}

void GameSession::syncBeaconPuzzleVisuals()
{
    if (!puzzles_.loaded()) return;
    // 逐层火盆（含燃料）/ 干草带与远端火盆：部件名来自 targets.json 的 part / auxPart。
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_ || p.type != "progress" || p.steps.empty()) continue;
        const TargetDef* t = findTargetDef(p.steps[0]);
        if (!t) continue;
        const bool solved = puzzles_.isSolved(p.id);
        if (p.stepAction == "light") {
            if (!t->part.empty()) {
                if (solved)
                    setNodeStyle(t->part, glm::vec3(1.0f, 0.74f, 0.42f), linearFireColor() * 2.6f);
                else
                    clearNodeStyle(t->part);
            }
            if (!t->auxPart.empty()) {
                if (solved)
                    setNodeStyle(t->auxPart, glm::vec3(1.0f, 0.78f, 0.45f), linearFireColor() * 3.0f);
                else
                    clearNodeStyle(t->auxPart);
            }
        } else if (p.stepAction == "ignite_spread") {
            if (!t->part.empty()) {
                if (solved)
                    setNodeStyle(t->part, glm::vec3(1.0f, 0.68f, 0.36f), linearFireColor() * 2.2f);
                else
                    clearNodeStyle(t->part);
            }
        } else if (p.stepAction == "ignite_downwind") {
            if (!t->auxPart.empty()) {
                if (solved)
                    setNodeStyle(t->auxPart, glm::vec3(1.0f, 0.74f, 0.42f), linearFireColor() * 2.8f);
                else
                    clearNodeStyle(t->auxPart);
            }
        }
    }
}

void GameSession::syncAshGuardLamps()
{
    if (activeScene_ != "scene_beacon") return;
    const bool ash = boss_.configured() && boss_.def().templateType == "ashguard";
    if (!ash) return;
    for (int i = 0; i < 4 && i < boss_.shieldCount(); ++i) {
        const TargetDef* lamp = findShieldTarget(i);
        if (!lamp || lamp->part.empty()) continue;
        if (boss_.rootHidden(i))
            setNodeStyle(lamp->part, glm::vec3(1.0f, 0.82f, 0.48f), warmLampColor() * 2.4f);
        else
            clearNodeStyle(lamp->part);
    }
}

void GameSession::updateInteractionPrompt()
{
    promptText_.clear();
    if (diaryOpen_) return;
    const glm::vec3& pp = player_.state().pos;
    const InteractionDef* best = nullptr;
    float bestD = 1.0e9f;
    for (const ActiveInteraction& ai : sceneInteractions_) {
        if (!interactionAvailable(*ai.def)) continue;
        const float d = glm::length(horizontal2(pp, ai.pos));
        if (d > ai.def->radius || std::fabs(pp.z - ai.pos.z) > 2.6f) continue;
        if (d < bestD) {
            bestD = d;
            best = ai.def;
        }
    }
    if (best) promptText_ = texts_.get(best->promptKey);
}

void GameSession::syncCamera(glm::vec3& target, float& yaw, float& pitch, float& dist) const
{
    if (cinematic_.active()) {
        // 演出机位已 authored：直接按 camPos / lookAt 换算，绕过碰撞拉近。
        const CinematicFrame f = cinematic_.frame();
        const glm::vec3 d = f.camPos - f.lookAt;
        const float len = glm::length(d);
        target = f.lookAt;
        if (len > 1.0e-4f) {
            yaw = std::atan2(d.y, d.x);
            pitch = std::asin(std::clamp(d.z / len, -1.0f, 1.0f));
            dist = len;
        } else {
            yaw = camYaw_;
            pitch = camPitch_;
            dist = camEffDist_;
        }
        return;
    }
    target = camTarget_;
    yaw = camYaw_;
    pitch = camPitch_;
    dist = camEffDist_;
}

void GameSession::debugSetPosition(glm::vec3 pos)
{
    float z = pos.z;
    if (activeSceneGroup_ > 0) {
        float sup = z;
        glm::vec3 n;
        if (collision_.groundAt(pos.x, pos.y, z - 2.0f, z + 2.0f, sup, n)) z = sup;
    } else {
        z = terrain_.heightAt(pos.x, pos.y);
    }
    player_.resetAt(glm::vec3(pos.x, pos.y, z), z, player_.state().yaw);
    cameraInit_ = false;
}

void GameSession::drawHud() const
{
    const PlayerCombatState& pcs = combat_.snapshot().player;
    HudSnapshot snap;
    snap.hpHalf = pcs.hpHalf;
    snap.maxHpHalf = pcs.maxHpHalf;
    snap.hurtFlash = pcs.hurtFlash;
    snap.element = pcs.element;
    snap.hasOrb[0] = hasOrb("wind");
    snap.hasOrb[1] = hasOrb("water");
    snap.hasOrb[2] = hasOrb("fire");
    snap.cooldown = pcs.cooldown;
    snap.cooldownTotal = pcs.cooldownTotal;
    snap.castPhase = static_cast<int>(pcs.castPhase);
    snap.chargeTime = pcs.chargeTime;
    snap.channelTime = pcs.channelTime;
    if (const SpellDef* sp = magicData_.findSpell(elementName(pcs.element))) {
        snap.chargeThreshold = sp->charged.chargeTime;
        snap.channelDuration = sp->charged.activeDuration;
    }
    const SceneDef* def = world_.findScene(activeScene_);
    snap.sceneName = def ? def->name : activeScene_;
    snap.checkpoint = checkpointId_;
    snap.notice = (saveNoticeTime_ > 0.0f) ? saveNotice_ : std::string();
    snap.toast = (saveToast_ > 0.0f) ? saveToastText_ : std::string();
    snap.paused = paused_;
    snap.fadeAlpha = fade_.alpha();
    snap.prompt = promptText_;
    if (cinematic_.active()) {
        const CinematicFrame cf = cinematic_.frame();
        snap.subtitle = cf.subtitle;
        snap.letterbox = cf.letterbox;
        snap.prompt.clear();
        snap.sequenceProgress.clear();
    }
    if (diaryOpen_ && !diaryKey_.empty()) {
        snap.diaryTitle = texts_.get("ui.diary_title");
        snap.diaryText = texts_.get(diaryKey_);
    }
    // 序列谜题进度（当前场景首个未解 sequence）。
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_ || p.type != "sequence") continue;
        if (puzzles_.isSolved(p.id)) continue;
        snap.sequenceProgress = texts_.get("ui.bell_gate") + " " +
                                std::to_string(puzzles_.sequenceIndex(p.id)) + " / " +
                                std::to_string(p.steps.size());
        break;
    }
    snap.pos = player_.state().pos;
    snap.speed = player_.state().speed;
    snap.grounded = player_.state().grounded;
    game::drawHud(snap);
}

} // namespace game
