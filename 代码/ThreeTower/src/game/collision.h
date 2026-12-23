// Lightweight triangle collision world for the gameplay layer (M1b).
// - Collision meshes come from the `COL_*` glTF nodes (world / Blender coordinates, Z up).
// - `COL_PART_<name>` meshes follow the current transform delta of `PART_<name>`.
// - Ground queries project triangles onto XY (so stairs / ramps are real slopes, not node AABBs).
// - Character bodies are approximated by three overlapping spheres along the capsule axis.
#pragma once

#include <glm/glm.hpp>

#include <string>
#include <unordered_map>
#include <vector>

namespace game {

// One collision mesh as extracted from a glb node (3 vertices per triangle, base world coords).
struct ColMesh {
    std::string nodeName;   // "COL_Floor_1" | "COL_PART_Door_Core" | ...
    std::string assetId;    // "windmill" | "scene_windmill" | ...
    int sceneGroup = 0;     // 0 = outdoor, 1..6 = indoor scenes (see scenes.json)
    bool isPart = false;    // nodeName starts with "COL_PART_"
    std::string partName;   // "PART_<name>" for dynamic colliders
    glm::vec3 pivot{0.0f};
    std::vector<glm::vec3> tris;
};

// 场景碰撞开口（scenes.json "openings"）：在指定 COL 网格的 XY 矩形内挖空碰撞，
// 供升降台/浮台穿过楼板（导出报告：L2 地面碰撞为整块盒体，浮台开口由引擎处理）。
struct ColOpening {
    std::string colNode;    // 目标 COL 节点名（如 COL_WatermillInt_Floor_2）
    float x0 = 0.0f, x1 = 0.0f;
    float y0 = 0.0f, y1 = 0.0f;
};

// 场景碰撞补片（scenes.json "colPatches"）：glb 碰撞缺失但视觉上存在的水平支撑面（固定高度 z）。
// 典型用途：S6 余烬岗外院两段缓坡两侧的台地（视觉顶面 z=1.0 / 2.0，导出 COL 只覆盖中央 6m 坡道）。
struct ColPatch {
    float x0 = 0.0f, x1 = 0.0f;
    float y0 = 0.0f, y1 = 0.0f;
    float z = 0.0f;
};

// 资源冻结修正：scene_beacon.glb 的 COL_BeaconInt_Wall_Inner / COL_BeaconInt_Railing 在 CollisionWorld::build
// 中运行时替换（24 边形贴合塔壁 + 贴合可见扶手的低护栏），不修改冻结 glb 与建模脚本。
// 资源冻结修正：scene_watermill.glb 的 3 个 COL_PART_* 节点（FloatPlatform / FloatCrate / Door_Core）
// 导出时把节点平移反向烘焙进了顶点（局部顶点 = 期望局部坐标 - 节点平移），按 glTF 标准叠加
// 平移后会落回原点附近。载入时对这 3 个节点的平移加倍即可还原到规范 §13.4 的世界位置。
bool legacyBakedColPart(const std::string& assetId, const std::string& nodeName);

// Detailed result of a ray cast (used by gameplay projectiles / spell hits).
struct RayHit {
    float t = 0.0f;                        // 沿射线方向的距离
    glm::vec3 point{0.0f};                 // 命中点
    glm::vec3 normal{0.0f, 0.0f, 1.0f};    // 命中三角形法线（归一化，朝向与三角形绕序一致；不翻转）
    int partSlot = -1;                     // -1 = 静态 COL；>=0 = 动态 COL_PART_* 槽位
    std::string nodeName;                  // 命中的 COL 节点名（如 COL_Wall、COL_PART_Gate_Inner）；未知可空
};

class CollisionWorld {
public:
    void clear();

    // Selects the meshes of one scene group and prepares dynamic part slots.
    // `openings` optionally cuts axis-aligned XY holes out of the named COL meshes;
    // `patches` appends flat horizontal support quads (runtime supplements for missing COL geometry).
    void build(const std::vector<ColMesh>& meshes, int sceneGroup,
               const std::vector<ColOpening>& openings = {},
               const std::vector<ColPatch>& patches = {});

    // Updates the delta matrix of a dynamic `PART_<name>` collider (COL_PART_<name>).
    // Returns false when the current scene has no matching dynamic collider.
    bool setPartDelta(const std::string& partName, const glm::mat4& delta);
    void clearPartDeltas();

    bool empty() const { return tris_.empty(); }
    int triangleCount() const { return static_cast<int>(tris_.size()); }
    int dynamicTriangleCount() const;
    int activeSceneGroup() const { return sceneGroup_; }

    // Highest surface at (x, y) with z in [zMin, zMax]; triangles are tested by XY projection.
    // `outNormal` is oriented towards +Z (suitable for slope checks).
    bool groundAt(float x, float y, float zMin, float zMax, float& outZ, glm::vec3& outNormal) const;

    // Vertical downward ray from zMax to zMin (used for spawns).
    bool raycastDown(float x, float y, float zMax, float zMin, float& outZ) const;

    // Generic ray vs active triangles (double-sided Moeller-Trumbore); returns nearest hit in (0, maxDist).
    // Used by the indoor follow camera to stay inside rooms/walls (M1c).
    bool raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, float& outT) const;

    // 最近命中：返回命中信息（忽略 t <= 0.05 的近处命中，与现有 raycast 一致；dir 需归一化）。
    bool raycastHit(const glm::vec3& origin, const glm::vec3& dir, float maxDist, RayHit& out) const;

    // 线段查询 [a, b]（dir = normalize(b-a)，maxDist = |b-a|），命中时 out 为最近命中。
    bool segmentHit(const glm::vec3& a, const glm::vec3& b, RayHit& out) const;

    // 球体是否与任意 COL 三角重叠（含动态 COL_PART_*），用于施法爆炸/角色查询。
    bool overlapSphere(const glm::vec3& center, float radius) const;

    // 按 part 名禁用/启用该部件对应的全部动态三角碰撞（用于藤蔓烧毁/门打开后移除碰撞）。
    // 未找到该 part 返回 false。禁用后 groundAt/raycast/raycastHit/resolveCapsule 等全部忽略这些三角。
    bool setPartEnabled(const std::string& partName, bool enabled);
    bool isPartEnabled(const std::string& partName) const;

    // Pushes a vertical capsule out of active triangles. `pos` is the feet position.
    // With `grounded == true`, bottom-sphere floor contacts (normal.z > 0.55) are ignored because
    // the ground snap already handles them. Returns true when any contact was resolved.
    bool resolveCapsule(glm::vec3& pos, float radius, float height, glm::vec3& vel, bool grounded,
                        bool& hitCeiling) const;

private:
    struct Tri {
        glm::vec3 a, b, c;
        int partSlot = -1;   // -1 = static, otherwise index into partDeltas_
        int meshIndex = -1;  // index into meshNames_ (source COL mesh node name)
    };

    glm::vec3 triNormal(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) const;
    void worldTri(const Tri& t, glm::vec3& a, glm::vec3& b, glm::vec3& c) const;
    const glm::mat4& deltaFor(const Tri& t) const;
    bool isTriEnabled(const Tri& t) const;

    int sceneGroup_ = 0;
    int patchMeshIndex_ = -1;   // meshNames_ 中 COL_PATCH 的下标（胶囊推离跳过：仅作地面支撑）
    std::vector<Tri> tris_;
    std::vector<std::string> meshNames_;   // COL node names indexed by Tri::meshIndex
    std::unordered_map<std::string, int> partSlotByName_;
    std::vector<glm::mat4> partDeltas_;
    std::vector<bool> partEnabled_;        // per partSlot, true = collidable
};

} // namespace game
