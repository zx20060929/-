// Data-driven scene registry / part library / fade + overlay controller (M1b + M1c).
// - scenes.json : scene ids, indoor glb files, entry/exit/checkpoint anchors, actor spawns,
//                 outdoor door / fortress gate mappings, per-scene lighting presets.
//                 All references validated against glb anchors.
// - parts.json  : all 55 indoor PART_* definitions (rotate / translate / arc / static) + COL sync.
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "game/collision.h"

namespace game {

struct SceneDef;
struct GlbStaticInfo;

// G5/G7：独立玩法道具包（资源/模型/Gameplay，非冻结资产）与所属场景的映射。
struct GameplayPackDef {
    const char* assetId;
    const char* file;
    const char* scene;
    int sceneGroup;
    const char* display;
};
const std::vector<GameplayPackDef>& gameplayPacks();
std::vector<GameplayPackDef> gameplayPacksForScene(const std::string& sceneId);
// exportDir = 资源/模型/ThreeTowers/export → 资源/模型/Gameplay
std::filesystem::path gameplayModelDir(const std::filesystem::path& exportDir);
// 扫描场景原生 GLB + 该场景全部独立玩法道具包（锚点 / PART / OVERLAY / COL 合并到同一 GlbStaticInfo）。
bool scanSceneWithGameplayPacks(const std::filesystem::path& exportDir, const SceneDef& def,
                                GlbStaticInfo& out, std::string& error);

struct DoorDef {
    std::string id;
    std::string anchor;          // outdoor anchor where the player enters
    std::string toScene;         // indoor scene id
    std::string toEntryAnchor;   // indoor entry anchor name
    std::string returnAnchor;    // outdoor anchor used when leaving the scene
    glm::vec3 returnOffset{0.0f, -2.4f, 0.0f};
    float radius = 1.2f;
    std::string requiresOrb;     // A1：为空 = 无门控；否则 "wind" / "water" / "fire"（需持有对应宝珠）
};

// A1：门宝珠门控判定（纯逻辑，供会话与自检共用）：requiresOrb 为空或已持有对应宝珠时放行。
bool doorOrbGateOpen(const DoorDef& door, bool hasWind, bool hasWater, bool hasFire);

// A1：外景门口触发解析（纯逻辑，会话 handleWorldTriggers 与自检共用）：
// 遍历 doors，跳过 disarmDoorId；命中触发半径（水平 <= radius 且 |dz| <= 3.5）时：
// 门控通过记入 door，未通过记入 lockedDoor（供“封印未破”提示节流）。
struct DoorTriggerHit {
    const DoorDef* door = nullptr;
    const DoorDef* lockedDoor = nullptr;
};
// 堡垒场景 id → 对应宝珠（scene_wind_outpost→wind / scene_tide_fort→water / scene_cinder_ridge→fire）；其他返回空。
std::string orbForFortressScene(const std::string& toScene);

// G5：S5 主浮桥仅在主水位 A==2 时可通行（0/1 未升到桥面浸水、≥3 淹桥头均不可通行）；副吊桥需 A==2 && B==3。
inline bool tideBridgePassable(int tideLevelA) { return tideLevelA == 2; }
inline bool sideBridgePassableFor(int tideLevelA, int tideLevelB) { return tideLevelA == 2 && tideLevelB == 3; }

DoorTriggerHit resolveOutdoorDoorTrigger(
    const SceneDef& outdoor, const glm::vec3& pos, const std::string& disarmDoorId, bool hasWind,
    bool hasWater, bool hasFire,
    const std::function<bool(const DoorDef&, glm::vec3&)>& resolveAnchor);

struct SceneActorDef {
    std::string id;              // stable id, unique across all scenes (e.g. "S4_knight_01")
    std::string kind;            // Knight / Shade / CaptainMessenger / CaptainWarden / ... / Millstone / Sludge / AshGuard
    std::string display;
    std::string glb;             // actor glb filename (empty: not loaded; Shade uses static Shade.glb)
    std::string anchor;          // spawn anchor name（hasPosition 时可为空）
    std::vector<std::string> patrol;
    std::string role = "minion"; // minion | captain | boss
    // D1：外景野外敌人可用世界坐标 position 代替锚点（outdoor z 取地形高度）。
    bool hasPosition = false;
    glm::vec3 position{0.0f};
    // §7.1 可选变体元素 "wind|water|fire"：决定 Shade 视觉节点、原型行为与亲和元素（缺省取场景 element / 外景 wind）。
    std::string variantElement;
};

// P3：环境可燃点（scenes.json "ignitables"）。状态不存档，仅当前场景运行时。
struct IgnitableDef {
    std::string id;               // 场景内唯一
    glm::vec3 position{0.0f};     // outdoor：Blender 世界坐标（z 取地面）；indoor：场景局部 Blender 坐标
    float radius = 1.0f;          // 交互/命中球半径 m
    std::string type;             // tree | wood | hay
    std::vector<std::string> spreadTo;  // 风助燃邻点 id（同场景）
};

// Per-scene lighting preset (M1c): outdoor keeps the daylight/dusk model; indoor lowers sun /
// ambient / fog and optionally disables sun shadows (7 anchor lights carry the lit interior).
struct EnvironmentPreset {
    float sunScale = 1.0f;
    float skyScale = 1.0f;
    float groundScale = 1.0f;
    float fogScale = 1.0f;
    float fogDensity = 0.00048f;
    bool shadows = true;
};

// 水域危险区（scenes.json "hazards"）：矩形内脚底低于水面 submerge 米时触发落水重生。
// waterZ：byTide=false 用固定 z（外院水池）；byTide=true 用 zByTide[tideLevel]（S5 深沟 0..4）。
struct WaterHazard {
    std::string id;
    std::string type;          // "water"（目前仅落水）
    float x0 = 0.0f, x1 = 0.0f;
    float y0 = 0.0f, y1 = 0.0f;
    bool byTide = false;
    float z = 0.0f;
    float zByTide[5] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    float submerge = 0.35f;

    float waterZ(int tideLevel) const
    {
        if (!byTide) return z;
        return zByTide[static_cast<size_t>((tideLevel < 0) ? 0 : (tideLevel > 4 ? 4 : tideLevel))];
    }
};

struct SceneDef {
    std::string id;              // "outdoor", "scene_windmill", ...
    std::string name;
    std::string kind;            // "outdoor" | "indoor"
    std::string file;            // indoor glb filename (relative to export/)
    std::string element;         // fortress element: "wind" | "water" | "fire" | "" (S4-S6 only)
    int sceneGroup = 0;          // 0 = outdoor, 1..6 = indoor (matches DrawItem::sceneGroup)
    std::string entryAnchor;
    std::string exitAnchor;
    float exitRadius = 0.7f;
    std::vector<std::string> checkpoints;
    std::vector<std::string> diaries;
    std::vector<SceneActorDef> actors;
    std::vector<DoorDef> doors;  // outdoor only
    EnvironmentPreset env;       // lighting preset (scenes.json "lighting")
    bool hasKillZ = false;       // 室内可选：低于该高度坠落回检查点（S2 水井竖井 -4.5 / S5 深沟水池 -2.6）
    float killZ = 0.0f;
    std::vector<ColOpening> openings;   // 可选：楼板碰撞开口（升降台/浮台穿越，scenes.json "openings"）
    std::vector<ColPatch> colPatches;   // 可选：碰撞补片（视觉存在但导出 COL 缺失的水平支撑面）
    std::vector<WaterHazard> hazards;   // 可选：水域危险区（落水触发重生）
    std::vector<IgnitableDef> ignitables; // P3：环境可燃点（outdoor / 室内局部坐标）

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

// 是否位于任一水域危险区内（脚底低于水面 submerge 米）；用于落水重生判定（PT-03/PT-05）。
bool waterHazardContains(const SceneDef& def, const glm::vec3& feetPos, int tideLevel);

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

// Per-node / per-prefix opacity control for OVERLAY_* nodes (M1c).
// Alpha 0 hides the node, 1 is fully visible; values in between scale vertex alpha in the blend pass.
// Exact node rules take priority over the longest matching prefix rule.
class OverlayState {
public:
    void clear();
    void setHidden(const std::string& node, bool hidden);
    void setAlpha(const std::string& node, float alpha);
    void setGroupHidden(const std::string& prefix, bool hidden);
    void setGroupAlpha(const std::string& prefix, float alpha);
    float alphaFor(const std::string& node) const;
    void apply(const std::vector<std::string>& overlayNodes, std::vector<float>& out) const;

private:
    std::unordered_map<std::string, float> exact_;
    std::unordered_map<std::string, float> prefixes_;
};

} // namespace game
