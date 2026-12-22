#include "game/wheel.h"

namespace game {

bool canOpenWheel(const WheelOpenContext& ctx)
{
    return ctx.alive && !ctx.paused && !ctx.fade && !ctx.cinematic && !ctx.diary && !ctx.dialogue &&
           !ctx.title && !ctx.story && ctx.castPhase == 0 && !ctx.gesturePending;
}

bool WheelRuntime::tryOpen(bool allowed)
{
    if (open_ || !allowed) return false;
    open_ = true;
    return true;
}

WheelRuntime::Result WheelRuntime::tick(const Input& in)
{
    if (!open_) return Result::Closed;
    // 数字键选择优先于取消（同帧按下 1 与松开 Tab 仍视为选定）。
    if (in.slot1) {
        open_ = false;
        return Result::CommittedWind;
    }
    if (in.slot2) {
        open_ = false;
        return Result::CommittedWater;
    }
    if (in.slot3) {
        open_ = false;
        return Result::CommittedFire;
    }
    if (in.slot4 || in.esc || in.toggleClose) {
        open_ = false;
        return Result::Cancelled;
    }
    return Result::Open;
}

} // namespace game
