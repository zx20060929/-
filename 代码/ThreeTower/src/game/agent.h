// Agent 自动化测试协议（PlaytestAgent）：
// 隐藏 GL 窗口 + 虚拟时间逐帧步进；通过本地 TCP JSON Lines 接受 observe/step/动作/截图/debug 命令。
// 除显式 debug 命令外，所有动作只注入玩家可产生的输入（InputState Action 边沿、相机角度、移动轴），
// 由真实 GameSession::update 与真实渲染管线推进。
#pragma once

#include <functional>
#include <memory>
#include <string>

namespace game {

class GameSession;

class PlaytestAgent {
public:
    // advance=true 时推进一帧真实游戏并渲染；advance=false 仅渲染当前画面（用于截图）。
    // shotPath 非空时在 swap 前抓取该帧 PNG。返回 false 表示帧缓冲不可用或截图失败。
    using FrameFn = std::function<bool(float gameDt, bool advance, const std::string& shotPath)>;

    PlaytestAgent(GameSession& session, FrameFn frameStep, int port);
    ~PlaytestAgent();

    bool listen(std::string& error);
    int serve();
    // P0-10：--no-debug 硬开关：任何 debug 请求返回 DEBUG_DISABLED 且不执行。
    void setNoDebug(bool on);
    bool noDebug() const;

private:
    std::unique_ptr<struct PlaytestAgentImpl> impl_;
};

} // namespace game
