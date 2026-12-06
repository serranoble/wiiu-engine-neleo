#include "Graphics/LightProbeGrid.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace Neleo {

namespace {

constexpr float SH_PI = 3.14159265359f;
constexpr float SH_C0 = 0.28209479f;
constexpr float SH_C1 = 0.48860251f;
constexpr float SH_C2_XY = 1.09254843f;
constexpr float SH_C2_Z2 = 0.31539157f;
constexpr float SH_C2_XX = 0.54627422f;

// Factores de convolucion de coseno normalizados de Ramamoorthi-Hanrahan (E(n)=1 para L=1)
constexpr float SH_A0 = 1.0f;
constexpr float SH_A1 = 2.0f / 3.0f;
constexpr float SH_A2 = 0.25f;

constexpr float SH_K0  = SH_A0 * SH_C0;
constexpr float SH_K1  = SH_A1 * SH_C1;
constexpr float SH_K2A = SH_A2 * SH_C2_XY;
constexpr float SH_K2B = SH_A2 * SH_C2_Z2;
constexpr float SH_K2C = SH_A2 * SH_C2_XX;

[[nodiscard]] bool IsFiniteVec3(const Point3D& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

[[nodiscard]] Point3D NormalizeSafe(const Point3D& v) noexcept {
    if (!IsFiniteVec3(v)) {
        return Point3D{0.0f, 1.0f, 0.0f};
    }
    const float lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
    if (lenSq <= 1e-10f) {
        return Point3D{0.0f, 1.0f, 0.0f};
    }
    const float invLen = 1.0f / std::sqrt(lenSq);
    return Point3D{v.x * invLen, v.y * invLen, v.z * invLen};
}

void EvalSHBasisL2(const Point3D& d, float outBasis[9]) noexcept {
    outBasis[0] = SH_C0;
    outBasis[1] = SH_C1 * d.y;
    outBasis[2] = SH_C1 * d.z;
    outBasis[3] = SH_C1 * d.x;
    outBasis[4] = SH_C2_XY * (d.x * d.y);
    outBasis[5] = SH_C2_XY * (d.y * d.z);
    outBasis[6] = SH_C2_Z2 * (3.0f * d.z * d.z - 1.0f);
    outBasis[7] = SH_C2_XY * (d.x * d.z);
    outBasis[8] = SH_C2_XX * (d.x * d.x - d.y * d.y);
}

[[nodiscard]] bool RayIntersectsAABB(const Point3D& orig,
                                     const Point3D& invDir,
                                     const float* bMin,
                                     const float* bMax,
                                     float maxT) noexcept {
    float tmin = 0.0f;
    float tmax = maxT;

    const float t0x = (bMin[0] - orig.x) * invDir.x;
    const float t1x = (bMax[0] - orig.x) * invDir.x;
    tmin = std::max(tmin, std::min(t0x, t1x));
    tmax = std::min(tmax, std::max(t0x, t1x));

    const float t0y = (bMin[1] - orig.y) * invDir.y;
    const float t1y = (bMax[1] - orig.y) * invDir.y;
    tmin = std::max(tmin, std::min(t0y, t1y));
    tmax = std::min(tmax, std::max(t0y, t1y));

    const float t0z = (bMin[2] - orig.z) * invDir.z;
    const float t1z = (bMax[2] - orig.z) * invDir.z;
    tmin = std::max(tmin, std::min(t0z, t1z));
    tmax = std::min(tmax, std::max(t0z, t1z));

    return tmax >= tmin;
}

[[nodiscard]] bool TraceRayBVH(const StacklessBVHBuilder::BuildResult& bvh,
                               const Point3D& orig,
                               const Point3D& dir,
                               float maxDist,
                               uint32_t& outPrimIdx,
                               float& outHitT,
                               Point3D& outNormal) noexcept {
    const uint32_t nodeCount = std::min<uint32_t>(bvh.nodeCount, StacklessBVHBuilder::MAX_NODES);
    const uint32_t primCountTotal = std::min<uint32_t>(bvh.primCount, StacklessBVHBuilder::MAX_PRIMITIVES);
    if (nodeCount == 0u || primCountTotal == 0u) {
        return false;
    }

    auto safeInv = [](float c) noexcept -> float {
        return (std::fabs(c) > 1e-6f) ? (1.0f / c) : ((c >= 0.0f) ? 1e6f : -1e6f);
    };
    const Point3D invDir{safeInv(dir.x), safeInv(dir.y), safeInv(dir.z)};

    bool hitAny = false;
    float closestT = maxDist;
    uint32_t nodeIdx = 0u;
    uint32_t guard = 0u;
    const uint32_t maxIter = StacklessBVHBuilder::MAX_NODES * 2u;

    while (nodeIdx < nodeCount && guard++ < maxIter) {
        const float* node = &bvh.packedNodes[nodeIdx * 8u];
        const bool boxHit = RayIntersectsAABB(orig, invDir, &node[0], &node[4], closestT);
        const uint32_t leafCount = static_cast<uint32_t>(node[7] + 0.5f);
        const uint32_t payload = static_cast<uint32_t>(node[3] + 0.5f);

        if (boxHit) {
            if (leafCount > 0u) {
                const uint32_t endPrim = std::min(payload + leafCount, primCountTotal);
                for (uint32_t p = payload; p < endPrim; ++p) {
                    const float* sp = &bvh.packedSpheres[p * 4u];
                    const float rad = sp[3];
                    if (rad <= 1e-4f) continue;

                    const float ocX = orig.x - sp[0];
                    const float ocY = orig.y - sp[1];
                    const float ocZ = orig.z - sp[2];
                    const float b = ocX * dir.x + ocY * dir.y + ocZ * dir.z;
                    const float c = ocX * ocX + ocY * ocY + ocZ * ocZ - rad * rad;
                    const float discr = b * b - c;
                    if (discr >= 0.0f) {
                        const float sq = std::sqrt(discr);
                        float t = -b - sq;
                        if (t <= 0.002f) {
                            t = -b + sq;
                        }
                        if (t > 0.002f && t < closestT) {
                            closestT = t;
                            outPrimIdx = p;
                            outHitT = t;
                            const float invR = 1.0f / rad;
                            outNormal = Point3D{
                                (orig.x + dir.x * t - sp[0]) * invR,
                                (orig.y + dir.y * t - sp[1]) * invR,
                                (orig.z + dir.z * t - sp[2]) * invR
                            };
                            hitAny = true;
                        }
                    }
                }
            }
            ++nodeIdx;
        } else {
            if (leafCount == 0u && payload > nodeIdx && payload <= nodeCount) {
                nodeIdx = payload;
            } else {
                ++nodeIdx;
            }
        }
    }

    return hitAny;
}

void WriteLE32(uint8_t* dst, uint32_t val) noexcept {
    dst[0] = static_cast<uint8_t>(val & 0xFFu);
    dst[1] = static_cast<uint8_t>((val >> 8u) & 0xFFu);
    dst[2] = static_cast<uint8_t>((val >> 16u) & 0xFFu);
    dst[3] = static_cast<uint8_t>((val >> 24u) & 0xFFu);
}

[[nodiscard]] uint32_t ReadLE32(const uint8_t* src) noexcept {
    return static_cast<uint32_t>(src[0]) |
           (static_cast<uint32_t>(src[1]) << 8u) |
           (static_cast<uint32_t>(src[2]) << 16u) |
           (static_cast<uint32_t>(src[3]) << 24u);
}

void WriteLEFloat(uint8_t* dst, float f) noexcept {
    uint32_t bits = 0u;
    std::memcpy(&bits, &f, sizeof(uint32_t));
    WriteLE32(dst, bits);
}

[[nodiscard]] float ReadLEFloat(const uint8_t* src) noexcept {
    const uint32_t bits = ReadLE32(src);
    float f = 0.0f;
    std::memcpy(&f, &bits, sizeof(float));
    return f;
}

} // namespace

void SHProbeL2::Clear() noexcept {
    for (uint32_t i = 0u; i < NUM_COEFFS; ++i) {
        coeffs[i][0] = 0.0f;
        coeffs[i][1] = 0.0f;
        coeffs[i][2] = 0.0f;
    }
    sampleCount = 0u;
}

void SHProbeL2::AccumulateRadianceSample(const Point3D& dir,
                                         const Point3D& radiance,
                                         float weight) noexcept {
    if (!IsFiniteVec3(dir) || !IsFiniteVec3(radiance) || !std::isfinite(weight) || weight <= 0.0f) {
        return;
    }

    const Point3D d = NormalizeSafe(dir);
    float basis[NUM_COEFFS]{};
    EvalSHBasisL2(d, basis);

    const float r = std::max(0.0f, radiance.x) * weight;
    const float g = std::max(0.0f, radiance.y) * weight;
    const float b = std::max(0.0f, radiance.z) * weight;

    for (uint32_t i = 0u; i < NUM_COEFFS; ++i) {
        coeffs[i][0] += r * basis[i];
        coeffs[i][1] += g * basis[i];
        coeffs[i][2] += b * basis[i];
    }
    ++sampleCount;
}

Point3D SHProbeL2::EvaluateIrradiance(const Point3D& normal) const noexcept {
    const Point3D n = NormalizeSafe(normal);
    float basis[NUM_COEFFS]{};
    EvalSHBasisL2(n, basis);

    float outR = SH_A0 * coeffs[0][0] * basis[0];
    float outG = SH_A0 * coeffs[0][1] * basis[0];
    float outB = SH_A0 * coeffs[0][2] * basis[0];

    for (uint32_t i = 1u; i <= 3u; ++i) {
        outR += SH_A1 * coeffs[i][0] * basis[i];
        outG += SH_A1 * coeffs[i][1] * basis[i];
        outB += SH_A1 * coeffs[i][2] * basis[i];
    }
    for (uint32_t i = 4u; i < NUM_COEFFS; ++i) {
        outR += SH_A2 * coeffs[i][0] * basis[i];
        outG += SH_A2 * coeffs[i][1] * basis[i];
        outB += SH_A2 * coeffs[i][2] * basis[i];
    }

    return Point3D{std::max(0.0f, outR), std::max(0.0f, outG), std::max(0.0f, outB)};
}

void SHProbeL2::PackToUniformBlock(SHProbeUniformBlock& outBlock, float blendWeight) const noexcept {
    std::memset(&outBlock, 0, sizeof(SHProbeUniformBlock));

    auto packChannel = [this](uint32_t ch, float* outA, float* outB, float& outC) noexcept {
        outA[0] = SH_K1 * coeffs[3][ch];
        outA[1] = SH_K1 * coeffs[1][ch];
        outA[2] = SH_K1 * coeffs[2][ch];
        outA[3] = SH_K0 * coeffs[0][ch] - SH_K2B * coeffs[6][ch];

        outB[0] = SH_K2A * coeffs[4][ch];
        outB[1] = SH_K2A * coeffs[5][ch];
        outB[2] = (3.0f * SH_K2B) * coeffs[6][ch];
        outB[3] = SH_K2A * coeffs[7][ch];

        outC = SH_K2C * coeffs[8][ch];
    };

    packChannel(0u, outBlock.shAr, outBlock.shBr, outBlock.shC[0]);
    packChannel(1u, outBlock.shAg, outBlock.shBg, outBlock.shC[1]);
    packChannel(2u, outBlock.shAb, outBlock.shBb, outBlock.shC[2]);
    outBlock.shC[3] = std::isfinite(blendWeight) ? std::clamp(blendWeight, 0.0f, 1.0f) : 0.0f;
}

Point3D SHProbeL2::EvaluatePackedBlock(const SHProbeUniformBlock& block,
                                         const Point3D& normal) noexcept {
    const Point3D n = NormalizeSafe(normal);

    const float vBx = n.x * n.y;
    const float vBy = n.y * n.z;
    const float vBz = n.z * n.z;
    const float vBw = n.z * n.x;
    const float vC  = n.x * n.x - n.y * n.y;

    auto evalCh = [&](const float* shA, const float* shB, float shCVal) noexcept -> float {
        const float x1 = shA[0] * n.x + shA[1] * n.y + shA[2] * n.z + shA[3];
        const float x2 = shB[0] * vBx + shB[1] * vBy + shB[2] * vBz + shB[3] * vBw;
        const float x3 = shCVal * vC;
        return std::max(0.0f, x1 + x2 + x3);
    };

    return Point3D{
        evalCh(block.shAr, block.shBr, block.shC[0]),
        evalCh(block.shAg, block.shBg, block.shC[1]),
        evalCh(block.shAb, block.shBb, block.shC[2])
    };
}

bool LightProbeGrid::Configure(const Point3D& boundsMin,
                               const Point3D& boundsMax,
                               uint32_t dimX,
                               uint32_t dimY,
                               uint32_t dimZ) noexcept {
    if (!IsFiniteVec3(boundsMin) || !IsFiniteVec3(boundsMax)) {
        return false;
    }
    if (dimX == 0u || dimY == 0u || dimZ == 0u) {
        return false;
    }
    if (dimX > MAX_PROBES || dimY > MAX_PROBES || dimZ > MAX_PROBES) {
        return false;
    }
    const uint64_t total = static_cast<uint64_t>(dimX) * dimY * dimZ;
    if (total == 0u || total > MAX_PROBES) {
        return false;
    }

    m_boundsMin = Point3D{
        std::min(boundsMin.x, boundsMax.x),
        std::min(boundsMin.y, boundsMax.y),
        std::min(boundsMin.z, boundsMax.z)
    };
    m_boundsMax = Point3D{
        std::max(boundsMin.x, boundsMax.x),
        std::max(boundsMin.y, boundsMax.y),
        std::max(boundsMin.z, boundsMax.z)
    };
    m_dimX = dimX;
    m_dimY = dimY;
    m_dimZ = dimZ;
    m_probeCount = static_cast<uint32_t>(total);
    m_nextBakeProbe = 0u;
    ClearProbes();
    return true;
}

void LightProbeGrid::ClearProbes() noexcept {
    for (uint32_t i = 0u; i < MAX_PROBES; ++i) {
        m_probes[i].Clear();
    }
}

Point3D LightProbeGrid::GetProbeWorldPosition(uint32_t probeIndex) const noexcept {
    if (m_probeCount == 0u || probeIndex >= m_probeCount) {
        return m_boundsMin;
    }
    const uint32_t x = probeIndex % m_dimX;
    const uint32_t y = (probeIndex / m_dimX) % m_dimY;
    const uint32_t z = probeIndex / (m_dimX * m_dimY);

    auto axisCoord = [](float minV, float maxV, uint32_t idx, uint32_t dim) noexcept -> float {
        if (dim <= 1u) return 0.5f * (minV + maxV);
        const float t = static_cast<float>(idx) / static_cast<float>(dim - 1u);
        return minV + (maxV - minV) * t;
    };

    return Point3D{
        axisCoord(m_boundsMin.x, m_boundsMax.x, x, m_dimX),
        axisCoord(m_boundsMin.y, m_boundsMax.y, y, m_dimY),
        axisCoord(m_boundsMin.z, m_boundsMax.z, z, m_dimZ)
    };
}

const SHProbeL2* LightProbeGrid::GetProbe(uint32_t probeIndex) const noexcept {
    if (probeIndex >= m_probeCount) {
        return nullptr;
    }
    return &m_probes[probeIndex];
}

void LightProbeGrid::SetProbe(uint32_t probeIndex, const SHProbeL2& probe) noexcept {
    if (probeIndex < m_probeCount) {
        m_probes[probeIndex] = probe;
    }
}

bool LightProbeGrid::SampleTrilinear(const Point3D& worldPos, SHProbeL2& outProbe) const noexcept {
    if (m_probeCount == 0u || !IsFiniteVec3(worldPos)) {
        return false;
    }

    auto calcAxis = [](float p, float minV, float maxV, uint32_t dim,
                       uint32_t& i0, uint32_t& i1, float& f) noexcept {
        if (dim <= 1u || (maxV - minV) <= 1e-5f) {
            i0 = 0u;
            i1 = 0u;
            f = 0.0f;
            return;
        }
        const float u = std::clamp((p - minV) / (maxV - minV), 0.0f, 1.0f);
        const float scaled = u * static_cast<float>(dim - 1u);
        i0 = static_cast<uint32_t>(scaled);
        if (i0 >= dim - 1u) {
            i0 = dim - 1u;
            i1 = i0;
            f = 0.0f;
        } else {
            i1 = i0 + 1u;
            f = scaled - static_cast<float>(i0);
        }
    };

    uint32_t x0 = 0u, x1 = 0u, y0 = 0u, y1 = 0u, z0 = 0u, z1 = 0u;
    float fx = 0.0f, fy = 0.0f, fz = 0.0f;
    calcAxis(worldPos.x, m_boundsMin.x, m_boundsMax.x, m_dimX, x0, x1, fx);
    calcAxis(worldPos.y, m_boundsMin.y, m_boundsMax.y, m_dimY, y0, y1, fy);
    calcAxis(worldPos.z, m_boundsMin.z, m_boundsMax.z, m_dimZ, z0, z1, fz);

    outProbe.Clear();
    const float wx[2] = {1.0f - fx, fx};
    const float wy[2] = {1.0f - fy, fy};
    const float wz[2] = {1.0f - fz, fz};
    const uint32_t ix[2] = {x0, x1};
    const uint32_t iy[2] = {y0, y1};
    const uint32_t iz[2] = {z0, z1};

    for (uint32_t dz = 0u; dz < 2u; ++dz) {
        for (uint32_t dy = 0u; dy < 2u; ++dy) {
            for (uint32_t dx = 0u; dx < 2u; ++dx) {
                const float w = wx[dx] * wy[dy] * wz[dz];
                const SHProbeL2& p = m_probes[ProbeIndex(ix[dx], iy[dy], iz[dz])];
                for (uint32_t c = 0u; c < SHProbeL2::NUM_COEFFS; ++c) {
                    outProbe.coeffs[c][0] += p.coeffs[c][0] * w;
                    outProbe.coeffs[c][1] += p.coeffs[c][1] * w;
                    outProbe.coeffs[c][2] += p.coeffs[c][2] * w;
                }
                if (w > 0.0f && p.sampleCount > outProbe.sampleCount) {
                    outProbe.sampleCount = p.sampleCount;
                }
            }
        }
    }

    return true;
}

bool LightProbeGrid::SampleTrilinearBlock(const Point3D& worldPos,
                                          SHProbeUniformBlock& outBlock,
                                          float blendWeight) const noexcept {
    SHProbeL2 interp{};
    if (!SampleTrilinear(worldPos, interp)) {
        return false;
    }
    interp.PackToUniformBlock(outBlock, blendWeight);
    outBlock.gridMin[0] = m_boundsMin.x;
    outBlock.gridMin[1] = m_boundsMin.y;
    outBlock.gridMin[2] = m_boundsMin.z;

    const float sx = std::max(m_boundsMax.x - m_boundsMin.x, 1e-4f);
    const float sy = std::max(m_boundsMax.y - m_boundsMin.y, 1e-4f);
    const float sz = std::max(m_boundsMax.z - m_boundsMin.z, 1e-4f);
    outBlock.gridInvSize[0] = 1.0f / sx;
    outBlock.gridInvSize[1] = 1.0f / sy;
    outBlock.gridInvSize[2] = 1.0f / sz;
    outBlock.gridMeta[0] = static_cast<float>(m_dimX);
    outBlock.gridMeta[1] = static_cast<float>(m_dimY);
    outBlock.gridMeta[2] = static_cast<float>(m_dimZ);
    outBlock.gridMeta[3] = static_cast<float>(m_probeCount);
    return true;
}

uint32_t LightProbeGrid::StepStochasticBake(const StacklessBVHBuilder::BuildResult& bvh,
                                            const Point3D& skyColor,
                                            const Point3D& groundColor,
                                            const Point3D& sunDir,
                                            const Point3D& sunColor,
                                            PRNG& rng,
                                            uint32_t raysPerProbe) noexcept {
    if (m_probeCount == 0u) {
        return 0u;
    }

    const uint32_t probeIdx = m_nextBakeProbe % m_probeCount;
    m_nextBakeProbe = (probeIdx + 1u) % m_probeCount;

    const uint32_t rayCount = std::clamp(raysPerProbe, 1u, MAX_RAYS_PER_STEP);
    const float rayWeight = (4.0f * SH_PI) / static_cast<float>(rayCount);
    const Point3D origin = GetProbeWorldPosition(probeIdx);
    const Point3D lightDir = NormalizeSafe(sunDir * -1.0f);

    const Point3D safeSky = IsFiniteVec3(skyColor) ? skyColor : Point3D{0.6f, 0.75f, 0.95f};
    const Point3D safeGround = IsFiniteVec3(groundColor) ? groundColor : Point3D{0.2f, 0.18f, 0.16f};
    const Point3D safeSun = IsFiniteVec3(sunColor) ? sunColor : Point3D{1.0f, 0.95f, 0.85f};

    SHProbeL2 fresh{};
    for (uint32_t r = 0u; r < rayCount; ++r) {
        const Point3D dir = NormalizeSafe(rng.NextPointOnSphere(1.0f));
        uint32_t hitPrim = 0u;
        float hitT = 0.0f;
        Point3D hitNormal{0.0f, 1.0f, 0.0f};
        Point3D radiance{};

        if (TraceRayBVH(bvh, origin, dir, 250.0f, hitPrim, hitT, hitNormal)) {
            const float* col = &bvh.packedColors[hitPrim * 4u];
            const float ndl = std::max(0.0f, Point3D::Dot(hitNormal, lightDir));
            const float skyBounce = 0.25f + 0.25f * std::clamp(hitNormal.y * 0.5f + 0.5f, 0.0f, 1.0f);
            radiance.x = col[0] * (safeSun.x * ndl + safeSky.x * skyBounce);
            radiance.y = col[1] * (safeSun.y * ndl + safeSky.y * skyBounce);
            radiance.z = col[2] * (safeSun.z * ndl + safeSky.z * skyBounce);
        } else {
            const float upT = std::clamp(dir.y * 0.5f + 0.5f, 0.0f, 1.0f);
            const float sunDot = std::max(0.0f, Point3D::Dot(dir, lightDir));
            const float sunGlow = (sunDot * sunDot) * 0.25f;
            radiance.x = safeGround.x + (safeSky.x - safeGround.x) * upT + safeSun.x * sunGlow;
            radiance.y = safeGround.y + (safeSky.y - safeGround.y) * upT + safeSun.y * sunGlow;
            radiance.z = safeGround.z + (safeSky.z - safeGround.z) * upT + safeSun.z * sunGlow;
        }

        fresh.AccumulateRadianceSample(dir, radiance, rayWeight);
    }

    SHProbeL2& dst = m_probes[probeIdx];
    if (dst.sampleCount == 0u) {
        dst = fresh;
    } else {
        // Promedio exponencial progresivo temporal para converger suavemente sin heap allocs
        constexpr float kBlend = 0.35f;
        for (uint32_t i = 0u; i < SHProbeL2::NUM_COEFFS; ++i) {
            dst.coeffs[i][0] += (fresh.coeffs[i][0] - dst.coeffs[i][0]) * kBlend;
            dst.coeffs[i][1] += (fresh.coeffs[i][1] - dst.coeffs[i][1]) * kBlend;
            dst.coeffs[i][2] += (fresh.coeffs[i][2] - dst.coeffs[i][2]) * kBlend;
        }
        dst.sampleCount += fresh.sampleCount;
    }

    return probeIdx;
}

bool LightProbeGrid::SerializeToBuffer(uint8_t* dst,
                                         size_t dstBytes,
                                         size_t& outWritten) const noexcept {
    outWritten = 0u;
    if (!dst || m_probeCount == 0u) {
        return false;
    }

    constexpr size_t HEADER_BYTES = 44u;
    constexpr size_t PROBE_BYTES = 112u; // 1 uint32 + 27 floats
    const size_t totalBytes = HEADER_BYTES + static_cast<size_t>(m_probeCount) * PROBE_BYTES;
    if (dstBytes < totalBytes) {
        return false;
    }

    WriteLE32(dst + 0u, SERIAL_MAGIC);
    WriteLE32(dst + 4u, SERIAL_VERSION);
    WriteLE32(dst + 8u, m_dimX);
    WriteLE32(dst + 12u, m_dimY);
    WriteLE32(dst + 16u, m_dimZ);
    WriteLEFloat(dst + 20u, m_boundsMin.x);
    WriteLEFloat(dst + 24u, m_boundsMin.y);
    WriteLEFloat(dst + 28u, m_boundsMin.z);
    WriteLEFloat(dst + 32u, m_boundsMax.x);
    WriteLEFloat(dst + 36u, m_boundsMax.y);
    WriteLEFloat(dst + 40u, m_boundsMax.z);

    size_t off = HEADER_BYTES;
    for (uint32_t p = 0u; p < m_probeCount; ++p) {
        const SHProbeL2& pr = m_probes[p];
        WriteLE32(dst + off, pr.sampleCount);
        off += 4u;
        for (uint32_t c = 0u; c < SHProbeL2::NUM_COEFFS; ++c) {
            WriteLEFloat(dst + off + 0u, pr.coeffs[c][0]);
            WriteLEFloat(dst + off + 4u, pr.coeffs[c][1]);
            WriteLEFloat(dst + off + 8u, pr.coeffs[c][2]);
            off += 12u;
        }
    }

    outWritten = totalBytes;
    return true;
}

bool LightProbeGrid::DeserializeFromBuffer(const uint8_t* src, size_t srcBytes) noexcept {
    constexpr size_t HEADER_BYTES = 44u;
    constexpr size_t PROBE_BYTES = 112u;
    if (!src || srcBytes < HEADER_BYTES) {
        return false;
    }

    const uint32_t magic = ReadLE32(src + 0u);
    const uint32_t version = ReadLE32(src + 4u);
    if (magic != SERIAL_MAGIC || version != SERIAL_VERSION) {
        return false;
    }

    const uint32_t dx = ReadLE32(src + 8u);
    const uint32_t dy = ReadLE32(src + 12u);
    const uint32_t dz = ReadLE32(src + 16u);
    const Point3D bMin{ReadLEFloat(src + 20u), ReadLEFloat(src + 24u), ReadLEFloat(src + 28u)};
    const Point3D bMax{ReadLEFloat(src + 32u), ReadLEFloat(src + 36u), ReadLEFloat(src + 40u)};
    if (!IsFiniteVec3(bMin) || !IsFiniteVec3(bMax) ||
        dx == 0u || dy == 0u || dz == 0u ||
        dx > MAX_PROBES || dy > MAX_PROBES || dz > MAX_PROBES) {
        return false;
    }
    const uint64_t total64 = static_cast<uint64_t>(dx) * dy * dz;
    if (total64 == 0u || total64 > MAX_PROBES) {
        return false;
    }

    const uint32_t count = static_cast<uint32_t>(total64);
    const size_t expectedBytes = HEADER_BYTES + static_cast<size_t>(count) * PROBE_BYTES;
    if (srcBytes < expectedBytes) {
        return false;
    }

    // Validacion previa completa para garantizar atomicidad (no mutar la grilla ante fallo)
    size_t scanOff = HEADER_BYTES;
    for (uint32_t p = 0u; p < count; ++p) {
        scanOff += 4u;
        for (uint32_t c = 0u; c < SHProbeL2::NUM_COEFFS; ++c) {
            const float c0 = ReadLEFloat(src + scanOff + 0u);
            const float c1 = ReadLEFloat(src + scanOff + 4u);
            const float c2 = ReadLEFloat(src + scanOff + 8u);
            if (!std::isfinite(c0) || !std::isfinite(c1) || !std::isfinite(c2)) {
                return false;
            }
            scanOff += 12u;
        }
    }

    if (!Configure(bMin, bMax, dx, dy, dz)) {
        return false;
    }

    size_t off = HEADER_BYTES;
    for (uint32_t p = 0u; p < m_probeCount; ++p) {
        SHProbeL2& pr = m_probes[p];
        pr.sampleCount = ReadLE32(src + off);
        off += 4u;
        for (uint32_t c = 0u; c < SHProbeL2::NUM_COEFFS; ++c) {
            pr.coeffs[c][0] = ReadLEFloat(src + off + 0u);
            pr.coeffs[c][1] = ReadLEFloat(src + off + 4u);
            pr.coeffs[c][2] = ReadLEFloat(src + off + 8u);
            off += 12u;
        }
    }

    return true;
}

} // namespace Neleo
