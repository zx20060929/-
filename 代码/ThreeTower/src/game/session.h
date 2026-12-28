// Gameplay session (M1a + M1b + M1c rendering controls):
// - terrain + player controller (outdoor heightfield / indoor COL_* triangle ground)
// - scene framework: lazy indoor scene loading, 0.35s fade transitions, checkpoint autosave,
//   actor spawning per scene, indoor part poses / dynamic collision sync
// - per-node OVERLAY_* opacity / node tint + emissive / per-scene lighting preset (M1c)
// - third-person follow camera, Nexo animation, HUD + fade overlay.
// Keeps main.cpp free of gameplay logic; rendering goes through FrameState / SceneRenderer.
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>

#include "game/ai.h"
#include "game/audio.h"
#include "game/boss.h"
#include "game/cinematic.h"
#include "game/collision.h"
#include "game/combat.h"
#include "game/combat_data.h"
#include "game/corrupt_fog.h"
#include "game/environment.h"
#include "game/fire_grid.h"
#include "game/prop_anim.h"
#include "game/ring_wave.h"
#include "game/reaction_world.h"
#include "game/village_props.h"
#include "game/input.h"
#include "game/ignitable.h"
#include "game/lock_on.h"
#include "game/magic.h"
#include "game/player.h"
#include "game/player_anim.h"
#include "game/puzzle.h"
#include "game/puzzle_data.h"
#include "game/save.h"
#include "game/terrain.h"
#include "game/texts.h"
#include "game/village_data.h"
#include "game/vfx.h"
#include "game/world.h"

#include "game/field_magic.h"
#include "game/broom.h"
#include "game/telekinesis.h"
#include "game/settings.h"
#include "game/handbook.h"
#include "game/narrative_data.h"
#include "game/wheel.h"
#include "scene.h"
#include "game/camera_collision.h"

struct GLFWwindow;

struct ImFont;

namespace game {

// 相机查询集合：游戏碰撞 COL_* / 动态 COL_PART_* + 室内可见结构遮挡（室外 visual 为空）。
struct CameraProbe {
    const CollisionWorld* col = nullptr;
    const CameraCollision* visual = nullptr;
};
bool cameraProbeOverlapSphere(const CameraProbe& probe, const glm::vec3& center, float radius);
bool cameraProbeRaycastHit(const CameraProbe& probe, const glm::vec3& origin, const glm::vec3& dir,
                           float maxDist, RayHit& out);

// Returns a camera distance strictly before a positive indoor ray hit.
float cameraDistanceBeforeHit(float hitT);
// 越肩偏移探测：从头部沿右向做球体探测，返回不贴墙的最大偏移（保持 margin 余量）。
float cameraShoulderBeforeHit(const CollisionWorld& collision, const glm::vec3& head,
                              const glm::vec3& right, float baseShoulder, float margin);
float cameraShoulderBeforeHit(const CameraProbe& probe, const glm::vec3& head, const glm::vec3& right,
                              float baseShoulder, float margin);
// 相机球体扫掠：返回沿 dir 不碰墙的最大距离（origin 已重叠时返回 0）。
float cameraSphereDistance(const CollisionWorld& collision, const glm::vec3& origin,
                           const glm::vec3& dir, float maxDist, float radius);
float cameraSphereDistance(const CameraProbe& probe, const glm::vec3& origin, const glm::vec3& dir,
                           float maxDist, float radius);
// 沿射线寻找球体不重叠的最远点（允许起点本身与 margin 球重叠，例如角色贴墙时）。
float cameraSafeSphereDistance(const CameraProbe& probe, const glm::vec3& origin, const glm::vec3& dir,
                               float maxDist, float radius);

class PlaytestAgent;
struct PlaytestAgentImpl;

class GameSession {
public:
    friend class PlaytestAgent;
    friend struct PlaytestAgentImpl;
    // CPU-only init before GL: terrain, world data (scenes.json / parts.json), save file.
    bool init(const std::filesystem::path& assetRoot, const std::filesystem::path& savePath,
              bool startNew, bool hasSpawn, float spawnX, float spawnY, std::string& error);

    // Called after outdoor scene + character skinned model have been loaded.
    bool bind(Scene& scene, SceneRenderer& renderer, int charSkinIndex, std::string& error);

    // Called once per rendered frame (after glfwPollEvents and ImGui::NewFrame).
    void update(GLFWwindow* window, SceneRenderer& renderer, float dt);

    // Applies gameplay-driven FrameState fields (active scene group, part poses, indoor lights).
    void applyFrameState(FrameState& st) const;

    void drawHud();
    void syncCamera(glm::vec3& target, float& yaw, float& pitch, float& dist) const;
    // 暂停菜单「退出游戏」后由 main.cpp 轮询关闭窗口。
    bool quitRequested() const { return quitRequested_; }
    bool paused() const { return paused_; }
    // P2 审查修复：轮盘 / 叙事 / 对话 / 日记 / 暂停 / 主菜单期间冻结着色器世界时钟（草风摆 / 河水）。
    bool worldFrozenForRender() const;
    // 全局设置（暂停菜单可改；测试/外部读取用）。
    float mouseSensitivity() const { return mouseSensitivity_; }
    float fovDeg() const { return fovDeg_; }
    bool invertY() const { return invertY_; }
    bool debugHudVisible() const { return debugHudVisible_; }
    const AudioSystem& audio() const { return audio_; }
    // 自检：当前上下文应播放的配乐（纯逻辑，不依赖音频设备）。
    BgmTrack debugDesiredBgmTrack() const { return desiredBgmTrack(); }
    const std::string& activeScene() const { return activeScene_; }
    int activeSceneGroup() const { return activeSceneGroup_; }
    float fadeAlpha() const { return fade_.alpha(); }
    const glm::vec3& position() const { return player_.state().pos; }
    bool grounded() const { return player_.state().grounded; }
    const SaveData& save() const { return save_; }
    const std::string& saveNotice() const { return saveNotice_; }

    // Debug / self-test hooks.
    void debugSetPosition(glm::vec3 pos);
    // PT-04/PT-05 自检钩子：触发一次重生（走完整 triggerRespawn → 移动锁开启）并查询锁状态。
    void debugTriggerRespawn() { triggerRespawn(); }
    bool debugMoveLocked() const { return moveGate_.locked; }
    glm::vec2 debugFilterMove(glm::vec2 axis) { return moveGate_.filter(axis); }
    void debugAdvanceMoveGate(float dt) { moveGate_.tick(dt); }
    OverlayState& overlays() { return overlays_; }
    const OverlayState& overlays() const { return overlays_; }
    // Per-item / per-actor tint + additive emissive (key: node name, asset id or actor skin id).
    void setNodeStyle(const std::string& key, glm::vec3 tint, glm::vec3 emissive);
    void clearNodeStyle(const std::string& key);
    void clearNodeStyles();

    // ---- M2 progress / runtime hooks ----
    // 记录宝珠并立即原子写档（强化魔法解锁依赖 save_.orbs）。
    bool grantOrb(const std::string& orb);
    bool hasOrb(const std::string& orb) const;
    // 立即原子写档（成功清空 notice 并弹 toast）。
    bool saveNow(std::string& error);
    // F2 调试：获得风 / 水 / 火全部宝珠（M2 无宝珠发放流程，验收强化通道用）。
    void debugGrantAllOrbs();
    // 设置室内 PART_* 进度并同步渲染位姿与 COL_PART_* 碰撞（value 夹紧 [0,1]）。
    bool setPartValue(const std::string& node, float value);
    // 禁用 / 启用某个 COL_PART_* 部件的碰撞（藤蔓烧毁 / 门打开移除碰撞用）。
    bool setPartEnabled(const std::string& partName, bool enabled);
    int hpHalf() const { return hpHalf_; }
    int maxHpHalf() const { return maxHpHalf_; }
    // 外景建筑解放 / 堡垒污染 / 水位（游戏模式 FrameState 统一由 GameSession 驱动）。
    void setBuildingClean(int index, bool clean);
    void setFortressCorrupt(int index, bool corrupt);
    void setTideLevel(int level);
    // ---- M3 puzzle / interaction debug + selftest hooks ----
    void debugApplyPuzzleEffect(const PuzzleEffect& e, bool restore = false);
    void debugHandleReaction(const ReactionEvent& e);
    // G3 自检：无头推进环境与火蔓延 tick（不依赖 combat 通道状态）。
    void debugTickEnvironment(float dt, glm::vec3 castOrigin = glm::vec3(0.0f), glm::vec3 castDir = glm::vec3(1.0f, 0.0f, 0.0f)) {
        tickGameplayEnvironment(dt, castOrigin, castDir);
    }
    int debugBeaconFireBurning() const { return beaconFireGrid_.burningCount(); }
    int debugBeaconFuelCells() const {
        int n = 0;
        for (int y = 0; y < beaconFireGrid_.height(); ++y)
            for (int x = 0; x < beaconFireGrid_.width(); ++x)
                if (beaconFireGrid_.hasFuel(x, y)) ++n;
        return n;
    }
    bool debugBeaconTargetPresent(const std::string& id) const {
        for (const ReactionTarget& rt : combat_.targets()) if (rt.id == id) return true;
        return false;
    }
    void debugSetActiveScene(const std::string& sceneId);
    void debugRestoreActiveScene();
    bool debugPuzzleSolved(const std::string& id) const { return puzzles_.isSolved(id); }
    int debugSequenceIndex(const std::string& id) const { return puzzles_.sequenceIndex(id); }
    bool debugPartHidden(const std::string& node) const { return hiddenParts_.count(node) > 0; }
    bool overlayHidden(const std::string& node) const;
    float partValue(const std::string& node) const { return parts_.value(node); }
    glm::vec3 debugPlayerPosition() const { return player_.state().pos; }
    void debugPlacePlayerAt(glm::vec3 p) { player_.state().pos = p; player_.state().vel = glm::vec3(0.0f); }
    bool debugRunInteraction(const std::string& id);
    void debugMarkSolved(const std::string& id);
    void debugDefeatCaptain(const std::string& name);
    void debugReloadPuzzles();
    // 自检：强制执行谜题 → 部件/水位同步链（无头模式不走 update 固定 tick）。
    // sceneId 非空时临时按该场景同步（模拟玩家身处 S5），不改真实 activeScene_。
    void debugSyncPuzzles(const std::string& sceneId = {});
    // 当前潮闸堡水位（S5 水位谜题 drivesTide 计数；自检断言用）。
    int tideLevel() const { return tideLevel_; }
    // G5：副水道水位 B（0..4）与副吊桥角度（0=放下通行，65°=收起关闭；A==2 && B==3 可通行）。
    int sideTideLevel() const { return sideTideLevel_; }
    float sideBridgeAngleDeg() const { return s5SideBridgeAngleDeg_; }
    bool sideBridgePassable() const { return tideLevel_ == 2 && sideTideLevel_ == 3; }
    glm::vec3 s5DrainSouthPos() const { return envData_.s5DrainSouthPos; }
    bool debugBridgeCollisionEnabled() const { return collision_.isPartEnabled("PART_TideFortInt_Bridge"); }
    void debugForceTickSideWaterway(float dt) { tickSideWaterway(dt); }
    // G6 自检：注入一发 Boss 扩散环波（由 tickBossRingWaves 按站位 / 跳跃结算），并读取玩家半心。
    void debugSpawnBossRingWave(glm::vec3 center, float maxRadius, float speed, float damageHalf,
                                const std::string& element) {
        BossRingWaveEntry e;
        e.wave.center = center;
        e.wave.startRadius = 0.45f;
        e.wave.radius = 0.45f;
        e.wave.maxRadius = maxRadius > 1.0f ? maxRadius : 6.0f;
        e.wave.expandSpeed = speed > 0.0f ? speed : 5.0f;
        e.damageHalf = damageHalf;
        e.element = element == "fire" ? 1 : element == "wind" ? 2 : 0;
        bossRingWaves_.push_back(e);
    }
    int debugBossRingWaveCount() const { return static_cast<int>(bossRingWaves_.size()); }
    int debugPlayerHpHalf() const { return combat_.snapshot().player.hpHalf; }
    bool hasDiary(const std::string& key) const { return save_.diaries.count(key) > 0; }
    bool hasFlag(const std::string& flag) const { return save_.flags.count(flag) > 0; }
    bool diaryOpen() const { return diaryOpen_; }
    // ---- G8：Q 锁定与手柄 ----
    bool lockActive() const { return !lockTargetId_.empty(); }
    const std::string& lockTargetId() const { return lockTargetId_; }
    glm::vec3 lockTargetPos() const { return lockTargetPos_; }
    bool gamepadConnected() const { return padConnected_; }
    std::string debugMechanicProgress(float& frac) const { return mechanicProgressText(frac); }
    void debugShowPuzzleHint() { showPuzzleHint(); }
    void debugTickPuzzleHint(float dt) { tickPuzzleHint(dt); }
    int debugHintGlowCount() const { return static_cast<int>(hintGlowParts_.size()); }
    void debugSetPuzzleHintEnabled(bool on) { puzzleHintEnabled_ = on; }
    const std::string& debugLastToast() const { return saveToastText_; }
    // 自检：按当前玩家位置与朝向选出的可锁定敌人数量 / 选中 id。
    int debugLockCandidateCount() const;
    bool debugLockNearest();
    void debugClearLock() { lockTargetId_.clear(); }
    // G8：因果光线（环境提示层）与指南针开关的自检 / Agent 钩子。
    int debugCausalLinkCount() const { return static_cast<int>(causalLinks_.size()); }
    float debugCausalRunFx() const { return causalRunFx_; }
    void debugRebuildCausalLinks() { rebuildCausalLinks(); }
    // 无头自检：注入部件枢轴（正常由 collectPartPivots 从 Scene 采集）。
    void debugSetPartPivot(const std::string& node, const glm::vec3& pivot) { partPivots_[node] = pivot; }
    void debugSetCompassEnabled(bool on) { compassEnabled_ = on; }
    bool compassEnabled() const { return compassEnabled_; }

    // ---- G9 昼夜 / 天气 / 污染色阶 / 热扭曲 自检与 Agent 钩子 ----
    void debugSetHours(float hours) { dayNight_.setHours(hours); }
    float debugHours() const { return dayNight_.hours(); }
    float debugNightFactor() const { return dayNight_.nightFactor(); }
    void debugSetWeather(const std::string& name, bool lockManual = true) {
        bool ok = false;
        const WeatherKind k = WeatherState::kindFromName(name, &ok);
        if (ok) weather_.setKind(k, -1.0f, lockManual);
    }
    void debugWeatherAuto() { weather_.setAutoMode(); }
    bool debugRaining() const { return weather_.rainWet(); }
    std::string debugWeatherName() const { return weather_.kindName(); }
    float debugPollutionLevel(int index) const { return pollution_.level(index); }
    float debugPollutionGrade() const { return pollutionGrade_; }
    int debugHeatPointCount() const { return heatPointCount_; }
    void debugSyncWeatherNow() { tickDayNightWeather(0.0f); }

    // ---- G10 调试工具（F1 无敌 / F3 传送菜单 / F4 可视化 / F5 重载 / F12 面板）自检与 Agent 钩子 ----
    struct TeleportEntry {
        std::string label;
        std::string scene;
        std::string anchor;
    };
    void toggleInvincible() { invincible_ = !invincible_; combat_.setInvincible(invincible_); }
    bool invincible() const { return invincible_; }
    std::vector<TeleportEntry> teleportEntries() const;
    bool debugTeleportTo(const std::string& sceneId, const std::string& anchorName);
    void toggleTeleportMenu();
    bool teleportMenuOpen() const { return teleportMenuOpen_; }
    // P0-05 / P0-10：正式 --game 与 --no-debug 默认关闭全部作弊与调试热键；--debug 显式开启。
    void setDebugEnabled(bool on) { debugEnabled_ = on; if (!on && teleportMenuOpen_) { teleportMenuOpen_ = false; } }
    bool debugEnabled() const { return debugEnabled_; }
    void debugSetDebugHud(bool v) { debugHudVisible_ = v; }
    void setNoDebugStrict(bool on) { noDebugStrict_ = on; if (on) setDebugEnabled(false); }
    bool noDebugStrict() const { return noDebugStrict_; }
    void setGamepadEnabled(bool on) { gamepadEnabled_ = on; }
    bool gamepadEnabled() const { return gamepadEnabled_; }
    // P0-07 H 提示结果分类（自检 / Agent 断言用）：puzzle | orb | interaction | boss | global
    const std::string& debugLastHintCategory() const { return lastHintCategory_; }
    glm::vec3 debugLastHintPos() const { return lastHintTargetPos_; }
    // P0-08 新游戏覆盖存档二次确认弹窗（未确认不改旧档字节）。
    bool newGameConfirmOpen() const { return newGameConfirmOpen_; }
    void confirmNewGameOverwrite(bool accept);
    void requestNewGameFromMenu();
    void toggleLockOnCycle() { cycleLockOn(); }
    void cycleLockOn();
    void toggleDebugViz() { debugViz_ = !debugViz_; }
    bool debugViz() const { return debugViz_; }
    // F5：事务式重载（environment.json + texts.json；先读临时对象校验，失败不改现状）。
    bool reloadDataTransaction(std::string& error);
    void debugToast(const std::string& text) { showToast(text, 2.4f, 1); }
    // F12：调试面板读数与实时调数值
    std::string debugStatusSummary() const;
    void debugSetMoveSpeed(float v) { player_.config().moveSpeed = std::clamp(v, 1.0f, 12.0f); }
    float debugMoveSpeed() const { return player_.config().moveSpeed; }
    int debugHpHalf() const { return hpHalf_; }
    int debugMaxHpHalf() const { return maxHpHalf_; }
    void debugSetCamera(float yaw, float pitch, float dist) {
        camYaw_ = yaw;
        camPitch_ = pitch;
        camDist_ = dist;
        camEffDist_ = dist;
        focusTimer_ = 0.0f;
    }
    void debugUpdateCamera(float dt) { updateCamera(dt); }
    glm::vec3 debugCameraTarget() const { return camTarget_; }
    float debugCameraEffectiveDist() const { return camEffDist_; }
    glm::vec3 debugCameraDir() const {
        const float cp = std::cos(camPitch_);
        return glm::vec3(cp * std::cos(camYaw_), cp * std::sin(camYaw_), std::sin(camPitch_));
    }
    int debugCameraOccluderTriangles() const { return cameraCollision_.triangleCount(); }
    bool debugCameraEyeOverlapsVisual(float radius) const {
        if (cameraCollision_.empty()) return false;
        const glm::vec3 eye = camTarget_ + camEffDist_ * debugCameraDir();
        return cameraCollision_.overlapSphere(eye, radius);
    }

    // ---- G7 村庄收集 / 恢复自检与 Agent 钩子 ----
    bool villageReady() const { return villageReady_; }
    const VillageAssetData& villageData() const { return villageData_; }
    int chestCount() const { return static_cast<int>(chests_.all().size()); }
    bool isChestOpened(const std::string& id) const { return chests_.isOpened(id); }
    float chestLidAngleDeg(const std::string& id) const { return chests_.lidAngleDeg(id); }
    // 自检 / Agent：直接开启指定宝箱（含发放心之碎片与写档）；返回是否本次新开启。
    bool debugOpenChest(const std::string& id);
    int heartShardTotal() const { return shards_.total(); }
    int heartShardRemain() const { return shards_.shards; }
    int bonusHearts() const { return shards_.bonusHearts; }
    // 当前玩家身边的宝箱 id（无则空）；E 开箱判定与提示共用。
    const std::string& nearbyChestId() const { return nearChestId_; }
    float terraceRise() const { return terraceRise_; }
    float debugChestLift(const std::string& id) const { return chestLift(id); }
    bool nodeVisible(const std::string& node) const { return hiddenParts_.count(node) == 0; }
    // 节点归属的渲染 assetId（独立道具包节点为 "GP:..."，场景原生节点为场景 id）。
    std::string assetIdForNode(const std::string& node) const;
    int villageNpcCount() const { return static_cast<int>(npcs_.size()); }
    bool villageNpcActive(const std::string& id) const;
    bool villageNpcSmiling(const std::string& id) const;
    bool villageNpcMoving(const std::string& id) const;
    glm::vec3 villageNpcFoot(const std::string& id) const;
    void debugTickVillage(float dt) { tickVillage(dt); }
    // 蒙皮村民（VRoid）当前应播放的 clip（wave / talk_loop / walk_loop / idleClip），无 GL 依赖。
    std::string debugNpcDesiredClip(const std::string& id) const;
    void debugTriggerNpcTalk(const std::string& id, float seconds);
    int debugSheepCount() const { return static_cast<int>(villageData_.sheep.size()); }
    // 自检：某节点本帧是否下发了部件位姿（宝箱盖 / 梯田水面 / 村民关节）。
    bool debugHasPartPose(const std::string& node) const {
        for (const PartPose& p : partPoses_)
            if (p.node == node) return true;
        return false;
    }
    // ---- M3 建筑解放 debug / selftest hooks ----
    bool buildingClean(int index) const {
        return index >= 0 && index < kBuildings ? clean_[index] : false;
    }
    // D4：宝珠已取得（封印已破，SEAL 点亮）但守护者尚未击败（建筑未解放）。
    bool buildingSealBroken(int index) const {
        return index >= 0 && index < kBuildings ? sealBroken_[index] : false;
    }
    float windmillAngle() const { return angleWindmill_; }
    // ---- M3 cinematic debug / selftest hooks ----
    bool cinematicActive() const { return cinematic_.active(); }
    const std::string& cinematicId() const { return cinematic_.id(); }
    void debugStartCinematic(const std::string& id) { startCinematic(id); }
    const CombatData& combatData() const { return combatData_; }
    const MagicData& magicData() const { return magicData_; }
    const TextData& texts() const { return texts_; }
    const PuzzleData& puzzleData() const { return puzzleData_; }
    // ---- M6 主菜单 / 叙事 / 对话 debug 与自检入口 ----
    bool titleMenuActive() const { return titleMenu_; }
    bool hasSaveFile() const { return hasSaveFile_; }
    void debugMenuNewGame();
    void debugMenuContinue();
    bool storyActive() const { return storyActive_; }
    const std::string& storyName() const { return storyName_; }
    int storyLineIndex() const { return storyLine_; }
    int storyLineCount() const { return static_cast<int>(storyLineKeys_.size()); }
    void debugAdvanceStory(float dt) { advanceStory(dt); }
    void debugSkipStory();
    bool dialogueOpen() const { return dialogueOpen_; }
    const std::string& dialogueId() const { return dialogueId_; }
    int dialogueReplyOption() const { return dialogueReplyOption_; }
    void debugOpenDialogue(const std::string& id) { openDialogue(id); }
    bool debugChooseDialogueOption(int idx) { return chooseDialogueOption(idx); }
    void debugCloseDialogue() { closeDialogue(); }
    void debugUpdateEndingTrigger() { updateEndingTrigger(); }
    void debugSetFlag(const std::string& flag) {
        save_.flags.insert(flag);
        std::string werr;
        saveNow(werr);
        applyOrbCleanState();
    }
    std::string objectiveText() const;
    // G8：底部机制进度（护盾冲刷 / S5 双水位 / 当前场景未解 progress 谜题百分比）；frac<0 只画文字。
    std::string mechanicProgressText(float& frac) const;
    bool controlsHintEnabled() const { return controlsHintEnabled_; }
    void debugToggleControlsHint() { controlsHintEnabled_ = !controlsHintEnabled_; }
    // A5：情境提示自检钩子（首次 true，once 提示第二次 false）。
    bool debugShowHint(const std::string& id) { return showHintOnce(id); }
    // A4/A6：罗盘标签（door id → texts 后缀）。
    static std::string doorCompassSuffix(const std::string& doorId);
    // C4：数字键 1/2/3 直接切换元素（施法中则排队到施法结束；返回是否接受）。
    bool handleElementHotkey(int slot);
    bool debugHandleElementHotkey(int slot) { return handleElementHotkey(slot); }
    // 鼠标滚轮循环切换元素：direction > 0 顺切，< 0 逆切（环回风→水→火→风）。
    bool cycleElement(int direction);
    bool debugCycleElement(int direction) { return cycleElement(direction); }
    // D2/D3：杂兵休眠判定（队长已击败）与检查点回血自检钩子。
    static bool minionDormantOnSceneLoad(const SceneDef& def, const SceneActorDef& actor,
                                         const SaveData& save, const CombatData& data);
    void debugSetHpHalf(int half);
    void debugHealToFull() { healToFull(); }
    // D3：检查点触发（回满 + 写档）自检入口；D2：headless 锚点覆盖（传送 / 入口测试）。
    bool debugTriggerCheckpoint(const std::string& cp) { return applyCheckpoint(cp); }
    void debugSetAnchorOverride(const std::string& sceneId, const std::string& anchor, const glm::vec3& world) {
        debugAnchors_[sceneId + "/" + anchor] = world;
    }
    // G7：无头也可解析锚点（清单校验时按 glb 扫描预置），供自检与自动化脚本核对道具高度。
    bool debugAnchorWorld(const std::string& sceneId, const std::string& anchor, glm::vec3& out) const {
        return anchorPosition(sceneId, anchor, out);
    }
    // C7：设置写入 + 持久化自检；D5/D6：死亡演出与终章摘要自检入口。
    void debugSetSettings(float sens, float vol, float fov, bool invert);
    void debugStartDeathSequence(const std::string& toast) { startDeathSequence(toast); }
    bool debugAdvanceDeathSequence(float dt);
    bool debugDeathSequenceActive() const { return deathSequenceActive_; }
    void debugSetPaused(bool p) { paused_ = p; }
    int debugDeathCount() const { return deathCount_; }
    bool debugEndingSummaryActive() const { return endingSummary_; }
    void debugEndingReturnToTitle() { pendingEndingTitle_ = true; }
    void debugProcessEndingReturn() { returnToTitleFromEnding(); }
    // D1：外景 actor 战斗元素（Shade 无场景元素时默认 wind，与视觉一致）。
    static std::string sceneActorElement(const SceneDef& def, const SceneActorDef& actor);
    // D1：外景 AI 阻挡判定（地形上坡 >42° 或外景 COL 墙体）。
    static bool outdoorAiBlocked(const Terrain& terrain, const CollisionWorld& collision,
                                 const glm::vec3& a, const glm::vec3& b);
    // ---- P6：元素反应瞬态 FOV / Bloom 调制（不永久覆盖用户设置）----
    float effectiveFovDeg() const;
    float bloomIntensityScale() const;
    void debugTriggerReactionPunch(float strength) { triggerReactionPunch(strength); }
    void debugAdvanceReactionModulation(float dt) { advanceReactionModulation(dt); }
    float debugReactionPunchEnvelope() const { return reactionPunchEnvelope(); }
    // ---- P2 元素轮盘 debug 与自检入口 ----
    bool debugWheelCanOpen() const { return wheelCanOpen(); }
    bool debugWheelOpen();
    // slot 1..4 = 数字键；0 = 仅 Tab 释放（tabHeld=false）；返回 WheelRuntime::Result 整数值。
    int debugWheelInput(int slot, bool tabHeld);
    bool debugWheelOpenState() const { return wheel_.open(); }
    int debugElementIndex() const { return static_cast<int>(combat_.snapshot().player.element); }


    // ================= 72h 体验优化公开接口（session_experience.cpp 实现） =================
    void setUiFonts(ImFont* body, ImFont* title) { bodyFont_ = body; titleFont_ = title; }
    unsigned int mapTextureId() const { return mapTexture_; }
    HandbookModel& handbookModel() { return handbook_; }
    bool handbookOpen() const { return handbook_.open; }
    void openHandbook(HandbookTab tab);
    void closeHandbook();
    void drawHandbookWindow();
    void toggleHandbookOrMap(HandbookTab tab);   // J/M 入口：再按同一键关闭对应模式

    int activeFieldCount() const { return static_cast<int>(fieldSys_.fields().size()); }
    const std::vector<ElementField>& activeFields() const { return fieldSys_.fields(); }
    const std::vector<SteamCloud>& steamClouds() const { return fieldSys_.steamClouds(); }
    float chargedCooldown(Element e) const { return combat_.chargedCooldownRemaining(e); }
    float fieldChargeRatio() const { return fieldCharge_.ratio(); }
    bool fieldChargeActive() const { return fieldCharge_.phase() != FieldChargePhase::Idle; }
    glm::vec3 debugFieldPreviewPos() const { return fieldPreviewCenter_; }
    bool debugFieldPreviewValid() const { return fieldPreviewValid_; }
    bool debugFieldPreviewHitsTarget() const { return fieldPreviewHasTarget_; }
    void debugSpawnField(Element el, const glm::vec3& center);

    BroomState broomState() const { return broom_.state(); }
    bool broomActive() const { return broom_.ridingOrTransitioning(); }
    bool broomRiding() const { return broom_.state() == BroomState::Riding; }
    glm::vec3 broomPos() const { return broom_.pos(); }
    float broomSpeed() const { return broom_.horizontalSpeed(); }

    bool telekinesisMode() const { return tk_.enabled(); }
    std::string tkHeldPropId() const { return tk_.heldPropId(); }
    const TelekinesisSystem& telekinesis() const { return tk_; }

    const GameSettings& settings() const { return settings_; }
    int fusionCount() const {
        return (save_.flags.count("codex:fusion_firenado") ? 1 : 0) +
               (save_.flags.count("codex:fusion_steam") ? 1 : 0);
    }
    std::vector<std::string> allDiaryKeys() const;
    int diaryTotalCount() const { return static_cast<int>(allDiaryKeys().size()); }
    glm::vec3 purifyPortalPosition() const { return libPortalPos_; }
    bool isPurifyPortalActive() const;
    bool openingDone() const { return openingDone_; }
    bool keepsakeScarf() const { return keepsakeScarf_; }

private:
    bool ensureSceneLoaded(const std::string& sceneId, std::string& error);
    bool anchorPosition(const std::string& sceneId, const std::string& anchorName, glm::vec3& out) const;
    bool applySceneSwitch(const TransitionRequest& request, bool autosave, std::string& error);
    // S2 水车磨坊：水井已解但玩家在一层重生/读档时，把停在二层的浮台降回一层登船位，避免软锁。
    void restoreWatermillLiftIfNeeded(const glm::vec3& spawnPos);
    void spawnActorsForScene(const SceneDef& def);
    void collectPartPivots(int group);
    void refreshPartPoses();
    void updateActiveActors(float dt);
    void applyCameraOcclusion();
    std::vector<std::pair<int, int>> cameraHiddenSkins_;   // (skinIndex, actorIndex) 被镜头遮挡临时隐藏的敌人
    // 构建当前场景的敌人 AI（杂兵 / 召唤预备 actor）。
    void syncAiScene(const SceneDef& def, const std::vector<ActorSpawn>& spawns);
    // 构建当前场景 Boss / 队长运行时配置。
    void syncBossScene(const SceneDef& def, const std::vector<ActorSpawn>& spawns);
    // 应用 Boss 事件（演出 / 破甲 / 存档 / 冲刺预警 VFX）。
    void applyBossEvents();
    // 当前场景 AI 查询（碰撞 / 地面；室内外自动选择）。
    AiQuery makeAiQuery() const;
    // M3 谜题效果应用（restore=true 时瞬间生效且不弹提示 / 演出）。
    void applyPuzzleEffects(bool restore);
    void applyPuzzleEffect(const PuzzleEffect& e, bool restore);
    // 部件摆动脉冲清零：先复位部件值再清表，避免部件卡在半途角度。
    void resetPartPulses();
    void advancePartTweens(float dt);
    // M5 场景可视化同步：S6 火盆点亮状态 / S3 谜题火焰与藤蔓 / AshGuard 灯座。
    void syncSceneVisualState();
    void syncCinderBraziers();
    void syncBeaconPuzzleVisuals();
    void syncAshGuardLamps();
    // 场景数据查询：由 targets/puzzles 数据解析部件 / 锚点，避免散落节点名魔数。
    const TargetDef* findTargetDef(const std::string& id) const;
    const TargetDef* findShieldTarget(int index) const;
    const PuzzleDef* findSceneSequencePuzzle() const;
    const PuzzleDef* findSceneProgressPuzzleByAction(const std::string& action) const;
    const PuzzleDef* findScenePuzzleByTarget(const std::string& targetId,
                                             const std::string& stepAction = {}) const;
    // 当前 S6/S3 可视化相关谜题状态摘要（未变时跳过全量同步）。
    std::size_t sceneVisualStateHash() const;
    // 进度谜题 linkedParts → 部件值联动（含反向齿轮）；counter 谜题（S5 水位浮桥）同样联动。
    void syncLinkedParts();
    // drivesTide 的 counter 谜题（S5 水位）：计数同步到 tideLevel_ / 存档，≥3 淹桥提示。
    void syncTideLevel();
    // G5：副水道吊桥角度平滑联动（A==2 && B==3 放下）、秘宝台抵达标记与导风口环境气流粒子。
    void tickSideWaterway(float dt);
    // 该部件是否由当前场景进度谜题的 linkedParts 驱动（M2 演示写入需让位）。
    bool isLinkedPart(const std::string& node) const;
    // M3 E 交互：可用性判定 / 执行 / 当前提示文本。
    bool interactionAvailable(const InteractionDef& in) const;
    bool runInteraction(const InteractionDef& in);
    void updateInteractionPrompt();
    // 宝珠→外景建筑解放态（风/水/火对应 clean[0..2]）。
    void applyOrbCleanState();
    // M3 演出：开始（解当前场景锚点）与结束（应用 endEffects）。
    void startCinematic(const std::string& id);
    void finishCinematic();
    // M6：主菜单 / 开场与终章叙事 / 村庄对话 / 目标与 H 提示开关。
    void startNewGameFromTitle();
    void resetProgressForNewGame();
    void closeTitleMenu();
    void beginStory(const std::string& name);
    void skipStory();
    void advanceStory(float dt);
    void enterEndingSummary();
    void updateEndingTrigger();
    // A5：情境提示（texts.json hints；once 只弹一次）。
    bool showHintOnce(const std::string& id);
    void showHint(const std::string& id, float duration = 4.0f);
    void flushHintQueue();
    void updateContextualHints();
    // 已彻底解放的建筑数（clean_[i] 且其守护者 defeatFlag 已写入）；目标与终章共用同一完成条件。
    int liberatedBuildingCount() const;
    void openDialogue(const std::string& id);
    bool chooseDialogueOption(int idx);
    void closeDialogue();
    // P2 元素轮盘
    bool wheelCanOpen() const;
    void applyWheelResult(WheelRuntime::Result res);
    // 按演出 id 直接应用其 endEffects（演出起不来时的兜底 / 重进场景时的幂等恢复）。
    void applyCinematicEndEffects(const std::string& id, bool restore);
    // 构建当前场景的战斗场景（ActorSpawn + targets.json 反应目标）并重置敌人动画。
    void syncCombatScene(const SceneDef& def);
    // 消费战斗事件：敌人受击/死亡动画、反应事件驱动部件 / 着色。
    void handleCombatEvents();
    // 配乐：根据标题 / 叙事 / Boss / 战斗 / 场景状态选择曲目并处理淡入淡出与压低。
    BgmTrack desiredBgmTrack() const;
    void updateBgm(float dt);
    // 反应事件分派（M2 幂等演示：风铃摆动 / 风轮转动 / 干草燃烧 / 火盆明灭）。
    void handleReactionEvent(const ReactionEvent& e);
    void handleWorldTriggers();
    void beginTransition(const std::string& sceneId, const std::string& anchorName, glm::vec3 spawn,
                         float yaw, bool indoor);
    // toastText 为空时用默认「倒下了 · 回到最近检查点」；落水等触发可传入专用文案。
    void triggerRespawn(const std::string& toastText = std::string());
    // D3：回满生命并同步战斗运行时 / 存档字段。
    void healToFull();
    // D3：检查点回满 + 存档（checkpointId 变化写档；同一检查点受伤后再踩也回满并写档）。
    bool applyCheckpoint(const std::string& cp);
    // D5：死亡演出（0.8s 渐红 + 文案 → triggerRespawn）。
    void startDeathSequence(const std::string& toastText);
    // D6：终章摘要返回标题。
    void returnToTitleFromEnding();

    void setCursorCaptured(GLFWwindow* window, bool captured);
    void updateCamera(float dt);
    // ---- VFX / 战斗手感辅助 ----
    // 施法起点（角色右手/法杖前方，保证第三人称视角能看到出手特效）。
    glm::vec3 castOrigin(const glm::vec3& aimDir) const;
    // 通道光束末端：视线方向与碰撞/地形求交（室内外自动选择）。
    glm::vec3 channelEndPoint(const glm::vec3& origin, const glm::vec3& dir, float range) const;
    // 阶段 D：强化通道的视觉焦点（角色前方 1.5–4.5m 贴地，仅用于绘制，不参与命中判定）。
    glm::vec3 channelFocusPoint(const glm::vec3& origin, const glm::vec3& end, const glm::vec3& dir) const;
    // HUD 投影矩阵（与 syncCamera 使用同一相机与震屏偏移）。
    glm::mat4 hudViewProj(const glm::vec2& displaySize) const;
    // 固定步长内检测施法 / 受击 / 翻滚 / 落地边沿，并消费弹体终结事件。
    void processCombatTransitions(const PlayerCombatState& pcs, const glm::vec3& aimDir, float step);
    void handleProjectileImpactEvents();
    // P3：环境可燃点事件表现与持续火焰/烟/点光。
    void handleIgnitableEvents();
    void updateIgnitablePresentation(float dt);
    // P6：状态表现（燃烧火苗/红脉冲、水湿水滴/高光）与反应 FOV/Bloom 调制。
    void updateStatusPresentation(float dt);
    void triggerReactionPunch(float strength);
    void advanceReactionModulation(float dt);
    float reactionPunchEnvelope() const;
    void resetCombatFeedbackState();
    // 提示条与通知：notice 带 6s 超时且成功写档即清空；toast 按优先级避免死亡提示被自动存档覆盖。
    void setSaveNotice(const std::string& text);
    void showToast(const std::string& text, float duration, int priority);

    // ---- Agent 测试模式（PlaytestAgent）：虚拟输入取代 GLFW 轮询；其余逻辑完全复用 update ----
    bool agentInputActive_ = false;
    std::array<bool, kActionCount> agentRaw_{};
    glm::vec2 agentMove_{0.0f, 0.0f};
    bool agentLook_ = false;
    float agentYaw_ = 0.0f;
    float agentPitch_ = 0.0f;
    std::string lastToastText_;
    float lastToastTime_ = 0.0f;

    Terrain terrain_;
    World world_;
    MagicData magicData_;
    IgnitableData ignitableData_;
    CombatData combatData_;
    TextData texts_;
    PuzzleData puzzleData_;
    PuzzleRuntime puzzles_;
    CombatRuntime combat_;
    // 阶段 B：主角分层动画（player_anim.json + PlayerAnimator；bind 后有效，无场景的 headless 测试为空）
    PlayerAnimConfig playerAnimCfg_;
    std::unique_ptr<PlayerAnimator> playerAnim_;
    bool landedPending_ = false;    // 固定步长内捕获的落地边沿（供每帧动画消费）
    bool prevPlayerDead_ = false;   // 死亡边沿（onDied）
    AiRuntime ai_;
    BossRuntime boss_;
    InputState input_;
    PartStates parts_;
    PlayerController player_;
    CollisionWorld collision_;
    CameraCollision cameraCollision_;   // 室内相机专用可见结构遮挡（BVH）
    SaveData save_;

    std::filesystem::path assetRoot_;
    std::filesystem::path exportDir_;
    std::filesystem::path savePathFs_;
    std::string saveNotice_;
    float saveNoticeTime_ = 0.0f;
    std::string saveToastText_;
    float saveToast_ = 0.0f;
    int saveToastPriority_ = 0;

    Scene* scene_ = nullptr;
    SceneRenderer* renderer_ = nullptr;
    int charSkin_ = -1;

    // initial location resolved from --spawn / save file
    std::string initialScene_ = "outdoor";
    std::string initialAnchor_;
    glm::vec3 initialSpawn_{0.0f, 0.0f, 10.0f};
    float initialYaw_ = 0.0f;
    bool initialIndoor_ = false;

    std::string activeScene_ = "outdoor";
    int activeSceneGroup_ = 0;
    std::string checkpointId_;
    std::unordered_map<std::string, bool> loadedScenes_;
    std::unordered_map<std::string, float> sceneLoadFailures_;   // sceneId -> 重试冷却秒数（防重复加载）
    std::unordered_map<std::string, int> actorSkins_;
    std::unordered_map<std::string, int> actorAnimMode_;          // actorId -> 0 idle / 1 hurt / 2 death
    struct PartPulse { float remaining = 0.0f; float duration = 0.0f; };
    std::unordered_map<std::string, PartPulse> partPulses_;       // 部件摆动脉冲（风铃 ring）
    std::unordered_map<std::string, float> actorHitFlash_;        // actorId -> 受击闪白剩余时间
    VfxSystem vfx_;                                               // 世界空间 VFX（粒子 / 光束 / 飘字 / 震屏 / 顿帧）
    AudioSystem audio_;                                           // 轻量音效 + 程序化配乐
    float bgmCombatHold_ = 0.0f;                                  // 战斗配乐保持时间（防止敌人短暂脱战导致频繁切歌）
    float bgmBossHold_ = 0.0f;                                    // Boss 配乐保持时间
    BgmTrack bgmTrack_ = BgmTrack::None;                          // 当前已下发曲目
    bool debugHudVisible_ = false;                                // F3 调试信息面板（PT-07 默认隐藏）
    bool quitRequested_ = false;
    int pendingPauseAction_ = 0;   // 1 继续 / 2 回到最近检查点 / 3 退出（drawHud 写入，update 处理）
    float mouseSensitivity_ = 1.0f;
    float fovDeg_ = 45.0f;         // C7：用户 FOV 设置（30..75）
    bool invertY_ = false;         // C7：反转 Y 轴
    float playTime_ = 0.0f;        // 运行时间（底部操作提示淡出用）
    bool deathSequenceActive_ = false;   // D5：死亡演出中
    float deathTimer_ = 0.0f;
    std::string deathToast_;             // 重生提示（含失败原因）
    int deathCount_ = 0;                 // D6：累计倒下次数
    bool endingSummary_ = false;         // D6：终章统计面板
    bool pendingEndingTitle_ = false;    // D6：点击返回标题
    float endingSummaryTime_ = 0.0f;     // D6：键盘确认宽限，避免跳过字幕的按键误触
    bool settingsDirty_ = false;         // C7：设置变更待写盘（0.4s debounce，避免拖滑块逐帧写档）
    float settingsSaveTimer_ = 0.0f;
    bool hitStopFrozen_ = false;   // 本帧因命中停顿冻结固定步长
    // 固定步长内边沿检测（触发 VFX / 音效）
    CastPhase prevCastPhase_ = CastPhase::Idle;
    bool prevWindingUp_ = false;       // 阶段 C：施法前摇上升沿（触发 cast_* 动作）
    int prevWindupTier_ = 0;
    float prevCooldown_ = 0.0f;
    int prevHpHalf_ = 10;
    bool prevGrounded_ = true;
    float fallSpeed_ = 0.0f;
    // P6：元素反应 FOV / Bloom 瞬态调制（固定步长推进；暂停/轮盘等冻结时不衰减）
    float reactionPunchTimer_ = 0.0f;
    float reactionPunchStrength_ = 0.0f;
    float reactionPunchCooldown_ = 0.0f;
    bool channelActive_ = false;
    glm::vec3 channelOrigin_{0.0f};
    glm::vec3 channelDir_{0.0f, 1.0f, 0.0f};
    glm::vec3 channelEnd_{0.0f};
    std::unordered_map<int, int> actorStatusMask_;   // actorIndex -> 已弹字的状态位掩码（1 硬直 / 2 湿 / 4 灼烧）
    std::unordered_map<int, float> gatedTextTime_;   // A2：护盾拦截飘字节流（simTime_，每 0.35s 最多一次）
    std::unordered_map<int, int> aiPrevState_;       // actorIndex -> 上一帧 AI 状态（攻击前摇预警用）
    struct ShadeVisual {
        std::string assetId;
        std::string variant;   // 目标变体节点名（Shade_Body / _Tide / _Cinder）
        std::string actorId;
    };
    std::vector<ShadeVisual> shadeVisuals_;                       // 当前场景 Shade 静态变体显隐
    std::vector<glm::vec3> cfgShieldPoints_;                      // 当前守护者护盾点世界坐标（applyFrameState 光点用）
    std::unordered_map<std::string, glm::vec3> partPivots_;
    std::vector<PartPose> partPoses_;
    std::unordered_set<std::string> hiddenParts_;   // M5 hidePart / showPart（烧毁藤蔓/干草绳等）

    // G2：环境 / 通用元素反应 / 场地状态区 / 黯蚀雾 / 序章练习场运行时（参数来自 environment.json）
    EnvironmentData envData_;
    ReactionWorld reactionWorld_;
    SurfaceZoneSystem surfaceZones_;
    struct BossRingWaveEntry {
        RingWave wave;
        float damageHalf = 2.0f;
        int element = 0;   // 0=水（治水官）1=火（守夜长）2=风（老磨盘拍地）
    };
    std::vector<BossRingWaveEntry> bossRingWaves_;
    int surfaceZoneCounter_ = 0;
    float bossRingVfxTimer_ = 0.0f;
    void tickBossRingWaves(float dt);
    WindField windField_;
    CorruptFogSystem corruptFog_;
    PracticeYard practiceYard_;
    bool envDataReady_ = false;
    float surfaceSpeedMul_ = 1.0f;
    float fogBasicToastCooldown_ = 0.0f;
    float thickSparkTimer_ = 0.0f;
    float practiceVisualTimer_ = 0.0f;
    float surfaceVisualTimer_ = 0.0f;
    bool practiceAllDoneToastShown_ = false;
    std::unordered_set<std::string> extinguishedBraziers_; // 被水浇灭的火盆覆盖显示（含已解序列火盆）
    std::unordered_map<std::string, glm::vec3> practiceTargetCenters_; // 练习目标 id -> 世界中心

    // G3：1m 网格火蔓延（S3 四层干草带→干草绳→远端火盆 + 室外草地样区）与藤蔓两步门控
    FireGrid beaconFireGrid_;
    FireGrid outdoorFireGrid_;
    bool beaconFireEverBurned_ = false;
    float beaconFireOutTimer_ = 0.0f;
    bool outdoorFireEverBurned_ = false;
    float outdoorFireOutTimer_ = 0.0f;
    float fireVisualTimer_ = 0.0f;
    float windGustStreamTimer_ = 0.0f;
    float vineToastCooldown_ = 0.0f;
    std::unordered_set<std::string> burnedVines_;                  // 当前已烧毁的藤蔓 targetId 缓存
    std::vector<glm::vec3> fireLightPositions_;                    // 当前燃烧簇点光（上限 3）

    // G7：独立卡通道具包（清单 village / s1 段）驱动的村庄恢复终态、宝箱收集与村民 NPC。
    VillageAssetData villageData_;
    bool villageReady_ = false;
    ChestCollection chests_;
    HeartShardWallet shards_;
    std::vector<VillageNpcActor> npcs_;
    std::unordered_map<std::string, NpcPosePivots> npcPivots_;
    std::unordered_map<std::string, int> npcSkins_;   // 蒙皮村民 actor id → Scene::skins 下标
    std::vector<int> sheepSkins_;                     // P4：蒙皮羊 → Scene::skins 下标（-1 = 未加载）
    // 节点名 → 渲染 assetId：同一 sceneGroup 内场景原生 glb 与独立道具包 glb 的节点混在一起，
    // ItemVisual 显隐必须按真实 assetId 下发（GP 包节点用 "GP:xxx"），否则隐藏无效。
    std::unordered_map<std::string, std::string> nodeAssetId_;
    std::string nearChestId_;
    // 清单宝箱 z 与高度图采样存在最多约 1m 偏差（山坡处），按地形逐只抬升，避免半埋进地里。
    std::unordered_map<std::string, float> chestLift_;
    // 同一组道具节点（台地底座 / 水面 / 秧苗）整体世界偏移：道具包顶点烘焙在世界坐标，
    // 坡地清单高度偏低时靠 ItemVisual::place 抬到当前地形面上。
    struct VillageLiftGroup {
        std::vector<std::string> nodes;
        glm::vec3 offset{0.0f};
    };
    std::vector<VillageLiftGroup> villageLifts_;
    float terraceRise_ = 0.0f;          // 梯田水面 0（旱）..1（满），随水车磨坊解放平滑上升
    float villageSmokeTimer_ = 0.0f;    // 堡垒污染烟柱 / 结局远烟的节奏计时
    float practiceWaterRiseMeters_ = 0.86f;  // 练习水桶水面可上升高度（清单未给时的实测默认）
    glm::vec3 practiceHubPos_{0.0f};    // 练习风车轮毂世界坐标（叶片绕此旋转）
    bool practiceHubOk_ = false;
    bool villageCleanPrev_[kBuildings] = {false, false, false};
    void loadVillageData();
    void syncVillageProgress(bool restore);
    void applyVillageRestorationState();
    void loadVillageNpcSkins();
    void updateVillageNpcSkins(float dt);
    void tickVillage(float dt);
    void applyVillagePoses();
    void updateChestProximity();
    float chestLift(const std::string& id) const {
        const auto it = chestLift_.find(id);
        return it != chestLift_.end() ? it->second : 0.0f;
    }
    void spawnVillageAmbientSmoke(float dt);
    glm::vec3 keeperTowerGoal() const;
    bool openChest(const std::string& id);
    void applyMaxHpBonus();
    void setNodeHidden(const std::string& node, bool hidden);

    void initGameplayEnvironment();
    void syncGameplayScene(const SceneDef& def);
    void tickGameplayEnvironment(float dt, const glm::vec3& castOrigin, const glm::vec3& castDir);
    void tickFireSpread(float dt, const glm::vec3& castOrigin, const glm::vec3& castDir, bool windStreamActive);
    void applyBurnedVineVisual(const EnvironmentData::VineTargetDef& vd, bool persist);
    void handleBeaconVineReaction(const EnvironmentData::VineTargetDef& vd, const ReactionEvent& e);
    const EnvironmentData::VineTargetDef* findBeaconVineDef(const std::string& id) const;
    void handlePracticeReaction(const ReactionEvent& e);

    // G4：S1/S2 去 E 自动联动（升降台状态机、轨道木箱连续滑动与目标跟随、右槽浮箱浮动、水车转动）
    ShaftLiftController s1LiftCtrl_;
    ShaftLiftController s2LiftCtrl_;
    float s1CrateValue_ = 0.0f;
    float s2CrateValue_ = 0.0f;
    bool s1LiftPowerDemoDone_ = false;
    void tickBuildingAutomation(float dt);
    void initBuildingAutomationForScene(const std::string& sceneId);
    OverlayState overlays_;
    std::vector<NodeTint> nodeTints_;

    // ---- G8：Q 锁定（相机与魔法自动朝向）与手柄输入合并 ----
    std::string lockTargetId_;
    glm::vec3 lockTargetPos_{0.0f};
    float lockCamTimer_ = 0.0f;      // 锁定后相机接管计时（玩家动鼠标即解除）
    bool padConnected_ = false;
    PadMappedInput padPrev_{};
    PadMappedInput padCur_{};
    bool sampleGamepad(PadRawState& out) const;
    void tickLockOn(float dt);
    // G8：H 主动谜题提示（一句话提示 + 相关机关发光 2.5s + 金色地面光圈）
    bool puzzleHintEnabled_ = true;
    std::unordered_set<std::string> npcHintShown_;   // G8 角色提示：每场景每名村民一次
    std::vector<std::string> hintGlowParts_;
    float hintGlowTimer_ = 0.0f;
    float hintCooldown_ = 0.0f;
    void showPuzzleHint();
    std::string lastHintCategory_{"none"};
    glm::vec3 lastHintTargetPos_{0.0f};
    void tickPuzzleHint(float dt);
    // G8：机关解开后的温和镜头注视（0.6s、5s 冷却、鼠标一动即让回），以及解放净化的 Bloom 增强
    glm::vec3 focusPoint_{0.0f};
    float focusTimer_ = 0.0f;
    float focusCooldown_ = 0.0f;
    float liberateFxTimer_ = 0.0f;
    void triggerCameraFocus(const glm::vec3& point);
    void tickCameraFocus(float dt);
    void clearLockOn() { lockTargetId_.clear(); lockTargetPos_ = glm::vec3(0.0f); }
    // 当前可锁定敌人（同场景、存活、胸口到玩家有 LOS）。
    std::vector<LockCandidate> lockCandidates() const;

    // G8：因果光线（环境提示层）—— 未解谜题的机关目标点到它所推动的部件之间常显低亮连线，
    // 沿束跑光指出因果方向；机关被触发（谜题推进 / 解开）时短暂增亮一次。
    struct CausalLink {
        glm::vec3 a{0.0f};       // 机关（反应目标 / 交互点）
        glm::vec3 b{0.0f};       // 该机关推动的部件（PART 枢轴）
        std::string puzzle;
    };
    std::vector<CausalLink> causalLinks_;
    float causalRunFx_ = 0.0f;   // 触发跑光剩余时间（0.8s）
    void rebuildCausalLinks();
    // G8：右上角简易指南针可开关（暂停菜单，随存档设置持久化）。
    bool compassEnabled_ = true;

    // ---- G9：昼夜循环 / 晴雨雾天气 / 污染色阶 / 热扭曲 ----
    DayNightClock dayNight_;
    WeatherState weather_;
    PollutionState pollution_;
    mutable SkyPalette skyPalette_;       // 本帧昼夜调色板（applyFrameState 写入）
    mutable float pollutionGrade_ = 0.0f; // 本帧污染色阶（0 洁净 → 1 重污染）
    mutable int heatPointCount_ = 0;      // 本帧热扭曲热源数（自检 / Agent 观测）
    void tickDayNightWeather(float dt);
    void syncPollutionInstant();
    float computePollutionGrade() const;

    // ---- G10：调试开关 ----
    bool invincible_ = false;       // F1（仅 debugEnabled_）
    bool debugEnabled_ = false;      // P0-05：默认正式游戏关闭作弊调试；--debug 或 --agent(未 --no-debug) 开启
    bool noDebugStrict_ = false;     // P0-10：--no-debug 硬开关（Agent debug 请求也拒绝）
    bool gamepadEnabled_ = false;    // P0-10：手柄默认不采样，--gamepad 显式开启
    GLFWwindow* gameWindow_ = nullptr;
    float suppressBasicTimer_ = 0.0f; // P0-08：重捕光标后 0.15s 屏蔽左键误发弹
    bool newGameConfirmOpen_ = false; // P0-08：标题新游戏覆盖二次确认
    int pendingNewGameConfirmChoice_ = 0; // drawHud 写入：1 取消 / 2 确认覆盖
    bool teleportMenuOpen_ = false; // F3（仅 debugEnabled_）
    bool debugViz_ = false;         // F4

    FadeController fade_;
    float transitionCooldown_ = 0.0f;
    MoveGate moveGate_;                 // PT-04/PT-05：切场景/重生后松开方向键才恢复移动
    std::string disarmDoorId_;          // PT-04：刚离开的门外景门锁存（离开触发圈后才重新可用）
    bool disarmExit_ = false;           // PT-04：刚进入室内的出口触发锁存（离开触发圈后才重新可用）
    float sealLockedToastCooldown_ = 0.0f;   // A1：未持有宝珠时的“封印未破”提示节流（每 2s 一次）
    int hpHalf_ = 10;
    int maxHpHalf_ = 10;

    // 游戏模式 FrameState 归属（不再取自查看器 ViewerState）。
    bool clean_[kBuildings] = {false, false, false};
    bool sealBroken_[kBuildings] = {false, false, false};   // D4：宝珠已取（封印已破）
    bool corrupt_[kFortresses] = {true, true, true};
    int tideLevel_ = 0;   // 潮闸堡水位 0..4（S5 水位谜题 drivesTide 计数同步；存档恢复）
    int sideTideLevel_ = 0;           // G5：副水道水位 B（0..4，save.tideLevelB）
    float s5SideBridgeAngleDeg_ = 65.0f;  // 副吊桥当前抬起角度（0=放下通行，65=关闭）
    bool s5SideBridgeLastOpen_ = false;
    float angleWindmill_ = 0.0f;
    float angleWatermill_ = 0.0f;
    float angleWatermillIndoor_ = 0.0f;   // S2 室内水轮 / 泵轮（数据化部件绕 X 持续转动）
    float angleVane_ = 0.0f;

    bool paused_ = false;
    bool firstUpdate_ = true;
    bool cursorCaptured_ = false;
    bool skipMouse_ = true;
    bool cameraInit_ = false;
    float accumulator_ = 0.0f;
    float simTime_ = 0.0f;   // 游戏模式累计时间（Shade 飘动等程序化表现）
    struct PartTween {
        float from = 0.0f;
        float to = 0.0f;
        float elapsed = 0.0f;
        float duration = 0.0f;
    };
    std::unordered_map<std::string, PartTween> partTweens_;   // 部件补间（开门等）
    std::unordered_set<std::string> pendingColDisable_;       // 补间结束后才禁用的碰撞（门完全升起）
    bool ashLampToastShown_[4] = {false, false, false, false}; // AshGuard 灯座已提示点亮（熄灭后复位）
    std::unordered_map<std::string, bool> reverseParts_;      // 反向旋转部件（齿轮交替）
    struct ActiveInteraction {
        const InteractionDef* def = nullptr;
        glm::vec3 pos{0.0f};
    };
    std::vector<ActiveInteraction> sceneInteractions_;   // 当前场景交互点（锚点已解析）
    std::string promptText_;                             // 当前 E 交互提示
    bool diaryOpen_ = false;                             // 日记纸张弹窗开关
    std::string diaryKey_;                               // 当前日记文本 key
    // ---- M6：主菜单 / 开场与终章叙事 / 村庄对话 ----
    bool titleMenu_ = false;                             // 标题主菜单（新游戏 / 继续）
    bool hasSaveFile_ = false;                           // 启动时存在有效存档（继续可用）
    int pendingTitleAction_ = 0;                         // drawHud 写入：1 新游戏 / 2 继续
    bool storyActive_ = false;                           // 开场 / 终章字幕叙事冻结世界
    std::string storyName_;
    std::vector<std::string> storyLineKeys_;
    int storyLine_ = 0;
    float storyLineTime_ = 0.0f;
    bool dialogueOpen_ = false;                          // 村庄 NPC 对话弹窗
    std::string dialogueId_;
    int dialogueReplyOption_ = -1;                       // -1 选选项；>=0 显示 reply
    bool controlsHintEnabled_ = true;                    // H 开关底部操作提示
    std::unordered_set<std::string> shownHints_;         // A5：已弹过的情境提示 id
    std::vector<std::string> hintQueue_;                 // A5：被高优先级 toast 占用时的提示排队
    std::unordered_map<std::string, glm::vec3> debugAnchors_;   // D2 自检：无 GL 场景时的锚点覆盖
    bool hasQueuedElement_ = false;                      // C4：施法中按下的数字键排队
    Element queuedElement_ = Element::Wind;
    float landSquashTimer_ = 0.0f;                       // C1：落地压缩剩余（0.12s）
    float deadTime_ = 0.0f;                              // C1：死亡演出已时长
    WheelRuntime wheel_;                                 // P2 Tab 元素轮盘（打开时冻结世界）
    CinematicRuntime cinematic_;                         // M3 演出时间线
    std::vector<PuzzleEffectDef> cinematicEndEffects_;   // 当前演出结束（或跳过后）效果

    float camYaw_ = -1.5707963f;   // camera south of player, looking north
    float camPitch_ = 0.22f;
    float camDist_ = 4.6f;   // 越肩近距离：角色与施法特效更突出
    float camEffDist_ = 6.5f;
    float camShoulder_ = 0.65f;   // 当前越肩偏移（狭窄室内贴墙时自动收窄）
    glm::vec3 camTarget_{0.0f, 0.0f, 11.35f};

    // ================= 体验优化私有成员与实现（session_experience.cpp） =================
    FieldMagicConfig fieldCfg_;
    FieldMagicSystem fieldSys_;
    FieldChargeController fieldCharge_;
    float fieldWorldInteractTimer_ = 0.0f;
    int lastSteamComboSeen_ = 0;
    size_t lastCloudCountSeen_ = 0;
    glm::vec3 fieldPreviewCenter_{0.0f};
    bool fieldPreviewValid_ = false;
    bool fieldPreviewHasTarget_ = false;
    float tkWheelDelta_ = 0.0f;
    float broomRmbHintCd_ = 0.0f;
    float broomBoundaryHintCd_ = 0.0f;
    float broomHighHintCd_ = 0.0f;

    BroomRuntime broom_;

    TelekinesisSystem tk_;
    std::vector<TkSocketDef> tkSocketDefs_;

    GameSettings settings_;
    SettingsDebounce settingsDebounce_;
    std::filesystem::path settingsPath_;
    ImFont* bodyFont_ = nullptr;
    ImFont* titleFont_ = nullptr;
    unsigned int mapTexture_ = 0;

    HandbookModel handbook_;
    NarrativeData narrativeData_;

    bool expPropsLoaded_ = false;
    bool hasBroomAsset_ = false, hasCrateAsset_ = false, hasBarrelAsset_ = false, hasExpPropAsset_ = false;
    int miyaSkin_ = -1;
    bool miyaVisible_ = false;
    glm::vec3 miyaFoot_{0.0f};
    float miyaYaw_ = 0.0f;
    std::string miyaClip_ = "idle_loop";

    bool openingStagePending_ = false;
    bool openingDone_ = false;
    glm::vec3 openingPlayerSpawn_{0.0f};
    float openingPlayerYaw_ = 0.0f;
    bool keepsakeScarf_ = false;
    bool endingStagePrepared_ = false;
    bool applyFinaleDoneThisRun_ = false;
    glm::vec3 stageMiyaFoot_{0.0f};
    float stageMiyaYaw_ = 0.0f;
    std::string stageMiyaClip_ = "idle_loop";
    bool stageShowFlatbread_ = false;
    glm::vec3 stageFlatbreadPos_{0.0f};
    bool stageShowFeast_ = false;
    float stageTime_ = 0.0f;

    glm::vec3 libPortalPos_{0.0f};
    std::string libPortalScene_;
    std::string pendingDisarmDoorId_;
    float npcVisitingTimer_[3] = {0.0f, 0.0f, 0.0f};
    std::string activeVisitingNpcId_;
    float npcVisitingTotal_[3] = {0.0f, 0.0f, 0.0f};
    float stepAccumDist_ = 0.0f;
    int stepVariantCursor_ = 0;
    float jumpSoundCooldown_ = 0.0f;
    float meteorWarnSeenClock_ = 0.0f;
    struct MeteorWarningVisual { glm::vec3 pos; float radius; float remaining; float total; };
    std::vector<MeteorWarningVisual> meteorWarnings_;

    void initExperienceSystems(const std::filesystem::path& dataDir);
    void loadExperienceSceneAssets();
    void applySettingsToRuntime();
    void tickSettingsPersistence(float dt);
    void tickFieldChargeAndFields(float dt, const glm::vec3& handOrigin, const glm::vec3& aimDir, const glm::vec3& camEye);
    glm::vec3 computeFieldLandingPoint(Element el, const glm::vec3& handOrigin, const glm::vec3& aimDir,
                                       const glm::vec3& camEye, bool& outInvalid, float& outRange);
    void releaseFieldAtAim(Element el, const glm::vec3& handOrigin, const glm::vec3& aimDir, const glm::vec3& camEye);
    void applyFieldTickOutput(const FieldTickResult& res);
    void applyFusionBursts(const std::vector<FieldTickResult::Burst>& bursts);
    void applyFusionCodex(bool firenado);
    void processFieldWorldInteractions(float dt);
    void tickEnemyProjectiles(float dt);
    void tickBroomRuntime(float dt, const glm::vec2& worldMove);
    void tickTelekinesisRuntime(float dt);
    glm::vec3 resolvePlayerAgainstTkCrates(glm::vec3 pos) const;
    void updateFieldPreview(const glm::vec3& handOrigin, const glm::vec3& aimDir, const glm::vec3& camEye);
    bool isPurifyPortalActiveAt(glm::vec3& outPos) const;
    bool tryUsePurifyPortal();
    void tickPurifyVisits(float dt);
    glm::vec3 activeInteractionPos(const InteractionDef& def, const glm::vec3& fallbackPos) const;
    std::string chooseNpcDialogueId(const std::string& baseDialogueKey) const;
    void handleDialogueClosedHooks();

    void startOpeningStaging();
    void finishOpeningStaging();
    void startEndingStaging();
    void finishEndingStage();
    void applyFinaleState();
    void stayInWorldAfterEnding();
    glm::vec3 narrativeAnchorWorld(const std::string& key) const;
    void updateNarrativeStageVisuals(float dt);

    void buildExperienceFrameVisuals(FrameState& st) const;
    void updateAudioExperience(float dt);
    void applyBroomAndDodgeAnim(SkinnedInstance& player);

};

} // namespace game
