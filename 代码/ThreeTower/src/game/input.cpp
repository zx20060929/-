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
        return glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS ||
               glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS;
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
        return false;   // P0-05：F3 不再双绑；调试信息开关放 F12 调试面板（仅 --debug）
    case Action::Help:
        return glfwGetKey(window, GLFW_KEY_H) == GLFW_PRESS;
    case Action::Dodge:
        return glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS;
    case Action::Broom:
        return glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS;
    case Action::Descend:
        return glfwGetKey(window, GLFW_KEY_C) == GLFW_PRESS;
    case Action::Telekinesis:
        return glfwGetKey(window, GLFW_KEY_G) == GLFW_PRESS;
    case Action::Journal:
        return glfwGetKey(window, GLFW_KEY_J) == GLFW_PRESS;
    case Action::Map:
        return glfwGetKey(window, GLFW_KEY_M) == GLFW_PRESS;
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
        // P0-08 模态输入清理：同步 prev 避免关菜单时补发边沿，同时只保留 UI 导航键的边沿
        // （Esc / E / 空格 / Tab / 1-4），彻底清掉施法/冲刺/锁定/调试等玩法按键的 held 与边沿。
        updateModal(nowRaw);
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

void InputState::updateModal(const std::array<bool, kActionCount>& raw)
{
    static const Action kUiActions[] = {Action::Pause, Action::Interact, Action::Jump,
                                        Action::Wheel, Action::WheelSlot1, Action::WheelSlot2,
                                        Action::WheelSlot3, Action::WheelSlot4};
    std::array<bool, kActionCount> isUi{};
    for (Action a : kUiActions) isUi[static_cast<std::size_t>(a)] = true;
    std::array<bool, kActionCount> prevRaw = prev_;
    for (std::size_t i = 0; i < kActionCount; ++i) {
        const bool now = raw[i];
        buttons_[i] = Button{};
        prev_[i] = now;
        if (!isUi[i]) continue;
        buttons_[i].held = now;
        if (now && !prevRaw[i]) buttons_[i].pressed = true;
        if (!now && prevRaw[i]) buttons_[i].released = true;
    }
    move_ = glm::vec2(0.0f);
    lookDelta_ = glm::vec2(0.0f);
}

void InputState::consumeEdges()
{
    for (Button& b : buttons_) {
        b.pressed = false;
        b.released = false;
    }
}

} // namespace game
