#include "game/session.h"

#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "scene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace game {

bool GameSession::init(const std::filesystem::path& terrainMetaPath, bool hasSpawn, float spawnX, float spawnY,
                       std::string& error)
{
    error.clear();
    if (!terrain_.load(terrainMetaPath, error)) return false;

    float sx = 0.0f, sy = 0.0f;
    if (hasSpawn) {
        sx = spawnX;
        sy = spawnY;
    } else if (const Landmark* village = terrain_.findLandmark("village")) {
        sx = village->x;
        sy = village->y;
    }
    const glm::vec3 spawn(sx, sy, terrain_.heightAt(sx, sy));
    if (!player_.init(terrain_, spawn, error)) return false;

    camTarget_ = player_.state().pos + glm::vec3(0.0f, 0.0f, 1.35f);
    cameraInit_ = true;
    accumulator_ = 0.0f;
    return true;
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
    const int kSamples = 16;
    for (int i = 1; i <= kSamples; ++i) {
        const float t = camDist_ * float(i) / float(kSamples);
        const glm::vec3 p = camTarget_ + dir * t;
        if (p.z < terrain_.heightAt(p.x, p.y) + 0.35f) {
            d = camDist_ * float(i - 1) / float(kSamples);
            break;
        }
    }
    camEffDist_ = std::clamp(d, 0.8f, camDist_);
}

void GameSession::update(GLFWwindow* window, SceneRenderer& renderer, SkinnedInstance& player, float dt)
{
    dt = std::clamp(dt, 0.0f, 0.1f);
    if (!window) return;

    if (firstUpdate_) {
        firstUpdate_ = false;
        setCursorCaptured(window, true);
    }

    // ---- pause toggle (Esc) ----
    const bool escDown = glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
    if (escDown && !prevEscape_) {
        paused_ = !paused_;
        setCursorCaptured(window, !paused_);
    }
    prevEscape_ = escDown;

    if (!paused_) {
        // ---- mouse look ----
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

        // ---- movement input (camera-relative) ----
        glm::vec2 move(0.0f, 0.0f);
        const glm::vec2 fwd(-std::cos(camYaw_), -std::sin(camYaw_));
        const glm::vec2 right(fwd.y, -fwd.x);
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) move += fwd;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) move -= fwd;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) move += right;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) move -= right;

        const bool spaceDown = glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
        if (spaceDown && !prevSpace_) pendingJump_ = true;
        prevSpace_ = spaceDown;

        // ---- fixed-step simulation (60 Hz) ----
        accumulator_ += dt;
        const float kStep = 1.0f / 60.0f;
        int steps = 0;
        while (accumulator_ >= kStep && steps < 6) {
            PlayerInput in;
            in.move = move;
            in.jump = pendingJump_;
            pendingJump_ = false;
            player_.step(kStep, in);
            accumulator_ -= kStep;
            ++steps;
        }
        if (steps >= 6) accumulator_ = 0.0f;

        updateCamera(dt);
    } else {
        prevSpace_ = (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS);
    }

    // ---- character rendering state ----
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
    renderer.updateSkinned(player, paused_ ? 0.0f : dt);
    if (!paused_ && player.curClip >= 0 && player.curClip < static_cast<int>(player.clips.size()) && player.finished) {
        const float dur = player.clips[player.curClip].duration;
        player.curTime = dur > 1.0e-5f ? std::fmod(player.curTime, dur) : 0.0f;
        player.playing = true;
        player.finished = false;
        renderer.poseSkinned(player);
    }
}

void GameSession::syncCamera(glm::vec3& target, float& yaw, float& pitch, float& dist) const
{
    target = camTarget_;
    yaw = camYaw_;
    pitch = camPitch_;
    dist = camEffDist_;
}

void GameSession::drawHud() const
{
    const PlayerState& ps = player_.state();
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoNav;
    ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::Begin("##gamehud", nullptr, flags);
    ImGui::Text("三塔之村 · M1a 地形与角色控制");
    ImGui::Text("位置 (%.2f, %.2f, %.2f)  %s", static_cast<double>(ps.pos.x), static_cast<double>(ps.pos.y),
                static_cast<double>(ps.pos.z), ps.grounded ? "着地" : "空中");
    ImGui::Text("速度 %.1f m/s  坡度 %.1f°", static_cast<double>(ps.speed),
                static_cast<double>(terrain_.slopeDegAt(ps.pos.x, ps.pos.y)));
    ImGui::Separator();
    ImGui::Text("WASD 移动 / 空格 跳跃 / 鼠标 视角");
    ImGui::Text("滚轮 缩放 / Esc 暂停并释放鼠标");
    ImGui::End();

    if (paused_) {
        const ImVec2 ds = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowBgAlpha(0.75f);
        ImGui::Begin("##gamepaused", nullptr, flags);
        ImGui::Text("已暂停");
        ImGui::Text("Esc 继续 · 关闭窗口退出");
        ImGui::End();
    }
}

} // namespace game
