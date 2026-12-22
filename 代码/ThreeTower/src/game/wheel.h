// P2/C4：Tab 元素轮盘纯逻辑状态机（按 Tab 打开/再按 Tab 关闭、1/2/3 选择风/水/火并立即提交、4/Esc 取消）。
// 不含 GL / GLFW / ImGui 依赖，可 headless 自检。轮盘只含 风/水/火/取消 四个槽：
// 左键普攻与右键元素魔法不进入轮盘。
#pragma once

namespace game {

// 打开条件上下文（由会话填充；纯逻辑便于自检覆盖模态互斥与手势/通道门控）。
struct WheelOpenContext {
    bool alive = true;
    bool paused = false;
    bool fade = false;       // 渐黑切换中
    bool cinematic = false;  // 演出中
    bool diary = false;      // 日记弹窗
    bool dialogue = false;   // NPC 对话
    bool title = false;      // 标题主菜单
    bool story = false;      // 开场 / 终章叙事
    int castPhase = 0;       // 0 Idle / 1 Charging / 2 Channeling
    bool gesturePending = false; // 右键 pending gesture
};

// 仅正常 gameplay、存活、无模态/演出/渐黑、CastPhase::Idle 且无右键手势时允许打开。
bool canOpenWheel(const WheelOpenContext& ctx);

class WheelRuntime {
public:
    enum class Result : unsigned char {
        Closed = 0,       // 轮盘未打开（本帧无操作）
        Open,             // 仍打开
        CommittedWind,    // 数字键 1：选择风并关闭
        CommittedWater,   // 数字键 2：选择水并关闭
        CommittedFire,    // 数字键 3：选择火并关闭
        Cancelled,        // 数字键 4 / Esc / 松开 Tab 且未选择
    };

    struct Input {
        bool slot1 = false;     // 1 pressed：风
        bool slot2 = false;     // 2 pressed：水
        bool slot3 = false;     // 3 pressed：火
        bool slot4 = false;     // 4 pressed：取消
        bool esc = false;       // Esc pressed：取消
        bool tabHeld = false;   // 兼容旧字段（C4 起不再因松开 Tab 取消）
        bool toggleClose = false; // C4：轮盘打开时再按 Tab → 取消关闭
    };

    // allowed 来自 canOpenWheel；已打开或不允许时返回 false。
    bool tryOpen(bool allowed);
    void reset() { open_ = false; }
    bool open() const { return open_; }

    // 仅在打开状态处理输入；关闭态返回 Result::Closed。
    // 优先级：1/2/3 选择提交 > 4 取消 > Esc 取消 > Tab 再按关闭 > 保持打开。
    Result tick(const Input& in);

private:
    bool open_ = false;
};

} // namespace game
