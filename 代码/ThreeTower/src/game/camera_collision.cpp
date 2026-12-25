#include "game/camera_collision.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace game {

namespace {

constexpr int kLeafSize = 4;

glm::vec3 closestPointOnTri(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b,
                            const glm::vec3& c)
{
    const glm::vec3 ab = b - a;
    const glm::vec3 ac = c - a;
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

bool aabbHit(const glm::vec3& bmin, const glm::vec3& bmax, const glm::vec3& origin,
             const glm::vec3& invDir, float maxDist)
{
    float tmin = 0.0f;
    float tmax = maxDist;
    for (int i = 0; i < 3; ++i) {
        const float o = origin[i];
        const float d = invDir[i];
        if (std::fabs(d) < 1.0e-12f) {
            if (o < bmin[i] || o > bmax[i]) return false;
            continue;
        }
        float t1 = (bmin[i] - o) * d;
        float t2 = (bmax[i] - o) * d;
        if (t1 > t2) std::swap(t1, t2);
        tmin = std::max(tmin, t1);
        tmax = std::min(tmax, t2);
        if (tmin > tmax) return false;
    }
    return true;
}

float aabbPointDistSq(const glm::vec3& bmin, const glm::vec3& bmax, const glm::vec3& p)
{
    float d2 = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float v = p[i];
        if (v < bmin[i]) d2 += (bmin[i] - v) * (bmin[i] - v);
        else if (v > bmax[i]) d2 += (v - bmax[i]) * (v - bmax[i]);
    }
    return d2;
}

} // namespace

void CameraCollision::clear()
{
    tris_.clear();
    centroids_.clear();
    nodes_.clear();
    meshNames_.clear();
}

int CameraCollision::buildNode(int start, int count, std::vector<int>& order)
{
    const int idx = static_cast<int>(nodes_.size());
    nodes_.push_back(Node{});
    glm::vec3 bmin(std::numeric_limits<float>::max());
    glm::vec3 bmax(std::numeric_limits<float>::lowest());
    glm::vec3 cmin(bmin), cmax(bmax);
    for (int i = 0; i < count; ++i) {
        const Tri& t = tris_[static_cast<size_t>(order[static_cast<size_t>(start + i)])];
        bmin = glm::min(bmin, glm::min(t.a, glm::min(t.b, t.c)));
        bmax = glm::max(bmax, glm::max(t.a, glm::max(t.b, t.c)));
        const glm::vec3 c = centroids_[static_cast<size_t>(order[static_cast<size_t>(start + i)])];
        cmin = glm::min(cmin, c);
        cmax = glm::max(cmax, c);
    }
    nodes_[static_cast<size_t>(idx)].bmin = bmin;
    nodes_[static_cast<size_t>(idx)].bmax = bmax;
    nodes_[static_cast<size_t>(idx)].start = start;
    nodes_[static_cast<size_t>(idx)].count = count;
    if (count <= kLeafSize) return idx;

    const glm::vec3 ext = cmax - cmin;
    const int axis = (ext.x >= ext.y && ext.x >= ext.z) ? 0 : (ext.y >= ext.z ? 1 : 2);
    const int mid = count / 2;
    std::nth_element(order.begin() + start, order.begin() + start + mid,
                     order.begin() + start + count,
                     [&](int lhs, int rhs) { return centroids_[static_cast<size_t>(lhs)][axis] <
                                                    centroids_[static_cast<size_t>(rhs)][axis]; });
    const int left = buildNode(start, mid, order);
    const int right = buildNode(start + mid, count - mid, order);
    nodes_[static_cast<size_t>(idx)].left = left;
    nodes_[static_cast<size_t>(idx)].right = right;
    return idx;
}

void CameraCollision::build(const std::vector<ColMesh>& meshes, int sceneGroup)
{
    clear();
    for (const ColMesh& m : meshes) {
        if (m.sceneGroup != sceneGroup) continue;
        if (m.tris.size() < 3) continue;
        const int meshIndex = static_cast<int>(meshNames_.size());
        meshNames_.push_back(m.nodeName);
        for (size_t i = 0; i + 2 < m.tris.size(); i += 3) {
            Tri t;
            t.a = m.tris[i];
            t.b = m.tris[i + 1];
            t.c = m.tris[i + 2];
            t.meshIndex = meshIndex;
            tris_.push_back(t);
            centroids_.push_back((t.a + t.b + t.c) / 3.0f);
        }
    }
    if (tris_.empty()) return;
    std::vector<int> order(tris_.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
    nodes_.reserve(tris_.size() * 2);
    buildNode(0, static_cast<int>(order.size()), order);
    // 以 order 重排三角形，使叶子节点在数组中连续。
    std::vector<Tri> reordered(tris_.size());
    std::vector<glm::vec3> reorderedCentroids(tris_.size());
    for (size_t i = 0; i < order.size(); ++i) {
        reordered[i] = tris_[static_cast<size_t>(order[i])];
        reorderedCentroids[i] = centroids_[static_cast<size_t>(order[i])];
    }
    tris_.swap(reordered);
    centroids_.swap(reorderedCentroids);
}

bool CameraCollision::raycastHit(const glm::vec3& origin, const glm::vec3& dir, float maxDist,
                                 RayHit& out) const
{
    if (nodes_.empty() || maxDist <= 0.0f) return false;
    auto invComponent = [](float v) { return std::fabs(v) > 1.0e-12f ? 1.0f / v : 0.0f; };
    const glm::vec3 invDir(invComponent(dir.x), invComponent(dir.y), invComponent(dir.z));

    bool hit = false;
    float best = maxDist;
    int bestMesh = -1;
    glm::vec3 bestNormal(0.0f, 0.0f, 1.0f);
    int stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp > 0) {
        const Node& n = nodes_[static_cast<size_t>(stack[--sp])];
        if (!aabbHit(n.bmin, n.bmax, origin, invDir, best)) continue;
        if (n.left < 0) {
            for (int i = 0; i < n.count; ++i) {
                const Tri& t = tris_[static_cast<size_t>(n.start + i)];
                const glm::vec3 e1 = t.b - t.a;
                const glm::vec3 e2 = t.c - t.a;
                const glm::vec3 p = glm::cross(dir, e2);
                const float det = glm::dot(e1, p);
                if (std::fabs(det) < 1.0e-8f) continue;
                const float invDet = 1.0f / det;
                const glm::vec3 tv = origin - t.a;
                const float u = glm::dot(tv, p) * invDet;
                if (u < -1.0e-5f || u > 1.0f + 1.0e-5f) continue;
                const glm::vec3 q = glm::cross(tv, e1);
                const float v = glm::dot(dir, q) * invDet;
                if (v < -1.0e-5f || u + v > 1.0f + 1.0e-5f) continue;
                const float tt = glm::dot(e2, q) * invDet;
                if (tt <= 0.05f || tt >= best) continue;
                const glm::vec3 nrm = glm::cross(e1, e2);
                const float len2 = glm::dot(nrm, nrm);
                if (len2 < 1.0e-12f) continue;
                best = tt;
                bestNormal = nrm / std::sqrt(len2);
                bestMesh = t.meshIndex;
                hit = true;
            }
            continue;
        }
        if (sp + 2 <= 64) {
            stack[sp++] = n.left;
            stack[sp++] = n.right;
        }
    }
    if (!hit) return false;
    out.t = best;
    out.point = origin + dir * best;
    out.normal = bestNormal;
    out.partSlot = -1;
    if (bestMesh >= 0 && static_cast<size_t>(bestMesh) < meshNames_.size())
        out.nodeName = meshNames_[static_cast<size_t>(bestMesh)];
    else
        out.nodeName.clear();
    return true;
}

bool CameraCollision::overlapSphere(const glm::vec3& center, float radius) const
{
    if (nodes_.empty() || radius <= 0.0f) return false;
    const float r2 = radius * radius;
    int stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp > 0) {
        const Node& n = nodes_[static_cast<size_t>(stack[--sp])];
        if (aabbPointDistSq(n.bmin, n.bmax, center) >= r2) continue;
        if (n.left < 0) {
            for (int i = 0; i < n.count; ++i) {
                const Tri& t = tris_[static_cast<size_t>(n.start + i)];
                const glm::vec3 closest = closestPointOnTri(center, t.a, t.b, t.c);
                const glm::vec3 d = center - closest;
                if (glm::dot(d, d) < r2) return true;
            }
            continue;
        }
        if (sp + 2 <= 64) {
            stack[sp++] = n.left;
            stack[sp++] = n.right;
        }
    }
    return false;
}

} // namespace game
