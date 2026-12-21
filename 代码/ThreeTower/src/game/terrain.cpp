#include "game/terrain.h"

#include "game/json.h"

#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <limits>
#include <vector>

namespace game {

namespace {

bool readFileBytes(const std::filesystem::path& path, std::vector<unsigned char>& out, std::string& error)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "cannot open heightmap: " + path.filename().string(); return false; }
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size <= 0 || size > 64ll * 1024ll * 1024ll) {
        error = "heightmap size invalid: " + path.filename().string();
        return false;
    }
    in.seekg(0, std::ios::beg);
    out.resize(static_cast<std::size_t>(size));
    if (!in.read(reinterpret_cast<char*>(out.data()), size)) {
        error = "heightmap read failed: " + path.filename().string();
        return false;
    }
    return true;
}

bool readNumber(const json::Value* obj, const char* key, double& out)
{
    if (!obj) return false;
    const json::Value* v = obj->find(key);
    if (!v || !v->isNumber()) return false;
    out = v->number;
    return true;
}

} // namespace

bool Terrain::load(const std::filesystem::path& metaPath, std::string& error)
{
    error.clear();
    raw_.clear();
    landmarks_.clear();
    width_ = height_ = 0;

    json::Value root;
    if (!json::parseFile(metaPath, root, error)) return false;
    if (!root.isObject()) { error = "terrain meta: root must be an object"; return false; }

    const json::Value* bounds = root.find("bounds");
    const json::Value* hm = root.find("height_map");
    if (!bounds || !bounds->isObject()) { error = "terrain meta: missing 'bounds' object"; return false; }
    if (!hm || !hm->isObject()) { error = "terrain meta: missing 'height_map' object"; return false; }

    double xmin = 0, xmax = 0, ymin = 0, ymax = 0;
    if (!readNumber(bounds, "xmin", xmin) || !readNumber(bounds, "xmax", xmax) ||
        !readNumber(bounds, "ymin", ymin) || !readNumber(bounds, "ymax", ymax)) {
        error = "terrain meta: bounds requires xmin/xmax/ymin/ymax numbers";
        return false;
    }
    if (!(xmax > xmin) || !(ymax > ymin)) { error = "terrain meta: bounds are empty"; return false; }

    double mWidth = 0, mHeight = 0, zmin = 0, zmax = 0;
    if (!readNumber(hm, "width", mWidth) || !readNumber(hm, "height", mHeight) ||
        !readNumber(hm, "zmin", zmin) || !readNumber(hm, "zmax", zmax)) {
        error = "terrain meta: height_map requires width/height/zmin/zmax numbers";
        return false;
    }
    const json::Value* fileValue = hm->find("file");
    if (!fileValue || !fileValue->isString() || fileValue->string.empty()) {
        error = "terrain meta: height_map.file missing";
        return false;
    }
    if (mWidth < 2 || mHeight < 2 || mWidth > 8192 || mHeight > 8192) {
        error = "terrain meta: height_map dimensions out of range";
        return false;
    }
    if (!(zmax > zmin)) { error = "terrain meta: zmax must be > zmin"; return false; }

    const std::filesystem::path pngPath = metaPath.parent_path() / std::filesystem::path(fileValue->string);
    std::vector<unsigned char> bytes;
    if (!readFileBytes(pngPath, bytes, error)) return false;

    int w = 0, h = 0, comp = 0;
    stbi_us* pixels = stbi_load_16_from_memory(bytes.data(), static_cast<int>(bytes.size()), &w, &h, &comp, 1);
    if (!pixels) {
        error = "heightmap decode failed (expect 16-bit PNG): " + pngPath.filename().string() + " (" +
                (stbi_failure_reason() ? stbi_failure_reason() : "unknown") + ")";
        return false;
    }
    const bool dimsOk = (w == static_cast<int>(mWidth) && h == static_cast<int>(mHeight));
    if (!dimsOk) {
        stbi_image_free(pixels);
        error = "heightmap size mismatch: image " + std::to_string(w) + "x" + std::to_string(h) +
                " vs meta " + std::to_string(static_cast<int>(mWidth)) + "x" + std::to_string(static_cast<int>(mHeight));
        return false;
    }
    raw_.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h));
    for (std::size_t i = 0; i < raw_.size(); ++i) raw_[i] = static_cast<std::uint16_t>(pixels[i]);
    stbi_image_free(pixels);

    width_ = w;
    height_ = h;
    xmin_ = static_cast<float>(xmin);
    xmax_ = static_cast<float>(xmax);
    ymin_ = static_cast<float>(ymin);
    ymax_ = static_cast<float>(ymax);
    zmin_ = static_cast<float>(zmin);
    zmax_ = static_cast<float>(zmax);
    zScale_ = (zmax_ - zmin_) / 65535.0f;

    // Optional landmarks (used for default spawn and later for navigation).
    if (const json::Value* lm = root.find("landmarks"); lm && lm->isArray()) {
        for (const json::Value& item : lm->array) {
            if (!item.isObject()) continue;
            const json::Value* id = item.find("id");
            if (!id || !id->isString()) continue;
            Landmark mark;
            mark.id = id->string;
            if (const json::Value* name = item.find("name"); name && name->isString()) mark.name = name->string;
            mark.x = static_cast<float>(item.find("x") ? item.find("x")->numberOr(0.0) : 0.0);
            mark.y = static_cast<float>(item.find("y") ? item.find("y")->numberOr(0.0) : 0.0);
            double z = 0.0;
            if (!readNumber(&item, "z_spec", z) && !readNumber(&item, "z_actual", z)) z = heightAt(mark.x, mark.y);
            mark.z = static_cast<float>(z);
            mark.radius = static_cast<float>(item.find("radius") ? item.find("radius")->numberOr(0.0) : 0.0);
            landmarks_.push_back(std::move(mark));
        }
    }
    return true;
}

float Terrain::sampleRaw(int col, int row) const
{
    const std::size_t idx = static_cast<std::size_t>(row) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(col);
    return zmin_ + static_cast<float>(raw_[idx]) * zScale_;
}

float Terrain::heightAt(float x, float y) const
{
    if (raw_.empty() || width_ < 2 || height_ < 2) return 0.0f;
    const float cx = std::clamp(x, xmin_, xmax_);
    const float cy = std::clamp(y, ymin_, ymax_);
    const float fx = (cx - xmin_) / (xmax_ - xmin_) * float(width_ - 1);
    const float fy = (ymax_ - cy) / (ymax_ - ymin_) * float(height_ - 1);
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    x0 = std::clamp(x0, 0, width_ - 2);
    y0 = std::clamp(y0, 0, height_ - 2);
    const float tx = fx - float(x0);
    const float ty = fy - float(y0);
    const float v00 = sampleRaw(x0, y0);
    const float v10 = sampleRaw(x0 + 1, y0);
    const float v01 = sampleRaw(x0, y0 + 1);
    const float v11 = sampleRaw(x0 + 1, y0 + 1);
    const float top = v00 + (v10 - v00) * tx;
    const float bottom = v01 + (v11 - v01) * tx;
    return top + (bottom - top) * ty;
}

glm::vec3 Terrain::normalAt(float x, float y) const
{
    const float d = 0.5f;
    const float dzdx = (heightAt(x + d, y) - heightAt(x - d, y)) / (2.0f * d);
    const float dzdy = (heightAt(x, y + d) - heightAt(x, y - d)) / (2.0f * d);
    return glm::normalize(glm::vec3(-dzdx, -dzdy, 1.0f));
}

float Terrain::slopeDegAt(float x, float y) const
{
    const glm::vec3 n = normalAt(x, y);
    const float nz = std::clamp(n.z, -1.0f, 1.0f);
    return glm::degrees(std::acos(nz));
}

bool Terrain::raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, float& outT) const
{
    if (!loaded() || width_ < 2 || height_ < 2) return false;
    if (maxDist <= 0.0f) return false;
    const float len = glm::length(dir);
    if (len < 1.0e-8f) return false;
    const glm::vec3 d = dir / len;

    const float f0 = origin.z - heightAt(origin.x, origin.y);
    if (f0 <= 0.0f) {
        outT = 0.0f;
        return true;
    }
    // 起点在地表上方且射线不向下：高度场无法被从上方穿入。
    if (d.z >= 0.0f) return false;

    const float kStep = 0.25f;
    const int kBisect = 8;
    float tPrev = 0.0f;
    while (tPrev < maxDist) {
        const float tNext = std::min(tPrev + kStep, maxDist);
        const glm::vec3 p = origin + d * tNext;
        if (!inBounds(p.x, p.y)) return false;   // 超出高度场范围：视为未命中
        const float fNext = p.z - heightAt(p.x, p.y);
        if (fNext <= 0.0f) {
            float lo = tPrev;   // f(lo) > 0
            float hi = tNext;   // f(hi) <= 0
            for (int i = 0; i < kBisect; ++i) {
                const float mid = 0.5f * (lo + hi);
                const glm::vec3 pm = origin + d * mid;
                const float fm = pm.z - heightAt(pm.x, pm.y);
                if (fm > 0.0f) lo = mid;
                else hi = mid;
            }
            outT = 0.5f * (lo + hi);
            return (outT >= 0.0f && outT <= maxDist);
        }
        tPrev = tNext;
        if (tNext >= maxDist) break;
    }
    return false;
}

const Landmark* Terrain::findLandmark(const std::string& id) const
{
    for (const Landmark& l : landmarks_)
        if (l.id == id) return &l;
    return nullptr;
}

} // namespace game
