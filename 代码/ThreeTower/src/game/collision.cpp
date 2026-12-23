#include "game/collision.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace game {

namespace {

glm::vec3 closestPointOnTriangle(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b,
                                 const glm::vec3& c)
{
    const glm::vec3 ab = b - a;
    const glm::vec3 ac = c - a;
    // 退化三角形（面积近零）：返回离 p 最近的顶点，避免后续 1/(va+vb+vc) 除零。
    const glm::vec3 nrm = glm::cross(ab, ac);
    if (glm::dot(nrm, nrm) < 1.0e-12f) {
        const glm::vec3 pa = p - a, pb = p - b, pc = p - c;
        const float da = glm::dot(pa, pa), db = glm::dot(pb, pb), dc = glm::dot(pc, pc);
        if (db < da && db <= dc) return b;
        if (dc < da && dc < db) return c;
        return a;
    }
    const glm::vec3 ap = p - a;
    const float d1 = glm::dot(ab, ap);
    const float d2 = glm::dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;

    const glm::vec3 bp = p - b;
    const float d3 = glm::dot(ab, bp);
    const float d4 = glm::dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return b;

    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
        const float v = d1 / (d1 - d3);
        return a + ab * v;
    }

    const glm::vec3 cp = p - c;
    const float d5 = glm::dot(ab, cp);
    const float d6 = glm::dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return c;

    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
        const float w = d2 / (d2 - d6);
        return a + ac * w;
    }

    const float va = d3 * d6 - d4 * d5;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
        const float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return b + (c - b) * w;
    }

    const float denom = 1.0f / (va + vb + vc);
    const float v = vb * denom;
    const float w = vc * denom;
    return a + ab * v + ac * w;
}

// Splits a convex polygon by axis-aligned plane (axis 0 = x, 1 = y) at value v into lo/hi sides.
void splitPolyAxis(const std::vector<glm::vec3>& in, int axis, float v, std::vector<glm::vec3>& lo,
                   std::vector<glm::vec3>& hi)
{
    lo.clear();
    hi.clear();
    const size_t n = in.size();
    for (size_t i = 0; i < n; ++i) {
        const glm::vec3& a = in[i];
        const glm::vec3& b = in[(i + 1) % n];
        const float da = a[axis] - v;
        const float db = b[axis] - v;
        const bool inLoA = da <= 1.0e-5f;
        const bool inLoB = db <= 1.0e-5f;
        const bool inHiA = da >= -1.0e-5f;
        const bool inHiB = db >= -1.0e-5f;
        if (inLoA) lo.push_back(a);
        if (inHiA) hi.push_back(a);
        if ((da < -1.0e-5f && db > 1.0e-5f) || (da > 1.0e-5f && db < -1.0e-5f)) {
            const float t = da / (da - db);
            const glm::vec3 p = a + (b - a) * t;
            lo.push_back(p);
            hi.push_back(p);
        }
    }
}

// Appends `tri` with the opening rectangle removed (triangles outside the rect pass through).
void appendTriMinusRect(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c,
                        const ColOpening& op, std::vector<glm::vec3>& out)
{
    const float minX = std::min(a.x, std::min(b.x, c.x));
    const float maxX = std::max(a.x, std::max(b.x, c.x));
    const float minY = std::min(a.y, std::min(b.y, c.y));
    const float maxY = std::max(a.y, std::max(b.y, c.y));
    if (maxX <= op.x0 + 1.0e-5f || minX >= op.x1 - 1.0e-5f || maxY <= op.y0 + 1.0e-5f ||
        minY >= op.y1 - 1.0e-5f) {
        out.push_back(a);
        out.push_back(b);
        out.push_back(c);
        return;
    }
    std::vector<std::vector<glm::vec3>> polys;
    polys.push_back({a, b, c});
    // Subdivide by the 4 rectangle boundary lines so each piece lies wholly inside or outside the rect.
    const float lines[4][2] = {{0.0f, op.x0}, {0.0f, op.x1}, {1.0f, op.y0}, {1.0f, op.y1}};
    for (int li = 0; li < 4; ++li) {
        const int axis = static_cast<int>(lines[li][0]);
        const float v = lines[li][1];
        std::vector<std::vector<glm::vec3>> next;
        for (const auto& poly : polys) {
            std::vector<glm::vec3> lo, hi;
            splitPolyAxis(poly, axis, v, lo, hi);
            if (lo.size() >= 3) next.push_back(std::move(lo));
            if (hi.size() >= 3) next.push_back(std::move(hi));
        }
        polys.swap(next);
    }
    for (const auto& poly : polys) {
        if (poly.size() < 3) continue;
        glm::vec3 centroid(0.0f);
        for (const glm::vec3& p : poly) centroid += p;
        centroid /= static_cast<float>(poly.size());
        if (centroid.x > op.x0 + 1.0e-5f && centroid.x < op.x1 - 1.0e-5f &&
            centroid.y > op.y0 + 1.0e-5f && centroid.y < op.y1 - 1.0e-5f) {
            continue;   // inside the opening: drop
        }
        for (size_t i = 1; i + 1 < poly.size(); ++i) {
            out.push_back(poly[0]);
            out.push_back(poly[i]);
            out.push_back(poly[i + 1]);
        }
    }
}

void appendQuadTris(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2,
                    const glm::vec3& p3, std::vector<glm::vec3>& out)
{
    out.push_back(p0); out.push_back(p1); out.push_back(p2);
    out.push_back(p0); out.push_back(p2); out.push_back(p3);
}

// 资源冻结修正（S3 scene_beacon.glb 原导出的 Wall_Inner / Railing 碰撞与玩法冲突，
// 资产本身不改动，载入碰撞时替换这两个非动态 COL 节点的三角）：
// 1) Wall_Inner 原导出为 4 面方筒（外接角半径 11.31m，斜向墙外留 3m 空气墙），
//    替换为 24 边形圆筒（内顶点半径 7.99m，贴合可见 r=8m 塔壁）。
std::vector<glm::vec3> buildBeaconWallInnerTris()
{
    std::vector<glm::vec3> tris;
    constexpr int sides = 24;
    const float pi = 3.14159265358979323846f;
    const float ri = 7.92f / std::cos(pi / sides);
    const float ro = 8.4f / std::cos(pi / sides);
    const float z0 = 0.0f, z1 = 36.0f;
    for (int i = 0; i < sides; ++i) {
        const int j = (i + 1) % sides;
        const float ai = 2.0f * pi * static_cast<float>(i) / static_cast<float>(sides);
        const float aj = 2.0f * pi * static_cast<float>(j) / static_cast<float>(sides);
        const glm::vec3 in0(ri * std::cos(ai), ri * std::sin(ai), z0);
        const glm::vec3 in1(ri * std::cos(ai), ri * std::sin(ai), z1);
        const glm::vec3 out0(ro * std::cos(ai), ro * std::sin(ai), z0);
        const glm::vec3 out1(ro * std::cos(ai), ro * std::sin(ai), z1);
        const glm::vec3 in0j(ri * std::cos(aj), ri * std::sin(aj), z0);
        const glm::vec3 in1j(ri * std::cos(aj), ri * std::sin(aj), z1);
        const glm::vec3 out0j(ro * std::cos(aj), ro * std::sin(aj), z0);
        const glm::vec3 out1j(ro * std::cos(aj), ro * std::sin(aj), z1);
        appendQuadTris(in0, out0, out0j, in0j, tris);       // bottom ring
        appendQuadTris(out0, out1, out1j, out0j, tris);     // outer wall
        appendQuadTris(out1, in1, in1j, out1j, tris);       // top ring
        appendQuadTris(in1, in0, in0j, in1j, tris);         // inner wall
    }
    return tris;
}

float beaconTurnZ(int k, float aDeg)
{
    if (k < 3) {
        if (aDeg <= 150.0f) return 9.0f * static_cast<float>(k) + 6.0f * (aDeg + 90.0f) / 240.0f;
        if (aDeg <= 195.0f) return 9.0f * static_cast<float>(k) + 6.0f;
        return 9.0f * static_cast<float>(k) + 6.0f + 3.0f * (aDeg - 195.0f) / 75.0f;
    }
    if (aDeg <= 42.0f) return 27.0f + 5.8f * (aDeg + 90.0f) / 132.0f;
    constexpr float plat4 = 32.8f;
    if (aDeg <= 198.0f) return plat4;
    return plat4 + 3.2f * (aDeg - 198.0f) / 72.0f;
}

// 2) Railing 原导出为 z=-0.1..36m 贯穿全塔的 5 边形圆筒，在每层平台内部形成无可见物体的
//    全高空气墙并挡住跨空洞射向火盆 01 的火球。替换为贴合可见扶手的低护栏：
//    螺旋坡道内侧 r=4.82（高 ~1m）、二/三层平台内侧弧 r=3.3 与径向连接件、四层平台与顶部梯井护栏；
//    一层平台内侧（150..195°）不设碰撞护栏，使楼梯处火球可跨中央空洞命中火盆 01。
std::vector<glm::vec3> buildBeaconRailingTris()
{
    std::vector<glm::vec3> tris;
    auto pol = [](float r, float deg, float z) {
        const float rad = glm::radians(deg);
        return glm::vec3(r * std::cos(rad), r * std::sin(rad), z);
    };
    auto railArc = [&](float r, float a0, float a1, auto zfun, float step) {
        const int n = std::max(1, static_cast<int>(std::ceil(std::fabs(a1 - a0) / step)));
        for (int i = 0; i < n; ++i) {
            const float aa = a0 + (a1 - a0) * static_cast<float>(i) / static_cast<float>(n);
            const float ab = a0 + (a1 - a0) * static_cast<float>(i + 1) / static_cast<float>(n);
            const float za = zfun(aa), zb = zfun(ab);
            appendQuadTris(pol(r, aa, za - 0.15f), pol(r, ab, zb - 0.15f),
                           pol(r, ab, zb + 1.05f), pol(r, aa, za + 1.05f), tris);
        }
    };
    auto railRadial = [&](float ang, float r0, float r1, float zb, float zt) {
        appendQuadTris(pol(r0, ang, zb), pol(r1, ang, zb), pol(r1, ang, zt), pol(r0, ang, zt), tris);
    };

    struct RampSpan { int k; float a0, a1; };
    const RampSpan spans[] = {
        {0, -90.0f, 150.0f}, {0, 195.0f, 270.0f},
        {1, -90.0f, 150.0f}, {1, 195.0f, 270.0f},
        {2, -90.0f, 150.0f}, {2, 195.0f, 270.0f},
        {3, -90.0f, 42.0f},  {3, 198.0f, 270.0f},
    };
    for (const RampSpan& s : spans)
        railArc(4.82f, s.a0, s.a1, [&](float a) { return beaconTurnZ(s.k, a); }, 6.0f);

    for (int k = 1; k < 3; ++k) {
        const float zt = 9.0f * static_cast<float>(k) + 6.0f;
        railArc(3.3f, 150.0f, 195.0f, [zt](float) { return zt; }, 5.0f);
        railRadial(150.0f, 3.3f, 4.82f, zt - 0.15f, zt + 1.05f);
        railRadial(195.0f, 3.3f, 4.82f, zt - 0.15f, zt + 1.05f);
    }

    constexpr float plat4 = 32.8f;
    railArc(3.3f, 42.0f, 72.0f, [](float) { return plat4; }, 5.0f);
    railArc(3.3f, 168.0f, 198.0f, [](float) { return plat4; }, 5.0f);
    railRadial(42.0f, 3.3f, 4.82f, plat4 - 0.15f, plat4 + 1.05f);
    railRadial(198.0f, 3.3f, 4.82f, plat4 - 0.15f, plat4 + 1.05f);

    // 顶部梯井石沿低护栏（沿 z=35.90 基准，顶约 36.95m）。
    railArc(4.76f, 209.0f, 267.0f, [](float) { return 35.90f; }, 5.0f);
    railRadial(209.0f, 4.69f, 8.15f, 35.75f, 36.95f);
    return tris;
}

} // namespace

bool legacyBakedColPart(const std::string& assetId, const std::string& nodeName)
{
    if (assetId != "scene_watermill") return false;
    return nodeName == "COL_PART_WatermillInt_FloatPlatform" ||
           nodeName == "COL_PART_WatermillInt_FloatCrate" ||
           nodeName == "COL_PART_WatermillInt_Door_Core";
}

void CollisionWorld::clear()
{
    tris_.clear();
    meshNames_.clear();
    partSlotByName_.clear();
    partDeltas_.clear();
    partEnabled_.clear();
    sceneGroup_ = 0;
    patchMeshIndex_ = -1;
}

int CollisionWorld::dynamicTriangleCount() const
{
    int n = 0;
    for (const Tri& t : tris_)
        if (t.partSlot >= 0) ++n;
    return n;
}

void CollisionWorld::build(const std::vector<ColMesh>& meshes, int sceneGroup,
                           const std::vector<ColOpening>& openings,
                           const std::vector<ColPatch>& patches)
{
    clear();
    sceneGroup_ = sceneGroup;
    for (const ColMesh& mesh : meshes) {
        if (mesh.sceneGroup != sceneGroup) continue;
        int slot = -1;
        if (mesh.isPart && !mesh.partName.empty()) {
            auto it = partSlotByName_.find(mesh.partName);
            if (it == partSlotByName_.end()) {
                slot = static_cast<int>(partDeltas_.size());
                partSlotByName_[mesh.partName] = slot;
                partDeltas_.push_back(glm::mat4(1.0f));
                partEnabled_.push_back(true);
            } else {
                slot = it->second;
            }
        }
        const int meshIndex = static_cast<int>(meshNames_.size());
        meshNames_.push_back(mesh.nodeName);
        // Collect openings targeting this COL mesh.
        std::vector<const ColOpening*> meshOpenings;
        for (const ColOpening& op : openings)
            if (op.colNode == mesh.nodeName) meshOpenings.push_back(&op);
        // 资源冻结修正：S3 烽火塔两个静态 COL 节点在运行时替换（不修改 glb 资产本身）。
        std::vector<glm::vec3> overrideTris;
        const std::vector<glm::vec3>* srcTris = &mesh.tris;
        if (!mesh.isPart && mesh.nodeName == "COL_BeaconInt_Wall_Inner") {
            overrideTris = buildBeaconWallInnerTris();
            srcTris = &overrideTris;
        } else if (!mesh.isPart && mesh.nodeName == "COL_BeaconInt_Railing") {
            overrideTris = buildBeaconRailingTris();
            srcTris = &overrideTris;
        }
        const size_t n = srcTris->size() / 3;
        for (size_t i = 0; i < n; ++i) {
            const glm::vec3& a = (*srcTris)[i * 3 + 0];
            const glm::vec3& b = (*srcTris)[i * 3 + 1];
            const glm::vec3& c = (*srcTris)[i * 3 + 2];
            std::vector<glm::vec3> pieces;
            if (meshOpenings.empty()) {
                pieces = {a, b, c};
            } else {
                pieces = {a, b, c};
                for (const ColOpening* op : meshOpenings) {
                    std::vector<glm::vec3> next;
                    next.reserve(pieces.size());
                    for (size_t k = 0; k + 2 < pieces.size(); k += 3)
                        appendTriMinusRect(pieces[k], pieces[k + 1], pieces[k + 2], *op, next);
                    pieces.swap(next);
                }
            }
            for (size_t k = 0; k + 2 < pieces.size(); k += 3) {
                Tri t;
                t.a = pieces[k];
                t.b = pieces[k + 1];
                t.c = pieces[k + 2];
                t.partSlot = slot;
                t.meshIndex = meshIndex;
                tris_.push_back(t);
            }
        }
    }

    // 运行期碰撞补片：每块补片 = 固定高度水平矩形（两块三角面，法线朝 +Z）。
    if (!patches.empty()) {
        const int patchMesh = static_cast<int>(meshNames_.size());
        patchMeshIndex_ = patchMesh;
        meshNames_.push_back("COL_PATCH");
        for (const ColPatch& p : patches) {
            if (!(p.x0 < p.x1) || !(p.y0 < p.y1)) continue;
            const glm::vec3 v0(p.x0, p.y0, p.z);
            const glm::vec3 v1(p.x1, p.y0, p.z);
            const glm::vec3 v2(p.x1, p.y1, p.z);
            const glm::vec3 v3(p.x0, p.y1, p.z);
            Tri a;
            a.a = v0; a.b = v1; a.c = v2;
            a.partSlot = -1;
            a.meshIndex = patchMesh;
            tris_.push_back(a);
            Tri b;
            b.a = v0; b.b = v2; b.c = v3;
            b.partSlot = -1;
            b.meshIndex = patchMesh;
            tris_.push_back(b);
        }
    }
}

bool CollisionWorld::setPartDelta(const std::string& partName, const glm::mat4& delta)
{
    auto it = partSlotByName_.find(partName);
    if (it == partSlotByName_.end()) return false;
    partDeltas_[static_cast<size_t>(it->second)] = delta;
    return true;
}

void CollisionWorld::clearPartDeltas()
{
    for (glm::mat4& m : partDeltas_) m = glm::mat4(1.0f);
}

bool CollisionWorld::setPartEnabled(const std::string& partName, bool enabled)
{
    auto it = partSlotByName_.find(partName);
    if (it == partSlotByName_.end()) return false;
    const size_t slot = static_cast<size_t>(it->second);
    if (slot >= partEnabled_.size()) return false;
    partEnabled_[slot] = enabled;
    return true;
}

bool CollisionWorld::isPartEnabled(const std::string& partName) const
{
    auto it = partSlotByName_.find(partName);
    if (it == partSlotByName_.end()) return false;
    const size_t slot = static_cast<size_t>(it->second);
    if (slot >= partEnabled_.size()) return false;
    return partEnabled_[slot];
}

bool CollisionWorld::isTriEnabled(const Tri& t) const
{
    if (t.partSlot < 0) return true;
    const size_t slot = static_cast<size_t>(t.partSlot);
    if (slot >= partEnabled_.size()) return true;
    return partEnabled_[slot];
}

const glm::mat4& CollisionWorld::deltaFor(const Tri& t) const
{
    static const glm::mat4 kIdentity(1.0f);
    if (t.partSlot < 0 || static_cast<size_t>(t.partSlot) >= partDeltas_.size()) return kIdentity;
    return partDeltas_[static_cast<size_t>(t.partSlot)];
}

void CollisionWorld::worldTri(const Tri& t, glm::vec3& a, glm::vec3& b, glm::vec3& c) const
{
    if (t.partSlot < 0) {
        a = t.a;
        b = t.b;
        c = t.c;
        return;
    }
    const glm::mat4& m = deltaFor(t);
    a = glm::vec3(m * glm::vec4(t.a, 1.0f));
    b = glm::vec3(m * glm::vec4(t.b, 1.0f));
    c = glm::vec3(m * glm::vec4(t.c, 1.0f));
}

glm::vec3 CollisionWorld::triNormal(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) const
{
    return glm::cross(b - a, c - a);
}

bool CollisionWorld::groundAt(float x, float y, float zMin, float zMax, float& outZ,
                              glm::vec3& outNormal) const
{
    bool found = false;
    float bestZ = -std::numeric_limits<float>::infinity();
    glm::vec3 bestNormal(0.0f, 0.0f, 1.0f);

    for (const Tri& t : tris_) {
        if (!isTriEnabled(t)) continue;
        glm::vec3 a, b, c;
        worldTri(t, a, b, c);
        const glm::vec3 n = triNormal(a, b, c);
        if (std::fabs(n.z) < 1.0e-6f) continue;   // vertical face: no surface height

        // XY projection barycentric test (point inside triangle, small edge tolerance).
        const float denom = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (std::fabs(denom) < 1.0e-7f) continue;
        const float u = ((x - a.x) * (c.y - a.y) - (c.x - a.x) * (y - a.y)) / denom;
        const float v = ((b.x - a.x) * (y - a.y) - (x - a.x) * (b.y - a.y)) / denom;
        const float kEps = 1.0e-5f;
        if (u < -kEps || v < -kEps || u + v > 1.0f + kEps) continue;

        const float z = a.z - (n.x * (x - a.x) + n.y * (y - a.y)) / n.z;
        if (z < zMin || z > zMax) continue;
        if (z > bestZ) {
            bestZ = z;
            found = true;
            const float len = glm::length(n);
            bestNormal = (len > 1.0e-8f) ? (n / len) : glm::vec3(0.0f, 0.0f, 1.0f);
            if (bestNormal.z < 0.0f) bestNormal = -bestNormal;
        }
    }

    if (!found) return false;
    outZ = bestZ;
    outNormal = bestNormal;
    return true;
}

bool CollisionWorld::raycastDown(float x, float y, float zMax, float zMin, float& outZ) const
{
    glm::vec3 n;
    return groundAt(x, y, zMin, zMax, outZ, n);
}

bool CollisionWorld::raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, float& outT) const
{
    bool hit = false;
    float best = maxDist;
    for (const Tri& t : tris_) {
        if (!isTriEnabled(t)) continue;
        glm::vec3 a, b, c;
        worldTri(t, a, b, c);
        const glm::vec3 e1 = b - a;
        const glm::vec3 e2 = c - a;
        const glm::vec3 p = glm::cross(dir, e2);
        const float det = glm::dot(e1, p);
        if (std::fabs(det) < 1.0e-8f) continue;
        const float invDet = 1.0f / det;
        const glm::vec3 tv = origin - a;
        const float u = glm::dot(tv, p) * invDet;
        if (u < -1.0e-5f || u > 1.0f + 1.0e-5f) continue;
        const glm::vec3 q = glm::cross(tv, e1);
        const float v = glm::dot(dir, q) * invDet;
        if (v < -1.0e-5f || u + v > 1.0f + 1.0e-5f) continue;
        const float tt = glm::dot(e2, q) * invDet;
        if (tt > 0.05f && tt < best) {
            best = tt;
            hit = true;
        }
    }
    if (hit) outT = best;
    return hit;
}

bool CollisionWorld::raycastHit(const glm::vec3& origin, const glm::vec3& dir, float maxDist,
                                RayHit& out) const
{
    bool hit = false;
    float best = maxDist;
    int bestPart = -1;
    int bestMesh = -1;
    glm::vec3 bestNormal(0.0f, 0.0f, 1.0f);
    for (const Tri& t : tris_) {
        if (!isTriEnabled(t)) continue;
        glm::vec3 a, b, c;
        worldTri(t, a, b, c);
        const glm::vec3 e1 = b - a;
        const glm::vec3 e2 = c - a;
        const glm::vec3 p = glm::cross(dir, e2);
        const float det = glm::dot(e1, p);
        if (std::fabs(det) < 1.0e-8f) continue;
        const float invDet = 1.0f / det;
        const glm::vec3 tv = origin - a;
        const float u = glm::dot(tv, p) * invDet;
        if (u < -1.0e-5f || u > 1.0f + 1.0e-5f) continue;
        const glm::vec3 q = glm::cross(tv, e1);
        const float v = glm::dot(dir, q) * invDet;
        if (v < -1.0e-5f || u + v > 1.0f + 1.0e-5f) continue;
        const float tt = glm::dot(e2, q) * invDet;
        if (tt > 0.05f && tt < best) {
            const glm::vec3 n = glm::cross(e1, e2);
            const float len2 = glm::dot(n, n);
            if (len2 < 1.0e-12f) continue;   // degenerate triangle: no usable normal
            best = tt;
            bestNormal = n / std::sqrt(len2);
            bestPart = t.partSlot;
            bestMesh = t.meshIndex;
            hit = true;
        }
    }
    if (!hit) return false;
    out.t = best;
    out.point = origin + dir * best;
    out.normal = bestNormal;
    out.partSlot = bestPart;
    if (bestMesh >= 0 && static_cast<size_t>(bestMesh) < meshNames_.size())
        out.nodeName = meshNames_[static_cast<size_t>(bestMesh)];
    else
        out.nodeName.clear();
    return true;
}

bool CollisionWorld::segmentHit(const glm::vec3& a, const glm::vec3& b, RayHit& out) const
{
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1.0e-6f) return false;
    return raycastHit(a, d / len, len, out);
}

bool CollisionWorld::overlapSphere(const glm::vec3& center, float radius) const
{
    if (radius <= 0.0f) return false;
    const float r2 = radius * radius;
    for (const Tri& t : tris_) {
        if (!isTriEnabled(t)) continue;
        glm::vec3 a, b, c;
        worldTri(t, a, b, c);
        const glm::vec3 closest = closestPointOnTriangle(center, a, b, c);
        const glm::vec3 d = center - closest;
        if (glm::dot(d, d) < r2) return true;
    }
    return false;
}

bool CollisionWorld::resolveCapsule(glm::vec3& pos, float radius, float height, glm::vec3& vel,
                                    bool grounded, bool& hitCeiling) const
{
    hitCeiling = false;
    if (tris_.empty()) return false;
    const float kEps = 1.0e-4f;
    const float kBottom = radius;
    const float kMid = height * 0.5f;
    const float kTop = std::max(height - radius, radius + 0.05f);
    const float offsetZ[3] = {kBottom, kMid, kTop};

    bool anyContact = false;
    for (int pass = 0; pass < 3; ++pass) {
        bool any = false;
        for (const Tri& t : tris_) {
            if (!isTriEnabled(t)) continue;
            // 碰撞补片只作地面支撑（groundAt / 落地判定）；不参与胶囊推离，避免踩在台地边缘时
            // 被水平面法线顶起或抖动（高台边缘阻挡由 PlayerController 的台阶检查负责）。
            if (t.meshIndex == patchMeshIndex_) continue;
            glm::vec3 a, b, c;
            worldTri(t, a, b, c);
            for (int si = 0; si < 3; ++si) {
                const glm::vec3 center = pos + glm::vec3(0.0f, 0.0f, offsetZ[si]);
                const glm::vec3 closest = closestPointOnTriangle(center, a, b, c);
                const glm::vec3 d = center - closest;
                const float dist2 = glm::dot(d, d);
                if (dist2 >= radius * radius) continue;
                glm::vec3 normal;
                float dist = 0.0f;
                if (dist2 > 1.0e-12f) {
                    dist = std::sqrt(dist2);
                    normal = d / dist;
                } else {
                    const glm::vec3 tn = triNormal(a, b, c);
                    const float len2 = glm::dot(tn, tn);
                    if (len2 < 1.0e-12f) continue;   // 退化三角形：无法确定推离方向
                    glm::vec3 n = tn / std::sqrt(len2);
                    if (n.z < 0.0f) n = -n;
                    normal = n;
                    dist = 0.0f;
                }
                const float push = radius - dist;
                if (push <= 0.0f) continue;

                // While grounded the ground snap owns floor contacts; ignore them here.
                if (si == 0 && grounded && normal.z > 0.55f) continue;

                if (si == 2 && normal.z < -0.55f) {
                    if (vel.z > 0.0f) vel.z = 0.0f;
                    hitCeiling = true;
                }
                const glm::vec3 move = normal * (push + kEps);
                pos += move;
                any = true;
                anyContact = true;
            }
        }
        if (!any) break;
    }
    return anyContact;
}

} // namespace game
