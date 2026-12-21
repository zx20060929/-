// Gameplay session (M1a + M1b + M1c rendering controls):
// - terrain + player controller (outdoor heightfield / indoor COL_* triangle ground)
// - scene framework: lazy indoor scene loading, 0.35s fade transitions, checkpoint autosave,
//   actor spawning per scene, indoor part poses / dynamic collision sync
// - per-node OVERLAY_* opacity / node tint + emissive / per-scene lighting preset (M1c)
// - third-person follow camera, Nexo animation, HUD + fade overlay.
// Keeps main.cpp free of gameplay logic; rendering goes through FrameState / SceneRenderer.
#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "game/collision.h"
#include "game/magic.h"
#include "game/player.h"
#include "game/save.h"
#include "game/terrain.h"
#include "game/world.h"
#include "scene.h"

struct GLFWwindow;

namespace game {

// Returns a camera distance strictly before a positive indoor ray hit.
float cameraDistanceBeforeHit(float hitT);

class GameSession {
public:
    // CPU-only init before GL: terrain, world data (scenes.json / parts.json), save file.
    bool init(const std::filesystem::path& assetRoot, const std::filesystem::path& savePath,
              bool startNew, bool hasSpawn, float spawnX, float spawnY, std::string& error);

    // Called after outdoor scene + character skinned model have been loaded.
    bool bind(Scene& scene, SceneRenderer& renderer, int charSkinIndex, std::string& error);

    // Called once per rendered frame (after glfwPollEvents and ImGui::NewFrame).
    void update(GLFWwindow* window, SceneRenderer& renderer, float dt);

    // Applies gameplay-driven FrameState fields (active scene group, part poses, indoor lights).
    void applyFrameState(FrameState& st) const;

    void drawHud() const;
    void syncCamera(glm::vec3& target, float& yaw, float& pitch, float& dist) const;

    bool paused() const { return paused_; }
    const std::string& activeScene() const { return activeScene_; }
    int activeSceneGroup() const { return activeSceneGroup_; }
    float fadeAlpha() const { return fade_.alpha(); }
    const glm::vec3& position() const { return player_.state().pos; }
    bool grounded() const { return player_.state().grounded; }
    const SaveData& save() const { return save_; }
    const std::string& saveNotice() const { return saveNotice_; }

    // Debug / self-test hooks.
    void debugSetPosition(glm::vec3 pos);
    OverlayState& overlays() { return overlays_; }
    const OverlayState& overlays() const { return overlays_; }
    // Per-item / per-actor tint + additive emissive (key: node name, asset id or actor skin id).
    void setNodeStyle(const std::string& key, glm::vec3 tint, glm::vec3 emissive);
    void clearNodeStyles();

private:
    bool ensureSceneLoaded(const std::string& sceneId, std::string& error);
    bool anchorPosition(const std::string& sceneId, const std::string& anchorName, glm::vec3& out) const;
    bool applySceneSwitch(const TransitionRequest& request, bool autosave, std::string& error);
    void spawnActorsForScene(const SceneDef& def);
    void collectPartPivots(int group);
    void refreshPartPoses();
    void updateActiveActors(float dt);
    void handleWorldTriggers();
    void beginTransition(const std::string& sceneId, const std::string& anchorName, glm::vec3 spawn,
                         float yaw, bool indoor);
    void triggerRespawn();

    void setCursorCaptured(GLFWwindow* window, bool captured);
    void updateCamera(float dt);
    // 提示条与通知：notice 带 6s 超时且成功写档即清空；toast 按优先级避免死亡提示被自动存档覆盖。
    void setSaveNotice(const std::string& text);
    void showToast(const std::string& text, float duration, int priority);

    Terrain terrain_;
    World world_;
    MagicData magicData_;
    PartStates parts_;
    PlayerController player_;
    CollisionWorld collision_;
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
    std::unordered_map<std::string, glm::vec3> partPivots_;
    std::vector<PartPose> partPoses_;
    OverlayState overlays_;
    std::vector<NodeTint> nodeTints_;

    FadeController fade_;
    float transitionCooldown_ = 0.0f;
    int hp_ = 5;

    bool paused_ = false;
    bool firstUpdate_ = true;
    bool cursorCaptured_ = false;
    bool prevEscape_ = false;
    bool prevSpace_ = false;
    bool pendingJump_ = false;
    bool skipMouse_ = true;
    bool cameraInit_ = false;
    float accumulator_ = 0.0f;

    float camYaw_ = -1.5707963f;   // camera south of player, looking north
    float camPitch_ = 0.28f;
    float camDist_ = 6.5f;
    float camEffDist_ = 6.5f;
    glm::vec3 camTarget_{0.0f, 0.0f, 11.35f};
};

} // namespace game
