#include "Graphics/DecalSystem.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Neleo {

void DecalSystem::Clear() noexcept {
    for (ProjectedDecal& d : m_decals) {
        d = ProjectedDecal{};
    }
    m_activeCount = 0u;
    m_ringCursor = 0u;
}

bool DecalSystem::AddDecal(const Point3D& position,
                           const Point3D& rotationEulerRad,
                           const Point3D& halfExtents,
                           const float tintRGBA[4],
                           GX2Texture* texture,
                           float lifetimeSec,
                           float fadeOutSec) noexcept {
    const float hx = std::max(halfExtents.x, 0.01f);
    const float hy = std::max(halfExtents.y, 0.01f);
    const float hz = std::max(halfExtents.z, 0.01f);

    const Matrix4x4 T = Matrix4x4::Translation(position.x, position.y, position.z);
    const Matrix4x4 R = Matrix4x4::RotationY(rotationEulerRad.y) *
                        Matrix4x4::RotationX(rotationEulerRad.x) *
                        Matrix4x4::RotationZ(rotationEulerRad.z);
    const Matrix4x4 S = Matrix4x4::Scale(hx * 2.0f, hy * 2.0f, hz * 2.0f);
    const Matrix4x4 model = T * R * S;

    Matrix4x4 invModel{};
    if (!InvertMatrix4x4(model, invModel)) {
        return false;
    }

    // Buscar primer slot inactivo; si todos están activos, reciclar en anillo
    uint32_t slot = MAX_DECALS;
    for (uint32_t i = 0u; i < MAX_DECALS; ++i) {
        if (!m_decals[i].active) {
            slot = i;
            break;
        }
    }
    if (slot == MAX_DECALS) {
        slot = m_ringCursor % MAX_DECALS;
        m_ringCursor = (m_ringCursor + 1u) % MAX_DECALS;
    } else {
        ++m_activeCount;
    }

    ProjectedDecal& dst = m_decals[slot];
    dst.modelMatrix = model;
    dst.invModelMatrix = invModel;
    if (tintRGBA != nullptr) {
        for (int c = 0; c < 4; ++c) {
            dst.tint[c] = tintRGBA[c];
        }
    } else {
        dst.tint[0] = 1.0f;
        dst.tint[1] = 1.0f;
        dst.tint[2] = 1.0f;
        dst.tint[3] = 1.0f;
    }
    dst.texture = texture;
    dst.lifetime = 0.0f;
    dst.maxLifetime = (lifetimeSec > 0.0f) ? lifetimeSec : 0.0f;
    dst.fadeOutDuration = std::max(fadeOutSec, 0.05f);
    dst.active = true;
    return true;
}

void DecalSystem::Update(float dt) noexcept {
    if (dt <= 0.0f) {
        return;
    }
    uint32_t activeCount = 0u;
    for (ProjectedDecal& d : m_decals) {
        if (!d.active) {
            continue;
        }
        if (d.maxLifetime > 0.0f) {
            d.lifetime += dt;
            if (d.lifetime >= d.maxLifetime) {
                d.active = false;
                continue;
            }
        }
        ++activeCount;
    }
    m_activeCount = activeCount;
}

const ProjectedDecal& DecalSystem::GetDecal(uint32_t index) const noexcept {
    return m_decals[index % MAX_DECALS];
}

float DecalSystem::ComputeEffectiveAlpha(uint32_t index) const noexcept {
    const ProjectedDecal& d = m_decals[index % MAX_DECALS];
    if (!d.active) {
        return 0.0f;
    }
    float alpha = std::clamp(d.tint[3], 0.0f, 1.0f);
    if (d.maxLifetime > 0.0f) {
        const float remaining = d.maxLifetime - d.lifetime;
        if (remaining <= 0.0f) {
            return 0.0f;
        }
        if (remaining < d.fadeOutDuration) {
            alpha *= std::clamp(remaining / d.fadeOutDuration, 0.0f, 1.0f);
        }
    }
    return alpha;
}

bool DecalSystem::InvertMatrix4x4(const Matrix4x4& inMat, Matrix4x4& outInv) noexcept {
    const float* m = inMat.m;
    float inv[16]{};

    inv[0] = m[5]  * m[10] * m[15] - m[5]  * m[11] * m[14] - m[9]  * m[6] * m[15] +
             m[9]  * m[7]  * m[14] + m[13] * m[6]  * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4]  * m[11] * m[14] + m[8]  * m[6] * m[15] -
             m[8]  * m[7]  * m[14] - m[12] * m[6]  * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4]  * m[9]  * m[15] - m[4]  * m[11] * m[13] - m[8]  * m[5] * m[15] +
             m[8]  * m[7]  * m[13] + m[12] * m[5]  * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4]  * m[10] * m[13] + m[8]  * m[5] * m[14] -
              m[8]  * m[6] * m[13] - m[12] * m[5]  * m[10] + m[12] * m[6] * m[9];

    inv[1] = -m[1] * m[10] * m[15] + m[1]  * m[11] * m[14] + m[9]  * m[2] * m[15] -
             m[9]  * m[3]  * m[14] - m[13] * m[2]  * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0]  * m[10] * m[15] - m[0]  * m[11] * m[14] - m[8]  * m[2] * m[15] +
             m[8]  * m[3]  * m[14] + m[12] * m[2]  * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9]  * m[15] + m[0]  * m[11] * m[13] + m[8]  * m[1] * m[15] -
             m[8]  * m[3]  * m[13] - m[12] * m[1]  * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9]  * m[14] - m[0]  * m[10] * m[13] - m[8]  * m[1] * m[14] +
              m[8] * m[2]  * m[13] + m[12] * m[1]  * m[10] - m[12] * m[2] * m[9];

    inv[2] = m[1]  * m[6] * m[15] - m[1]  * m[7] * m[14] - m[5]  * m[2] * m[15] +
             m[5]  * m[3] * m[14] + m[13] * m[2] * m[7]  - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0]  * m[7] * m[14] + m[4]  * m[2] * m[15] -
             m[4]  * m[3] * m[14] - m[12] * m[2] * m[7]  + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0]  * m[7] * m[13] - m[4]  * m[1] * m[15] +
              m[4] * m[3] * m[13] + m[12] * m[1] * m[7]  - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4]  * m[1] * m[14] -
              m[4]  * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];

    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] -
             m[5]  * m[3] * m[10] - m[9] * m[2] * m[7]  + m[9] * m[3] * m[6];
    inv[7] = m[0]  * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] +
             m[4]  * m[3] * m[10] + m[8] * m[2] * m[7]  - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] -
              m[4]  * m[3] * m[9]  - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9]  - m[4] * m[1] * m[10] +
              m[4] * m[2] * m[9]  + m[8] * m[1] * m[6]  - m[8] * m[2] * m[5];

    const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (std::fabs(det) < 1e-8f) {
        return false;
    }

    const float invDet = 1.0f / det;
    for (int i = 0; i < 16; ++i) {
        outInv.m[i] = inv[i] * invDet;
    }
    return true;
}

} // namespace Neleo
