// 1m 网格火焰蔓延纯逻辑（玩法设计 §3.2 / §9.1 / §9.3）：
// 每格状态：Dry（干燥可燃）/ Wet（浇湿，计时内不可燃，已燃被浇灭后回到 Wet 不损燃料）/
// Burning（燃烧，烧满 burnDuration 后转 Ash）/ Ash（灰烬焦土，不再复燃）。
// 每 0.5s 按概率点燃邻格，顺风概率最高、局部风魔法阵风可显著提高顺风蔓延率。
// 只遍历局部矩形格网，固定随机种子保证自检可复现，无任何 GL 依赖。
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include <glm/glm.hpp>

namespace game {

class WindField;
class EnvironmentData;

enum class FireCellState : unsigned char { Dry = 0, Wet = 1, Burning = 2, Ash = 3 };

struct FireGridParams {
    float cellSize = 1.0f;         // 固定 1m（读取数据校验）
    float spreadInterval = 0.5f;   // 每 0.5s 一轮蔓延判定
    float burnDuration = 6.0f;     // 燃烧多久后转灰烬
    float wetDuration = 8.0f;      // 水浇湿持续秒数
    float downwindChance = 0.62f;  // 顺风邻格基础点燃概率
    float crosswindChance = 0.26f; // 侧风概率
    float upwindChance = 0.04f;    // 逆风概率
    float localGustBoost = 0.22f;  // 玩家风魔法阵风额外顺风概率加成
    float rainDouseSeconds = 1.0f; // 露天持续雨淋多久扑灭全部燃烧格

    static FireGridParams fromEnv(const EnvironmentData& env);
};

struct FireCellVisual {
    glm::vec3 pos{0.0f};
    FireCellState state = FireCellState::Dry;
    float remainingFrac = 1.0f; // Burning/Wet 剩余时间比例（Ash/Dry 为 1）
};

class FireGrid {
public:
    // originXY 是格子 (0,0) 西南/最小角的世界 X,Y 坐标；格子中心位于 origin + ((cx+0.5)*cellSize, ...)。
    // z 默认取 origin.z，设置 heightSampler 后按世界 (x,y) 采样地面高度。
    void setup(const glm::vec3& originMinCorner, int widthCells, int heightCells,
               const FireGridParams& params, std::uint32_t seed = 20261224u);
    void setHeightSampler(std::function<float(float, float)> fn);
    void clearHeightSampler() { heightSampler_ = nullptr; }
    void setRainExposed(bool exposed) { rainExposed_ = exposed; }
    bool rainExposed() const { return rainExposed_; }

    bool isValidCell(int cx, int cy) const;
    void setFuel(int cx, int cy, bool hasFuel);
    bool hasFuel(int cx, int cy) const;
    FireCellState state(int cx, int cy) const;
    bool worldToCell(const glm::vec3& worldPos, int& cx, int& cy) const;
    glm::vec3 cellCenterWorld(int cx, int cy) const;

    // 燃料绘制（用于地块/干草带/草绳）：只把格子标为“有燃料且当前为 Dry”，不影响外部石块/水体。
    void paintFuelCircle(const glm::vec3& centerWorld, float radiusMeters);
    void paintFuelSegment(const glm::vec3& aWorld, const glm::vec3& bWorld, float halfWidthMeters);
    // 谜题重置：所有有燃料格恢复 Dry、无燃料格清空；计时器清零，保证永不死局。
    void resetAllToDry();

    int igniteAt(const glm::vec3& centerWorld, float radiusMeters);   // 返回新点燃格数（湿格/灰烬不燃）
    int applyWater(const glm::vec3& centerWorld, float radiusMeters); // 返回浇湿/扑灭格数
    void tick(float dt, const WindField& wind, bool outdoorRainWet);

    int countState(FireCellState s) const;
    bool hasBurning() const { return burningCount_ > 0; }
    int burningCount() const { return burningCount_; }
    int width() const { return width_; }
    int height() const { return height_; }
    float cellSize() const { return params_.cellSize; }
    float elapsedSeconds() const { return elapsed_; }

    // 收集 nearPos 周围 maxRadius 内的燃烧/灰烬/湿润格用于着色器焦化与焦土贴花（按状态优先级和距离截断到 maxCount）。
    std::vector<FireCellVisual> collectVisuals(const glm::vec3& nearPos, float maxRadius,
                                              int maxCount) const;

private:
    struct Cell {
        FireCellState state = FireCellState::Dry;
        bool hasFuel = false;
        float timer = 0.0f;
    };
    std::uint32_t nextRandomU32();
    float nextUnit();
    void tryIgniteCell(int cx, int cy);
    void processSpreadRound(const WindField& wind);

    int width_ = 0;
    int height_ = 0;
    glm::vec3 origin_{0.0f};
    FireGridParams params_{};
    std::vector<Cell> cells_;
    std::function<float(float, float)> heightSampler_;
    std::uint32_t rngState_ = 1u;
    float accum_ = 0.0f;
    float rainTimer_ = 0.0f;
    float elapsed_ = 0.0f;
    int burningCount_ = 0;
    bool rainExposed_ = true;
};

} // namespace game
