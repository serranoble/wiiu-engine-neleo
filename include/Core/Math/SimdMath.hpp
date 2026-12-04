#pragma once

#include "Core/Spatial/FrustumTypes.hpp"
#include "Graphics/Math3D.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

#if (defined(_M_X64) || defined(__x86_64__) || defined(__SSE2__)) && !defined(__WIIU__) && !defined(__wiiu__)
#define NELEO_SIMD_SSE2 1
#include <emmintrin.h>
#include <xmmintrin.h>
#else
#define NELEO_SIMD_SSE2 0
#endif

namespace Neleo {

/**
 * @brief [Jason Gregory Cap. 4.7] Vector de 4 floats alineado a 16 bytes para cómputo SIMD.
 *
 * - En PC x64 utiliza intrínsecos SSE/SSE2 (__m128).
 * - En Nintendo Wii U (IBM Espresso PPC750CL) mantiene alineación de 16 bytes y aritmética
 *   plana optimizada para -ffast-math (Paired Singles / fmadds / frsqrte).
 */
struct alignas(16) SimdVec4 {
#if NELEO_SIMD_SSE2
    __m128 reg;

    SimdVec4() noexcept : reg(_mm_setzero_ps()) {}
    explicit SimdVec4(__m128 r) noexcept : reg(r) {}
    SimdVec4(float x, float y, float z, float w) noexcept : reg(_mm_set_ps(w, z, y, x)) {}
    explicit SimdVec4(float splat) noexcept : reg(_mm_set1_ps(splat)) {}

    [[nodiscard]] static SimdVec4 LoadAligned(const float ptr[4]) noexcept {
        return SimdVec4{_mm_load_ps(ptr)};
    }
    [[nodiscard]] static SimdVec4 LoadUnaligned(const float ptr[4]) noexcept {
        return SimdVec4{_mm_loadu_ps(ptr)};
    }

    void Store(float out[4]) const noexcept { _mm_storeu_ps(out, reg); }
    void StoreAligned(float out[4]) const noexcept { _mm_store_ps(out, reg); }

    [[nodiscard]] float x() const noexcept { return _mm_cvtss_f32(reg); }
    [[nodiscard]] float y() const noexcept {
        return _mm_cvtss_f32(_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(1, 1, 1, 1)));
    }
    [[nodiscard]] float z() const noexcept {
        return _mm_cvtss_f32(_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(2, 2, 2, 2)));
    }
    [[nodiscard]] float w() const noexcept {
        return _mm_cvtss_f32(_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(3, 3, 3, 3)));
    }

    [[nodiscard]] SimdVec4 operator+(const SimdVec4& o) const noexcept {
        return SimdVec4{_mm_add_ps(reg, o.reg)};
    }
    [[nodiscard]] SimdVec4 operator-(const SimdVec4& o) const noexcept {
        return SimdVec4{_mm_sub_ps(reg, o.reg)};
    }
    [[nodiscard]] SimdVec4 operator*(const SimdVec4& o) const noexcept {
        return SimdVec4{_mm_mul_ps(reg, o.reg)};
    }
    [[nodiscard]] SimdVec4 operator*(float s) const noexcept {
        return SimdVec4{_mm_mul_ps(reg, _mm_set1_ps(s))};
    }

    [[nodiscard]] static SimdVec4 MulAdd(const SimdVec4& a, const SimdVec4& b, const SimdVec4& c) noexcept {
        return SimdVec4{_mm_add_ps(_mm_mul_ps(a.reg, b.reg), c.reg)};
    }
    [[nodiscard]] static SimdVec4 Min(const SimdVec4& a, const SimdVec4& b) noexcept {
        return SimdVec4{_mm_min_ps(a.reg, b.reg)};
    }
    [[nodiscard]] static SimdVec4 Max(const SimdVec4& a, const SimdVec4& b) noexcept {
        return SimdVec4{_mm_max_ps(a.reg, b.reg)};
    }
    [[nodiscard]] static SimdVec4 Abs(const SimdVec4& a) noexcept {
        const __m128 signMask = _mm_castsi128_ps(_mm_set1_epi32(0x7FFFFFFF));
        return SimdVec4{_mm_and_ps(a.reg, signMask)};
    }
    [[nodiscard]] static float Dot4(const SimdVec4& a, const SimdVec4& b) noexcept {
        const __m128 prod = _mm_mul_ps(a.reg, b.reg);
        const __m128 shuf = _mm_shuffle_ps(prod, prod, _MM_SHUFFLE(2, 3, 0, 1));
        const __m128 sums = _mm_add_ps(prod, shuf);
        const __m128 shuf2 = _mm_movehl_ps(sums, sums);
        return _mm_cvtss_f32(_mm_add_ss(sums, shuf2));
    }
    [[nodiscard]] static float Dot3(const SimdVec4& a, const SimdVec4& b) noexcept {
        const __m128 prod = _mm_mul_ps(a.reg, b.reg);
        const __m128 shufY = _mm_shuffle_ps(prod, prod, _MM_SHUFFLE(1, 1, 1, 1));
        const __m128 shufZ = _mm_shuffle_ps(prod, prod, _MM_SHUFFLE(2, 2, 2, 2));
        return _mm_cvtss_f32(_mm_add_ss(_mm_add_ss(prod, shufY), shufZ));
    }
    /**
     * @brief Raíz inversa rápida 4-wide con suelo de seguridad >= 1e-12f para evitar +Inf/NaN en 0 o negativos.
     */
    [[nodiscard]] static SimdVec4 ReciprocalSqrtFast(const SimdVec4& a) noexcept {
        // 1 paso de refinamiento Newton-Raphson sobre _mm_rsqrt_ps para precisión < 2e-3
        const __m128 safeA = _mm_max_ps(a.reg, _mm_set1_ps(1e-12f));
        const __m128 y = _mm_rsqrt_ps(safeA);
        const __m128 half = _mm_set1_ps(0.5f);
        const __m128 three = _mm_set1_ps(3.0f);
        const __m128 yy = _mm_mul_ps(y, y);
        const __m128 xyy = _mm_mul_ps(safeA, yy);
        return SimdVec4{_mm_mul_ps(_mm_mul_ps(half, y), _mm_sub_ps(three, xyy))};
    }

    [[nodiscard]] SimdVec4 SplatX() const noexcept { return SimdVec4{_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(0, 0, 0, 0))}; }
    [[nodiscard]] SimdVec4 SplatY() const noexcept { return SimdVec4{_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(1, 1, 1, 1))}; }
    [[nodiscard]] SimdVec4 SplatZ() const noexcept { return SimdVec4{_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(2, 2, 2, 2))}; }
    [[nodiscard]] SimdVec4 SplatW() const noexcept { return SimdVec4{_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(3, 3, 3, 3))}; }
#else
    float v[4]{0.0f, 0.0f, 0.0f, 0.0f};

    constexpr SimdVec4() noexcept = default;
    constexpr SimdVec4(float vx, float vy, float vz, float vw) noexcept : v{vx, vy, vz, vw} {}
    explicit constexpr SimdVec4(float splat) noexcept : v{splat, splat, splat, splat} {}

    [[nodiscard]] static SimdVec4 LoadAligned(const float ptr[4]) noexcept {
        return SimdVec4{ptr[0], ptr[1], ptr[2], ptr[3]};
    }
    [[nodiscard]] static SimdVec4 LoadUnaligned(const float ptr[4]) noexcept {
        return SimdVec4{ptr[0], ptr[1], ptr[2], ptr[3]};
    }

    void Store(float out[4]) const noexcept {
        out[0] = v[0];
        out[1] = v[1];
        out[2] = v[2];
        out[3] = v[3];
    }
    void StoreAligned(float out[4]) const noexcept { Store(out); }

    [[nodiscard]] constexpr float x() const noexcept { return v[0]; }
    [[nodiscard]] constexpr float y() const noexcept { return v[1]; }
    [[nodiscard]] constexpr float z() const noexcept { return v[2]; }
    [[nodiscard]] constexpr float w() const noexcept { return v[3]; }

    [[nodiscard]] SimdVec4 operator+(const SimdVec4& o) const noexcept {
        return SimdVec4{v[0] + o.v[0], v[1] + o.v[1], v[2] + o.v[2], v[3] + o.v[3]};
    }
    [[nodiscard]] SimdVec4 operator-(const SimdVec4& o) const noexcept {
        return SimdVec4{v[0] - o.v[0], v[1] - o.v[1], v[2] - o.v[2], v[3] - o.v[3]};
    }
    [[nodiscard]] SimdVec4 operator*(const SimdVec4& o) const noexcept {
        return SimdVec4{v[0] * o.v[0], v[1] * o.v[1], v[2] * o.v[2], v[3] * o.v[3]};
    }
    [[nodiscard]] SimdVec4 operator*(float s) const noexcept {
        return SimdVec4{v[0] * s, v[1] * s, v[2] * s, v[3] * s};
    }

    [[nodiscard]] static SimdVec4 MulAdd(const SimdVec4& a, const SimdVec4& b, const SimdVec4& c) noexcept {
        return SimdVec4{
            a.v[0] * b.v[0] + c.v[0],
            a.v[1] * b.v[1] + c.v[1],
            a.v[2] * b.v[2] + c.v[2],
            a.v[3] * b.v[3] + c.v[3]
        };
    }
    [[nodiscard]] static SimdVec4 Min(const SimdVec4& a, const SimdVec4& b) noexcept {
        return SimdVec4{
            (a.v[0] < b.v[0]) ? a.v[0] : b.v[0],
            (a.v[1] < b.v[1]) ? a.v[1] : b.v[1],
            (a.v[2] < b.v[2]) ? a.v[2] : b.v[2],
            (a.v[3] < b.v[3]) ? a.v[3] : b.v[3]
        };
    }
    [[nodiscard]] static SimdVec4 Max(const SimdVec4& a, const SimdVec4& b) noexcept {
        return SimdVec4{
            (a.v[0] > b.v[0]) ? a.v[0] : b.v[0],
            (a.v[1] > b.v[1]) ? a.v[1] : b.v[1],
            (a.v[2] > b.v[2]) ? a.v[2] : b.v[2],
            (a.v[3] > b.v[3]) ? a.v[3] : b.v[3]
        };
    }
    [[nodiscard]] static SimdVec4 Abs(const SimdVec4& a) noexcept {
        return SimdVec4{std::fabs(a.v[0]), std::fabs(a.v[1]), std::fabs(a.v[2]), std::fabs(a.v[3])};
    }
    [[nodiscard]] static float Dot4(const SimdVec4& a, const SimdVec4& b) noexcept {
        return a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2] + a.v[3] * b.v[3];
    }
    [[nodiscard]] static float Dot3(const SimdVec4& a, const SimdVec4& b) noexcept {
        return a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2];
    }
    /**
     * @brief Raíz inversa rápida 4-wide con suelo de seguridad >= 1e-12f para evitar +Inf/NaN en 0 o negativos.
     */
    [[nodiscard]] static SimdVec4 ReciprocalSqrtFast(const SimdVec4& a) noexcept {
        return SimdVec4{
            Point3D::FastInvSqrt(std::max(a.v[0], 1e-12f)),
            Point3D::FastInvSqrt(std::max(a.v[1], 1e-12f)),
            Point3D::FastInvSqrt(std::max(a.v[2], 1e-12f)),
            Point3D::FastInvSqrt(std::max(a.v[3], 1e-12f))
        };
    }

    [[nodiscard]] SimdVec4 SplatX() const noexcept { return SimdVec4{v[0]}; }
    [[nodiscard]] SimdVec4 SplatY() const noexcept { return SimdVec4{v[1]}; }
    [[nodiscard]] SimdVec4 SplatZ() const noexcept { return SimdVec4{v[2]}; }
    [[nodiscard]] SimdVec4 SplatW() const noexcept { return SimdVec4{v[3]}; }
#endif

    [[nodiscard]] static SimdVec4 FromPoint3D(const Point3D& p, float wVal = 1.0f) noexcept {
        return SimdVec4{p.x, p.y, p.z, wVal};
    }

    [[nodiscard]] Point3D ToPoint3D() const noexcept {
        return Point3D{x(), y(), z()};
    }
};

namespace SimdKernel {

/**
 * @brief Multiplica una matriz column-major (Matrix4x4) por un SimdVec4 mediante 4 broadcasts y MulAdd.
 */
[[nodiscard]] inline SimdVec4 TransformVec4(const Matrix4x4& m, const SimdVec4& vec) noexcept {
    const SimdVec4 c0 = SimdVec4::LoadUnaligned(&m.m[0]);
    const SimdVec4 c1 = SimdVec4::LoadUnaligned(&m.m[4]);
    const SimdVec4 c2 = SimdVec4::LoadUnaligned(&m.m[8]);
    const SimdVec4 c3 = SimdVec4::LoadUnaligned(&m.m[12]);

    SimdVec4 acc = c0 * vec.SplatX();
    acc = SimdVec4::MulAdd(c1, vec.SplatY(), acc);
    acc = SimdVec4::MulAdd(c2, vec.SplatZ(), acc);
    acc = SimdVec4::MulAdd(c3, vec.SplatW(), acc);
    return acc;
}

/**
 * @brief Transforma un lote de 4 centros de esfera (w = 1) con la matriz View-Projection.
 */
inline void TransformSphereBatch4(const Matrix4x4& vp,
                                  const Point3D centers[4],
                                  Point3D outClipXYZ[4],
                                  float outClipW[4]) noexcept {
    for (int i = 0; i < 4; ++i) {
        const SimdVec4 clip = TransformVec4(vp, SimdVec4::FromPoint3D(centers[i], 1.0f));
        alignas(16) float tmp[4]{};
        clip.StoreAligned(tmp);
        outClipXYZ[i] = Point3D{tmp[0], tmp[1], tmp[2]};
        outClipW[i] = tmp[3];
    }
}

/**
 * @brief Evalúa 4 esferas en paralelo (SOA 4-wide) contra los 6 planos del frustum.
 * @return Máscara de 4 bits: bit i == 1 si la esfera i es visible (no descartada), 0 si fue culled.
 */
[[nodiscard]] inline uint32_t TestSpheresAgainstFrustumSOA4(const FrustumPlane planes[6],
                                                            const float cx[4],
                                                            const float cy[4],
                                                            const float cz[4],
                                                            const float radii[4]) noexcept {
#if NELEO_SIMD_SSE2
    const __m128 vx = _mm_loadu_ps(cx);
    const __m128 vy = _mm_loadu_ps(cy);
    const __m128 vz = _mm_loadu_ps(cz);
    const __m128 negR = _mm_sub_ps(_mm_setzero_ps(), _mm_loadu_ps(radii));

    __m128 visibleMask = _mm_castsi128_ps(_mm_set1_epi32(-1));
    for (int p = 0; p < 6; ++p) {
        const __m128 nx = _mm_set1_ps(planes[p].normal.x);
        const __m128 ny = _mm_set1_ps(planes[p].normal.y);
        const __m128 nz = _mm_set1_ps(planes[p].normal.z);
        const __m128 dd = _mm_set1_ps(planes[p].distance);

        __m128 dist = _mm_add_ps(_mm_mul_ps(nx, vx), dd);
        dist = _mm_add_ps(_mm_mul_ps(ny, vy), dist);
        dist = _mm_add_ps(_mm_mul_ps(nz, vz), dist);

        // visible si dist >= -radius
        const __m128 insidePlane = _mm_cmpge_ps(dist, negR);
        visibleMask = _mm_and_ps(visibleMask, insidePlane);
    }
    return static_cast<uint32_t>(_mm_movemask_ps(visibleMask)) & 0x0Fu;
#else
    const SimdVec4 vx = SimdVec4::LoadUnaligned(cx);
    const SimdVec4 vy = SimdVec4::LoadUnaligned(cy);
    const SimdVec4 vz = SimdVec4::LoadUnaligned(cz);
    const SimdVec4 vr = SimdVec4::LoadUnaligned(radii);

    alignas(16) float rVals[4]{};
    vr.StoreAligned(rVals);

    uint32_t mask = 0x0Fu;
    for (int p = 0; p < 6; ++p) {
        SimdVec4 dist = SimdVec4::MulAdd(vx, SimdVec4(planes[p].normal.x), SimdVec4(planes[p].distance));
        dist = SimdVec4::MulAdd(vy, SimdVec4(planes[p].normal.y), dist);
        dist = SimdVec4::MulAdd(vz, SimdVec4(planes[p].normal.z), dist);

        alignas(16) float dVals[4]{};
        dist.StoreAligned(dVals);

        for (int i = 0; i < 4; ++i) {
            if (!(dVals[i] >= -rVals[i])) {
                mask &= ~(1u << i);
            }
        }
    }
    return mask;
#endif
}

} // namespace SimdKernel

} // namespace Neleo
