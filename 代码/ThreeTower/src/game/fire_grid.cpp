#include "game/fire_grid.h"

#include <algorithm>
#include <cmath>

#include "game/environment.h"

namespace game {

namespace {

float alignDot(const glm::vec2& step, const glm::vec2& windDir)
{
    return step.x * windDir.x + step.y * windDir.y;
}

} // namespace

FireGridParams FireGridParams::fromEnv(const EnvironmentData& env)
{
    FireGridParams p;
    p.spreadInterval = env.fireSpreadInterval;
    p.burnDuration = env.fireBurnDuration;
    p.wetDuration = env.fireWetDuration;
    p.downwindChance = env.fireDownwindChance;
    p.crosswindChance = env.fireCrosswindChance;
    p.upwindChance = env.fireUpwindChance;
    p.localGustBoost = env.fireLocalGustBoost;
    p.rainDouseSeconds = env.rainGroundDouseSeconds;
    return p;
}

void FireGrid::setup(const glm::vec3& originMinCorner, int widthCells, int heightCells,
                     const FireGridParams& params, std::uint32_t seed)
{
    origin_ = originMinCorner;
    width_ = std::max(0, widthCells);
    height_ = std::max(0, heightCells);
    params_ = params;
    if (params_.cellSize <= 0.1f) params_.cellSize = 1.0f;
    cells_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_), Cell{});
    rngState_ = seed ? seed : 1u;
    accum_ = 0.0f;
    rainTimer_ = 0.0f;
    elapsed_ = 0.0f;
    burningCount_ = 0;
    heightSampler_ = nullptr;
}

void FireGrid::setHeightSampler(std::function<float(float, float)> fn)
{
    heightSampler_ = std::move(fn);
}

bool FireGrid::isValidCell(int cx, int cy) const
{
    return cx >= 0 && cy >= 0 && cx < width_ && cy < height_;
}

void FireGrid::setFuel(int cx, int cy, bool hasFuel)
{
    if (!isValidCell(cx, cy)) return;
    Cell& c = cells_[static_cast<size_t>(cy) * static_cast<size_t>(width_) + static_cast<size_t>(cx)];
    c.hasFuel = hasFuel;
    if (!hasFuel) {
        if (c.state == FireCellState::Burning) --burningCount_;
        c.state = FireCellState::Dry;
        c.timer = 0.0f;
    } else if (c.state == FireCellState::Ash) {
        c.state = FireCellState::Dry; // 重新补充燃料时立即恢复干燥状态（供重新摆放/测试）
    }
}

bool FireGrid::hasFuel(int cx, int cy) const
{
    if (!isValidCell(cx, cy)) return false;
    return cells_[static_cast<size_t>(cy) * static_cast<size_t>(width_) + static_cast<size_t>(cx)].hasFuel;
}

FireCellState FireGrid::state(int cx, int cy) const
{
    if (!isValidCell(cx, cy)) return FireCellState::Ash;
    return cells_[static_cast<size_t>(cy) * static_cast<size_t>(width_) + static_cast<size_t>(cx)].state;
}

bool FireGrid::worldToCell(const glm::vec3& worldPos, int& cx, int& cy) const
{
    cx = static_cast<int>(std::floor((worldPos.x - origin_.x) / params_.cellSize));
    cy = static_cast<int>(std::floor((worldPos.y - origin_.y) / params_.cellSize));
    return isValidCell(cx, cy);
}

glm::vec3 FireGrid::cellCenterWorld(int cx, int cy) const
{
    const float x = origin_.x + (static_cast<float>(cx) + 0.5f) * params_.cellSize;
    const float y = origin_.y + (static_cast<float>(cy) + 0.5f) * params_.cellSize;
    float z = origin_.z;
    if (heightSampler_) z = heightSampler_(x, y);
    return glm::vec3(x, y, z);
}

void FireGrid::paintFuelCircle(const glm::vec3& centerWorld, float radiusMeters)
{
    if (radiusMeters < 0.0f) return;
    const int cx0 = static_cast<int>(std::floor((centerWorld.x - radiusMeters - origin_.x) / params_.cellSize));
    const int cx1 = static_cast<int>(std::floor((centerWorld.x + radiusMeters - origin_.x) / params_.cellSize));
    const int cy0 = static_cast<int>(std::floor((centerWorld.y - radiusMeters - origin_.y) / params_.cellSize));
    const int cy1 = static_cast<int>(std::floor((centerWorld.y + radiusMeters - origin_.y) / params_.cellSize));
    for (int cy = cy0; cy <= cy1; ++cy) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            if (!isValidCell(cx, cy)) continue;
            const glm::vec3 c = cellCenterWorld(cx, cy);
            if (glm::length(glm::vec2(c.x - centerWorld.x, c.y - centerWorld.y)) <= radiusMeters + 0.2f)
                setFuel(cx, cy, true);
        }
    }
}

void FireGrid::paintFuelSegment(const glm::vec3& aWorld, const glm::vec3& bWorld, float halfWidthMeters)
{
    const glm::vec2 a(aWorld.x, aWorld.y);
    const glm::vec2 b(bWorld.x, bWorld.y);
    const glm::vec2 ab = b - a;
    const float abLenSq = glm::dot(ab, ab);
    const int minCx = static_cast<int>(std::floor((std::min(a.x, b.x) - halfWidthMeters - 1.0f - origin_.x) / params_.cellSize));
    const int maxCx = static_cast<int>(std::floor((std::max(a.x, b.x) + halfWidthMeters + 1.0f - origin_.x) / params_.cellSize));
    const int minCy = static_cast<int>(std::floor((std::min(a.y, b.y) - halfWidthMeters - 1.0f - origin_.y) / params_.cellSize));
    const int maxCy = static_cast<int>(std::floor((std::max(a.y, b.y) + halfWidthMeters + 1.0f - origin_.y) / params_.cellSize));
    for (int cy = minCy; cy <= maxCy; ++cy) {
        for (int cx = minCx; cx <= maxCx; ++cx) {
            if (!isValidCell(cx, cy)) continue;
            const glm::vec3 cw = cellCenterWorld(cx, cy);
            const glm::vec2 p(cw.x, cw.y);
            float t = 0.0f;
            if (abLenSq > 1.0e-6f) t = std::clamp(glm::dot(p - a, ab) / abLenSq, 0.0f, 1.0f);
            const glm::vec2 closest = a + ab * t;
            if (glm::length(p - closest) <= halfWidthMeters + 0.15f) setFuel(cx, cy, true);
        }
    }
}

void FireGrid::resetAllToDry()
{
    for (Cell& c : cells_) {
        c.state = FireCellState::Dry;
        c.timer = 0.0f;
    }
    burningCount_ = 0;
    accum_ = 0.0f;
    rainTimer_ = 0.0f;
    elapsed_ = 0.0f;
}

void FireGrid::tryIgniteCell(int cx, int cy)
{
    if (!isValidCell(cx, cy)) return;
    Cell& c = cells_[static_cast<size_t>(cy) * static_cast<size_t>(width_) + static_cast<size_t>(cx)];
    if (c.state != FireCellState::Dry || !c.hasFuel) return;
    c.state = FireCellState::Burning;
    c.timer = params_.burnDuration;
    ++burningCount_;
}

int FireGrid::igniteAt(const glm::vec3& centerWorld, float radiusMeters)
{
    const int before = burningCount_;
    const int cx0 = static_cast<int>(std::floor((centerWorld.x - radiusMeters - origin_.x) / params_.cellSize));
    const int cx1 = static_cast<int>(std::floor((centerWorld.x + radiusMeters - origin_.x) / params_.cellSize));
    const int cy0 = static_cast<int>(std::floor((centerWorld.y - radiusMeters - origin_.y) / params_.cellSize));
    const int cy1 = static_cast<int>(std::floor((centerWorld.y + radiusMeters - origin_.y) / params_.cellSize));
    for (int cy = cy0; cy <= cy1; ++cy) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            if (!isValidCell(cx, cy)) continue;
            const glm::vec3 c = cellCenterWorld(cx, cy);
            if (glm::length(glm::vec2(c.x - centerWorld.x, c.y - centerWorld.y)) <= radiusMeters + 0.35f)
                tryIgniteCell(cx, cy);
        }
    }
    return burningCount_ - before;
}

int FireGrid::applyWater(const glm::vec3& centerWorld, float radiusMeters)
{
    int count = 0;
    const int cx0 = static_cast<int>(std::floor((centerWorld.x - radiusMeters - origin_.x) / params_.cellSize));
    const int cx1 = static_cast<int>(std::floor((centerWorld.x + radiusMeters - origin_.x) / params_.cellSize));
    const int cy0 = static_cast<int>(std::floor((centerWorld.y - radiusMeters - origin_.y) / params_.cellSize));
    const int cy1 = static_cast<int>(std::floor((centerWorld.y + radiusMeters - origin_.y) / params_.cellSize));
    for (int cy = cy0; cy <= cy1; ++cy) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            if (!isValidCell(cx, cy)) continue;
            const glm::vec3 c = cellCenterWorld(cx, cy);
            if (glm::length(glm::vec2(c.x - centerWorld.x, c.y - centerWorld.y)) > radiusMeters + 0.35f) continue;
            Cell& cell = cells_[static_cast<size_t>(cy) * static_cast<size_t>(width_) + static_cast<size_t>(cx)];
            if (cell.state == FireCellState::Burning) {
                --burningCount_;
                cell.state = FireCellState::Wet;
                cell.timer = params_.wetDuration;
                ++count;
            } else if (cell.state == FireCellState::Dry && cell.hasFuel) {
                cell.state = FireCellState::Wet;
                cell.timer = params_.wetDuration;
                ++count;
            } else if (cell.state == FireCellState::Wet) {
                cell.timer = params_.wetDuration;
            }
        }
    }
    if (burningCount_ < 0) burningCount_ = 0;
    return count;
}

void FireGrid::tick(float dt, const WindField& wind, bool outdoorRainWet)
{
    if (!(dt > 0.0f) || cells_.empty()) return;
    elapsed_ += dt;
    const bool wetByRain = rainExposed_ && outdoorRainWet;

    // 1) 逐帧更新湿/燃计时（湿润到期回 Dry；燃尽转 Ash）。
    if (wetByRain) rainTimer_ += dt;
    else rainTimer_ = 0.0f;
    const bool rainDouseNow = wetByRain && rainTimer_ >= params_.rainDouseSeconds;

    int newBurnedOut = 0;
    for (Cell& c : cells_) {
        if (c.state == FireCellState::Wet) {
            c.timer -= dt;
            if (c.timer <= 0.0f) {
                c.state = FireCellState::Dry;
                c.timer = 0.0f;
            }
        } else if (c.state == FireCellState::Burning) {
            if (rainDouseNow) {
                c.state = FireCellState::Wet;
                c.timer = params_.wetDuration;
                --newBurnedOut;
            } else {
                c.timer -= dt;
                if (c.timer <= 0.0f) {
                    c.state = FireCellState::Ash;
                    c.timer = 0.0f;
                    --newBurnedOut;
                }
            }
        }
    }
    burningCount_ = std::max(0, burningCount_ + newBurnedOut);

    // 2) 每 spreadInterval 秒做一轮概率蔓延（以本轮开始时的燃烧格快照为火源，避免同帧连环瞬移）。
    accum_ += dt;
    if (accum_ + 1.0e-5f >= params_.spreadInterval) {
        accum_ = std::fmod(accum_, params_.spreadInterval);
        if (!wetByRain) processSpreadRound(wind);
    }
}

void FireGrid::processSpreadRound(const WindField& wind)
{
    struct BurnPos {
        int cx;
        int cy;
    };
    std::vector<BurnPos> sources;
    sources.reserve(static_cast<size_t>(std::max(16, burningCount_)));
    for (int cy = 0; cy < height_; ++cy) {
        for (int cx = 0; cx < width_; ++cx) {
            if (state(cx, cy) == FireCellState::Burning)
                sources.push_back(BurnPos{cx, cy});
        }
    }

    static const int dirs[8][2] = {
        {1, 0}, {-1, 0}, {0, 1}, {0, -1},
        {1, 1}, {1, -1}, {-1, 1}, {-1, -1},
    };
    for (const BurnPos& src : sources) {
        const glm::vec3 pos = cellCenterWorld(src.cx, src.cy);
        const WindSample ws = wind.sampleAt(pos);
        const glm::vec2 wdir = glm::length(ws.direction) > 1.0e-5f ? glm::normalize(ws.direction)
                                                                   : glm::vec2(1.0f, 0.0f);
        for (int k = 0; k < 8; ++k) {
            const int dx = dirs[k][0], dy = dirs[k][1];
            const int ncx = src.cx + dx, ncy = src.cy + dy;
            if (!isValidCell(ncx, ncy)) continue;
            const Cell& nc = cells_[static_cast<size_t>(ncy) * static_cast<size_t>(width_) + static_cast<size_t>(ncx)];
            if (nc.state != FireCellState::Dry || !nc.hasFuel) continue; // 湿格与灰烬不可燃

            const float invLen = (dx != 0 && dy != 0) ? 0.70710678f : 1.0f;
            const float align = alignDot(glm::vec2(static_cast<float>(dx) * invLen,
                                                   static_cast<float>(dy) * invLen), wdir);
            float chance = params_.crosswindChance;
            if (align > 0.55f) {
                chance = params_.downwindChance + (ws.localGust ? params_.localGustBoost : 0.0f);
            } else if (align < -0.55f) {
                chance = params_.upwindChance;
            }
            if (invLen < 1.0f) chance *= 0.75f; // 对角稍弱
            chance = std::clamp(chance, 0.0f, 0.95f);
            if (nextUnit() < chance) tryIgniteCell(ncx, ncy);
        }
    }
}

int FireGrid::countState(FireCellState s) const
{
    int n = 0;
    for (const Cell& c : cells_) {
        if (c.state == s) ++n;
    }
    return n;
}

std::vector<FireCellVisual> FireGrid::collectVisuals(const glm::vec3& nearPos, float maxRadius,
                                                    int maxCount) const
{
    std::vector<std::pair<float, FireCellVisual>> scored;
    const float r2 = maxRadius * maxRadius;
    for (int cy = 0; cy < height_; ++cy) {
        for (int cx = 0; cx < width_; ++cx) {
            const Cell& c = cells_[static_cast<size_t>(cy) * static_cast<size_t>(width_) + static_cast<size_t>(cx)];
            if (c.state == FireCellState::Dry) continue;
            const glm::vec3 p = cellCenterWorld(cx, cy);
            const float dx = p.x - nearPos.x, dy = p.y - nearPos.y;
            const float d2 = dx * dx + dy * dy;
            if (d2 > r2) continue;
            FireCellVisual v;
            v.pos = p;
            v.state = c.state;
            if (c.state == FireCellState::Burning)
                v.remainingFrac = std::clamp(c.timer / std::max(0.1f, params_.burnDuration), 0.0f, 1.0f);
            else if (c.state == FireCellState::Wet)
                v.remainingFrac = std::clamp(c.timer / std::max(0.1f, params_.wetDuration), 0.0f, 1.0f);
            // 燃烧格排序优先（避免灰烬过多挤占 uniform 槽位），其次按距离。
            const float prio = c.state == FireCellState::Burning ? 0.0f : (c.state == FireCellState::Ash ? 1.0e6f : 5.0e5f);
            scored.emplace_back(prio + d2, v);
        }
    }
    std::sort(scored.begin(), scored.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });
    if (static_cast<int>(scored.size()) > maxCount) scored.resize(static_cast<size_t>(maxCount));
    std::vector<FireCellVisual> out;
    out.reserve(scored.size());
    for (const auto& kv : scored) out.push_back(kv.second);
    return out;
}

std::uint32_t FireGrid::nextRandomU32()
{
    // xorshift32：快速、跨平台确定性，无全局 RNG 状态依赖。
    std::uint32_t x = rngState_ ? rngState_ : 0x9E3779B9u;
    x ^= (x << 13u);
    x ^= (x >> 17u);
    x ^= (x << 5u);
    rngState_ = x;
    return x;
}

float FireGrid::nextUnit()
{
    return static_cast<float>((nextRandomU32() >> 8u) & 0xFFFFFFu) / 16777216.0f;
}

} // namespace game
