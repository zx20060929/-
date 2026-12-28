#include "game/session.h"

#include "game/glbscan.h"
#include "game/hud.h"
#include "game/spell_fx.h"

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
// G7：外景保存点（三座建筑门 / 三座堡垒门口）判定半径 —— 大于门触发半径，
// 因此玩家走向门口时先落保存点，死亡 / 落水后回到该入口而不是被送回村庄。
constexpr float kOutdoorCheckpointRadius = 6.0f;
constexpr float kOutdoorCheckpointZ = 6.0f;
constexpr float kFovPunchDeg = 3.0f;              // P6：元素反应 FOV 基准峰值 +3°
constexpr float kBloomPunchScale = 0.5f;          // P6：Bloom 峰值 = 用户当前基准 × 1.5
constexpr float kReactionPunchDuration = 0.45f;   // 峰值后平滑回落到用户设置的时长
constexpr float kReactionPunchCooldown = 0.12f;   // 连续反应触发最小间隔（防刷屏/叠加）
constexpr float kShoulderOffset = 1.15f;          // 越肩相机：室外目标点向右肩侧偏移（米）
constexpr float kShoulderOffsetIndoor = 0.65f;    // 室内收窄，避免相机贴墙
constexpr float kCameraNearMargin = 0.40f;        // 与透视投影 near=0.4 对齐，避免近裁剪面切墙
constexpr float kCameraProbeRadius = 0.38f;       // 相机防穿墙球半径（米；略小于角色胶囊半径 0.4）
constexpr float kCameraTargetMargin = 0.40f;      // 越肩目标点离墙余量（米；与角色胶囊半径一致，贴墙时目标退回头部）
constexpr float kCameraMinDistance = 0.03f;       // 最小相机距离，避免 lookAt(eye,target) 重合
constexpr float kCameraPlayerHideDist = 0.85f;    // 镜头贴脸时隐藏角色，避免看到模型内部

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

Sfx elementCastSfx(Element e)
{
    switch (e) {
        case Element::Wind: return Sfx::CastWind;
        case Element::Water: return Sfx::CastWater;
        case Element::Fire: return Sfx::CastFire;
    }
    return Sfx::CastFire;
}

Sfx elementHitSfx(Element e)
{
    switch (e) {
        case Element::Wind: return Sfx::HitWind;
        case Element::Water: return Sfx::HitWater;
        case Element::Fire: return Sfx::HitFire;
    }
    return Sfx::HitBody;
}

const char* elementNameZh(Element e)
{
    switch (e) {
        case Element::Wind: return "风";
        case Element::Water: return "水";
        case Element::Fire: return "火";
    }
    return "";
}

// A4：罗盘 / 目标文本用 sRGB 元素色（与 HUD 元素色一致）。
glm::vec3 elementHudColor(Element e)
{
    switch (e) {
        case Element::Wind: return glm::vec3(46.0f / 255.0f, 156.0f / 255.0f, 139.0f / 255.0f);
        case Element::Water: return glm::vec3(59.0f / 255.0f, 127.0f / 255.0f, 196.0f / 255.0f);
        case Element::Fire: return glm::vec3(217.0f / 255.0f, 116.0f / 255.0f, 43.0f / 255.0f);
    }
    return glm::vec3(1.0f);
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
    if (!ignitableData_.load(dataDir, magicData_, error)) return false;
    if (!combatData_.load(dataDir, magicData_, error)) return false;
    if (!loadPlayerAnimConfig(dataDir / "player_anim.json", playerAnimCfg_, error)) return false;
    {
        // 阶段 C：从 player_anim.json 派生三系基础 / 强化前摇，启用真实玩法前摇
        // （headless CombatRuntime 测试不设置，保持默认关闭的原行为）。
        CastWindupConfig wcfg;
        wcfg.enabled = true;
        for (int i = 0; i < 3; ++i) {
            const Element el = static_cast<Element>(i);
            wcfg.basic[i] = playerAnimCfg_.basicWindup(el);
            wcfg.charged[i] = playerAnimCfg_.chargedWindup(el);
        }
        combat_.setCastWindupConfig(wcfg);
    }
    if (!texts_.load(dataDir, error)) return false;
    if (!puzzleData_.load(dataDir, exportDir_, world_, combatData_, magicData_, &texts_, error)) return false;
    initExperienceSystems(dataDir);
    maxHpHalf_ = combatData_.player().maxHpHalf;
    parts_.init(world_);
    // G7：读独立道具包清单并按真实 glb 扫描校验节点 / 锚点引用（失败只关闭村庄恢复与收集，不阻断启动）。
    loadVillageData();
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
    player_.config().moveSpeed = combatData_.player().moveSpeed;

    bool validSave = false;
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
            validSave = (sd != nullptr);
            if (!sd) {
                setSaveNotice("存档场景无效，已回退新游戏：" + loaded.currentScene);
            } else if (sd->isOutdoor()) {
                save_ = loaded;
                save_.currentScene = sd->id;
                // G7：外景保存点需 bind 阶段按真实锚点解析（init 无 Scene），这里只保留合法 id。
                bool outCpOk = false;
                for (const std::string& c : sd->checkpoints)
                    if (c == save_.checkpointId) { outCpOk = true; break; }
                if (!outCpOk) save_.checkpointId.clear();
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

    // C7：新游戏 / --spawn 只重置进度；若磁盘已有存档，先读取其中的用户设置保留下来。
    if (startNew || hasSpawn) {
        SaveData prev;
        std::string serr;
        if (loadSave(savePathFs_, prev, serr) == SaveLoadResult::Ok) {
            save_.sensitivity = prev.sensitivity;
            save_.masterVolume = prev.masterVolume;
            save_.fovDeg = prev.fovDeg;
            save_.invertY = prev.invertY;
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
    // G7：心之碎片进度决定生命上限（4 枚 = 1 颗心），先按存档重建钱包再夹紧当前血量。
    shards_.restoreTotal(save_.heartShards);
    maxHpHalf_ = shards_.maxHpHalf(combatData_.player().maxHpHalf);
    if (hpHalf_ < 1) hpHalf_ = maxHpHalf_;
    if (hpHalf_ > maxHpHalf_) hpHalf_ = maxHpHalf_;
    // C7：读取用户设置（旧档缺省用默认值）。
    mouseSensitivity_ = std::clamp(save_.sensitivity, 0.3f, 2.5f);
    fovDeg_ = std::clamp(save_.fovDeg, 30.0f, 75.0f);
    invertY_ = save_.invertY;
    // 潮闸堡水位（S5）：init 即从存档恢复（headless 自检不走 bind / applySceneSwitch）。
    tideLevel_ = std::clamp(save_.tideLevel, 0, 4);
    sideTideLevel_ = std::clamp(save_.tideLevelB, 0, 4);
    s5SideBridgeAngleDeg_ = sideBridgePassableFor(tideLevel_, sideTideLevel_) ? 0.0f : 65.0f;
    s5SideBridgeLastOpen_ = sideBridgePassableFor(tideLevel_, sideTideLevel_);

    // B1 修复：--new / --spawn 立即原子覆盖旧存档。否则玩家在户外直接退出（不进门、不踩
    // checkpoint）时旧存档仍在，下次普通启动会读回旧进度，"新游戏"失效。
    if (startNew || hasSpawn) {
        // C7：新游戏 / --spawn 只重置进度，保留已读取（或存档中）的用户设置。
        const float keepSens = mouseSensitivity_;
        const float keepVol = save_.masterVolume;
        const float keepFov = fovDeg_;
        const bool keepInv = invertY_;
        save_ = defaultSave();
        save_.sensitivity = keepSens;
        save_.masterVolume = keepVol;
        save_.fovDeg = keepFov;
        save_.invertY = keepInv;
        save_.currentScene = world_.outdoorSceneId();
        save_.hpHalf = hpHalf_;
        std::string werr;
        if (!writeSaveAtomic(savePathFs_, save_, werr)) setSaveNotice("存档写入失败：" + werr);
    }
    applyOrbCleanState();
    // G7：无头自检不经 bind() / applySceneSwitch()，这里就按存档把村庄运行时（宝箱 / 村民 / 显隐）建好。
    syncVillageProgress(true);
    // §11.2：--new 新档进开场 3 镜头（待 bind 后播放）；标题菜单无 --new 时显示。
    hasSaveFile_ = validSave;
    titleMenu_ = (!startNew && !hasSpawn);
    // 先按原机制进入开场（headless 无场景时保持文本叙事）；bind() 有场景时切换为 3 镜头舞台演出。
    if (startNew && !hasSpawn) { beginStory("opening"); openingStagePending_ = true; }
    keepsakeScarf_ = save_.flags.count("keepsake:scarf") > 0;
    tk_.restoreFromSaveFlags(save_.flags);
    // G3：环境/风场/通用反应配置放在 init（而非 bind）加载，保证无头自检与正式 bind 路径一致可用。
    initGameplayEnvironment();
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

    // 阶段 B：初始化主角分层动画运行时（clip 名解析自角色 glb，配置来自 player_anim.json）。
    {
        SkinnedInstance& playerSkin = scene_->skins[charSkin_];
        std::vector<std::string> names;
        std::vector<float> durations;
        for (const AnimClip& clip : playerSkin.animationClips()) {
            names.push_back(clip.name);
            durations.push_back(clip.duration);
        }
        playerAnim_ = std::make_unique<PlayerAnimator>();
        std::string aerr;
        if (!playerAnim_->init(playerAnimCfg_, names, durations, aerr)) {
            error = "player animation: " + aerr;
            return false;
        }
        playerSkin.secondaryCfg = playerAnimCfg_.secondary;
        renderer_->resetSecondary(playerSkin);
    }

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
    nodeAssetId_.clear();

    // G7：外景独立玩法道具包（GP:village_outdoor — 房屋 / 村民 / 宝箱 / 梯田 / 商队与练习场）。
    // 只在 --game 侧加载：查看器与 --selftest 的 23 张截图与断言完全不受影响。
    // 必须在 applySceneSwitch 之前追加，否则 group 0 的 COL_GP_* 不会进入碰撞世界。
    for (const GameplayPackDef& gp : gameplayPacksForScene(world_.outdoorSceneId())) {
        const std::filesystem::path gpGlb = gameplayModelDir(exportDir_) / gp.file;
        std::string gpErr;
        if (!renderer_->loadGlb(*scene_, gp.assetId, gp.display, narrowPathAcp(gpGlb), glm::vec3(0.0f),
                                glm::vec3(0.0f), gp.sceneGroup, gpErr)) {
            error = "load gameplay pack " + std::string(gp.file) + " failed: " + gpErr;
            return false;
        }
    }
    collectPartPivots(0);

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
        // G7：上次存档停在外景保存点（堡垒 / 建筑入口）时，直接从该入口续玩。
        if (!save_.checkpointId.empty()) {
            glm::vec3 ap(0.0f);
            if (anchorPosition(world_.outdoorSceneId(), save_.checkpointId, ap)) {
                request.spawn = ap;
                request.anchorName = save_.checkpointId;
                initialSpawn_ = ap;
            }
        }
    }

    std::string serr;
    if (!applySceneSwitch(request, false, serr)) {
        error = serr;
        return false;
    }
    fade_.reset();
    transitionCooldown_ = 0.8f;
    combat_.debugSetHp(hpHalf_);   // 读档血量同步到战斗运行时
    // 轻量音效（资源缺失 / 无音频设备时自动降级静音，不影响游戏）。
    audio_.init(assetRoot_ / L"资源" / L"音效");
    applySettingsToRuntime();
    loadExperienceSceneAssets();
    if (openingStagePending_ || (storyActive_ && storyName_ == "opening")) {
        // 真实窗口路径：新档开场切换为 3 镜头舞台演出（§11.2）
        openingStagePending_ = false;
        storyActive_ = false;
        storyName_.clear();
        storyLineKeys_.clear();
        storyLine_ = 0;
        storyLineTime_ = 0.0f;
        startOpeningStaging();
    }
    std::printf("[audio] sfx loaded %d/%d, bgm generated %d/%d, ready=%d\n", audio_.loadedCount(),
                kSfxCount, audio_.bgmLoadedCount(), kBgmTrackCount, audio_.ready() ? 1 : 0);
    std::fflush(stdout);
    return true;
}

bool GameSession::anchorPosition(const std::string& sceneId, const std::string& anchorName,
                                 glm::vec3& out) const
{
    const SceneDef* def = world_.findScene(sceneId);
    if (def && scene_) {
        const Anchor* a = scene_->findAnchor(def->sceneGroup, anchorName);
        if (a) {
            out = a->world;
            return true;
        }
    }
    auto it = debugAnchors_.find(sceneId + "/" + anchorName);
    if (it != debugAnchors_.end()) {
        out = it->second;
        return true;
    }
    return false;
}

void GameSession::collectPartPivots(int group)
{
    if (!scene_) return;
    for (const DrawItem& it : scene_->items) {
        if (it.sceneGroup != group || it.nodeName.empty()) continue;
        // G7：记录节点归属的 assetId —— 独立道具包与场景原生 glb 同组渲染，显隐必须按真实 assetId 下发。
        nodeAssetId_[it.nodeName] = it.assetId;
        if (it.isPart) partPivots_[it.nodeName] = it.pivot;
    }
}

void GameSession::spawnActorsForScene(const SceneDef& def)
{
    if (!scene_ || !renderer_) return;
    for (const SceneActorDef& actor : def.actors) {
        if (actor.glb.empty()) continue;
        // 幂等：外景重复进入 / 室内重载时不重复加载同一 actor 模型。
        if (actorSkins_.count(actor.id) > 0) continue;
        if (actor.kind == "Shade" && scene_->assetById.count("actor_" + actor.id) > 0) continue;
        glm::vec3 place(0.0f);
        if (actor.hasPosition) {
            place = actor.position;
            if (def.isOutdoor()) place.z = terrain_.heightAt(place.x, place.y);
        } else {
            const Anchor* anchor = scene_->findAnchor(def.sceneGroup, actor.anchor);
            if (!anchor) {
                std::fprintf(stderr, "[game] actor %s: spawn anchor %s missing\n", actor.id.c_str(),
                             actor.anchor.c_str());
                continue;
            }
            place = anchor->world;
        }
        const std::filesystem::path p = exportDir_ / actor.glb;
        std::string lerr;
        if (actor.kind == "Shade") {
            // Shade 是静态三变体 glb（无骨骼 / 无 clip）：一次 loadGlb 加载三个变体节点，
            // 由 applyFrameState 的 ItemVisual 只显示当前堡垒元素对应的那个变体。
            const std::string assetId = "actor_" + actor.id;
            if (!renderer_->loadGlb(*scene_, assetId, actor.display, narrowPathAcp(p), place,
                                    glm::vec3(1.0f), def.sceneGroup, lerr)) {
                std::fprintf(stderr, "[game] shade %s: load failed: %s\n", actor.id.c_str(), lerr.c_str());
            }
            continue;
        }
        const int idx = renderer_->loadSkinned(*scene_, "actor_" + actor.id, narrowPathAcp(p), place, false,
                                               lerr);
        if (idx < 0) {
            std::fprintf(stderr, "[game] actor %s: load failed: %s\n", actor.id.c_str(), lerr.c_str());
            continue;
        }
        SkinnedInstance& in = scene_->skins[idx];
        in.sceneGroup = def.sceneGroup;
        in.visible = true;
        in.overlayVisible = world_.actorOverlay(actor.id);
        in.place = place;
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
    if (!scanSceneWithGameplayPacks(exportDir_, *def, scan, serr)) {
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
    // G5：追加加载该场景的独立玩法道具包（S4 导风口弯管 / S5 第二水道吊桥与阀门）。
    // loadGlb 只追加不卸载，loadedScenes_ 保证每场景只进一次。
    for (const GameplayPackDef& gp : gameplayPacksForScene(def->id)) {
        const std::filesystem::path gpGlb = gameplayModelDir(exportDir_) / gp.file;
        if (!renderer_->loadGlb(*scene_, gp.assetId, gp.display, narrowPathAcp(gpGlb), glm::vec3(0.0f),
                                glm::vec3(0.0f), gp.sceneGroup, lerr)) {
            sceneLoadFailures_[sceneId] = 5.0f;
            error = "load gameplay pack " + std::string(gp.file) + " failed: " + lerr;
            return false;
        }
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
    if (!def) return;
    // G7：外景没有 parts.json 部件，但独立道具包有宝箱盖 / 梯田水面 / 村民部位等运行时位姿。
    if (def->isOutdoor()) {
        applyVillagePoses();
        return;
    }
    const bool tideScene = (activeScene_ == "scene_tide_fort");
    for (const PartDef* pd : world_.partsForScene(activeScene_)) {
        float v = parts_.value(pd->node);
        if (reverseParts_.find(pd->node) != reverseParts_.end()) v = -v;
        glm::vec3 pivot(0.0f);
        auto pit = partPivots_.find(pd->node);
        if (pit != partPivots_.end()) pivot = pit->second;
        glm::mat4 delta = PartStates::computeDelta(*pd, pivot, v);
        // G5：排水阀从北岸 (9.58,52.9) 迁至出发南岸 (-5.5,42.8) 保证 14m 内无遮挡可达（视觉与 target offset 一致）。
        if (tideScene && pd->node == "PART_TideFortInt_Valve_Drain") {
            const glm::mat4 r = glm::rotate(glm::mat4(1.0f), glm::radians(360.0f * v),
                                           glm::vec3(1.0f, 0.0f, 0.0f));
            delta = glm::translate(glm::mat4(1.0f), envData_.s5DrainSouthPos) * r *
                    glm::translate(glm::mat4(1.0f), -envData_.s5DrainNativePos);
            partPoses_.push_back(PartPose{pd->node, delta});
        } else if (std::fabs(v) > 1.0e-6f) {
            partPoses_.push_back(PartPose{pd->node, delta});
        }
        if (!pd->col.empty()) collision_.setPartDelta(pd->node, delta);
    }
    if (tideScene) {
        // G5 副吊桥：绕南岸铰链抬起（65°）或放平（0°，通行）——渲染与 COL_PART_ 碰撞同矩阵。
        const glm::mat4 hinge = glm::translate(glm::mat4(1.0f), envData_.s5SideBridgeHinge);
        const glm::mat4 bridgeDelta = hinge *
            glm::rotate(glm::mat4(1.0f), glm::radians(s5SideBridgeAngleDeg_), glm::vec3(1.0f, 0.0f, 0.0f)) *
            glm::translate(glm::mat4(1.0f), -envData_.s5SideBridgeHinge);
        partPoses_.push_back(PartPose{"PART_GP_S5_SideBridge", bridgeDelta});
        collision_.setPartDelta("PART_GP_S5_SideBridge", bridgeDelta);
        // 副水道水位刻度柱：绕底枢轴按 B/4 伸缩。
        const float sz = 0.12f + 0.88f * static_cast<float>(std::clamp(sideTideLevel_, 0, 4)) / 4.0f;
        const glm::mat4 piv = glm::translate(glm::mat4(1.0f), envData_.s5LevelBPivot);
        const glm::mat4 colDelta = piv * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, sz)) *
                                   glm::translate(glm::mat4(1.0f), -envData_.s5LevelBPivot);
        partPoses_.push_back(PartPose{"PART_GP_S5_LevelB_Column", colDelta});
    }
}

void GameSession::restoreWatermillLiftIfNeeded(const glm::vec3& spawnPos)
{
    if (activeScene_ != "scene_watermill") return;
    if (!puzzles_.isSolved("S2_well") && !puzzles_.isSolved("S2_trough")) return;
    const std::string part = "PART_WatermillInt_FloatPlatform";
    partTweens_.erase(part);
    partPulses_.erase(part);
    pendingColDisable_.erase(part);
    // G4 自动浮台：一层重生/读档停靠在 floor1 登船位 0.4815（顶面 z≈0），二层重生停靠在 1.0（顶面 z≈7），杜绝软锁。
    const float v = (spawnPos.z >= 3.0f) ? 1.0f : 0.4815f;
    s2LiftCtrl_.reset(v);
    parts_.setValue(part, v);
    refreshPartPoses();
}

void GameSession::initBuildingAutomationForScene(const std::string& sceneId)
{
    if (sceneId == "scene_windmill") {
        const float startV = (player_.state().pos.z >= 3.0f && puzzles_.isSolved("S1_lift")) ? 1.0f : 0.0f;
        s1LiftCtrl_.reset(startV);
        parts_.setValue("PART_Lift", startV);
        s1LiftPowerDemoDone_ = puzzles_.isSolved("S1_lift");
        s1CrateValue_ = puzzles_.isSolved("S1_crate") ? 1.0f : puzzles_.progressOf("S1_crate");
        parts_.setValue("PART_Crate", s1CrateValue_);
        refreshPartPoses();
        const float ang = glm::radians(170.0f + (45.0f - 170.0f) * s1CrateValue_);
        combat_.moveReactionTargetCenter("S1_crate",
            glm::vec3(7.5f * std::cos(ang), 7.5f * std::sin(ang), 7.72f));
    } else if (sceneId == "scene_watermill") {
        const float bottomV = 0.4815f;
        float startV = bottomV;
        if (puzzles_.isSolved("S2_trough")) {
            startV = (player_.state().pos.z >= 3.0f) ? 1.0f : bottomV;
        } else {
            startV = bottomV * puzzles_.progressOf("S2_trough");
        }
        s2LiftCtrl_.reset(startV);
        parts_.setValue("PART_WatermillInt_FloatPlatform", startV);
        s2CrateValue_ = puzzles_.isSolved("S2_tank") ? 1.0f : puzzles_.progressOf("S2_tank");
        parts_.setValue("PART_WatermillInt_FloatCrate", s2CrateValue_);
        refreshPartPoses();
    }
}

void GameSession::tickBuildingAutomation(float dt)
{
    if (!(dt > 0.0f)) return;
    if (activeScene_ == "scene_windmill") {
        // 1) 升降台：叶片满 S1_vane → chain 自动解开 S1_lift（通电去根须）。首次通电演示升台一次；
        // 之后玩家站上平台停留即自动升降，停在高处时玩家在一层井口附近自动召台下行接人（全程无 E、无瞬移）。
        const bool liftPowered = puzzles_.isSolved("S1_lift");
        if (liftPowered && !s1LiftPowerDemoDone_) {
            s1LiftPowerDemoDone_ = true;
            if (s1LiftCtrl_.value < 0.05f) s1LiftCtrl_.requestTarget(1.0f);
        }
        const float prevLiftV = s1LiftCtrl_.value;
        const float prevLiftTopZ = 7.0f * prevLiftV;
        s1LiftCtrl_.tick(dt, liftPowered, 0.0f, 1.0f, 0.0f, 7.0f,
                         glm::vec2(-8.0f, 0.0f), glm::vec2(1.9f, 1.9f),
                         player_.state().pos, 2.4f, 0.65f);
        const float liftV = s1LiftCtrl_.value;
        parts_.setValue("PART_Lift", liftV);
        const float newLiftTopZ = 7.0f * liftV;
        const bool onLift = std::fabs(player_.state().pos.x - (-8.0f)) <= 1.95f &&
                            std::fabs(player_.state().pos.y - 0.0f) <= 1.95f &&
                            std::fabs(player_.state().pos.z - prevLiftTopZ) <= 0.45f;
        if (std::fabs(newLiftTopZ - prevLiftTopZ) > 0.0f && onLift) {
            player_.state().pos.z += (newLiftTopZ - prevLiftTopZ);
            if (player_.state().vel.z < 0.0f) player_.state().vel.z = 0.0f;
        }

        // 2) 轨道木箱：wind push 进度连续驱动 arc(170°→45°, r=7.5) 滑动，烧掉隐藏期间停住，重生回起点。
        const ReactionTargetState* crateSt = reactionWorld_.findState("S1_crate");
        const bool crateBurningOut = crateSt && crateSt->crateBurned;
        const float targetP = puzzles_.isSolved("S1_crate") ? 1.0f : puzzles_.progressOf("S1_crate");
        if (!crateBurningOut) {
            s1CrateValue_ += (targetP - s1CrateValue_) * std::clamp(dt * 6.0f, 0.0f, 1.0f);
            if (std::fabs(targetP - s1CrateValue_) < 0.001f) s1CrateValue_ = targetP;
        }
        parts_.setValue("PART_Crate", s1CrateValue_);
        refreshPartPoses();

        const float ang = glm::radians(170.0f + (45.0f - 170.0f) * s1CrateValue_);
        const glm::vec3 crateCenter(7.5f * std::cos(ang), 7.5f * std::sin(ang), 7.72f);
        combat_.moveReactionTargetCenter("S1_crate", crateCenter);
        // 已解谜跨场景恢复时把压板状态对齐（effect partMove 恢复已处理，这里兜底直接保持 1）。
        if (puzzles_.isSolved("S1_crate")) parts_.setValue("PART_Plate", 1.0f);
    } else if (activeScene_ == "scene_watermill") {
        // 1) 一层：冲淤泥进度即水位浮点 → 浮台从井底随水位浮起；S2_trough 完成后 S2_well chain 自动接通二层自动升降。
        const float bottomV = 0.4815f;
        const auto topZOf = [](float v) { return -6.49f + 13.5f * v; };
        const float prevTopZ = topZOf(s2LiftCtrl_.value);
        if (!puzzles_.isSolved("S2_trough")) {
            const float targetV = bottomV * puzzles_.progressOf("S2_trough");
            const float step = std::clamp(dt * 0.4f, 0.0f, 1.0f);
            s2LiftCtrl_.value += (targetV - s2LiftCtrl_.value) * step;
            if (std::fabs(targetV - s2LiftCtrl_.value) < 0.0005f) s2LiftCtrl_.value = targetV;
            s2LiftCtrl_.reset(s2LiftCtrl_.value);
        } else {
            s2LiftCtrl_.tick(dt, true, bottomV, 1.0f, topZOf(bottomV), topZOf(1.0f),
                             glm::vec2(-8.0f, 0.0f), glm::vec2(1.9f, 1.9f),
                             player_.state().pos, 2.4f, 0.7f);
        }
        const float fpV = s2LiftCtrl_.value;
        parts_.setValue("PART_WatermillInt_FloatPlatform", fpV);
        const float newTopZ = topZOf(fpV);
        if (std::fabs(newTopZ - prevTopZ) > 0.0f &&
            std::fabs(player_.state().pos.x - (-8.0f)) <= 1.95f &&
            std::fabs(player_.state().pos.y - 0.0f) <= 1.95f &&
            std::fabs(player_.state().pos.z - prevTopZ) <= 0.5f) {
            player_.state().pos.z += (newTopZ - prevTopZ);
            if (player_.state().vel.z < 0.0f) player_.state().vel.z = 0.0f;
        }

        // 2) 二层左槽有水（S2_tank 进度）→ 右槽浮箱连续浮起；满水后 S2_switch chain 自动压开关、开核心门。
        const float targetC = puzzles_.isSolved("S2_tank") ? 1.0f : puzzles_.progressOf("S2_tank");
        s2CrateValue_ += (targetC - s2CrateValue_) * std::clamp(dt * 5.0f, 0.0f, 1.0f);
        if (std::fabs(targetC - s2CrateValue_) < 0.001f) s2CrateValue_ = targetC;
        parts_.setValue("PART_WatermillInt_FloatCrate", s2CrateValue_);
        refreshPartPoses();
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
    bgmCombatHold_ = 0.0f;
    bgmBossHold_ = 0.0f;

    collision_.clear();
    collision_.build(scene_->colMeshes, activeSceneGroup_, def->openings, def->colPatches);
    cameraCollision_.clear();
    if (indoor) cameraCollision_.build(scene_->cameraMeshes, activeSceneGroup_);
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
    // 部件值必须先归零再重放「已解」效果：否则未解谜题或半途离开的补间会把旧位姿带进新场景
    // （如升降台/核心门停在半途，谜题状态却是未解），造成视觉与碰撞和谜题状态不一致。
    parts_.reset();
    overlays_.clear();
    hiddenParts_.clear();
    partTweens_.clear();
    partPulses_.clear();
    pendingColDisable_.clear();
    cameraHiddenSkins_.clear();   // actorSkins_ 由后续 syncCombatScene 重绑，visible 由 updateActiveActors 重算
    refreshPartPoses();
    for (bool& shown : ashLampToastShown_) shown = false;
    // 体验优化：切场景清空脱手场/蓄力/墨迹、重置骑帚与牵星线状态、应用待生效门外锁存。
    fieldSys_.clearAll();
    fieldCharge_.reset();
    lastCloudCountSeen_ = 0;
    meteorWarnings_.clear();
    libPortalPos_ = glm::vec3(0.0f);
    libPortalScene_.clear();
    tk_.clearSceneRuntime();
    tk_.restoreFromSaveFlags(save_.flags);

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
        save_.currentScene = activeScene_;
        // G7：读档回到外景保存点时保留该 id；从室内走回外景（不带 anchorName）仍按原逻辑清空。
        checkpointId_ = request.anchorName;
        save_.checkpointId = request.anchorName;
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
    camPitch_ = 0.22f;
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
    actorHitFlash_.clear();
    clearNodeStyles();
    resetCombatFeedbackState();
    if (def->isOutdoor()) spawnActorsForScene(*def);   // D1：外景野外敌人（幂等）
    syncCombatScene(*def);
    // A1 室内保险：若以无宝珠状态进入守护者场景（旧存档 / 调试），开场提示需要对应强化魔法。
    if (!def->isOutdoor() && !def->element.empty() &&
        !hasOrb(def->element) && (def->element == "wind" || def->element == "water" || def->element == "fire")) {
        bool hasGuardian = false;
        for (const SceneActorDef& actor : def->actors)
            if (actor.role == "boss") hasGuardian = true;
        if (hasGuardian) {
            const std::string key = "toast.need_orb_" + def->element;
            if (texts_.has(key)) showToast(texts_.get(key), 2.6f, 1);
        }
    }
    // M3 谜题：载入已解集合 + 幂等重放已解谜题效果（门保持开启 / OVERLAY 保持隐藏）。
    // counter 谜题（S5 水位）以存档 tideLevel 作为计数初值恢复。
    std::unordered_map<std::string, int> counterInit;
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.drivesTide && p.scene == activeScene_) counterInit[p.id] = save_.tideLevel;
        if (p.id == "S5_side_water" && p.scene == activeScene_) counterInit[p.id] = save_.tideLevelB;
    }
    puzzles_.load(puzzleData_, save_.solvedPuzzles, counterInit.empty() ? nullptr : &counterInit);
    tideLevel_ = std::clamp(save_.tideLevel, 0, 4);
    sideTideLevel_ = std::clamp(save_.tideLevelB, 0, 4);
    s5SideBridgeAngleDeg_ = sideBridgePassableFor(tideLevel_, sideTideLevel_) ? 0.0f : envData_.s5SideBridgeRaisedDeg;
    s5SideBridgeLastOpen_ = sideBridgePassableFor(tideLevel_, sideTideLevel_);
    puzzles_.restoreScene(activeScene_);
    applyPuzzleEffects(true);
    syncLinkedParts();
    syncTideLevel();
    if (indoor) restoreWatermillLiftIfNeeded(player_.state().pos);
    syncSceneVisualState();
    syncGameplayScene(*def);
    // M3 E 交互点：解析当前场景交互锚点（含可选 offset）或 M6 数据化世界坐标 position。
    sceneInteractions_.clear();
    for (const InteractionDef& in : puzzleData_.interactions()) {
        if (in.scene != activeScene_) continue;
        glm::vec3 ipos(0.0f);
        if (in.hasPosition) {
            ipos = in.position;
            if (def->isOutdoor()) ipos.z = terrain_.heightAt(ipos.x, ipos.y);
        } else {
            if (!anchorPosition(activeScene_, in.anchor, ipos)) continue;
            ipos += in.offset;
        }
        sceneInteractions_.push_back(ActiveInteraction{&in, ipos});
    }
    promptText_.clear();
    clearLockOn();   // G8：切场景（含进出堡垒 / 重生传送）解除锁定
    diaryOpen_ = false;
    diaryKey_.clear();
    dialogueOpen_ = false;
    dialogueId_.clear();
    dialogueReplyOption_ = -1;
    wheel_.reset();
    updateActiveActors(0.0f);
    return true;
    // 体验优化：切场景后骑帚强制收起（落地不跨场景存档），并应用一次性的门外锁存。
    broom_.reset(player_.state().pos);
    tk_.restoreFromSaveFlags(save_.flags);
    if (!pendingDisarmDoorId_.empty()) {
        disarmDoorId_ = pendingDisarmDoorId_;
        pendingDisarmDoorId_.clear();
    }
    combat_.debugSetHp(hpHalf_);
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

void GameSession::startDeathSequence(const std::string& toastText)
{
    if (deathSequenceActive_) return;
    deathSequenceActive_ = true;
    deathTimer_ = 0.8f;
    deathToast_ = toastText;
    ++deathCount_;
    wheel_.reset();
    combat_.cancelPendingGesture();
    promptText_.clear();
}

bool GameSession::debugAdvanceDeathSequence(float dt)
{
    if (!deathSequenceActive_ || paused_) return false;
    deathTimer_ -= dt;
    if (deathTimer_ <= 0.0f) {
        deathSequenceActive_ = false;
        triggerRespawn(deathToast_);
        return true;
    }
    return false;
}

void GameSession::debugSetSettings(float sens, float vol, float fov, bool invert)
{
    mouseSensitivity_ = std::clamp(sens, 0.3f, 2.5f);
    fovDeg_ = std::clamp(fov, 30.0f, 75.0f);
    invertY_ = invert;
    audio_.setMasterVolume(std::clamp(vol, 0.0f, 1.0f));
    save_.sensitivity = mouseSensitivity_;
    save_.masterVolume = std::clamp(vol, 0.0f, 1.0f);
    save_.fovDeg = fovDeg_;
    save_.invertY = invertY_;
    std::string werr;
    saveNow(werr);
}

void GameSession::returnToTitleFromEnding()
{
    // 同时服务终章摘要与暂停菜单「返回标题」：清理所有可能跨标题残留的模态/过渡状态。
    if (cinematic_.active()) cinematic_.skip();
    storyActive_ = false;
    storyName_.clear();
    storyLineKeys_.clear();
    storyLine_ = 0;
    storyLineTime_ = 0.0f;
    dialogueOpen_ = false;
    diaryOpen_ = false;
    diaryKey_.clear();
    wheel_.reset();
    bgmCombatHold_ = 0.0f;
    bgmBossHold_ = 0.0f;
    if (deathSequenceActive_ || hpHalf_ < 1) {
        deathSequenceActive_ = false;
        deathTimer_ = 0.0f;
        hpHalf_ = maxHpHalf_;
        combat_.debugSetHp(hpHalf_);
    }
    deathSequenceActive_ = false;
    deathTimer_ = 0.0f;
    pendingPauseAction_ = 0;
    pendingTitleAction_ = 0;
    promptText_.clear();
    settingsDirty_ = false;
    pendingEndingTitle_ = false;
    endingSummary_ = false;
    endingSummaryTime_ = 0.0f;
    titleMenu_ = true;
    paused_ = false;
    hasSaveFile_ = true;
    moveGate_.lock();
    std::string werr;
    saveNow(werr);
    input_.consumeEdges();
}

void GameSession::triggerRespawn(const std::string& toastText)
{
    deathSequenceActive_ = false;
    deathTimer_ = 0.0f;
    wheel_.reset();
    bgmCombatHold_ = 0.0f;
    bgmBossHold_ = 0.0f;
    moveGate_.lock();   // PT-05：重生后先松开方向键，避免按住 W 连续掉进同一个水池
    hpHalf_ = maxHpHalf_;
    save_.hpHalf = hpHalf_;
    resetPartPulses();
    actorHitFlash_.clear();
    clearNodeStyles();
    resetCombatFeedbackState();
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
    // 已解谜题需要重新排队其效果，否则 applyPuzzleEffects(true) 没有可恢复项，
    // 死亡时正在补间的门/浮台可能停在半途（如 S2 浮台停二层后回一层）。
    puzzles_.restoreScene(activeScene_);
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
        restoreWatermillLiftIfNeeded(spawn);
        beginTransition(activeScene_, anchor, spawn, kYawNorth, true);
    } else {
        glm::vec3 spawn(0.0f, 0.0f, terrain_.heightAt(0.0f, 0.0f));
        if (const Landmark* lm = terrain_.findLandmark("village"))
            spawn = glm::vec3(lm->x, lm->y, terrain_.heightAt(lm->x, lm->y));
        // G7：外景有有效保存点时回到该入口（建筑门 / 堡垒门口），否则回村庄出生点。
        std::string anchor;
        if (def) {
            for (const std::string& cp : def->checkpoints) {
                if (cp != checkpointId_) continue;
                glm::vec3 ap(0.0f);
                if (anchorPosition(activeScene_, cp, ap)) {
                    spawn = ap;
                    anchor = cp;
                }
                break;
            }
        }
        beginTransition(world_.outdoorSceneId(), anchor, spawn, kYawSouth, false);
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
        // G7：外景保存点（走过即存）——先于门触发处理，进门前的最后一次写档就是该入口。
        for (const std::string& cp : def->checkpoints) {
            const Anchor* a = scene_->findAnchor(def->sceneGroup, cp);
            if (!a) continue;
            const float dist = glm::length(horizontal2(pos, a->world));
            if (dist > kOutdoorCheckpointRadius || std::fabs(pos.z - a->world.z) > kOutdoorCheckpointZ)
                continue;
            applyCheckpoint(cp);
            break;
        }
        // A1：统一走纯逻辑门触发解析（含宝珠门控 / disarm 锁存 / 提示节流）。
        const DoorTriggerHit hit = resolveOutdoorDoorTrigger(
            *def, pos, disarmDoorId_, hasOrb("wind"), hasOrb("water"), hasOrb("fire"),
            [&](const DoorDef& door, glm::vec3& out) {
                const Anchor* a = scene_->findAnchor(def->sceneGroup, door.anchor);
                if (!a) return false;
                out = a->world;
                return true;
            });
        if (hit.door) {
            const SceneDef* target = world_.findScene(hit.door->toScene);
            if (target) {
                // B4 修复：首次加载推迟到渐黑中点（applySceneSwitch 内 ensureSceneLoaded），
                // 用渐黑遮盖 glb/蒙皮/GPU 上传卡顿；入口锚点由 applySceneSwitch 在加载后解析。
                beginTransition(target->id, hit.door->toEntryAnchor, glm::vec3(0.0f), kYawNorth, true);
                return;
            }
        }
        if (hit.lockedDoor && sealLockedToastCooldown_ <= 0.0f) {
            const std::string key = "toast.seal_locked_" + hit.lockedDoor->requiresOrb;
            showToast(texts_.has(key) ? texts_.get(key)
                                     : ("封印未破：需要" + hit.lockedDoor->requiresOrb + "之宝珠"),
                      2.0f, 1);
            sealLockedToastCooldown_ = 2.0f;
        }
        return;
    }

    // ---- indoor: water hazards (PT-03 / PT-05) ----
    // 脚底没入水面（按当前水位）即判定落水回检查点，避免站在水下低位浮桥上被两侧高墙卡死。
    if (waterHazardContains(*def, pos, tideLevel_)) {
        startDeathSequence("落水了 · 回到最近检查点");
        return;
    }
    // 室内可选 killZ：低于该高度（如 S2 水井竖井）坠落回最近检查点，防止卡死在井底。
    if (def->hasKillZ && pos.z < def->killZ) {
        startDeathSequence("坠落了 · 回到最近检查点");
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

    // ---- indoor: checkpoint autosave + D3 heal ----
    for (const std::string& cp : def->checkpoints) {
        const Anchor* a = scene_->findAnchor(def->sceneGroup, cp);
        if (!a) continue;
        const float dist = glm::length(horizontal2(pos, a->world));
        if (dist > kCheckpointRadius || std::fabs(pos.z - a->world.z) > 2.2f) continue;
        applyCheckpoint(cp);
        break;
    }
}

bool GameSession::applyCheckpoint(const std::string& cp)
{
    if (cp.empty()) return false;
    const bool newCheckpoint = (checkpointId_ != cp);
    const bool healed = (hpHalf_ < maxHpHalf_);
    if (!newCheckpoint && !healed) return false;
    if (newCheckpoint) {
        checkpointId_ = cp;
        save_.checkpointId = cp;
    }
    save_.currentScene = activeScene_;
    healToFull();   // D3：检查点回满生命（去掉“自杀回血”；同一检查点受伤后再踩也回满）
    std::string werr;
    if (writeSaveAtomic(savePathFs_, save_, werr)) {
        const std::string hkey = "toast.checkpoint_heal";
        showToast(texts_.has(hkey) ? texts_.get(hkey) : std::string("检查点已保存"), 2.2f, 1);
        setSaveNotice("");
        return true;
    }
    setSaveNotice("存档写入失败：" + werr);
    return false;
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
    // 体验优化：Miya 蒙皮模型位置/朝向/clip（仅外景；开场/终章舞台接管位置）
    if (miyaSkin_ >= 0 && miyaSkin_ < static_cast<int>(scene_->skins.size()) && scene_ && renderer_) {
        SkinnedInstance& my = scene_->skins[miyaSkin_];
        bool showMiya = false;
        glm::vec3 mfoot = miyaFoot_;
        float myaw = miyaYaw_;
        std::string mclip = miyaClip_;
        if ((cinematic_.id() == "opening_v2" || cinematic_.id() == "ending_v2") && cinematic_.active() &&
            activeSceneGroup_ == 0) {
            showMiya = true;
            mfoot = stageMiyaFoot_;
            myaw = stageMiyaYaw_;
            mclip = stageMiyaClip_;
        } else if (activeSceneGroup_ == 0 && openingDone_ && !clean_[0] && !titleMenu_ && !endingSummary_ &&
                   !storyActive_ && !openingStagePending_) {
            showMiya = true;
            if (const Anchor* a = scene_->findAnchor(0, "ANCHOR_GP_NPC_Chief"))
                mfoot = glm::vec3(a->world.x - 2.4f, a->world.y - 1.6f, a->world.z);
            mfoot.z = terrain_.heightAt(mfoot.x, mfoot.y);
            myaw = 0.6f;
            mclip = "idle_fold_loop";
        }
        my.visible = showMiya && my.sceneGroup == activeSceneGroup_;
        if (showMiya) {
            my.place = mfoot;
            my.yaw = myaw;
            const int ci = my.findClip(mclip);
            if (ci >= 0 && my.curClip != ci) SceneRenderer::play(my, mclip, false);
            renderer_->updateSkinned(my, dt);
        }
    }

}

void GameSession::applyCameraOcclusion()
{
    if (!scene_) {
        cameraHiddenSkins_.clear();
        return;
    }
    const ActorRuntime& actors = combat_.actors();
    // 1) 先恢复上一帧由相机遮挡临时隐藏的敌人（死亡/休眠/演出 Done 的隐藏由 updateActiveActors 权威控制）。
    for (const auto& kv : cameraHiddenSkins_) {
        const int skinIdx = kv.first, actorIdx = kv.second;
        if (skinIdx < 0 || skinIdx >= static_cast<int>(scene_->skins.size())) continue;
        if (actorIdx < 0 || actorIdx >= actors.count() || !actors.alive(actorIdx) || actors.dormant(actorIdx))
            continue;
        const std::string& id = actors.spawn(actorIdx).id;
        if (boss_.managesActor(id) && boss_.defeated() && boss_.guardian() &&
            boss_.phase() == BossPhase::Done)
            continue;
        scene_->skins[skinIdx].visible = true;
    }
    cameraHiddenSkins_.clear();

    // 2) 仅在跟随相机模式隐藏贴镜头敌人；演出 / 标题 / 终章摘要 / 叙事使用独立镜头，不沿用跟随相机遮挡结果。
    if (!cameraInit_ || cinematic_.active() || titleMenu_ || storyActive_ || endingSummary_) return;
    const glm::vec3 dir(std::cos(camPitch_) * std::cos(camYaw_),
                        std::cos(camPitch_) * std::sin(camYaw_),
                        std::sin(camPitch_));
    const glm::vec3 eye = camTarget_ + camEffDist_ * dir;
    for (int i = 0; i < actors.count(); ++i) {
        if (!actors.alive(i) || actors.dormant(i)) continue;
        const ActorSpawn& sp = actors.spawn(i);
        auto it = actorSkins_.find(sp.id);
        if (it == actorSkins_.end()) continue;
        // 敌人近到包住镜头时临时隐藏，避免大盾 / 躯干把整个画面糊黑；离开镜头或进入演出即恢复。
        const glm::vec3 a = sp.pos;
        const glm::vec3 b = sp.pos + glm::vec3(0.0f, 0.0f, 2.0f);
        const glm::vec3 ab = b - a;
        const float t = std::clamp(glm::dot(eye - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
        const glm::vec3 closest = a + ab * t;
        if (glm::distance(eye, closest) < 1.2f) {
            scene_->skins[it->second].visible = false;
            cameraHiddenSkins_.emplace_back(it->second, i);
        }
    }
}

void GameSession::syncAiScene(const SceneDef& def, const std::vector<ActorSpawn>& spawns)
{
    std::vector<AiActorInit> init;
    for (const SceneActorDef& actor : def.actors) {
        glm::vec3 home(0.0f);
        if (actor.hasPosition) {
            home = actor.position;
            if (def.isOutdoor()) home.z = terrain_.heightAt(home.x, home.y);
        } else {
            if (!scene_) continue;
            const Anchor* a = scene_->findAnchor(def.sceneGroup, actor.anchor);
            if (!a) continue;
            home = a->world;
        }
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
        ai.element = spawns[static_cast<size_t>(index)].element;
        ai.home = home;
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
                    changed = save_.defeatedCaptains.insert(bd.defeatCaptain).second || changed;
                if (!bd.defeatFlag.empty())
                    changed = save_.flags.insert(bd.defeatFlag).second || changed;
                if (changed) {
                    std::string werr;
                    saveNow(werr);
                }
                if (bd.cleanBuilding >= 0 && bd.cleanBuilding < kBuildings) {
                    clean_[bd.cleanBuilding] = true;          // D4：守护者击败才启动建筑解放态
                    sealBroken_[bd.cleanBuilding] = true;
                    liberateFxTimer_ = 3.0f;   // G8：解放净化 3s Bloom 增强（配合演出镜头拉远）
                    visualChanged = true;
                }
                if (bd.fortressIndex >= 0 && bd.fortressIndex < kFortresses) {
                    corrupt_[bd.fortressIndex] = false;       // D4：队长击败 → 堡垒外景净化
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
                // 地面光带预警：沿冲刺方向铺一串贴地暖色光点（0.9s）。
                const int count = 8;
                for (int k = 0; k < count; ++k) {
                    const float t = ev.value * (static_cast<float>(k) + 0.5f) / static_cast<float>(count);
                    VfxSystem::ParticleDesc d;
                    d.pos = ev.pos + ev.dir * t + glm::vec3(0.0f, 0.0f, 0.07f);
                    d.size0 = glm::vec2(0.8f, 0.8f);
                    d.size1 = glm::vec2(1.4f, 1.4f);
                    d.color0 = glm::vec4(1.7f, 0.45f, 0.15f, 0.85f);
                    d.color1 = glm::vec4(1.2f, 0.2f, 0.05f, 0.0f);
                    d.tex = VfxTex::RingSoft;
                    d.additive = true;
                    d.flat = true;
                    d.rot = k * 0.7f;
                    d.life = 0.9f;
                    vfx_.spawn(d);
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
                const glm::vec4 col = roots ? glm::vec4(0.7f, 0.32f, 1.1f, 0.95f)
                                            : VfxSystem::elementColor(bossEl, 0.95f);
                visualChanged = true;
                vfx_.burst(c + glm::vec3(0.0f, 0.0f, 0.4f), col, 12, 3.0f, 0.36f,
                           roots ? VfxTex::Sparkle : VfxTex::Star, 0.55f, 1.8f, 0.5f, 1.8f);
                vfx_.ring(c, 0.4f, 2.2f, 0.4f, col);
                vfx_.shieldFragments(c + glm::vec3(0.0f, 0.0f, 0.5f), col);
                triggerReactionPunch(0.8f);
                vfx_.addShake(0.07f, 0.25f);
                vfx_.addHitstop(0.05f);
                audio_.play(Sfx::ExplosionSmall, 0.75f, 1.25f);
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
                // 环身 AoE：扩张火/水环 + 沿环火星 + 屏幕震动。
                vfx_.ring(ev.pos, std::max(0.5f, ev.value - 0.6f), ev.value + 0.4f, 0.42f,
                          glm::vec4(ringCol.x, ringCol.y, ringCol.z, 0.9f),
                          ringEl == Element::Fire ? VfxTex::Ring : VfxTex::RingSoft);
                for (int k = 0; k < 14; ++k) {
                    const float ang = static_cast<float>(k) * (6.2831853f / 14.0f);
                    VfxSystem::ParticleDesc d;
                    d.pos = ev.pos + glm::vec3(std::cos(ang) * ev.value, std::sin(ang) * ev.value, 0.15f);
                    d.vel = glm::vec3(std::cos(ang) * 1.2f, std::sin(ang) * 1.2f, ringEl == Element::Fire ? 2.8f : 1.9f);
                    d.size0 = glm::vec2(0.5f, 0.5f);
                    d.size1 = glm::vec2(0.12f, 0.12f);
                    d.rot = ang;
                    d.rotVel = 3.0f;
                    d.color0 = glm::vec4(ringCol.x, ringCol.y, ringCol.z, 0.9f);
                    d.color1 = glm::vec4(ringCol.x * 0.5f, ringCol.y * 0.5f, ringCol.z * 0.5f, 0.0f);
                    d.tex = ringEl == Element::Fire ? VfxTex::Flame : VfxTex::Sparkle;
                    d.gravity = ringEl == Element::Fire ? -1.0f : 4.0f;
                    d.life = 0.5f;
                    vfx_.spawn(d);
                }
                vfx_.addShake(0.10f, 0.3f);
                audio_.play(ringEl == Element::Fire ? Sfx::ExplosionSmall : Sfx::HitWater, 0.8f, 1.0f);
                break;
            }
            case BossEvent::Type::LeapSplash: {
                // 守护者跃砸落点淤泥池：深棕泥点飞溅 + 冲击环 + 震屏。
                vfx_.ring(ev.pos, 0.6f, 3.4f, 0.45f, glm::vec4(0.55f, 0.42f, 0.25f, 0.75f));
                for (int k = 0; k < 14; ++k) {
                    const float ang = static_cast<float>(k) * (6.2831853f / 14.0f);
                    VfxSystem::ParticleDesc d;
                    d.pos = ev.pos + glm::vec3(std::cos(ang) * 0.6f, std::sin(ang) * 0.6f, 0.15f);
                    d.vel = glm::vec3(std::cos(ang) * 2.8f, std::sin(ang) * 2.8f, 2.4f);
                    d.size0 = glm::vec2(0.55f, 0.55f);
                    d.size1 = glm::vec2(0.12f, 0.12f);
                    d.color0 = glm::vec4(0.56f, 0.38f, 0.2f, 0.95f);
                    d.color1 = glm::vec4(0.3f, 0.2f, 0.1f, 0.0f);
                    d.tex = VfxTex::Smoke;
                    d.additive = false;
                    d.gravity = 9.0f;
                    d.life = 0.6f;
                    vfx_.spawn(d);
                }
                vfx_.addShake(0.13f, 0.32f);
                audio_.play(Sfx::HitHeavy, 0.9f, 0.8f);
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
                    VfxSystem::ParticleDesc d;
                    d.pos = c + glm::vec3(std::cos(ang) * 0.45f, std::sin(ang) * 0.45f, 0.2f);
                    d.vel = glm::vec3(std::cos(ang) * 1.2f, std::sin(ang) * 1.2f, 1.2f);
                    d.size0 = glm::vec2(0.55f, 0.55f);
                    d.size1 = glm::vec2(0.85f, 0.85f);
                    d.rot = ang;
                    d.color0 = glm::vec4(0.16f, 0.12f, 0.2f, 0.6f);
                    d.color1 = glm::vec4(0.1f, 0.08f, 0.14f, 0.0f);
                    d.tex = VfxTex::SmokeWisp;
                    d.additive = false;
                    d.life = 0.55f;
                    vfx_.spawn(d);
                }
                if (ev.index >= 0 && ev.index < 4) ashLampToastShown_[ev.index] = false;
                visualChanged = true;
                showToast(boss_.def().templateType == "ashguard" && texts_.has("toast.lamp_doused")
                              ? texts_.get("toast.lamp_doused") : texts_.get("toast.ash_lamp_out"), 1.6f, 0);
                if (boss_.def().templateType == "ashguard") audio_.play(Sfx::SteamSizzle, 0.6f, 1.0f);
                break;
            }
            case BossEvent::Type::RingWaveSpawn: {
                // G6 扩散环波（治水官水圈 / 守夜长火圈 / 老磨盘拍地冲击波）：跳起或翻滚无敌可躲。
                BossRingWaveEntry e;
                e.wave.center = ev.pos;
                e.wave.startRadius = 0.45f;
                e.wave.radius = 0.45f;
                e.wave.maxRadius = std::max(1.6f, ev.value);
                e.wave.expandSpeed = ev.speed > 0.0f ? ev.speed : 5.0f;
                e.damageHalf = ev.damageHalf > 0.0f ? ev.damageHalf : 2.0f;
                e.element = ev.text == "fire" ? 1 : ev.text == "wind" ? 2 : 0;
                bossRingWaves_.push_back(e);
                const glm::vec4 wc = VfxSystem::elementColor(
                    e.element == 1 ? Element::Fire : e.element == 2 ? Element::Wind : Element::Water, 0.9f);
                vfx_.ring(ev.pos, 0.5f, 1.7f, 0.36f, wc);
                vfx_.addShake(0.06f, 0.22f);
                audio_.play(e.element == 1 ? Sfx::ExplosionSmall : Sfx::HitWater, 0.7f, 0.9f);
                break;
            }
            case BossEvent::Type::SurfaceZoneSpawn: {
                // G6 场地表面区：治水官水洼 / 泥沼怪淤泥池（减速）/ 守夜长燃烧地面（持续扣血）。
                SurfaceZone z;
                z.id = "bosszone_" + std::to_string(++surfaceZoneCounter_);
                z.center = ev.pos;
                z.radius = std::max(1.0f, ev.value);
                z.duration = ev.duration > 1.0f ? ev.duration : 12.0f;
                z.remaining = z.duration;
                z.speedMultiplier = std::clamp(ev.speedMul > 0.0f ? ev.speedMul : 1.0f, 0.2f, 1.0f);
                z.damagePerSecond = std::max(0.0f, ev.damagePerSecond);
                z.burningVisual = (ev.text == "fire");
                z.armDelay = std::max(0.0f, ev.armDelay);
                z.armDelayTotal = z.armDelay;
                surfaceZones_.addZone(z);
                const glm::vec4 sc = z.burningVisual
                    ? VfxSystem::elementColor(Element::Fire, 0.85f)
                    : (ev.text == "mud" ? glm::vec4(0.52f, 0.37f, 0.2f, 0.85f)
                                        : VfxSystem::elementColor(Element::Water, 0.8f));
                vfx_.ring(ev.pos, z.radius * 0.35f, z.radius, 0.5f, sc);
                break;
            }
            case BossEvent::Type::LampExtinguishWindup: {
                // 灰烬守卫黑雾吸灯前摇：Boss → 灯座紫黑细光束 + 灯顶红标
                vfx_.beam(ev.pos + glm::vec3(0.0f, 0.0f, 1.6f), ev.pos * 0.0f +
                          (boss_.configured() ? boss_.home() + glm::vec3(0.0f, 0.0f, 2.0f) : ev.pos),
                          0.24f, 0.10f, glm::vec4(0.42f, 0.16f, 0.72f, 0.85f), 0.45f, VfxTex::LightningBeam);
                audio_.play(Sfx::Charge, 0.5f, 0.8f);
                break;
            }
            case BossEvent::Type::LampInterrupted: {
                vfx_.burst(ev.pos + glm::vec3(0.0f, 0.0f, 1.6f), glm::vec4(0.62f, 0.95f, 1.0f, 0.9f), 18, 3.4f,
                           0.32f, VfxTex::Leaf, 0.8f);
                vfx_.ring(ev.pos + glm::vec3(0.0f, 0.0f, 0.2f), 0.4f, 2.6f, 0.5f, glm::vec4(0.55f, 0.9f, 0.95f, 0.85f));
                audio_.play(Sfx::Whoosh2, 0.85f, 1.15f);
                showToast(texts_.has("toast.lamp_wind_interrupt") ? texts_.get("toast.lamp_wind_interrupt")
                                                                 : std::string("风吹散了黑雾！"), 2.4f, 1);
                break;
            }
            case BossEvent::Type::FireBreath: {
                // 守夜长扇形喷火（伤害已由 Boss 判定一次；这里仅绘制）
                const glm::vec3 o = ev.pos + glm::vec3(0.0f, 0.0f, 1.2f);
                const float halfRad = glm::radians(ev.arcDeg * 0.5f);
                const float baseAng = std::atan2(ev.dir.y, ev.dir.x);
                for (int k = -2; k <= 2; ++k) {
                    const float a = baseAng + halfRad * static_cast<float>(k) / 2.0f;
                    const glm::vec3 dir(std::cos(a), std::sin(a), 0.0f);
                    vfx_.beam(o, o + dir * ev.value, 0.35f, 1.4f, glm::vec4(1.4f, 0.55f, 0.14f, 0.75f), 0.35f,
                              VfxTex::FireJet);
                }
                vfx_.addShake(0.08f, 0.25f);
                audio_.play(Sfx::HitFire, 0.85f, 0.9f);
                break;
            }
            case BossEvent::Type::MeteorWarn: {
                MeteorWarningVisual mw;
                mw.pos = ev.pos;
                mw.radius = std::max(1.0f, ev.value);
                mw.total = std::max(0.2f, ev.duration > 0.0f ? ev.duration : 1.2f);
                mw.remaining = mw.total;
                meteorWarnings_.push_back(mw);
                audio_.play(Sfx::Charge, 0.45f, 1.1f);
                break;
            }
            case BossEvent::Type::MeteorImpact: {
                vfx_.burst(ev.pos + glm::vec3(0.0f, 0.0f, 0.4f), glm::vec4(1.4f, 0.55f, 0.14f, 0.95f), 22, 3.8f,
                           0.34f, VfxTex::Flame, 0.7f);
                vfx_.ring(ev.pos, 0.4f, std::max(1.2f, ev.value), 0.45f, glm::vec4(1.2f, 0.45f, 0.12f, 0.85f));
                audio_.play(Sfx::ExplosionSmall, 0.75f, 0.95f);
                break;
            }
            case BossEvent::Type::TripleBolt: {
                const glm::vec3 dirN = glm::length(glm::vec3(ev.dir.x, ev.dir.y, 0.0f)) > 1.0e-4f
                                           ? glm::normalize(glm::vec3(ev.dir.x, ev.dir.y, 0.0f))
                                           : glm::vec3(0.0f, -1.0f, 0.0f);
                ai_.enemyProjectiles().spawn(ev.pos, dirN * (ev.speed > 0.0f ? ev.speed : 11.0f), Element::Water,
                                             0.28f, ev.duration > 0.0f ? ev.duration : 2.0f,
                                             static_cast<int>(ev.damageHalf > 0.0f ? ev.damageHalf : 1),
                                             boss_.actorIndex(), 2.0f, 0.8f);
                vfx_.burst(ev.pos, glm::vec4(0.5f, 0.8f, 1.15f, 0.85f), 6, 2.0f, 0.28f, VfxTex::Drop, 0.4f);
                audio_.play(Sfx::CastWater, 0.5f, 1.1f);
                break;
            }
            case BossEvent::Type::WindowStart:
                break;
        }
    }
    if (visualChanged) syncSceneVisualState();
}

std::string GameSession::sceneActorElement(const SceneDef& def, const SceneActorDef& actor)
{
    if (!actor.variantElement.empty()) return actor.variantElement;   // §7.1 异色变体
    if (!def.element.empty()) return def.element;
    // 外景 Shade 无堡垒元素：默认风变体（视觉与战斗亲和性一致）。
    if (actor.kind == "Shade") return "wind";
    return std::string();
}

bool GameSession::outdoorAiBlocked(const Terrain& terrain, const CollisionWorld& collision,
                                   const glm::vec3& a, const glm::vec3& b)
{
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len > 1.0e-4f) {
        const float hA = terrain.heightAt(a.x, a.y);
        const float hB = terrain.heightAt(b.x, b.y);
        if (std::atan2(hB - hA, len) > glm::radians(42.0f)) return true;   // 与玩家一致的坡度上限
    }
    if (collision.empty()) return false;
    RayHit h;
    const glm::vec3 a2 = a + glm::vec3(0.0f, 0.0f, 0.9f);
    const glm::vec3 b2 = b + glm::vec3(0.0f, 0.0f, 0.9f);
    if (!collision.segmentHit(a2, b2, h)) return false;
    return h.t < glm::length(b2 - a2) - 1.0e-3f;
}

AiQuery GameSession::makeAiQuery() const
{
    AiQuery q;
    const bool outdoor = (activeSceneGroup_ == 0);
    q.blocked = [this, outdoor](const glm::vec3& a, const glm::vec3& b) -> bool {
        if (outdoor) return outdoorAiBlocked(terrain_, collision_, a, b);
        RayHit h;
        const glm::vec3 a2 = a + glm::vec3(0.0f, 0.0f, 0.9f);
        const glm::vec3 b2 = b + glm::vec3(0.0f, 0.0f, 0.9f);
        if (!collision_.segmentHit(a2, b2, h)) return false;
        return h.t < glm::length(b2 - a2) - 1.0e-3f;
    };
    q.sightObscured = [this](const glm::vec3& a, const glm::vec3& b) -> bool {
        return fieldSys_.sightObscuredBySteam(a, b);   // §5.5/§7.4 蒸汽云遮挡普通怪视线（Boss 不查）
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

bool GameSession::minionDormantOnSceneLoad(const SceneDef& def, const SceneActorDef& actor,
                                           const SaveData& save, const CombatData& data)
{
    if (actor.role != "minion") return false;
    for (const SceneActorDef& other : def.actors) {
        if (other.role != "captain") continue;
        const EnemyDef* ed = data.findEnemy(other.kind);
        if (!ed || !ed->boss.defined) continue;
        const BossDef& bd = ed->boss;
        if ((!bd.defeatCaptain.empty() && save.defeatedCaptains.count(bd.defeatCaptain) > 0) ||
            (!bd.defeatFlag.empty() && save.flags.count(bd.defeatFlag) > 0)) {
            return true;   // D2：队长已击败 → 该堡垒杂兵不再重生
        }
    }
    return false;
}

void GameSession::healToFull()
{
    hpHalf_ = maxHpHalf_;
    save_.hpHalf = hpHalf_;
    combat_.debugSetHp(hpHalf_);
}

void GameSession::debugSetHpHalf(int half)
{
    hpHalf_ = std::clamp(half, 0, maxHpHalf_);
    save_.hpHalf = hpHalf_;
    combat_.debugSetHp(hpHalf_);
}

void GameSession::syncCombatScene(const SceneDef& def)
{
    std::vector<ActorSpawn> spawns;
    for (const SceneActorDef& actor : def.actors) {
        glm::vec3 pos(0.0f);
        if (actor.hasPosition) {
            pos = actor.position;
            if (def.isOutdoor()) pos.z = terrain_.heightAt(pos.x, pos.y);
        } else {
            const Anchor* a = scene_ ? scene_->findAnchor(def.sceneGroup, actor.anchor) : nullptr;
            if (!a) continue;
            pos = a->world;
        }
        ActorSpawn sp{actor.id, actor.kind, sceneActorElement(def, actor), pos, 0.0f};
        sp.dormant = (actor.role == "summon") || minionDormantOnSceneLoad(def, actor, save_, combatData_);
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
    // G2 厚藤蔓目标：由独立道具包提供锚点 PART_GP_ThickVine_S1 时在 S1 运行时挂载（基础火无效，强化火烧穿）。
    if (activeScene_ == "scene_windmill") {
        glm::vec3 thickPos(0.0f);
        if (anchorPosition(def.id, "ANCHOR_GP_ThickVine_S1", thickPos)) {
            ReactionTarget rt;
            rt.id = "S1_thick_vine";
            rt.reaction = "flammable_barrier";
            rt.part = "PART_GP_ThickVine_S1";
            rt.center = thickPos;
            rt.halfExtents = glm::vec3(1.3f, 0.5f, 1.5f);
            rt.continuous = true;
            targets.push_back(rt);
        }
    }

    // G2 序章练习场三件套目标：默认在村口空地生成，若场景存在对应 ANCHOR_GP_Practice_* 锚点则吸附到模型中心。
    practiceTargetCenters_.clear();
    if (def.isOutdoor()) {
        glm::vec3 village(0.0f, 0.0f, terrain_.heightAt(0.0f, 0.0f));
        if (const Landmark* lm = terrain_.findLandmark("village"))
            village = glm::vec3(lm->x, lm->y, terrain_.heightAt(lm->x, lm->y));
        struct PracticeSpawn { const char* id; const char* anchor; const char* reaction; glm::vec2 offset; bool cont; };
        const PracticeSpawn practiceDefs[3] = {
            {"Practice_FireTarget", "ANCHOR_GP_Practice_Fire", "flammable_barrier", glm::vec2(6.0f, -10.0f), false},
            {"Practice_WindModel", "ANCHOR_GP_Practice_Wind", "windmill_blade_gear", glm::vec2(13.0f, -5.0f), true},
            {"Practice_WaterBucket", "ANCHOR_GP_Practice_Water", "water_container_valve", glm::vec2(17.0f, 2.0f), true},
        };
        for (const PracticeSpawn& ps : practiceDefs) {
            ReactionTarget rt;
            rt.id = ps.id;
            rt.reaction = ps.reaction;
            glm::vec3 center(village.x + ps.offset.x, village.y + ps.offset.y,
                             terrain_.heightAt(village.x + ps.offset.x, village.y + ps.offset.y) + 1.0f);
            glm::vec3 anchored(0.0f);
            // G7：清单锚点即练习件的世界中心（靶体 / 轮毂 / 桶口），不再额外抬高 0.8m。
            if (anchorPosition(def.id, ps.anchor, anchored)) center = anchored;
            rt.center = center;
            rt.halfExtents = glm::vec3(0.85f, 0.85f, 1.0f);
            rt.continuous = ps.cont;
            practiceTargetCenters_[rt.id] = center;
            targets.push_back(rt);
        }
    }
    // G4：轨道木箱反应目标初始即对准木箱本体（而非二层升降台触发锚点），随后每 tick 跟随 arc 滑动位置。
    for (ReactionTarget& rt : targets) {
        if (rt.id == "S1_crate") {
            rt.center = glm::vec3(-7.386f, 1.302f, 7.72f);
            rt.halfExtents = glm::vec3(0.72f, 0.72f, 0.72f);
        }
    }
    // G3：S3 一至三层藤蔓目标（运行时挂载，不触碰 targets.json 冻结锚点白名单）：
    // 需先点亮对应层火盆再火烧藤蔓（湿阻燃由 reaction_world 拦截）。
    if (def.id == "scene_beacon" && envDataReady_) {
        for (const EnvironmentData::VineTargetDef& vd : envData_.beaconVines) {
            if (save_.flags.count(vd.burnedFlag)) continue;
            ReactionTarget rt;
            rt.id = vd.id;
            rt.reaction = "flammable_barrier";
            rt.part = vd.part;
            rt.center = vd.center;
            rt.halfExtents = vd.halfExtents;
            rt.continuous = false;
            targets.push_back(rt);
        }
    }
    // G3：室外草地 1m 网格火样区反应目标（风 sway 吹动局部风向、水 wet 浇湿、火 ignite_spread 点燃网格）。
    if (def.isOutdoor() && envDataReady_) {
        ReactionTarget rt;
        rt.id = "Outdoor_GrassField";
        rt.reaction = "grass";
        rt.center = glm::vec3(envData_.outdoorGrassCenter.x, envData_.outdoorGrassCenter.y,
                              terrain_.heightAt(envData_.outdoorGrassCenter.x, envData_.outdoorGrassCenter.y) + 0.5f);
        rt.halfExtents = glm::vec3(envData_.outdoorGrassRadius, envData_.outdoorGrassRadius, 0.9f);
        rt.continuous = false;
        targets.push_back(rt);
    }
    combat_.loadScene(targets, spawns, combatData_, magicData_, def.ignitables, &ignitableData_);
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
            const std::string elem = sceneActorElement(def, actor);
            if (elem == "water") variant = ed->variantWater;
            else if (elem == "fire") variant = ed->variantFire;
            else variant = ed->variantWind;
        }
        shadeVisuals_.push_back(ShadeVisual{"actor_" + actor.id, variant, actor.id});
        actorAnimMode_[actor.id] = 0;
    }
}

void GameSession::handleCombatEvents()
{
    const int actorCount = combat_.actors().count();
    for (const EnemyHitEvent& e : combat_.drainEnemyHitEvents()) {
        if (!scene_ || e.actorIndex < 0 || e.actorIndex >= actorCount) continue;
        const ActorSpawn& sp = combat_.actors().spawn(e.actorIndex);
        const std::string& aid = sp.id;
        // 体验优化：Boss 元素命中回调（风弹/风场打断吸灯）与普通怪原型反馈（盾冲打断/自爆浇灭）
        if (boss_.configured() && e.actorIndex == boss_.actorIndex() && !e.blocked) {
            boss_.onBossElementalHit(e.element, e.tier, 0.0f);
        } else if (ai_.managed(e.actorIndex) && !e.blocked) {
            if (e.element == Element::Wind && e.tier == CastTier::Basic && ai_.onWindProjectileHit(e.actorIndex)) {
                vfx_.floatText(sp.pos + glm::vec3(0.0f, 0.0f, 2.1f), "破防", glm::vec4(1.0f, 0.86f, 0.4f, 1.0f), 0.9f, true);
                audio_.play(Sfx::HitHeavy, 0.8f, 1.3f);
            }
            if (e.element == Element::Water && e.tier == CastTier::Basic && ai_.onWaterProjectileHit(e.actorIndex)) {
                vfx_.steamBurst(sp.pos + glm::vec3(0.0f, 0.0f, 0.9f), 1.1f);
                vfx_.floatText(sp.pos + glm::vec3(0.0f, 0.0f, 2.1f), "浇灭", glm::vec4(0.65f, 0.86f, 1.0f, 1.0f), 0.9f, true);
                audio_.play(Sfx::SteamSizzle, 0.85f, 1.0f);
            }
        }
        const glm::vec3 head = sp.pos + glm::vec3(0.0f, 0.0f, 2.0f);
        const glm::vec3 center = sp.pos + glm::vec3(0.0f, 0.0f, 0.9f);
        if (e.blocked) {
            // M3 Knight 盾挡：在盾面逆入射方向溅火花 +「格挡」飘字（无受击闪白 / Hurt 动画）。
            glm::vec3 facing(std::sin(sp.yaw), -std::cos(sp.yaw), 0.0f);
            const glm::vec3 shieldPos = sp.pos + glm::vec3(0.0f, 0.0f, 1.05f) + facing * 0.55f;
            vfx_.blockSpark(shieldPos, facing);
            vfx_.floatText(head + glm::vec3(0.0f, 0.0f, 0.15f), "格挡",
                           glm::vec4(0.78f, 0.82f, 0.88f, 1.0f), 0.85f, false, 0.6f);
            audio_.play(Sfx::HitHeavy, 0.55f, 1.25f);
            showHint("knight_shield");
            continue;
        }
        if (e.gated) {
            // A2：护盾期伤害门拦截 → 显示「护盾」+ 盾面火花 + 低沉音效，不播命中音 / 闪白。
            // 强化通道每 0.1s tick 命中护盾：每 0.35s 最多弹一次「护盾」，避免刷屏。
            const float now = simTime_;
            auto git = gatedTextTime_.find(e.actorIndex);
            if (git == gatedTextTime_.end() || now - git->second >= 0.35f) {
                gatedTextTime_[e.actorIndex] = now;
                glm::vec3 facing(std::sin(sp.yaw), -std::cos(sp.yaw), 0.0f);
                const glm::vec3 shieldPos = sp.pos + glm::vec3(0.0f, 0.0f, 1.05f) + facing * 0.55f;
                vfx_.blockSpark(shieldPos, facing);
                vfx_.floatText(head + glm::vec3(0.0f, 0.0f, 0.15f), "护盾",
                               glm::vec4(0.62f, 0.78f, 0.95f, 1.0f), 0.9f, false, 0.65f);
                audio_.play(Sfx::HitHeavy, 0.4f, 0.75f);
            }
            continue;
        }
        // 受击闪白 + 命中反馈（飘字 / 顿帧 / 震屏 / 音效 / 元素状态）。
        actorHitFlash_[aid] = 0.16f;
        const bool charged = e.tier == CastTier::Charged;
        if (charged) {
            // 通道每 0.1s tick 命中：轻量火花，不打断节奏。
            vfx_.burst(center, VfxSystem::elementColor(e.element, 0.8f), 2, 2.4f, 0.2f, VfxTex::Sparkle,
                       0.24f, 1.0f, 0.3f, 2.0f);
        }
        // 元素状态首次触发时弹状态字 + 状态粒子（按位掩码去重，避免通道每 tick 刷屏）。
        int mask = 0;
        if (e.staggered) mask |= 1;
        if (e.wet) mask |= 2;
        if (e.burning) mask |= 4;
        const int prevMask = actorStatusMask_[e.actorIndex];
        const int added = mask & ~prevMask;
        actorStatusMask_[e.actorIndex] = mask;
        if (added & 1) {
            vfx_.floatText(head + glm::vec3(0.0f, 0.0f, 0.55f), "破盾", glm::vec4(1.0f, 0.86f, 0.38f, 1.0f),
                           1.0f, false, 0.8f);
            vfx_.enemyStatusBurst(Element::Wind, sp.pos);
        }
        if (added & 2) {
            vfx_.floatText(head + glm::vec3(0.0f, 0.0f, 0.50f), "水湿", glm::vec4(0.48f, 0.78f, 1.0f, 1.0f),
                           0.95f, false, 0.8f);
            vfx_.enemyStatusBurst(Element::Water, sp.pos);
        }
        if (added & 4) {
            vfx_.floatText(head + glm::vec3(0.0f, 0.0f, 0.50f), "灼烧", glm::vec4(1.0f, 0.62f, 0.28f, 1.0f),
                           0.95f, false, 0.8f);
            vfx_.enemyStatusBurst(Element::Fire, sp.pos);
        }
        if (e.combo == 1) {
            // 水火蒸发：蒸汽爆发 + 「蒸发！」飘字（e.damage 已含 bonusDamage）。
            triggerReactionPunch(1.0f);
            vfx_.floatText(head + glm::vec3(0.0f, 0.0f, 0.85f), "蒸发！",
                           glm::vec4(0.72f, 0.92f, 1.0f, 1.0f), 1.15f, true, 0.95f);
            vfx_.steamBurst(center, 1.25f);
            vfx_.ring(sp.pos, 0.5f, 2.4f, 0.4f, glm::vec4(0.8f, 0.92f, 1.0f, 0.75f));
            vfx_.addFlash(0.05f, glm::vec3(0.75f, 0.9f, 1.0f), 0.16f);
            vfx_.addShake(0.045f, 0.2f);
            audio_.play(Sfx::Steam, 0.9f, 1.0f);
        } else if (e.combo == 2) {
            // 风助火势：灼烧刷新并蔓延到附近敌人。
            triggerReactionPunch(1.0f);
            vfx_.floatText(head + glm::vec3(0.0f, 0.0f, 0.85f), "扩散！",
                           glm::vec4(1.0f, 0.72f, 0.35f, 1.0f), 1.05f, true, 0.9f);
            vfx_.ring(sp.pos, 0.4f, 4.0f, 0.45f, glm::vec4(1.5f, 0.55f, 0.12f, 0.75f));
            vfx_.burst(center, VfxSystem::elementColor(Element::Fire, 0.9f), 8, 3.4f, 0.3f, VfxTex::Flame,
                       0.45f, 1.0f, 0.4f, 1.8f);
            vfx_.addShake(0.03f, 0.18f);
            audio_.play(Sfx::HitFire, 0.7f, 0.9f);
        }
        if (e.died) {
            vfx_.floatText(head + glm::vec3(0.0f, 0.0f, 0.35f), "击破！",
                           glm::vec4(1.0f, 0.88f, 0.45f, 1.0f), 1.35f, true, 1.15f);
            // P6：死亡 = 元素粒子爆散 + 外扩/内收环 + 约 20s 渐淡焦痕。
            vfx_.enemyDeath(e.element, sp.pos, false);
            vfx_.addHitstop(0.075f);
            vfx_.addShake(0.08f, 0.26f);
            audio_.play(Sfx::EnemyHurt, 0.85f, 0.95f);
            audio_.play(Sfx::ExplosionSmall, 0.55f, 1.15f);
        } else if (e.damage > 0.0f) {
            char buf[32];
            if (std::fabs(e.damage - std::round(e.damage)) < 0.01f)
                std::snprintf(buf, sizeof(buf), "-%.0f", static_cast<double>(e.damage));
            else
                std::snprintf(buf, sizeof(buf), "-%.1f", static_cast<double>(e.damage));
            const bool big = e.damage >= 1.0f;
            const glm::vec4 col = e.element == Element::Fire ? glm::vec4(1.0f, 0.74f, 0.4f, 1.0f)
                                  : e.element == Element::Water ? glm::vec4(0.62f, 0.85f, 1.0f, 1.0f)
                                                                : glm::vec4(0.72f, 1.0f, 0.92f, 1.0f);
            vfx_.floatText(head, buf, col, big ? 1.15f : 0.95f, big, 0.85f);
            if (!charged) {
                const float heavy = big ? 1.0f : 0.6f;
                vfx_.addHitstop(0.028f + 0.022f * heavy);
                vfx_.addShake(0.018f + 0.022f * heavy, 0.16f);
                audio_.play(elementHitSfx(e.element), 0.55f, 0.95f + 0.1f * heavy);
                audio_.play(Sfx::HitBody, 0.42f, 1.05f);
            } else {
                vfx_.addShake(0.008f, 0.1f);
            }
        } else if (!charged) {
            vfx_.floatText(head, "命中", glm::vec4(0.92f, 0.92f, 0.88f, 1.0f), 0.85f, false, 0.6f);
            audio_.play(elementHitSfx(e.element), 0.5f, 1.0f);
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
    handleIgnitableEvents();
    for (const ReactionEvent& e : combat_.drainReactionEvents()) handleReactionEvent(e);
}

void GameSession::initGameplayEnvironment()
{
    const std::filesystem::path dataDir = assetRoot_ / L"资源" / L"玩法数据";
    std::string err;
    if (!envData_.load(dataDir / "environment.json", err)) {
        std::printf("[gameplay-env] environment.json load failed: %s\n", err.c_str());
        envDataReady_ = false;
        return;
    }
    envDataReady_ = true;
    windField_.configure(envData_.baseWindDir, envData_.ambientWindRotateDegPerSec,
                         envData_.localGustDuration, envData_.localGustRadius);
    ReactionWorldConfig rcfg;
    rcfg.wetPropSeconds = envData_.wetPropSeconds;
    rcfg.thickBurnSeconds = envData_.thickBurnSeconds;
    rcfg.crateRespawnSeconds = envData_.crateRespawnSeconds;
    reactionWorld_.configure(rcfg);
    // G9：昼夜时钟 / 天气轮换 / 区域污染补间（数值全部来自 environment.json）。
    dayNight_.configure(envData_.dayNightCycleSeconds, envData_.startHours,
                        envData_.beaconLiberationHours, envData_.beaconNightHoldSeconds);
    weather_.configure(envData_.clearWeatherSeconds, envData_.rainWeatherSeconds,
                       envData_.fogWeatherSeconds, envData_.rainFogDensity, envData_.fogFogDensity,
                       envData_.rainGroundDouseSeconds);
    pollution_.configure(envData_.cleanTweenSeconds);
    skyPalette_ = dayNight_.palette();
}

void GameSession::syncGameplayScene(const SceneDef& def)
{
    windField_.configure(envData_.baseWindDir, envData_.ambientWindRotateDegPerSec,
                         envData_.localGustDuration, envData_.localGustRadius);
    reactionWorld_.clear();
    surfaceZones_ = SurfaceZoneSystem();
    extinguishedBraziers_.clear();
    surfaceSpeedMul_ = 1.0f;
    fogBasicToastCooldown_ = 0.0f;
    thickSparkTimer_ = 0.0f;

    corruptFog_.clear();
    for (const EnvironmentData::FogZoneDef& fd : envData_.fogZones) {
        if (fd.sceneId != def.id) continue;
        glm::vec3 pos(0.0f);
        if (!anchorPosition(def.id, fd.anchor, pos)) continue;
        CorruptFogZone z;
        z.id = fd.id;
        z.center = pos + fd.offset;
        z.radius = fd.radius;
        z.dispelSeconds = fd.dispelSeconds;
        z.fadeSeconds = envData_.corruptFogFadeSeconds;
        z.sceneGroup = def.sceneGroup;
        corruptFog_.addZone(z);
    }
    for (const std::string& f : save_.flags)
        if (f.rfind("fog:", 0) == 0) corruptFog_.setDispelledInstant(f.substr(4));

    practiceYard_ = PracticeYard();
    npcHintShown_.clear();   // G8：角色提示按场景重新计一次
    clearLockOn();           // G8：换场景解除 Q 锁定
    const auto hasFlag = [this](const char* k) { return save_.flags.find(k) != save_.flags.end(); };
    practiceYard_.restoreLearned(hasFlag("practice:fire"), hasFlag("practice:wind"),
                                 hasFlag("practice:water"));
    practiceAllDoneToastShown_ = practiceYard_.allLearned();

    // G3：S3 四层 1m 网格火（干草带 → 干草绳斜跨两岸 → 远端火盆燃料盘），固定种子可复现。
    beaconFireGrid_.setup(envData_.beaconHayOrigin, envData_.beaconHayGridW, envData_.beaconHayGridH,
                          FireGridParams::fromEnv(envData_), 20261225u);
    beaconFireGrid_.setRainExposed(false);
    const float hayZ = envData_.beaconHayCenter.z;
    beaconFireGrid_.setHeightSampler([hayZ](float, float) { return hayZ; });
    beaconFireGrid_.paintFuelCircle(envData_.beaconHayCenter, envData_.beaconHayRadius);
    beaconFireGrid_.paintFuelSegment(envData_.beaconRopeFrom, envData_.beaconRopeTo,
                                     envData_.beaconRopeHalfWidth);
    beaconFireGrid_.paintFuelCircle(envData_.beaconFarBrazier, envData_.beaconFarIgniteRadius);
    beaconFireGrid_.resetAllToDry();
    beaconFireEverBurned_ = false;
    beaconFireOutTimer_ = 0.0f;

    // G3：室外草地 1m 网格火样区（露天可淋雨）。
    const int ogN = std::max(6, static_cast<int>(std::ceil(envData_.outdoorGrassRadius * 2.0f)) + 2);
    const float ogHalf = static_cast<float>(ogN) * 0.5f;
    const float ogZ = terrain_.heightAt(envData_.outdoorGrassCenter.x, envData_.outdoorGrassCenter.y) + 0.04f;
    outdoorFireGrid_.setup(glm::vec3(envData_.outdoorGrassCenter.x - ogHalf,
                                     envData_.outdoorGrassCenter.y - ogHalf, ogZ),
                           ogN, ogN, FireGridParams::fromEnv(envData_), 20261226u);
    outdoorFireGrid_.setRainExposed(true);
    outdoorFireGrid_.paintFuelCircle(glm::vec3(envData_.outdoorGrassCenter.x,
                                               envData_.outdoorGrassCenter.y, ogZ),
                                     envData_.outdoorGrassRadius * 0.95f);
    outdoorFireGrid_.resetAllToDry();
    outdoorFireEverBurned_ = false;
    outdoorFireOutTimer_ = 0.0f;
    fireVisualTimer_ = 0.0f;
    windGustStreamTimer_ = 0.0f;
    fireLightPositions_.clear();

    burnedVines_.clear();
    if (def.id == "scene_beacon") {
        for (const EnvironmentData::VineTargetDef& vd : envData_.beaconVines) {
            if (save_.flags.count(vd.burnedFlag)) applyBurnedVineVisual(vd, false);
        }
    }
    if (def.id == "scene_windmill" && save_.flags.count("S1:thickVineBurned")) {
        hiddenParts_.insert("PART_GP_ThickVine_S1");
        setPartEnabled("PART_GP_ThickVine_S1", false);
        reactionWorld_.mutableState("S1_thick_vine").thickBurnedLatch = true;
    }
    initBuildingAutomationForScene(def.id);
    syncVillageProgress(true);
}

// ---------------------------------------------------------------------------
// G7：独立道具包清单接入（村庄恢复三终态 / 宝箱与心之碎片 / 村民 NPC / 污染烟柱）
// ---------------------------------------------------------------------------

void GameSession::loadVillageData()
{
    villageReady_ = false;
    std::string verr;
    const std::filesystem::path manifest = gameplayModelDir(exportDir_) / "manifest.json";
    if (!villageData_.load(manifest, verr)) {
        std::printf("[village] manifest load failed: %s\n", verr.c_str());
        std::fflush(stdout);
        return;
    }
    // 启动内容校验：清单引用的节点 / 锚点必须真实存在于对应 glb。清单同时含外景（村庄包）与
    // S1（extra_s1_props 厚藤）两段，因此把两个场景的合并扫描结果并成一套引用集合。
    std::unordered_set<std::string> nodes;
    std::unordered_set<std::string> anchors;
    const auto absorb = [&](const std::string& sceneId) {
        const SceneDef* sd = world_.findScene(sceneId);
        GlbStaticInfo scan;
        std::string serr;
        if (!sd || !scanSceneWithGameplayPacks(exportDir_, *sd, scan, serr)) {
            std::printf("[village] scan %s failed: %s\n", sceneId.c_str(), serr.c_str());
            return false;
        }
        nodes.insert(scan.meshNodes.begin(), scan.meshNodes.end());
        nodes.insert(scan.overlayNodes.begin(), scan.overlayNodes.end());
        for (const GlbAnchorInfo& a : scan.anchors) {
            anchors.insert(a.name);
            // 无头路径（自检 / Agent 数据核对）没有 Scene，按扫描结果预置锚点坐标。
            debugAnchors_.emplace(sceneId + "/" + a.name, a.world);
        }
        // 无头自检 / 存档校验也需要「节点属于哪个 glb」，正式 bind 后用真实 DrawItem 覆盖。
        for (const auto& na : scan.nodeAssetIds) nodeAssetId_.emplace(na.first, na.second);
        return true;
    };
    if (!absorb(world_.outdoorSceneId()) || !absorb("scene_windmill")) {
        std::fflush(stdout);
        return;
    }
    // NPC 部位在清单里是前缀（PART_GP_NPC_Chief_ / GP_Smile_NPC_Chief_）：按前缀匹配实际节点名
    // （笑脸节点名本身即以 "_" 结尾且无后缀，故允许等长命中）。
    const auto nodeExists = [&nodes](const std::string& name) {
        if (name.empty()) return false;
        if (name.back() == '_') {
            for (const std::string& n : nodes)
                if (n.size() >= name.size() && n.compare(0, name.size(), name) == 0) return true;
            return false;
        }
        return nodes.count(name) > 0;
    };
    if (!villageData_.validate(nodeExists,
                              [&anchors](const std::string& a) { return anchors.count(a) > 0; },
                              verr)) {
        std::printf("[village] manifest validate failed: %s\n", verr.c_str());
        std::fflush(stdout);
        return;
    }
    practiceWaterRiseMeters_ = villageData_.practice.waterRiseMeters > 0.0f
                                  ? villageData_.practice.waterRiseMeters
                                  : 0.86f;
    villageReady_ = true;
    std::printf("[village] packs ok: %zu houses, %zu npcs, %zu chests, %zu terraces, %zu ignitables\n",
                villageData_.houses.size(), villageData_.npcs.size(), villageData_.chests.size(),
                villageData_.terraces.size(), villageData_.ignitables.size());
    std::fflush(stdout);
}

void GameSession::setNodeHidden(const std::string& node, bool hidden)
{
    if (node.empty()) return;
    if (hidden) hiddenParts_.insert(node);
    else hiddenParts_.erase(node);
}

std::string GameSession::assetIdForNode(const std::string& node) const
{
    const auto it = nodeAssetId_.find(node);
    return it != nodeAssetId_.end() ? it->second : activeScene_;
}

glm::vec3 GameSession::keeperTowerGoal() const
{
    // 守塔人回烽火塔下：塔地标南侧 6m 的空地（避免站在塔基碰撞里），脚底贴地形。
    glm::vec3 goal(20.0f, 109.0f, 0.0f);
    if (const Landmark* lm = terrain_.findLandmark("beacon")) {
        goal.x = lm->x;
        goal.y = lm->y - 6.0f;
    }
    goal.z = terrain_.heightAt(goal.x, goal.y);
    return goal;
}

void GameSession::syncVillageProgress(bool restore)
{
    if (!villageReady_) return;

    // 宝箱：按清单重建运行时；已开启状态取自存档（读档回到外景时盖子视为已完全打开）。
    chests_ = ChestCollection();
    chestLift_.clear();
    for (const VillageChestDef& c : villageData_.chests) {
        // 清单 axis 为铰链右手正向，实测正向会压下盖，因此开角取负值（盖前缘上抬）。
        chests_.addChest(c.id, -glm::degrees(c.openAngleRad));
        if (save_.chests.count(c.id) > 0) chests_.restoreOpened(c.id);
        // 抬升到当前地形面（山坡处清单 z 偏低最多 1m 左右）；限幅避免异常值把宝箱抛空。
        const float lift = std::clamp(terrain_.heightAt(c.base.x, c.base.y) - c.base.z, -1.5f, 2.5f);
        chestLift_[c.id] = std::fabs(lift) > 0.02f ? lift : 0.0f;
    }
    shards_.restoreTotal(save_.heartShards);
    applyMaxHpBonus();

    // 整体抬升组：清单 z 与当前高度图有采样差（坡地最多约 1m），按地形把道具抬到地面上。
    villageLifts_.clear();
    for (const VillageChestDef& c : villageData_.chests) {
        const float lift = chestLift(c.id);
        if (std::fabs(lift) < 1.0e-3f) continue;
        VillageLiftGroup g;
        g.nodes = {c.baseNode, c.lidNode, c.shardNode};
        g.offset = glm::vec3(0.0f, 0.0f, lift);
        villageLifts_.push_back(std::move(g));
    }
    for (const VillageTerraceDef& t : villageData_.terraces) {
        if (t.anchor.empty()) continue;
        glm::vec3 ap(0.0f);
        if (!anchorPosition(world_.outdoorSceneId(), t.anchor, ap)) continue;
        const float lift = std::clamp(terrain_.heightAt(ap.x, ap.y) - ap.z, -1.5f, 2.5f);
        if (std::fabs(lift) < 0.02f) continue;
        VillageLiftGroup g;
        g.nodes = {t.baseNode, t.waterNode, t.dryNode, t.greenNode};
        g.offset = glm::vec3(0.0f, 0.0f, lift);
        villageLifts_.push_back(std::move(g));
    }

    // 村民：只在首次（或清单变更）建实例，保留迁移途中位置；重建时按当前进度落位。
    if (npcs_.size() != villageData_.npcs.size()) {
        npcs_.clear();
        npcPivots_.clear();
        for (const VillageNpcDef& nd : villageData_.npcs) {
            VillageNpcActor a;
            a.id = nd.id;
            a.partPrefix = nd.partPrefix;
            a.nameKey = nd.nameKey;
            a.dialogueId = "village_" + nd.id;
            a.idleClip = nd.idleClip.empty() ? std::string("idle_loop") : nd.idleClip;
            a.configureHome(nd.foot, nd.yaw);
            NpcPosePivots p;
            p.neckPivotWorld = nd.neck;
            p.shoulderLWorld = nd.shoulderL;
            p.shoulderRWorld = nd.shoulderR;
            npcPivots_[nd.id] = p;
            npcs_.push_back(std::move(a));
        }
    }
    practiceHubOk_ = anchorPosition(world_.outdoorSceneId(), villageData_.practice.bladesHubAnchor,
                                   practiceHubPos_);
    for (const std::string& f : villageData_.flourBreadNodes) nodeAssetId_.emplace(f, "GP:village_outdoor");
    applyVillageRestorationState();
    loadVillageNpcSkins();
    if (restore) {
        for (VillageNpcActor& a : npcs_) a.snapToGoal();
        terraceRise_ = clean_[1] ? 1.0f : 0.0f;
    }
    for (int i = 0; i < kBuildings; ++i) villageCleanPrev_[i] = clean_[i];
    updateChestProximity();
}

void GameSession::applyVillageRestorationState()
{
    if (!villageReady_) return;
    const bool beaconFreed = clean_[2];

    // 1) 风车解放 → 磨坊主的面粉与面包摆上村口摊台。
    for (const std::string& n : villageData_.flourBreadNodes) setNodeHidden(n, !clean_[0]);
    // 2) 水车解放 → 梯田注水（applyVillagePoses 驱动水面）+ 秧苗转绿。
    const bool green = terraceRise_ >= 0.6f;
    for (const VillageTerraceDef& t : villageData_.terraces) {
        setNodeHidden(t.dryNode, green);
        setNodeHidden(t.greenNode, !green);
    }
    // 3) 烽火解放 → 牧人商队与羊群进庄，守塔人回塔下，全体村民笑脸。
    for (const std::string& n : villageData_.beaconReliefNodes) setNodeHidden(n, !beaconFreed);
    const bool smiling = clean_[0] || clean_[1] || clean_[2];
    const glm::vec3 tower = keeperTowerGoal();
    for (VillageNpcActor& a : npcs_) {
        const VillageNpcDef* nd = villageData_.findNpc(a.id);
        if (!nd) continue;
        const bool relief = std::find(villageData_.beaconReliefNpcIds.begin(),
                                     villageData_.beaconReliefNpcIds.end(),
                                     a.id) != villageData_.beaconReliefNpcIds.end();
        a.smiling = smiling;
        a.active = !relief || beaconFreed;
        glm::vec3 goal = nd->foot;
        if (a.id == "keeper" && beaconFreed) goal = tower;
        const float dx = goal.x - a.goalFoot.x;
        const float dy = goal.y - a.goalFoot.y;
        if (std::sqrt(dx * dx + dy * dy) > 0.2f || !a.relocateRequested) a.requestMoveTo(goal);
        // 未激活（商队未到）的村民整体隐藏：部位 + 笑脸。
        const char* suffixes[5] = {"Body", "Head", "Hat", "ArmL", "ArmR"};
        for (const char* s : suffixes) setNodeHidden(nd->partPrefix + s, !a.active);
        setNodeHidden(nd->smileNode, !a.active || !smiling);
    }
    // 宝箱碎片：已拾取（或读档视为已开）即隐藏碎片模型。
    for (const ChestRuntime& rt : chests_.all()) {
        const VillageChestDef* cd = villageData_.findChest(rt.id);
        if (cd) setNodeHidden(cd->shardNode, rt.openProgress > 0.45f);
    }
}

void GameSession::applyMaxHpBonus()
{
    const int target = shards_.maxHpHalf(combatData_.player().maxHpHalf);
    if (target > maxHpHalf_) maxHpHalf_ = target;
    // 上限只升不降（读档 / 新档 / 开箱共用同一条路径；combat_ 内部对非提升直接返回）。
    combat_.setMaxHpHalf(maxHpHalf_);
    if (hpHalf_ < maxHpHalf_) {
        hpHalf_ = maxHpHalf_;
        combat_.debugSetHp(hpHalf_);
    }
}

bool GameSession::openChest(const std::string& id)
{
    const VillageChestDef* cd = villageData_.findChest(id);
    if (!cd || !chests_.open(id)) return false;
    save_.chests.insert(id);
    const bool leveled = shards_.addShard();
    save_.heartShards = shards_.total();
    std::string werr;
    saveNow(werr);
    applyMaxHpBonus();

    const glm::vec3 top = cd->shardBase + glm::vec3(0.0f, 0.0f, chestLift(id));
    vfx_.burst(top, glm::vec4(1.55f, 1.15f, 0.42f, 0.95f), 14, 2.4f, 0.5f, VfxTex::Sparkle, 0.7f, -1.2f,
               0.8f, 1.4f);
    vfx_.ring(glm::vec3(top.x, top.y, cd->base.z + chestLift(id) + 0.06f), 0.3f, 2.1f, 0.5f,
              glm::vec4(1.5f, 1.1f, 0.4f, 0.72f));
    audio_.play(Sfx::Chime, 0.75f, 1.0f);
    if (leveled) {
        audio_.play(Sfx::Orb, 0.8f, 1.15f);
        vfx_.burst(glm::vec3(top.x, top.y, top.z + 0.4f), glm::vec4(1.7f, 0.55f, 0.7f, 0.95f), 18, 3.1f,
                   0.62f, VfxTex::StarSparkle, 0.9f, -0.9f, 0.9f, 1.6f);
    }
    const char* key = leveled ? "toast.heart_shard_full" : "toast.heart_shard";
    showToast(texts_.has(key) ? texts_.get(key)
                              : (leveled ? std::string("四枚心之碎片合成一颗心，生命上限提升！")
                                         : std::string("找到心之碎片！")),
              3.2f, 2);
    nearChestId_.clear();
    applyVillageRestorationState();
    return true;
}

void GameSession::updateChestProximity()
{
    nearChestId_.clear();
    if (!villageReady_ || activeScene_ != world_.outdoorSceneId()) return;
    const glm::vec3& pp = player_.state().pos;
    float best = 1.0e9f;
    for (const VillageChestDef& c : villageData_.chests) {
        if (chests_.isOpened(c.id)) continue;
        const glm::vec3 ip = c.interactPos + glm::vec3(0.0f, 0.0f, chestLift(c.id));
        const float d = glm::length(horizontal2(pp, ip));
        if (d > villageData_.interactRadius || std::fabs(pp.z - ip.z) > 2.6f) continue;
        if (d < best) {
            best = d;
            nearChestId_ = c.id;
        }
    }
}

void GameSession::tickVillage(float dt)
{
    if (!villageReady_ || !(dt > 0.0f)) return;
    // P0-03：室内只同步 clean_ 对齐（防回外景重弹假边沿），不跑宝箱/村民/字幕/练习靶/粒子等行为。
    if (activeScene_ != world_.outdoorSceneId()) {
        for (int i = 0; i < kBuildings; ++i) villageCleanPrev_[i] = clean_[i];
        nearChestId_.clear();
        return;
    }
    chests_.tick(dt);

    // 三终态边沿：建筑解放的瞬间弹一次村庄反馈（首次进入 / 战斗胜利回到外景都算）。
    static const char* kVillageHintIds[kBuildings] = {"village_flour", "village_terrace",
                                                      "village_beacon"};
    for (int i = 0; i < kBuildings; ++i) {
        if (clean_[i] && !villageCleanPrev_[i]) showHint(kVillageHintIds[i], 5.0f);
        villageCleanPrev_[i] = clean_[i];
    }

    // 梯田注水平滑上升（水车磨坊解放驱动）。
    const float target = clean_[1] ? 1.0f : 0.0f;
    if (terraceRise_ < target) terraceRise_ = std::min(target, terraceRise_ + dt / 2.6f);
    else if (terraceRise_ > target) terraceRise_ = std::max(target, terraceRise_ - dt / 2.6f);

    for (VillageNpcActor& a : npcs_) {
        if (!a.active) continue;
        a.tick(dt, player_.state().pos, 5.0f);
    }
    // 对话进行中：对应村民做点头 + 挥手（离开对话后自动回到待机）。
    if (dialogueOpen_) {
        for (VillageNpcActor& a : npcs_)
            if (a.dialogueId == dialogueId_) a.triggerTalk(0.4f);
    }
    // G8 三层提示之「角色提示」：靠近村民 ≤5m 时每场景一次弹出带名字的短字幕（不打断操作）。
    for (const VillageNpcActor& a : npcs_) {
        if (!a.active || npcHintShown_.count(a.id) > 0) continue;
        if (glm::length(horizontal2(player_.state().pos, a.currentFoot)) > 5.0f) continue;
        npcHintShown_.insert(a.id);
        const std::string key = "hint.npc." + a.id;
        if (texts_.has(key)) showToast(texts_.get(key), 4.5f, 1);
    }
    // 练习靶燃烧：清单给的静态节点没有独立焦黑变体，用整件着色表现「烧焦 → 复原」。
    const std::string& fireNode = villageData_.practice.fireNode;
    if (!fireNode.empty()) {
        const float charred = std::clamp(practiceYard_.fireCharIntensity(), 0.0f, 1.0f);
        if (charred > 0.01f) {
            const bool burning = practiceYard_.fireBurning();
            setNodeStyle(fireNode,
                         glm::vec3(1.0f - 0.62f * charred, 1.0f - 0.72f * charred, 1.0f - 0.80f * charred),
                         burning ? glm::vec3(0.9f * charred, 0.26f * charred, 0.05f * charred)
                                 : glm::vec3(0.0f));
        } else {
            clearNodeStyle(fireNode);
        }
    }

    applyVillageRestorationState();
    updateChestProximity();
    updateVillageNpcSkins(dt);
    spawnVillageAmbientSmoke(dt);
    // 宝箱盖 / 梯田水面 / 村民关节都是逐帧动画，必须每 tick 重下发一次部件位姿。
    refreshPartPoses();
}

void GameSession::spawnVillageAmbientSmoke(float dt)
{
    villageSmokeTimer_ -= dt;
    if (villageSmokeTimer_ > 0.0f) return;
    villageSmokeTimer_ = 0.45f;

    // 污染烟柱：三座堡垒在队长被击败（corrupt_[i]=false）前持续冒暗紫烟，村庄里即可看到方向感。
    static const char* kFortressLandmarks[kFortresses] = {"windwatch", "tidegate", "emberhold"};
    const bool allFree = liberatedBuildingCount() >= kBuildings;
    for (int i = 0; i < kFortresses; ++i) {
        if (!corrupt_[i]) continue;
        const Landmark* lm = terrain_.findLandmark(kFortressLandmarks[i]);
        if (!lm) continue;
        VfxSystem::ParticleDesc sm;
        sm.pos = glm::vec3(lm->x + 0.6f * std::sin(simTime_ * 0.7f + i), lm->y, lm->z + 5.0f);
        sm.vel = glm::vec3(0.35f, 0.2f, 1.5f);
        sm.size0 = glm::vec2(1.4f, 1.4f);
        sm.size1 = glm::vec2(4.6f, 4.6f);
        sm.rot = simTime_ * 0.4f + static_cast<float>(i);
        sm.rotVel = 0.25f;
        sm.color0 = glm::vec4(0.20f, 0.13f, 0.26f, 0.30f);
        sm.color1 = glm::vec4(0.16f, 0.10f, 0.20f, 0.0f);
        sm.tex = VfxTex::SmokeWisp;
        sm.additive = false;
        sm.drag = 0.35f;
        sm.life = 3.2f;
        vfx_.spawn(sm);
    }
    if (!allFree) return;
    // 结局暗示：三塔全部解放后，远方地平线升起一缕白日炊烟（牧人商队仍在路上）。
    const float farX = 20.0f;
    const float farY = 146.0f;
    VfxSystem::ParticleDesc sm;
    sm.pos = glm::vec3(farX, farY, terrain_.heightAt(farX, farY) + 1.2f);
    sm.vel = glm::vec3(0.2f, -0.3f, 1.1f);
    sm.size0 = glm::vec2(1.0f, 1.0f);
    sm.size1 = glm::vec2(3.4f, 3.4f);
    sm.rot = simTime_ * 0.3f;
    sm.color0 = glm::vec4(0.72f, 0.68f, 0.62f, 0.24f);
    sm.color1 = glm::vec4(0.8f, 0.78f, 0.74f, 0.0f);
    sm.tex = VfxTex::SmokeWisp;
    sm.additive = false;
    sm.drag = 0.4f;
    sm.life = 3.6f;
    vfx_.spawn(sm);
}

void GameSession::applyVillagePoses()
{
    if (!villageReady_ || activeScene_ != world_.outdoorSceneId()) return;

    // 宝箱盖：绕清单铰链点与铰链轴旋转（角度由 ChestCollection 平滑推进）。
    for (const VillageChestDef& c : villageData_.chests) {
        const float deg = chests_.lidAngleDeg(c.id);
        if (std::fabs(deg) < 1.0e-4f) continue;
        const glm::vec3 axis = glm::length(c.axis) > 1.0e-4f ? glm::normalize(c.axis)
                                                             : glm::vec3(1.0f, 0.0f, 0.0f);
        // 铰链随宝箱一起按地形抬升（ItemVisual place 偏移先应用，位姿再左乘）。
        const glm::vec3 hinge = c.hinge + glm::vec3(0.0f, 0.0f, chestLift(c.id));
        const glm::mat4 piv = glm::translate(glm::mat4(1.0f), hinge);
        partPoses_.push_back(PartPose{
            c.lidNode,
            piv * glm::rotate(glm::mat4(1.0f), glm::radians(deg), axis) *
                glm::translate(glm::mat4(1.0f), -hinge)});
    }
    // 梯田水面：节点按满水位建模，旱时整体下沉 waterLowOffsets。
    for (const VillageTerraceDef& t : villageData_.terraces) {
        const float dz = t.waterLowOffset * (1.0f - terraceRise_);
        if (std::fabs(dz) < 1.0e-4f) continue;
        partPoses_.push_back(
            PartPose{t.waterNode, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, dz))});
    }
    // 序章练习场：叶片按进度累计转角旋转，水面随灌水进度上升（节点同样按满水位建模）。
    if (!villageData_.practice.bladesNode.empty() && practiceHubOk_) {
        const float ang = practiceYard_.windSpinAngleRad();
        if (std::fabs(ang) > 1.0e-4f) {
            const glm::vec3 axis = glm::length(villageData_.practice.bladesAxis) > 1.0e-4f
                                       ? glm::normalize(villageData_.practice.bladesAxis)
                                       : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::mat4 piv = glm::translate(glm::mat4(1.0f), practiceHubPos_);
            partPoses_.push_back(PartPose{
                villageData_.practice.bladesNode,
                piv * glm::rotate(glm::mat4(1.0f), ang, axis) *
                    glm::translate(glm::mat4(1.0f), -practiceHubPos_)});
        }
    }
    if (!villageData_.practice.waterSurfaceNode.empty()) {
        const float dz = -practiceWaterRiseMeters_ * (1.0f - practiceYard_.waterDisplayLevel());
        if (std::fabs(dz) > 1.0e-4f) {
            partPoses_.push_back(
                PartPose{villageData_.practice.waterSurfaceNode,
                         glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, dz))});
        }
    }
    // 村民：root 位移/转向 + 颈、帽、双臂关节旋转（清单给的是 home 姿态下的世界枢轴）。
    // 蒙皮村民（model 非空）由 updateVillageNpcSkins 写 SkinnedInstance.place/yaw/clip，不走刚体五部件。
    for (const VillageNpcActor& a : npcs_) {
        if (!a.active) continue;
        const VillageNpcDef* nd = villageData_.findNpc(a.id);
        if (nd && !nd->model.empty()) continue;
        const auto pit = npcPivots_.find(a.id);
        if (pit == npcPivots_.end()) continue;
        for (const NpcPartDelta& d : a.computeDeltas(pit->second, simTime_))
            partPoses_.push_back(PartPose{a.partPrefix + d.suffix, d.delta});
    }
}

// ---------------------------------------------------------------------------
// P3：蒙皮村民（VRoid）—— 加载 villagers/*.glb，按 VillageNpcActor 状态写位置 / 朝向 / clip
// ---------------------------------------------------------------------------
void GameSession::loadVillageNpcSkins()
{
    if (!scene_ || !renderer_ || !villageReady_) return;
    const std::filesystem::path dir = gameplayModelDir(exportDir_) / "villagers";
    for (const VillageNpcDef& nd : villageData_.npcs) {
        if (nd.model.empty()) continue;
        if (npcSkins_.count(nd.id) > 0) continue;
        const std::filesystem::path p = dir / nd.model;
        std::string lerr;
        const int idx = renderer_->loadSkinned(*scene_, "npc_" + nd.id, narrowPathAcp(p), nd.foot, false,
                                               lerr, true);
        if (idx < 0) {
            std::fprintf(stderr, "[village] npc %s model load failed: %s\n", nd.id.c_str(), lerr.c_str());
            continue;
        }
        SkinnedInstance& in = scene_->skins[idx];
        in.sceneGroup = 0;
        in.visible = true;
        SceneRenderer::play(in, nd.idleClip.empty() ? "idle_loop" : nd.idleClip, true);
        in.playing = true;
        in.finished = false;
        renderer_->poseSkinned(in);
        npcSkins_[nd.id] = idx;
    }
    // P4：蒙皮羊（烽火塔解放后随商队出现）；Idle clip 名来自 majo 导出（"AnimalArmature|...|Idle"）。
    if (sheepSkins_.size() != villageData_.sheep.size()) {
        sheepSkins_.assign(villageData_.sheep.size(), -1);
        for (std::size_t i = 0; i < villageData_.sheep.size(); ++i) {
            const VillageSheepDef& sh = villageData_.sheep[i];
            if (sh.model.empty()) continue;
            const std::filesystem::path p = gameplayModelDir(exportDir_) / sh.model;
            std::string lerr;
            const int idx = renderer_->loadSkinned(*scene_, "npc_sheep_" + std::to_string(i + 1),
                                                   narrowPathAcp(p), sh.position, false, lerr, true);
            if (idx < 0) {
                std::fprintf(stderr, "[village] sheep %zu load failed: %s\n", i + 1, lerr.c_str());
                continue;
            }
            SkinnedInstance& in = scene_->skins[idx];
            in.sceneGroup = 0;
            in.visible = false;
            for (const AnimClip& c : in.animationClips()) {
                if (c.name == "Idle" || c.name.find("|Idle") != std::string::npos) {
                    SceneRenderer::play(in, c.name, true);
                    break;
                }
            }
            in.playing = true;
            in.finished = false;
            renderer_->poseSkinned(in);
            sheepSkins_[i] = idx;
        }
    }
}

void GameSession::updateVillageNpcSkins(float dt)
{
    if (!scene_ || !renderer_ || npcSkins_.empty()) return;
    if (activeScene_ != world_.outdoorSceneId()) return;
    for (const VillageNpcActor& a : npcs_) {
        const auto it = npcSkins_.find(a.id);
        if (it == npcSkins_.end()) continue;
        SkinnedInstance& in = scene_->skins[it->second];
        in.visible = a.active;
        if (!a.active) continue;
        in.place = a.currentFoot;
        in.yaw = a.yaw;
        const std::string want = a.desiredClip();
        const int clip = in.findClip(want);
        if (clip >= 0 && in.curClip != clip) SceneRenderer::play(in, want, false);
        renderer_->updateSkinned(in, dt);
    }
    // P4：羊群在烽火塔解放（clean[2]）后出现，播 Idle 循环。
    for (std::size_t i = 0; i < sheepSkins_.size() && i < villageData_.sheep.size(); ++i) {
        const int idx = sheepSkins_[i];
        if (idx < 0) continue;
        SkinnedInstance& in = scene_->skins[idx];
        const bool show = clean_[2];
        in.visible = show;
        if (!show) continue;
        in.place = villageData_.sheep[i].position;
        in.yaw = villageData_.sheep[i].yaw;
        renderer_->updateSkinned(in, dt);
    }
}

std::string GameSession::debugNpcDesiredClip(const std::string& id) const
{
    for (const VillageNpcActor& a : npcs_)
        if (a.id == id) return a.desiredClip();
    return std::string();
}

void GameSession::debugTriggerNpcTalk(const std::string& id, float seconds)
{
    for (VillageNpcActor& a : npcs_)
        if (a.id == id) a.triggerTalk(seconds);
}

bool GameSession::villageNpcActive(const std::string& id) const
{
    for (const VillageNpcActor& a : npcs_)
        if (a.id == id) return a.active;
    return false;
}

bool GameSession::villageNpcSmiling(const std::string& id) const
{
    for (const VillageNpcActor& a : npcs_)
        if (a.id == id) return a.smiling;
    return false;
}

bool GameSession::villageNpcMoving(const std::string& id) const
{
    for (const VillageNpcActor& a : npcs_)
        if (a.id == id) return a.moving();
    return false;
}

glm::vec3 GameSession::villageNpcFoot(const std::string& id) const
{
    for (const VillageNpcActor& a : npcs_)
        if (a.id == id) return a.currentFoot;
    return glm::vec3(0.0f);
}

void GameSession::triggerCameraFocus(const glm::vec3& point)
{
    // 施法 / 通道中不抢玩家瞄准；5s 冷却避免连续触发时镜头乱晃。
    if (focusCooldown_ > 0.0f) return;
    if (combat_.magicGesturePending()) return;
    focusPoint_ = point;
    focusTimer_ = 0.6f;
    focusCooldown_ = 5.0f;
}

void GameSession::tickCameraFocus(float dt)
{
    if (focusCooldown_ > 0.0f) focusCooldown_ = std::max(0.0f, focusCooldown_ - dt);
    if (liberateFxTimer_ > 0.0f) liberateFxTimer_ = std::max(0.0f, liberateFxTimer_ - dt);
    if (focusTimer_ <= 0.0f) return;
    focusTimer_ = std::max(0.0f, focusTimer_ - dt);
    float wantYaw = camYaw_;
    float wantPitch = camPitch_;
    camAnglesToward(player_.state().pos + glm::vec3(0.0f, 0.0f, 1.55f), focusPoint_, wantYaw, wantPitch);
    const float k = std::min(1.0f, dt * 2.4f);
    camYaw_ = approachAngle(camYaw_, wantYaw, 0.21f * k);   // 最多约 12°，不夺玩家控制权
    camPitch_ = glm::mix(camPitch_, std::clamp(wantPitch, -0.75f, 1.15f), k * 0.35f);
}

bool GameSession::debugOpenChest(const std::string& id)
{
    return openChest(id);
}

// ---------------------------------------------------------------------------
// G8：Q 锁定（相机与魔法自动朝向）与手柄输入合并
// ---------------------------------------------------------------------------

bool GameSession::sampleGamepad(PadRawState& out) const
{
    GLFWgamepadstate st;
    if (!glfwJoystickIsGamepad(GLFW_JOYSTICK_1)) return false;
    if (glfwGetGamepadState(GLFW_JOYSTICK_1, &st) != GLFW_TRUE) return false;
    out = PadRawState::fromStandardGlfw(st.axes, 6, st.buttons, 15);
    return true;
}

std::vector<LockCandidate> GameSession::lockCandidates() const
{
    std::vector<LockCandidate> out;
    const ActorRuntime& actors = combat_.actors();
    const glm::vec3 chest = player_.state().pos + glm::vec3(0.0f, 0.0f, 1.15f);
    out.reserve(static_cast<size_t>(actors.count()));
    for (int i = 0; i < actors.count(); ++i) {
        const ActorSpawn& sp = actors.spawn(i);
        if (!actors.alive(i) || actors.dormant(i)) continue;
        LockCandidate c;
        c.id = sp.id;
        c.pos = sp.pos + glm::vec3(0.0f, 0.0f, 0.95f);
        c.alive = true;
        c.visible = true;
        // 墙体遮挡不可锁（起点贴身的碰撞面不算遮挡，避免贴墙时全部失效）。
        RayHit hit;
        const float dist = glm::length(c.pos - chest);
        if (!collision_.empty() && dist > 0.5f && collision_.segmentHit(chest, c.pos, hit) &&
            hit.t + 0.25f < dist)
            c.visible = false;
        out.push_back(std::move(c));
    }
    return out;
}

void GameSession::toggleTeleportMenu()
{
    if (!debugEnabled_) return;
    teleportMenuOpen_ = !teleportMenuOpen_;
    if (teleportMenuOpen_) {
        combat_.cancelPendingGesture();
        if (gameWindow_) setCursorCaptured(gameWindow_, false);
        input_.consumeEdges();
    } else if (gameWindow_) {
        setCursorCaptured(gameWindow_, true);
        suppressBasicTimer_ = 0.15f;
        input_.consumeEdges();
    }
}

void GameSession::requestNewGameFromMenu()
{
    // P0-08：存在有效存档时先弹二次确认；取消前绝不改动旧档任何字节。
    if (hasSaveFile_) {
        newGameConfirmOpen_ = true;
        suppressBasicTimer_ = 0.15f;
    } else {
        startNewGameFromTitle();
    }
}

void GameSession::confirmNewGameOverwrite(bool accept)
{
    if (!newGameConfirmOpen_) return;
    newGameConfirmOpen_ = false;
    if (!accept) {
        suppressBasicTimer_ = 0.15f;
        input_.consumeEdges();
        return;
    }
    // 确认覆盖前把旧存档复制为一次性 .bak 备份（不删原文件，由 startNewGameFromTitle 原子覆盖）。
    std::error_code ec;
    if (std::filesystem::exists(savePathFs_, ec)) {
        std::filesystem::path bak = savePathFs_;
        bak += L".bak";
        std::filesystem::copy_file(savePathFs_, bak, std::filesystem::copy_options::overwrite_existing, ec);
    }
    suppressBasicTimer_ = 0.15f;
    startNewGameFromTitle();
}

bool GameSession::debugLockNearest()
{
    const std::vector<LockCandidate> cands = lockCandidates();
    const std::vector<int> ranked = rankLockCandidates(cands, player_.state().pos, camYaw_, 24.0f);
    if (ranked.empty()) {
        lockTargetId_.clear();
        return false;
    }
    const int idx = ranked.front();
    lockTargetId_ = cands[static_cast<size_t>(idx)].id;
    lockTargetPos_ = cands[static_cast<size_t>(idx)].pos;
    lockCamTimer_ = 0.0f;
    audio_.play(Sfx::UiMove, 0.4f, 1.4f);
    return true;
}

void GameSession::cycleLockOn()
{
    // §6.2：按相机水平前向评分排序；未锁→第一名，已锁→下一项，越过末项→解锁。Q 与鼠标中键共用此入口。
    const std::vector<LockCandidate> cands = lockCandidates();
    const std::vector<int> ranked = rankLockCandidates(cands, player_.state().pos, camYaw_, 24.0f);
    std::vector<std::string> ids;
    ids.reserve(ranked.size());
    for (int idx : ranked) ids.push_back(cands[static_cast<size_t>(idx)].id);
    const int next = nextLockCycleIndex(ids, lockTargetId_);
    if (next < 0) {
        if (lockActive()) audio_.play(Sfx::UiCancel, 0.35f, 1.0f);
        clearLockOn();
        return;
    }
    const int ci = ranked[static_cast<size_t>(next)];
    lockTargetId_ = cands[static_cast<size_t>(ci)].id;
    lockTargetPos_ = cands[static_cast<size_t>(ci)].pos;
    lockCamTimer_ = 0.0f;
    audio_.play(Sfx::UiMove, 0.4f, 1.4f);
}

int GameSession::debugLockCandidateCount() const
{
    return static_cast<int>(lockCandidates().size());
}

void GameSession::showPuzzleHint()
{
    if (!puzzleHintEnabled_) {
        const char* key = "toast.puzzle_hint_off";
        showToast(texts_.has(key) ? texts_.get(key) : std::string("谜题提示已在暂停菜单中关闭"), 2.0f, 1);
        return;
    }
    if (hintCooldown_ > 0.0f) return;
    hintCooldown_ = 2.0f;

    // P0-07：候选打分（主线推进 > 当前场景未完成 Boss / 宝珠 > 普通机关 > 可选副水道 / 收集）。
    struct Cand {
        std::string category;
        std::string text;
        float score = 0.0f;
        glm::vec3 pos{0.0f};
        bool hasPos = false;
        std::vector<std::string> glowNodes;
    };
    std::vector<Cand> cands;
    auto lookupText = [&](const std::string& key, const std::string& fallback) {
        return texts_.has(key) ? texts_.get(key) : fallback;
    };

    // 1) 未解谜题（排除可选副水道高分抢主目标）。
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_ || puzzles_.isSolved(p.id)) continue;
        const bool side = (p.id == "S5_side_water" || p.id.find("side_") != std::string::npos);
        Cand c;
        c.category = side ? "optional" : "puzzle";
        c.score = side ? 20.0f : ((p.type == "sequence" || p.type == "progress" || p.type == "counter") ? 100.0f : 90.0f);
        c.text = lookupText("puzzleHint." + p.id, lookupText("puzzleHint.generic", "先看清机关元素，用右键蓄力 1 秒召唤元素场驱动连续机关。"));
        for (const std::string& tid : p.steps) {
            const TargetDef* td = findTargetDef(tid);
            if (td) c.glowNodes.push_back(td->part);
            if (!c.hasPos) {
                for (const ReactionTarget& rt : combat_.targets()) {
                    if (rt.id == tid) { c.pos = rt.center; c.hasPos = true; break; }
                }
            }
        }
        for (const LinkedPartDef& lp : p.linkedParts) c.glowNodes.push_back(lp.node);
        if (p.counterTarget != c.text) {
            for (const ReactionTarget& rt : combat_.targets()) {
                if (rt.id == p.counterTarget) {
                    c.glowNodes.push_back(rt.part);
                    if (!c.hasPos) { c.pos = rt.center; c.hasPos = true; }
                    break;
                }
            }
        }
        cands.push_back(std::move(c));
    }

    // 2) 未完成交互（重点是取宝珠与关键剧情门；可用条件与 E 完全一致，杜绝提示了却按不了 E）。
    for (const ActiveInteraction& ai : sceneInteractions_) {
        if (!ai.def || !interactionAvailable(*ai.def)) continue;
        const InteractionDef& it = *ai.def;
        Cand c;
        c.pos = ai.pos;
        c.hasPos = true;
        if (!it.grantOrb.empty() && !hasOrb(it.grantOrb)) {
            c.category = "orb";
            c.score = 200.0f;
            c.text = lookupText("puzzleHint." + it.id, lookupText(it.promptKey, "按 E 拾取元素宝珠。"));
        } else if (!it.solvePuzzle.empty() && !puzzles_.isSolved(it.solvePuzzle)) {
            c.category = "interaction";
            c.score = 120.0f;
            c.text = lookupText("puzzleHint." + it.id, lookupText(it.promptKey, "靠近按 E 触发此处机关。"));
        } else if (!it.diaryKey.empty() && !save_.diaries.count(it.diaryKey)) {
            c.category = "collect";
            c.score = 10.0f;
            c.text = "附近有一篇可阅读的日记（靠近按 E），不是主线必需。";
        } else {
            continue;
        }
        cands.push_back(std::move(c));
    }

    // 3) 当前场景已激活 Boss / 队长阶段目标（S4 解铃后进内院触发 Boss 也算）。
    if (boss_.configured() && !boss_.defeated() && boss_.phase() != BossPhase::Dormant) {
        Cand c;
        c.category = "boss";
        c.score = 150.0f;
        const int bi = boss_.actorIndex();
        if (bi >= 0 && bi < combat_.actors().count()) c.pos = combat_.actors().spawn(bi).pos;
        c.hasPos = true;
        if (boss_.windowOpen()) {
            c.score = 180.0f;
            c.text = lookupText("puzzleHint.boss_window", "护盾已破！趁 10 秒输出窗口用左键基础弹集中攻击首领。");
        } else if (boss_.shieldWashing()) {
            const std::string tpl = boss_.def().templateType;
            if (tpl == "ashguard") {
                c.text = boss_.phase2()
                    ? lookupText("puzzleHint.ashguard_phase2", "维持至少 3 盏灯同时亮起累计 10 秒：黑雾吸取时用左键风弹打 Boss 或风场吹散打断。")
                    : lookupText("puzzleHint.ashguard_phase1", "用右键火场或左键火弹点亮至少 2 盏灯座破除护盾；水会浇灭灯，小心别误浇。");
            } else {
                c.text = lookupText("puzzleHint.boss_shield", "对准发光护盾点右键蓄力 1 秒松开召唤元素场，覆盖破盾点 1.5–2 秒即可破盾。");
            }
        } else {
            c.score = 85.0f;
            c.text = lookupText("puzzleHint.boss_fight", "躲避地面红圈与扩散环波（跳跃或左 Ctrl 闪避），抓住招式后摇用左键攻击首领。");
        }
        cands.push_back(std::move(c));
    } else if (boss_.configured() && !boss_.defeated() && boss_.phase() == BossPhase::Dormant &&
               (activeScene_ == "scene_wind_outpost" || activeScene_ == "scene_tide_fort" ||
                activeScene_ == "scene_cinder_ridge")) {
        // 堡垒内试炼门已开但队长尚未触发：明确指引进入内院。
        const bool trialDone = (activeScene_ == "scene_wind_outpost" && puzzles_.isSolved("S4_bell_gate")) ||
                               (activeScene_ == "scene_tide_fort" && puzzles_.isSolved("S5_tide_valve")) ||
                               (activeScene_ == "scene_cinder_ridge" && puzzles_.isSolved("S6_brazier_gate"));
        if (trialDone) {
            Cand c;
            c.category = "boss";
            c.score = 110.0f;
            c.text = lookupText("puzzleHint.boss_trigger", "试炼门已开！穿过闸门继续深入内院触发队长战，击败队长后按 E 取宝珠。");
            cands.push_back(std::move(c));
        }
    }

    // 4) 全局兜底：无可选/当前场景目标时给动态主目标，而不是死文案「这里没有待解的机关了」。
    Cand chosen;
    if (!cands.empty()) {
        chosen = *std::max_element(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
            return a.score < b.score;
        });
    } else {
        chosen.category = "global";
        chosen.text = objectiveText();
        if (chosen.text.empty())
            chosen.text = lookupText("puzzleHint.none", "去三座堡垒或三座建筑推进主线；按 F 骑帚可快速飞往地标。");
    }

    lastHintCategory_ = chosen.category;
    lastHintTargetPos_ = chosen.hasPos ? chosen.pos : (player_.state().pos + glm::vec3(0.0f, 0.0f, 1.2f));
    showToast(chosen.text, 6.0f, 1);
    audio_.play(Sfx::Chime, 0.4f, 0.8f);

    for (const std::string& part : hintGlowParts_) clearNodeStyle(part);
    hintGlowParts_.clear();
    for (const std::string& part : chosen.glowNodes) {
        if (!part.empty() && std::find(hintGlowParts_.begin(), hintGlowParts_.end(), part) == hintGlowParts_.end())
            hintGlowParts_.push_back(part);
    }
    if (chosen.hasPos && chosen.category != "global") {
        vfx_.ring(chosen.pos, 0.5f, 2.2f, 2.4f, glm::vec4(1.5f, 1.15f, 0.42f, 0.62f));
    }
    if (!hintGlowParts_.empty()) hintGlowTimer_ = 2.5f;
}

void GameSession::tickPuzzleHint(float dt)
{
    if (hintCooldown_ > 0.0f) hintCooldown_ = std::max(0.0f, hintCooldown_ - dt);
    if (causalRunFx_ > 0.0f) causalRunFx_ = std::max(0.0f, causalRunFx_ - dt);
    if (hintGlowTimer_ <= 0.0f) return;
    hintGlowTimer_ = std::max(0.0f, hintGlowTimer_ - dt);
    const float pulse = 0.55f + 0.45f * std::sin(simTime_ * 5.2f);
    for (const std::string& part : hintGlowParts_) {
        setNodeStyle(part, glm::vec3(1.0f, 0.93f, 0.66f),
                     glm::vec3(1.15f * pulse, 0.80f * pulse, 0.24f * pulse));
    }
    if (hintGlowTimer_ <= 0.0f) {
        for (const std::string& part : hintGlowParts_) clearNodeStyle(part);
        hintGlowParts_.clear();
        // 发光结束后按当前谜题状态复原火盆 / 灯座等既有染色，避免覆盖其它表现。
        syncSceneVisualState();
    }
}

void GameSession::tickLockOn(float dt)
{
    if (input_.pressed(Action::LockOn)) cycleLockOn();
    if (!lockActive()) return;

    // 目标失效（死亡 / 消失 / 过远）立即解除；位置每帧跟随真实敌人。
    const ActorRuntime& actors = combat_.actors();
    int idx = -1;
    for (int i = 0; i < actors.count(); ++i) {
        if (actors.spawn(i).id == lockTargetId_) { idx = i; break; }
    }
    if (idx < 0 || !actors.alive(idx) || actors.dormant(idx)) {
        clearLockOn();
        return;
    }
    const glm::vec3 feet = player_.state().pos;
    lockTargetPos_ = actors.spawn(idx).pos + glm::vec3(0.0f, 0.0f, 0.95f);
    if (glm::length(lockTargetPos_ - feet) > 24.0f) {
        clearLockOn();
        return;
    }
    // 相机平滑朝向玩家胸口与目标胸口之间的观察点（P0-01 camAnglesToward 符号一致）。
    lockCamTimer_ += dt;
    const glm::vec3 eye = feet + glm::vec3(0.0f, 0.0f, 1.35f);
    const glm::vec3 focus = glm::mix(lockTargetPos_, eye, 0.32f);
    float wantYaw = camYaw_;
    float wantPitch = camPitch_;
    camAnglesToward(eye + glm::vec3(-std::cos(camYaw_) * 2.0f, -std::sin(camYaw_) * 2.0f, 0.0f), focus,
                    wantYaw, wantPitch);
    const float k = 1.0f - std::exp(-6.0f * dt);
    camYaw_ = approachAngle(camYaw_, wantYaw, (2.0f + 6.0f * k) * dt);
    camPitch_ = glm::mix(camPitch_, wantPitch, k);
}

// G9：推进昼夜时钟 / 天气轮换 / 污染补间，并把 clean_/corrupt_ 的首次解放接到污染补间上
// （烽火解放同时把时钟拨到夜晚并保持一段时间，突出山顶火光）。dt<=0 时只做状态对齐（调试切换）。
void GameSession::tickDayNightWeather(float dt)
{
    if (dt > 0.0f) {
        dayNight_.tick(dt);
        weather_.tick(dt);
    }
    for (int i = 0; i < kBuildings; ++i) {
        if (clean_[i] && !pollution_.liberated(i)) {
            pollution_.startLiberationTween(i);
            if (i == 2)
                dayNight_.holdAtHours(envData_.beaconLiberationHours, envData_.beaconNightHoldSeconds);
        }
    }
    for (int i = 0; i < kFortresses; ++i) {
        if (!corrupt_[i] && !pollution_.liberated(3 + i)) pollution_.setLiberatedInstant(3 + i);
    }
    if (dt > 0.0f) pollution_.tick(dt);
    pollutionGrade_ = computePollutionGrade();
    skyPalette_ = dayNight_.palette();
}

// 读档 / 重置时把污染通道直接对齐到 clean_/corrupt_（已解放 = 0，不播补间）。
void GameSession::syncPollutionInstant()
{
    for (int i = 0; i < kBuildings; ++i) {
        if (clean_[i]) pollution_.setLiberatedInstant(i);
        else pollution_.resetPolluted(i);
    }
    for (int i = 0; i < kFortresses; ++i) {
        if (!corrupt_[i]) pollution_.setLiberatedInstant(3 + i);
        else pollution_.resetPolluted(3 + i);
    }
    pollutionGrade_ = computePollutionGrade();
    skyPalette_ = dayNight_.palette();
}

// 当前场景的污染色阶：外景取三座建筑平均值（村庄被三塔污染笼罩），
// 建筑室内取对应建筑 0..2，堡垒室内取对应堡垒 3..5，其余为 0。
float GameSession::computePollutionGrade() const
{
    if (activeScene_ == world_.outdoorSceneId()) {
        float sum = 0.0f;
        for (int i = 0; i < kBuildings; ++i) sum += pollution_.level(i);
        return std::clamp(sum / static_cast<float>(kBuildings), 0.0f, 1.0f);
    }
    struct ScenePollution {
        const char* scene;
        int index;
    };
    static const ScenePollution kMap[] = {
        {"scene_windmill", 0},   {"scene_watermill", 1},   {"scene_beacon", 2},
        {"scene_wind_outpost", 3}, {"scene_tide_fort", 4}, {"scene_cinder_ridge", 5},
    };
    for (const ScenePollution& e : kMap)
        if (activeScene_ == e.scene) return std::clamp(pollution_.level(e.index), 0.0f, 1.0f);
    return 0.0f;
}

// G10（F3）：传送菜单条目——外景村庄出生点 + 每个场景的入口与全部保存点。
std::vector<GameSession::TeleportEntry> GameSession::teleportEntries() const
{
    std::vector<TeleportEntry> out;
    for (const SceneDef& def : world_.scenes()) {
        if (def.isOutdoor()) out.push_back(TeleportEntry{"村庄 · 出生点", def.id, std::string()});
        if (!def.entryAnchor.empty())
            out.push_back(TeleportEntry{def.name + " · 入口", def.id, def.entryAnchor});
        for (const std::string& cp : def.checkpoints)
            out.push_back(TeleportEntry{def.name + " · " + cp, def.id, cp});
    }
    return out;
}

// G10（F3）：直接切到指定场景的指定锚点（室内锚点在 applySceneSwitch 加载后按名字解析）。
bool GameSession::debugTeleportTo(const std::string& sceneId, const std::string& anchorName)
{
    const SceneDef* def = world_.findScene(sceneId);
    if (!def) return false;
    TransitionRequest req;
    req.sceneId = def->id;
    req.indoor = !def->isOutdoor();
    req.yaw = kYawNorth;
    if (req.indoor) {
        req.anchorName = anchorName.empty() ? def->entryAnchor : anchorName;
        req.spawn = glm::vec3(0.0f);
    } else {
        glm::vec3 p(0.0f);
        if (!anchorName.empty() && anchorPosition(def->id, anchorName, p)) {
            req.spawn = p;
            req.anchorName = anchorName;
        } else {
            if (const Landmark* lm = terrain_.findLandmark("village"))
                req.spawn = glm::vec3(lm->x, lm->y, 0.0f);
            req.anchorName.clear();
        }
    }
    std::string err;
    return applySceneSwitch(req, false, err);
}

// G10（F5）：事务式重载 JSON（environment.json + texts.json）——
// 全部读进临时对象并校验通过后才替换运行时数据；失败返回 false 且不改动现状。
// 已解谜题 / 宝珠 / 生命 / 存档进度均不触碰。
bool GameSession::reloadDataTransaction(std::string& error)
{
    error.clear();
    const std::filesystem::path dataDir = assetRoot_ / L"资源" / L"玩法数据";
    EnvironmentData envTmp;
    if (!envTmp.load(dataDir / "environment.json", error)) return false;
    TextData textTmp;
    if (!textTmp.load(dataDir, error)) return false;
    envData_ = std::move(envTmp);
    texts_ = std::move(textTmp);
    windField_.configure(envData_.baseWindDir, envData_.ambientWindRotateDegPerSec,
                         envData_.localGustDuration, envData_.localGustRadius);
    dayNight_.configure(envData_.dayNightCycleSeconds, envData_.startHours,
                        envData_.beaconLiberationHours, envData_.beaconNightHoldSeconds);
    weather_.configure(envData_.clearWeatherSeconds, envData_.rainWeatherSeconds,
                       envData_.fogWeatherSeconds, envData_.rainFogDensity, envData_.fogFogDensity,
                       envData_.rainGroundDouseSeconds);
    pollution_.configure(envData_.cleanTweenSeconds);
    if (texts_.has("toast.data_reloaded"))
        showToast(texts_.get("toast.data_reloaded"), 2.0f, 1);
    return true;
}

// G10（F12）：调试面板状态摘要（场景 / 时刻 / 天气 / 污染 / 生命 / 宝珠 / 解放 / Boss / 未解谜题）。
std::string GameSession::debugStatusSummary() const
{
    char buf[512];
    const SceneDef* def = world_.findScene(activeScene_);
    const char* sceneName = def ? def->name.c_str() : activeScene_.c_str();
    const char* bossText = "无";
    if (boss_.configured())
        bossText = boss_.defeated() ? "已击败" : (boss_.windowOpen() ? "输出窗口" : "战斗中");
    std::snprintf(buf, sizeof(buf),
                  "场景: %s (%s)\n时刻: %.1f 时   天气: %s   污染: %.2f\n"
                  "生命: %d/%d 半心   无敌: %s\n宝珠: 风%d 水%d 火%d   村庄解放: %d/3   Boss: %s",
                  sceneName, activeScene_.c_str(), static_cast<double>(dayNight_.hours()),
                  weather_.kindName(), static_cast<double>(pollutionGrade_), hpHalf_, maxHpHalf_,
                  invincible_ ? "ON" : "OFF", hasOrb("wind") ? 1 : 0, hasOrb("water") ? 1 : 0,
                  hasOrb("fire") ? 1 : 0,
                  (clean_[0] ? 1 : 0) + (clean_[1] ? 1 : 0) + (clean_[2] ? 1 : 0), bossText);
    std::string out = buf;
    out += "\n未解谜题:";
    int shown = 0;
    for (const PuzzleDef& pd : puzzleData_.puzzles()) {
        if (pd.scene != activeScene_ || puzzles_.isSolved(pd.id)) continue;
        out += (shown++ == 0) ? " " : ", ";
        out += pd.id;
    }
    if (shown == 0) out += " 无";
    return out;
}

void GameSession::tickGameplayEnvironment(float dt, const glm::vec3& castOrigin, const glm::vec3& castDir)
{
    if (!(dt > 0.0f)) return;
    tickDayNightWeather(dt);
    const bool rainWet = weather_.rainWet();
    windField_.tick(dt);

    // 木箱烧毁到期重生：若轨道机关尚未解开，复位木箱位移与轨道进度（防死局）。
    const std::vector<std::string> respawned = reactionWorld_.tick(dt);
    for (const std::string& id : respawned) {
        const TargetDef* td = findTargetDef(id);
        const std::string partName = (td && !td->part.empty()) ? td->part : std::string("PART_Crate");
        hiddenParts_.erase(partName);
        setPartEnabled(partName, true);
        clearNodeStyle(partName);
        if (id == "S1_crate" && !puzzles_.isSolved("S1_crate")) {
            puzzles_.resetProgress("S1_crate");
            partTweens_.erase(partName);
            s1CrateValue_ = 0.0f;
            parts_.setValue(partName, 0.0f);
            parts_.setValue("PART_Plate", 0.0f);
            refreshPartPoses();
        }
    }

    // 场地状态区：减速倍率、火区持续半心扣血、燃烧地面火星。
    tickBossRingWaves(dt);
    surfaceZones_.tick(dt, rainWet, envData_.rainGroundDouseSeconds);
    surfaceZones_.accumulatePlayerFireDamage(dt, player_.state().pos);
    const int surfaceHalfDmg = surfaceZones_.consumePendingHalfHeartDamage();
    if (surfaceHalfDmg > 0 && !combat_.snapshot().player.dead) combat_.debugDamagePlayerHalf(surfaceHalfDmg);
    surfaceSpeedMul_ = surfaceZones_.sampleAt(player_.state().pos).speedMultiplier;

    surfaceVisualTimer_ += dt;
    const bool emitVisual = (surfaceVisualTimer_ >= 0.18f);
    if (emitVisual) surfaceVisualTimer_ = 0.0f;
    if (emitVisual) {
        for (const SurfaceZone& z : surfaceZones_.zones()) {
            if (!z.burningVisual || z.remaining <= 0.0f) continue;
            vfx_.ignitableAmbient(z.center, z.radius, 1, 0.18f);
        }
        if (activeScene_ == world_.outdoorSceneId()) {
            const auto pitF = practiceTargetCenters_.find(practiceYard_.fireTargetId);
            if (pitF != practiceTargetCenters_.end()) {
                if (practiceYard_.fireBurning())
                    vfx_.burst(pitF->second, glm::vec4(1.0f, 0.5f, 0.12f, 0.95f), 4, 1.4f, 0.24f,
                               VfxTex::Glow, 0.55f, -1.5f, 0.6f);
                else if (practiceYard_.fireCharredVisible())
                    vfx_.burst(pitF->second, glm::vec4(0.3f, 0.28f, 0.28f, 0.45f), 1, 0.3f, 0.35f,
                               VfxTex::Smoke, 1.1f, 0.2f, 0.8f, 0.8f);
            }
            const auto pitW = practiceTargetCenters_.find(practiceYard_.waterTargetId);
            if (pitW != practiceTargetCenters_.end() && practiceYard_.waterDisplayLevel() > 0.05f) {
                const glm::vec3 wp = pitW->second + glm::vec3(0.0f, 0.0f, -0.5f + practiceYard_.waterDisplayLevel());
                vfx_.burst(wp, glm::vec4(0.3f, 0.7f, 1.0f, 0.85f), 2, 0.7f, 0.14f, VfxTex::Glow, 0.6f, 2.0f, 0.2f);
            }
        }
    }

    // 黯蚀雾：强化风锥吹散，吹散后写 flag 持久化。
    if (fogBasicToastCooldown_ > 0.0f) fogBasicToastCooldown_ = std::max(0.0f, fogBasicToastCooldown_ - dt);
    const PlayerCombatState& pcs = combat_.snapshot().player;
    const bool windStreamActive = (pcs.castPhase == CastPhase::Channeling && pcs.element == Element::Wind);
    float windStreamRange = 12.0f;
    if (const SpellDef* ws = magicData_.findSpell("wind")) windStreamRange = ws->charged.range;
    const CorruptFogEvents fogEv = corruptFog_.tick(dt, windStreamActive, castOrigin, castDir,
                                                    windStreamRange, true, activeSceneGroup_);
    if (!windStreamActive && fogBasicToastCooldown_ <= 0.0f) {
        for (const Projectile& p : combat_.projectiles()) {
            if (p.element != Element::Wind) continue;
            bool nearFog = false;
            for (const CorruptFogZone& z : corruptFog_.zones()) {
                if (z.sceneGroup != activeSceneGroup_ || z.dispelled) continue;
                const glm::vec3 d = z.center - p.pos;
                if (glm::dot(d, d) <= (z.radius + 0.6f) * (z.radius + 0.6f)) { nearFog = true; break; }
            }
            if (nearFog) {
                fogBasicToastCooldown_ = envData_.corruptFogToastCooldown;
                showToast(texts_.get("toast.fog_needs_charged_wind"), 2.2f, 1);
                break;
            }
        }
    }
    for (const std::string& id : fogEv.dispelledIds) {
        save_.flags.insert("fog:" + id);
        std::string werr;
        writeSaveAtomic(savePathFs_, save_, werr);
        for (const CorruptFogZone& z : corruptFog_.zones())
            if (z.id == id)
                vfx_.ring(z.center, 0.2f, 2.5f, 0.5f, glm::vec4(0.55f, 0.85f, 1.0f, 0.8f));
        showToast(texts_.get("toast.fog_dispelled"), 2.0f, 1);
    }
    if (emitVisual && !corruptFog_.zones().empty()) {
        for (const CorruptFogZone& z : corruptFog_.zones()) {
            const float vis = corruptFog_.visibility(z);
            if (vis <= 0.02f) continue;
            for (int i = 0; i < 4; ++i) {
                const float ang = static_cast<float>(i) * 1.5708f + playTime_ * 0.5f + z.center.x;
                VfxSystem::ParticleDesc d;
                d.pos = z.center + glm::vec3(std::cos(ang) * z.radius * 0.55f, std::sin(ang) * z.radius * 0.55f,
                                             static_cast<float>(i % 3 - 1) * 0.35f);
                d.vel = glm::vec3(-std::sin(ang) * 0.35f, std::cos(ang) * 0.35f, 0.12f);
                d.size0 = glm::vec2(z.radius * 1.25f);
                d.size1 = glm::vec2(z.radius * 1.5f);
                d.color0 = glm::vec4(0.23f, 0.15f, 0.34f, 0.55f * vis);
                d.color1 = glm::vec4(0.23f, 0.15f, 0.34f, 0.0f);
                d.tex = VfxTex::Smoke;
                d.additive = false;
                d.life = 0.8f;
                vfx_.spawn(d);
            }
        }
    }

    if (vineToastCooldown_ > 0.0f) vineToastCooldown_ = std::max(0.0f, vineToastCooldown_ - dt);
    tickFireSpread(dt, castOrigin, castDir, windStreamActive);
    tickBuildingAutomation(dt);
    tickSideWaterway(dt);
    // G5 S4 导风口：入口/出口持续显示风的流线（环境线索，提示风弹可被弯管导流）。
    if (activeScene_ == "scene_wind_outpost" && envData_.s4WindDuct.enabled) {
        const DuctRedirectDef& d = envData_.s4WindDuct;
        vfx_.projectileTrail(Element::Wind, d.inlet + glm::vec3(0.0f, -0.35f, 0.0f),
                             glm::vec3(0.0f, 1.0f, 0.0f), dt);
        vfx_.projectileTrail(Element::Wind, d.outlet, glm::normalize(d.outletDir), dt);
    }

    practiceYard_.tick(dt);
    // G7：村庄恢复 / 宝箱动画 / 村民行走与挥手 / 污染烟柱（须在 practiceYard_.tick 之后取到最新进度）。
    tickVillage(dt);
}

void GameSession::handlePracticeReaction(const ReactionEvent& e)
{
    const bool wasFire = practiceYard_.learnedFire();
    const bool wasWind = practiceYard_.learnedWind();
    const bool wasWater = practiceYard_.learnedWater();
    const float windBefore = practiceYard_.windProgress();
    const float waterBefore = practiceYard_.waterDisplayLevel();
    practiceYard_.react(e.targetId, e.action, e.tier == CastTier::Charged, 0.1f);

    glm::vec3 center(0.0f);
    bool haveCenter = false;
    if (auto it = practiceTargetCenters_.find(e.targetId); it != practiceTargetCenters_.end()) {
        center = it->second;
        haveCenter = true;
    } else {
        for (const ReactionTarget& rt : combat_.targets())
            if (rt.id == e.targetId) { center = rt.center; haveCenter = true; break; }
    }
    if (haveCenter && (std::fabs(practiceYard_.windProgress() - windBefore) > 1.0e-4f ||
                       std::fabs(practiceYard_.waterDisplayLevel() - waterBefore) > 1.0e-4f)) {
        vfx_.burst(center, glm::vec4(0.7f, 0.9f, 1.0f, 0.85f), 3, 1.2f, 0.18f, VfxTex::Glow, 0.4f);
    }

    bool newFlag = false;
    auto addFlag = [&](const std::string& f) {
        if (save_.flags.insert(f).second) newFlag = true;
    };
    if (practiceYard_.learnedFire()) addFlag("practice:fire");
    if (practiceYard_.learnedWind()) addFlag("practice:wind");
    if (practiceYard_.learnedWater()) addFlag("practice:water");
    if (practiceYard_.allLearned() && save_.flags.insert("practice:all").second) {
        practiceAllDoneToastShown_ = true;
        showToast(texts_.get("toast.practice_all_done"), 3.5f, 1);
    }
    if (!wasFire && practiceYard_.learnedFire()) showToast(texts_.get("toast.practice_fire_done"), 3.0f, 1);
    if (!wasWind && practiceYard_.learnedWind()) showToast(texts_.get("toast.practice_wind_done"), 3.0f, 1);
    if (!wasWater && practiceYard_.learnedWater()) showToast(texts_.get("toast.practice_water_done"), 3.0f, 1);
    if (newFlag) {
        std::string werr;
        writeSaveAtomic(savePathFs_, save_, werr);
    }
}

const EnvironmentData::VineTargetDef* GameSession::findBeaconVineDef(const std::string& id) const
{
    for (const EnvironmentData::VineTargetDef& vd : envData_.beaconVines)
        if (vd.id == id) return &vd;
    return nullptr;
}

void GameSession::applyBurnedVineVisual(const EnvironmentData::VineTargetDef& vd, bool persist)
{
    hiddenParts_.insert(vd.part);
    setPartEnabled(vd.part, false);
    if (!vd.overlay.empty()) overlays_.setHidden(vd.overlay, true);
    burnedVines_.insert(vd.id);
    if (persist && !vd.burnedFlag.empty()) {
        save_.flags.insert(vd.burnedFlag);
        std::string werr;
        writeSaveAtomic(savePathFs_, save_, werr);
    }
}

void GameSession::handleBeaconVineReaction(const EnvironmentData::VineTargetDef& vd, const ReactionEvent& e)
{
    if (burnedVines_.count(vd.id) || (!vd.burnedFlag.empty() && save_.flags.count(vd.burnedFlag))) {
        if (!hiddenParts_.count(vd.part)) applyBurnedVineVisual(vd, false);
        return;
    }
    if (e.action != "burn") return;   // wet 蒸汽与阻燃拦截由 ReactionWorld 处理，其余动作无效果
    const bool brazierLit = puzzles_.isSolved(vd.brazierPuzzle) &&
                            extinguishedBraziers_.count(vd.brazierPuzzle) == 0;
    if (!brazierLit) {
        if (vineToastCooldown_ <= 0.0f) {
            vineToastCooldown_ = 2.0f;
            showToast(texts_.get("toast.vine_needs_brazier"), 2.4f, 1);
        }
        return;
    }
    applyBurnedVineVisual(vd, true);
    vfx_.burst(vd.center, glm::vec4(1.0f, 0.5f, 0.14f, 0.95f), 22, 3.0f, 0.28f, VfxTex::Glow, 0.95f);
    audio_.play(Sfx::HitFire, 0.85f, 1.0f);
    showToast(texts_.get("toast.vine_burned"), 2.2f, 1);
}

void GameSession::tickFireSpread(float dt, const glm::vec3& castOrigin, const glm::vec3& castDir,
                                 bool windStreamActive)
{
    if (!(dt > 0.0f)) return;

    // 局部风补给（节流 0.3s）：右键持续风通道沿准星水平吹向刷新阵风；飞行中的基础风弹经过火场也补充阵风。
    windGustStreamTimer_ = std::max(0.0f, windGustStreamTimer_ - dt);
    if (windGustStreamTimer_ <= 0.0f) {
        bool emitted = false;
        glm::vec2 streamDir(castDir.x, castDir.y);
        const float sdLen = glm::length(streamDir);
        if (sdLen > 1.0e-4f) streamDir /= sdLen;
        if (windStreamActive && sdLen > 1.0e-4f) {
            glm::vec3 gpos = castOrigin + glm::vec3(streamDir.x, streamDir.y, 0.0f) * 3.5f;
            float radius = envData_.localGustRadius;
            if (activeScene_ == "scene_beacon") {
                const glm::vec3& hc = envData_.beaconHayCenter;
                if (glm::length(glm::vec2(gpos.x - hc.x, gpos.y - hc.y)) < 16.0f) {
                    gpos = glm::vec3((hc.x + envData_.beaconFarBrazier.x) * 0.5f,
                                     (hc.y + envData_.beaconFarBrazier.y) * 0.5f, hc.z);
                    radius = envData_.beaconWindGustRadius;
                }
            }
            windField_.addWindGust(gpos, streamDir, radius, 0.9f);
            emitted = true;
        }
        if (!emitted) {
            for (const Projectile& p : combat_.projectiles()) {
                if (p.element != Element::Wind) continue;
                if (activeScene_ == "scene_beacon") {
                    const glm::vec3& hc = envData_.beaconHayCenter;
                    if (glm::length(glm::vec2(p.pos.x - hc.x, p.pos.y - hc.y)) < 10.0f &&
                        std::fabs(p.pos.z - hc.z) < 5.5f) {
                        windField_.addWindGust(p.pos, glm::vec2(p.dir.x, p.dir.y),
                                               envData_.beaconWindGustRadius, 1.6f);
                        emitted = true;
                        break;
                    }
                } else if (activeScene_ == world_.outdoorSceneId()) {
                    if (glm::length(glm::vec2(p.pos.x - envData_.outdoorGrassCenter.x,
                                              p.pos.y - envData_.outdoorGrassCenter.y)) <
                        envData_.outdoorGrassRadius + 3.5f) {
                        windField_.addWindGust(p.pos, glm::vec2(p.dir.x, p.dir.y),
                                               envData_.beaconWindGustRadius, 1.6f);
                        emitted = true;
                        break;
                    }
                }
            }
        }
        if (emitted) windGustStreamTimer_ = 0.3f;
    }

    // S3 四层网格火推进：火焰格进入远端火盆范围 → 正规 completeProgress(S3_hay_spread) 发效果与链式开门。
    if (activeScene_ == "scene_beacon" || beaconFireGrid_.hasBurning()) {
        beaconFireGrid_.tick(dt, windField_, false);
    }
    if (!puzzles_.isSolved("S3_hay_spread")) {
        if (beaconFireGrid_.hasBurning()) {
            beaconFireEverBurned_ = true;
            beaconFireOutTimer_ = 0.0f;
            const std::vector<FireCellVisual> nearFar =
                beaconFireGrid_.collectVisuals(envData_.beaconFarBrazier, envData_.beaconFarIgniteRadius, 24);
            bool reached = false;
            for (const FireCellVisual& v : nearFar) {
                if (v.state == FireCellState::Burning) { reached = true; break; }
            }
            if (reached) {
                if (!puzzles_.isSolved("S3_hay_ignite")) {
                    if (puzzles_.completeProgress("S3_hay_ignite")) applyPuzzleEffects(false);
                }
                if (puzzles_.completeProgress("S3_hay_spread")) {
                    applyPuzzleEffects(false);
                    beaconFireGrid_.resetAllToDry();
                    beaconFireEverBurned_ = false;
                    beaconFireOutTimer_ = 0.0f;
                    clearNodeStyle("PART_BeaconInt_HayStrip");
                    syncBeaconPuzzleVisuals();
                    const glm::vec3 fp = envData_.beaconFarBrazier + glm::vec3(0.0f, 0.0f, 1.2f);
                    vfx_.burst(fp, glm::vec4(1.0f, 0.55f, 0.16f, 0.98f), 26, 4.0f, 0.32f, VfxTex::Glow, 1.2f);
                    vfx_.ring(fp, 0.3f, 3.2f, 0.6f, glm::vec4(1.0f, 0.62f, 0.2f, 0.9f));
                    audio_.play(Sfx::HitFire, 0.9f, 0.9f);
                    showToast(texts_.get("toast.hay_spread"), 2.8f, 1);
                }
            } else {
                setNodeStyle("PART_BeaconInt_HayStrip", glm::vec3(1.0f, 0.65f, 0.3f), linearFireColor() * 2.0f);
            }
        } else if (beaconFireEverBurned_) {
            beaconFireOutTimer_ += dt;
            if (beaconFireOutTimer_ >= envData_.beaconRetrySeconds) {
                beaconFireGrid_.resetAllToDry();
                beaconFireEverBurned_ = false;
                beaconFireOutTimer_ = 0.0f;
                clearNodeStyle("PART_BeaconInt_HayStrip");
                syncBeaconPuzzleVisuals();
                showToast(texts_.get("toast.hay_retry"), 3.0f, 1);
            }
        }
    } else if (beaconFireEverBurned_ || beaconFireGrid_.hasBurning()) {
        // 已解谜后不再保留残余网格火（远端火盆由 S3_hay_spread 视觉持续点亮）。
        beaconFireGrid_.resetAllToDry();
        beaconFireEverBurned_ = false;
        beaconFireOutTimer_ = 0.0f;
        clearNodeStyle("PART_BeaconInt_HayStrip");
        syncBeaconPuzzleVisuals();
    }

    // 室外草地网格火推进：草地随天气露天淋雨（雨天阻燃并快速浇灭；剧情烽火与室内火盆豁免）。
    outdoorFireGrid_.tick(dt, windField_, weather_.rainWet());
    if (outdoorFireGrid_.hasBurning()) {
        outdoorFireEverBurned_ = true;
        outdoorFireOutTimer_ = 0.0f;
    } else if (outdoorFireEverBurned_) {
        outdoorFireOutTimer_ += dt;
        if (outdoorFireOutTimer_ >= envData_.outdoorGrassRegrowSeconds) {
            outdoorFireGrid_.resetAllToDry();
            outdoorFireEverBurned_ = false;
            outdoorFireOutTimer_ = 0.0f;
        }
    }

    // 火焰/烟雾粒子与燃烧簇点光采样（室内外互斥，点光复用 applyFrameState 剩余预算）。
    fireVisualTimer_ += dt;
    const bool emitFire = (fireVisualTimer_ >= 0.16f);
    if (emitFire) fireVisualTimer_ = 0.0f;
    fireLightPositions_.clear();
    auto emitGridVisuals = [&](const FireGrid& grid, bool beaconGrid) {
        if (beaconGrid != (activeScene_ == "scene_beacon")) return;
        const std::vector<FireCellVisual> vis = grid.collectVisuals(player_.state().pos, 28.0f, 40);
        int flames = 0;
        for (const FireCellVisual& v : vis) {
            if (v.state != FireCellState::Burning) continue;
            if (fireLightPositions_.size() < 3) {
                bool farEnough = true;
                for (const glm::vec3& lp : fireLightPositions_)
                    if (glm::length(lp - v.pos) < 3.0f) { farEnough = false; break; }
                if (farEnough) fireLightPositions_.push_back(v.pos + glm::vec3(0.0f, 0.0f, 0.5f));
            }
            if (!emitFire || flames >= 14) continue;
            ++flames;
            vfx_.burst(v.pos + glm::vec3(0.0f, 0.0f, 0.2f), glm::vec4(1.0f, 0.55f, 0.14f, 0.95f),
                       2, 1.2f, 0.18f, VfxTex::Glow, 0.55f);
            if ((flames & 3) == 0)
                vfx_.burst(v.pos + glm::vec3(0.0f, 0.0f, 0.8f), glm::vec4(0.25f, 0.23f, 0.22f, 0.38f),
                           1, 0.35f, 0.42f, VfxTex::Smoke, 1.2f);
        }
    };
    emitGridVisuals(beaconFireGrid_, true);
    emitGridVisuals(outdoorFireGrid_, false);
}

void GameSession::handleReactionEvent(const ReactionEvent& e)
{
    if (e.tier == CastTier::Basic) triggerReactionPunch(0.7f);
    // §8.4 左键基础火/水弹直接命中 S3 灯座：按新「点灯—守灯」规则推进（4 发火点亮 / 水浇灭）。
    if (e.targetId.rfind("S3_lamp_", 0) == 0 && e.tier == CastTier::Basic &&
        boss_.configured() && boss_.def().templateType == "ashguard") {
        const int ri = std::atoi(e.targetId.c_str() + 8) - 1;
        if (ri >= 0 && ri < 4 && (e.element == Element::Fire || e.element == Element::Water)) {
            boss_.onLampBasicHit(ri, e.element);
            applyBossEvents();
        }
    }

    if (e.action == "light") extinguishedBraziers_.erase(e.targetId);

    if (e.targetId == practiceYard_.fireTargetId || e.targetId == practiceYard_.windTargetId ||
        e.targetId == practiceYard_.waterTargetId) {
        handlePracticeReaction(e);
        return;
    }

    bool brazierExtinguishHandled = false;
    if (envDataReady_) {
        ReactionRulesTarget rr;
        if (const TargetDef* td = findTargetDef(e.targetId)) rr.thick = td->thick;
        if (e.targetId == "S1_thick_vine") rr.thick = true;
        rr.respawnOnBurn = (e.targetId == "S1_crate");
        reactionWorld_.setTargetRules(e.targetId, rr);

        glm::vec3 tCenter = player_.state().pos + glm::vec3(0.0f, 0.0f, 1.0f);
        bool foundTCenter = false;
        for (const ReactionTarget& rt : combat_.targets()) {
            if (rt.id == e.targetId) { tCenter = rt.center; foundTCenter = true; break; }
        }
        if (!foundTCenter) {
            if (e.targetId == "S3_hay") {
                tCenter = envData_.beaconHayCenter;
            } else if (e.targetId == "Outdoor_GrassField") {
                tCenter = glm::vec3(envData_.outdoorGrassCenter.x, envData_.outdoorGrassCenter.y,
                                    terrain_.heightAt(envData_.outdoorGrassCenter.x,
                                                      envData_.outdoorGrassCenter.y) + 0.5f);
            } else if (const EnvironmentData::VineTargetDef* tvd = findBeaconVineDef(e.targetId)) {
                tCenter = tvd->center;
            }
        }
        if (e.element == Element::Wind) {
            const glm::vec2 toTarget(tCenter.x - player_.state().pos.x, tCenter.y - player_.state().pos.y);
            const glm::vec2 blowDir = glm::length(toTarget) > 0.1f ? glm::normalize(toTarget)
                                                                   : windField_.baseDirection();
            const bool spreadWind = (e.targetId == "S3_hay" || e.reactionId == "grass");
            windField_.addWindGust(tCenter, blowDir,
                                   spreadWind ? envData_.beaconWindGustRadius : -1.0f,
                                   spreadWind ? envData_.beaconWindGustDuration : -1.0f);
        }
        const WindSample wsample = windField_.sampleAt(tCenter);
        const ReactionDecision rd = reactionWorld_.onReaction(e, wsample.direction);

        if (rd.showWetSteam) vfx_.steamBurst(tCenter, 0.9f);
        if (e.action == "wet" && shownHints_.insert("g2_wet_fireproof_hint").second)
            showToast(texts_.get("toast.wet_applied_hint"), 2.8f, 0);
        if (rd.showWetBlockedToast) showToast(texts_.get("toast.wet_blocks_fire"), 2.0f, 1);
        if (rd.showThickBasicHint) showToast(texts_.get("toast.thick_needs_charged_fire"), 2.2f, 1);
        if (rd.crateJustBurned) {
            const std::string partName = !e.part.empty() ? e.part : std::string("PART_Crate");
            partTweens_.erase(partName);
            hiddenParts_.insert(partName);
            setPartEnabled(partName, false);
            clearNodeStyle(partName);
            vfx_.burst(tCenter, glm::vec4(1.0f, 0.45f, 0.12f, 0.95f), 14, 3.0f, 0.25f, VfxTex::Glow, 0.7f);
            showToast(texts_.get("toast.crate_burn_respawn"), 2.4f, 1);
            return;
        }
        if (rd.extinguishRollbackSequence) {
            puzzles_.onExtinguishStep(e.targetId, activeScene_);
            extinguishedBraziers_.insert(e.targetId);
            syncCinderBraziers();
            brazierExtinguishHandled = true;
        }
        if (rd.suppress) {
            if (rd.thickProgressTick) {
                thickSparkTimer_ += 0.1f;
                vfx_.burst(tCenter, glm::vec4(1.0f, 0.6f, 0.15f, 0.9f), 3, 1.8f, 0.16f, VfxTex::Glow, 0.35f);
                if (thickSparkTimer_ >= 0.3f) {
                    thickSparkTimer_ = 0.0f;
                    vfx_.floatText(tCenter + glm::vec3(0.0f, 0.0f, 1.0f),
                                   std::to_string(static_cast<int>(rd.thickProgress01 * 100.0f + 0.5f)) + "%",
                                   glm::vec4(1.0f, 0.7f, 0.25f, 1.0f), 0.75f, false, 0.45f);
                }
            }
            return;
        }

        // G3：S1 厚藤帘强化火烧穿唯一一刻（rd.suppress=false 且 action=burn）→ 永久隐藏 + 禁碰 + flag 落盘。
        if (e.targetId == "S1_thick_vine" && e.action == "burn" && !save_.flags.count("S1:thickVineBurned")) {
            const std::string partName = "PART_GP_ThickVine_S1";
            partTweens_.erase(partName);
            hiddenParts_.insert(partName);
            setPartEnabled(partName, false);
            clearNodeStyle(partName);
            save_.flags.insert("S1:thickVineBurned");
            std::string werr;
            writeSaveAtomic(savePathFs_, save_, werr);
            vfx_.burst(tCenter, glm::vec4(1.0f, 0.5f, 0.15f, 0.95f), 24, 3.2f, 0.3f, VfxTex::Glow, 1.0f);
            audio_.play(Sfx::HitFire, 0.9f, 0.95f);
            showToast(texts_.get("toast.vine_burned"), 2.4f, 1);
            return;
        }

        // G3：S3 一至三层藤蔓——必须先点亮本层火盆再火烧（湿阻燃已在上方 rd.suppress 拦截）。
        if (const EnvironmentData::VineTargetDef* vd = findBeaconVineDef(e.targetId)) {
            handleBeaconVineReaction(*vd, e);
            return;
        }

        // G3：1m 网格火——火点燃 / 水浇湿扑灭（风只通过 WindField 改变局部风向，不直接触发蔓延完成）。
        if (e.targetId == "S3_hay") {
            if (e.action == "ignite_spread") {
                beaconFireGrid_.igniteAt(tCenter, envData_.beaconHayRadius);
                if (beaconFireGrid_.hasBurning()) {
                    beaconFireEverBurned_ = true;
                    beaconFireOutTimer_ = 0.0f;
                }
            } else if (e.action == "wet") {
                beaconFireGrid_.applyWater(tCenter, envData_.beaconHayRadius + 0.6f);
            }
        } else if (e.reactionId == "grass" || e.targetId == "Outdoor_GrassField") {
            if (e.action == "ignite_spread") {
                outdoorFireGrid_.igniteAt(tCenter, 1.6f);
                if (outdoorFireGrid_.hasBurning()) {
                    outdoorFireEverBurned_ = true;
                    outdoorFireOutTimer_ = 0.0f;
                }
            } else if (e.action == "wet") {
                outdoorFireGrid_.applyWater(tCenter, 2.4f);
            }
        }
    }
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
                boss_.onShieldProgress(ri, 0.1f, (e.tier == CastTier::Charged) ? 1 : 2);
                applyBossEvents();
            }
        }
    }
    const bool hasPart = !e.part.empty() && world_.findPart(e.part) != nullptr;
    bool styleOverride = false;
    if (e.action == "ring") {
        if (hasPart) partPulses_[e.part] = PartPulse{0.35f, 0.35f};   // 摆动脉冲 0->1->0
        showToast(texts_.get("toast.bell_hit"), 1.2f, 0);
        audio_.play(Sfx::Chime, 0.8f, 1.0f);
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
        audio_.play(Sfx::HitFire, 0.5f, 1.0f);
    } else if (e.action == "ignite_spread" || e.action == "ignite_downwind") {
        // S3 四层组合：火先点燃干草带；风再使火顺风沿干草绳蔓延到远端火盆。
        audio_.play(Sfx::HitFire, 0.5f, 1.0f);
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
        } else if (brazierExtinguishHandled) {
            if (hasPart) {
                clearNodeStyle(e.part);
                styleOverride = true;
            }
            showToast(texts_.get("toast.brazier_water_synced"), 1.6f, 0);
        }
    } else if (e.action == "fan_flame") {
        const ReactionTargetState* fs = envDataReady_ ? reactionWorld_.findState(e.targetId) : nullptr;
        const float brightnessMul = fs ? (1.0f + fs->fanBoost) : 1.2f;
        if (hasPart) {
            setNodeStyle(e.part, glm::vec3(1.0f, 0.7f, 0.4f), linearFireColor() * (1.5f * brightnessMul));
            styleOverride = true;
        }
        // 吹旺视觉：火苗向当前风向倾斜，并喷出更高更亮的橙色火苗粒子。
        if (fs) {
            glm::vec3 fc(0.0f);
            bool haveFc = false;
            for (const ReactionTarget& rt : combat_.targets())
                if (rt.id == e.targetId) { fc = rt.center; haveFc = true; break; }
            if (haveFc) {
                const glm::vec3 leanOffset(fs->fanDir.x, fs->fanDir.y, 0.0f);
                vfx_.burst(fc + leanOffset * (0.25f + fs->fanLeanRad), glm::vec4(1.0f, 0.62f, 0.2f, 0.95f),
                           5, 1.5f, 0.22f * brightnessMul, VfxTex::Glow, 0.5f, -1.6f, 0.6f);
            }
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
            vfx_.splashBurst(center, 0.9f);
            audio_.play(Sfx::HitWater, 0.55f, 1.1f);
        }
    }
    // 反应后的通用着色 / 提示不得覆盖谜题驱动的火盆 / 灯座 / AshGuard 状态；
    // 仅在谜题可视化状态变化或有通用着色写入时同步，避免持续通道每 tick 全量重刷。
    if (styleOverride || e.action == "light" || e.action == "extinguish" ||
        sceneVisualStateHash() != visualHashBefore) syncSceneVisualState();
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
    lastToastText_ = text;
    lastToastTime_ = duration;
}

void GameSession::setCursorCaptured(GLFWwindow* window, bool captured)
{
    cursorCaptured_ = captured;
    if (agentInputActive_) return;   // Agent 模式使用虚拟相机/输入，不改真实光标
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
    return std::max(hitT - kCameraNearMargin, hitT * 0.5f);
}

bool cameraProbeOverlapSphere(const CameraProbe& probe, const glm::vec3& center, float radius)
{
    if (probe.col && probe.col->overlapSphere(center, radius)) return true;
    if (probe.visual && probe.visual->overlapSphere(center, radius)) return true;
    return false;
}

bool cameraProbeRaycastHit(const CameraProbe& probe, const glm::vec3& origin, const glm::vec3& dir,
                           float maxDist, RayHit& out)
{
    bool hit = false;
    float bestT = maxDist;
    RayHit best;
    if (probe.col) {
        RayHit h;
        if (probe.col->raycastHit(origin, dir, maxDist, h) && h.t < bestT) {
            bestT = h.t;
            best = h;
            hit = true;
        }
    }
    if (probe.visual) {
        RayHit h;
        if (probe.visual->raycastHit(origin, dir, maxDist, h) && h.t < bestT) {
            bestT = h.t;
            best = h;
            hit = true;
        }
    }
    if (!hit) return false;
    out = best;
    return true;
}

float cameraSafeSphereDistance(const CameraProbe& probe, const glm::vec3& origin, const glm::vec3& dir,
                               float maxDist, float radius)
{
    if (maxDist <= 0.0f) return 0.0f;
    const bool hasCol = probe.col && !probe.col->empty();
    const bool hasVisual = probe.visual && !probe.visual->empty();
    if (!hasCol && !hasVisual) return maxDist;
    float hi = maxDist;
    RayHit hit;
    if (cameraProbeRaycastHit(probe, origin, dir, maxDist, hit)) hi = std::min(hi, hit.t);
    if (hi <= 0.0f) return 0.0f;
    if (!cameraProbeOverlapSphere(probe, origin + dir * hi, radius)) return hi;
    // 从远到近采样找最远的球体安全点：允许起点与 margin 球重叠（贴墙时目标点退回到墙外一侧）。
    constexpr int kSteps = 24;
    for (int i = kSteps - 1; i >= 0; --i) {
        const float d = hi * static_cast<float>(i) / static_cast<float>(kSteps);
        if (!cameraProbeOverlapSphere(probe, origin + dir * d, radius)) return d;
    }
    return 0.0f;
}

float cameraShoulderBeforeHit(const CameraProbe& probe, const glm::vec3& head, const glm::vec3& right,
                              float baseShoulder, float margin)
{
    if (baseShoulder <= 0.0f) return 0.0f;
    return cameraSafeSphereDistance(probe, head, right, baseShoulder, margin);
}

float cameraShoulderBeforeHit(const CollisionWorld& collision, const glm::vec3& head,
                              const glm::vec3& right, float baseShoulder, float margin)
{
    CameraProbe probe;
    probe.col = &collision;
    return cameraShoulderBeforeHit(probe, head, right, baseShoulder, margin);
}

float cameraSphereDistance(const CameraProbe& probe, const glm::vec3& origin, const glm::vec3& dir,
                           float maxDist, float radius)
{
    if (maxDist <= 0.0f) return 0.0f;
    const bool hasCol = probe.col && !probe.col->empty();
    const bool hasVisual = probe.visual && !probe.visual->empty();
    if (!hasCol && !hasVisual) return maxDist;
    if (radius <= 0.0f) {
        RayHit hit;
        if (!cameraProbeRaycastHit(probe, origin, dir, maxDist, hit)) return maxDist;
        return cameraDistanceBeforeHit(hit.t);
    }
    if (cameraProbeOverlapSphere(probe, origin, radius)) return 0.0f;
    RayHit hit;
    const bool rayHit = cameraProbeRaycastHit(probe, origin, dir, maxDist, hit);
    const bool endBlocked = cameraProbeOverlapSphere(probe, origin + dir * maxDist, radius);
    if (!rayHit && !endBlocked) return maxDist;
    float lo = 0.0f;
    float hi = rayHit ? std::min(hit.t, maxDist) : maxDist;
    if (hi <= 0.0f) return 0.0f;
    // 沿相机吊臂二分查找球体可安全到达的最远位置；比单射线多留出半径，
    // 用户贴弧形外墙斜着看时相机也不会让近裁剪面切进墙体。
    for (int i = 0; i < 12; ++i) {
        const float mid = 0.5f * (lo + hi);
        if (cameraProbeOverlapSphere(probe, origin + dir * mid, radius)) hi = mid;
        else lo = mid;
    }
    return lo;
}

float cameraSphereDistance(const CollisionWorld& collision, const glm::vec3& origin,
                           const glm::vec3& dir, float maxDist, float radius)
{
    CameraProbe probe;
    probe.col = &collision;
    return cameraSphereDistance(probe, origin, dir, maxDist, radius);
}

void GameSession::updateCamera(float dt)
{
    const bool riding = broom_.state() == BroomState::Riding;
    const glm::vec3 head = player_.state().pos + glm::vec3(0.0f, 0.0f, riding ? 1.10f : 1.35f);
    // PT-06：越肩视角——目标点向屏幕右侧偏移，角色落在画面左侧，准星与弹道清晰可见。
    // 相机前向 f = -(cos yaw, sin yaw)，屏幕右向 right = (f.y, -f.x) = (-sin yaw, cos yaw)。
    // 室外偏移大（弹体/光束与角色在屏幕上拉开距离），室内收窄避免贴墙。
    const glm::vec3 right(-std::sin(camYaw_), std::cos(camYaw_), 0.0f);
    const float baseShoulder = (activeSceneGroup_ == 0) ? kShoulderOffset : kShoulderOffsetIndoor;
    CameraProbe probe;
    probe.col = &collision_;
    probe.visual = (activeSceneGroup_ != 0 && !cameraCollision_.empty()) ? &cameraCollision_ : nullptr;
    const bool hasProbe = (probe.col && !probe.col->empty()) || (probe.visual && !probe.visual->empty());
    // 室内越肩先探测：烽火塔螺旋梯贴外墙时，右向偏移正好指向墙，
    // 必须用球体收窄目标点偏移，否则目标点本身会先进入墙体，后续防穿墙射线就失效了。
    float targetShoulder = baseShoulder;
    if (hasProbe) {
        targetShoulder = cameraShoulderBeforeHit(probe, head, right, baseShoulder, kCameraTargetMargin);
    }
    const bool justInitialized = !cameraInit_;
    if (justInitialized) {
        camShoulder_ = targetShoulder;
    } else if (targetShoulder < camShoulder_) {
        camShoulder_ = targetShoulder;   // 遇到墙体立即收窄
    } else {
        camShoulder_ = glm::mix(camShoulder_, targetShoulder, 1.0f - std::exp(-dt * 6.0f));
    }
    const glm::vec3 goal = head + right * camShoulder_;
    if (justInitialized) {
        camTarget_ = goal;
    } else {
        camTarget_ = glm::mix(camTarget_, goal, 1.0f - std::exp(-dt * 12.0f));
    }
    // 平滑跟随可能短暂扫过墙角：从头部到目标点再做球体安全夹紧，保证目标点球体不进入可见结构 / 碰撞体。
    if (hasProbe) {
        const glm::vec3 delta = camTarget_ - head;
        const float len = glm::length(delta);
        if (len > 1.0e-5f) {
            const float safe = cameraSafeSphereDistance(probe, head, delta / len, len, kCameraTargetMargin);
            camTarget_ = head + delta * std::min(1.0f, safe / len);
        }
    }

    const glm::vec3 dir(std::cos(camPitch_) * std::cos(camYaw_),
                        std::cos(camPitch_) * std::sin(camYaw_),
                        std::sin(camPitch_));
    // D6：终章摘要时镜头拉远（不修改用户镜头距离设置）。
    float distLimit = endingSummary_ ? 9.0f : camDist_;
    if (riding) distLimit = std::clamp(distLimit + (input_.held(Action::Sprint) ? 2.6f : 1.0f), 3.0f, 12.0f);
    float safeDist = distLimit;
    if (activeSceneGroup_ == 0) {
        const int kSamples = 16;
        for (int i = 1; i <= kSamples; ++i) {
            const float t = distLimit * float(i) / float(kSamples);
            const glm::vec3 p = camTarget_ + dir * t;
            if (p.z < terrain_.heightAt(p.x, p.y) + 0.35f) {
                safeDist = distLimit * float(i - 1) / float(kSamples);
                break;
            }
        }
        // 室外除地形外还要用球体扫掠避开风车、水车、堡垒等 COL_* 建筑网格。
        if (hasProbe) {
            const float d = cameraSphereDistance(probe, camTarget_, dir, distLimit, kCameraProbeRadius);
            if (d < safeDist) safeDist = d;
        }
    } else if (hasProbe) {
        // 室内跟随相机：同时扫掠可见结构遮挡（含屋顶 / 楼梯）与 COL_* / 动态 COL_PART_*。
        safeDist = cameraSphereDistance(probe, camTarget_, dir, distLimit, kCameraProbeRadius);
    }
    // 不允许把距离抬高到安全距离之外；空间极窄时允许贴近目标点，由下方隐藏角色。
    safeDist = std::clamp(safeDist, 0.0f, std::max(0.0f, distLimit));

    if (justInitialized) {
        camEffDist_ = safeDist;
        cameraInit_ = true;
    } else if (safeDist < camEffDist_) {
        camEffDist_ = safeDist;          // 障碍收紧立即到位，绝不越过墙面
    } else {
        // 离开障碍后缓慢拉回，避免镜头距离突变造成画面弹跳 / 头晕。
        camEffDist_ = glm::mix(camEffDist_, safeDist, 1.0f - std::exp(-dt * 7.0f));
    }
    camEffDist_ = std::clamp(camEffDist_, 0.0f, std::max(0.0f, distLimit));
    // 狭窄处镜头被墙压到贴脸时隐藏角色，避免看到模型内部和遮挡视野。
    if (scene_ && charSkin_ >= 0 && charSkin_ < static_cast<int>(scene_->skins.size())) {
        scene_->skins[charSkin_].visible =
            titleMenu_ || cinematic_.active() || camEffDist_ >= kCameraPlayerHideDist;
    }
    // 最终眼睛位置至少偏离目标点一点点，避免 lookAt 退化（0.03m 远小于目标球余量）。
    if (camEffDist_ < kCameraMinDistance) camEffDist_ = kCameraMinDistance;
    // 每帧更新完相机后统一处理贴镜头敌人遮挡（覆盖标题/叙事/暂停/演出等不走 updateActiveActors 的分支）。
    applyCameraOcclusion();
}

void GameSession::resetCombatFeedbackState()
{
    vfx_.clear();
    channelActive_ = false;
    actorStatusMask_.clear();
    gatedTextTime_.clear();
    aiPrevState_.clear();
    prevCastPhase_ = CastPhase::Idle;
    prevWindingUp_ = false;
    prevWindupTier_ = 0;
    prevCooldown_ = 0.0f;
    prevHpHalf_ = hpHalf_;
    prevGrounded_ = true;
    hasQueuedElement_ = false;
    landSquashTimer_ = 0.0f;
    deadTime_ = 0.0f;
    landedPending_ = false;
    prevPlayerDead_ = false;
    // 体验优化：重生/读档清空场、蓄力、骑帚与牵引状态。
    fieldSys_.clearAll();
    fieldCharge_.reset();
    broom_.reset(player_.state().pos);
    tk_.forceReleaseToSafe();
    meteorWarnings_.clear();
    // 阶段 B：重生 / 读档 / 切场景 → 动画回 Idle 并清空次级摆动，避免甩飞。
    if (playerAnim_) playerAnim_->onRespawn();
    if (scene_ && renderer_ && charSkin_ >= 0 && charSkin_ < static_cast<int>(scene_->skins.size()))
        renderer_->resetSecondary(scene_->skins[charSkin_]);
    fallSpeed_ = 0.0f;
    reactionPunchTimer_ = 0.0f;
    reactionPunchStrength_ = 0.0f;
    reactionPunchCooldown_ = 0.0f;
    hitStopFrozen_ = false;
}

void GameSession::updateStatusPresentation(float dt)
{
    if (!(dt > 0.0f)) return;
    const ActorRuntime& actors = combat_.actors();
    const glm::vec3& pp = player_.state().pos;
    for (int i = 0; i < actors.count(); ++i) {
        if (!actors.alive(i)) continue;
        const ActorSpawn& sp = actors.spawn(i);
        if (glm::distance(sp.pos, pp) > 28.0f) continue;
        if (actors.burning(i)) vfx_.statusAmbient(0, sp.pos + glm::vec3(0.0f, 0.0f, 1.75f), dt);
        if (actors.wet(i)) vfx_.statusAmbient(1, sp.pos + glm::vec3(0.0f, 0.0f, 1.0f), dt);
    }
}

float GameSession::reactionPunchEnvelope() const
{
    if (reactionPunchTimer_ <= 0.0f || reactionPunchStrength_ <= 0.0f) return 0.0f;
    const float p = std::clamp(reactionPunchTimer_ / kReactionPunchDuration, 0.0f, 1.0f);
    return reactionPunchStrength_ * p * p * (3.0f - 2.0f * p);   // 峰值 1 → 平滑回落到 0
}

float GameSession::effectiveFovDeg() const
{
    // C7：基准 FOV 取用户设置；反应瞬态 +3°；骑帚加速 +6°（可在设置里关闭镜头动态）。
    float fov = fovDeg_;
    if (!settings_.disableFlashAndCamMotion) {
        fov += kFovPunchDeg * reactionPunchEnvelope();
        if (broom_.state() == BroomState::Riding) {
            const float boost = std::clamp((broom_.horizontalSpeed() - 14.0f) / 10.0f, 0.0f, 1.0f);
            fov += 6.0f * boost;
        }
    }
    return fov;
}

float GameSession::bloomIntensityScale() const
{
    // G8：守护者解放净化期间（3s）额外提亮，配合演出镜头拉远强调「光重新亮起来」。
    const float lib = liberateFxTimer_ > 0.0f ? 0.55f * (liberateFxTimer_ / 3.0f) : 0.0f;
    return 1.0f + kBloomPunchScale * reactionPunchEnvelope() + lib;
}

void GameSession::triggerReactionPunch(float strength)
{
    if (strength <= 0.0f) return;
    if (reactionPunchCooldown_ > 0.0f && reactionPunchTimer_ > 0.0f) return;
    reactionPunchStrength_ = std::clamp(strength, 0.0f, 1.0f);
    reactionPunchTimer_ = kReactionPunchDuration;
    reactionPunchCooldown_ = kReactionPunchCooldown;
}

void GameSession::advanceReactionModulation(float dt)
{
    if (!(dt > 0.0f)) return;
    if (reactionPunchCooldown_ > 0.0f) reactionPunchCooldown_ = std::max(0.0f, reactionPunchCooldown_ - dt);
    if (reactionPunchTimer_ > 0.0f) {
        reactionPunchTimer_ = std::max(0.0f, reactionPunchTimer_ - dt);
        if (reactionPunchTimer_ <= 0.0f) {
            reactionPunchTimer_ = 0.0f;
            reactionPunchStrength_ = 0.0f;   // 完全归零：无 FOV/Bloom 残留
        }
    }
}

void GameSession::handleIgnitableEvents()
{
    for (const IgnitableEvent& ev : combat_.drainIgnitableEvents()) {
        const IgnitableDef* ig = combat_.ignitables().def(ev.index);
        const float radius = ig ? ig->radius : 1.0f;
        const glm::vec3 flamePos = ev.pos + glm::vec3(0.0f, 0.0f, 0.25f);
        switch (ev.type) {
        case IgnitableEventType::Ignited: {
            const glm::vec4 fireCol(1.7f, 0.62f, 0.16f, 0.95f);
            vfx_.burst(flamePos, fireCol, 12, 3.2f * std::max(0.8f, radius), 0.36f, VfxTex::Flame, 0.55f,
                       -0.6f, 0.5f, 1.8f);
            vfx_.ring(ev.pos, 0.3f, 1.6f + radius, 0.42f, glm::vec4(1.55f, 0.58f, 0.14f, 0.72f));
            vfx_.addFlash(0.035f, glm::vec3(1.0f, 0.55f, 0.2f), 0.14f);
            audio_.play(Sfx::HitFire, 0.65f, 1.0f);
            break;
        }
        case IgnitableEventType::Spread: {
            vfx_.beam(ev.sourcePos + glm::vec3(0.0f, 0.0f, 0.45f),
                      ev.pos + glm::vec3(0.0f, 0.0f, 0.45f), 0.24f, 0.12f,
                      glm::vec4(1.6f, 0.55f, 0.12f, 0.82f), 0.32f, VfxTex::FireJet);
            vfx_.burst(flamePos, glm::vec4(1.7f, 0.62f, 0.16f, 0.95f), 10, 3.0f, 0.32f, VfxTex::Flame, 0.5f,
                       -0.5f, 0.5f, 1.8f);
            vfx_.ring(ev.pos, 0.3f, 1.4f + radius, 0.4f, glm::vec4(1.5f, 0.55f, 0.12f, 0.68f));
            audio_.play(Sfx::HitFire, 0.55f, 1.12f);
            break;
        }
        case IgnitableEventType::Doused: {
            vfx_.steamBurst(flamePos, 1.15f);
            vfx_.splashBurst(ev.pos + glm::vec3(0.0f, 0.0f, 0.15f), 0.85f);
            vfx_.ring(ev.pos, 0.4f, 1.6f + radius, 0.36f, glm::vec4(0.62f, 0.82f, 1.0f, 0.55f));
            audio_.play(Sfx::Steam, 0.8f, 1.0f);
            break;
        }
        case IgnitableEventType::Ember: {
            vfx_.burst(flamePos, glm::vec4(1.25f, 0.38f, 0.1f, 0.72f), 5, 1.7f, 0.26f, VfxTex::Flame,
                       0.45f, 0.4f, 0.4f, 1.5f);
            for (int k = 0; k < 2; ++k) {
                VfxSystem::ParticleDesc sm;
                sm.pos = flamePos + glm::vec3((k == 0 ? -0.2f : 0.2f) * radius, 0.1f * radius, 0.1f);
                sm.vel = glm::vec3(0.0f, 0.0f, 0.9f);
                sm.size0 = glm::vec2(0.35f, 0.35f);
                sm.size1 = glm::vec2(0.9f, 0.9f);
                sm.rot = 1.7f * k;
                sm.color0 = glm::vec4(0.16f, 0.14f, 0.13f, 0.32f);
                sm.color1 = glm::vec4(0.2f, 0.18f, 0.17f, 0.0f);
                sm.tex = VfxTex::SmokeWisp;
                sm.additive = false;
                sm.life = 0.7f;
                vfx_.spawn(sm);
            }
            break;
        }
        case IgnitableEventType::Scorched: {
            VfxSystem::ParticleDesc sm;
            sm.pos = flamePos;
            sm.vel = glm::vec3(0.0f, 0.0f, 0.55f);
            sm.size0 = glm::vec2(0.4f, 0.4f);
            sm.size1 = glm::vec2(1.0f, 1.0f);
            sm.color0 = glm::vec4(0.14f, 0.12f, 0.11f, 0.26f);
            sm.color1 = glm::vec4(0.18f, 0.16f, 0.15f, 0.0f);
            sm.tex = VfxTex::SmokeWisp;
            sm.additive = false;
            sm.life = 1.0f;
            vfx_.spawn(sm);
            break;
        }
        case IgnitableEventType::Cleared:
            break;
        }
    }
}

void GameSession::updateIgnitablePresentation(float dt)
{
    if (!(dt > 0.0f)) return;
    const IgnitableRuntime& ig = combat_.ignitables();
    for (int i = 0; i < ig.count(); ++i) {
        const IgnitableDef* def = ig.def(i);
        if (!def) continue;
        const int state = static_cast<int>(ig.state(i));
        if (state == 0) continue;
        vfx_.ignitableAmbient(def->position, def->radius, state, dt);
    }
}

glm::vec3 GameSession::castOrigin(const glm::vec3& aimDir) const
{
    const glm::vec3 p = player_.state().pos;
    glm::vec3 f(aimDir.x, aimDir.y, 0.0f);
    const float fl = glm::length(f);
    f = fl > 1.0e-4f ? f / fl : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 r(f.y, -f.x, 0.0f);   // 角色右手侧
    return p + glm::vec3(0.0f, 0.0f, 1.25f) + r * 0.42f + f * 0.45f;
}

glm::vec3 GameSession::channelEndPoint(const glm::vec3& origin, const glm::vec3& dir, float range) const
{
    glm::vec3 end = origin + dir * range;
    RayHit h;
    if (collision_.segmentHit(origin, end, h)) {
        // RayHit.t 为沿射线的米数（不是比例）。
        end = origin + dir * std::max(0.4f, h.t - 0.05f);
    }
    if (activeSceneGroup_ == 0) {
        float t = 0.0f;
        const float len = glm::length(end - origin);
        if (len > 0.5f && terrain_.raycast(origin, dir, len, t))
            end = origin + dir * std::max(0.4f, t - 0.05f);
    }
    return end;
}

glm::vec3 GameSession::channelFocusPoint(const glm::vec3& origin, const glm::vec3& end, const glm::vec3& dir) const
{
    const float len = glm::length(end - origin);
    glm::vec3 h(dir.x, dir.y, 0.0f);
    const float hl = glm::length(h);
    h = hl > 1.0e-4f ? h / hl : glm::vec3(0.0f, 1.0f, 0.0f);
    const float d = std::clamp(len * 0.6f, 1.5f, 4.5f);
    glm::vec3 f = origin + h * d;
    if (activeSceneGroup_ == 0 && terrain_.loaded()) {
        f.z = terrain_.heightAt(f.x, f.y);
    } else {
        f.z = player_.state().pos.z;
    }
    return f;
}

void GameSession::handleProjectileImpactEvents()
{
    for (const ProjectileImpactEvent& ev : combat_.drainProjectileImpactEvents()) {
        const float scale = ev.kind == 0 ? 0.55f : 1.0f;
        vfx_.projectileImpact(ev.element, ev.pos, ev.normal, scale, ev.kind == 3);
        if (ev.kind == 1 || ev.kind == 2 || ev.kind == 4)
            audio_.play(elementHitSfx(ev.element), 0.32f, 1.1f);
    }
}

void GameSession::processCombatTransitions(const PlayerCombatState& pcs, const glm::vec3& aimDir, float step)
{
    const glm::vec3 origin = castOrigin(aimDir);
    float range = 12.0f;
    if (const SpellDef* sp = magicData_.findSpell(elementName(pcs.element)))
        range = sp->charged.range > 0.0f ? sp->charged.range : sp->basic.range;

    const bool wasCharging = prevCastPhase_ == CastPhase::Charging;
    const bool wasChanneling = prevCastPhase_ == CastPhase::Channeling;
    const glm::vec4 elemCol = VfxSystem::elementColor(pcs.element, 1.0f);
    // 阶段 C：施法前摇上升沿驱动上半身施法动作（基础从 basicStart 起 quickSpeed；强化从 0 起 castSpeed，
    // 动作到达 releaseMark 的时刻与 CombatRuntime 释放帧一致）。
    if (pcs.windingUp && !prevWindingUp_ && playerAnim_) {
        const Element wel = static_cast<Element>(std::clamp<int>(pcs.windupElement, 0, 2));
        if (pcs.windupTier == 0) playerAnim_->onBasicCast(wel);
        else playerAnim_->onChargedReleaseStarted(wel);
    }
    prevWindingUp_ = pcs.windingUp;
    prevWindupTier_ = pcs.windupTier;
    if (!wasCharging && pcs.castPhase == CastPhase::Charging) {
        if (playerAnim_) playerAnim_->onChargeStarted(pcs.element);
        audio_.play(Sfx::Charge, 0.75f, 1.0f);
        vfx_.ring(player_.state().pos, 0.4f, 1.1f, 0.3f, VfxSystem::elementColor(pcs.element, 0.5f));
        VfxGlyph g;
        g.pos = origin;
        g.size = 0.85f;
        g.layer = 3;
        g.billboard = true;
        g.alpha = 0.8f;
        g.color = elemCol;
        vfx_.glyph(g, 0.24f, 5.0f);
        vfx_.glint(origin, VfxSystem::elementColor(pcs.element, 0.75f), 0.32f);
    }
    if (!wasChanneling && pcs.castPhase == CastPhase::Channeling) {
        if (playerAnim_) playerAnim_->onChannelStarted();
        // 阶段 D：进入 Channeling → 落点大形态登场（大龙卷 / 雨云暴雨 / 火球炎爆），释放音效。
        const glm::vec3 endNow = channelEndPoint(origin, aimDir, range);
        const glm::vec3 focusNow = channelFocusPoint(origin, endNow, aimDir);
        vfx_.channelErupt(pcs.element, origin, focusNow, aimDir);
        audio_.play(elementCastSfx(pcs.element), 0.95f, 0.9f);
        VfxGlyph g;
        g.pos = origin;
        g.size = 1.35f;
        g.layer = 1;
        g.billboard = true;
        g.alpha = 0.85f;
        g.color = elemCol;
        vfx_.glyph(g, 0.34f, 6.0f);
        VfxGlyph g2 = g;
        g2.layer = 0;
        g2.size = 0.95f;
        vfx_.glyph(g2, 0.26f, -4.0f);
    }
    if (wasChanneling && pcs.castPhase != CastPhase::Channeling) {
        if (playerAnim_) playerAnim_->onChannelEnded();
        // 阶段 D：离开 Channeling → 收束散场（龙卷收束 / 雨云消散 / 炎爆收束）。
        vfx_.channelRelease(pcs.element, channelOrigin_, channelFocusPoint(channelOrigin_, channelEnd_, channelDir_),
                            channelDir_, range);
    }
    if (pcs.castPhase == CastPhase::Charging) {
        vfx_.channelCharge(pcs.element, origin, pcs.chargeTime, step);
    }
    if (pcs.castPhase == CastPhase::Channeling) {
        const glm::vec3 end = channelEndPoint(origin, aimDir, range);
        channelActive_ = true;
        channelOrigin_ = origin;
        channelDir_ = aimDir;
        channelEnd_ = end;
        vfx_.channelStream(pcs.element, origin, aimDir, end, pcs.channelTime, step);
    } else {
        channelActive_ = false;
    }
    // 基础施法：冷却从 0 变为 >0 且不在通道结束帧 → 枪口闪光 + 音效
    if (pcs.castPhase == CastPhase::Idle && prevCastPhase_ == CastPhase::Idle &&
        prevCooldown_ <= 1.0e-3f && pcs.cooldown > 1.0e-3f) {
        vfx_.muzzle(pcs.element, origin, aimDir);
        audio_.play(elementCastSfx(pcs.element), 0.8f, 1.02f);
        vfx_.addShake(0.012f, 0.1f);
        // P5：基础弹体释放瞬间的手前法阵闪 + glint。
        VfxGlyph g;
        g.pos = origin + aimDir * 0.15f;
        g.size = 1.0f;
        g.layer = 3;
        g.billboard = true;
        g.alpha = 0.85f;
        g.color = elemCol;
        vfx_.glyph(g, 0.22f, 8.0f);
        vfx_.glint(origin + aimDir * 0.3f, VfxSystem::elementColor(pcs.element, 0.85f), 0.36f);
    }
    // 玩家受击：扣血边沿 → 粒子 / 震动 / 音效 / 顿帧
    if (pcs.hpHalf < prevHpHalf_) {
        const glm::vec3 pp = player_.state().pos + glm::vec3(0.0f, 0.0f, 0.9f);
        vfx_.playerHurt(pp, player_.state().yaw);
        audio_.play(Sfx::PlayerHurt, 0.95f, 1.0f);
        vfx_.addHitstop(0.05f);
        if (!pcs.dead && playerAnim_) playerAnim_->onHurt();
    }
    // 死亡边沿（阶段 B：全身死亡 clip 保持末帧）
    if (pcs.dead && !prevPlayerDead_) {
        if (playerAnim_) playerAnim_->onDied();
    }
    prevPlayerDead_ = pcs.dead;
    // 落地尘土 + 音效
    const PlayerState& psNow = player_.state();
    if (!prevGrounded_ && psNow.grounded) {
        landSquashTimer_ = 0.12f;   // C1：落地压缩
        landedPending_ = true;      // 阶段 B：落地动作边沿
    }
    if (!psNow.grounded) {
        fallSpeed_ = std::max(fallSpeed_, std::max(0.0f, -psNow.vel.z));
    } else if (!prevGrounded_ && fallSpeed_ > 2.5f) {
        vfx_.landDust(psNow.pos, fallSpeed_);
        audio_.play(Sfx::Land, std::min(0.85f, 0.35f + fallSpeed_ * 0.03f), 1.0f);
        fallSpeed_ = 0.0f;
    } else if (psNow.grounded) {
        fallSpeed_ = 0.0f;
    }
    prevCastPhase_ = pcs.castPhase;
    prevCooldown_ = pcs.cooldown;
    prevHpHalf_ = pcs.hpHalf;
    prevGrounded_ = psNow.grounded;
}

glm::mat4 GameSession::hudViewProj(const glm::vec2& displaySize) const
{
    const float aspect = displaySize.y > 0.0f ? displaySize.x / displaySize.y : 16.0f / 9.0f;
    glm::vec3 target = camTarget_;
    float yaw = camYaw_;
    float pitch = camPitch_;
    float dist = camEffDist_;
    if (cinematic_.active()) {
        const CinematicFrame f = cinematic_.frame();
        const glm::vec3 d = f.camPos - f.lookAt;
        const float len = glm::length(d);
        target = f.lookAt;
        if (len > 1.0e-4f) {
            yaw = std::atan2(d.y, d.x);
            pitch = std::asin(std::clamp(d.z / len, -1.0f, 1.0f));
            dist = len;
        }
    } else {
        if (!settings_.disableShake) {
            const glm::vec2 sh = vfx_.shakeAngles();
            yaw += sh.x;
            pitch += sh.y;
        }
    }
    const float cp = std::cos(pitch);
    const glm::vec3 eye = target + dist * glm::vec3(cp * std::cos(yaw), cp * std::sin(yaw), std::sin(pitch));
    const glm::mat4 v = glm::lookAt(eye, target, glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::mat4 p = glm::perspective(glm::radians(effectiveFovDeg()), aspect, 0.4f, 2000.0f);
    return p * v;
}

void GameSession::update(GLFWwindow* window, SceneRenderer& /*renderer*/, float dt)
{
    // dt 钳制在 main.cpp 单一处完成（≤ 0.1s）；会话内不再二次钳制。
    if (!window || !scene_ || !renderer_) return;
    audio_.update();
    updateBgm(dt);
    updateAudioExperience(dt);

    gameWindow_ = window;
    if (suppressBasicTimer_ > 0.0f) suppressBasicTimer_ = std::max(0.0f, suppressBasicTimer_ - dt);
    if (firstUpdate_) {
        firstUpdate_ = false;
        setCursorCaptured(window, !titleMenu_);
    }
    if (!debugEnabled_ && teleportMenuOpen_) teleportMenuOpen_ = false;
    if (debugEnabled_ && teleportMenuOpen_ && input_.held(Action::BasicMagic)) { /* F3 打开时按钮点击不触发施法 */ }

    // ---- input sampling ----
    if (agentInputActive_) {
        input_.update(agentRaw_, agentMove_);
        agentRaw_.fill(false);   // 按住语义：调用方每帧重新写入；边沿在本帧消费
        padConnected_ = false;
    } else {
        // G8：手柄（GLFW 标准映射）与键盘鼠标合并，键盘优先；无手柄时完全走原路径。
        PadRawState padRaw;
        PadMappedInput* padArg = nullptr;
        // P0-10：手柄默认关闭（gamepadEnabled_），仅显式 --gamepad 才轮询合并。
        if (gamepadEnabled_ && sampleGamepad(padRaw)) {
            padConnected_ = true;
            padCur_ = withGamepadEdges(mapGamepadInput(padRaw, dt), padPrev_);
            padPrev_ = padCur_;
            padArg = &padCur_;
        } else {
            padConnected_ = false;
            padPrev_ = PadMappedInput{};
            padCur_ = PadMappedInput{};
        }
        // P0-08：模态/暂停/标题/轮盘/F3 传送菜单/新游戏确认期间 poll(gameplayEnabled=false)，
        // 清理施法/冲刺/移动状态并同步 prev，防止关菜单残留 LMB held 立即放弹。
        const bool uiModalPoll = titleMenu_ || endingSummary_ || storyActive_ || dialogueOpen_ ||
                                 diaryOpen_ || paused_ || wheel_.open() || newGameConfirmOpen_ ||
                                 (teleportMenuOpen_ && debugEnabled_);
        input_.poll(window, !uiModalPoll, padArg);
        if (padArg && gamepadEnabled_ && !uiModalPoll) {
            if (padArg->cycleRightPressed) cycleElement(1);
            else if (padArg->cycleLeftPressed) cycleElement(-1);
        }
    }
    // G8：Q 锁定推进（切换 / 失效解除 / 相机跟随）——模态与暂停期间不接管相机。
    if (!titleMenu_ && !endingSummary_ && !storyActive_ && !dialogueOpen_ && !diaryOpen_ && !paused_) {
        tickLockOn(dt);
        tickPuzzleHint(dt);
        tickCameraFocus(dt);
    }
    // §12.4：全局设置 0.4s 防抖落盘（saves/settings.json）
    tickSettingsPersistence(dt);

    // ---- P0-08：新游戏覆盖存档二次确认（优先于标题菜单按键与 Esc）----
    if (newGameConfirmOpen_) {
        if (cursorCaptured_) setCursorCaptured(window, false);
        if (pendingNewGameConfirmChoice_ != 0) {
            const int ch = pendingNewGameConfirmChoice_;
            pendingNewGameConfirmChoice_ = 0;
            confirmNewGameOverwrite(ch == 2);
        } else if (input_.pressed(Action::Pause)) confirmNewGameOverwrite(false);
        else if (input_.pressed(Action::Interact)) confirmNewGameOverwrite(true);
        input_.consumeEdges();
        updateCamera(dt);
        return;
    }

    // ---- M6：主菜单（标题画面）冻结世界，只处理按钮回调 ----
    if (titleMenu_) {
        if (pendingTitleAction_ != 0) {
            const int action = pendingTitleAction_;
            pendingTitleAction_ = 0;
            if (action == 1) requestNewGameFromMenu();
            else if (action == 2 && hasSaveFile_) closeTitleMenu();
        }
        if (!titleMenu_) setCursorCaptured(window, true);
        input_.consumeEdges();
        updateCamera(dt);
        return;
    }

    // ---- 体验优化：旅行手记 J / M（模态；世界冻结；打开释放鼠标捕获由 drawHud 侧处理）----
    if (!handbook_.open && !storyActive_ && !dialogueOpen_ && !diaryOpen_ && !paused_ &&
        !cinematic_.active() && !fade_.active() && !wheel_.open()) {
        if (input_.pressed(Action::Journal)) {
            toggleHandbookOrMap(HandbookTab::Journey);
            input_.consumeEdges();
        } else if (input_.pressed(Action::Map)) {
            toggleHandbookOrMap(HandbookTab::Map);
            input_.consumeEdges();
        }
    }
    if (handbook_.open) {
        if (cursorCaptured_) setCursorCaptured(window, false);
        if (input_.pressed(Action::Pause)) {
            closeHandbook();
        } else if (input_.pressed(Action::Journal) && handbook_.tab == HandbookTab::Journey) {
            closeHandbook();
        } else if (input_.pressed(Action::Map) && handbook_.tab == HandbookTab::Map) {
            closeHandbook();
        } else if (input_.pressed(Action::Journal)) {
            handbook_.openTab(HandbookTab::Journey);
            audio_.play(Sfx::Paper, 0.55f);
        } else if (input_.pressed(Action::Map)) {
            handbook_.openTab(HandbookTab::Map);
            audio_.play(Sfx::Paper, 0.55f);
        } else if (input_.pressed(Action::WheelSlot1)) { handbook_.openTab(HandbookTab::Journey); audio_.play(Sfx::Paper, 0.55f); }
        else if (input_.pressed(Action::WheelSlot2)) { handbook_.openTab(HandbookTab::Map); audio_.play(Sfx::Paper, 0.55f); }
        else if (input_.pressed(Action::WheelSlot3)) { handbook_.openTab(HandbookTab::Spells); audio_.play(Sfx::Paper, 0.55f); }
        else if (input_.pressed(Action::WheelSlot4)) { handbook_.openTab(HandbookTab::Diary); audio_.play(Sfx::Paper, 0.55f); }
        if (!handbook_.open) {
            suppressBasicTimer_ = 0.15f;
            setCursorCaptured(window, true);
        }
        input_.consumeEdges();
        updateCamera(dt);
        return;
    }

    // ---- D6：终章统计摘要（冻结世界；鼠标或键盘返回标题）----
    if (endingSummary_) {
        // 摘要出现时立即释放鼠标（鼠标可点两按钮；键盘 E/空格 = 默认高亮「留下来继续看看」）
        if (cursorCaptured_) setCursorCaptured(window, false);
        endingSummaryTime_ += dt;
        const bool keyboardStay = endingSummaryTime_ >= 0.4f &&
                                  (input_.pressed(Action::Interact) || input_.pressed(Action::Jump));
        if (pendingEndingTitle_) {
            pendingEndingTitle_ = false;
            returnToTitleFromEnding();
            setCursorCaptured(window, false);
        } else if (keyboardStay) {
            stayInWorldAfterEnding();
        }
        input_.consumeEdges();
        updateCamera(dt);
        return;
    }

    // ---- M6：开场 / 终章字幕叙事（世界冻结，E / 空格 / Esc 跳过）----
    if (storyActive_) {
        // Esc 栈 §4：演出/叙事状态按 Esc 进暂停（计时冻结），E / 空格才是跳过。
        if (input_.pressed(Action::Pause)) {
            paused_ = true;
            suppressBasicTimer_ = 0.15f;
            setCursorCaptured(window, false);
        } else if (input_.pressed(Action::Interact) || input_.pressed(Action::Jump)) {
            skipStory();
        } else {
            advanceStory(dt);
        }
        input_.consumeEdges();
        updateCamera(dt);
        return;
    }

    // ---- M6：村庄 NPC 对话（世界冻结；1/2 选择选项，选择后 E / Esc 关闭）----
    if (dialogueOpen_) {
        if (dialogueReplyOption_ < 0) {
            int choice = -1;
            if (input_.pressed(Action::WheelSlot1)) choice = 0;        // 数字键 1
            else if (input_.pressed(Action::WheelSlot2)) choice = 1;  // 数字键 2
            if (choice >= 0) chooseDialogueOption(choice);
            else if (input_.pressed(Action::Pause) || input_.pressed(Action::Interact))
                closeDialogue();
        } else if (input_.pressed(Action::Interact) || input_.pressed(Action::Pause) ||
                   input_.pressed(Action::Jump)) {
            closeDialogue();
        }
        input_.consumeEdges();
        updateCamera(dt);
        return;
    }

    // ---- 暂停菜单交互（drawHud 在上一帧写入 pendingPauseAction_）----
    if (!diaryOpen_ && pendingPauseAction_ != 0) {
        const int action = pendingPauseAction_;
        pendingPauseAction_ = 0;
        if (action == 1 || action == 2) {
            audio_.play(Sfx::UiConfirm, 0.8f);
            paused_ = false;
            setCursorCaptured(window, true);
            suppressBasicTimer_ = 0.15f;
            input_.consumeEdges();
            if (action == 2) {
                const bool indoor = activeSceneGroup_ != 0;
                const char* key = indoor ? "toast.respawn_manual" : "toast.respawn_manual_outdoor";
                const std::string fallback = indoor ? std::string("已回到最近检查点")
                                                    : std::string("已回到村庄出生点");
                triggerRespawn(texts_.has(key) ? texts_.get(key) : fallback);
            }
        } else if (action == 3) {
            audio_.play(Sfx::UiCancel, 0.8f);
            if (settingsDebounce_.dirty()) {
                std::string serr;
                saveSettingsAtomic(settingsPath_, settings_, serr);
                settingsDebounce_.clear();
            }
            quitRequested_ = true;
            return;
        } else if (action == 4) {
            // C7：暂停菜单「返回标题」。
            audio_.play(Sfx::UiCancel, 0.8f);
            returnToTitleFromEnding();
            setCursorCaptured(window, false);
            input_.consumeEdges();
            updateCamera(dt);
            return;
        }
    }

    // ---- M6：日记纸张弹窗（模态：世界冻结；E / Esc 关闭，不再同时触发暂停）----
    if (diaryOpen_) {
        if (input_.pressed(Action::Interact) || input_.pressed(Action::Pause)) {
            diaryOpen_ = false;
            diaryKey_.clear();
            promptText_.clear();
        }
        input_.consumeEdges();
        updateCamera(dt);
        return;
    }

    // ---- P2/C4：Tab 元素轮盘（按 Tab 打开并冻结世界，再按 Tab / 4 / Esc 取消；1/2/3 选元素立即提交）----
    auto recenterCursor = [&]() {
        if (agentInputActive_) { skipMouse_ = true; return; }
        if (!cursorCaptured_) return;
        int ww = 0, wh = 0;
        glfwGetWindowSize(window, &ww, &wh);
        if (ww > 0 && wh > 0) glfwSetCursorPos(window, double(ww) * 0.5, double(wh) * 0.5);
        skipMouse_ = true;
    };
    if (!wheel_.open() && input_.pressed(Action::Wheel) && wheel_.tryOpen(wheelCanOpen())) {
        audio_.play(Sfx::UiOpen, 0.7f);
        recenterCursor();
        input_.consumeEdges();
        return;   // 轮盘开启帧也不推进模拟 / 相机 / 鼠标视角
    }
    if (wheel_.open()) {
        WheelRuntime::Input wi;
        wi.slot1 = input_.pressed(Action::WheelSlot1);
        wi.slot2 = input_.pressed(Action::WheelSlot2);
        wi.slot3 = input_.pressed(Action::WheelSlot3);
        wi.slot4 = input_.pressed(Action::WheelSlot4);
        wi.esc = input_.pressed(Action::Pause);
        wi.tabHeld = input_.held(Action::Wheel);
        wi.toggleClose = input_.pressed(Action::Wheel);   // C4：再按 Tab 关闭（无需按住）
        const WheelRuntime::Result res = wheel_.tick(wi);
        if (res == WheelRuntime::Result::Open) {
            skipMouse_ = true;   // 轮盘期间鼠标位移不计入相机；关闭时重置中心 + 跳帧
            input_.consumeEdges();
            return;   // 轮盘保持打开：世界、VFX、角色动画与鼠标视角全部冻结
        }
        applyWheelResult(res);
        recenterCursor();
        input_.consumeEdges();   // 关闭帧丢弃全部边沿，不补发 LMB/RMB 等
        updateCamera(dt);
        return;
    }

    // ---- P0-08 Esc 分层栈（本函数上方的确认框/对话/日记/轮盘模态各自消费后 return）----
    // F3 传送菜单优先于暂停关闭；其余游戏/演出状态切换暂停（演出计时冻结）。
    if (input_.pressed(Action::Pause)) {
        if (teleportMenuOpen_ && debugEnabled_) {
            toggleTeleportMenu();   // 内部会关菜单、重捕光标并 suppressBasic 0.15s
        } else if (tk_.enabled()) {
            // Esc 栈：牵星线模式优先于暂停（收线退出）
            tk_.forceReleaseToSafe();
            showToast(std::string("牵星线已收起"), 1.6f, 0);
            suppressBasicTimer_ = 0.15f;
        } else {
            paused_ = !paused_;
            if (paused_) combat_.cancelPendingGesture();
            setCursorCaptured(window, !paused_);
            suppressBasicTimer_ = 0.15f;
        }
        input_.consumeEdges();
        audio_.play(paused_ ? Sfx::UiOpen : Sfx::UiClose, 0.7f);
    }

    // F3 传送菜单打开时冻结模拟并消费数字键 1–4（仅 --debug 可打开）。
    if (teleportMenuOpen_ && debugEnabled_) {
        input_.consumeEdges();
        updateCamera(dt);
        return;
    }

    // ---- C4：1 / 2 / 3 直接切换元素（非模态、不冻结世界；对话/轮盘分支优先消费数字键）----
    if (!paused_) {
        if (input_.pressed(Action::WheelSlot1)) handleElementHotkey(1);
        else if (input_.pressed(Action::WheelSlot2)) handleElementHotkey(2);
        else if (input_.pressed(Action::WheelSlot3)) handleElementHotkey(3);

        // 右键按下但无对应宝珠且冷却就绪：明确提示（CombatRuntime 此时不会进入蓄力）。
        if (input_.pressed(Action::ChargedMagic)) {
            const Element elNow = combat_.snapshot().player.element;
            const bool hasOrbForEl = (elNow == Element::Wind) ? hasOrb("wind")
                                     : (elNow == Element::Water ? hasOrb("water") : hasOrb("fire"));
            if (!hasOrbForEl) {
                const char* key = elNow == Element::Wind ? "toast.no_wind_orb"
                                  : elNow == Element::Water ? "toast.no_water_orb"
                                                            : "toast.no_fire_orb";
                const std::string msg = texts_.get(key);
                showToast(msg.empty() ? "需要对应元素宝珠才能使用强化魔法" : msg, 2.5f, 1);
            }
        }
        // P0-02：普通状态滚轮只缩放镜头（3–12m），牵星线模式滚轮只推拉抓取距离；消费并清零。
        const float wheelStep = ImGui::GetIO().MouseWheel;
        if (std::fabs(wheelStep) > 1.0e-5f) {
            if (tk_.enabled()) tkWheelDelta_ += wheelStep;
            else applyCameraZoomWheel(wheelStep, camDist_);
            ImGui::GetIO().MouseWheel = 0.0f;
        }
    }

    if (!paused_ && !deathSequenceActive_) {
        // 非模态正常 gameplay 才推进程序化世界时钟（轮盘/叙事/对话/日记/主菜单/暂停/死亡演出均冻结）。
        // 演出期间时间线单独推进，环境部件角度与世界时钟同样冻结。
        if (!cinematic_.active()) {
            simTime_ += dt;
            if (clean_[0]) angleWindmill_ += dt * 0.65f;
            if (clean_[1]) angleWatermill_ += dt * 0.55f;
            angleVane_ += dt * 0.35f;
            if (activeScene_ == "scene_watermill" &&
                (puzzles_.isSolved("S2_tank") || save_.flags.count("boss:S2_sludge") > 0))
                angleWatermillIndoor_ += dt * 0.8f;
        }
        // P0-05：F2 全宝珠仅 --debug 开启时生效。
        if (debugEnabled_ && input_.pressed(Action::DebugOrbs)) {
            debugGrantAllOrbs();
            input_.consumeEdges();
        }
        // P0 额外项：playTime_ 只计非模态、非演出、非渐黑的可操作时间。
        if (!cinematic_.active() && !fade_.active() && !storyActive_ && !dialogueOpen_ && !diaryOpen_ && !wheel_.open())
            playTime_ += dt;
        // 命中停顿：先按真实 dt 推进 VFX 计时（内部粒子减速）；若上一帧处于停顿则本帧冻结固定步长。
        const bool hitStopNow = vfx_.hitstopActive();
        vfx_.update(dt);
        hitStopFrozen_ = hitStopNow;

        if (saveToast_ > 0.0f) {
            saveToast_ = std::max(0.0f, saveToast_ - dt);
            if (saveToast_ <= 0.0f) saveToastPriority_ = 0;
        }
        if (saveNoticeTime_ > 0.0f) {
            saveNoticeTime_ = std::max(0.0f, saveNoticeTime_ - dt);
            if (saveNoticeTime_ <= 0.0f) saveNotice_.clear();
        }
        if (sealLockedToastCooldown_ > 0.0f) sealLockedToastCooldown_ = std::max(0.0f, sealLockedToastCooldown_ - dt);
        for (auto& kv : sceneLoadFailures_) kv.second = std::max(0.0f, kv.second - dt);
        if (transitionCooldown_ > 0.0f) transitionCooldown_ = std::max(0.0f, transitionCooldown_ - dt);

        // ---- mouse look (kept active during fade so the captured cursor stays centered) ----
        if (agentInputActive_) {
            // Agent 模式：相机角度由 PlaytestAgent 以世界瞄准/移动方向直接给出（等价鼠标视角）。
            if (agentLook_) {
                camYaw_ = agentYaw_;
                camPitch_ = std::clamp(agentPitch_, -0.75f, 1.15f);
            }
        } else if (cursorCaptured_) {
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
                // §6.2：鼠标移动不再解除锁定（仅打断解谜聚焦镜头）。
                if ((std::fabs(dx) + std::fabs(dy) > 8.0f) && focusTimer_ > 0.0f) focusTimer_ = 0.0f;
                camYaw_ -= dx * 0.0022f * mouseSensitivity_;
                camPitch_ += (invertY_ ? -1.0f : 1.0f) * dy * 0.0022f * mouseSensitivity_;
                camPitch_ = std::clamp(camPitch_, -0.75f, 1.15f);   // A7：向上放宽到 ~43°（含右手前移 0.45m 后 3m 内可瞄准风铃）
            }
            if (ww > 0 && wh > 0) glfwSetCursorPos(window, cx, cy);
        }
        // G8：手柄右摇杆视角（与鼠标同一灵敏度换算，lookDelta 已是「等效像素位移」）
        if (!agentInputActive_) {
            const glm::vec2 padLook = input_.lookDelta();
            if (padLook.x != 0.0f || padLook.y != 0.0f) {
                camYaw_ -= padLook.x * 0.0022f * mouseSensitivity_;
                camPitch_ += (invertY_ ? -1.0f : 1.0f) * padLook.y * 0.0022f * mouseSensitivity_;
                camPitch_ = std::clamp(camPitch_, -0.75f, 1.15f);
            }
        }

        // ---- fade / scene switch -------------------------------------------------
        // ---- M3 演出：世界冻结；E / 空格 跳过（可跳时）；Esc 暂停冻结时间线（在上方处理） ----
        if (cinematic_.active()) {
            if (cinematic_.id() == "opening_v2" || cinematic_.id() == "ending_v2")
                updateNarrativeStageVisuals(dt);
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
            moveGate_.tick(dt);   // C5：0.25s 自动放行宽限（松开方向键仍立即解锁）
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
            // PT-06：施法/弹体/通道从角色右手前方（castOrigin）发出，并收敛到**屏幕准星**的世界瞄准点
            // （从相机眼位置沿相机前向求交，保证越肩视角下弹道落在准星上）。
            const glm::vec3 handOrigin = castOrigin(aimDir);
            const float cpAim = std::cos(camPitch_);
            const glm::vec3 camEye = camTarget_ + camEffDist_ * glm::vec3(cpAim * std::cos(camYaw_),
                                                                          cpAim * std::sin(camYaw_),
                                                                          std::sin(camPitch_));
            glm::vec3 aimPoint = channelEndPoint(camEye, aimDir, 40.0f);
            // G8：Q 锁定时魔法自动朝向锁定目标胸口（射程内才接管，超距仍按准星）。
            if (lockActive()) {
                const float lockDist = glm::length(lockTargetPos_ - handOrigin);
                if (lockDist > 0.6f && lockDist <= 24.0f) aimPoint = lockTargetPos_;
            }
            // 贴脸瞄准时 aimPoint 可能落在手后：至少沿前向 1.5m，避免弹道反转。
            if (glm::dot(aimPoint - handOrigin, aimDir) < 1.5f) aimPoint = handOrigin + aimDir * 1.5f;
            const glm::vec3 castDir = glm::length(aimPoint - handOrigin) > 0.3f
                                          ? glm::normalize(aimPoint - handOrigin)
                                          : aimDir;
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
            if (activeScene_ == "scene_wind_outpost" && envData_.s4WindDuct.enabled)
                cquery.ducts.push_back(envData_.s4WindDuct);
            if (hitStopFrozen_) {
                // 命中停顿：冻结固定步长（输入边沿保持锁存，恢复后不丢操作），相机继续跟随。
                updateCamera(dt);
                updateActiveActors(0.0f);
            } else {
            accumulator_ += dt;
            const float kStep = 1.0f / 60.0f;
            int steps = 0;
            while (accumulator_ >= kStep && steps < 6) {
                advanceReactionModulation(kStep);
                // G8：H 改为「主动谜题提示」（原底部操作提示开关移到暂停菜单）
                if (input_.pressed(Action::Help)) showPuzzleHint();
                // 体验优化：骑帚移动先于玩家步进（骑帚期间由 Broom 接管位置）
                tickBroomRuntime(kStep, move);
                CombatTickInput cin;
                cin.playerPos = player_.state().pos;
                cin.playerYaw = player_.state().yaw;
                cin.aimOrigin = handOrigin;
                cin.aimDir = castDir;
                cin.moveDir = move;
                cin.input = &input_;
                cin.orbMask = orbMask;
                cin.playerGrounded = player_.state().grounded;
                cin.blockBasicInput = (suppressBasicTimer_ > 0.0f) || paused_ || fade_.active() ||
                                      cinematic_.active() || tk_.enabled() || handbook_.open ||
                                      broom_.ridingOrTransitioning();
                combat_.tick(kStep, cin, cquery);
                // 体验优化：脱手元素场蓄力/推进 + 敌方投射物 + 牵星线
                tickFieldChargeAndFields(kStep, handOrigin, castDir, camEye);
                tickEnemyProjectiles(kStep);
                tickTelekinesisRuntime(kStep);
                // C4：施法中排队的数字键元素在回到 Idle 后立即生效（阶段 C：前摇期间同样不切元素）。
                if (hasQueuedElement_ && combat_.snapshot().player.castPhase == CastPhase::Idle &&
                    !combat_.snapshot().player.dead && !combat_.magicGesturePending()) {
                    if (combat_.selectElement(queuedElement_)) hasQueuedElement_ = false;
                }
                // ---- VFX：弹体拖尾 + 基础弹体命中/消散事件 ----
                {
                    const CombatSnapshot& csNow = combat_.snapshot();
                    for (const Projectile& pr : csNow.projectiles) {
                        vfx_.projectileTrail(pr.element, pr.pos, pr.dir, kStep);
                        vfx_.projectileRibbon(pr.element, pr.pos, pr.dir, kStep);
                    }
                }
                handleProjectileImpactEvents();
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
                        // B1：命中帧按当前玩家位置做距离 + 扇形判定（走出圈 / 弧外不再必中）。
                        if (!meleeHitTest(aev.pos, aev.facing, player_.state().pos, aev.range, aev.arcDeg,
                                          0.35f, 1.8f)) {
                            continue;
                        }
                        combat_.tryEnemyHitPlayer(aev.damageHalf, aev.dir, 0.0f);
                    }
                    // 普通敌人近战前摇预警：进入 Attack 状态的那一帧在脚下生成收缩红环（命中帧收拢）。
                    for (int i = 0; i < combat_.actors().count(); ++i) {
                        if (!ai_.managed(i)) continue;
                        const AiState stNow = ai_.state(i);
                        const auto itPrev = aiPrevState_.find(i);
                        const int stPrev = itPrev == aiPrevState_.end() ? static_cast<int>(AiState::Idle)
                                                                       : itPrev->second;
                        if (stNow == AiState::Attack && stPrev != static_cast<int>(AiState::Attack) &&
                            combat_.actors().alive(i)) {
                            const EnemyDef* edef = combat_.actors().def(i);
                            const ActorSpawn& sp = combat_.actors().spawn(i);
                            if (edef && edef->ai.attackDamageHalf > 0.0f && edef->ai.attackWindup > 0.05f) {
                                // B1：预警圈半径 = 实际命中距离（range + 0.35 容差；圈 = 危险区）。
                                vfx_.ring(sp.pos, edef->ai.attackRange + 0.35f, 0.25f,
                                          std::min(0.85f, edef->ai.attackWindup),
                                          glm::vec4(1.6f, 0.28f, 0.14f, 0.55f), VfxTex::Ring);
                                audio_.play(Sfx::Charge, 0.28f, 0.8f);
                            }
                        }
                        aiPrevState_[i] = static_cast<int>(stNow);
                    }
                    // ---- M3 Boss / 队长战 ----
                    boss_.tick(kStep, combat_, player_.state().pos,
                               !combat_.snapshot().player.dead, aq);
                    applyBossEvents();
                    // P1：敌人击退位移（在 AI / Boss 写回位姿后应用，避免被覆盖）。
                    combat_.actors().tickKnockback(kStep);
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
                // 受击闪白计时（固定步长）；粒子由 VfxSystem 每帧推进。
                for (auto& kv : actorHitFlash_) kv.second = std::max(0.0f, kv.second - kStep);
                tickGameplayEnvironment(kStep, player_.state().pos + glm::vec3(0.0f, 0.0f, 1.35f), castDir);
                const PlayerCombatState& pcs = combat_.snapshot().player;

                PlayerInput in;
                in.move = move;
                in.jump = input_.pressed(Action::Jump);
                // 按住 Shift 冲刺 9.0 m/s（无无敌）；闪避由 CombatRuntime 曲线位移走 externalDisplacement。
                float speedMulCombined = surfaceSpeedMul_ * combat_.playerWetSlowMul();
                in.speedOverride = playerStepSpeedOverride(player_.config().moveSpeed,
                                                           combatData_.player().sprintSpeed, pcs.sprinting,
                                                           speedMulCombined);
                glm::vec2 extDisp(0.0f);
                if (glm::length(pcs.knockbackVel) > 1.0e-4f)
                    extDisp += glm::vec2(pcs.knockbackVel.x, pcs.knockbackVel.y) * kStep;
                extDisp += combat_.dodgeStepDisplacement();
                in.externalDisplacement = extDisp;
                in.gravityMultiplier = combat_.dodgeGravityMultiplier();
                if (!broom_.ridingOrTransitioning()) {
                    player_.step(kStep, in);
                    player_.state().pos = resolvePlayerAgainstTkCrates(player_.state().pos);
                }
                if (combat_.consumeJustDodged()) {
                    audio_.play(Sfx::Whoosh1, 0.75f, 1.0f);
                    vfx_.burst(player_.state().pos + glm::vec3(0.0f, 0.0f, 0.5f),
                               glm::vec4(0.9f, 0.88f, 0.8f, 0.6f), 6, 1.8f, 0.22f, VfxTex::Streak, 0.35f);
                }
                // 脚步与跳跃音效（素材驱动；冷却由 AudioSystem cooldownMs 兜底）
                if (jumpSoundCooldown_ > 0.0f) jumpSoundCooldown_ = std::max(0.0f, jumpSoundCooldown_ - kStep);
                {
                    const PlayerState& ps = player_.state();
                    if (in.jump && ps.grounded && jumpSoundCooldown_ <= 0.0f && !broom_.ridingOrTransitioning() &&
                        !pcs.dead) {
                        audio_.play((stepVariantCursor_ & 1) ? Sfx::VoiceJump1 : Sfx::VoiceJump2, 0.55f, 1.0f);
                        jumpSoundCooldown_ = 0.35f;
                    }
                    if (ps.grounded && !pcs.dead && ps.speed > 0.15f && !broom_.ridingOrTransitioning()) {
                        stepAccumDist_ += ps.speed * kStep;
                        const float stepLen = pcs.sprinting ? 2.2f : 1.75f;
                        if (stepAccumDist_ >= stepLen) {
                            stepAccumDist_ = 0.0f;
                            ++stepVariantCursor_;
                            const bool indoor = activeSceneGroup_ != 0;
                            const bool inWater = activeScene_ == "scene_tide_fort" || activeScene_ == "scene_watermill";
                            if (inWater && !indoor) audio_.play((stepVariantCursor_ & 1) ? Sfx::StepWater1 : Sfx::StepWater2, 0.55f, 1.0f);
                            else if (indoor) {
                                const int v = stepVariantCursor_ % 3;
                                audio_.play(v == 0 ? Sfx::StepStone1 : (v == 1 ? Sfx::StepStone2 : Sfx::StepStone3), 0.5f, 0.95f + 0.05f * (v));
                            } else {
                                const int v = stepVariantCursor_ % 4;
                                static const Sfx kGrass[4] = {Sfx::StepGrass1, Sfx::StepGrass2, Sfx::StepGrass3, Sfx::StepGrass4};
                                audio_.play(kGrass[v], 0.5f, 0.94f + 0.04f * v);
                            }
                        }
                    } else {
                        stepAccumDist_ = 0.0f;
                    }
                }
                hpHalf_ = pcs.hpHalf;
                handleCombatEvents();
                processCombatTransitions(pcs, castDir, kStep);
                // M3 E 交互边沿：取最近可用交互点并执行；骑帚/牵星线中或净化光门优先。
                if (input_.pressed(Action::Interact) && !broom_.ridingOrTransitioning() && !tk_.enabled() &&
                    !tryUsePurifyPortal()) {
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
                    // G7：村庄宝箱走独立数据 / 代码路径（不进 interactions.json 冻结白名单）。
                    else if (!nearChestId_.empty()) openChest(nearChestId_);
                }
                input_.consumeEdges();   // 边沿只被第一个固定 tick 消费
                accumulator_ -= kStep;
                ++steps;
                if (cinematic_.active() || storyActive_ || dialogueOpen_ || diaryOpen_) {
                    if (dialogueOpen_ || diaryOpen_) accumulator_ = 0.0f;   // 模态开启：丢弃剩余步长
                    break;
                }
            }
            // 保留未消费的 accumulator_ 余量（dt 已 clamp 0.1s，最多 6 步，不会无限累积）。

            updateCamera(dt);
            if (dialogueOpen_ || diaryOpen_) {
                // M6 审查修复：本帧刚打开对话 / 日记时即刻冻结世界（不推进交互提示、触发、动画与终章）。
            } else {
            updateInteractionPrompt();
            tickPurifyVisits(dt);

            // ---- world triggers: doors / exit / checkpoint / death ----
            // 演出刚启动（如 Boss 击败 end 演出）时本步不重生：重生会清掉 Boss 的演出等待状态。
            if (cinematic_.active()) {
                // 演出期间世界冻结，暂停死亡 / 切场景判定。
            } else if (combat_.snapshot().player.dead || player_.state().pos.z < kKillPlaneZ) {
                startDeathSequence("倒下了 · 回到最近检查点");
            } else {
                handleWorldTriggers();
            }
            updateContextualHints();   // A5：情境提示（事件/状态驱动，once 只弹一次）
            flushHintQueue();

            // ---- actors idle animation (active scene only) ----
            updateActiveActors(dt);
            updateIgnitablePresentation(dt);
            updateStatusPresentation(dt);
            updateEndingTrigger();
            }
            }
        }
    } else if (deathSequenceActive_ && !paused_) {
        // D5：死亡演出期间冻结普通玩法（输入 / 交互 / 模拟），只推进演出计时、镜头与死亡姿态；暂停时冻结计时。
        deathTimer_ -= dt;
        if (deathTimer_ <= 0.0f) {
            deathSequenceActive_ = false;
            triggerRespawn(deathToast_);
        }
        input_.consumeEdges();
        updateCamera(dt);
    } else {
        input_.consumeEdges();   // 暂停期间丢弃输入边沿，恢复时不会误触发
    }

    // ---- character rendering state (Akari；阶段 B 分层动画由 PlayerAnimator 驱动) ----
    SkinnedInstance& player = scene_->skins[charSkin_];
    const PlayerState& ps = player_.state();
    const PlayerCombatState& pcsR = combat_.snapshot().player;
    const bool animFrozen = paused_ || fade_.active() || hitStopFrozen_;
    if (!animFrozen) {
        if (pcsR.dead) deadTime_ += dt;
        else deadTime_ = 0.0f;
        if (landSquashTimer_ > 0.0f) landSquashTimer_ = std::max(0.0f, landSquashTimer_ - dt);
    }
    // 阶段 B：跳跃 / 落地 / 受击 / 死亡 / 施法改由 clip 表现，不再叠加程序化姿态。
    player.animPitch = 0.0f;
    player.animRoll = 0.0f;
    player.animScale = glm::vec3(1.0f);
    player.animOffset = glm::vec3(0.0f);
    player.place = ps.pos;
    // C1：施法 / 蓄力 / 前摇期间角色面向相机瞄准方向（避免倒着跑施法）。
    const bool castingFace = pcsR.castPhase != CastPhase::Idle || combat_.magicGesturePending();
    player.yaw = (castingFace && !pcsR.dead) ? std::atan2(-std::cos(camYaw_), std::sin(camYaw_)) : ps.yaw;
    if (playerAnim_) {
        const bool landedEvt = landedPending_ && !animFrozen;
        if (!animFrozen) landedPending_ = false;
        PlayerAnimInput ain;
        ain.speed = ps.speed;
        ain.sprinting = pcsR.sprinting && !pcsR.dead;
        ain.grounded = ps.grounded;
        ain.velZ = ps.vel.z;
        ain.landed = landedEvt;
        PlayerAnimFrame frame;
        playerAnim_->update(animFrozen ? 0.0f : dt, ain, frame);
        player.curClip = frame.baseClip;
        player.curTime = frame.baseTime;
        player.speed = frame.baseSpeed;
        player.playing = false;
        player.finished = false;
        player.prevClip = frame.prevClip;
        player.prevTime = frame.prevTime;
        player.prevSpeed = frame.prevSpeed;
        player.fade01 = frame.fade01;
        player.overlayClip = frame.overlayClip;
        player.overlayTime = frame.overlayTime;
        player.overlaySpeed = frame.overlaySpeed;
        player.overlayWeight = frame.overlayWeight;
    }
    if (!animFrozen) applyBroomAndDodgeAnim(player);
    renderer_->updateSkinned(player, animFrozen ? 0.0f : dt);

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
        addSpin("PART_WatermillInt_Wheel", puzzles_.isSolved("S2_trough") ||
                                             save_.flags.count("boss:S2_sludge") > 0);
        addSpin("PART_WatermillInt_PumpWheel", puzzles_.isSolved("S2_tank"));
    }
    st.showEnemies = true;
    st.showCharacter = true;
    // 游戏模式 FrameState 归属（S5）：建筑解放 / 堡垒污染 / 水位 / 外景角度由会话统一驱动，
    // 不再取自查看器 ViewerState。
    for (int i = 0; i < kBuildings; ++i) {
        st.clean[i] = clean_[i];
        st.sealBroken[i] = sealBroken_[i];
    }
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

    // G3：草地局部风向 / 阵风摆动与室外草地焦化 uniform（无燃烧时 count=0，草地公式除风向随环境风场外保持默认）。
    {
        const WindSample ws = windField_.sampleAt(player_.state().pos);
        if (glm::length(ws.direction) > 1.0e-4f) st.grassWindDir = glm::normalize(ws.direction);
        st.grassGust = (activeSceneGroup_ == 0 && ws.localGust) ? 0.85f : 0.0f;
        st.grassCharCount = 0;
        if (activeSceneGroup_ == 0 && outdoorFireEverBurned_) {
            const glm::vec3 gc(envData_.outdoorGrassCenter.x, envData_.outdoorGrassCenter.y, 0.0f);
            const std::vector<FireCellVisual> vis = outdoorFireGrid_.collectVisuals(
                gc, envData_.outdoorGrassRadius * 1.8f, FrameState::kMaxGrassCharSpots);
            for (const FireCellVisual& fv : vis) {
                if (st.grassCharCount >= FrameState::kMaxGrassCharSpots) break;
                const float kind = (fv.state == FireCellState::Burning) ? 2.0f : 1.0f;
                st.grassCharSpots[st.grassCharCount++] = glm::vec4(fv.pos.x, fv.pos.y, 0.72f, kind);
            }
        }
    }
    if (scene_) overlays_.apply(scene_->overlayNodes, st.overlayAlpha);

    // ---- 世界空间 VFX（PT-06）：VfxSystem 粒子/光束 + 即时绘制的弹体核心 / 蓄力环 / 通道光束 ----
    st.glowSprites.clear();
    st.vfxSprites.clear();
    st.vfxBeams.clear();
    vfx_.buildFrame(st.vfxSprites, st.vfxBeams, st.vfxGlyphs, st.vfxRibbons);

    const CombatSnapshot& cs = combat_.snapshot();
    const float tNow = simTime_;
    auto hash01 = [](unsigned x) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return static_cast<float>(x & 0xffffu) / 65535.0f;
    };

    // G8：因果光线（环境提示层，受暂停菜单「谜题提示」开关控制）——
    // 机关到它推动的部件之间常显一条低亮束，3 个亮点沿束跑向部件；谜题触发时整体增亮。
    if (puzzleHintEnabled_ && !causalLinks_.empty()) {
        const float breathe = 0.5f + 0.5f * std::sin(tNow * 2.1f);
        const float run = std::clamp(causalRunFx_ / 0.8f, 0.0f, 1.0f);
        for (const CausalLink& cl : causalLinks_) {
            const glm::vec3 d = cl.b - cl.a;
            const float len = glm::length(d);
            if (len < 0.5f) continue;
            const glm::vec3 dir = d / len;
            st.vfxBeams.push_back(VfxBeam{
                cl.a, cl.b, 0.14f + 0.07f * breathe + 0.20f * run, 0.07f,
                glm::vec4(0.30f, 1.00f, 0.86f, 0.20f + 0.10f * breathe + 0.50f * run),
                static_cast<unsigned char>(VfxTex::Streak), true});
            for (int k = 0; k < 3; ++k) {
                float along = std::fmod(tNow * 0.5f + static_cast<float>(k) * 0.3334f, 1.0f);
                if (run > 0.0f) along = std::fmod(along + (1.0f - run) * 0.5f, 1.0f);
                const glm::vec3 p = cl.a + dir * (len * along);
                const float fade = 1.0f - std::abs(along - 0.5f) * 1.2f;
                st.vfxSprites.push_back(VfxSprite{
                    p, glm::vec2(0.46f, 0.46f), 0.0f,
                    glm::vec4(0.45f, 1.10f, 0.95f, (0.34f + 0.22f * breathe + 0.5f * run) * fade),
                    static_cast<unsigned char>(VfxTex::Glow), true, false});
            }
            st.vfxSprites.push_back(VfxSprite{glm::vec3(cl.b.x, cl.b.y, cl.b.z - 0.30f),
                                              glm::vec2(1.05f + 0.22f * breathe, 1.05f + 0.22f * breathe),
                                              tNow * 0.9f,
                                              glm::vec4(1.0f, 0.80f, 0.34f, 0.18f + 0.30f * run),
                                              static_cast<unsigned char>(VfxTex::RingSoft), true, true});
        }
    }

    // G9：雨天视觉——玩家周围 40×40m 雨丝（池化细光束，上限 220 根）+ 地面水花小环（仅室外）。
    if (activeSceneGroup_ == 0 && weather_.rainWet()) {
        const glm::vec3 pc = player_.state().pos;
        const unsigned rtick = static_cast<unsigned>(tNow * 24.0f);
        constexpr int kRainDrops = 220;
        for (int k = 0; k < kRainDrops; ++k) {
            const float hx = hash01(rtick * 131u + static_cast<unsigned>(k) * 977u);
            const float hy = hash01(rtick * 197u + static_cast<unsigned>(k) * 613u);
            const float hz = hash01(rtick * 257u + static_cast<unsigned>(k) * 389u);
            const glm::vec3 top(pc.x + (hx - 0.5f) * 40.0f, pc.y + (hy - 0.5f) * 40.0f,
                                pc.z + 1.5f + hz * 12.0f);
            const glm::vec3 bot = top + glm::vec3(0.45f, 0.16f, -1.45f);
            st.vfxBeams.push_back(VfxBeam{top, bot, 0.030f, 0.022f,
                                          glm::vec4(0.62f, 0.74f, 0.94f, 0.38f),
                                          static_cast<unsigned char>(VfxTex::Streak), true});
        }
        // 地面水花：固定 14 个位置每 0.6s 换一批，圆环扩张淡出（贴地 XY 环）。
        const unsigned slot = static_cast<unsigned>(tNow / 0.6f);
        const float ph = std::fmod(tNow / 0.6f, 1.0f);
        for (int k = 0; k < 14; ++k) {
            const float px = pc.x + (hash01(slot * 733u + static_cast<unsigned>(k) * 149u) - 0.5f) * 22.0f;
            const float py = pc.y + (hash01(slot * 811u + static_cast<unsigned>(k) * 269u) - 0.5f) * 22.0f;
            if (std::fabs(px - pc.x) > 11.0f || std::fabs(py - pc.y) > 11.0f) continue;
            const float pz = terrain_.heightAt(px, py) + 0.04f;
            const float sz = 0.25f + 0.85f * ph;
            st.vfxSprites.push_back(VfxSprite{glm::vec3(px, py, pz), glm::vec2(sz, sz), 0.0f,
                                              glm::vec4(0.62f, 0.74f, 0.94f, 0.42f * (1.0f - ph)),
                                              static_cast<unsigned char>(VfxTex::RingSoft), true, true});
        }
    }

    // G10（F4）：调试可视化——敌人感知/牵引圈与攻击扇形（蓝/橙/红）、反应目标 AABB（绿）、
    // 燃烧火格框（橙）、水面框（青）、场地状态区圈（红）。仅 F4 开启时生成，默认不产生任何光束。
    if (debugViz_) {
        auto addBeam = [&](const glm::vec3& a, const glm::vec3& b, const glm::vec4& col) {
            st.vfxBeams.push_back(VfxBeam{a, b, 0.045f, 0.045f, col,
                                          static_cast<unsigned char>(VfxTex::Glow), true});
        };
        auto addRing = [&](const glm::vec3& c, float r, const glm::vec4& col, int segs, float z) {
            const float step = 6.2831853f / static_cast<float>(segs);
            glm::vec3 prev(c.x + r, c.y, c.z + z);
            for (int i = 1; i <= segs; ++i) {
                const float a = step * static_cast<float>(i);
                const glm::vec3 cur(i == segs ? c.x + r : c.x + std::cos(a) * r,
                                    i == segs ? c.y : c.y + std::sin(a) * r, c.z + z);
                addBeam(prev, cur, col);
                prev = cur;
            }
        };
        const ActorRuntime& vizActors = combat_.actors();
        for (int i = 0; i < vizActors.count(); ++i) {
            if (!vizActors.alive(i) || vizActors.dormant(i)) continue;
            const ActorSpawn& sp = vizActors.spawn(i);
            const EnemyDef* ed = combatData_.findEnemy(sp.kind);
            if (!ed) continue;
            const glm::vec3 base = sp.pos + glm::vec3(0.0f, 0.0f, 0.08f);
            addRing(base, ed->ai.detectRadius, glm::vec4(0.25f, 0.55f, 1.0f, 0.55f), 28, 0.0f);
            if (ed->ai.leashRadius > 0.0f)
                addRing(base, ed->ai.leashRadius, glm::vec4(1.0f, 0.65f, 0.20f, 0.40f), 36, 0.0f);
            if (ed->ai.attackRange > 0.0f) {
                const float half = glm::radians(ed->ai.attackArcDeg * 0.5f);
                const float span = half * 2.0f;
                glm::vec3 prev = base + glm::vec3(std::sin(sp.yaw - half), -std::cos(sp.yaw - half), 0.0f) *
                                            ed->ai.attackRange;
                addBeam(base, prev, glm::vec4(1.0f, 0.25f, 0.20f, 0.6f));
                const int arcSegs = 6;
                for (int k = 1; k <= arcSegs; ++k) {
                    const float a = sp.yaw - half + span * static_cast<float>(k) / arcSegs;
                    const glm::vec3 cur = base + glm::vec3(std::sin(a), -std::cos(a), 0.0f) * ed->ai.attackRange;
                    addBeam(prev, cur, glm::vec4(1.0f, 0.25f, 0.20f, 0.6f));
                    prev = cur;
                }
                addBeam(base, prev, glm::vec4(1.0f, 0.25f, 0.20f, 0.6f));
            }
        }
        // 反应目标 AABB（仅取玩家 30m 内的目标，避免跨场景串显）
        for (const ReactionTarget& rt : combat_.targets()) {
            if (glm::length(rt.center - player_.state().pos) > 30.0f) continue;
            const glm::vec3 lo = rt.center - rt.halfExtents;
            const glm::vec3 hi = rt.center + rt.halfExtents;
            const glm::vec3 c8[8] = {
                {lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z},
                {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}};
            static const int kEdges[12][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}, {4, 5}, {5, 6},
                                              {6, 7}, {7, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
            for (const auto& e : kEdges)
                addBeam(c8[e[0]], c8[e[1]], glm::vec4(0.30f, 1.0f, 0.50f, 0.55f));
        }
        // 燃烧火格框（橙）
        auto addGridBoxes = [&](const FireGrid& grid) {
            const std::vector<FireCellVisual> vis = grid.collectVisuals(player_.state().pos, 14.0f, 24);
            const float h = grid.cellSize() * 0.5f;
            for (const FireCellVisual& v : vis) {
                if (v.state != FireCellState::Burning) continue;
                const glm::vec3 p0(v.pos.x - h, v.pos.y - h, v.pos.z + 0.06f);
                const glm::vec3 p1(v.pos.x + h, v.pos.y - h, v.pos.z + 0.06f);
                const glm::vec3 p2(v.pos.x + h, v.pos.y + h, v.pos.z + 0.06f);
                const glm::vec3 p3(v.pos.x - h, v.pos.y + h, v.pos.z + 0.06f);
                const glm::vec4 col(1.0f, 0.55f, 0.15f, 0.65f);
                addBeam(p0, p1, col);
                addBeam(p1, p2, col);
                addBeam(p2, p3, col);
                addBeam(p3, p0, col);
            }
        };
        if (activeScene_ == "scene_beacon") addGridBoxes(beaconFireGrid_);
        else if (activeSceneGroup_ == 0) addGridBoxes(outdoorFireGrid_);
        // 水面 / 危险区框（青）
        for (const WaterPlane& wp : st.waterPlanes) {
            const glm::vec3 p0(wp.center.x - wp.halfSize.x, wp.center.y - wp.halfSize.y, wp.center.z + 0.08f);
            const glm::vec3 p1(wp.center.x + wp.halfSize.x, wp.center.y - wp.halfSize.y, wp.center.z + 0.08f);
            const glm::vec3 p2(wp.center.x + wp.halfSize.x, wp.center.y + wp.halfSize.y, wp.center.z + 0.08f);
            const glm::vec3 p3(wp.center.x - wp.halfSize.x, wp.center.y + wp.halfSize.y, wp.center.z + 0.08f);
            const glm::vec4 col(0.25f, 0.85f, 1.0f, 0.6f);
            addBeam(p0, p1, col);
            addBeam(p1, p2, col);
            addBeam(p2, p3, col);
            addBeam(p3, p0, col);
        }
        // 场地状态区圈（红 = 燃烧地面，灰蓝 = 减速池）
        for (const SurfaceZone& z : surfaceZones_.zones()) {
            if (z.remaining <= 0.0f) continue;
            const glm::vec4 col = z.burningVisual ? glm::vec4(1.0f, 0.3f, 0.2f, 0.55f)
                                                  : glm::vec4(0.55f, 0.6f, 0.75f, 0.45f);
            addRing(z.center, z.radius, col, 24, 0.05f);
        }
    }

    // 基础弹体：左键普通攻击的 majo 小型标志形态（小型龙卷风弹 / 小型雨云弹 / 大火球）。
    for (const Projectile& p : cs.projectiles) {
        // P5：锁定 glint —— 对已锁定自动追踪目标的弹体在目标位置显示脉动小法阵星芒。
        if (p.homing) {
            const glm::vec4 lockCol = VfxSystem::elementColor(p.element, 1.0f);
            const float pulse = 0.5f + 0.5f * std::sin(tNow * 13.0f);
            VfxGlyph lg;
            lg.pos = p.homingLastPos;
            lg.size = 0.55f + 0.18f * pulse;
            lg.rotation = tNow * 2.2f;
            lg.progress = 1.0f;
            lg.alpha = 0.42f + 0.28f * pulse;
            lg.color = lockCol;
            lg.layer = 3;
            lg.billboard = true;
            st.vfxGlyphs.push_back(lg);
        }
        if (vfx_.enabled()) buildProjectileVisual(p.element, p.pos, p.dir, p.traveled, tNow, st);
        st.glowSprites.push_back(GlowSprite{p.pos, elementGlowColor(p.element) * 0.45f, 0.75f});
    }

    const glm::vec3 feet = player_.state().pos;
    // 蓄力：脚下扩张/呼吸光环 + 身前聚能光球（满蓄力变金白并加快脉动）
    if (cs.player.castPhase == CastPhase::Charging) {
        const Element el = cs.player.element;
        float thresh = 1.2f;
        if (const SpellDef* sp = magicData_.findSpell(elementName(el)))
            thresh = sp->charged.chargeTime > 0.0f ? sp->charged.chargeTime : thresh;
        const float ratio = std::clamp(cs.player.chargeTime / thresh, 0.0f, 1.0f);
        const bool full = ratio >= 0.999f;
        const glm::vec4 ec = VfxSystem::elementColor(el, 1.0f);
        // 阶段 D：脚下聚能 + 手前形态（风眼 / 水汽云种 / 巨型火球），满蓄附加精灵。
        const glm::vec3 hand = feet + glm::vec3(0.0f, 0.0f, 1.3f);
        if (vfx_.enabled()) buildChargeVisual(el, feet, hand, ratio, full, tNow, st);
        // P5：蓄力法阵（脚下 XY 平面符文环 + 符号环 + 手前公告板星芒，进度随蓄力展开）。
        const glm::vec4 glyphCol = full ? glm::vec4(1.0f, 0.88f, 0.5f, 1.0f) : glm::vec4(ec.r, ec.g, ec.b, 1.0f);
        VfxGlyph g0;
        g0.pos = glm::vec3(feet.x, feet.y, feet.z + 0.03f);
        g0.normal = glm::vec3(0.0f, 0.0f, 1.0f);
        g0.size = 2.5f + 0.7f * ratio;
        g0.rotation = tNow * 0.65f;
        g0.progress = ratio;
        g0.alpha = 0.42f + 0.38f * ratio;
        g0.color = glyphCol;
        g0.layer = 0;
        g0.billboard = false;
        g0.additive = true;
        st.vfxGlyphs.push_back(g0);
        g0.layer = 2;
        g0.size = 1.7f + 0.45f * ratio;
        g0.rotation = -tNow * 1.05f;
        g0.alpha *= 0.82f;
        st.vfxGlyphs.push_back(g0);
        g0.pos = feet + glm::vec3(0.0f, 0.0f, 1.34f);
        g0.layer = 3;
        g0.billboard = true;
        g0.size = 0.62f + 0.42f * ratio;
        g0.rotation = tNow * 2.4f;
        g0.alpha = 0.45f + 0.45f * ratio;
        st.vfxGlyphs.push_back(g0);
    }

    // 强化通道：落点大龙卷 / 雨云暴雨 / 炎爆火风暴（spell_fx 常驻主体；不再绘制手→点光束）。
    if (cs.player.castPhase == CastPhase::Channeling && channelActive_) {
        const Element el = cs.player.element;
        const glm::vec3 focus = channelFocusPoint(channelOrigin_, channelEnd_, channelDir_);
        if (vfx_.enabled())
            buildChannelVisual(el, channelOrigin_, focus, channelDir_, cs.player.channelTime, tNow, st);
    }
    // Shade 静态变体显隐：三变体节点只显示当前堡垒元素对应者，死亡 / 休眠后全部隐藏；
    // M3：位置随 ActorRuntime::spawn.pos 移动（ItemVisual::usePlace），飘动为 z 正弦（仅视觉）。
    st.itemVisuals.clear();
    // M5：hidePart 效果（烧毁的藤蔓 / 干草绳等）通过 ItemVisual 隐藏对应渲染节点（与碰撞禁用同步）。
    for (const std::string& node : hiddenParts_) {
        ItemVisual iv;
        iv.assetId = assetIdForNode(node);
        iv.nodeName = node;
        iv.visible = false;
        st.itemVisuals.push_back(std::move(iv));
    }
    // G7：村庄道具整体按地形抬升（宝箱 / 梯田）。道具包节点 baseModel 平移为单位阵，
    // 因此 ItemVisual::place 直接就是世界偏移量；被隐藏的节点交给 hiddenParts_ 处理。
    if (activeSceneGroup_ == 0) {
        for (const VillageLiftGroup& g : villageLifts_) {
            if (std::fabs(g.offset.z) < 1.0e-3f) continue;
            for (const std::string& node : g.nodes) {
                if (node.empty() || hiddenParts_.count(node)) continue;
                ItemVisual iv;
                iv.assetId = assetIdForNode(node);
                iv.nodeName = node;
                iv.visible = true;
                iv.usePlace = true;
                iv.place = g.offset;
                st.itemVisuals.push_back(std::move(iv));
            }
        }
        // 蒙皮村民：笑脸标记（烘焙在头顶上方）随当前脚底移动（守塔人迁移后不再留在原地）。
        if (villageReady_) {
            for (const VillageNpcActor& a : npcs_) {
                const VillageNpcDef* nd = villageData_.findNpc(a.id);
                if (!nd || nd->model.empty() || nd->smileNode.empty()) continue;
                if (hiddenParts_.count(nd->smileNode)) continue;
                ItemVisual iv;
                iv.assetId = assetIdForNode(nd->smileNode);
                iv.nodeName = nd->smileNode;
                iv.visible = true;
                iv.usePlace = true;
                iv.place = a.currentFoot;
                st.itemVisuals.push_back(std::move(iv));
            }
        }
    }
    const ActorRuntime& shadeActors = combat_.actors();    for (const ShadeVisual& sv : shadeVisuals_) {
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
            shell.visible = boss_.shieldWashing() && !allBroken;   // P0-09/§8：破盾开窗或狂怒后立即隐藏壳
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

    // ---- G9：昼夜调色板 + 晴雨雾天气 → 环境光照（以正午调色板归一，保持与查看器默认白昼观感一致）----
    skyPalette_ = dayNight_.palette();
    pollutionGrade_ = computePollutionGrade();
    {
        const SkyPalette noon = DayNightClock::paletteAtHours(12.0f);
        const SkyPalette& pal = skyPalette_;
        const auto rel = [](float v, float n) { return n > 1.0e-4f ? v / n : 1.0f; };
        const auto scaled = [&](const glm::vec3& v, const glm::vec3& n, float r, float g, float b) {
            return glm::vec3(r * rel(v.r, n.r), g * rel(v.g, n.g), b * rel(v.b, n.b));
        };
        st.sunDir = pal.sunDir;
        st.sunColor = scaled(pal.sunColor, noon.sunColor, 2.6f, 2.3f, 1.9f);
        st.skyColor = scaled(pal.skyColor, noon.skyColor, 0.34f, 0.42f, 0.55f);
        st.groundColor = scaled(pal.groundColor, noon.groundColor, 0.16f, 0.15f, 0.14f);
        st.fogColor = scaled(pal.fogColor, noon.fogColor, 0.58f, 0.62f, 0.68f);
        st.skyTop = scaled(pal.skyTop, noon.skyTop, 0.20f, 0.36f, 0.62f);
        st.skyHorizon = scaled(pal.skyHorizon, noon.skyHorizon, 0.72f, 0.80f, 0.88f);
        st.fogDensity = 0.00048f * rel(pal.fogDensity, noon.fogDensity);
        const float weatherFog = weather_.fogDensityBoost(envData_.rainFogDensity, envData_.fogFogDensity);
        if (weather_.kind() == WeatherKind::Rain) {
            // 雨天：压暗偏灰，天空与雾转冷灰
            st.sunColor *= 0.42f;
            st.skyColor *= 0.72f;
            st.groundColor *= 0.78f;
            st.skyTop = glm::mix(st.skyTop, glm::vec3(0.30f, 0.33f, 0.38f), 0.55f);
            st.skyHorizon = glm::mix(st.skyHorizon, glm::vec3(0.52f, 0.55f, 0.60f), 0.55f);
            st.fogColor = glm::mix(st.fogColor, glm::vec3(0.55f, 0.60f, 0.66f), 0.50f);
        } else if (weather_.kind() == WeatherKind::Fog) {
            // 雾天：日照减弱、地平线抬亮发白
            st.sunColor *= 0.62f;
            st.skyColor *= 0.90f;
            st.skyTop = glm::mix(st.skyTop, glm::vec3(0.56f, 0.62f, 0.68f), 0.45f);
            st.skyHorizon = glm::mix(st.skyHorizon, glm::vec3(0.80f, 0.83f, 0.86f), 0.50f);
            st.fogColor = glm::mix(st.fogColor, glm::vec3(0.76f, 0.80f, 0.84f), 0.50f);
        }
        if (weatherFog > st.fogDensity) st.fogDensity = weatherFog;
        // 污染区叠紫雾（与污染色阶同源）
        if (pollutionGrade_ > 0.001f) {
            st.fogColor = glm::mix(st.fogColor, glm::vec3(0.30f, 0.20f, 0.36f), 0.35f * pollutionGrade_);
        }
    }
    st.pollutionGrade = pollutionGrade_;   // G9：污染色阶交给 PostFX（0 = 洁净，合成走原版分支）

    // G8：点光先收集再按「亮度权重 / 距相机远近」排序取前 16 盏——远处堡垒的火光不再
    // 靠先到先得挤掉村口灯笼与室内锚点灯。
    struct LightCand {
        glm::vec3 pos;
        glm::vec3 col;
        float radius;
        float glow;
        float dist;
        bool heat;   // G9：是否作为热扭曲热源（火弹 / 燃烧火盆与灯座 / 燃烧火格 / 燃烧可燃点）
    };
    std::vector<LightCand> lightCands;
    const glm::vec3 lightEye = camTarget_;
    auto addPointLight = [&](const glm::vec3& pos, const glm::vec3& col, float radius, float glow,
                             bool heat = false) {
        lightCands.push_back(LightCand{pos, col, radius, glow, glm::length(pos - lightEye), heat});
    };
    // M5：烽火塔外景解放态（clean[2]）火焰点光（#D9742B 线性色，存档/重载由 clean_[2] 恢复）。
    if (activeSceneGroup_ == 0 && clean_[2] && scene_) {
        glm::vec3 flamePos(0.0f);
        if (anchorPosition(activeScene_, "ANCHOR_flame", flamePos)) {
            addPointLight(flamePos, linearFireColor() * 4.5f, 34.0f, 6.5f, true);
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
        // G9：雾 / 雨天室内也加一层薄雾（按室内预设系数收窄，避免糊成一片）。
        {
            const float weatherFogIndoor =
                weather_.fogDensityBoost(envData_.rainFogDensity, envData_.fogFogDensity) * 0.55f;
            if (weatherFogIndoor > st.fogDensity) st.fogDensity = weatherFogIndoor;
        }
        st.shadowsEnabled = env.shadows;
        if (scene_) {
            for (const Anchor& a : scene_->anchors) {
                if (a.sceneGroup != activeSceneGroup_) continue;
                if (a.name.rfind("ANCHOR_light_", 0) != 0 || !a.hasColor) continue;
                // G8：锚点灯也进候选池，统一按亮度 / 距离排序取前 16 盏。
                addPointLight(a.world, a.extrasColor * a.extrasIntensity,
                              a.extrasRadius > 0.0f ? a.extrasRadius : 10.0f, 0.0f);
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
                        if (extinguishedBraziers_.count(pdef->steps[static_cast<size_t>(i)])) continue;
                        const TargetDef* t = findTargetDef(pdef->steps[static_cast<size_t>(i)]);
                        if (t && !t->flameAnchor.empty() &&
                            anchorPosition(activeScene_, t->flameAnchor, p))
                            addPointLight(p, linearFireColor() * 4.0f, 10.0f, 1.6f, true);
                    }
                }
            } else if (activeScene_ == "scene_beacon") {
                // 一至三圈火盆 / 第四圈干草带与远端火盆：按已解谜题与 targets.json 火焰锚点。
                if (puzzles_.loaded()) {
                    for (const PuzzleDef& pdef : puzzleData_.puzzles()) {
                        if (pdef.scene != activeScene_ || pdef.type != "progress" ||
                            pdef.stepAction != "light" || pdef.steps.empty() ||
                            (!puzzles_.isSolved(pdef.id) || extinguishedBraziers_.count(pdef.steps[0]) != 0))
                            continue;
                        const TargetDef* t = findTargetDef(pdef.steps[0]);
                        if (t && !t->flameAnchor.empty() &&
                            anchorPosition(activeScene_, t->flameAnchor, p))
                            addPointLight(p, linearFireColor() * 3.8f, 8.0f, 1.4f, true);
                    }
                    const PuzzleDef* spread = findSceneProgressPuzzleByAction("ignite_downwind");
                    if (spread && puzzles_.isSolved(spread->id) && !spread->steps.empty()) {
                        const TargetDef* hay = findTargetDef(spread->steps[0]);
                        if (hay && !hay->flameAnchor.empty() &&
                            anchorPosition(activeScene_, hay->flameAnchor, p))
                            addPointLight(p, linearFireColor() * 3.8f, 9.0f, 1.6f, true);
                    }
                }
                if (boss_.configured() && boss_.def().templateType == "ashguard") {
                    for (int i = 0; i < 4 && i < boss_.shieldCount(); ++i) {
                        const TargetDef* lamp = findShieldTarget(i);
                        if (boss_.rootHidden(i) && lamp &&
                            anchorPosition(activeScene_, lamp->anchor, p)) {
                            addPointLight(p, warmLampColor() * 3.0f, 10.0f, 1.5f, true);
                        }
                    }
                    if (boss_.defeated() &&
                        anchorPosition(activeScene_, "ANCHOR_enemy_guardian_Beacon_01", p)) {
                        addPointLight(p + glm::vec3(0.0f, 0.0f, 1.2f), warmLampColor() * 3.2f, 12.0f, 2.0f, true);
                    }
                }
            }
        }
    }
    // G3：网格火燃烧簇点光（使用剩余预算，最多 3 簇）。
    for (const glm::vec3& flp : fireLightPositions_)
        addPointLight(flp, linearFireColor() * 3.6f, 9.0f, 1.35f, true);

    // P3：燃烧中的环境可燃点点光 —— 仅占剩余槽位（锚点灯 / 火盆优先；满 16 盏时粒子仍显示）。
    {
        const IgnitableRuntime& ig = combat_.ignitables();
        for (int i = 0; i < ig.count(); ++i) {
            if (ig.state(i) != IgnitableState::Burning) continue;
            const IgnitableDef* igDef = ig.def(i);
            if (!igDef) continue;
            addPointLight(igDef->position + glm::vec3(0.0f, 0.0f, 0.55f), linearFireColor() * 3.2f, 7.0f,
                          1.2f, true);
        }
    }

    // G8：按「亮度 / 距离」评分排序后写入前 kMaxPointLights 盏。
    std::sort(lightCands.begin(), lightCands.end(), [](const LightCand& a, const LightCand& b) {
        const float wa = a.col.r + a.col.g + a.col.b;
        const float wb = b.col.r + b.col.g + b.col.b;
        return wa / (1.0f + a.dist) > wb / (1.0f + b.dist);
    });
    st.lightCount = 0;
    st.heatPoints.clear();
    const float nightBoost = 1.0f + 0.6f * dayNight_.nightFactor();   // G9：夜晚火光更突出
    for (const LightCand& c : lightCands) {
        if (c.heat && static_cast<int>(st.heatPoints.size()) < 12)
            st.heatPoints.push_back(glm::vec4(c.pos, 1.0f));
        if (st.lightCount >= kMaxPointLights) continue;
        const int i = st.lightCount++;
        st.lightPos[i] = c.pos;
        st.lightColor[i] = c.col * nightBoost;
        st.lightRadius[i] = c.radius;
        st.lightGlowSize[i] = c.glow;
    }
    // G9：飞行中的火弹也是热源（上限 12 个，与燃烧点光共用）。
    for (const Projectile& p : combat_.projectiles()) {
        if (p.element != Element::Fire) continue;
        if (st.heatPoints.size() >= 12) break;
        st.heatPoints.push_back(glm::vec4(p.pos, 0.85f));
    }
    heatPointCount_ = static_cast<int>(st.heatPoints.size());
    // 体验优化：元素场/预览环/骑帚/牵引道具/舞台道具视觉（有上限、纯描述）
    buildExperienceFrameVisuals(st);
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
    // 宝珠拾取反馈：金色光环 / 星屑 / 音效 / 轻微闪光（仅真实会话中播放）。
    if (scene_) {
        vfx_.orbPickup(player_.state().pos + glm::vec3(0.0f, 0.0f, 1.2f));
        audio_.play(Sfx::Orb, 1.0f);
    }
    showHint("orb_charged");
    return true;
}

void GameSession::applyOrbCleanState()
{
    // D4 奖励时序：宝珠 → sealBroken（SEAL_* 点亮）；守护者击败 → clean（OVERLAY_* 隐藏 / 可动件启动）；
    // 队长击败 → 对应堡垒 corrupt=false（污染层净化）。全部按存档恢复。
    for (int i = 0; i < kBuildings; ++i) {
        sealBroken_[i] = false;
        clean_[i] = false;
    }
    if (hasOrb("wind")) sealBroken_[0] = true;
    if (hasOrb("water")) sealBroken_[1] = true;
    if (hasOrb("fire")) sealBroken_[2] = true;
    for (int i = 0; i < kFortresses; ++i) corrupt_[i] = true;
    for (const EnemyDef& ed : combatData_.enemies()) {
        const BossDef& bd = ed.boss;
        if (!bd.defined) continue;
        if (bd.cleanBuilding >= 0 && bd.cleanBuilding < kBuildings && !bd.defeatFlag.empty() &&
            save_.flags.count(bd.defeatFlag) > 0) {
            clean_[bd.cleanBuilding] = true;
            sealBroken_[bd.cleanBuilding] = true;
        }
        if (bd.fortressIndex >= 0 && bd.fortressIndex < kFortresses) {
            const bool capDefeated = (!bd.defeatCaptain.empty() &&
                                      save_.defeatedCaptains.count(bd.defeatCaptain) > 0) ||
                                     (!bd.defeatFlag.empty() && save_.flags.count(bd.defeatFlag) > 0);
            if (capDefeated) corrupt_[bd.fortressIndex] = false;
        }
    }
    // G9：污染通道与 clean_/corrupt_ 对齐（读档已净化直接 0）。
    syncPollutionInstant();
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
    // 死亡演出中写盘（如暂停菜单返回标题）不能把 0 血写入存档。
    save_.hpHalf = std::clamp(hpHalf_, 1, std::max(1, maxHpHalf_));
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
    glm::vec3 solvedFocus(0.0f);
    bool hasSolvedFocus = false;
    for (const std::string& id : puzzles_.drainSolved()) {
        // restore 时补解的 chain（如异常存档缺 chain id）也记入 solvedPuzzles（不立即写盘）。
        if (save_.solvedPuzzles.insert(id).second && !restore) {
            newlySolved = true;
            // G8：把镜头温和引向这一步真正推动的机关（linkedParts 部件枢轴 / 目标中心）。
            if (!hasSolvedFocus) {
                const PuzzleDef* pd = puzzleData_.findPuzzle(id);
                if (pd) {
                    for (const LinkedPartDef& lp : pd->linkedParts) {
                        auto pit = partPivots_.find(lp.node);
                        if (pit != partPivots_.end()) {
                            solvedFocus = pit->second + glm::vec3(0.0f, 0.0f, 1.2f);
                            hasSolvedFocus = true;
                            break;
                        }
                    }
                    if (!hasSolvedFocus) {
                        for (const std::string& tid : pd->steps) {
                            const TargetDef* td = findTargetDef(tid);
                            if (!td) continue;
                            for (const ReactionTarget& rt : combat_.targets()) {
                                if (rt.id != tid) continue;
                                solvedFocus = rt.center;
                                hasSolvedFocus = true;
                                break;
                            }
                            if (hasSolvedFocus) break;
                        }
                    }
                }
            }
        }
    }
    if (newlySolved) {
        std::string werr;
        saveNow(werr);
    }
    for (const PuzzleEffect& e : puzzles_.drainEffects()) applyPuzzleEffect(e, restore);
    if (hasSolvedFocus && !restore) triggerCameraFocus(solvedFocus);
    // G8：因果光线按当前场景 / 已解集合重建（谜题推进后目标部件可能已变化）。
    rebuildCausalLinks();
}

// G8：环境提示层——为当前场景「当前可做」的谜题建立「机关 → 它最终打开的门」因果连线（最多 4 条）。
// 起点取当前未完成步骤的目标锚点（sequence 从当前序号起；counter 取阀门目标），
// 末端优先取本谜题或下游依赖链上第一条 disableCol（开门），其次 partMove 部件；
// 两端无法解析（部件不在本场景）或距离 <1m / >60m 就跳过，避免画出穿墙穿地的长线。
void GameSession::rebuildCausalLinks()
{
    causalLinks_.clear();
    const std::vector<PuzzleDef>& all = puzzleData_.puzzles();
    if (all.empty()) return;
    constexpr size_t kMaxLinks = 4;
    const auto solved = [this](const std::string& id) {
        return save_.solvedPuzzles.find(id) != save_.solvedPuzzles.end();
    };
    const auto pivotOf = [this](const std::string& node, glm::vec3& out) {
        if (node.empty()) return false;
        const auto it = partPivots_.find(node);
        if (it == partPivots_.end()) return false;
        out = it->second;
        return true;
    };
    // 沿 requiresPuzzles 向下游广度优先，逐层找第一条 disableCol，其次 partMove。
    const auto downstreamGoal = [&](const PuzzleDef& root, glm::vec3& out) {
        std::vector<const PuzzleDef*> frontier{&root};
        std::vector<const PuzzleDef*> visited{&root};
        for (int depth = 0; depth < 8 && !frontier.empty(); ++depth) {
            std::vector<const PuzzleDef*> next;
            for (const PuzzleDef* p : frontier) {
                for (const PuzzleDef& q : all) {
                    if (q.scene != root.scene) continue;
                    bool depends = false;
                    for (const std::string& r : q.requiresPuzzles) {
                        if (r == p->id) {
                            depends = true;
                            break;
                        }
                    }
                    if (!depends) continue;
                    bool seen = false;
                    for (const PuzzleDef* v : visited) {
                        if (v == &q) {
                            seen = true;
                            break;
                        }
                    }
                    if (seen) continue;
                    visited.push_back(&q);
                    next.push_back(&q);
                }
            }
            for (const PuzzleDef* q : next) {
                for (const PuzzleEffectDef& e : q->effects) {
                    if (e.op == "disableCol" && pivotOf(e.target, out)) return true;
                }
            }
            for (const PuzzleDef* q : next) {
                for (const PuzzleEffectDef& e : q->effects) {
                    if (e.op == "partMove" && pivotOf(e.target, out)) return true;
                }
            }
            frontier = std::move(next);
        }
        return false;
    };

    for (const PuzzleDef& pd : all) {
        if (pd.scene != activeScene_ || solved(pd.id)) continue;
        bool ready = true;
        for (const std::string& r : pd.requiresPuzzles) {
            if (puzzleData_.findPuzzle(r) && !solved(r)) {
                ready = false;
                break;
            }
        }
        if (!ready) continue;
        glm::vec3 end(0.0f);
        bool hasEnd = false;
        // 自身效果里的开门（disableCol）优先级最高，其次下游链上的门，最后才是本谜题驱动的部件。
        for (const PuzzleEffectDef& e : pd.effects) {
            if (e.op == "disableCol" && pivotOf(e.target, end)) {
                hasEnd = true;
                break;
            }
        }
        if (!hasEnd) hasEnd = downstreamGoal(pd, end);
        if (!hasEnd) {
            for (const PuzzleEffectDef& e : pd.effects) {
                if (e.op == "partMove" && pivotOf(e.target, end)) {
                    hasEnd = true;
                    break;
                }
            }
        }
        if (!hasEnd) continue;

        std::vector<std::string> sources;
        if (!pd.steps.empty()) {
            int start = 0;
            if (pd.type == "sequence") start = puzzles_.sequenceIndex(pd.id);
            for (size_t i = static_cast<size_t>(std::max(0, start)); i < pd.steps.size(); ++i)
                sources.push_back(pd.steps[i]);
        }
        if (sources.empty() && !pd.counterTarget.empty()) sources.push_back(pd.counterTarget);
        for (const CounterStepDef& cs : pd.counterSteps) sources.push_back(cs.target);

        for (const std::string& tid : sources) {
            const TargetDef* td = findTargetDef(tid);
            if (!td) continue;
            glm::vec3 p(0.0f);
            if (!anchorPosition(activeScene_, td->anchor, p)) continue;
            p += td->offset;
            const glm::vec3 a = p + glm::vec3(0.0f, 0.0f, 0.55f);
            const glm::vec3 b = end + glm::vec3(0.0f, 0.0f, 0.35f);
            const float dist = glm::length(b - a);
            if (dist < 1.0f || dist > 60.0f) continue;
            causalLinks_.push_back(CausalLink{a, b, pd.id});
            if (causalLinks_.size() >= kMaxLinks) return;
        }
    }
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
            causalRunFx_ = 0.8f;   // G8：机关真的在动 → 因果光线沿束跑光一次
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
        // Boss 击败 flag → 按数据里的 cleanBuilding / fortressIndex 解锁外景建筑与净化堡垒。
        for (const EnemyDef& ed : combatData_.enemies()) {
            const BossDef& bd = ed.boss;
            if (!bd.defined) continue;
            if (bd.cleanBuilding >= 0 && bd.cleanBuilding < kBuildings && bd.defeatFlag == e.target) {
                clean_[bd.cleanBuilding] = true;
                sealBroken_[bd.cleanBuilding] = true;
                liberateFxTimer_ = 3.0f;   // G8：解放净化 Bloom 增强（flag 路径）
            }
            if (bd.fortressIndex >= 0 && bd.fortressIndex < kFortresses && bd.defeatFlag == e.target) {
                corrupt_[bd.fortressIndex] = false;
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
        if (p.scene != activeScene_) continue;
        if (p.drivesTide) {
            const int level = std::clamp(puzzles_.counterOf(p.id), 0, 4);
            // G5 解锁 0–4 自由调水：仅 A==2 浮桥可通行（0/1 浸水未升到位、≥3 桥头淹水均关闭桥面碰撞）。
            if (activeScene_ == "scene_tide_fort")
                collision_.setPartEnabled("PART_TideFortInt_Bridge", tideBridgePassable(level));
            if (level == tideLevel_) continue;
            tideLevel_ = level;
            save_.tideLevel = level;
            if (level >= 3) showToast(texts_.get("toast.tide_high"), 2.2f, 1);
            else if (level < 2) showToast(texts_.get("toast.tide_low"), 2.0f, 1);
            std::string werr;
            saveNow(werr);
        } else if (p.id == "S5_side_water") {
            const int b = std::clamp(puzzles_.counterOf(p.id), 0, 4);
            if (b == sideTideLevel_) continue;
            sideTideLevel_ = b;
            save_.tideLevelB = b;
            std::string werr;
            saveNow(werr);
        }
    }
}

void GameSession::tickSideWaterway(float dt)
{
    if (!(dt > 0.0f) || activeScene_ != "scene_tide_fort") return;
    syncTideLevel();
    const bool open = sideBridgePassable();
    const float targetDeg = open ? 0.0f : envData_.s5SideBridgeRaisedDeg;
    const float prevDeg = s5SideBridgeAngleDeg_;
    const float maxStep = 120.0f * dt;
    if (s5SideBridgeAngleDeg_ < targetDeg)
        s5SideBridgeAngleDeg_ = std::min(targetDeg, s5SideBridgeAngleDeg_ + maxStep);
    else if (s5SideBridgeAngleDeg_ > targetDeg)
        s5SideBridgeAngleDeg_ = std::max(targetDeg, s5SideBridgeAngleDeg_ - maxStep);
    if (std::fabs(s5SideBridgeAngleDeg_ - prevDeg) > 1.0e-4f || open != s5SideBridgeLastOpen_) {
        if (open && !s5SideBridgeLastOpen_) showToast(texts_.get("toast.s5_side_open"), 2.2f, 1);
        s5SideBridgeLastOpen_ = open;
        refreshPartPoses();
    }
    // 副水道奖励台：首次抵达记录探索 flag 并给出反馈（4 宝箱与心之碎片在 G7 统一落位于此台）。
    if (open) {
        const glm::vec3 p = player_.state().pos;
        const glm::vec3 r = envData_.s5BonusRewardPos;
        const glm::vec3 d = p - r;
        const float rr = envData_.s5BonusRewardRadius + 0.8f;
        if (glm::dot(d, d) <= rr * rr && save_.flags.count("S5:side_bonus_reached") == 0) {
            applyPuzzleEffect(PuzzleEffect{"flag", "S5:side_bonus_reached", 1.0f, 0.0f}, false);
            hpHalf_ = maxHpHalf_;
            save_.hpHalf = hpHalf_;
            combat_.debugSetHp(hpHalf_);
            showToast(texts_.get("toast.s5_bonus_reward"), 3.0f, 1);
            vfx_.ring(r, envData_.s5BonusRewardRadius, 0.9f, 0.9f,
                      glm::vec4(1.0f, 0.85f, 0.3f, 0.65f), VfxTex::Ring);
        }
    }
}

// G6：队长 / 守护者扩散环波推进——环带扫过玩家时按脚底离地高度（跳起 >= 0.35m）
// 或受击无敌 / 死亡判定为成功躲避（冲刺不再提供无敌），每个环波最多命中一次。
void GameSession::tickBossRingWaves(float dt)
{
    if (bossRingWaves_.empty() || !(dt > 0.0f)) return;
    const PlayerState& ps = player_.state();
    const auto snap = combat_.snapshot();
    float groundZ = ps.pos.z;
    if (activeSceneGroup_ > 0) {
        float sup = groundZ;
        glm::vec3 n;
        if (collision_.groundAt(ps.pos.x, ps.pos.y, ps.pos.z - 1.8f, ps.pos.z + 1.8f, sup, n))
            groundZ = sup;
    } else {
        groundZ = terrain_.heightAt(ps.pos.x, ps.pos.y);
    }
    const bool dodging = combat_.dodgeInvulnerable() || snap.player.invulnerable > 0.0f || snap.player.dead;
    bossRingVfxTimer_ += dt;
    const bool emitRing = bossRingVfxTimer_ >= 0.12f;
    if (emitRing) bossRingVfxTimer_ = 0.0f;
    for (BossRingWaveEntry& e : bossRingWaves_) {
        if (emitRing && !e.wave.finished()) {
            const glm::vec4 wc = VfxSystem::elementColor(
                e.element == 1 ? Element::Fire : e.element == 2 ? Element::Wind : Element::Water,
                0.85f * e.wave.lifeAlpha());
            vfx_.ring(e.wave.center, std::max(0.3f, e.wave.radius - 0.34f), e.wave.radius + 0.26f,
                      0.28f, wc, VfxTex::RingSoft);
        }
        if (!stepRingWave(e.wave, dt, ps.pos, 0.42f, groundZ, dodging, false)) continue;
        if (combat_.tryEnemyHitPlayer(e.damageHalf, glm::normalize(ps.pos - e.wave.center), 0.0f)) {
            vfx_.addShake(0.12f, 0.3f);
            vfx_.addHitstop(0.06f);
            audio_.play(Sfx::HitHeavy, 0.85f, 0.9f);
        }
    }
    bossRingWaves_.erase(std::remove_if(bossRingWaves_.begin(), bossRingWaves_.end(),
                                        [](const BossRingWaveEntry& e) { return e.wave.finished(); }),
                         bossRingWaves_.end());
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
    if (id == "opening_v2") { finishOpeningStaging(); return; }
    if (id == "ending_v2") { finishEndingStage(); return; }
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
    if (!in.dialogueKey.empty()) {
        openDialogue(chooseNpcDialogueId(in.dialogueKey));
        promptText_.clear();
    }
    if (!in.teleportAnchor.empty()) {
        glm::vec3 dst(0.0f);
        if (anchorPosition(activeScene_, in.teleportAnchor, dst)) {
            dst += in.teleportOffset;
            player_.resetAt(dst, dst.z, player_.state().yaw);
            cameraInit_ = false;
        }
    }
    // D2：取宝珠后传送回当前堡垒入口（免去 90m 原路返回 + 杂兵重生）。
    if (in.returnToEntry) {
        const SceneDef* curDef = world_.findScene(activeScene_);
        glm::vec3 dst(0.0f);
        if (curDef && !curDef->isOutdoor() && anchorPosition(activeScene_, curDef->entryAnchor, dst)) {
            player_.resetAt(glm::vec3(dst.x, dst.y, dst.z), dst.z, kYawNorth);
            cameraInit_ = false;
            disarmExit_ = true;   // 刚传送到入口时先锁存出口，离开出口圈后恢复
            // 传送后的实际位置就是新的重生 / 续玩位置；内存与存档必须同步更新。
            checkpointId_ = curDef->entryAnchor;
            std::string werr;
            saveNow(werr);
            const std::string key = "toast.return_entry";
            showToast(texts_.has(key) ? texts_.get(key) : std::string("已传送回堡垒入口"), 2.2f, 1);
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
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.drivesTide) counterInit[p.id] = save_.tideLevel;
        if (p.id == "S5_side_water") counterInit[p.id] = save_.tideLevelB;
    }
    puzzles_.load(puzzleData_, save_.solvedPuzzles, counterInit.empty() ? nullptr : &counterInit);
    sideTideLevel_ = std::clamp(save_.tideLevelB, 0, 4);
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
    if (const SceneDef* curDef = world_.findScene(activeScene_)) syncGameplayScene(*curDef);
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
        const bool lit = (i < litCount) && extinguishedBraziers_.count(def->steps[static_cast<size_t>(i)]) == 0;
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
            const bool litNow = solved && extinguishedBraziers_.count(p.steps[0]) == 0;
            if (!t->part.empty()) {
                if (litNow)
                    setNodeStyle(t->part, glm::vec3(1.0f, 0.74f, 0.42f), linearFireColor() * 2.6f);
                else
                    clearNodeStyle(t->part);
            }
            if (!t->auxPart.empty()) {
                if (litNow)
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
    updateChestProximity();   // G7：宝箱近距判定与 E 执行共用同一份缓存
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
    else if (!nearChestId_.empty()) {
        const char* key = "prompt.chest";
        promptText_ = texts_.has(key) ? texts_.get(key) : std::string("按 E 开启宝箱");
    }
}

std::string GameSession::mechanicProgressText(float& frac) const
{
    frac = -1.0f;
    // 1) 守护者护盾冲刷（Boss 战最需要即时反馈）
    if (boss_.configured() && boss_.guardian() && boss_.shieldWashing()) {
        const int total = std::max(1, boss_.shieldCount());
        const int lit = std::clamp(boss_.litShieldCount(), 0, total);
        frac = static_cast<float>(lit) / static_cast<float>(total);
        char buf[128];
        std::snprintf(buf, sizeof(buf), "%s %d / %d", texts_.get("ui.mechanic.shield").c_str(), lit, total);
        return buf;
    }
    // 2) 潮闸堡双水位（自由调水，读数常驻）
    if (activeScene_ == "scene_tide_fort") {
        char buf[128];
        std::snprintf(buf, sizeof(buf), texts_.get("ui.mechanic.tide").c_str(), tideLevel_, sideTideLevel_);
        frac = std::clamp(static_cast<float>(tideLevel_) / 4.0f, 0.0f, 1.0f);
        return buf;
    }
    // 3) 当前场景第一个未解的连续进度谜题（叶片 / 木箱轨道 / 淤泥 / 水槽 / 火蔓延）
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_ || p.type != "progress" || p.progressLabelKey.empty()) continue;
        if (puzzles_.isSolved(p.id)) continue;
        const float v = std::clamp(puzzles_.progressOf(p.id), 0.0f, 1.0f);
        frac = v;
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%s %d%%", texts_.get(p.progressLabelKey).c_str(),
                      static_cast<int>(std::lround(v * 100.0f)));
        return buf;
    }
    return {};
}

std::string GameSession::objectiveText() const
{
    const int orbCount = (hasOrb("wind") ? 1 : 0) + (hasOrb("water") ? 1 : 0) + (hasOrb("fire") ? 1 : 0);
    const int cleanCount = liberatedBuildingCount();
    const char* baseKey = cleanCount >= kBuildings
                              ? "ui.objective.finale"
                              : (orbCount == 0 ? "ui.objective.start" : "ui.objective.liberate");
    std::string out = texts_.get(baseKey);
    const std::string& fmt = texts_.get("ui.objective.progress");
    char buf[128];
    std::snprintf(buf, sizeof(buf), fmt.c_str(), orbCount, cleanCount);
    out += "  ";
    out += buf;
    // A4：仅在室外追加最近的未取宝珠堡垒；室内本地坐标不能拿来计算室外方向与距离。
    if (scene_ && activeSceneGroup_ == 0 && orbCount < 3) {
        const SceneDef* outDef = world_.outdoor();
        const glm::vec3 pp = player_.state().pos;
        const DoorDef* best = nullptr;
        float bestD = 1.0e30f;
        glm::vec3 bestPos(0.0f);
        if (outDef) {
            for (const DoorDef& door : outDef->doors) {
                if (!door.requiresOrb.empty()) continue;   // 仅堡垒入口（无宝珠门控）；建筑门不是宝珠目标
                const std::string orb = orbForFortressScene(door.toScene);
                if (orb.empty() || hasOrb(orb)) continue;
                const Anchor* a = scene_->findAnchor(0, door.anchor);
                if (!a) continue;
                const float dx = a->world.x - pp.x;
                const float dy = a->world.y - pp.y;
                const float d = std::sqrt(dx * dx + dy * dy);
                if (d < bestD) {
                    bestD = d;
                    best = &door;
                    bestPos = a->world;
                }
            }
        }
        if (best && texts_.has("ui.objective.nearest")) {
            const std::string labelKey = "ui.compass." + doorCompassSuffix(best->id);
            const std::string label = texts_.has(labelKey) ? texts_.get(labelKey) : best->id;
            static const char* kDirKeys[8] = {
                "ui.compass.north", "ui.compass.northeast", "ui.compass.east", "ui.compass.southeast",
                "ui.compass.south", "ui.compass.southwest", "ui.compass.west", "ui.compass.northwest"};
            const int dirIdx = compassDirectionIndex(bestPos.x - pp.x, bestPos.y - pp.y);
            const std::string dir = texts_.has(kDirKeys[dirIdx]) ? texts_.get(kDirKeys[dirIdx]) : "";
            char nb[256];
            std::snprintf(nb, sizeof(nb), texts_.get("ui.objective.nearest").c_str(), label.c_str(),
                          dir.c_str(), static_cast<int>(std::lround(bestD)));
            out += "  ";
            out += nb;
        }
    }
    return out;
}

bool GameSession::handleElementHotkey(int slot)
{
    Element el = Element::Wind;
    if (!elementFromHotkeySlot(slot, el)) return false;
    if (combat_.snapshot().player.dead) return false;
    if (combat_.selectElement(el)) {
        hasQueuedElement_ = false;
        audio_.play(Sfx::UiConfirm, 0.55f);
        return true;
    }
    // 施法（前摇 / Charging / Channeling）期间：记录为下一次施法元素，施法结束（回到 Idle）立即切换。
    if (combat_.magicGesturePending()) {
        queuedElement_ = el;
        hasQueuedElement_ = true;
        audio_.play(Sfx::UiConfirm, 0.45f);
        return true;
    }
    return false;
}

bool GameSession::cycleElement(int direction)
{
    if (direction == 0) return false;
    const Element cur = combat_.snapshot().player.element;
    int idx = cur == Element::Wind ? 0 : (cur == Element::Water ? 1 : 2);
    const int step = direction > 0 ? 1 : -1;
    idx = (idx + step + 3) % 3;
    return handleElementHotkey(idx + 1);
}

std::string GameSession::doorCompassSuffix(const std::string& doorId)
{
    const std::size_t pos = doorId.find('_');
    if (pos == std::string::npos) return doorId;
    std::string suffix = doorId.substr(pos + 1);
    if (suffix.rfind("door_", 0) == 0) suffix = suffix.substr(5);
    return suffix;
}

bool GameSession::showHintOnce(const std::string& id)
{
    const HintDef* h = texts_.findHint(id);
    if (!h) return false;
    if (h->once && shownHints_.count(id) > 0) return false;
    shownHints_.insert(id);
    return true;
}

void GameSession::showHint(const std::string& id, float duration)
{
    const HintDef* h = texts_.findHint(id);
    if (!h) return;
    if (h->once && shownHints_.count(id) > 0) return;
    shownHints_.insert(id);
    // 高优先级 toast（宝珠获得等）显示期间先排队，结束后再弹提示，避免覆盖重要信息。
    if (saveToast_ > 0.0f && saveToastPriority_ >= 1) {
        hintQueue_.push_back(id);
        return;
    }
    showToast(texts_.get(h->textKey), duration, 1);
}

void GameSession::flushHintQueue()
{
    if (saveToast_ > 0.0f || hintQueue_.empty()) return;
    const std::string id = hintQueue_.front();
    hintQueue_.erase(hintQueue_.begin());
    const HintDef* h = texts_.findHint(id);
    if (h) showToast(texts_.get(h->textKey), 4.0f, 1);
}

void GameSession::updateContextualHints()
{
    if (!scene_ || paused_ || storyActive_ || dialogueOpen_ || diaryOpen_ || cinematic_.active()) return;
    const SceneDef* def = world_.findScene(activeScene_);
    if (!def) return;
    // 村庄开场：施法提示。
    if (activeSceneGroup_ == 0 && playTime_ > 2.5f) showHint("magic_basic");
    // 首次遇敌（12m 内有存活敌人）：冲刺提示。
    for (int i = 0; i < combat_.actors().count(); ++i) {
        if (!combat_.actors().alive(i) || combat_.actors().dormant(i)) continue;
        const float d = glm::length(horizontal2(player_.state().pos, combat_.actors().spawn(i).pos));
        if (d <= 12.0f) {
            showHint("sprint");
            break;
        }
    }
    // 首次进入室内建筑/堡垒：强化魔法提示。
    if (!def->isOutdoor()) {
        bool hasPuzzle = false;
        for (const PuzzleDef& p : puzzleData_.puzzles()) {
            if (p.scene == activeScene_ && !puzzles_.isSolved(p.id)) {
                hasPuzzle = true;
                break;
            }
        }
        if (hasPuzzle) showHint("indoor_magic");
    }
    // 首次见守护者（护盾 / 窗口阶段）：破盾提示。
    if (boss_.guardian() && (boss_.phase() == BossPhase::Shield || boss_.phase() == BossPhase::Window ||
                             boss_.phase() == BossPhase::Phase2 || boss_.phase() == BossPhase::Window2)) {
        showHint("guardian_shield");
    }
    // 首次靠近可交互物：E 提示。
    if (!promptText_.empty()) showHint("interact");
}

void GameSession::resetProgressForNewGame()
{
    // 清理旧周目的部件位姿与补间，防止「返回标题 → 新游戏」把已升起的门/平台带进新档。
    parts_.reset();
    partTweens_.clear();
    partPulses_.clear();
    pendingColDisable_.clear();
    hiddenParts_.clear();
    overlays_.clear();
    cameraHiddenSkins_.clear();
    refreshPartPoses();
    // C7：新游戏保留用户设置（灵敏度 / 音量 / FOV / 反转 Y）。
    const float keepSens = mouseSensitivity_;
    const float keepVol = save_.masterVolume;
    const float keepFov = fovDeg_;
    const bool keepInv = invertY_;
    save_ = defaultSave();
    save_.sensitivity = keepSens;
    save_.masterVolume = keepVol;
    save_.fovDeg = keepFov;
    save_.invertY = keepInv;
    save_.currentScene = world_.outdoorSceneId();
    hpHalf_ = maxHpHalf_;
    save_.hpHalf = hpHalf_;
    tideLevel_ = 0;
    sideTideLevel_ = 0;
    save_.tideLevelB = 0;
    s5SideBridgeAngleDeg_ = 65.0f;
    s5SideBridgeLastOpen_ = false;
    for (int i = 0; i < kBuildings; ++i) {
        clean_[i] = false;
        sealBroken_[i] = false;
    }
    for (int i = 0; i < kFortresses; ++i) corrupt_[i] = true;
    // G7：新一周目清空收集与村庄恢复态，并把生命上限退回基础值后重新下发显隐 / NPC 落位。
    shards_ = HeartShardWallet();
    chests_ = ChestCollection();
    nearChestId_.clear();
    terraceRise_ = 0.0f;
    npcs_.clear();
    npcPivots_.clear();
    for (int i = 0; i < kBuildings; ++i) villageCleanPrev_[i] = false;
    maxHpHalf_ = combatData_.player().maxHpHalf;
    syncVillageProgress(true);
    causalLinks_.clear();   // G8：旧周目的因果连线立即失效
    controlsHintEnabled_ = true;
    storyActive_ = false;
    storyName_.clear();
    storyLineKeys_.clear();
    storyLine_ = 0;
    storyLineTime_ = 0.0f;
    dialogueOpen_ = false;
    dialogueId_.clear();
    dialogueReplyOption_ = -1;
    diaryOpen_ = false;
    diaryKey_.clear();
    pendingTitleAction_ = 0;
    wheel_.reset();
    bgmCombatHold_ = 0.0f;
    bgmBossHold_ = 0.0f;
    sealLockedToastCooldown_ = 0.0f;
    shownHints_.clear();
    hintQueue_.clear();
    hasQueuedElement_ = false;
    deathSequenceActive_ = false;
    deathTimer_ = 0.0f;
    deathCount_ = 0;
    playTime_ = 0.0f;   // D6：新游戏重置本局用时统计
    endingSummary_ = false;
    pendingEndingTitle_ = false;
    endingSummaryTime_ = 0.0f;
    landSquashTimer_ = 0.0f;
    deadTime_ = 0.0f;
    // 体验优化：新周目清场与舞台/流程标记
    fieldSys_.clearAll();
    fieldCharge_.reset();
    broom_.reset(glm::vec3(0.0f));
    tk_.clearSceneRuntime();
    tk_.restoreFromSaveFlags(save_.flags);
    lastCloudCountSeen_ = 0;
    meteorWarnings_.clear();
    openingDone_ = false;
    openingStagePending_ = false;
    keepsakeScarf_ = false;
    endingStagePrepared_ = false;
    stageShowFlatbread_ = false;
    stageShowFeast_ = false;
    libPortalPos_ = glm::vec3(0.0f);
    activeVisitingNpcId_.clear();
    for (int i = 0; i < 3; ++i) { npcVisitingTimer_[i] = 0.0f; npcVisitingTotal_[i] = 0.0f; }
    handbook_.close();
    combat_.clearAllChargedCooldowns();
    settings_.puzzleHints = true;
}

void GameSession::startNewGameFromTitle()
{
    resetProgressForNewGame();
    titleMenu_ = false;
    hasSaveFile_ = true;
    std::string werr;
    if (!writeSaveAtomic(savePathFs_, save_, werr)) setSaveNotice("存档写入失败：" + werr);
    if (scene_ && renderer_) {
        TransitionRequest req;
        req.sceneId = world_.outdoorSceneId();
        glm::vec3 spawn(0.0f, 0.0f, terrain_.heightAt(0.0f, 0.0f));
        if (const Landmark* lm = terrain_.findLandmark("village"))
            spawn = glm::vec3(lm->x, lm->y, terrain_.heightAt(lm->x, lm->y));
        req.spawn = spawn;
        req.yaw = kYawSouth;
        req.indoor = false;
        std::string serr;
        if (!applySceneSwitch(req, false, serr)) setSaveNotice(serr);
        combat_.resetAfterRespawn(combatData_, magicData_);
        hpHalf_ = maxHpHalf_;
        save_.hpHalf = hpHalf_;
        applyOrbCleanState();
        clearNodeStyles();
    }
    startOpeningStaging();
}

void GameSession::closeTitleMenu()
{
    titleMenu_ = false;
    pendingTitleAction_ = 0;
}

void GameSession::debugMenuNewGame()
{
    startNewGameFromTitle();
}

void GameSession::debugMenuContinue()
{
    if (hasSaveFile_) closeTitleMenu();
}

void GameSession::beginStory(const std::string& name)
{
    const std::vector<std::string>& lines = texts_.narrative(name);
    if (lines.empty()) {
        storyActive_ = false;
        return;
    }
    storyName_ = name;
    storyLineKeys_ = lines;
    storyLine_ = 0;
    storyLineTime_ = 0.0f;
    storyActive_ = true;
    promptText_.clear();
    player_.state().speed = 0.0f;
    player_.state().vel = glm::vec3(0.0f);
}

void GameSession::skipStory()
{
    openingStagePending_ = false;
    if (!storyActive_) return;
    const bool ending = storyName_ == "ending" || storyName_ == "ending_epilogue";
    storyActive_ = false;
    storyLineKeys_.clear();
    storyName_.clear();
    storyLine_ = 0;
    storyLineTime_ = 0.0f;
    // 跳过终章字幕仍必须进入摘要，否则玩家会直接落回大世界且看不到返回标题入口。
    if (ending) enterEndingSummary();
}

void GameSession::enterEndingSummary()
{
    showToast(texts_.get("toast.game_clear"), 3.2f, 1);
    endingSummary_ = true;
    pendingEndingTitle_ = false;
    endingSummaryTime_ = 0.0f;
}

void GameSession::advanceStory(float dt)
{
    if (!storyActive_) return;
    constexpr float kLineHold = 2.8f;
    storyLineTime_ += dt;
    while (storyActive_ && storyLineTime_ >= kLineHold) {
        storyLineTime_ -= kLineHold;
        ++storyLine_;
        if (storyLine_ >= static_cast<int>(storyLineKeys_.size())) {
            const bool ending = storyName_ == "ending" || storyName_ == "ending_epilogue";
            storyActive_ = false;
            storyLineKeys_.clear();
            storyName_.clear();
            storyLine_ = 0;
            storyLineTime_ = 0.0f;
            if (ending) enterEndingSummary();
        }
    }
}

int GameSession::liberatedBuildingCount() const
{
    int count = 0;
    for (int i = 0; i < kBuildings; ++i) {
        if (!clean_[i]) continue;
        bool guardiansDone = true;
        for (const EnemyDef& ed : combatData_.enemies()) {
            const BossDef& bd = ed.boss;
            if (!bd.defined || bd.cleanBuilding != i) continue;
            if (!bd.defeatFlag.empty() && save_.flags.count(bd.defeatFlag) == 0) {
                guardiansDone = false;
                break;
            }
        }
        if (guardiansDone) ++count;
    }
    return count;
}

void GameSession::updateEndingTrigger()
{
    if (liberatedBuildingCount() < kBuildings) return;
    if (save_.flags.count("m6:finale") > 0) return;
    if (activeSceneGroup_ != 0) return;   // §11.4：终章必须在村外景触发
    if (cinematic_.active() || storyActive_ || fade_.active()) return;
    save_.flags.insert("m6:finale");
    std::string werr;
    saveNow(werr);
    startEndingStaging();
}

void GameSession::openDialogue(const std::string& id)
{
    if (!texts_.findDialogue(id)) return;
    dialogueOpen_ = true;
    dialogueId_ = id;
    dialogueReplyOption_ = -1;
    promptText_.clear();
    player_.state().speed = 0.0f;
    player_.state().vel = glm::vec3(0.0f);
}

bool GameSession::chooseDialogueOption(int idx)
{
    if (!dialogueOpen_) return false;
    const DialogueDef* dlg = texts_.findDialogue(dialogueId_);
    if (!dlg || idx < 0 || idx >= static_cast<int>(dlg->options.size())) return false;
    dialogueReplyOption_ = idx;
    return true;
}

void GameSession::closeDialogue()
{
    dialogueOpen_ = false;
    dialogueId_.clear();
    dialogueReplyOption_ = -1;
    handleDialogueClosedHooks();
}

bool GameSession::worldFrozenForRender() const
{
    return titleMenu_ || storyActive_ || dialogueOpen_ || diaryOpen_ || paused_ || fade_.active() ||
           wheel_.open() || cinematic_.active() || endingSummary_ || deathSequenceActive_;
}

BgmTrack GameSession::desiredBgmTrack() const
{
    BgmSelection sel;
    sel.titleMenu = titleMenu_;
    sel.openingStory = storyActive_ && storyName_ != "ending" && storyName_ != "ending_epilogue";
    sel.endingStory = storyActive_ && (storyName_ == "ending" || storyName_ == "ending_epilogue");
    sel.endingSummary = endingSummary_;
    sel.bossActive = bgmBossHold_ > 0.0f;
    sel.combatActive = bgmCombatHold_ > 0.0f;
    sel.outdoor = activeSceneGroup_ == 0;
    sel.allBuildingsLiberated = liberatedBuildingCount() >= kBuildings;
    // §13.4 Flight：骑帚且（速度>16 或离地>12m）时切飞行配乐
    if (broom_.state() == BroomState::Riding && activeSceneGroup_ == 0) {
        const float alt = broom_.pos().z - terrain_.heightAt(broom_.pos().x, broom_.pos().y);
        if (broom_.horizontalSpeed() > 16.0f || alt > 12.0f) sel.broomFlight = true;
    }
    if (openingStagePending_) sel.openingStory = true;
    return selectBgmTrack(sel);
}

void GameSession::updateBgm(float dt)
{
    const bool freeze = paused_ || titleMenu_ || storyActive_ || dialogueOpen_ || diaryOpen_ ||
                        cinematic_.active() || endingSummary_ || deathSequenceActive_ || fade_.active() ||
                        wheel_.open();
    const float sdt = freeze ? 0.0f : dt;
    bool bossNow = false;
    if (boss_.configured()) {
        const BossPhase ph = boss_.phase();
        bossNow = ph != BossPhase::Dormant && ph != BossPhase::Defeated && ph != BossPhase::Outro &&
                  ph != BossPhase::Done;
    }
    bool combatNow = false;
    const ActorRuntime& actors = combat_.actors();
    for (int i = 0; i < actors.count(); ++i) {
        if (!ai_.managed(i) || !actors.alive(i) || actors.dormant(i)) continue;
        const AiState st = ai_.state(i);
        if (st == AiState::Chase || st == AiState::Attack || st == AiState::Hurt) {
            combatNow = true;
            break;
        }
    }
    if (bossNow) bgmBossHold_ = 3.0f;
    else if (sdt > 0.0f) bgmBossHold_ = std::max(0.0f, bgmBossHold_ - sdt);
    if (combatNow) bgmCombatHold_ = 4.0f;
    else if (sdt > 0.0f) bgmCombatHold_ = std::max(0.0f, bgmCombatHold_ - sdt);
    if (titleMenu_ || storyActive_ || endingSummary_) {
        bgmBossHold_ = 0.0f;
        bgmCombatHold_ = 0.0f;
    }
    const BgmTrack next = desiredBgmTrack();
    if (next != bgmTrack_) {
        bgmTrack_ = next;
        audio_.playBgm(next, 1.2f);
    }
    float duck = 1.0f;
    if (paused_ || deathSequenceActive_) duck = 0.32f;
    else if (dialogueOpen_ || diaryOpen_ || cinematic_.active() || wheel_.open()) duck = 0.65f;
    else if (storyActive_ || endingSummary_) duck = 0.85f;
    audio_.setBgmDuck(duck);
}

bool GameSession::wheelCanOpen() const
{
    WheelOpenContext ctx;
    ctx.alive = !combat_.snapshot().player.dead;
    ctx.paused = paused_;
    ctx.fade = fade_.active();
    ctx.cinematic = cinematic_.active();
    ctx.diary = diaryOpen_;
    ctx.dialogue = dialogueOpen_;
    ctx.title = titleMenu_;
    ctx.story = storyActive_;
    ctx.castPhase = static_cast<int>(combat_.snapshot().player.castPhase);
    ctx.gesturePending = combat_.magicGesturePending();
    return canOpenWheel(ctx);
}

void GameSession::applyWheelResult(WheelRuntime::Result res)
{
    switch (res) {
    case WheelRuntime::Result::CommittedWind:
        combat_.selectElement(Element::Wind);
        audio_.play(Sfx::UiConfirm, 0.8f);
        showToast(texts_.get("toast.element_wind"), 1.2f, 0);
        break;
    case WheelRuntime::Result::CommittedWater:
        combat_.selectElement(Element::Water);
        audio_.play(Sfx::UiConfirm, 0.8f);
        showToast(texts_.get("toast.element_water"), 1.2f, 0);
        break;
    case WheelRuntime::Result::CommittedFire:
        combat_.selectElement(Element::Fire);
        audio_.play(Sfx::UiConfirm, 0.8f);
        showToast(texts_.get("toast.element_fire"), 1.2f, 0);
        break;
    case WheelRuntime::Result::Cancelled:
        audio_.play(Sfx::UiCancel, 0.7f);
        break;
    default:
        break;
    }
}

bool GameSession::debugWheelOpen()
{
    return wheel_.tryOpen(wheelCanOpen());
}

int GameSession::debugWheelInput(int slot, bool tabHeld)
{
    WheelRuntime::Input wi;
    wi.slot1 = slot == 1;
    wi.slot2 = slot == 2;
    wi.slot3 = slot == 3;
    wi.slot4 = slot == 4;
    wi.tabHeld = tabHeld;
    wi.toggleClose = (slot == 0 && !tabHeld);   // C4：模拟再按 Tab 关闭
    const WheelRuntime::Result res = wheel_.tick(wi);
    switch (res) {
    case WheelRuntime::Result::CommittedWind: applyWheelResult(res); return 1;
    case WheelRuntime::Result::CommittedWater: applyWheelResult(res); return 2;
    case WheelRuntime::Result::CommittedFire: applyWheelResult(res); return 3;
    case WheelRuntime::Result::Cancelled: applyWheelResult(res); return 4;
    case WheelRuntime::Result::Open: return 0;
    default: return -1;
    }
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
    // 屏幕震动：在相机 yaw / pitch 上叠加衰减抖动（HUD 投影用同一偏移）。
    const glm::vec2 sh = vfx_.shakeAngles();
    target = camTarget_;
    yaw = camYaw_ + sh.x;
    pitch = camPitch_ + sh.y;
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

void GameSession::drawHud()
{
    if (titleMenu_) {
        HudSnapshot snap;
        snap.titleMenu = true;
        snap.titleText = texts_.get("ui.menu_title");
        snap.titleSubtitle = texts_.get("ui.menu_subtitle");
        snap.titleCanContinue = hasSaveFile_;
        snap.titleNewLabel = texts_.get("ui.menu_new");
        snap.titleContinueLabel = texts_.get("ui.menu_continue");
        snap.titleNoSave = texts_.get("ui.menu_nosave");
        snap.titleHint = texts_.get("ui.menu_hint");
        snap.fadeAlpha = fade_.alpha();
        game::drawHud(snap);
        if (snap.menuNew) pendingTitleAction_ = 1;
        else if (snap.menuContinue) pendingTitleAction_ = 2;
        if (newGameConfirmOpen_) {
            const ImVec2 ds = ImGui::GetIO().DisplaySize;
            ImDrawList* dl = ImGui::GetBackgroundDrawList();
            if (dl) dl->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(4, 6, 12, 170));
            ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowBgAlpha(0.97f);
            ImGui::Begin("##newgame_confirm", nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextUnformatted("开始新旅程？");
            ImGui::TextUnformatted("开始新旅程会覆盖当前进度存档（原档备份为 .bak，设置会保留）。\n确定开始吗？");
            if (ImGui::Button("取消（默认）", ImVec2(160, 34))) pendingNewGameConfirmChoice_ = 1;
            ImGui::SameLine();
            if (ImGui::Button("确认覆盖", ImVec2(160, 34))) pendingNewGameConfirmChoice_ = 2;
            ImGui::End();
        }
        return;
    }
    const PlayerCombatState& pcs = combat_.snapshot().player;
    HudSnapshot snap;
    snap.hpHalf = pcs.hpHalf;
    snap.maxHpHalf = pcs.maxHpHalf;
    // G8：心之碎片槽与底部机制进度
    snap.heartShards = shards_.shards;
    snap.heartShardSlots = 4;
    snap.mechanicProgress = mechanicProgressText(snap.mechanicProgressFrac);
    snap.hurtFlash = pcs.hurtFlash;
    snap.element = pcs.element;
    snap.hasOrb[0] = hasOrb("wind");
    snap.hasOrb[1] = hasOrb("water");
    snap.hasOrb[2] = hasOrb("fire");
    snap.cooldown = pcs.cooldown;
    snap.cooldownTotal = pcs.cooldownTotal;
    snap.castPhase = static_cast<int>(pcs.castPhase);
    snap.chargeTime = pcs.chargeTime;
    // 体验优化：三元素独立右键场 CD、闪避 CD、场蓄力条、手记模态
    for (int k = 0; k < 3; ++k)
        snap.chargedCooldownFrac[k] = combat_.chargedCooldownRatio(static_cast<Element>(k));
    snap.dodgeCooldownFrac = combat_.dodgeCooldownRatio();
    if (fieldCharge_.phase() != FieldChargePhase::Idle) {
        snap.castPhase = 1;
        snap.chargeTime = fieldCharge_.heldTime();
        snap.chargeThreshold = fieldCfg_.elements[static_cast<int>(pcs.element)].chargeTime;
    }
    snap.handbookModal = handbook_.open;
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
    snap.cinematic = cinematic_.active();
    if (snap.cinematic) {
        const CinematicFrame cf = cinematic_.frame();
        snap.subtitle = cf.subtitle;
        snap.letterbox = cf.letterbox;
        snap.prompt.clear();
        snap.sequenceProgress.clear();
    }
    if (storyActive_ && !storyLineKeys_.empty()) {
        const int li = std::clamp(storyLine_, 0, static_cast<int>(storyLineKeys_.size()) - 1);
        snap.subtitle = texts_.get(storyLineKeys_[static_cast<size_t>(li)]);
        snap.letterbox = true;
        snap.storyMode = true;
        snap.prompt.clear();
        snap.sequenceProgress.clear();
        snap.dialogueOpen = false;
    }
    if (dialogueOpen_) {
        if (const DialogueDef* dlg = texts_.findDialogue(dialogueId_)) {
            snap.dialogueOpen = true;
            snap.dialogueSpeaker = texts_.get(dlg->speakerKey);
            snap.dialogueText = texts_.get(dlg->textKey);
            if (dialogueReplyOption_ >= 0 &&
                dialogueReplyOption_ < static_cast<int>(dlg->options.size())) {
                snap.dialogueReply = texts_.get(dlg->options[static_cast<size_t>(dialogueReplyOption_)].replyKey);
            } else {
                for (const DialogueOptionDef& o : dlg->options)
                    snap.dialogueOptions.push_back(texts_.get(o.textKey));
            }
        }
    }
    snap.objective = objectiveText();
    snap.wheelOpen = wheel_.open();
    snap.showCrosshair = !cinematic_.active() && !storyActive_ && !dialogueOpen_ && !diaryOpen_ &&
                         !paused_ && fade_.alpha() < 0.5f && !deathSequenceActive_ && !endingSummary_;
    // D5 死亡演出 / D6 终章摘要 / C7 设置显示
    snap.deathScreen = deathSequenceActive_;
    if (deathSequenceActive_) {
        snap.deathTitle = texts_.has("ui.death_title") ? texts_.get("ui.death_title") : std::string("你倒下了");
        snap.deathText = deathToast_;
    }
    if (endingSummary_) {
        snap.endingSummary = true;
        snap.endingTitle = texts_.has("ui.ending_title") ? texts_.get("ui.ending_title") : std::string("终章");
        const int totalSec = static_cast<int>(playTime_);
        const int mins = totalSec / 60;
        const int secs = totalSec % 60;
        const int diaryTotal = diaryTotalCount();
        char ebuf[256];
        std::snprintf(ebuf, sizeof(ebuf),
                      "用时 %d:%02d · 倒下 %d 次 · 日记 %d/%d · 元素融合 %d/2 · 牵星线见闻 %d/3",
                      mins, secs, deathCount_, static_cast<int>(save_.diaries.size()), diaryTotal,
                      fusionCount(), tk_.solvedSocketCount());
        snap.endingStats = ebuf;
        snap.endingReturnLabel = texts_.has("ui.ending_return") ? texts_.get("ui.ending_return")
                                                               : std::string("返回标题");
        snap.endingStayLabel = texts_.has("ui.ending_stay") ? texts_.get("ui.ending_stay")
                                                            : std::string("留下来继续看看");
    }
    snap.fovDeg = fovDeg_;
    snap.invertY = invertY_;
    // ---- A4 罗盘 / A6 NPC 可见标记（仅正常游玩、世界场景已绑定）----
    const bool hudWorldOk = scene_ != nullptr && !cinematic_.active() && !storyActive_ && !dialogueOpen_ &&
                            !diaryOpen_ && !paused_ && fade_.alpha() < 0.5f && !titleMenu_ && !wheel_.open();
    if (hudWorldOk) {
        const glm::vec3 pp = player_.state().pos;
        if (activeSceneGroup_ == 0) {
            snap.compassVisible = compassEnabled_;   // G8：右上指南针可在暂停菜单关闭
            if (const SceneDef* outDef = world_.outdoor()) {
                for (const DoorDef& door : outDef->doors) {
                    const Anchor* a = scene_->findAnchor(0, door.anchor);
                    if (!a) continue;
                    const std::string suffix = doorCompassSuffix(door.id);
                    const std::string labelKey = "ui.compass." + suffix;
                    const std::string label = texts_.has(labelKey) ? texts_.get(labelKey) : door.id;
                    bool show = false;
                    bool primary = false;
                    Element markerEl = Element::Wind;
                    if (!door.requiresOrb.empty()) {
                        const int bi = door.requiresOrb == "wind" ? 0 : (door.requiresOrb == "water" ? 1 : 2);
                        markerEl = static_cast<Element>(bi);
                        if (hasOrb(door.requiresOrb) && !clean_[bi]) {
                            show = true;
                            primary = true;
                        }
                    } else {
                        const std::string orb = orbForFortressScene(door.toScene);
                        if (orb == "wind") markerEl = Element::Wind;
                        else if (orb == "water") markerEl = Element::Water;
                        else if (orb == "fire") markerEl = Element::Fire;
                        if (!orb.empty() && !hasOrb(orb)) {
                            show = true;
                            primary = true;
                        }
                    }
                    if (!show) continue;
                    const float dx = a->world.x - pp.x;
                    const float dy = a->world.y - pp.y;
                    HudCompassMarker m;
                    m.bearingDeg = compassBearingDeg(camYaw_, glm::vec2(pp.x, pp.y),
                                                     glm::vec2(a->world.x, a->world.y));
                    m.distance = std::sqrt(dx * dx + dy * dy);
                    m.color = elementHudColor(markerEl);
                    m.label = label;
                    m.primary = primary;
                    snap.compassMarkers.push_back(std::move(m));
                }
            }
        }
        // A6：4 个村庄 NPC（dialogueKey 交互点）30m 内显示名牌 + 地面光圈。
        const ImVec2 dsIo = ImGui::GetIO().DisplaySize;
        const glm::vec2 ds(dsIo.x, dsIo.y);
        const glm::mat4 vp = hudViewProj(ds);
        for (const ActiveInteraction& ai : sceneInteractions_) {
            if (!ai.def || ai.def->dialogueKey.empty()) continue;
            const float dist = glm::length(horizontal2(pp, ai.pos));
            if (dist > 30.0f) continue;
            glm::vec2 headScr(0.0f), feetScr(0.0f);
            float depth = 0.0f, fdepth = 0.0f;
            if (!projectWorldToScreen(vp, ai.pos + glm::vec3(0.0f, 0.0f, 1.9f), ds, headScr, depth))
                continue;
            if (!projectWorldToScreen(vp, ai.pos + glm::vec3(0.0f, 0.0f, 0.08f), ds, feetScr, fdepth))
                feetScr = headScr;
            HudWorldMarker m;
            m.screenPos = headScr;
            m.feetPos = feetScr;
            const DialogueDef* dlg = texts_.findDialogue(ai.def->dialogueKey);
            m.label = dlg ? texts_.get(dlg->speakerKey) : std::string("村民");
            m.distance = dist;
            m.visible = true;
            snap.worldMarkers.push_back(std::move(m));
        }
    }
    if (diaryOpen_ && !diaryKey_.empty()) {
        snap.diaryTitle = texts_.get("ui.diary_title");
        snap.diaryText = texts_.get(diaryKey_);
    }
    // 序列谜题进度（当前场景首个未解 sequence）。
    for (const PuzzleDef& p : puzzleData_.puzzles()) {
        if (p.scene != activeScene_ || p.type != "sequence") continue;
        if (puzzles_.isSolved(p.id)) continue;
        const std::string labelKey = p.progressLabelKey.empty() ? std::string("ui.bell_gate")
                                                               : p.progressLabelKey;
        snap.sequenceProgress = texts_.get(labelKey) + " " +
                                std::to_string(puzzles_.sequenceIndex(p.id)) + " / " +
                                std::to_string(p.steps.size());
        break;
    }
    snap.pos = player_.state().pos;
    snap.speed = player_.state().speed;
    snap.grounded = player_.state().grounded;

    // ---- PT-07 / 战斗手感：调试面板默认隐藏、屏幕闪光、飘字与血条 ----
    snap.showDebugHud = debugHudVisible_;
    snap.flashAlpha = vfx_.flashStrength();
    snap.flashColor = vfx_.flashColor();
    snap.showControlsHint = controlsHintEnabled_;
    snap.puzzleHintEnabled = puzzleHintEnabled_;
    snap.controlsHintEnabled = controlsHintEnabled_;
    snap.compassEnabled = compassEnabled_;
    snap.invincible = invincible_;
    snap.gamepadConnected = padConnected_;
    snap.controlsHintAlpha = playTime_ < 26.0f ? 1.0f : std::clamp((34.0f - playTime_) / 8.0f, 0.0f, 1.0f);
    snap.mouseSensitivity = settings_.sensitivity;
    snap.masterVolume = settings_.masterVolume;
    snap.musicVolume = settings_.musicVolume;
    snap.sfxVolume = settings_.sfxVolume;
    snap.ambienceVolume = settings_.ambienceVolume;
    snap.quality = settings_.quality;
    snap.fullscreen = settings_.fullscreen;
    snap.disableShake = settings_.disableShake;
    snap.disableFlashCam = settings_.disableFlashAndCamMotion;
    snap.showFps = settings_.showFps;
    if (paused_) {
        const int secs = static_cast<int>(playTime_);
        char tbuf[48];
        std::snprintf(tbuf, sizeof(tbuf), "已探索 %d:%02d", secs / 60, secs % 60);
        snap.pauseInfo = snap.sceneName + " · " + tbuf;
    }

    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    if (ds.x > 1.0f && ds.y > 1.0f && !paused_ && !cinematic_.active()) {
        const glm::mat4 vp = hudViewProj(glm::vec2(ds.x, ds.y));
        auto project = [&](const glm::vec3& w, glm::vec2& out) -> bool {
            const glm::vec4 clip = vp * glm::vec4(w, 1.0f);
            if (clip.w <= 0.05f) return false;
            const glm::vec3 ndc = glm::vec3(clip) / clip.w;
            if (ndc.x < -1.25f || ndc.x > 1.25f || ndc.y < -1.25f || ndc.y > 1.25f || ndc.z < -1.0f ||
                ndc.z > 1.0f)
                return false;
            out.x = (ndc.x * 0.5f + 0.5f) * ds.x;
            out.y = (1.0f - (ndc.y * 0.5f + 0.5f)) * ds.y;
            return true;
        };

        // 伤害 / 状态飘字（VfxSystem 世界坐标 → 屏幕坐标）
        for (const VfxFloatText& t : vfx_.floatTexts()) {
            glm::vec2 sp;
            if (!project(t.worldPos, sp)) continue;
            HudFloatText ft;
            ft.pos = sp;
            ft.text = t.text;
            ft.color = t.color;
            ft.alpha = std::clamp(t.life / std::max(0.05f, t.maxLife * 0.35f), 0.0f, 1.0f);
            const float k = std::clamp(t.life / std::max(0.01f, t.maxLife), 0.0f, 1.0f);
            ft.scale = t.scale * (0.9f + 0.35f * k);
            ft.big = t.big;
            snap.floatTexts.push_back(std::move(ft));
        }

        // G8：Q 锁定目标屏幕标记
        if (lockActive()) {
            glm::vec2 lsp;
            if (project(lockTargetPos_, lsp)) {
                snap.lockVisible = true;
                snap.lockScreen = lsp;
                snap.lockDistance = glm::length(lockTargetPos_ - (player_.state().pos + glm::vec3(0.0f, 0.0f, 1.15f)));
                const SceneActorDef* sad = world_.findActor(lockTargetId_);
                snap.lockName = sad && !sad->display.empty() ? sad->display : texts_.get("ui.lock.target");
            }
        }

        // 敌人头顶血条（跳过 Boss —— 由顶部 Boss 血条统一显示）
        const ActorRuntime& actors = combat_.actors();
        const glm::vec3 pp = player_.state().pos;
        for (int i = 0; i < actors.count(); ++i) {
            if (!actors.alive(i) || actors.dormant(i)) continue;
            const ActorSpawn& sp = actors.spawn(i);
            if (boss_.configured() && boss_.managesActor(sp.id)) continue;
            const float dist = glm::distance(sp.pos, pp);
            if (dist > 22.0f) continue;
            glm::vec2 hpPos;
            if (!project(sp.pos + glm::vec3(0.0f, 0.0f, 2.05f), hpPos)) continue;
            const EnemyDef* edef = actors.def(i);
            if (!edef) continue;
            HudEnemyBar bar;
            bar.pos = hpPos;
            if (def) {
                for (const SceneActorDef& ad : def->actors)
                    if (ad.id == sp.id) { bar.name = ad.display; break; }
            }
            bar.hitsMode = edef->hitsMode;
            bar.hitsCur = std::max(actors.sameHitsTaken(i), actors.otherHitsTaken(i));
            bar.hitsMax = std::max(edef->sameElementHits, edef->otherElementHits);
            bar.frac = edef->hp > 0.0f ? std::clamp(actors.hp(i) / edef->hp, 0.0f, 1.0f) : 0.0f;
            bar.staggered = actors.staggered(i);
            bar.wet = actors.wet(i);
            bar.burning = actors.burning(i);
            bar.alpha = std::clamp((22.0f - dist) / 6.0f, 0.0f, 1.0f);
            snap.enemyBars.push_back(std::move(bar));
        }

        // Boss / 队长顶部血条 + 阶段提示
        if (boss_.configured() && boss_.phase() != BossPhase::Dormant &&
            boss_.phase() != BossPhase::Defeated && boss_.phase() != BossPhase::Outro &&
            boss_.phase() != BossPhase::Done) {
            const int idx = boss_.actorIndex();
            if (idx >= 0 && idx < actors.count() && actors.alive(idx) && !actors.dormant(idx)) {
                HudBossBar bb;
                bb.visible = true;
                if (def) {
                    for (const SceneActorDef& ad : def->actors)
                        if (ad.id == boss_.actorId()) { bb.name = ad.display; break; }
                }
                if (bb.name.empty()) bb.name = boss_.actorId();
                bb.frac = boss_.hpFraction(combat_);
                bb.staggered = actors.staggered(idx);
                bb.wet = actors.wet(idx);
                bb.burning = actors.burning(idx);
                if (boss_.guardian()) {
                    if (boss_.windowOpen()) {
                        bb.phaseText = "破绽 · 全力输出！";
                    } else if (boss_.enraged()) {
                        bb.phaseText = "狂怒 · 击败它！";
                        bb.shieldPhase = true;
                    } else {
                        int remaining = 0;
                        for (int r = 0; r < boss_.shieldCount(); ++r)
                            if (!boss_.rootHidden(r)) ++remaining;
                        const std::string& tt = boss_.def().templateType;
                        const char* verb = tt == "millstone" ? "用强化风吹断根须"
                                         : tt == "sludge"    ? "用强化水冲刷泥壳"
                                                             : "用强化火点亮灯座";
                        bb.phaseText = std::string("护盾 · ") + verb + "（剩余 " +
                                       std::to_string(remaining) + "）";
                        bb.shieldPhase = true;
                    }
                } else if (boss_.phase2()) {
                    bb.phaseText = "二阶段 · 攻势加剧！";
                }
                snap.bossBar = std::move(bb);
            }
        }
    }

    game::drawHud(snap);

    // 暂停菜单交互结果（下一帧 update 统一处理）。
    if (snap.endingReturnTitle) pendingEndingTitle_ = true;
    if (snap.endingStayRoam) stayInWorldAfterEnding();
    if (snap.pauseResume) pendingPauseAction_ = 1;
    else if (snap.pauseRespawn) pendingPauseAction_ = 2;
    else if (snap.pauseQuit) pendingPauseAction_ = 3;
    else if (snap.pauseTitle) pendingPauseAction_ = 4;
    // §12.4：设置回写（全局 settings.json 0.4s 防抖）。
    bool changed = false;
    auto takeF = [&](float v, float& dst, float eps = 1.0e-3f) {
        if (std::fabs(v - dst) > eps) { dst = v; changed = true; }
    };
    takeF(snap.mouseSensitivity, settings_.sensitivity, 1.0e-4f);
    takeF(snap.masterVolume, settings_.masterVolume);
    takeF(snap.musicVolume, settings_.musicVolume);
    takeF(snap.sfxVolume, settings_.sfxVolume);
    takeF(snap.ambienceVolume, settings_.ambienceVolume);
    takeF(snap.fovDeg, settings_.fovDeg, 1.0e-2f);
    if (snap.invertY != settings_.invertY) { settings_.invertY = snap.invertY; changed = true; }
    if (snap.fullscreen != settings_.fullscreen) { settings_.fullscreen = snap.fullscreen; changed = true; }
    if (snap.quality != settings_.quality) { settings_.quality = std::clamp(snap.quality, 0, 2); changed = true; }
    if (snap.disableShake != settings_.disableShake) { settings_.disableShake = snap.disableShake; changed = true; }
    if (snap.disableFlashCam != settings_.disableFlashAndCamMotion) { settings_.disableFlashAndCamMotion = snap.disableFlashCam; changed = true; }
    if (snap.showFps != settings_.showFps) { settings_.showFps = snap.showFps; changed = true; }
    if (snap.puzzleHintEnabled != settings_.puzzleHints) {
        settings_.puzzleHints = snap.puzzleHintEnabled;
        const char* key = settings_.puzzleHints ? "toast.puzzle_hint_on" : "toast.puzzle_hint_off";
        showToast(texts_.has(key) ? texts_.get(key) : std::string(settings_.puzzleHints ? "谜题提示（H）已开启" : "谜题提示（H）已关闭"), 2.0f, 1);
        changed = true;
    }
    if (snap.controlsHintEnabled != settings_.showBottomHints) {
        settings_.showBottomHints = snap.controlsHintEnabled; changed = true;
    }
    if (snap.compassEnabled != settings_.showCompass) {
        settings_.showCompass = snap.compassEnabled;
        showToast(settings_.showCompass ? std::string("指南针已显示") : std::string("指南针已隐藏"), 1.6f, 1);
        changed = true;
    }
    if (changed) {
        applySettingsToRuntime();
        settingsDebounce_.markDirty(0.4f);
    }
    // 旅行手记窗口（在常规 HUD 后绘制，保持最上层）
    if (handbook_.open) drawHandbookWindow();
}

} // namespace game
