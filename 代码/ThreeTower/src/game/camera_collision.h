// 室内相机专用遮挡碰撞（只读静态可见结构网格，带 AABB 层次包围盒加速）。
// 与 gameplay 的 CollisionWorld（COL_* / 动态 COL_PART_*）分开维护，供第三人称相机避障使用。
#pragma once

#include <glm/glm.hpp>

#include <string>
#include <vector>

#include "game/collision.h"

namespace game {

class CameraCollision {
public:
    void clear();
    // 只收录 sceneGroup 匹配的网格三角形并构建 BVH。
    void build(const std::vector<ColMesh>& meshes, int sceneGroup);

    bool empty() const { return tris_.empty(); }
    int triangleCount() const { return static_cast<int>(tris_.size()); }

    bool raycastHit(const glm::vec3& origin, const glm::vec3& dir, float maxDist, RayHit& out) const;
    bool overlapSphere(const glm::vec3& center, float radius) const;

private:
    struct Tri {
        glm::vec3 a{0.0f}, b{0.0f}, c{0.0f};
        int meshIndex = -1;
    };
    struct Node {
        glm::vec3 bmin{0.0f}, bmax{0.0f};
        int left = -1, right = -1;   // < 0 = leaf
        int start = 0, count = 0;    // range in order_
    };

    int buildNode(int start, int count, std::vector<int>& order);
    std::vector<Tri> tris_;
    std::vector<glm::vec3> centroids_;
    std::vector<Node> nodes_;
    std::vector<std::string> meshNames_;
};

} // namespace game
