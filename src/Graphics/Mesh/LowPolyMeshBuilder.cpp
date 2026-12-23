#include "Graphics/Mesh/LowPolyMeshBuilder.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace Neleo::Graphics {

namespace {
constexpr float kTwoPi = 6.28318530717958647692f;

Point3D SafeNorm(const Point3D& v, const Point3D& fallback = Point3D{0.0f, 1.0f, 0.0f}) noexcept {
    const float lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
    if (lenSq > 1e-10f) {
        const float inv = 1.0f / std::sqrt(lenSq);
        return Point3D{v.x * inv, v.y * inv, v.z * inv};
    }
    return fallback;
}

void BuildOrthonormalBasisFromDir(const Point3D& axis, Point3D& outU, Point3D& outV) noexcept {
    const Point3D n = SafeNorm(axis);
    const Point3D ref = (std::fabs(n.y) < 0.9f) ? Point3D{0.0f, 1.0f, 0.0f} : Point3D{1.0f, 0.0f, 0.0f};
    outU = SafeNorm(Point3D::Cross(ref, n));
    outV = SafeNorm(Point3D::Cross(n, outU));
}
} // namespace

void LowPolyMeshBuilder::Reserve(size_t vertexCount, size_t indexCount) {
    m_vertices.reserve(m_vertices.size() + vertexCount);
    m_indices.reserve(m_indices.size() + indexCount);
}

void LowPolyMeshBuilder::Clear() noexcept {
    m_vertices.clear();
    m_indices.clear();
    ResetTransform();
}

void LowPolyMeshBuilder::SetTransform(const Matrix4x4& transform) noexcept {
    m_transform = transform;
    m_hasTransform = true;
}

void LowPolyMeshBuilder::ResetTransform() noexcept {
    m_transform = Matrix4x4::Identity();
    m_hasTransform = false;
}

Point3D LowPolyMeshBuilder::TransformPointBy(const Matrix4x4& m, const Point3D& p) noexcept {
    return Point3D{
        m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
        m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
        m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]
    };
}

Point3D LowPolyMeshBuilder::TransformPoint(const Point3D& p) const noexcept {
    return m_hasTransform ? TransformPointBy(m_transform, p) : p;
}

float LowPolyMeshBuilder::HashFloat(uint32_t x) noexcept {
    x = ((x >> 16) ^ x) * 0x45d9f3bu;
    x = ((x >> 16) ^ x) * 0x45d9f3bu;
    x = (x >> 16) ^ x;
    return static_cast<float>(x & 0xFFFFu) / 65535.0f;
}

void LowPolyMeshBuilder::AppendTriangle(const Point3D& p0, const Point3D& p1, const Point3D& p2,
                                        float r, float g, float b, float a) {
    const Point3D a0 = TransformPoint(p0);
    const Point3D a1 = TransformPoint(p1);
    const Point3D a2 = TransformPoint(p2);
    const Point3D e1 = a1 - a0;
    const Point3D e2 = a2 - a0;
    const Point3D n = SafeNorm(Point3D::Cross(e1, e2));

    const uint32_t base = static_cast<uint32_t>(m_vertices.size());
    MeshVertex v0{};
    v0.pos[0] = a0.x; v0.pos[1] = a0.y; v0.pos[2] = a0.z;
    v0.normal[0] = n.x; v0.normal[1] = n.y; v0.normal[2] = n.z;
    v0.texCoord[0] = 0.0f; v0.texCoord[1] = 0.0f;
    v0.color[0] = r; v0.color[1] = g; v0.color[2] = b; v0.color[3] = a;

    MeshVertex v1 = v0;
    v1.pos[0] = a1.x; v1.pos[1] = a1.y; v1.pos[2] = a1.z;
    v1.texCoord[0] = 1.0f; v1.texCoord[1] = 0.0f;

    MeshVertex v2 = v0;
    v2.pos[0] = a2.x; v2.pos[1] = a2.y; v2.pos[2] = a2.z;
    v2.texCoord[0] = 0.5f; v2.texCoord[1] = 1.0f;

    m_vertices.push_back(v0);
    m_vertices.push_back(v1);
    m_vertices.push_back(v2);
    m_indices.push_back(base + 0u);
    m_indices.push_back(base + 1u);
    m_indices.push_back(base + 2u);
}

void LowPolyMeshBuilder::AppendQuad(const Point3D& p0, const Point3D& p1, const Point3D& p2, const Point3D& p3,
                                    float r, float g, float b, float a) {
    const Point3D a0 = TransformPoint(p0);
    const Point3D a1 = TransformPoint(p1);
    const Point3D a2 = TransformPoint(p2);
    const Point3D a3 = TransformPoint(p3);
    const Point3D n = SafeNorm(Point3D::Cross(a1 - a0, a2 - a0));

    const uint32_t base = static_cast<uint32_t>(m_vertices.size());
    auto emit = [&](const Point3D& pt, float u, float v) {
        MeshVertex mv{};
        mv.pos[0] = pt.x; mv.pos[1] = pt.y; mv.pos[2] = pt.z;
        mv.normal[0] = n.x; mv.normal[1] = n.y; mv.normal[2] = n.z;
        mv.texCoord[0] = u; mv.texCoord[1] = v;
        mv.color[0] = r; mv.color[1] = g; mv.color[2] = b; mv.color[3] = a;
        m_vertices.push_back(mv);
    };
    emit(a0, 0.0f, 0.0f);
    emit(a1, 1.0f, 0.0f);
    emit(a2, 1.0f, 1.0f);
    emit(a3, 0.0f, 1.0f);

    m_indices.push_back(base + 0u);
    m_indices.push_back(base + 1u);
    m_indices.push_back(base + 2u);
    m_indices.push_back(base + 0u);
    m_indices.push_back(base + 2u);
    m_indices.push_back(base + 3u);
}

void LowPolyMeshBuilder::AppendBox(const Point3D& center, const Point3D& halfExtents,
                                   float r, float g, float b, float a) {
    const float x0 = center.x - halfExtents.x, x1 = center.x + halfExtents.x;
    const float y0 = center.y - halfExtents.y, y1 = center.y + halfExtents.y;
    const float z0 = center.z - halfExtents.z, z1 = center.z + halfExtents.z;

    const Point3D p000{x0, y0, z0}, p100{x1, y0, z0}, p110{x1, y1, z0}, p010{x0, y1, z0};
    const Point3D p001{x0, y0, z1}, p101{x1, y0, z1}, p111{x1, y1, z1}, p011{x0, y1, z1};

    AppendQuad(p001, p101, p111, p011, r, g, b, a); // +Z
    AppendQuad(p100, p000, p010, p110, r, g, b, a); // -Z
    AppendQuad(p101, p100, p110, p111, r, g, b, a); // +X
    AppendQuad(p000, p001, p011, p010, r, g, b, a); // -X
    AppendQuad(p011, p111, p110, p010, r, g, b, a); // +Y
    AppendQuad(p000, p100, p101, p001, r, g, b, a); // -Y
}

void LowPolyMeshBuilder::AppendOrientedBox(const Matrix4x4& localTransform, const Point3D& halfExtents,
                                           float r, float g, float b, float a) {
    const Matrix4x4 saved = m_transform;
    const bool savedFlag = m_hasTransform;
    m_transform = savedFlag ? (saved * localTransform) : localTransform;
    m_hasTransform = true;
    AppendBox(Point3D{0.0f, 0.0f, 0.0f}, halfExtents, r, g, b, a);
    m_transform = saved;
    m_hasTransform = savedFlag;
}

void LowPolyMeshBuilder::AppendTaperedBox(const Point3D& baseCenter, const Point3D& topCenter,
                                          float baseHalfX, float baseHalfZ,
                                          float topHalfX, float topHalfZ,
                                          float r, float g, float b, float a) {
    const Point3D b00{baseCenter.x - baseHalfX, baseCenter.y, baseCenter.z - baseHalfZ};
    const Point3D b10{baseCenter.x + baseHalfX, baseCenter.y, baseCenter.z - baseHalfZ};
    const Point3D b11{baseCenter.x + baseHalfX, baseCenter.y, baseCenter.z + baseHalfZ};
    const Point3D b01{baseCenter.x - baseHalfX, baseCenter.y, baseCenter.z + baseHalfZ};

    const Point3D t00{topCenter.x - topHalfX, topCenter.y, topCenter.z - topHalfZ};
    const Point3D t10{topCenter.x + topHalfX, topCenter.y, topCenter.z - topHalfZ};
    const Point3D t11{topCenter.x + topHalfX, topCenter.y, topCenter.z + topHalfZ};
    const Point3D t01{topCenter.x - topHalfX, topCenter.y, topCenter.z + topHalfZ};

    AppendQuad(b01, b11, t11, t01, r, g, b, a); // +Z
    AppendQuad(b10, b00, t00, t10, r, g, b, a); // -Z
    AppendQuad(b11, b10, t10, t11, r, g, b, a); // +X
    AppendQuad(b00, b01, t01, t00, r, g, b, a); // -X
    AppendQuad(t01, t11, t10, t00, r, g, b, a); // +Y
    AppendQuad(b00, b10, b11, b01, r, g, b, a); // -Y
}

void LowPolyMeshBuilder::AppendCylinder(const Point3D& baseCenter, const Point3D& topCenter,
                                        float radius, uint32_t segments,
                                        float r, float g, float b,
                                        bool capBottom, bool capTop) {
    AppendConeFrustum(baseCenter, topCenter, radius, radius, segments, r, g, b, capBottom, capTop);
}

void LowPolyMeshBuilder::AppendConeFrustum(const Point3D& baseCenter, const Point3D& topCenter,
                                           float bottomRadius, float topRadius, uint32_t segments,
                                           float r, float g, float b,
                                           bool capBottom, bool capTop) {
    const uint32_t segs = std::max<uint32_t>(segments, 3u);
    Point3D u{}, v{};
    BuildOrthonormalBasisFromDir(topCenter - baseCenter, u, v);

    for (uint32_t i = 0u; i < segs; ++i) {
        const float a0 = (static_cast<float>(i) / static_cast<float>(segs)) * kTwoPi;
        const float a1 = (static_cast<float>(i + 1u) / static_cast<float>(segs)) * kTwoPi;
        const Point3D dir0 = u * std::cos(a0) + v * std::sin(a0);
        const Point3D dir1 = u * std::cos(a1) + v * std::sin(a1);

        const Point3D b0 = baseCenter + dir0 * bottomRadius;
        const Point3D b1 = baseCenter + dir1 * bottomRadius;
        const Point3D t0 = topCenter + dir0 * topRadius;
        const Point3D t1 = topCenter + dir1 * topRadius;

        if (topRadius <= 0.0005f) {
            AppendTriangle(b0, b1, topCenter, r, g, b);
        } else {
            AppendQuad(b0, b1, t1, t0, r, g, b);
        }
        if (capBottom && bottomRadius > 0.0005f) {
            AppendTriangle(baseCenter, b1, b0, r, g, b);
        }
        if (capTop && topRadius > 0.0005f) {
            AppendTriangle(topCenter, t0, t1, r, g, b);
        }
    }
}

void LowPolyMeshBuilder::AppendWheel(const Point3D& center, float radius, float width, uint32_t segments,
                                     float tireR, float tireG, float tireB,
                                     float rimR, float rimG, float rimB) {
    const uint32_t segs = std::max<uint32_t>(segments, 8u);
    const float hw = width * 0.5f;
    const float treadR = radius;
    const float sideR = radius * 0.88f;
    const float rimOuterR = radius * 0.62f;
    const float hubR = radius * 0.22f;
    const float sideX = hw * 0.94f;
    const float rimRecessX = hw * 0.68f;

    const Point3D leftOuter{center.x - hw, center.y, center.z};
    const Point3D rightOuter{center.x + hw, center.y, center.z};
    const Point3D leftSide{center.x - sideX, center.y, center.z};
    const Point3D rightSide{center.x + sideX, center.y, center.z};
    const Point3D leftRim{center.x - rimRecessX, center.y, center.z};
    const Point3D rightRim{center.x + rimRecessX, center.y, center.z};

    // Banda de rodadura y flancos biselados
    AppendConeFrustum(leftSide, leftOuter, sideR, treadR, segs, tireR * 0.92f, tireG * 0.92f, tireB * 0.92f, false, false);
    AppendCylinder(leftOuter, rightOuter, treadR, segs, tireR, tireG, tireB, false, false);
    AppendConeFrustum(rightOuter, rightSide, treadR, sideR, segs, tireR * 0.92f, tireG * 0.92f, tireB * 0.92f, false, false);

    // Flanco hacia el aro y llanta empotrada
    AppendConeFrustum(leftSide, leftRim, sideR, rimOuterR, segs, tireR * 0.78f, tireG * 0.78f, tireB * 0.78f, false, false);
    AppendConeFrustum(rightSide, rightRim, sideR, rimOuterR, segs, tireR * 0.78f, tireG * 0.78f, tireB * 0.78f, false, false);

    // Discos de llanta y cubos centrales
    AppendCylinder(leftRim, rightRim, rimOuterR, segs, rimR * 0.55f, rimG * 0.55f, rimB * 0.55f, true, true);
    AppendCylinder(Point3D{center.x - sideX * 0.85f, center.y, center.z},
                   Point3D{center.x + sideX * 0.85f, center.y, center.z},
                   hubR, 8u, rimR, rimG, rimB, true, true);

    // 5 radios metálicos en ambas caras para lectura de rotación a 60 FPS
    for (int s = 0; s < 5; ++s) {
        const float ang = (static_cast<float>(s) / 5.0f) * kTwoPi;
        const float cy = std::sin(ang);
        const float cz = std::cos(ang);
        const float midR = (hubR + rimOuterR) * 0.5f;
        Matrix4x4 rot = Matrix4x4::Identity();
        rot.m[5] = std::cos(ang);  rot.m[6] = std::sin(ang);
        rot.m[9] = -std::sin(ang); rot.m[10] = std::cos(ang);
        rot.m[13] = center.y + cy * midR;
        rot.m[14] = center.z + cz * midR;

        rot.m[12] = center.x + rimRecessX * 1.12f;
        AppendOrientedBox(rot, Point3D{hw * 0.14f, radius * 0.055f, (rimOuterR - hubR) * 0.52f}, rimR, rimG, rimB);
        rot.m[12] = center.x - rimRecessX * 1.12f;
        AppendOrientedBox(rot, Point3D{hw * 0.14f, radius * 0.055f, (rimOuterR - hubR) * 0.52f}, rimR, rimG, rimB);
    }
}

void LowPolyMeshBuilder::AppendIcosphere(const Point3D& center, float radius,
                                         float scaleX, float scaleY, float scaleZ,
                                         float jitterAmplitude, uint32_t seed,
                                         float r, float g, float b) {
    static constexpr float kPhi = 1.6180339887498948482f;
    static const std::array<Point3D, 12> kBaseVerts = {{
        {-1.0f,  kPhi, 0.0f}, { 1.0f,  kPhi, 0.0f}, {-1.0f, -kPhi, 0.0f}, { 1.0f, -kPhi, 0.0f},
        { 0.0f, -1.0f,  kPhi}, { 0.0f,  1.0f,  kPhi}, { 0.0f, -1.0f, -kPhi}, { 0.0f,  1.0f, -kPhi},
        { kPhi, 0.0f, -1.0f}, { kPhi, 0.0f,  1.0f}, {-kPhi, 0.0f, -1.0f}, {-kPhi, 0.0f,  1.0f}
    }};
    static const std::array<std::array<uint8_t, 3>, 20> kFaces = {{
        {0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11},
        {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
        {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9},
        {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}
    }};

    std::array<Point3D, 12> verts{};
    for (size_t i = 0u; i < 12u; ++i) {
        const Point3D n = SafeNorm(kBaseVerts[i]);
        const float j = (jitterAmplitude > 0.0f)
            ? (1.0f + (HashFloat(seed * 73856093u + static_cast<uint32_t>(i) * 19349663u) * 2.0f - 1.0f) * jitterAmplitude)
            : 1.0f;
        verts[i] = Point3D{
            center.x + n.x * radius * j * scaleX,
            center.y + n.y * radius * j * scaleY,
            center.z + n.z * radius * j * scaleZ
        };
    }

    for (size_t f = 0u; f < kFaces.size(); ++f) {
        const float tone = 0.90f + 0.16f * HashFloat(seed * 83492791u + static_cast<uint32_t>(f) * 2654435761u);
        AppendTriangle(verts[kFaces[f][0]], verts[kFaces[f][1]], verts[kFaces[f][2]],
                       std::clamp(r * tone, 0.0f, 1.0f),
                       std::clamp(g * tone, 0.0f, 1.0f),
                       std::clamp(b * tone, 0.0f, 1.0f));
    }
}

void LowPolyMeshBuilder::AppendSplineExtrusion(const Point3D* pathPoints, uint32_t pointCount,
                                               const float* profileX, const float* profileY, uint32_t profileCount,
                                               bool closedProfile,
                                               float r, float g, float b) {
    if (!pathPoints || pointCount < 2u || !profileX || !profileY || profileCount < 2u) {
        return;
    }

    const Point3D worldUp{0.0f, 1.0f, 0.0f};
    const uint32_t segCount = closedProfile ? profileCount : (profileCount - 1u);

    auto frameAt = [&](uint32_t idx, Point3D& outRight, Point3D& outUp) noexcept {
        Point3D fwd{};
        if (idx == 0u) fwd = pathPoints[1] - pathPoints[0];
        else if (idx + 1u == pointCount) fwd = pathPoints[idx] - pathPoints[idx - 1u];
        else fwd = pathPoints[idx + 1u] - pathPoints[idx - 1u];
        fwd = SafeNorm(fwd, Point3D{0.0f, 0.0f, 1.0f});
        outRight = SafeNorm(Point3D::Cross(fwd, worldUp), Point3D{1.0f, 0.0f, 0.0f});
        outUp = SafeNorm(Point3D::Cross(outRight, fwd), worldUp);
    };

    for (uint32_t i = 0u; i + 1u < pointCount; ++i) {
        Point3D r0{}, u0{}, r1{}, u1{};
        frameAt(i, r0, u0);
        frameAt(i + 1u, r1, u1);

        for (uint32_t p = 0u; p < segCount; ++p) {
            const uint32_t pn = (p + 1u) % profileCount;
            const Point3D a0 = pathPoints[i] + r0 * profileX[p] + u0 * profileY[p];
            const Point3D a1 = pathPoints[i] + r0 * profileX[pn] + u0 * profileY[pn];
            const Point3D b0 = pathPoints[i + 1u] + r1 * profileX[p] + u1 * profileY[p];
            const Point3D b1 = pathPoints[i + 1u] + r1 * profileX[pn] + u1 * profileY[pn];
            AppendQuad(a0, a1, b1, b0, r, g, b);
        }
    }
}

void LowPolyMeshBuilder::BakeGroundAO(float minY, float maxY, float minFactor) noexcept {
    const float span = std::max(maxY - minY, 0.001f);
    const float clampMin = std::clamp(minFactor, 0.1f, 1.0f);
    for (auto& v : m_vertices) {
        const float t = std::clamp((v.pos[1] - minY) / span, 0.0f, 1.0f);
        const float smooth = t * t * (3.0f - 2.0f * t);
        const float ao = clampMin + (1.0f - clampMin) * smooth;
        v.color[0] *= ao;
        v.color[1] *= ao;
        v.color[2] *= ao;
    }
}

bool LowPolyMeshBuilder::BuildStaticMesh(StaticMesh& outMesh) const {
    if (m_vertices.empty() || m_indices.empty()) {
        return false;
    }
    return outMesh.CreateFromVertices(m_vertices, m_indices);
}

} // namespace Neleo::Graphics
