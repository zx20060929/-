// CPU-only static glb metadata scanner (no OpenGL), used by --game-selftest to validate
// scenes.json / parts.json references against the actual models and to exercise real COL meshes.
#pragma once

#include <filesystem>
#include <string>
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
    std::vector<std::string> partNodes;
    std::vector<std::string> overlayNodes;
    int blendNodes = 0;         // mesh nodes with an alphaMode=BLEND primitive
    int blendOverlayNodes = 0;  // OVERLAY_* mesh nodes with alphaMode=BLEND (M1c transparent pass)
};

bool scanStaticGlb(const std::filesystem::path& path, const std::string& assetId, int sceneGroup,
                   glm::vec3 place, GlbStaticInfo& out, std::string& error);

// filesystem::path → 窄字符串（Windows 按 CP_ACP 转换，供 fopen/cgltf 等窄字符 API 使用；
// libstdc++ 的 path::string() 在 "C" locale 下无法转换中文路径，MSVC STL 则走 CP_ACP——
// 本助手统一两种工具链的行为，cgltf 加载路径一律经此转换）。
std::string narrowPathAcp(const std::filesystem::path& path);

} // namespace game
