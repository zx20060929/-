// Terrain heightfield loaded from terrain/terrain_meta.json + 16-bit heightmap PNG.
// Coordinates: Blender world (X east, Y north, Z up, meters); row 0 = north (y=ymax),
// col 0 = west (x=xmin); z = zmin + (pixel/65535) * (zmax - zmin).
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct Landmark {
    std::string id;
    std::string name;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float radius = 0.0f;
};

class Terrain {
public:
    // Loads meta JSON and the referenced heightmap PNG (path relative to meta file).
    bool load(const std::filesystem::path& metaPath, std::string& error);

    bool loaded() const { return !raw_.empty(); }
    int width() const { return width_; }
    int height() const { return height_; }
    float zMin() const { return zmin_; }
    float zMax() const { return zmax_; }
    float xMin() const { return xmin_; }
    float xMax() const { return xmax_; }
    float yMin() const { return ymin_; }
    float yMax() const { return ymax_; }
    float cellSizeX() const { return width_ > 1 ? (xmax_ - xmin_) / float(width_ - 1) : 0.0f; }
    float cellSizeY() const { return height_ > 1 ? (ymax_ - ymin_) / float(height_ - 1) : 0.0f; }

    bool inBounds(float x, float y) const
    {
        return x >= xmin_ && x <= xmax_ && y >= ymin_ && y <= ymax_;
    }

    // Bilinear height sample in meters (clamped at the edges).
    float heightAt(float x, float y) const;

    // Unit surface normal (Z-up) via central differences over a 1m stencil.
    glm::vec3 normalAt(float x, float y) const;

    // Slope angle in degrees (0 = flat).
    float slopeDegAt(float x, float y) const;

    // 高度场射线步进：返回射线首次穿入地形表面（z <= heightAt(x,y)）的距离 t（0 <= t <= maxDist）。
    // - origin 已在地表以下：返回 true 且 outT = 0。
    // - dir 未归一化时内部归一化；maxDist <= 0 返回 false。
    // - 实现：0.25m 固定步进，命中后在最后一个区间内 8 次二分细化（精度约 0.25/256 ≈ 0.001m）。
    //   对角线端点走出地形 inBounds 范围时按未命中处理（停止步进）。
    bool raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, float& outT) const;

    const std::vector<Landmark>& landmarks() const { return landmarks_; }
    const Landmark* findLandmark(const std::string& id) const;

private:
    float sampleRaw(int col, int row) const;

    int width_ = 0;
    int height_ = 0;
    float xmin_ = -150.0f, xmax_ = 150.0f;
    float ymin_ = -150.0f, ymax_ = 150.0f;
    float zmin_ = -4.0f, zmax_ = 76.0f;
    float zScale_ = 1.0f;   // (zmax - zmin) / 65535
    std::vector<std::uint16_t> raw_;
    std::vector<Landmark> landmarks_;
};

} // namespace game
