// CPU-only static glb metadata scanner (no OpenGL), used by --game-selftest to validate
// scenes.json / parts.json references against the actual models and to exercise real COL meshes.
#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "game/collision.h"

namespace game {

struct GlbAnchorInfo {
    std::string name;
    glm::vec3 world{0.0f};
    glm::vec3 size{0.0f};       // extras.size (Blender axes, metres)
    bool hasSize = false;
    glm::vec3 color{0.0f};      // extras.color converted sRGB hex -> linear RGB
    bool hasColor = false;
    float intensity = 0.0f;
    float radius = 0.0f;
};

struct GlbStaticInfo {
    std::vector<GlbAnchorInfo> anchors;
    std::vector<ColMesh> colMeshes;
    // 室内相机遮挡几何：静态不透明可见结构（排除 COL_/OVERLAY_/PROP_/SEAL_/PART_ 与透明材质），
    // 供无窗口自检复现 GameSession 的相机避障数据。
    std::vector<ColMesh> cameraMeshes;
    std::vector<std::string> partNodes;
    std::vector<std::string> overlayNodes;
    // G7：全部可渲染网格节点名（含 PART_ / OVERLAY_ / 普通装饰节点，排除 COL_ 与 ANCHOR_）。
    // 供道具清单（manifest.json）的显隐类引用（面包组、秧苗、商队、宝箱盖等）做存在性校验。
    std::vector<std::string> meshNodes;
    // G7：网格节点名 → 所属 glb 的 assetId。同一 sceneGroup 里场景原生 glb 与独立道具包 glb 的
    // 节点混排，ItemVisual 显隐必须按真实 assetId 下发，无头自检也据此校验引用归属。
    std::vector<std::pair<std::string, std::string>> nodeAssetIds;
    int blendNodes = 0;         // mesh nodes with an alphaMode=BLEND primitive
    int blendOverlayNodes = 0;  // OVERLAY_* mesh nodes with alphaMode=BLEND (M1c transparent pass)
};

bool scanStaticGlb(const std::filesystem::path& path, const std::string& assetId, int sceneGroup,
                   glm::vec3 place, GlbStaticInfo& out, std::string& error);

// 统计 glTF 中带非白 baseColorFactor 的材质数量（道具包颜色写在材质色里，引擎按此着色）。
int countNonWhiteBaseColorMaterials(const std::filesystem::path& path);

// 蒙皮 glb 摘要（VRoid 村民自检：蒙皮 / 关节 / 内嵌贴图 / morph targets / clip 名）。
struct SkinnedGlbSummary {
    int nodeCount = 0;
    int skinCount = 0;
    int jointCount = 0;
    int imageCount = 0;
    int materialCount = 0;
    int meshNodes = 0;
    int morphPrimitives = 0;
    std::vector<std::string> clipNames;
};

bool scanSkinnedGlbSummary(const std::filesystem::path& path, SkinnedGlbSummary& out);

// filesystem::path → 窄字符串（Windows 按 CP_ACP 转换，供 fopen/cgltf 等窄字符 API 使用；
// libstdc++ 的 path::string() 在 "C" locale 下无法转换中文路径，MSVC STL 则走 CP_ACP——
// 本助手统一两种工具链的行为，cgltf 加载路径一律经此转换）。
std::string narrowPathAcp(const std::filesystem::path& path);

} // namespace game
