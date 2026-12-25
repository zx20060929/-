// 手柄纯映射逻辑（GLFW 标准 gamepad 布局 GLFWgamepadstate 的纯数据副本，便于无硬件自检）：
// 左摇杆移动、右摇杆视角、A 跳跃、B 冲刺、X 互动、Y 提示、Start 暂停、LB/RB/十字切元素、
// RT 基础魔法、LT 蓄力强化、右摇杆按下(Q 等价)锁定。
#pragma once

#include <cmath>
#include <cstring>

namespace game {

// 轴与按钮数量与 GLFW GLFWgamepadstate 保持一致（axes: 6, buttons: 15）。
struct PadRawState {
    float axes[6] = {0.0f};        // 0 LX, 1 LY, 2 RX, 3 RY, 4 LT, 5 RT（GLFW 触发器 -1..1，-1 为松开）
    unsigned char buttons[15] = {0}; // 标准 GLFW 按钮：0 A,1 B,2 X,3 Y,4 LB,5 RB,6 BACK,7 START,8 GUIDE,9 L3,10 R3,11 UP,12 RIGHT,13 DOWN,14 LEFT

    static PadRawState fromStandardGlfw(const float* axes, int axisCount,
                                        const unsigned char* buttons, int buttonCount);
};

inline PadRawState PadRawState::fromStandardGlfw(const float* axes, int axisCount,
                                                 const unsigned char* buttons, int buttonCount)
{
    PadRawState s;
    s.axes[0] = s.axes[1] = s.axes[2] = s.axes[3] = 0.0f;
    s.axes[4] = s.axes[5] = -1.0f;
    for (int i = 0; i < 6 && i < axisCount; ++i) s.axes[i] = axes[i];
    for (int i = 0; i < 15 && i < buttonCount; ++i) s.buttons[i] = buttons[i] ? 1 : 0;
    return s;
}

struct PadMappedInput {
    float moveX = 0.0f;          // 右为正
    float moveY = 0.0f;          // 前为正（注意 GLFW 左摇杆上推 LY 为负，因此 moveY = -LY）
    float lookDeltaX = 0.0f;     // 本帧鼠标等效横向位移
    float lookDeltaY = 0.0f;
    // 按下保持态：
    bool jumpHeld = false, sprintHeld = false, interactHeld = false, helpHeld = false, pauseHeld = false;
    bool lockHeld = false, basicMagicHeld = false, chargedMagicHeld = false;
    bool cycleLeftHeld = false, cycleRightHeld = false;
    // 按下边沿（相对上一次 PadMappedInput 由 diff 计算）：
    bool jumpPressed = false, sprintPressed = false, interactPressed = false, helpPressed = false, pausePressed = false;
    bool lockPressed = false, basicMagicPressed = false, chargedMagicPressed = false;
    bool cycleLeftPressed = false, cycleRightPressed = false;
};

inline void applyDeadzone2D(float& x, float& y, float deadzone)
{
    const float len = std::sqrt(x * x + y * y);
    if (len < deadzone || !std::isfinite(len)) {
        x = 0.0f;
        y = 0.0f;
        return;
    }
    // 径向重标定：越过死区后从 0 平滑起算到 1，避免死区外突跳。
    const float scaled = std::min(1.0f, (len - deadzone) / (1.0f - deadzone));
    x = (x / len) * scaled;
    y = (y / len) * scaled;
}

inline float applyDeadzone1D(float v, float deadzone)
{
    if (!std::isfinite(v) || std::fabs(v) < deadzone) return 0.0f;
    return v;
}

inline PadMappedInput mapGamepadInput(const PadRawState& raw, float dt, float lookSensitivityPxPerSec = 520.0f)
{
    PadMappedInput out;
    float lx = raw.axes[0], ly = raw.axes[1];
    applyDeadzone2D(lx, ly, 0.18f);
    out.moveX = lx;
    out.moveY = -ly; // 左摇杆向上推（LY<0）= 向前移动

    float rx = raw.axes[2], ry = raw.axes[3];
    applyDeadzone2D(rx, ry, 0.15f);
    out.lookDeltaX = rx * lookSensitivityPxPerSec * dt;
    out.lookDeltaY = ry * lookSensitivityPxPerSec * dt;

    out.jumpHeld = raw.buttons[0] != 0;          // GLFW_GAMEPAD_BUTTON_A = 0
    out.sprintHeld = raw.buttons[1] != 0;        // B = 1（按住冲刺）
    out.interactHeld = raw.buttons[2] != 0;      // X = 2
    out.helpHeld = raw.buttons[3] != 0;          // Y = 3
    out.cycleLeftHeld = raw.buttons[4] != 0;     // LB = 4
    out.cycleRightHeld = raw.buttons[5] != 0;    // RB = 5
    out.pauseHeld = raw.buttons[7] != 0;         // START = 7
    out.lockHeld = raw.buttons[10] != 0;         // R3 = 10（右摇杆按下）
    out.lockHeld = out.lockHeld || (raw.buttons[9] != 0); // L3 也兼容触发锁定
    // D-pad Left(14) / Right(12) 亦可切元素
    out.cycleLeftHeld = out.cycleLeftHeld || (raw.buttons[14] != 0);
    out.cycleRightHeld = out.cycleRightHeld || (raw.buttons[12] != 0);
    // 触发器 GLFW 范围 -1(松开)..1(满按)，0.5 阈值
    out.chargedMagicHeld = (raw.axes[4] > 0.5f); // LT
    out.basicMagicHeld = (raw.axes[5] > 0.5f);   // RT
    return out;
}

// 由前后两帧 held 状态计算 pressed 边沿（调用方持有上一帧的 PadMappedInput）。
inline PadMappedInput withGamepadEdges(const PadMappedInput& cur, const PadMappedInput& prev)
{
    PadMappedInput out = cur;
    out.jumpPressed = cur.jumpHeld && !prev.jumpHeld;
    out.sprintPressed = cur.sprintHeld && !prev.sprintHeld;
    out.interactPressed = cur.interactHeld && !prev.interactHeld;
    out.helpPressed = cur.helpHeld && !prev.helpHeld;
    out.pausePressed = cur.pauseHeld && !prev.pauseHeld;
    out.lockPressed = cur.lockHeld && !prev.lockHeld;
    out.basicMagicPressed = cur.basicMagicHeld && !prev.basicMagicHeld;
    out.chargedMagicPressed = cur.chargedMagicHeld && !prev.chargedMagicHeld;
    out.cycleLeftPressed = cur.cycleLeftHeld && !prev.cycleLeftHeld;
    out.cycleRightPressed = cur.cycleRightHeld && !prev.cycleRightHeld;
    return out;
}

} // namespace game
