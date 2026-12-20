// Data-driven scene registry / part library / fade controller (M1b).
// - scenes.json : scene ids, indoor glb files, entry/exit/checkpoint anchors, actor spawns,
//                 outdoor door / fortress gate mappings. All references validated against glb anchors.
// - parts.json  : all 55 indoor PART_* definitions (rotate / translate / arc / static) + COL sync.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct DoorDef {
    std::string id;
    std::string anchor;          // outdoor anchor where the player enters
    std::string toScene;         // indoor scene id
    std::string toEntryAnchor;   // indoor entry anchor name
    std::string returnAnchor;    // outdoor anchor used when leaving the scene
    glm::vec3 returnOffset{0.0f, -2.4f, 0.0f};
    float radius = 1.2f;
};

struct SceneActorDef {
    std::string id;              // stable id, unique across all scenes (e.g. "S4_knight_01")
    std::string kind;            // Knight / Shade / CaptainMessenger / CaptainWarden / ... / Millstone / Sludge / AshGuard
    std::string display;
    std::string glb;             // skinned glb file (empty: static Shade deferred to M3)
    std::string anchor;          // spawn anchor name
    std::vector<std::string> patrol;
    std::string role = "minion"; // minion | captain | boss
};

struct SceneDef {
    std::string id;              // "outdoor", "scene_windmill", ...
    std::string name;
    std::string kind;            // "outdoor" | "indoor"
    std::string file;            // indoor glb filename (relative to export/)
    int sceneGroup = 0;          // 0 = outdoor, 1..6 = indoor (matches DrawItem::sceneGroup)
    std::string entryAnchor;
    std::string exitAnchor;
    float exitRadius = 0.7f;
    std::vector<std::string> checkpoints;
    std::vector<std::string> diaries;
    std::vector<SceneActorDef> actors;
    std::vector<DoorDef> doors;  // outdoor only

    bool isOutdoor() const { return kind == "outdoor"; }
};

struct PartDef {
    std::string scene;
    std::string node;            // "PART_Lift"
    std::string motion;          // "static" | "rotate" | "translate" | "arc"
    glm::vec3 axis{0.0f, 0.0f, 1.0f};
    float maxDeg = 0.0f;         // rotate
    float maxDist = 0.0f;        // translate (signed along axis)
    float radius = 0.0f;         // arc radius
    float fromDeg = 0.0f;        // arc start angle (Blender XY, degrees)
    float toDeg = 0.0f;          // arc end angle
    std::string col;             // "COL_PART_..." when a dynamic collider exists (may be empty)
    bool removable = false;
};

class World {
public:
    bool load(const std::filesystem::path& dataDir, std::string& error);

    const std::vector<SceneDef>& scenes() const { return scenes_; }
    const SceneDef* findScene(const std::string& id) const;
    const SceneDef* outdoor() const;
    const DoorDef* findDoorTo(const std::string& sceneId) const;

    const std::vector<PartDef>& parts() const { return parts_; }
    std::vector<const PartDef*> partsForScene(const std::string& sceneId) const;
    const PartDef* findPart(const std::string& node) const;

    const SceneActorDef* findActor(const std::string& actorId) const;
    const SceneDef* sceneOfActor(const std::string& actorId) const;

    // Stable actor overlay visibility keyed by actor id (not by load order).
    void setActorOverlay(const std::string& actorId, bool visible);
    bool actorOverlay(const std::string& actorId) const;

    // Checks that every anchor referenced by a scene definition exists (callback returns true when found).
    bool validateAnchors(const std::string& sceneId, const std::function<bool(const std::string&)>& exists,
                         std::string& error) const;

    const std::string& outdoorSceneId() const { return outdoorSceneId_; }

private:
    std::vector<SceneDef> scenes_;
    std::vector<PartDef> parts_;
    std::unordered_map<std::string, int> sceneIndex_;
    std::unordered_map<std::string, int> partIndex_;
    std::unordered_map<std::string, bool> actorOverlay_;
    std::string outdoorSceneId_ = "outdoor";
};

// Runtime progress values for parts (0..1; 0 = initial pose). Kept separate from the data library.
class PartStates {
public:
    void init(const World& world);
    void reset();
    float value(const std::string& node) const;
    bool setValue(const std::string& node, float v);
    bool has(const std::string& node) const;

    static glm::mat4 computeDelta(const PartDef& def, const glm::vec3& pivot, float value);

private:
    std::unordered_map<std::string, float> values_;
};

// 0.35 s fade-out -> scene switch at midpoint -> 0.35 s fade-in.
struct TransitionRequest {
    std::string sceneId;
    std::string anchorName;   // checkpoint id written to save (entry/checkpoint anchor or "")
    glm::vec3 spawn{0.0f};
    float yaw = 0.0f;
    bool indoor = false;
};

class FadeController {
public:
    static constexpr float kDuration = 0.35f;

    void begin(const TransitionRequest& request);
    void reset();
    bool active() const { return phase_ != Phase::Idle; }
    float alpha() const { return alpha_; }

    // Advances the fade. Returns true exactly once, when fade-out has completed and the scene
    // switch (request()) must be applied.
    bool advance(float dt);

    const TransitionRequest& request() const { return request_; }
    enum class Phase { Idle, Out, In };
    Phase phase() const { return phase_; }

private:
    Phase phase_ = Phase::Idle;
    float timer_ = 0.0f;
    float alpha_ = 0.0f;
    TransitionRequest request_;
};

} // namespace game
