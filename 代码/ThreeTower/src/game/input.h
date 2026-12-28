#pragma once

#include <array>
#include <cmath>
#include <cstddef>

#include <glm/glm.hpp>

#include "game/gamepad_map.h"

struct GLFWwindow;

namespace game {

// PT-04 / PT-05：切场景（进入室内、返回外景）或重生后短暂锁住移动，直到玩家松开全部方向键。
// 否则按住同一个键会在相机/出生朝向重定向后被继续当作向前/向后，导致穿出出口平台或反复进出。
struct MoveGate {
    bool locked = false;
    float lockTimer = 0.0f;   // C5：自动放行宽限（s）
    // C5：锁存并给 0.25s 自动放行宽限（松开全部方向键仍立即解锁）。
    void lock(float autoRelease = 0.25f) { locked = true; lockTimer = autoRelease; }
    void tick(float dt)
    {
        if (locked && lockTimer > 0.0f) {
            lockTimer = std::max(0.0f, lockTimer - dt);
            if (lockTimer <= 0.0f) locked = false;
        }
    }
    // 返回本帧允许使用的移动轴；松开全部方向键（轴归零）的那一帧自动解锁。
    glm::vec2 filter(glm::vec2 axis)
    {
        if (!locked) return axis;
        if (std::fabs(axis.x) < 0.5f && std::fabs(axis.y) < 0.5f) {
            locked = false;
            return axis;
        }
        return glm::vec2(0.0f);
    }
};

enum class Action : unsigned char {
    Jump = 0,      // Space
    Sprint,        // Left Shift（按住冲刺）
    Interact,      // E
    BasicMagic,    // Mouse left button：基础魔法（按下/按住连发，共享短冷却）
    ChargedMagic,  // Mouse right button：按住蓄力 1.0s，松开在落点召唤脱手元素场（未满早松无 CD）
    Wheel,         // Tab（开关式元素轮盘：打开冻结世界，再按 Tab / 4 / Esc 取消）
    LockOn,        // Q / 鼠标中键：循环锁定候选，越过末项解锁
    WheelSlot1,    // 1
    WheelSlot2,    // 2
    WheelSlot3,    // 3
    WheelSlot4,    // 4
    Pause,         // Escape（Esc 分层栈逐层关闭）
    DebugOrbs,     // F2（仅 --debug 生效）
    DebugHud,      // 不绑物理键（保留枚举兼容旧自检；调试信息并入 F12 面板）
    Help,          // H（主动谜题提示 + 机关高亮）
    Dodge,         // 左 Ctrl：短无敌闪避（0.35s / 4.5m / 无敌 0.30s / CD 0.65s）
    Broom,         // F：外景唤出/落地收起骑帚
    Descend,       // C：骑帚下降（近地自动落地收帚）
    Telekinesis,   // G：开关牵星线模式
    Journal,       // J：打开/关闭旅行手记
    Map,           // M：直达旅行手记地图页
    Count
};

inline constexpr std::size_t kActionCount = static_cast<std::size_t>(Action::Count);

// 把手柄映射结果并入键盘鼠标的原始按下数组（LB/RB 切元素由会话按边沿单独处理）。
// 抽成纯函数便于无硬件自检。
inline void applyGamepadToRaw(std::array<bool, kActionCount>& raw, const PadMappedInput& pad)
{
    raw[static_cast<std::size_t>(Action::Jump)] = raw[static_cast<std::size_t>(Action::Jump)] || pad.jumpHeld;
    raw[static_cast<std::size_t>(Action::Sprint)] = raw[static_cast<std::size_t>(Action::Sprint)] || pad.sprintHeld;
    raw[static_cast<std::size_t>(Action::Interact)] = raw[static_cast<std::size_t>(Action::Interact)] || pad.interactHeld;
    raw[static_cast<std::size_t>(Action::Help)] = raw[static_cast<std::size_t>(Action::Help)] || pad.helpHeld;
    raw[static_cast<std::size_t>(Action::BasicMagic)] = raw[static_cast<std::size_t>(Action::BasicMagic)] || pad.basicMagicHeld;
    raw[static_cast<std::size_t>(Action::ChargedMagic)] = raw[static_cast<std::size_t>(Action::ChargedMagic)] || pad.chargedMagicHeld;
    raw[static_cast<std::size_t>(Action::LockOn)] = raw[static_cast<std::size_t>(Action::LockOn)] || pad.lockHeld;
    raw[static_cast<std::size_t>(Action::Pause)] = raw[static_cast<std::size_t>(Action::Pause)] || pad.pauseHeld;
}

struct Button {
    bool held = false;
    bool pressed = false;    // 边沿：从松开到按下，直到 consumeEdges() 才清除
    bool released = false;   // 边沿：从按下到松开，直到 consumeEdges() 才清除
};

// 每帧采样一次 GLFW 输入。边沿（pressed/released）会锁存到下一次 consumeEdges() 为止，
// 因此高刷新率下"本帧没跑固定步长 tick"也不会丢失一次点击。
class InputState {
public:
    // 读 GLFW 实际按键状态。gameplayEnabled=false（暂停/渐黑/UI 捕获）时清空 held 与边沿，
    // 并把内部 prev 同步为当前实际状态，避免恢复游戏时误触发边沿。
    // pad 非空时把已映射的手柄输入并入同一帧（键盘优先，手柄补充；右摇杆作为等效鼠标位移）。
    void poll(GLFWwindow* window, bool gameplayEnabled, const PadMappedInput* pad = nullptr);

    // 供 --game-selftest 与 poll 共用的纯逻辑入口：raw[i] 为各 Action 当前是否按下。
    // 不接触 GLFW，可 headless 测试。
    void update(const std::array<bool, kActionCount>& raw);
    // Agent 测试模式：同时注入相机相对移动轴（x = D-A，y = W-S，未归一化）。
    void update(const std::array<bool, kActionCount>& raw, glm::vec2 moveAxis);
    // P0-08 模态更新（纯函数可 headless 自检）：彻底清掉玩法按键的 held/pressed/released，
    // 仅保留 UI 导航键（Esc/E/空格/Tab/1-4）的 held 与新边沿，同时同步 prev 防止关菜单时补发边沿。
    void updateModal(const std::array<bool, kActionCount>& raw);

    // 清除 pressed/released 边沿（held 保留）。固定步长循环里第一个 tick 消费完边沿后调用。
    void consumeEdges();

    const Button& button(Action a) const { return buttons_[static_cast<std::size_t>(a)]; }
    bool held(Action a) const { return button(a).held; }
    bool pressed(Action a) const { return button(a).pressed; }
    bool released(Action a) const { return button(a).released; }

    // 相机相对移动轴：x = D - A（右），y = W - S（前）。未归一化。
    glm::vec2 moveAxis() const { return move_; }
    // 手柄右摇杆等效的「鼠标像素位移」（键盘鼠标路径始终为 0）。
    glm::vec2 lookDelta() const { return lookDelta_; }

private:
    std::array<Button, kActionCount> buttons_{};
    std::array<bool, kActionCount> prev_{};
    glm::vec2 move_{0.0f};
    glm::vec2 lookDelta_{0.0f};
};

} // namespace game
