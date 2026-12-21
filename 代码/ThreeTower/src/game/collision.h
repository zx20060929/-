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

class CollisionWorld {
public:
    void clear();

    // Selects the meshes of one scene group and prepares dynamic part slots.
    void build(const std::vector<ColMesh>& meshes, int sceneGroup);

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

    // Pushes a vertical capsule out of active triangles. `pos` is the feet position.
    // With `grounded == true`, bottom-sphere floor contacts (normal.z > 0.55) are ignored because
    // the ground snap already handles them. Returns true when any contact was resolved.
    bool resolveCapsule(glm::vec3& pos, float radius, float height, glm::vec3& vel, bool grounded,
                        bool& hitCeiling) const;

private:
    struct Tri {
        glm::vec3 a, b, c;
        int partSlot = -1;   // -1 = static, otherwise index into partDeltas_
    };

    glm::vec3 triNormal(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) const;
    void worldTri(const Tri& t, glm::vec3& a, glm::vec3& b, glm::vec3& c) const;
    const glm::mat4& deltaFor(const Tri& t) const;

    int sceneGroup_ = 0;
    std::vector<Tri> tris_;
    std::unordered_map<std::string, int> partSlotByName_;
    std::vector<glm::mat4> partDeltas_;
};

} // namespace game
