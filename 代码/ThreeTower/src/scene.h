// Scene: glTF (.glb) loading for the ThreeTowers assets + OpenGL 4.5 renderer.
// Coordinate convention: everything is rendered in Blender world space
// (X east, Y north, Z up, meters). glTF (Y-up) data is converted with matrix C:
//   C(x, y, z) = (x, -z, y)
//   world = place + C * p_gltf
#pragma once

#include <glad/gl.h>
#include <glm/glm.hpp>

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/collision.h"
#include "game/player_anim.h"
#include "game/vfx.h"

enum class Kind : int { Lit = 0, Grass = 1, Water = 2, Seal = 3 };
// glTF material alphaMode (M1c): opaque pass / alpha-test discard / blended transparent pass.
enum class AlphaMode : unsigned char { Opaque = 0, Mask = 1, Blend = 2 };

// Visibility driver of an item, resolved once at load time from the node / asset name.
enum class ItemTag : unsigned char { Static, Terrain, Grass, River, Character, Enemy, Npc };
enum class OverlayOf : unsigned char { None, Building, Fortress, Enemy };
enum class PartKind : unsigned char { None, Blades, Wheel, Vane, Bridge, Fuel, Sluice };

static const int kBuildings = 3;         // windmill, watermill, beacon
static const int kFortresses = 3;        // windwatch, tidegate, emberhold
static const int kMaxEnemySkins = 8;

// Interleaved vertex layout shared by every mesh (terrain / buildings / grass / river / skinned).
struct Vertex {
    glm::vec3 pos{0.0f};
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
    glm::vec4 color{1.0f};
    glm::vec2 uv0{0.0f};
    glm::vec2 uv1{0.0f};
};

// Per-vertex skin influence (location 5 joints, location 6 weights).
struct SkinVertex {
    glm::vec4 joints{0.0f};
    glm::vec4 weights{1.0f, 0.0f, 0.0f, 0.0f};
};

struct DrawItem {
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;
    GLsizei indexCount = 0;
    Kind kind = Kind::Lit;
    GLuint texture = 0;

    std::string nodeName;       // original glTF node name
    std::string assetId;       // "terrain" | "grass" | "river" | "windmill" | ... | "enemy_knight"
    glm::mat4 baseModel{1.0f};  // world (Blender) matrix of the node (skinned: glTF->Blender axis conversion)
    glm::vec3 pivot{0.0f};      // world pivot of PART_* nodes (for rotate / translate)

    ItemTag tag = ItemTag::Static;
    OverlayOf overlayOf = OverlayOf::None;
    int overlayOwner = 0;       // building index | fortress index | enemy index (see OverlayOf)
    int sealOwner = -1;         // building index for SEAL_* items (lit when that building is clean), -1 otherwise
    PartKind part = PartKind::None;
    float rough = 0.88f;

    bool isOverlay = false;
    bool isPart = false;
    bool isSeal = false;
    bool isProp = false;

    int skinIndex = -1;         // >= 0: skinned by Scene::skins[skinIndex]
    bool hasVColor = false;     // COLOR_0 present -> vertex color drives albedo
    glm::vec3 baseColor{1.0f};  // glTF material baseColorFactor (linear RGB, multiplied into uTint)
    int enemyIndex = -1;        // 0..N-1 for enemy skins, -1 otherwise (viewer preview / legacy)
    glm::vec3 sealColor{1.0f};  // linear RGB, only for SEAL_* items
    int sceneGroup = 0;         // 0 = outdoor, 1..6 = indoor scenes (see scenes.json)
    AlphaMode alphaMode = AlphaMode::Opaque; // opaque / mask (discard) / blend (transparent pass)
    bool blendHasAlpha = false; // any vertex alpha < 0.999: true translucent BLEND (else visually opaque)
    glm::vec3 boundsCenter{0.0f}; // local primitive AABB center (transparent sorting)
    int overlayNode = -1;       // index into Scene::overlayNodes for OVERLAY_* items (per-node control)
};

// ---- skinned mesh (glTF skin + animations) ----
struct AnimChannel {
    int node = 0;
    int path = 0;        // 0 translation, 1 rotation, 2 scale
    int interp = 0;      // 0 linear, 1 step, 2 cubic spline
    int comps = 0;       // 3 (T/S) or 4 (R)
    std::vector<float> times;
    std::vector<float> values;   // per key: comps floats (cubic: 3 * comps)
};

struct AnimClip {
    std::string name;
    float duration = 0.0f;
    bool loop = false;            // *_loop clips wrap; one-shot clips hold their last frame
    std::vector<AnimChannel> channels;
};

// Anchor node parented to a joint: world position is recomputed every pose.
struct BoundAnchor {
    std::string name;
    int node = -1;
    glm::vec3 world{0.0f};
    glm::vec3 extrasSize{0.0f};   // extras.size (Blender axes, metres)
    bool hasSize = false;
    glm::vec3 extrasColor{0.0f};  // extras.color converted sRGB hex -> linear RGB
    bool hasColor = false;
    float extrasIntensity = 0.0f;
    float extrasRadius = 0.0f;
};

// One skinned model instance (skeleton + shared clips + joint palette + placement + playback).
struct SkinnedInstance {
    std::string id;                 // "character" | "enemy_knight" | ...
    std::string sourceFile;
    glm::vec3 place{0.0f};          // Blender world position of the model origin
    float yaw = 0.0f;               // radians around world Z; 0 = facing -Y (south)
    bool isCharacter = false;       // Nexo: textured, clips ordered Idle/Walk/Run
    bool isNpc = false;             // 村庄蒙皮 NPC（按 showBuildings 显隐，不进敌人枚举 / 覆盖层）
    int enemyIndex = -1;            // 0..N-1 for enemies (legacy), -1 otherwise
    int sceneGroup = 0;             // 0 = outdoor, 1..6 = indoor, -1 = always visible (Nexo)
    bool visible = true;            // master visibility (actor list / viewer)
    bool overlayVisible = true;     // per-actor OVERLAY_* visibility keyed by stable actor id (M1b)

    int nodeCount = 0;
    std::vector<int> parent;          // -1 for roots
    std::vector<int> topoOrder;       // parents before children
    std::vector<glm::vec3> defT;
    std::vector<glm::quat> defR;
    std::vector<glm::vec3> defS;
    std::vector<int> joints;          // joint node index per skin slot
    std::vector<glm::mat4> ibm;       // inverse bind matrices (glTF space)

    std::shared_ptr<const std::vector<AnimClip>> clips;

    // playback
    int curClip = 0;
    float curTime = 0.0f;
    float speed = 1.0f;
    bool playing = true;
    bool finished = false;            // one-shot clip reached its last frame
    // 阶段 B：交叉淡入（默认 prevClip=-1 / fade01=1 = 关闭，旧行为完全不变）
    int prevClip = -1;
    float prevTime = 0.0f;
    float prevSpeed = 1.0f;
    float fade01 = 1.0f;              // 1 = 无淡入
    // 阶段 B：上半身叠加层（默认 overlayClip=-1 / weight=0 = 关闭）
    int overlayClip = -1;
    float overlayTime = 0.0f;
    float overlaySpeed = 1.0f;
    float overlayWeight = 0.0f;       // 0 = 关闭
    std::vector<float> upperMask;     // 每节点 0/1；由 J_Bip_C_Spine 子树自动生成
    // 阶段 B：次级摆动（J_Sec_* 轻量弹簧；默认关闭，不影响敌人 / 村民 / 截图）
    bool secondaryEnabled = false;
    game::SecondarySwayCfg secondaryCfg;   // 参数来自 player_anim.json（会话写入）
    std::vector<int> secGroup;             // 每节点：-1 = 非 J_Sec_；否则 SecondaryGroup 索引
    glm::vec3 secPrevPlace{0.0f};
    float secPrevYaw = 0.0f;
    glm::vec3 secPrevVel{0.0f};
    float secPrevYawVel = 0.0f;
    bool secReset = true;
    std::vector<glm::vec3> secSway;     // 每节点弹簧位移（弧度向量，局部轴）
    std::vector<glm::vec3> secSwayVel;
    std::vector<glm::quat> secPrevRot;  // 上一帧世界旋转（Blender 轴）
    std::vector<glm::vec3> secPrevPos;
    // C1：程序化附加姿态（主角翻滚/跳跃/受击/死亡/施法；默认单位变换不影响查看器与截图）
    glm::vec3 animOffset{0.0f};       // 本地偏移（米，Blender 世界轴）
    glm::vec3 animScale{1.0f};        // 本地缩放（绕脚底）
    float animPitch = 0.0f;           // 绕本地右轴（前后倾 / 倒地），弧度
    float animRoll = 0.0f;            // 绕本地前向轴（翻滚），弧度
    float animPivotZ = 0.9f;          // 倾斜/翻滚枢轴高度

    // GPU joint matrices (texture buffer, RGBA32F, 4 texels per matrix)
    GLuint jointTbo = 0;
    GLuint jointTex = 0;
    int jointCount = 0;

    // DrawItems sharing this palette (indices into Scene::items)
    std::vector<int> itemIndices;
    std::vector<BoundAnchor> anchors;

    // stats
    int vertCount = 0;
    int triCount = 0;
    int colTris = 0;
    int morphTargets = 0;
    glm::vec3 boundsMin{0.0f};
    glm::vec3 boundsMax{0.0f};

    // scratch
    std::vector<glm::vec3> curT;
    std::vector<glm::quat> curR;
    std::vector<glm::vec3> curS;
    std::vector<glm::mat4> global;
    std::vector<float> jointBuf;
    std::vector<glm::vec3> blendT;
    std::vector<glm::quat> blendR;
    std::vector<glm::vec3> blendS;
    std::vector<glm::vec3> blendT2;
    std::vector<glm::quat> blendR2;
    std::vector<glm::vec3> blendS2;
    std::vector<glm::quat> secCurRot;

    const std::vector<AnimClip>& animationClips() const
    {
        static const std::vector<AnimClip> empty;
        return clips ? *clips : empty;
    }
    int findClip(const std::string& clipName) const;
    const BoundAnchor* findAnchor(const std::string& anchorName) const;
};

// ---- cached skinned glb parse results (M2: actors sharing one glb reuse parse data + texture) ----
// Immutable CPU-side data parsed from one skinned glb; clip tracks are shared while each
// SkinnedInstance owns its GPU mesh buffers, joint palette and playback state.
struct SkinnedAssetItem {
    std::string nodeName;
    Kind kind = Kind::Lit;
    glm::mat4 localModel{1.0f};     // non-skinned: C * Mg (without place); skinned: C
    bool isOverlay = false, isPart = false, isSeal = false, isProp = false;
    bool hasVColor = false;
    glm::vec3 baseColor{1.0f};      // glTF material baseColorFactor (linear RGB)
    bool hasTexture = false;        // multi-image atlas: this material references a baseColor texture
    AlphaMode alphaMode = AlphaMode::Opaque;
    bool blendHasAlpha = false;
    bool skinned = false;
    std::vector<Vertex> verts;
    std::vector<uint32_t> indices;
    std::vector<SkinVertex> skin;
};
struct SkinnedAssetAnchor {
    std::string name;
    int node = -1;
    glm::vec3 extrasSize{0.0f};
    bool hasSize = false;
    glm::vec3 extrasColor{0.0f};
    bool hasColor = false;
    float extrasIntensity = 0.0f;
    float extrasRadius = 0.0f;
};
struct SkinnedAsset {
    int nodeCount = 0;
    std::vector<std::string> nodeNames;   // 阶段 B：按节点索引记录名字（upperMask / J_Sec_ 分组）
    std::vector<int> parent, topoOrder;
    std::vector<glm::vec3> defT;
    std::vector<glm::quat> defR;
    std::vector<glm::vec3> defS;
    std::vector<int> joints;
    std::vector<glm::mat4> ibm;
    int jointCount = 0;
    std::shared_ptr<const std::vector<AnimClip>> clips;
    std::vector<SkinnedAssetAnchor> anchors;
    std::vector<SkinnedAssetItem> items;
    int vertCount = 0, triCount = 0, colTris = 0, morphTargets = 0, skinnedItems = 0;
    int nodesStatic = 0, nodesOverlay = 0, nodesPart = 0, nodesSeal = 0, nodesProp = 0, nodesCol = 0;
    int nodesAnchor = 0;
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f};
    GLuint texture = 0;             // shared embedded texture (owned by SceneRenderer::cachedTextures_)
};

struct Anchor {
    std::string name;
    std::string assetId;
    glm::vec3 world{0.0f};
    int sceneGroup = 0;         // 0 = outdoor, 1..6 = indoor scene
    glm::vec3 extrasSize{0.0f}; // extras.size (Blender axes, metres)
    bool hasSize = false;
    glm::vec3 extrasColor{0.0f}; // extras.color converted sRGB hex -> linear RGB
    bool hasColor = false;
    float extrasIntensity = 0.0f;
    float extrasRadius = 0.0f;
};

struct AssetSummary {
    std::string id;
    std::string displayName;
    std::string file;
    glm::vec3 place{0.0f};
    int nodesTotal = 0;
    int nodesStatic = 0;   // plain body nodes
    int nodesOverlay = 0;
    int nodesCol = 0;
    int nodesAnchor = 0;
    int nodesPart = 0;
    int nodesSeal = 0;
    int nodesProp = 0;
    int drawItems = 0;
    int tris = 0;         // triangles uploaded for rendering (COL_* excluded)
    int colTris = 0;      // triangles inside COL_* collision proxies (not rendered)
    glm::vec3 sealColor{1.0f};
};

struct Scene {
    std::vector<DrawItem> items;
    std::vector<Anchor> anchors;            // static glb anchors (fixed world positions)
    std::vector<game::ColMesh> colMeshes;   // COL_* collision proxies (world space)
    // 室内相机遮挡几何：静态不透明可见结构（墙 / 地板 / 屋顶 / 楼梯等，排除覆盖层 / 道具 / 部件 / 透明件）
    std::vector<game::ColMesh> cameraMeshes;
    std::vector<std::string> overlayNodes;  // unique OVERLAY_* node names (static glb assets)
    std::unordered_map<std::string, int> overlayNodeIndex;
    std::vector<AssetSummary> assets;
    std::unordered_map<std::string, int> assetById;
    std::vector<GLuint> ownedTextures;

    std::vector<SkinnedInstance> skins;     // skinned model instances (character + enemies)
    std::unordered_map<std::string, int> skinById;
    bool hasCharacter = false;
    int charSkin = -1;                      // index into skins for the player (Nexo)

    const Anchor* findAnchor(int group, const std::string& anchorName) const;
    const Anchor* findAnchor(const std::string& anchorName) const;
};

// Per-frame transform delta of one indoor PART_* node (rendering side; collision synced separately).
struct PartPose {
    std::string node;
    glm::mat4 delta{1.0f};
};

static const int kMaxPointLights = 16;
static_assert(kMaxPointLights >= 16, "M1c: point light cap must be at least 16");

// Per-item / per-actor tint + emissive override (M1c; matched by node name, asset id or skin id).
struct NodeTint {
    std::string key;
    glm::vec3 tint{1.0f, 1.0f, 1.0f};
    glm::vec3 emissive{0.0f, 0.0f, 0.0f};
};

// M2: independent additive glow sprites (projectiles / channel / hit particles); not counted
// against the 16 point-light slots. Default empty -> viewer / --selftest unchanged.
struct GlowSprite {
    glm::vec3 pos{0.0f};
    glm::vec3 color{1.0f};   // linear RGB (added)
    float size = 0.5f;       // world-space billboard size (m)
};

// M2: per-asset / per-node visibility + opacity override for static items (e.g. Shade variants).
// nodeName empty = applies to every item of the asset. Default empty -> unchanged.
struct ItemVisual {
    std::string assetId;
    std::string nodeName;
    bool visible = true;
    float alpha = 1.0f;
    // M3: 覆盖静态 item 的世界位姿（usePlace=true 时生效；如移动的 Shade 静态资产）。
    bool usePlace = false;
    glm::vec3 place{0.0f};
    float yaw = 0.0f;
};

// M4：程序化水面片（水面不在室内模型里，由引擎按 ANCHOR_water_* 放置；透明 pass 绘制）。
struct WaterPlane {
    glm::vec3 center{0.0f};    // 水面中心（Blender 世界坐标）
    glm::vec2 halfSize{1.0f};  // XY 半宽 / 半长
    glm::vec3 color{0.16f, 0.42f, 0.66f};   // 线性 RGB
    float alpha = 0.60f;
};

// Per-frame state driving visibility, lighting, shadows and part animation.
struct FrameState {
    glm::mat4 viewProj{1.0f};
    glm::vec3 camPos{0.0f, -50.0f, 40.0f};
    float time = 0.0f;

    // ---- lighting ----
    glm::vec3 sunDir{0.42f, 0.50f, 0.76f};       // direction TOWARD the sun (Blender world)
    glm::vec3 sunColor{2.6f, 2.3f, 1.9f};        // sun radiance (linear HDR)
    glm::vec3 skyColor{0.34f, 0.42f, 0.55f};     // hemisphere ambient (up)
    glm::vec3 groundColor{0.16f, 0.15f, 0.14f};  // hemisphere ambient (down)
    glm::vec3 fogColor{0.58f, 0.62f, 0.68f};     // distance fog (linear HDR)
    float fogDensity = 0.00048f;                 // distance fog density (M1c: per-scene preset)
    glm::vec3 skyTop{0.20f, 0.36f, 0.62f};
    glm::vec3 skyHorizon{0.72f, 0.80f, 0.88f};

    bool shadowsEnabled = true;
    glm::mat4 shadowVP{1.0f};                    // light view-projection (ortho)

    GLuint targetFbo = 0;                        // HDR target to restore after the shadow pass
    int viewportW = 1280, viewportH = 720;
    float glowPxPerMeter = 800.0f;               // for point-sprite fire glows

    // ---- point lights (braziers / beacon flame) ----
    int lightCount = 0;
    glm::vec3 lightPos[kMaxPointLights];
    glm::vec3 lightColor[kMaxPointLights];       // rgb premultiplied by intensity
    float lightRadius[kMaxPointLights];
    float lightGlowSize[kMaxPointLights];        // world-space billboard size (0 = no sprite)

    bool showTerrain = true;
    bool showGrass = true;
    bool showRiver = true;
    bool showBuildings = true;

    // three buildings: false = corrupted (default), true = liberated/clean (windmill, watermill, beacon)
    bool clean[kBuildings] = {false, false, false};
    // D4：宝珠已取得（封印已破：SEAL_* 点亮）但守护者尚未击败（OVERLAY_* 仍显示、可动件未启动）
    bool sealBroken[kBuildings] = {false, false, false};
    // three fortresses: show OVERLAY_* pollution layers (windwatch, tidegate, emberhold)
    bool corrupt[kFortresses] = {true, true, true};

    // enemies (skinned): master switch + legacy per-preview-enemy overlay array.
    // Game actors use SkinnedInstance::overlayVisible (stable actor id) instead.
    bool showEnemies = true;
    bool enemyOverlay[kMaxEnemySkins] = {true, true, true, true, true, true, true, true};

    // scene framework (M1b): only items of this scene group are drawn (player = always visible).
    int activeSceneGroup = 0;
    std::vector<PartPose> partPoses;   // indoor PART_* pose deltas for the active scene

    // M1c rendering controls:
    std::vector<float> overlayAlpha;   // opacity factor per Scene::overlayNodes entry (0 = hidden; empty = 1)
    std::vector<NodeTint> nodeTints;   // per-item / per-actor tint + emissive overrides
    std::vector<GlowSprite> glowSprites;   // M2 additive glow sprites (empty = none)
    std::vector<game::VfxSprite> vfxSprites;   // 世界空间纹理公告板特效（默认空，不影响 viewer/selftest）
    std::vector<game::VfxBeam> vfxBeams;       // 世界空间带状光束特效（默认空）
    std::vector<game::VfxGlyph> vfxGlyphs;     // P5：法阵 glyph（4 层 512×512 独立纹理数组；默认空）
    std::vector<game::VfxRibbon> vfxRibbons;   // P5：世界空间折线 Ribbon（默认空）
    std::vector<ItemVisual> itemVisuals;   // M2 static item visibility / alpha overrides
    std::vector<WaterPlane> waterPlanes;   // M4 procedural water surfaces (empty = none)

    int tideLevel = 1;

    // G3：草地局部风向 / 阵风加强 / 焦化与燃烧格 uniform（默认值严格保持查看器原公式输出不变）。
    static constexpr int kMaxGrassCharSpots = 24;
    glm::vec2 grassWindDir{0.94f, 0.34f};
    float grassGust = 0.0f;
    int grassCharCount = 0;
    glm::vec4 grassCharSpots[kMaxGrassCharSpots]{}; // xy 世界坐标，z 半径，w 类型（1 焦土/湿暗，2 燃烧余烬）          // 0..4, bridge rises at level == 2

    // G9：污染色阶（0 = 洁净）与热扭曲热源（世界坐标 xyz + 强度；默认取 0 / 空，查看器与旧自检逐像素不变）。
    float pollutionGrade = 0.0f;
    std::vector<glm::vec4> heatPoints;

    float angleWindmill = 0.0f; // radians, PART_Blades around world Y (Blender)
    float angleWatermill = 0.0f;// radians, PART_Wheel around world X
    float angleVane = 0.0f;     // radians, PART_Vane around world Z

    // ---- character (Nexo) ----
    bool showCharacter = true;
};

class SceneRenderer {
public:
    bool init(std::string& err);
    // G10（F5）：先编译链接全部新 program，全部成功才替换旧 program；失败保留旧 program 并写 err。
    bool reloadShaders(std::string& err);
    void shutdown();
    // Deletes GPU objects owned by the Scene (item VAOs, textures, joint textures).
    // Call before shutdown() while the GL context is still alive.
    void releaseScene(Scene& scene);

    // Loads a static .glb, creates GPU buffers for its renderable nodes, appends to scene.
    // place is the landmark position in Blender world coords; sceneGroup comes from scenes.json
    // (0 = outdoor, 1..6 = indoor scenes).
    bool loadGlb(Scene& scene, const std::string& assetId, const std::string& displayName,
                 const std::string& path, glm::vec3 place, glm::vec3 sealColor, int sceneGroup,
                 std::string& err);

    // Loads a skinned, animated glb (one or more skinned mesh nodes sharing one skin, clips,
    // optional embedded texture) as a new SkinnedInstance placed at `place`.
    // Returns the skin index or -1 on failure.
    int loadSkinned(Scene& scene, const std::string& id, const std::string& path,
                    glm::vec3 place, bool isCharacter, std::string& err, bool isNpc = false);

    // Nexo convenience wrapper: loadSkinned(..., id "character", place (0,0,10), isCharacter).
    bool loadCharacter(Scene& scene, const std::string& path, std::string& err);

    // 加载 资源/特效/ 下 14 张世界空间特效贴图（CC0）为 2D 纹理数组；缺失的文件用程序化光斑兜底。
    bool loadVfxTextures(const std::string& dir, std::string& err);
    // P5：生成并上传 4 层 512×512 程序化法阵 glyph 纹理数组（独立于 256×256 VFX 数组）。
    bool loadGlyphTextures(std::string& err);

    // Clips / posing
    static void play(SkinnedInstance& in, const std::string& clipName, bool restart = false);
    void poseSkinned(SkinnedInstance& in);              // sample curClip @ curTime -> joint palette + anchors
    void updateSkinned(SkinnedInstance& in, float dt);  // advance curTime, then poseSkinned
    // 阶段 B：清空次级摆动状态（重生 / 切场景 / 传送时调用，避免甩飞）。
    void resetSecondary(SkinnedInstance& in);

    // Samples clip `clipIndex` at `time` (wrapped) for the character, computes joint matrices, uploads to GPU.
    void updateCharacter(Scene& scene, int clipIndex, float time);

    void draw(Scene& scene, const FrameState& st);

    int lastDrawnTris = 0; // stats from last draw()
    int lastDrawnItems = 0;

private:
    struct MainUniforms {
        GLint viewProj = -1, model = -1, mode = -1, time = -1, skinned = -1, useVColor = -1, jointMat = -1;
        GLint tex = -1, useTex = -1, sealColor = -1, sealIntensity = -1, camPos = -1, fogColor = -1, rough = -1;
        GLint fogDensity = -1, alphaMode = -1, overlayAlpha = -1, tint = -1, emissive = -1;
        GLint sunDir = -1, sunColor = -1, skyColor = -1, groundColor = -1;
        GLint shadowMap = -1, shadowVP = -1, shadowOn = -1;
        GLint lightCount = -1, lightPos = -1, lightColor = -1, lightRadius = -1;
        GLint grassWindDir = -1, grassGust = -1, grassCharCount = -1, grassCharSpots = -1;
    };
    struct SkyUniforms { GLint invViewProj = -1, sunDir = -1, sunColor = -1, skyTop = -1, skyHorizon = -1; };
    struct ShadowUniforms { GLint lightVP = -1, model = -1, skinned = -1, jointMat = -1; };
    struct GlowUniforms { GLint viewProj = -1, pxPerMeter = -1; };
    struct VfxUniforms { GLint viewProj = -1, texArray = -1; };

    bool buildPrograms(std::string& err);
    bool buildProgramSet(std::vector<GLuint>& programs, MainUniforms& mainU, SkyUniforms& skyU,
                         ShadowUniforms& shadowU, GlowUniforms& glowU, VfxUniforms& vfxU,
                         std::string& err);
    void drawShadowPass(Scene& scene, const FrameState& st);
    void drawSkyPass(const FrameState& st);
    void drawScenePass(Scene& scene, const FrameState& st, bool shadowOn);
    void drawTransparentPass(Scene& scene, const FrameState& st, bool shadowOn);
    void drawVfxPass(const FrameState& st);
    void drawRibbonPass(const FrameState& st);
    void drawGlyphPass(const FrameState& st);
    void drawGlowPass(const FrameState& st);
    const SkinnedAsset* getSkinnedAsset(const std::string& path, std::string& err);

    std::vector<GLuint> programs_;   // 0 main, 1 sky, 2 shadow, 3 glow
    MainUniforms mainU_;
    SkyUniforms skyU_;
    ShadowUniforms shadowU_;
    GlowUniforms glowU_;
    std::vector<GLuint> buffers_;
    GLuint skyVao_ = 0;
    std::unordered_map<std::string, SkinnedAsset> skinnedAssets_;   // path -> cached parse result
    std::vector<GLuint> cachedTextures_;                            // textures owned by skinnedAssets_

    // shadow map
    GLuint shadowFbo_ = 0, shadowTex_ = 0;
    int shadowSize_ = 4096;

    // fire glow point sprites (dynamic, rebuilt each frame)
    GLuint glowVao_ = 0, glowVbo_ = 0;
    // 世界空间 VFX：纹理数组 + 动态四边形缓冲
    GLuint vfxTexArray_ = 0;
    GLuint vfxVao_ = 0, vfxVbo_ = 0;
    GLuint glyphTexArray_ = 0;
    VfxUniforms vfxU_;
    // M4 water plane unit quad (XY plane, scaled/translated per WaterPlane)
    GLuint waterVao_ = 0, waterVbo_ = 0, waterEbo_ = 0;
};

glm::mat4 gltfToWorldMatrix();

// 阶段 B：纯 CPU 的次级摆动单步推进（不触碰 GL）。poseSkinnedInternal 与无窗口自检共用；
// 调用前 in.global 须已完成基础姿态，in.place / in.yaw 为本帧根位姿。
void advanceSecondarySway(SkinnedInstance& in, float dt);
