// Gameplay session for M1a: third-person follow camera + player controller on the terrain.
// Keeps main.cpp free of gameplay logic; rendering still goes through FrameState / SceneRenderer.
#pragma once

#include <filesystem>
#include <string>

#include <glm/glm.hpp>

#include "game/player.h"
#include "game/terrain.h"

struct GLFWwindow;
struct SkinnedInstance;
class SceneRenderer;

namespace game {

class GameSession {
public:
    bool init(const std::filesystem::path& terrainMetaPath, bool hasSpawn, float spawnX, float spawnY,
              std::string& error);

    // Called once per rendered frame (after glfwPollEvents and ImGui::NewFrame).
    void update(GLFWwindow* window, SceneRenderer& renderer, SkinnedInstance& player, float dt);

    void drawHud() const;
    void syncCamera(glm::vec3& target, float& yaw, float& pitch, float& dist) const;

    bool paused() const { return paused_; }
    const glm::vec3& position() const { return player_.state().pos; }
    bool grounded() const { return player_.state().grounded; }

private:
    void setCursorCaptured(GLFWwindow* window, bool captured);
    void updateCamera(float dt);

    Terrain terrain_;
    PlayerController player_;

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
