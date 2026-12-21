#include "game/cinematic.h"

#include <algorithm>

namespace game {

void CinematicRuntime::start(const std::string& id, const std::vector<Shot>& shots, bool skippable,
                             bool letterbox)
{
    if (shots.empty()) {
        active_ = false;
        return;
    }
    id_ = id;
    shots_ = shots;
    skippable_ = skippable;
    letterbox_ = letterbox;
    shotIndex_ = 0;
    shotTime_ = 0.0f;
    active_ = true;
}

bool CinematicRuntime::tick(float dt)
{
    if (!active_) return false;
    if (dt > 0.0f) shotTime_ += dt;
    while (shotIndex_ < static_cast<int>(shots_.size()) &&
           shotTime_ >= shots_[static_cast<size_t>(shotIndex_)].hold) {
        shotTime_ -= shots_[static_cast<size_t>(shotIndex_)].hold;
        ++shotIndex_;
    }
    if (shotIndex_ >= static_cast<int>(shots_.size())) {
        shotIndex_ = static_cast<int>(shots_.size()) - 1;
        shotTime_ = shots_.back().hold;
        active_ = false;
        return true;
    }
    return false;
}

bool CinematicRuntime::skip()
{
    if (!active_) return false;
    active_ = false;
    return true;
}

CinematicFrame CinematicRuntime::frame() const
{
    CinematicFrame f;
    if (!active_ || shots_.empty()) return f;
    const Shot& s = shots_[static_cast<size_t>(std::clamp(shotIndex_, 0, static_cast<int>(shots_.size()) - 1))];
    const float hold = std::max(s.hold, 1.0e-4f);
    const float k = std::clamp(shotTime_ / hold, 0.0f, 1.0f);
    glm::vec3 dir = s.pos - s.lookAt;
    const float len = glm::length(dir);
    if (len > 1.0e-5f) dir /= len;
    else dir = glm::vec3(0.0f);
    f.active = true;
    f.camPos = s.pos + dir * (s.moveIn * (1.0f - k));
    f.lookAt = s.lookAt;
    f.subtitle = (!s.subtitle.empty() && shotTime_ + 1.0e-4f >= s.textDelay) ? s.subtitle : std::string();
    f.letterbox = letterbox_;
    return f;
}

} // namespace game
