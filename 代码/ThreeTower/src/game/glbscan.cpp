#include "game/glbscan.h"

#include "game/json.h"

#include <cgltf.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <cmath>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace game {

namespace {

bool startsWith(const std::string& s, const char* prefix)
{
    return s.rfind(prefix, 0) == 0;
}

glm::mat4 gltfToWorldMatrix()
{
    glm::mat4 c(1.0f);
    c[0] = glm::vec4(1, 0, 0, 0);
    c[1] = glm::vec4(0, 0, 1, 0);
    c[2] = glm::vec4(0, -1, 0, 0);
    c[3] = glm::vec4(0, 0, 0, 1);
    return c;
}

const cgltf_accessor* findAttr(const cgltf_primitive* prim, cgltf_attribute_type type, int index)
{
    for (cgltf_size i = 0; i < prim->attributes_count; ++i) {
        const cgltf_attribute& a = prim->attributes[i];
        if (a.type == type && a.index == index) return a.data;
    }
    return nullptr;
}

float srgbToLinear(float c)
{
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

bool parseHexColor(const std::string& hex, glm::vec3& out)
{
    if (hex.size() != 7 || hex[0] != '#') return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    int v[6];
    for (int i = 0; i < 6; ++i) {
        v[i] = nibble(hex[static_cast<size_t>(i + 1)]);
        if (v[i] < 0) return false;
    }
    out.r = srgbToLinear(static_cast<float>(v[0] * 16 + v[1]) / 255.0f);
    out.g = srgbToLinear(static_cast<float>(v[2] * 16 + v[3]) / 255.0f);
    out.b = srgbToLinear(static_cast<float>(v[4] * 16 + v[5]) / 255.0f);
    return true;
}

void parseExtras(const cgltf_node* node, GlbAnchorInfo& a)
{
    if (!node->extras.data || node->extras.data[0] == '\0') return;
    json::Value ex;
    std::string jerr;
    if (!json::parse(node->extras.data, ex, jerr) || !ex.isObject()) return;
    if (const json::Value* size = ex.find("size")) {
        if (size->isArray() && size->array.size() == 3 && size->array[0].isNumber() &&
            size->array[1].isNumber() && size->array[2].isNumber()) {
            a.size = glm::vec3(static_cast<float>(size->array[0].number),
                               static_cast<float>(size->array[1].number),
                               static_cast<float>(size->array[2].number));
            a.hasSize = true;
        }
    }
    if (const json::Value* color = ex.find("color")) {
        if (color->isString() && parseHexColor(color->string, a.color)) a.hasColor = true;
    }
    if (const json::Value* intensity = ex.find("intensity")) {
        if (intensity->isNumber()) a.intensity = static_cast<float>(intensity->number);
    }
    if (const json::Value* radius = ex.find("radius")) {
        if (radius->isNumber()) a.radius = static_cast<float>(radius->number);
    }
}

} // namespace

// Windows：cgltf 走 fopen(ANSI/ACP)。libstdc++ 的 path::string() 在 "C" locale 下无法转换
// 中文名（产生乱码），而 MSVC STL 走 CP_ACP。这里显式按 CP_ACP 转换，两种工具链行为一致。
std::string narrowPathAcp(const std::filesystem::path& path)
{
#ifdef _WIN32
    const std::wstring w = path.wstring();
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0,
                                      nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_ACP, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr,
                        nullptr);
    return out;
#else
    return path.string();
#endif
}

bool scanStaticGlb(const std::filesystem::path& path, const std::string& assetId, int sceneGroup,
                   glm::vec3 place, GlbStaticInfo& out, std::string& error)
{
    error.clear();
    out = GlbStaticInfo{};
    cgltf_options options = {};
    cgltf_data* data = nullptr;
    const std::string narrowPath = narrowPathAcp(path);
    if (cgltf_parse_file(&options, narrowPath.c_str(), &data) != cgltf_result_success || !data) {
        error = "cgltf_parse_file failed: " + path.filename().string();
        return false;
    }
    if (cgltf_load_buffers(&options, data, narrowPath.c_str()) != cgltf_result_success) {
        cgltf_free(data);
        error = "cgltf_load_buffers failed: " + path.filename().string();
        return false;
    }

    const glm::mat4 C = gltfToWorldMatrix();
    const glm::mat4 Tplace = glm::translate(glm::mat4(1.0f), place);
    std::vector<int> matAlpha(data->materials_count, 0);
    for (cgltf_size mi = 0; mi < data->materials_count; ++mi) {
        const cgltf_alpha_mode am = data->materials[mi].alpha_mode;
        matAlpha[static_cast<size_t>(mi)] = am == cgltf_alpha_mode_blend ? 2 : (am == cgltf_alpha_mode_mask ? 1 : 0);
    }
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* node = &data->nodes[ni];
        const std::string name = node->name ? node->name : "";
        if (name.empty()) continue;
        if (node->mesh) {
            bool hasBlend = false;
            for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
                const cgltf_material* mat = node->mesh->primitives[pi].material;
                if (!mat) continue;
                const cgltf_size mi = static_cast<cgltf_size>(mat - data->materials);
                if (mi < matAlpha.size() && matAlpha[mi] == 2) hasBlend = true;
            }
            if (hasBlend) {
                ++out.blendNodes;
                if (startsWith(name, "OVERLAY_")) ++out.blendOverlayNodes;
            }
            if (!startsWith(name, "COL_")) {
                out.meshNodes.push_back(name);
                out.nodeAssetIds.emplace_back(name, assetId);
            }
        }
        if (startsWith(name, "ANCHOR_")) {
            float gm[16];
            cgltf_node_transform_world(node, gm);
            const glm::mat4 Mg = glm::make_mat4(gm);
            const glm::vec3 pLocal = glm::vec3(Mg[3][0], Mg[3][1], Mg[3][2]);
            GlbAnchorInfo a;
            a.name = name;
            a.world = place + glm::vec3(C * glm::vec4(pLocal, 1.0f));
            parseExtras(node, a);
            out.anchors.push_back(std::move(a));
            continue;
        }
        if (startsWith(name, "PART_")) out.partNodes.push_back(name);
        if (startsWith(name, "OVERLAY_")) out.overlayNodes.push_back(name);
        // 室内相机遮挡：静态不透明可见结构网格（墙 / 地板 / 屋顶 / 楼梯等）。
        if (node->mesh && sceneGroup != 0 && !startsWith(name, "COL_") && !startsWith(name, "OVERLAY_") &&
            !startsWith(name, "PROP_") && !startsWith(name, "SEAL_") && !startsWith(name, "PART_")) {
            float cgm[16];
            cgltf_node_transform_world(node, cgm);
            const glm::mat4 cMg = glm::make_mat4(cgm);
            const glm::mat4 cmodel = Tplace * C * cMg;
            ColMesh cam;
            cam.nodeName = name;
            cam.assetId = assetId;
            cam.sceneGroup = sceneGroup;
            cam.pivot = glm::vec3(cmodel * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
                const cgltf_primitive* prim = &node->mesh->primitives[pi];
                if (prim->material) {
                    const cgltf_size mi = static_cast<cgltf_size>(prim->material - data->materials);
                    if (mi < matAlpha.size() && matAlpha[mi] == 2) continue;   // 跳过半透明件
                }
                const cgltf_accessor* aPos = findAttr(prim, cgltf_attribute_type_position, 0);
                if (!aPos || aPos->count == 0) continue;
                std::vector<glm::vec3> verts(static_cast<size_t>(aPos->count));
                for (cgltf_size vi = 0; vi < aPos->count; ++vi) {
                    float p[3] = {0, 0, 0};
                    cgltf_accessor_read_float(aPos, vi, p, 3);
                    const glm::vec4 w = cmodel * glm::vec4(p[0], p[1], p[2], 1.0f);
                    verts[static_cast<size_t>(vi)] = glm::vec3(w);
                }
                std::vector<uint32_t> indices;
                if (prim->indices) {
                    indices.resize(static_cast<size_t>(prim->indices->count));
                    for (cgltf_size ii = 0; ii < prim->indices->count; ++ii)
                        indices[static_cast<size_t>(ii)] =
                            static_cast<uint32_t>(cgltf_accessor_read_index(prim->indices, ii));
                } else {
                    indices.resize(static_cast<size_t>(aPos->count));
                    for (cgltf_size ii = 0; ii < aPos->count; ++ii)
                        indices[static_cast<size_t>(ii)] = static_cast<uint32_t>(ii);
                }
                const size_t triCount = indices.size() / 3;
                cam.tris.reserve(cam.tris.size() + triCount * 3);
                for (size_t ti = 0; ti < triCount; ++ti) {
                    const uint32_t i0 = indices[ti * 3 + 0];
                    const uint32_t i1 = indices[ti * 3 + 1];
                    const uint32_t i2 = indices[ti * 3 + 2];
                    if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) continue;
                    cam.tris.push_back(verts[i0]);
                    cam.tris.push_back(verts[i1]);
                    cam.tris.push_back(verts[i2]);
                }
            }
            if (!cam.tris.empty()) out.cameraMeshes.push_back(std::move(cam));
        }
        if (!startsWith(name, "COL_") || !node->mesh) continue;

        float gm[16];
        cgltf_node_transform_world(node, gm);
        glm::mat4 Mg = glm::make_mat4(gm);
        // 资源冻结修正：scene_watermill 的 3 个 COL_PART_* 把平移反向烘焙进了顶点，加倍平移还原。
        if (legacyBakedColPart(assetId, name)) {
            Mg[3][0] *= 2.0f;
            Mg[3][1] *= 2.0f;
            Mg[3][2] *= 2.0f;
        }
        const glm::mat4 model = Tplace * C * Mg;

        ColMesh cm;
        cm.nodeName = name;
        cm.assetId = assetId;
        cm.sceneGroup = sceneGroup;
        cm.isPart = startsWith(name, "COL_PART_");
        if (cm.isPart) cm.partName = name.substr(4);   // strip "COL_"
        cm.pivot = glm::vec3(model * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));

        for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
            const cgltf_primitive* prim = &node->mesh->primitives[pi];
            const cgltf_accessor* aPos = findAttr(prim, cgltf_attribute_type_position, 0);
            if (!aPos || aPos->count == 0) continue;
            std::vector<glm::vec3> verts(static_cast<size_t>(aPos->count));
            for (cgltf_size vi = 0; vi < aPos->count; ++vi) {
                float p[3] = {0, 0, 0};
                cgltf_accessor_read_float(aPos, vi, p, 3);
                const glm::vec4 w = model * glm::vec4(p[0], p[1], p[2], 1.0f);
                verts[static_cast<size_t>(vi)] = glm::vec3(w);
            }
            std::vector<uint32_t> indices;
            if (prim->indices) {
                indices.resize(static_cast<size_t>(prim->indices->count));
                for (cgltf_size ii = 0; ii < prim->indices->count; ++ii)
                    indices[static_cast<size_t>(ii)] = static_cast<uint32_t>(cgltf_accessor_read_index(prim->indices, ii));
            } else {
                indices.resize(static_cast<size_t>(aPos->count));
                for (cgltf_size ii = 0; ii < aPos->count; ++ii) indices[static_cast<size_t>(ii)] = static_cast<uint32_t>(ii);
            }
            const size_t triCount = indices.size() / 3;
            cm.tris.reserve(cm.tris.size() + triCount * 3);
            for (size_t ti = 0; ti < triCount; ++ti) {
                const uint32_t i0 = indices[ti * 3 + 0];
                const uint32_t i1 = indices[ti * 3 + 1];
                const uint32_t i2 = indices[ti * 3 + 2];
                if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) continue;
                cm.tris.push_back(verts[i0]);
                cm.tris.push_back(verts[i1]);
                cm.tris.push_back(verts[i2]);
            }
        }
        out.colMeshes.push_back(std::move(cm));
    }

    cgltf_free(data);
    return true;
}

int countNonWhiteBaseColorMaterials(const std::filesystem::path& path)
{
    cgltf_options options = {};
    cgltf_data* data = nullptr;
    const std::string narrowPath = narrowPathAcp(path);
    if (cgltf_parse_file(&options, narrowPath.c_str(), &data) != cgltf_result_success || !data) return 0;
    int count = 0;
    for (cgltf_size mi = 0; mi < data->materials_count; ++mi) {
        const cgltf_material& m = data->materials[mi];
        if (!m.has_pbr_metallic_roughness) continue;
        const float* c = m.pbr_metallic_roughness.base_color_factor;
        if (std::fabs(c[0] - 1.0f) > 1.0e-3f || std::fabs(c[1] - 1.0f) > 1.0e-3f || std::fabs(c[2] - 1.0f) > 1.0e-3f)
            ++count;
    }
    cgltf_free(data);
    return count;
}

bool scanSkinnedGlbSummary(const std::filesystem::path& path, SkinnedGlbSummary& out)
{
    out = SkinnedGlbSummary{};
    cgltf_options options = {};
    cgltf_data* data = nullptr;
    const std::string narrowPath = narrowPathAcp(path);
    if (cgltf_parse_file(&options, narrowPath.c_str(), &data) != cgltf_result_success || !data) return false;
    out.nodeCount = static_cast<int>(data->nodes_count);
    out.skinCount = static_cast<int>(data->skins_count);
    out.jointCount = data->skins_count > 0 ? static_cast<int>(data->skins[0].joints_count) : 0;
    out.imageCount = static_cast<int>(data->images_count);
    out.materialCount = static_cast<int>(data->materials_count);
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* n = &data->nodes[ni];
        if (!n->mesh || !n->skin) continue;
        ++out.meshNodes;
        for (cgltf_size pi = 0; pi < n->mesh->primitives_count; ++pi)
            if (n->mesh->primitives[pi].targets_count > 0) ++out.morphPrimitives;
    }
    for (cgltf_size ai = 0; ai < data->animations_count; ++ai) {
        const cgltf_animation* a = &data->animations[ai];
        out.clipNames.emplace_back(a->name ? a->name : "");
    }
    cgltf_free(data);
    return true;
}

} // namespace game
