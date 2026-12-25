#include "game/input.h"

#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>

#include <cstddef>

namespace game {

namespace {

// 返回某 Action 对应的 GLFW 输入当前是否按下。window 非空由调用方保证。
bool readRaw(GLFWwindow* window, Action action)
{
    switch (action) {
    case Action::Jump:
        return glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS;
    case Action::Sprint:
        return glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
    case Action::Interact:
        return glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
    case Action::BasicMagic:
        return glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    case Action::ChargedMagic:
        return glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
    case Action::Wheel:
        return glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS;
    case Action::LockOn:
        return glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS;
    case Action::WheelSlot1:
        return glfwGetKey(window, GLFW_KEY_1) == GLFW_PRESS;
    case Action::WheelSlot2:
        return glfwGetKey(window, GLFW_KEY_2) == GLFW_PRESS;
    case Action::WheelSlot3:
        return glfwGetKey(window, GLFW_KEY_3) == GLFW_PRESS;
    case Action::WheelSlot4:
        return glfwGetKey(window, GLFW_KEY_4) == GLFW_PRESS;
    case Action::Pause:
        return glfwGetKey(window, GLFW_KEY_ESCAPE) == GLFW_PRESS;
    case Action::DebugOrbs:
        return glfwGetKey(window, GLFW_KEY_F2) == GLFW_PRESS;
    case Action::DebugHud:
        return glfwGetKey(window, GLFW_KEY_F3) == GLFW_PRESS;
    case Action::Help:
        return glfwGetKey(window, GLFW_KEY_H) == GLFW_PRESS;
    case Action::Count:
        break;
    }
    return false;
}

} // namespace

void InputState::update(const std::array<bool, kActionCount>& raw)
{
    for (std::size_t i = 0; i < kActionCount; ++i) {
        const bool now = raw[i];
        Button& b = buttons_[i];
        if (now && !prev_[i]) b.pressed = true;
        if (!now && prev_[i]) b.released = true;
        b.held = now;
        prev_[i] = now;
    }
}

void InputState::update(const std::array<bool, kActionCount>& raw, glm::vec2 moveAxis)
{
    update(raw);
    move_ = moveAxis;
}

void InputState::poll(GLFWwindow* window, bool gameplayEnabled, const PadMappedInput* pad)
{
    lookDelta_ = glm::vec2(0.0f);
    if (!window || !gameplayEnabled) {
        // 暂停/渐黑/UI 捕获期间清空状态，并让 prev 跟上实际按键，恢复时不会补发边沿。
        std::array<bool, kActionCount> nowRaw{};
        if (window) {
            for (std::size_t i = 0; i < kActionCount; ++i)
                nowRaw[i] = readRaw(window, static_cast<Action>(i));
            if (pad) applyGamepadToRaw(nowRaw, *pad);
        }
        for (std::size_t i = 0; i < kActionCount; ++i) {
            buttons_[i] = Button{};
            prev_[i] = nowRaw[i];
        }
        move_ = glm::vec2(0.0f);
        return;
    }

    std::array<bool, kActionCount> raw{};
    for (std::size_t i = 0; i < kActionCount; ++i)
        raw[i] = readRaw(window, static_cast<Action>(i));
    if (pad) applyGamepadToRaw(raw, *pad);

    const float dx = (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS ? 1.0f : 0.0f) -
                     (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS ? 1.0f : 0.0f);
    const float dy = (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS ? 1.0f : 0.0f) -
                     (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS ? 1.0f : 0.0f);
    glm::vec2 axis(dx, dy);
    if (pad) {
        // 键盘方向键优先；无键盘输入时用左摇杆（已是死区重标定后的 -1..1）。
        if (std::fabs(axis.x) < 0.01f && std::fabs(axis.y) < 0.01f)
            axis = glm::vec2(pad->moveX, pad->moveY);
        lookDelta_ = glm::vec2(pad->lookDeltaX, pad->lookDeltaY);
    }
    update(raw, axis);
}

void InputState::consumeEdges()
{
    for (Button& b : buttons_) {
        b.pressed = false;
        b.released = false;
    }
}

} // namespace game
