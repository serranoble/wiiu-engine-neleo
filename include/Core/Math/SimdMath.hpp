#pragma once

/**
 * @file SimdMath.hpp
 * @ingroup engine_core
 * @brief Primitivas vectoriales SIMD 4-wide multiplataforma (Paired Singles, SSE2 y respaldo escalar).
 */

#include "Core/Spatial/FrustumTypes.hpp"
#include "Graphics/Math3D.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

#if (defined(_M_X64) || defined(__x86_64__) || defined(__SSE2__)) && !defined(__WIIU__) && !defined(__wiiu__)
/// @brief Habilita la ruta vectorial x64 SSE2.
#define NELEO_SIMD_SSE2 1
/// @brief Deshabilita la ruta vectorial Paired Singles de PowerPC.
#define NELEO_SIMD_PAIRED_SINGLES 0
#include <emmintrin.h>
#include <xmmintrin.h>
#elif defined(__WIIU__) || defined(__wiiu__)
/// @brief Deshabilita la ruta vectorial x64 SSE2.
#define NELEO_SIMD_SSE2 0
/// @brief Habilita la ruta vectorial Paired Singles de PowerPC.
#define NELEO_SIMD_PAIRED_SINGLES 1
#else
/// @brief Deshabilita la ruta vectorial x64 SSE2.
#define NELEO_SIMD_SSE2 0
/// @brief Deshabilita la ruta vectorial Paired Singles de PowerPC.
#define NELEO_SIMD_PAIRED_SINGLES 0
#endif

namespace Neleo {

/**
 * @brief Vector de 4 floats alineado a 16 bytes para cómputo SIMD.
 *
 * - En PC x64 utiliza intrínsecos SSE/SSE2 (`__m128`).
 * - En Nintendo Wii U (IBM Espresso PPC750CL) utiliza instrucciones vectoriales nativas
 *   Paired Singles (`psq_l`, `psq_st`, `ps_add`, `ps_sub`, `ps_mul`, `ps_madd`, `ps_sel`, `ps_sum0`, `ps_rsqrte`).
 */
struct alignas(16) SimdVec4 {
#if NELEO_SIMD_SSE2
    __m128 reg; ///< Registro vectorial SSE de 128 bits (4 floats).

    /// @brief Construye un vector inicializado a cero.
    SimdVec4() noexcept : reg(_mm_setzero_ps()) {}
    /// @brief Construye un vector a partir de un registro SSE nativo.
    /// @param r Registro __m128 de entrada.
    explicit SimdVec4(__m128 r) noexcept : reg(r) {}
    /// @brief Construye un vector a partir de cuatro componentes escalares.
    /// @param x Componente X.
    /// @param y Componente Y.
    /// @param z Componente Z.
    /// @param w Componente W.
    SimdVec4(float x, float y, float z, float w) noexcept : reg(_mm_set_ps(w, z, y, x)) {}
    /// @brief Construye un vector replicando un escalar en los 4 carriles.
    /// @param splat Valor escalar a replicar.
    explicit SimdVec4(float splat) noexcept : reg(_mm_set1_ps(splat)) {}

    /// @brief Carga 4 floats desde memoria alineada a 16 bytes.
    /// @param ptr Puntero alineado a 4 floats.
    [[nodiscard]] static SimdVec4 LoadAligned(const float ptr[4]) noexcept {
        return SimdVec4{_mm_load_ps(ptr)};
    }
    /// @brief Carga 4 floats desde memoria sin requisito de alineación.
    /// @param ptr Puntero a 4 floats.
    [[nodiscard]] static SimdVec4 LoadUnaligned(const float ptr[4]) noexcept {
        return SimdVec4{_mm_loadu_ps(ptr)};
    }

    /// @brief Almacena los 4 floats en memoria sin requisito de alineación.
    /// @param out Arreglo destino de 4 floats.
    void Store(float out[4]) const noexcept { _mm_storeu_ps(out, reg); }
    /// @brief Almacena los 4 floats en memoria alineada a 16 bytes.
    /// @param out Arreglo destino alineado a 16 bytes.
    void StoreAligned(float out[4]) const noexcept { _mm_store_ps(out, reg); }

    /// @brief Extrae la componente X.
    [[nodiscard]] float x() const noexcept { return _mm_cvtss_f32(reg); }
    /// @brief Extrae la componente Y.
    [[nodiscard]] float y() const noexcept {
        return _mm_cvtss_f32(_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(1, 1, 1, 1)));
    }
    /// @brief Extrae la componente Z.
    [[nodiscard]] float z() const noexcept {
        return _mm_cvtss_f32(_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(2, 2, 2, 2)));
    }
    /// @brief Extrae la componente W.
    [[nodiscard]] float w() const noexcept {
        return _mm_cvtss_f32(_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(3, 3, 3, 3)));
    }

    /// @brief Suma vectorial componente a componente.
    [[nodiscard]] SimdVec4 operator+(const SimdVec4& o) const noexcept {
        return SimdVec4{_mm_add_ps(reg, o.reg)};
    }
    /// @brief Resta vectorial componente a componente.
    [[nodiscard]] SimdVec4 operator-(const SimdVec4& o) const noexcept {
        return SimdVec4{_mm_sub_ps(reg, o.reg)};
    }
    /// @brief Multiplicación vectorial componente a componente.
    [[nodiscard]] SimdVec4 operator*(const SimdVec4& o) const noexcept {
        return SimdVec4{_mm_mul_ps(reg, o.reg)};
    }
    /// @brief Escalamiento de los 4 carriles por un escalar.
    [[nodiscard]] SimdVec4 operator*(float s) const noexcept {
        return SimdVec4{_mm_mul_ps(reg, _mm_set1_ps(s))};
    }

    /// @brief Calcula (a * b) + c componente a componente.
    [[nodiscard]] static SimdVec4 MulAdd(const SimdVec4& a, const SimdVec4& b, const SimdVec4& c) noexcept {
        return SimdVec4{_mm_add_ps(_mm_mul_ps(a.reg, b.reg), c.reg)};
    }
    /// @brief Mínimo componente a componente entre dos vectores.
    [[nodiscard]] static SimdVec4 Min(const SimdVec4& a, const SimdVec4& b) noexcept {
        return SimdVec4{_mm_min_ps(a.reg, b.reg)};
    }
    /// @brief Máximo componente a componente entre dos vectores.
    [[nodiscard]] static SimdVec4 Max(const SimdVec4& a, const SimdVec4& b) noexcept {
        return SimdVec4{_mm_max_ps(a.reg, b.reg)};
    }
    /// @brief Valor absoluto componente a componente.
    [[nodiscard]] static SimdVec4 Abs(const SimdVec4& a) noexcept {
        const __m128 signMask = _mm_castsi128_ps(_mm_set1_epi32(0x7FFFFFFF));
        return SimdVec4{_mm_and_ps(a.reg, signMask)};
    }
    /// @brief Producto escalar de las 4 componentes.
    [[nodiscard]] static float Dot4(const SimdVec4& a, const SimdVec4& b) noexcept {
        const __m128 prod = _mm_mul_ps(a.reg, b.reg);
        const __m128 shuf = _mm_shuffle_ps(prod, prod, _MM_SHUFFLE(2, 3, 0, 1));
        const __m128 sums = _mm_add_ps(prod, shuf);
        const __m128 shuf2 = _mm_movehl_ps(sums, sums);
        return _mm_cvtss_f32(_mm_add_ss(sums, shuf2));
    }
    /// @brief Producto escalar de las primeras 3 componentes (XYZ).
    [[nodiscard]] static float Dot3(const SimdVec4& a, const SimdVec4& b) noexcept {
        const __m128 prod = _mm_mul_ps(a.reg, b.reg);
        const __m128 shufY = _mm_shuffle_ps(prod, prod, _MM_SHUFFLE(1, 1, 1, 1));
        const __m128 shufZ = _mm_shuffle_ps(prod, prod, _MM_SHUFFLE(2, 2, 2, 2));
        return _mm_cvtss_f32(_mm_add_ss(_mm_add_ss(prod, shufY), shufZ));
    }
    /**
     * @brief Raíz inversa rápida 4-wide con suelo de seguridad >= 1e-12f para evitar +Inf/NaN en 0 o negativos.
     * @param a Vector de entrada.
     * @return Aproximación de 1 / sqrt(a) por componente.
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

    /// @brief Replica la componente X en los 4 carriles.
    [[nodiscard]] SimdVec4 SplatX() const noexcept { return SimdVec4{_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(0, 0, 0, 0))}; }
    /// @brief Replica la componente Y en los 4 carriles.
    [[nodiscard]] SimdVec4 SplatY() const noexcept { return SimdVec4{_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(1, 1, 1, 1))}; }
    /// @brief Replica la componente Z en los 4 carriles.
    [[nodiscard]] SimdVec4 SplatZ() const noexcept { return SimdVec4{_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(2, 2, 2, 2))}; }
    /// @brief Replica la componente W en los 4 carriles.
    [[nodiscard]] SimdVec4 SplatW() const noexcept { return SimdVec4{_mm_shuffle_ps(reg, reg, _MM_SHUFFLE(3, 3, 3, 3))}; }
#elif NELEO_SIMD_PAIRED_SINGLES
    alignas(16) float v[4]{0.0f, 0.0f, 0.0f, 0.0f};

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
        SimdVec4 out{};
        double a0, a1, b0, b1, c0, c1;
        asm volatile(
            "psq_l %0, 0(%6), 0, 0\n\t"
            "psq_l %1, 8(%6), 0, 0\n\t"
            "psq_l %2, 0(%7), 0, 0\n\t"
            "psq_l %3, 8(%7), 0, 0\n\t"
            "ps_add %4, %0, %2\n\t"
            "ps_add %5, %1, %3\n\t"
            "psq_st %4, 0(%8), 0, 0\n\t"
            "psq_st %5, 8(%8), 0, 0"
            : "=&f"(a0), "=&f"(a1), "=&f"(b0), "=&f"(b1), "=&f"(c0), "=&f"(c1)
            : "b"(v), "b"(o.v), "b"(out.v)
            : "memory");
        return out;
    }

    [[nodiscard]] SimdVec4 operator-(const SimdVec4& o) const noexcept {
        SimdVec4 out{};
        double a0, a1, b0, b1, c0, c1;
        asm volatile(
            "psq_l %0, 0(%6), 0, 0\n\t"
            "psq_l %1, 8(%6), 0, 0\n\t"
            "psq_l %2, 0(%7), 0, 0\n\t"
            "psq_l %3, 8(%7), 0, 0\n\t"
            "ps_sub %4, %0, %2\n\t"
            "ps_sub %5, %1, %3\n\t"
            "psq_st %4, 0(%8), 0, 0\n\t"
            "psq_st %5, 8(%8), 0, 0"
            : "=&f"(a0), "=&f"(a1), "=&f"(b0), "=&f"(b1), "=&f"(c0), "=&f"(c1)
            : "b"(v), "b"(o.v), "b"(out.v)
            : "memory");
        return out;
    }

    [[nodiscard]] SimdVec4 operator*(const SimdVec4& o) const noexcept {
        SimdVec4 out{};
        double a0, a1, b0, b1, c0, c1;
        asm volatile(
            "psq_l %0, 0(%6), 0, 0\n\t"
            "psq_l %1, 8(%6), 0, 0\n\t"
            "psq_l %2, 0(%7), 0, 0\n\t"
            "psq_l %3, 8(%7), 0, 0\n\t"
            "ps_mul %4, %0, %2\n\t"
            "ps_mul %5, %1, %3\n\t"
            "psq_st %4, 0(%8), 0, 0\n\t"
            "psq_st %5, 8(%8), 0, 0"
            : "=&f"(a0), "=&f"(a1), "=&f"(b0), "=&f"(b1), "=&f"(c0), "=&f"(c1)
            : "b"(v), "b"(o.v), "b"(out.v)
            : "memory");
        return out;
    }

    [[nodiscard]] SimdVec4 operator*(float s) const noexcept {
        SimdVec4 out{};
        double a0, a1, sv, c0, c1;
        asm volatile(
            "psq_l %0, 0(%5), 0, 0\n\t"
            "psq_l %1, 8(%5), 0, 0\n\t"
            "psq_l %2, 0(%6), 1, 0\n\t"
            "ps_muls0 %3, %0, %2\n\t"
            "ps_muls0 %4, %1, %2\n\t"
            "psq_st %3, 0(%7), 0, 0\n\t"
            "psq_st %4, 8(%7), 0, 0"
            : "=&f"(a0), "=&f"(a1), "=&f"(sv), "=&f"(c0), "=&f"(c1)
            : "b"(v), "b"(&s), "b"(out.v)
            : "memory");
        return out;
    }

    [[nodiscard]] static SimdVec4 MulAdd(const SimdVec4& a, const SimdVec4& b, const SimdVec4& c) noexcept {
        SimdVec4 out{};
        double a0, a1, b0, b1, c0, c1;
        asm volatile(
            "psq_l %0, 0(%6), 0, 0\n\t"
            "psq_l %1, 8(%6), 0, 0\n\t"
            "psq_l %2, 0(%7), 0, 0\n\t"
            "psq_l %3, 8(%7), 0, 0\n\t"
            "psq_l %4, 0(%8), 0, 0\n\t"
            "psq_l %5, 8(%8), 0, 0\n\t"
            "ps_madd %4, %0, %2, %4\n\t"
            "ps_madd %5, %1, %3, %5\n\t"
            "psq_st %4, 0(%9), 0, 0\n\t"
            "psq_st %5, 8(%9), 0, 0"
            : "=&f"(a0), "=&f"(a1), "=&f"(b0), "=&f"(b1), "=&f"(c0), "=&f"(c1)
            : "b"(a.v), "b"(b.v), "b"(c.v), "b"(out.v)
            : "memory");
        return out;
    }

    [[nodiscard]] static SimdVec4 Min(const SimdVec4& a, const SimdVec4& b) noexcept {
        SimdVec4 out{};
        double a0, a1, b0, b1, d0, d1;
        asm volatile(
            "psq_l %0, 0(%6), 0, 0\n\t"
            "psq_l %1, 8(%6), 0, 0\n\t"
            "psq_l %2, 0(%7), 0, 0\n\t"
            "psq_l %3, 8(%7), 0, 0\n\t"
            "ps_sub %4, %0, %2\n\t"
            "ps_sub %5, %1, %3\n\t"
            "ps_sel %4, %4, %2, %0\n\t"
            "ps_sel %5, %5, %3, %1\n\t"
            "psq_st %4, 0(%8), 0, 0\n\t"
            "psq_st %5, 8(%8), 0, 0"
            : "=&f"(a0), "=&f"(a1), "=&f"(b0), "=&f"(b1), "=&f"(d0), "=&f"(d1)
            : "b"(a.v), "b"(b.v), "b"(out.v)
            : "memory");
        return out;
    }

    [[nodiscard]] static SimdVec4 Max(const SimdVec4& a, const SimdVec4& b) noexcept {
        SimdVec4 out{};
        double a0, a1, b0, b1, d0, d1;
        asm volatile(
            "psq_l %0, 0(%6), 0, 0\n\t"
            "psq_l %1, 8(%6), 0, 0\n\t"
            "psq_l %2, 0(%7), 0, 0\n\t"
            "psq_l %3, 8(%7), 0, 0\n\t"
            "ps_sub %4, %0, %2\n\t"
            "ps_sub %5, %1, %3\n\t"
            "ps_sel %4, %4, %0, %2\n\t"
            "ps_sel %5, %5, %1, %3\n\t"
            "psq_st %4, 0(%8), 0, 0\n\t"
            "psq_st %5, 8(%8), 0, 0"
            : "=&f"(a0), "=&f"(a1), "=&f"(b0), "=&f"(b1), "=&f"(d0), "=&f"(d1)
            : "b"(a.v), "b"(b.v), "b"(out.v)
            : "memory");
        return out;
    }

    [[nodiscard]] static SimdVec4 Abs(const SimdVec4& a) noexcept {
        SimdVec4 out{};
        double a0, a1, r0, r1;
        asm volatile(
            "psq_l %0, 0(%4), 0, 0\n\t"
            "psq_l %1, 8(%4), 0, 0\n\t"
            "ps_abs %2, %0\n\t"
            "ps_abs %3, %1\n\t"
            "psq_st %2, 0(%5), 0, 0\n\t"
            "psq_st %3, 8(%5), 0, 0"
            : "=&f"(a0), "=&f"(a1), "=&f"(r0), "=&f"(r1)
            : "b"(a.v), "b"(out.v)
            : "memory");
        return out;
    }

    [[nodiscard]] static float Dot4(const SimdVec4& a, const SimdVec4& b) noexcept {
        float res = 0.0f;
        double a0, a1, b0, b1, acc, sum;
        asm volatile(
            "psq_l %0, 0(%6), 0, 0\n\t"
            "psq_l %1, 8(%6), 0, 0\n\t"
            "psq_l %2, 0(%7), 0, 0\n\t"
            "psq_l %3, 8(%7), 0, 0\n\t"
            "ps_mul %4, %0, %2\n\t"
            "ps_madd %4, %1, %3, %4\n\t"
            "ps_sum0 %5, %4, %4, %4\n\t"
            "psq_st %5, 0(%8), 1, 0"
            : "=&f"(a0), "=&f"(a1), "=&f"(b0), "=&f"(b1), "=&f"(acc), "=&f"(sum)
            : "b"(a.v), "b"(b.v), "b"(&res)
            : "memory");
        return res;
    }

    [[nodiscard]] static float Dot3(const SimdVec4& a, const SimdVec4& b) noexcept {
        float res = 0.0f;
        double a0, b0, p0, s01, az, bz, sum;
        asm volatile(
            "psq_l %0, 0(%7), 0, 0\n\t"
            "psq_l %1, 0(%8), 0, 0\n\t"
            "ps_mul %2, %0, %1\n\t"
            "ps_sum0 %3, %2, %2, %2\n\t"
            "psq_l %4, 8(%7), 1, 0\n\t"
            "psq_l %5, 8(%8), 1, 0\n\t"
            "ps_madd %6, %4, %5, %3\n\t"
            "psq_st %6, 0(%9), 1, 0"
            : "=&f"(a0), "=&f"(b0), "=&f"(p0), "=&f"(s01), "=&f"(az), "=&f"(bz), "=&f"(sum)
            : "b"(a.v), "b"(b.v), "b"(&res)
            : "memory");
        return res;
    }

    /**
     * @brief Raíz inversa rápida 2x2-wide con ps_rsqrte + 2 pasos Newton-Raphson y suelo >= 1e-12f.
     */
    [[nodiscard]] static SimdVec4 ReciprocalSqrtFast(const SimdVec4& a) noexcept {
        SimdVec4 out{};
        alignas(8) static constexpr float kConsts[6] = {
            1e-12f, 1e-12f,
            0.5f,   0.5f,
            3.0f,   3.0f
        };
        double v0, v1, kMin, kHalf, kThree, y0, y1, t0, t1, h0, h1;
        asm volatile(
            "psq_l %0, 0(%11), 0, 0\n\t"
            "psq_l %1, 8(%11), 0, 0\n\t"
            "psq_l %2, 0(%12), 0, 0\n\t"
            "psq_l %3, 8(%12), 0, 0\n\t"
            "psq_l %4, 16(%12), 0, 0\n\t"
            "ps_sub %7, %0, %2\n\t"
            "ps_sub %8, %1, %2\n\t"
            "ps_sel %0, %7, %0, %2\n\t"
            "ps_sel %1, %8, %1, %2\n\t"
            "ps_rsqrte %5, %0\n\t"
            "ps_rsqrte %6, %1\n\t"
            "ps_mul %7, %5, %5\n\t"
            "ps_mul %8, %6, %6\n\t"
            "ps_mul %7, %0, %7\n\t"
            "ps_mul %8, %1, %8\n\t"
            "ps_sub %7, %4, %7\n\t"
            "ps_sub %8, %4, %8\n\t"
            "ps_mul %9, %3, %5\n\t"
            "ps_mul %10, %3, %6\n\t"
            "ps_mul %5, %9, %7\n\t"
            "ps_mul %6, %10, %8\n\t"
            "ps_mul %7, %5, %5\n\t"
            "ps_mul %8, %6, %6\n\t"
            "ps_mul %7, %0, %7\n\t"
            "ps_mul %8, %1, %8\n\t"
            "ps_sub %7, %4, %7\n\t"
            "ps_sub %8, %4, %8\n\t"
            "ps_mul %9, %3, %5\n\t"
            "ps_mul %10, %3, %6\n\t"
            "ps_mul %5, %9, %7\n\t"
            "ps_mul %6, %10, %8\n\t"
            "psq_st %5, 0(%13), 0, 0\n\t"
            "psq_st %6, 8(%13), 0, 0"
            : "=&f"(v0), "=&f"(v1), "=&f"(kMin), "=&f"(kHalf), "=&f"(kThree),
              "=&f"(y0), "=&f"(y1), "=&f"(t0), "=&f"(t1), "=&f"(h0), "=&f"(h1)
            : "b"(a.v), "b"(kConsts), "b"(out.v)
            : "memory");
        return out;
    }

    [[nodiscard]] SimdVec4 SplatX() const noexcept { return SimdVec4{v[0]}; }
    [[nodiscard]] SimdVec4 SplatY() const noexcept { return SimdVec4{v[1]}; }
    [[nodiscard]] SimdVec4 SplatZ() const noexcept { return SimdVec4{v[2]}; }
    [[nodiscard]] SimdVec4 SplatW() const noexcept { return SimdVec4{v[3]}; }
#else
    float v[4]{0.0f, 0.0f, 0.0f, 0.0f}; ///< Componentes escalares del vector 4D.

    constexpr SimdVec4() noexcept = default;

    /**
     * @brief Construye un vector 4D a partir de sus cuatro componentes.
     * @param vx Componente X.
     * @param vy Componente Y.
     * @param vz Componente Z.
     * @param vw Componente W.
     */
    constexpr SimdVec4(float vx, float vy, float vz, float vw) noexcept : v{vx, vy, vz, vw} {}

    /**
     * @brief Construye un vector 4D replicando un valor escalar en los cuatro carriles.
     * @param splat Valor escalar a replicar.
     */
    explicit constexpr SimdVec4(float splat) noexcept : v{splat, splat, splat, splat} {}

    /**
     * @brief Carga un vector 4D desde un arreglo alineado.
     * @param ptr Puntero al arreglo de 4 flotantes alineado.
     * @return Vector SimdVec4 cargado.
     */
    [[nodiscard]] static SimdVec4 LoadAligned(const float ptr[4]) noexcept {
        return SimdVec4{ptr[0], ptr[1], ptr[2], ptr[3]};
    }
    /**
     * @brief Carga un vector 4D desde un arreglo no alineado.
     * @param ptr Puntero al arreglo de 4 flotantes.
     * @return Vector SimdVec4 cargado.
     */
    [[nodiscard]] static SimdVec4 LoadUnaligned(const float ptr[4]) noexcept {
        return SimdVec4{ptr[0], ptr[1], ptr[2], ptr[3]};
    }

    /**
     * @brief Almacena los cuatro componentes en un arreglo de salida.
     * @param out Arreglo destino de 4 flotantes.
     */
    void Store(float out[4]) const noexcept {
        out[0] = v[0];
        out[1] = v[1];
        out[2] = v[2];
        out[3] = v[3];
    }
    /**
     * @brief Almacena los cuatro componentes en un arreglo alineado de salida.
     * @param out Arreglo destino de 4 flotantes.
     */
    void StoreAligned(float out[4]) const noexcept { Store(out); }

    /**
     * @brief Retorna la componente X.
     * @return Valor de la componente X.
     */
    [[nodiscard]] constexpr float x() const noexcept { return v[0]; }
    /**
     * @brief Retorna la componente Y.
     * @return Valor de la componente Y.
     */
    [[nodiscard]] constexpr float y() const noexcept { return v[1]; }
    /**
     * @brief Retorna la componente Z.
     * @return Valor de la componente Z.
     */
    [[nodiscard]] constexpr float z() const noexcept { return v[2]; }
    /**
     * @brief Retorna la componente W.
     * @return Valor de la componente W.
     */
    [[nodiscard]] constexpr float w() const noexcept { return v[3]; }

    /**
     * @brief Suma componente a componente.
     * @param o Vector derecho de la suma.
     * @return Vector resultante de la suma.
     */
    [[nodiscard]] SimdVec4 operator+(const SimdVec4& o) const noexcept {
        return SimdVec4{v[0] + o.v[0], v[1] + o.v[1], v[2] + o.v[2], v[3] + o.v[3]};
    }
    /**
     * @brief Resta componente a componente.
     * @param o Vector sustraendo.
     * @return Vector resultante de la resta.
     */
    [[nodiscard]] SimdVec4 operator-(const SimdVec4& o) const noexcept {
        return SimdVec4{v[0] - o.v[0], v[1] - o.v[1], v[2] - o.v[2], v[3] - o.v[3]};
    }
    /**
     * @brief Multiplicación componente a componente.
     * @param o Vector multiplicador.
     * @return Vector producto componente a componente.
     */
    [[nodiscard]] SimdVec4 operator*(const SimdVec4& o) const noexcept {
        return SimdVec4{v[0] * o.v[0], v[1] * o.v[1], v[2] * o.v[2], v[3] * o.v[3]};
    }
    /**
     * @brief Multiplicación por escalar.
     * @param s Factor escalar.
     * @return Vector escalado.
     */
    [[nodiscard]] SimdVec4 operator*(float s) const noexcept {
        return SimdVec4{v[0] * s, v[1] * s, v[2] * s, v[3] * s};
    }

    /**
     * @brief Multiplicación-suma fusionada: a * b + c.
     * @param a Primer operando del producto.
     * @param b Segundo operando del producto.
     * @param c Vector sumando.
     * @return Resultado de a * b + c.
     */
    [[nodiscard]] static SimdVec4 MulAdd(const SimdVec4& a, const SimdVec4& b, const SimdVec4& c) noexcept {
        return SimdVec4{
            a.v[0] * b.v[0] + c.v[0],
            a.v[1] * b.v[1] + c.v[1],
            a.v[2] * b.v[2] + c.v[2],
            a.v[3] * b.v[3] + c.v[3]
        };
    }
    /**
     * @brief Mínimo componente a componente.
     * @param a Primer vector.
     * @param b Segundo vector.
     * @return Vector con el mínimo en cada carril.
     */
    [[nodiscard]] static SimdVec4 Min(const SimdVec4& a, const SimdVec4& b) noexcept {
        return SimdVec4{
            (a.v[0] < b.v[0]) ? a.v[0] : b.v[0],
            (a.v[1] < b.v[1]) ? a.v[1] : b.v[1],
            (a.v[2] < b.v[2]) ? a.v[2] : b.v[2],
            (a.v[3] < b.v[3]) ? a.v[3] : b.v[3]
        };
    }
    /**
     * @brief Máximo componente a componente.
     * @param a Primer vector.
     * @param b Segundo vector.
     * @return Vector con el máximo en cada carril.
     */
    [[nodiscard]] static SimdVec4 Max(const SimdVec4& a, const SimdVec4& b) noexcept {
        return SimdVec4{
            (a.v[0] > b.v[0]) ? a.v[0] : b.v[0],
            (a.v[1] > b.v[1]) ? a.v[1] : b.v[1],
            (a.v[2] > b.v[2]) ? a.v[2] : b.v[2],
            (a.v[3] > b.v[3]) ? a.v[3] : b.v[3]
        };
    }
    /**
     * @brief Valor absoluto componente a componente.
     * @param a Vector de entrada.
     * @return Vector con valores absolutos.
     */
    [[nodiscard]] static SimdVec4 Abs(const SimdVec4& a) noexcept {
        return SimdVec4{std::fabs(a.v[0]), std::fabs(a.v[1]), std::fabs(a.v[2]), std::fabs(a.v[3])};
    }
    /**
     * @brief Producto punto 4D.
     * @param a Primer vector.
     * @param b Segundo vector.
     * @return Producto escalar en 4 dimensiones.
     */
    [[nodiscard]] static float Dot4(const SimdVec4& a, const SimdVec4& b) noexcept {
        return a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2] + a.v[3] * b.v[3];
    }
    /**
     * @brief Producto punto 3D (ignora la componente W).
     * @param a Primer vector.
     * @param b Segundo vector.
     * @return Producto escalar en 3 dimensiones.
     */
    [[nodiscard]] static float Dot3(const SimdVec4& a, const SimdVec4& b) noexcept {
        return a.v[0] * b.v[0] + a.v[1] * b.v[1] + a.v[2] * b.v[2];
    }
    /**
     * @brief Raíz inversa rápida 4-wide con suelo de seguridad >= 1e-12f para evitar +Inf/NaN en 0 o negativos.
     * @param a Vector de entrada.
     * @return Aproximación de 1 / sqrt(a) por carril.
     */
    [[nodiscard]] static SimdVec4 ReciprocalSqrtFast(const SimdVec4& a) noexcept {
        return SimdVec4{
            Point3D::FastInvSqrt(std::max(a.v[0], 1e-12f)),
            Point3D::FastInvSqrt(std::max(a.v[1], 1e-12f)),
            Point3D::FastInvSqrt(std::max(a.v[2], 1e-12f)),
            Point3D::FastInvSqrt(std::max(a.v[3], 1e-12f))
        };
    }

    /**
     * @brief Replica la componente X en los cuatro carriles.
     * @return Vector con X replicado.
     */
    [[nodiscard]] SimdVec4 SplatX() const noexcept { return SimdVec4{v[0]}; }
    /**
     * @brief Replica la componente Y en los cuatro carriles.
     * @return Vector con Y replicado.
     */
    [[nodiscard]] SimdVec4 SplatY() const noexcept { return SimdVec4{v[1]}; }
    /**
     * @brief Replica la componente Z en los cuatro carriles.
     * @return Vector con Z replicado.
     */
    [[nodiscard]] SimdVec4 SplatZ() const noexcept { return SimdVec4{v[2]}; }
    /**
     * @brief Replica la componente W en los cuatro carriles.
     * @return Vector con W replicado.
     */
    [[nodiscard]] SimdVec4 SplatW() const noexcept { return SimdVec4{v[3]}; }
#endif

    /**
     * @brief Construye un SimdVec4 a partir de un Point3D y una componente W opcional.
     * @param p Punto 3D fuente.
     * @param wVal Valor para la componente W.
     * @return Vector 4D resultante.
     */
    [[nodiscard]] static SimdVec4 FromPoint3D(const Point3D& p, float wVal = 1.0f) noexcept {
        return SimdVec4{p.x, p.y, p.z, wVal};
    }

    /**
     * @brief Convierte el vector 4D a Point3D descartando la componente W.
     * @return Punto 3D resultante.
     */
    [[nodiscard]] Point3D ToPoint3D() const noexcept {
        return Point3D{x(), y(), z()};
    }
};

namespace SimdKernel {

/**
 * @brief Multiplica una matriz column-major (Matrix4x4) por un SimdVec4 mediante 4 broadcasts y MulAdd.
 * @param m Matriz 4x4 en formato column-major.
 * @param vec Vector 4D a transformar.
 * @return Vector transformado m * vec.
 */
[[nodiscard]] inline SimdVec4 TransformVec4(const Matrix4x4& m, const SimdVec4& vec) noexcept {
#if NELEO_SIMD_PAIRED_SINGLES
    SimdVec4 out{};
    double vxy, vzw, cLo, cHi, accLo, accHi;
    asm volatile(
        "psq_l %0, 0(%6), 0, 0\n\t"
        "psq_l %1, 8(%6), 0, 0\n\t"
        "psq_l %2, 0(%7), 0, 0\n\t"
        "psq_l %3, 8(%7), 0, 0\n\t"
        "ps_muls0 %4, %2, %0\n\t"
        "ps_muls0 %5, %3, %0\n\t"
        "psq_l %2, 16(%7), 0, 0\n\t"
        "psq_l %3, 24(%7), 0, 0\n\t"
        "ps_madds1 %4, %2, %0, %4\n\t"
        "ps_madds1 %5, %3, %0, %5\n\t"
        "psq_l %2, 32(%7), 0, 0\n\t"
        "psq_l %3, 40(%7), 0, 0\n\t"
        "ps_madds0 %4, %2, %1, %4\n\t"
        "ps_madds0 %5, %3, %1, %5\n\t"
        "psq_l %2, 48(%7), 0, 0\n\t"
        "psq_l %3, 56(%7), 0, 0\n\t"
        "ps_madds1 %4, %2, %1, %4\n\t"
        "ps_madds1 %5, %3, %1, %5\n\t"
        "psq_st %4, 0(%8), 0, 0\n\t"
        "psq_st %5, 8(%8), 0, 0"
        : "=&f"(vxy), "=&f"(vzw), "=&f"(cLo), "=&f"(cHi), "=&f"(accLo), "=&f"(accHi)
        : "b"(vec.v), "b"(m.m), "b"(out.v)
        : "memory");
    return out;
#else
    const SimdVec4 c0 = SimdVec4::LoadUnaligned(&m.m[0]);
    const SimdVec4 c1 = SimdVec4::LoadUnaligned(&m.m[4]);
    const SimdVec4 c2 = SimdVec4::LoadUnaligned(&m.m[8]);
    const SimdVec4 c3 = SimdVec4::LoadUnaligned(&m.m[12]);

    SimdVec4 acc = c0 * vec.SplatX();
    acc = SimdVec4::MulAdd(c1, vec.SplatY(), acc);
    acc = SimdVec4::MulAdd(c2, vec.SplatZ(), acc);
    acc = SimdVec4::MulAdd(c3, vec.SplatW(), acc);
    return acc;
#endif
}

/**
 * @brief Transforma un lote de 4 centros de esfera (w = 1) con la matriz View-Projection.
 * @param vp Matriz View-Projection.
 * @param centers Arreglo de 4 centros de esfera en espacio mundo.
 * @param outClipXYZ Arreglo de salida con coordenadas clip (x, y, z).
 * @param outClipW Arreglo de salida con componentes w de espacio clip.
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
 * @param planes Arreglo de 6 planos normalizados del frustum.
 * @param cx Coordenadas X de los 4 centros de esfera.
 * @param cy Coordenadas Y de los 4 centros de esfera.
 * @param cz Coordenadas Z de los 4 centros de esfera.
 * @param radii Radios de las 4 esferas.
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
#elif NELEO_SIMD_PAIRED_SINGLES
    uint32_t mask = 0x0Fu;
    for (int p = 0; p < 6; ++p) {
        alignas(8) const float pVals[4] = {
            planes[p].normal.x,
            planes[p].normal.y,
            planes[p].normal.z,
            planes[p].distance
        };
        alignas(16) float dVals[4]{};
        double pxy, pzd, dd, x01, x23, y01, y23, z01, z23, d01, d23;
        asm volatile(
            "psq_l %0, 0(%11), 0, 0\n\t"
            "psq_l %1, 8(%11), 0, 0\n\t"
            "ps_merge11 %2, %1, %1\n\t"
            "psq_l %3, 0(%12), 0, 0\n\t"
            "psq_l %4, 8(%12), 0, 0\n\t"
            "psq_l %5, 0(%13), 0, 0\n\t"
            "psq_l %6, 8(%13), 0, 0\n\t"
            "psq_l %7, 0(%14), 0, 0\n\t"
            "psq_l %8, 8(%14), 0, 0\n\t"
            "ps_madds0 %9, %3, %0, %2\n\t"
            "ps_madds0 %10, %4, %0, %2\n\t"
            "ps_madds1 %9, %5, %0, %9\n\t"
            "ps_madds1 %10, %6, %0, %10\n\t"
            "ps_madds0 %9, %7, %1, %9\n\t"
            "ps_madds0 %10, %8, %1, %10\n\t"
            "psq_st %9, 0(%15), 0, 0\n\t"
            "psq_st %10, 8(%15), 0, 0"
            : "=&f"(pxy), "=&f"(pzd), "=&f"(dd),
              "=&f"(x01), "=&f"(x23), "=&f"(y01), "=&f"(y23),
              "=&f"(z01), "=&f"(z23), "=&f"(d01), "=&f"(d23)
            : "b"(pVals), "b"(cx), "b"(cy), "b"(cz), "b"(dVals)
            : "memory");

        for (int i = 0; i < 4; ++i) {
            if (!(dVals[i] >= -radii[i])) {
                mask &= ~(1u << i);
            }
        }
    }
    return mask;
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
