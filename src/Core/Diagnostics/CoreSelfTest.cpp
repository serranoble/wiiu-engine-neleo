#include "Core/Diagnostics/CoreSelfTest.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Core/JobSystem.hpp"
#include "Core/Spatial/Frustum.hpp"
#include "Core/Spatial/StacklessBVH.hpp"
#include "Core/Math/PRNG.hpp"
#include "Core/Math/SimdMath.hpp"
#include "Core/ECS/ComponentReflection.hpp"
#include "Core/ECS/SceneSerializer.hpp"
#include "Core/ECS/Components/AnimatorComponent.hpp"
#include "Core/ECS/Components/SkeletalMeshComponent.hpp"
#include "Core/ECS/Systems/AnimationSystem.hpp"
#include "Core/ECS/Systems/CullingSystem.hpp"
#include "Core/Storage/CryptoHMAC.hpp"
#include "Core/Spatial/SpatialBVH.hpp"
#include "Core/Config/CVarRegistry.hpp"
#include "Core/Config/EngineConfig.hpp"
#include "Core/Config/PlatformTier.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace Neleo::Diagnostics {

void CoreSelfTest::RunAll(EngineSelfTestReport& outReport) {
    // 1. PRNG PCG32: determinismo bit a bit + rangos acotados
    {
        PRNG a(0x123456789ABCDEF0ULL, 0x0F0F0F0FULL);
        PRNG b(0x123456789ABCDEF0ULL, 0x0F0F0F0FULL);
        bool ok = true;
        for (int i = 0; i < 16; ++i) {
            if (a.NextUInt32() != b.NextUInt32()) {
                ok = false;
                break;
            }
            const int32_t r = a.NextIntRange(-5, 5);
            const int32_t r2 = b.NextIntRange(-5, 5);
            if (r != r2 || r < -5 || r > 5) {
                ok = false;
                break;
            }
        }
        outReport.Record("CORE", "PRNG_PCG32", ok,
                         ok ? "DETERMINISMO PCG32 OK" : "FALLO DETERMINISMO PRNG");
    }

    // 2. CryptoHMAC: vector canónico FIPS 180-4 SHA-256("abc") + HMAC + ConstantTimeEqual
    {
        static constexpr char kMsg[] = "abc";
        static constexpr CryptoHMAC::Digest kExpectedSha256Abc = {
            0xBA, 0x78, 0x16, 0xBF, 0x8F, 0x01, 0xCF, 0xEA,
            0x41, 0x41, 0x40, 0xDE, 0x5D, 0xAE, 0x22, 0x23,
            0xB0, 0x03, 0x61, 0xA3, 0x96, 0x17, 0x7A, 0x9C,
            0xB4, 0x10, 0xFF, 0x61, 0xF2, 0x00, 0x15, 0xAD
        };
        const CryptoHMAC::Digest sha = CryptoHMAC::ComputeSha256(kMsg, 3u);
        const CryptoHMAC::Digest h1 = CryptoHMAC::ComputeHmacSha256("wiiu-key", kMsg, 3u);
        const CryptoHMAC::Digest h2 = CryptoHMAC::ComputeHmacSha256("wiiu-key", kMsg, 3u);
        const CryptoHMAC::Digest h3 = CryptoHMAC::ComputeHmacSha256("other-key", kMsg, 3u);
        const bool ok = CryptoHMAC::ConstantTimeEqual(sha, kExpectedSha256Abc) &&
                        CryptoHMAC::ConstantTimeEqual(h1, h2) &&
                        !CryptoHMAC::ConstantTimeEqual(h1, h3);
        outReport.Record("CORE", "CRYPTO_HMAC_SHA256", ok,
                         ok ? "FIPS SHA256+HMAC OK" : "FALLO DIGEST CRYPTO");
    }

    // 3. SpatialAABB + SpatialBVH: intersección, Build SAH, QueryAABB y RayCast
    {
        SpatialAABB boxA(Point3D{-1.0f, -1.0f, -1.0f}, Point3D{1.0f, 1.0f, 1.0f});
        SpatialAABB boxB(Point3D{0.5f, 0.5f, 0.5f}, Point3D{2.0f, 2.0f, 2.0f});
        SpatialAABB boxC(Point3D{5.0f, 5.0f, 5.0f}, Point3D{6.0f, 6.0f, 6.0f});

        BVHPrimitive prims[2]{};
        prims[0].bounds = boxA;
        prims[0].centroid = boxA.Center();
        prims[0].userId = 10u;
        prims[1].bounds = boxC;
        prims[1].centroid = boxC.Center();
        prims[1].userId = 20u;

        SpatialBVH bvh;
        bvh.Build(prims, 2u);

        uint32_t hits[4]{};
        size_t hitCount = 0u;
        bvh.QueryAABB(boxB, hits, 4u, hitCount);

        BVHRayHit rayHit{};
        bvh.RayCast(Point3D{0.0f, 0.0f, 5.0f}, Point3D{0.0f, 0.0f, -1.0f}, 20.0f, rayHit);

        const bool ok = boxA.IntersectsAABB(boxB) &&
                        !boxA.IntersectsAABB(boxC) &&
                        (std::fabs(boxA.SurfaceArea() - 24.0f) < 0.01f) &&
                        (hitCount == 1u) && (hits[0] == 10u) &&
                        rayHit.hit && (rayHit.userId == 10u);
        outReport.Record("CORE", "SPATIAL_AABB_BVH", ok,
                         ok ? "BVH SAH/QUERY/RAY OK" : "FALLO SPATIAL BVH");
    }

    // 4. EngineConfig + CVarRegistry aislado (0 slots ocupados en el singleton vivo)
    {
        static CVarRegistry s_isolatedCvars;
        s_isolatedCvars.Clear();
        auto* entry = s_isolatedCvars.RegisterInt("qa.selftest_val", 42, 0, 100, "SelfTest CVar");
        const bool setOk = (entry != nullptr) && s_isolatedCvars.SetInt("qa.selftest_val", 77);
        const int32_t readBack = s_isolatedCvars.GetInt("qa.selftest_val", -1);
        const bool clampOk = s_isolatedCvars.SetInt("qa.selftest_val", 999) &&
                             (s_isolatedCvars.GetInt("qa.selftest_val", -1) == 100);
        const bool resetOk = s_isolatedCvars.Reset("qa.selftest_val") &&
                             (s_isolatedCvars.GetInt("qa.selftest_val", -1) == 42);
        const auto& cfg = EngineConfig::Instance();
        const bool cfgOk = (cfg.network.tcpPort > 0u) && (cfg.network.udpPort > 0u) &&
                           (cfg.graphics.GetFilterName() != nullptr);
        const bool ok = setOk && (readBack == 77) && clampOk && resetOk && cfgOk;
        outReport.Record("CORE", "ENGINE_CONFIG_CVAR", ok,
                         ok ? "CVAR AISLADO + CONFIG OK" : "FALLO CVAR/CONFIG");
    }

    // 5. ViewFrustum (extracción Gribb-Hartmann + culling esfera/AABB + 8 vértices finitos)
    {
        const Matrix4x4 view = Matrix4x4::LookAt(Point3D{0.0f, 0.0f, 10.0f}, Point3D{0.0f, 0.0f, 0.0f}, Point3D{0.0f, 1.0f, 0.0f});
        const Matrix4x4 proj = Matrix4x4::Perspective(1.04719755f, 1280.0f / 720.0f, 0.5f, 50.0f);
        ViewFrustum frustum;
        frustum.ExtractFromViewProj(proj * view);

        const bool inFront  = frustum.TestSphere(Point3D{0.0f, 0.0f, 0.0f}, 1.0f);
        const bool behind   = frustum.TestSphere(Point3D{0.0f, 0.0f, 25.0f}, 1.0f);
        const bool farAway  = frustum.TestSphere(Point3D{0.0f, 0.0f, -80.0f}, 1.0f);
        const bool aabbIn   = frustum.TestAABB(Point3D{-1.0f, -1.0f, -1.0f}, Point3D{1.0f, 1.0f, 1.0f});
        const bool aabbOut  = frustum.TestAABB(Point3D{40.0f, 40.0f, 0.0f}, Point3D{42.0f, 42.0f, 2.0f});

        Point3D corners[8]{};
        ViewFrustum::ComputeCorners(Point3D{0.0f, 0.0f, 10.0f}, Point3D{0.0f, 0.0f, -1.0f},
                                    Point3D{1.0f, 0.0f, 0.0f}, Point3D{0.0f, 1.0f, 0.0f},
                                    1.04719755f, 1280.0f / 720.0f, 0.5f, 50.0f, corners);
        bool cornersFinite = true;
        for (int i = 0; i < 8; ++i) {
            if (!std::isfinite(corners[i].x) || !std::isfinite(corners[i].y) || !std::isfinite(corners[i].z)) {
                cornersFinite = false;
            }
        }
        const bool ok = inFront && !behind && !farAway && aabbIn && !aabbOut && cornersFinite;
        outReport.Record("CORE", "FRUSTUM_CULLING_MATH", ok,
                         ok ? "6 PLANOS + SPHERE/AABB + CORNERS OK" : "FALLO FRUSTUM CULLING");
    }

    // 6. StacklessBVHBuilder (12 esferas -> <= 24 nodos Pre-Order, cobertura total de hojas, skipIndex válido)
    {
        std::array<StacklessBVHBuilder::SpherePrim, 12> spheres{};
        for (uint32_t i = 0u; i < 12u; ++i) {
            const float fi = static_cast<float>(i);
            spheres[i] = {Point3D{fi * 1.5f - 8.0f, std::sin(fi), std::cos(fi) * 2.0f}, 0.6f, {1.0f, 1.0f, 1.0f, 0.5f}};
        }
        StacklessBVHBuilder::BuildResult bvh{};
        StacklessBVHBuilder::Build(spheres.data(), 12u, bvh);

        uint32_t coveredPrims = 0u;
        bool nodesValid = (bvh.primCount == 12u) && (bvh.nodeCount > 0u) && (bvh.nodeCount <= StacklessBVHBuilder::MAX_NODES);
        for (uint32_t n = 0u; n < bvh.nodeCount && nodesValid; ++n) {
            const float payload = bvh.packedNodes[n * 8u + 3u];
            const float pCount  = bvh.packedNodes[n * 8u + 7u];
            if (pCount > 0.5f) {
                const uint32_t pc = static_cast<uint32_t>(pCount + 0.5f);
                const uint32_t fp = static_cast<uint32_t>(payload + 0.5f);
                if (fp + pc > bvh.primCount) nodesValid = false;
                coveredPrims += pc;
            } else {
                const uint32_t skip = static_cast<uint32_t>(payload + 0.5f);
                if (skip <= n || skip > bvh.nodeCount) nodesValid = false;
            }
        }
        const bool ok = nodesValid && (coveredPrims == 12u);
        outReport.Record("CORE", "STACKLESS_BVH_BUILDER", ok,
                         ok ? "BVH 12 PRIMS PRE-ORDER OK" : "FALLO STACKLESS BVH");
    }

    // 7. [OPT-461] EngineProfiler CPU por zona Zero-Alloc (RAII + BeginFrame + EMA)
    {
        auto& prof = EngineProfiler::Instance();
        prof.ResetAll();
        {
            NELEO_PROFILE_SCOPE(ProfileZone::Render3D);
            volatile uint32_t acc = 0u;
            for (uint32_t i = 0u; i < 1024u; ++i) {
                acc += i;
            }
            (void)acc;
        }
        prof.AddZoneTicks(ProfileZone::QueueFlush, 100u);
        const uint64_t ticksBeforeFlush = prof.GetCurrentTicks(ProfileZone::QueueFlush);
        prof.BeginFrame();
        const uint64_t ticksAfterFlush = prof.GetCurrentTicks(ProfileZone::QueueFlush);
        const bool ok = (ticksBeforeFlush == 100u) &&
                        (ticksAfterFlush == 0u) &&
                        (prof.GetFrameIndex() == 1u) &&
                        (prof.GetLastUs(ProfileZone::Render3D) >= 0.0f) &&
                        (prof.GetSmoothedUs(ProfileZone::QueueFlush) >= 0.0f);
        prof.ResetAll();
        outReport.Record("CORE", "ENGINE_PROFILER_ZONES", ok,
                         ok ? "CPU PROFILER ZERO-ALLOC OK" : "FALLO ENGINE PROFILER");
    }

    // 8. [OPT-466] JobSystem Multi-Core SMP + ParallelFor Zero-Alloc
    {
        auto& js = JobSystem::Instance();
        const bool wasInit = js.IsInitialized();
        if (!wasInit) {
            js.Init();
        }
        const bool integrityOk = JobSystem::VerifyJobSystemIntegrity();
        const bool workersOk = js.GetWorkerCount() >= 1u;

        constexpr uint32_t kN = 1024u;
        std::array<uint32_t, kN> data{};
        js.ParallelFor(
            kN,
            64u,
            [](uint32_t startIdx, uint32_t endIdx, void* userData) {
                auto* arr = static_cast<uint32_t*>(userData);
                for (uint32_t i = startIdx; i < endIdx; ++i) {
                    arr[i] = i * 3u + 1u;
                }
            },
            data.data());

        bool parallelOk = true;
        for (uint32_t i = 0u; i < kN; ++i) {
            if (data[i] != (i * 3u + 1u)) {
                parallelOk = false;
                break;
            }
        }
        if (!wasInit) {
            js.Shutdown();
        }

        const bool ok = integrityOk && workersOk && parallelOk;
        outReport.Record("CORE", "JOB_SYSTEM_PARALLEL_FOR", ok,
                         ok ? "SMP MULTI-CORE PARALLEL_FOR OK" : "FALLO JOB SYSTEM PARALLEL_FOR");
    }

    // 9. LocalizationTable + LocalizationManager aislado (0 side-effects sobre observadores vivos)
    {
        static LocalizationTable s_isolatedTable;
        const size_t parsed = s_isolatedTable.ParseFromMemory(
            "# comment\n"
            "test.hello=HOLA\n"
            "test.world=MUNDO\n"
        );
        const bool tableOk = (parsed == 2u) &&
                             (s_isolatedTable.Find(HashLocKeyLiteral("test.hello")) == "HOLA") &&
                             (s_isolatedTable.Find(HashLocKeyLiteral("test.world")) == "MUNDO") &&
                             s_isolatedTable.Find(HashLocKeyLiteral("test.missing")).empty();
        s_isolatedTable.Clear();

        const char* locReason = "FALLO LOCALIZATION I18N";
        const bool mgrOk = LocalizationManager::VerifyIntegrity(&locReason);
        const bool ok = tableOk && mgrOk;
        outReport.Record("CORE", "LOCALIZATION_I18N", ok,
                         ok ? "I18N ES/EN/FALLBACK/OBS OK" : (tableOk ? locReason : "FAIL:TABLE_PARSE"));
    }

    // 10. [Fase 1] PlatformCapabilityTiers (Tier0 Wii U vs Tier1 PC + CVar sys.tier)
    {
        const auto t0 = PlatformCapabilities::GetProfile(QualityTier::Tier0_ConsoleWiiU);
        const auto t1 = PlatformCapabilities::GetProfile(QualityTier::Tier1_PCStandard);

        const bool tier0Ok = (t0.tier == QualityTier::Tier0_ConsoleWiiU) &&
                             (t0.shadowMapResolution == 1024u) &&
                             (t0.csmCascadeCount == 1u) &&
                             (t0.hdrRenderWidth == 960u) &&
                             (t0.hdrRenderHeight == 540u) &&
                             (t0.l1CacheLineBytes == 32u) &&
                             !t0.supportsComputeShaders &&
                             !t0.supportsFatGBufferDeferred;

        const bool tier1Ok = (t1.tier == QualityTier::Tier1_PCStandard) &&
                             (t1.shadowMapResolution == 2048u) &&
                             (t1.csmCascadeCount == 3u) &&
                             (t1.hdrRenderWidth == 1280u) &&
                             (t1.hdrRenderHeight == 720u) &&
                             (t1.l1CacheLineBytes == 64u) &&
                             !t1.supportsComputeShaders &&
                             t1.supportsFatGBufferDeferred;

        GraphicsConfig tempGfx{};
        tempGfx.qualityTier = QualityTier::Tier0_ConsoleWiiU;
        const bool gfx0Ok = (tempGfx.GetActiveTierProfile().shadowMapResolution == 1024u);
        tempGfx.qualityTier = QualityTier::Tier1_PCStandard;
        const bool gfx1Ok = (tempGfx.GetActiveTierProfile().shadowMapResolution == 2048u);

        static CVarRegistry s_tierCvars;
        s_tierCvars.Clear();
        s_tierCvars.RegisterDefaultEngineCVars();
        const int32_t defTier = s_tierCvars.GetInt("sys.tier", -1);
        const bool cvarDefaultOk = (defTier == static_cast<int32_t>(PlatformCapabilities::GetNativeDefaultTier()));
        const bool cvarClampOk = s_tierCvars.SetInt("sys.tier", 99) && (s_tierCvars.GetInt("sys.tier", -1) == 1) &&
                                 s_tierCvars.SetInt("sys.tier", 0) && (s_tierCvars.GetInt("sys.tier", -1) == 0);
        s_tierCvars.Clear();

        const bool ok = tier0Ok && tier1Ok && gfx0Ok && gfx1Ok && cvarDefaultOk && cvarClampOk;
        outReport.Record("CORE", "PLATFORM_CAPABILITY_TIERS", ok,
                         ok ? "TIER0 WIIU + TIER1 PC + CVAR OK" : "FALLO PLATFORM TIERS");
    }

    // 11. [Fase 1] SimdMath Kernels (SimdVec4, TransformVec4, TransformSphereBatch4, Frustum SOA 4-wide)
    {
        static_assert(alignof(SimdVec4) == 16u && sizeof(SimdVec4) == 16u,
                      "SimdVec4 debe mantener alineacion y tamano exacto de 16 bytes");

        const SimdVec4 a{1.0f, 2.0f, 3.0f, 4.0f};
        const SimdVec4 b{2.0f, 3.0f, 4.0f, 5.0f};
        const SimdVec4 c{0.5f, 0.5f, 0.5f, 0.5f};

        const SimdVec4 sum = a + b;
        const SimdVec4 fma = SimdVec4::MulAdd(a, b, c);
        const SimdVec4 minV = SimdVec4::Min(a, SimdVec4{3.0f, 1.0f, 5.0f, 2.0f});
        const SimdVec4 maxV = SimdVec4::Max(a, SimdVec4{3.0f, 1.0f, 5.0f, 2.0f});
        const SimdVec4 absV = SimdVec4::Abs(SimdVec4{-1.5f, 2.5f, -3.5f, 0.0f});
        const float dot3 = SimdVec4::Dot3(a, b); // 2 + 6 + 12 = 20
        const float dot4 = SimdVec4::Dot4(a, b); // 20 + 20 = 40
        const SimdVec4 rsqrt = SimdVec4::ReciprocalSqrtFast(SimdVec4{4.0f, 9.0f, 16.0f, 25.0f});
        const SimdVec4 rsqrtZeroSafe = SimdVec4::ReciprocalSqrtFast(SimdVec4{0.0f, -1.0f, 0.25f, 1.0f});

        const bool vecOk = (std::fabs(sum.x() - 3.0f) < 1e-5f) &&
                           (std::fabs(sum.w() - 9.0f) < 1e-5f) &&
                           (std::fabs(fma.x() - 2.5f) < 1e-5f) &&
                           (std::fabs(fma.z() - 12.5f) < 1e-5f) &&
                           (std::fabs(minV.x() - 1.0f) < 1e-5f) &&
                           (std::fabs(minV.y() - 1.0f) < 1e-5f) &&
                           (std::fabs(maxV.x() - 3.0f) < 1e-5f) &&
                           (std::fabs(maxV.z() - 5.0f) < 1e-5f) &&
                           (std::fabs(absV.x() - 1.5f) < 1e-5f) &&
                           (std::fabs(absV.z() - 3.5f) < 1e-5f) &&
                           (std::fabs(dot3 - 20.0f) < 1e-4f) &&
                           (std::fabs(dot4 - 40.0f) < 1e-4f) &&
                           (std::fabs(rsqrt.x() - 0.5f) < 2e-3f) &&
                           (std::fabs(rsqrt.y() - (1.0f / 3.0f)) < 2e-3f) &&
                           (std::fabs(rsqrt.z() - 0.25f) < 2e-3f) &&
                           (std::fabs(rsqrt.w() - 0.20f) < 2e-3f) &&
                           std::isfinite(rsqrtZeroSafe.x()) &&
                           std::isfinite(rsqrtZeroSafe.y()) &&
                           (std::fabs(rsqrtZeroSafe.z() - 2.0f) < 2e-3f) &&
                           (std::fabs(rsqrtZeroSafe.w() - 1.0f) < 2e-3f);

        const Matrix4x4 view = Matrix4x4::LookAt(Point3D{0.0f, 0.0f, 10.0f}, Point3D{0.0f, 0.0f, 0.0f}, Point3D{0.0f, 1.0f, 0.0f});
        const Matrix4x4 proj = Matrix4x4::Perspective(1.04719755f, 1280.0f / 720.0f, 0.5f, 50.0f);
        const Matrix4x4 vp = proj * view;

        const SimdVec4 pIn{1.5f, -2.0f, 3.0f, 1.0f};
        const SimdVec4 pSimd = SimdKernel::TransformVec4(vp, pIn);
        const float sx = vp.m[0] * pIn.x() + vp.m[4] * pIn.y() + vp.m[8] * pIn.z() + vp.m[12] * pIn.w();
        const float sy = vp.m[1] * pIn.x() + vp.m[5] * pIn.y() + vp.m[9] * pIn.z() + vp.m[13] * pIn.w();
        const float sz = vp.m[2] * pIn.x() + vp.m[6] * pIn.y() + vp.m[10] * pIn.z() + vp.m[14] * pIn.w();
        const float sw = vp.m[3] * pIn.x() + vp.m[7] * pIn.y() + vp.m[11] * pIn.z() + vp.m[15] * pIn.w();
        const bool matOk = (std::fabs(pSimd.x() - sx) < 1e-4f) &&
                           (std::fabs(pSimd.y() - sy) < 1e-4f) &&
                           (std::fabs(pSimd.z() - sz) < 1e-4f) &&
                           (std::fabs(pSimd.w() - sw) < 1e-4f);

        ViewFrustum frustum;
        frustum.ExtractFromViewProj(vp);
        FrustumPlane planes[6]{};
        for (uint32_t i = 0u; i < 6u; ++i) {
            planes[i] = frustum.GetPlane(i);
        }

        const Point3D centers[4] = {
            Point3D{0.0f, 0.0f, 0.0f},   // visible (bit 0)
            Point3D{0.0f, 0.0f, 25.0f},  // detras de camara (culled)
            Point3D{-1.0f, 1.0f, -5.0f}, // visible (bit 2)
            Point3D{60.0f, 0.0f, 0.0f}   // fuera a la derecha (culled)
        };
        const float radii[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        Point3D batchClipXYZ[4]{};
        float batchClipW[4]{};
        SimdKernel::TransformSphereBatch4(vp, centers, batchClipXYZ, batchClipW);
        bool batchOk = true;
        for (int i = 0; i < 4; ++i) {
            if (!std::isfinite(batchClipXYZ[i].x) || !std::isfinite(batchClipXYZ[i].y) ||
                !std::isfinite(batchClipXYZ[i].z) || !std::isfinite(batchClipW[i])) {
                batchOk = false;
            }
        }
        const uint32_t simdMask = CullingSystem::TestSphereBatchSIMD4(planes, centers, radii);

        uint32_t scalarMask = 0u;
        for (uint32_t i = 0u; i < 4u; ++i) {
            if (frustum.TestSphere(centers[i], radii[i])) {
                scalarMask |= (1u << i);
            }
        }

        const bool frustumSimdOk = batchOk && (simdMask == 0x05u) && (simdMask == scalarMask);
        const bool ok = vecOk && matOk && frustumSimdOk;
        outReport.Record("CORE", "SIMD_MATH_KERNELS", ok,
                         ok ? "SIMD VEC4 + MAT4 + FRUSTUM SOA4 OK" : "FALLO SIMD MATH");
    }

    // 12. [Fase 2] Reflexion Estatica C++20 (ComponentReflection + ReflectionRegistry)
    {
        const size_t typeCount = ReflectionRegistry::GetTypeCount();
        bool hashesOk = (typeCount == 6u);
        for (size_t i = 0; i < typeCount && hashesOk; ++i) {
            const TypeDescriptor* di = ReflectionRegistry::GetTypeByIndex(i);
            if (!di || di->typeHash == 0u || di->propertyCount == 0u) {
                hashesOk = false;
                break;
            }
            for (size_t j = i + 1; j < typeCount; ++j) {
                const TypeDescriptor* dj = ReflectionRegistry::GetTypeByIndex(j);
                if (!dj || di->typeHash == dj->typeHash) {
                    hashesOk = false;
                    break;
                }
            }
        }

        const TypeDescriptor* trDesc = ReflectionRegistry::FindType("Transform");
        const TypeDescriptor* matDesc = ReflectionRegistry::FindTypeByHash(HashTypeName("Material"));
        const TypeDescriptor* rbDesc = ReflectionRegistry::FindType("RigidBody");
        const bool lookupOk = (trDesc != nullptr) && (matDesc != nullptr) && (rbDesc != nullptr) &&
                              (ReflectionRegistry::FindType("NonExistent") == nullptr);

        TransformComponent tr{};
        const PropertyDescriptor* posProp = trDesc ? trDesc->FindProperty("position") : nullptr;
        const Point3D targetPos{3.5f, -1.25f, 8.0f};
        Point3D readPos{};
        const bool vecWriteOk = trDesc && posProp &&
                                WriteProperty(*trDesc, &tr, *posProp, targetPos) &&
                                ReadProperty(*trDesc, &tr, *posProp, readPos) &&
                                (std::fabs(readPos.x - 3.5f) < 1e-5f) &&
                                (std::fabs(readPos.y + 1.25f) < 1e-5f) &&
                                (std::fabs(readPos.z - 8.0f) < 1e-5f);

        MaterialComponent mat{};
        const PropertyDescriptor* colorProp = matDesc ? matDesc->FindProperty("baseColor") : nullptr;
        const PropertyDescriptor* roughProp = matDesc ? matDesc->FindProperty("roughness") : nullptr;
        const ColorRGBA targetColor{120, 200, 64, 255};
        ColorRGBA readColor{};
        float readRough = -1.0f;
        const bool matClampOk = matDesc && colorProp && roughProp &&
                                WriteProperty(*matDesc, &mat, *colorProp, targetColor) &&
                                ReadProperty(*matDesc, &mat, *colorProp, readColor) &&
                                (readColor.r == 120 && readColor.g == 200 && readColor.b == 64 && readColor.a == 255) &&
                                WriteProperty(*matDesc, &mat, *roughProp, 2.5f) &&
                                ReadProperty(*matDesc, &mat, *roughProp, readRough) &&
                                (std::fabs(readRough - 1.0f) < 1e-5f);

        // Rechazar tipo incompatible y NaN
        const float wrongVal = 1.0f;
        const float nanVal = std::nanf("");
        const bool guardOk = trDesc && posProp && matDesc && roughProp &&
                             !WriteProperty(*trDesc, &tr, *posProp, wrongVal) &&
                             !WriteProperty(*matDesc, &mat, *roughProp, nanVal);

        const bool ok = hashesOk && lookupOk && vecWriteOk && matClampOk && guardOk;
        outReport.Record("CORE", "ECS_STATIC_REFLECTION", ok,
                         ok ? "6 COMPONENTES + HASH + CLAMP + TYPE GUARD OK" : "FALLO ECS REFLECTION");
    }

    // 13. [Fase 2] Serializador/Cargador Data-Driven .wscene y Prefabs (Zero-Alloc)
    {
        static ECSWorld s_srcWorld;
        static ECSWorld s_dstWorld;
        static char s_sceneBuf[4096]{};
        s_srcWorld.Clear();
        s_dstWorld.Clear();

        const Entity e0 = s_srcWorld.CreateEntity();
        s_srcWorld.AddComponent<TransformComponent>(e0, Point3D{1.5f, 2.5f, -4.0f}, Point3D{0.1f, 0.2f, 0.3f}, Point3D{2.0f, 2.0f, 2.0f});
        auto& m0 = s_srcWorld.AddComponent<MeshComponent>(e0);
        m0.isVisible = true;
        m0.castShadows = false;
        auto& mat0 = s_srcWorld.AddComponent<MaterialComponent>(e0, 1.0f, 3.0f, 0.25f, 0.5f, BlendMode::AlphaBlend, true, false);
        mat0.baseColor = ColorRGBA{20, 180, 240, 255};
        mat0.metallic = 0.85f;
        mat0.textureId = 7u;

        const Entity e1 = s_srcWorld.CreateEntity();
        s_srcWorld.AddComponent<TransformComponent>(e1, Point3D{-3.0f, 5.0f, 1.0f});
        s_srcWorld.AddComponent<LightComponent>(e1, ColorRGBA{255, 220, 150, 255}, 4.5f, 32.0f, LightType::Spot, true);
        s_srcWorld.AddComponent<ColliderComponent>(e1, ColliderComponent::MakeAABB(Point3D{1.0f, 2.0f, 1.0f}, Point3D{0.0f, 0.5f, 0.0f}, false, Layer_DynamicBody, "Box"));
        s_srcWorld.AddComponent<RigidBodyComponent>(e1, RigidBodyComponent::MakeDynamicBox(4.0f, Point3D{1.0f, 2.0f, 1.0f}, 0.4f, 0.6f));

        size_t written = 0;
        const bool serOk = SceneSerializer::SerializeWorld(s_srcWorld, s_sceneBuf, sizeof(s_sceneBuf), &written) && (written > 0);
        SceneLoadResult loadRes{};
        const bool loadOk = serOk && SceneSerializer::LoadFromText(s_dstWorld, std::string_view(s_sceneBuf, written), &loadRes) &&
                            loadRes.success && (loadRes.entitiesCreated == 2u) && (loadRes.warningsCount == 0u) &&
                            (s_dstWorld.GetLivingEntityCount() == 2u);

        bool roundTripMatch = false;
        if (loadOk) {
            uint32_t matched = 0;
            s_dstWorld.ForEachLivingEntity([&](Entity e) {
                const auto* tr = s_dstWorld.GetComponent<TransformComponent>(e);
                const auto* mat = s_dstWorld.GetComponent<MaterialComponent>(e);
                const auto* light = s_dstWorld.GetComponent<LightComponent>(e);
                const auto* col = s_dstWorld.GetComponent<ColliderComponent>(e);
                const auto* rb = s_dstWorld.GetComponent<RigidBodyComponent>(e);
                if (tr && mat && tr->isDirty &&
                    std::fabs(tr->position.x - 1.5f) < 1e-4f &&
                    std::fabs(tr->scale.z - 2.0f) < 1e-4f &&
                    mat->baseColor.g == 180 &&
                    mat->blendMode == BlendMode::AlphaBlend &&
                    mat->textureId == 7u) {
                    ++matched;
                } else if (tr && light && col && rb && tr->isDirty &&
                           light->type == LightType::Spot &&
                           std::fabs(light->intensity - 4.5f) < 1e-4f &&
                           col->shape == ColliderShape::AABB &&
                           std::fabs(rb->mass - 4.0f) < 1e-4f &&
                           std::fabs(rb->invMass - 0.25f) < 1e-4f) {
                    ++matched;
                }
            });
            roundTripMatch = (matched == 2u);
        }

        // Prefabs con herencia, override de posicion y tolerancia a warnings/NaN
        static constexpr char kPrefabScene[] =
            "[Prefab \"Crate\"]\n"
            "Transform.position = 0.0, 1.0, 0.0\n"
            "Material.roughness = 0.75\n"
            "RigidBody.motionType = 2\n"
            "RigidBody.mass = 2.0\n"
            "\n"
            "[Entity \"Box1\" : Crate]\n"
            "Transform.position = 9.0, 2.0, -3.0\n"
            "Material.roughness = nan\n"
            "UnknownComp.foo = 123\n";

        s_dstWorld.Clear();
        SceneLoadResult prefabRes{};
        const bool prefabLoadOk = SceneSerializer::LoadFromText(s_dstWorld, kPrefabScene, &prefabRes) &&
                                  prefabRes.success && (prefabRes.prefabsRegistered == 1u) &&
                                  (prefabRes.entitiesCreated == 1u) && (prefabRes.warningsCount == 2u);

        const Point3D spawnPos{12.0f, 3.0f, -6.0f};
        const Entity inst = SceneSerializer::InstantiatePrefab(
            s_dstWorld,
            "Transform.position = 0.0, 0.0, 0.0\nLight.intensity = 5.0\n",
            &spawnPos);
        const auto* instTr = s_dstWorld.GetComponent<TransformComponent>(inst);
        const auto* instLight = s_dstWorld.GetComponent<LightComponent>(inst);
        const bool instOk = inst.IsValid() && instTr && instLight &&
                            std::fabs(instTr->position.x - 12.0f) < 1e-4f &&
                            std::fabs(instLight->intensity - 5.0f) < 1e-4f;

        bool inheritOk = false;
        if (prefabLoadOk) {
            s_dstWorld.ForEachLivingEntity([&](Entity e) {
                if (e == inst) return;
                const auto* tr = s_dstWorld.GetComponent<TransformComponent>(e);
                const auto* mat = s_dstWorld.GetComponent<MaterialComponent>(e);
                const auto* rb = s_dstWorld.GetComponent<RigidBodyComponent>(e);
                if (tr && mat && rb &&
                    std::fabs(tr->position.x - 9.0f) < 1e-4f &&
                    std::fabs(mat->roughness - 0.75f) < 1e-4f &&
                    std::fabs(rb->invMass - 0.5f) < 1e-4f) {
                    inheritOk = true;
                }
            });
        }

        s_srcWorld.Clear();
        s_dstWorld.Clear();

        const bool ok = roundTripMatch && prefabLoadOk && inheritOk && instOk;
        outReport.Record("CORE", "SCENE_SERIALIZER_ROUNDTRIP", ok,
                         ok ? "WSCENE ROUNDTRIP + PREFABS + WARNINGS OK" : "FALLO SCENE SERIALIZER");
    }

    // 14. [Fase 2] Sincronizacion bidireccional sys.tier <-> EngineConfig::graphics.qualityTier
    {
        EngineConfig& cfg = EngineConfig::Instance();
        const QualityTier savedTier = cfg.graphics.qualityTier;

        static CVarRegistry s_syncCvars;
        s_syncCvars.Clear();
        s_syncCvars.RegisterDefaultEngineCVars();
        s_syncCvars.BindEngineConfig(cfg);

        const bool toTier0Ok = s_syncCvars.SetInt("sys.tier", 0) &&
                               (cfg.graphics.qualityTier == QualityTier::Tier0_ConsoleWiiU);
        const bool toTier1Ok = s_syncCvars.SetInt("sys.tier", 1) &&
                               (cfg.graphics.qualityTier == QualityTier::Tier1_PCStandard);

        cfg.graphics.qualityTier = QualityTier::Tier0_ConsoleWiiU;
        cfg.ApplyToSubsystems();
        const bool reverseSyncOk = (s_syncCvars.GetInt("sys.tier", -1) == 0);

        s_syncCvars.UnbindEngineConfig();
        s_syncCvars.Clear();

        cfg.graphics.qualityTier = savedTier;
        cfg.ApplyToSubsystems();

        const bool ok = toTier0Ok && toTier1Ok && reverseSyncOk;
        outReport.Record("CORE", "CVAR_CONFIG_TIER_SYNC", ok,
                         ok ? "BIDIRECTIONAL SYS.TIER <-> ENGINECONFIG OK" : "FALLO TIER SYNC");
    }

    // 15. [Fase 4] Additive Pose Blending en espacio SQT + capa aditiva enmascarada ECS
    {
        auto vecNear = [](const Point3D& a, const Point3D& b, float eps = 1e-4f) -> bool {
            return std::fabs(a.x - b.x) < eps &&
                   std::fabs(a.y - b.y) < eps &&
                   std::fabs(a.z - b.z) < eps;
        };
        auto quatNear = [](const Quaternion& a, const Quaternion& b, float eps = 1e-4f) -> bool {
            return std::fabs(std::fabs(Quaternion::Dot(a.Normalized(), b.Normalized())) - 1.0f) < eps;
        };
        auto matFinite = [](const Matrix4x4& m) -> bool {
            for (int k = 0; k < 16; ++k) {
                if (!std::isfinite(m.m[k])) return false;
            }
            return true;
        };

        constexpr float kPi = 3.14159265f;
        const JointTransform basePose{
            Point3D{1.0f, 2.0f, -1.0f},
            Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f}, kPi * 0.5f),
            Point3D{1.0f, 1.0f, 1.0f}
        };
        const JointTransform refPose{
            Point3D{0.0f, 0.5f, 0.0f},
            Quaternion::FromAxisAngle(Point3D{0.0f, 0.0f, 1.0f}, 0.25f),
            Point3D{1.0f, 1.0f, 1.0f}
        };
        const JointTransform addPose{
            Point3D{2.0f, 1.5f, 0.0f},
            Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, 40.0f * (kPi / 180.0f)) * refPose.rotation,
            Point3D{1.5f, 1.0f, 1.0f}
        };

        // Identidad aditiva (source == ref) y peso cero (w == 0)
        const JointTransform sameRes = JointTransform::ApplyAdditive(basePose, refPose, refPose, 1.0f);
        const JointTransform zeroRes = JointTransform::ApplyAdditive(basePose, refPose, addPose, 0.0f);
        const bool identityOk = vecNear(sameRes.translation, basePose.translation) &&
                                quatNear(sameRes.rotation, basePose.rotation) &&
                                vecNear(sameRes.scale, basePose.scale) &&
                                vecNear(zeroRes.translation, basePose.translation) &&
                                quatNear(zeroRes.rotation, basePose.rotation) &&
                                vecNear(zeroRes.scale, basePose.scale);

        // Reconstruccion exacta (base == ref, w == 1.0)
        const JointTransform reconRes = JointTransform::ApplyAdditive(refPose, refPose, addPose, 1.0f);
        const bool reconOk = vecNear(reconRes.translation, addPose.translation) &&
                             quatNear(reconRes.rotation, addPose.rotation) &&
                             vecNear(reconRes.scale, addPose.scale);

        // Composicion parcial: base rotada 90 deg Y + delta (+2, +1, 0) y +40 deg X con w = 0.5
        const JointTransform partialRes = JointTransform::ApplyAdditive(basePose, refPose, addPose, 0.5f);
        const Quaternion expectedPartialRot =
            (Quaternion::FromAxisAngle(Point3D{1.0f, 0.0f, 0.0f}, 20.0f * (kPi / 180.0f)) * basePose.rotation).Normalized();
        const bool partialOk = vecNear(partialRes.translation, Point3D{2.0f, 2.5f, -1.0f}) &&
                               quatNear(partialRes.rotation, expectedPartialRot) &&
                               vecNear(partialRes.scale, Point3D{1.25f, 1.0f, 1.0f});

        // Integracion ECS + AnimationSystem con mascara de huesos (solo hueso 1)
        static Skeleton s_addSkel;
        s_addSkel = Skeleton{};
        s_addSkel.jointCount = 2u;
        std::snprintf(s_addSkel.joints[0].name, sizeof(s_addSkel.joints[0].name), "Root");
        s_addSkel.joints[0].parentIndex = -1;
        std::snprintf(s_addSkel.joints[1].name, sizeof(s_addSkel.joints[1].name), "Arm");
        s_addSkel.joints[1].parentIndex = 0;

        static AnimationClip s_baseClip;
        static AnimationClip s_refClip;
        static AnimationClip s_addClip;
        s_baseClip = AnimationClip{};
        s_refClip = AnimationClip{};
        s_addClip = AnimationClip{};
        s_baseClip.jointCount = 2u;
        s_refClip.jointCount = 2u;
        s_addClip.jointCount = 2u;
        for (uint32_t j = 0; j < 2u; ++j) {
            s_baseClip.tracks[j].keyframeCount = 1u;
            s_baseClip.tracks[j].keyframes[0] = JointKeyframe{0.0f, basePose.translation, basePose.rotation, basePose.scale};
            s_refClip.tracks[j].keyframeCount = 1u;
            s_refClip.tracks[j].keyframes[0] = JointKeyframe{0.0f, refPose.translation, refPose.rotation, refPose.scale};
            s_addClip.tracks[j].keyframeCount = 1u;
            s_addClip.tracks[j].keyframes[0] = JointKeyframe{0.0f, addPose.translation, addPose.rotation, addPose.scale};
        }

        static ECSWorld s_addWorld;
        s_addWorld.Clear();
        const Entity ent = s_addWorld.CreateEntity();
        auto& skelComp = s_addWorld.AddComponent<SkeletalMeshComponent>(ent, &s_addSkel);
        auto& animComp = s_addWorld.AddComponent<AnimatorComponent>(ent, &s_baseClip, false, 1.0f);
        animComp.SetAdditiveLayer(&s_addClip, &s_refClip, 0.5f, (1u << 1), true, 0.0f);

        AnimationSystem::Update(s_addWorld, 0.0f);

        const bool ecsOk = skelComp.IsValid() &&
                           vecNear(skelComp.localSQT[0].translation, basePose.translation) &&
                           quatNear(skelComp.localSQT[0].rotation, basePose.rotation) &&
                           vecNear(skelComp.localSQT[1].translation, Point3D{2.0f, 2.5f, -1.0f}) &&
                           quatNear(skelComp.localSQT[1].rotation, expectedPartialRot) &&
                           matFinite(skelComp.skinningMatrices[0]) &&
                           matFinite(skelComp.skinningMatrices[1]);
        s_addWorld.Clear();

        const bool ok = identityOk && reconOk && partialOk && ecsOk;
        outReport.Record("CORE", "ANIM_ADDITIVE_POSE_BLENDING", ok,
                         ok ? "ADDITIVE SQT DELTA + ECS MASK OK" : "FALLO ADDITIVE POSE BLENDING");
    }

    // 16. [Fase 4] Blend Space 1D (3 clips + interpolacion continua + phase sync)
    {
        auto matFinite = [](const Matrix4x4& m) -> bool {
            for (int k = 0; k < 16; ++k) {
                if (!std::isfinite(m.m[k])) return false;
            }
            return true;
        };

        static Skeleton s_bsSkel;
        s_bsSkel = Skeleton{};
        s_bsSkel.jointCount = 1u;
        std::snprintf(s_bsSkel.joints[0].name, sizeof(s_bsSkel.joints[0].name), "Root");
        s_bsSkel.joints[0].parentIndex = -1;

        static AnimationClip s_idleClip;
        static AnimationClip s_walkClip;
        static AnimationClip s_runClip;
        s_idleClip = AnimationClip{};
        s_walkClip = AnimationClip{};
        s_runClip = AnimationClip{};

        s_idleClip.duration = 1.0f;
        s_idleClip.jointCount = 1u;
        s_idleClip.tracks[0].keyframeCount = 2u;
        s_idleClip.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{0.0f, 0.0f, 0.0f}, Quaternion::Identity(), Point3D{1.0f, 1.0f, 1.0f}};
        s_idleClip.tracks[0].keyframes[1] = JointKeyframe{1.0f, Point3D{0.0f, 2.0f, 0.0f}, Quaternion::Identity(), Point3D{1.0f, 1.0f, 1.0f}};

        s_walkClip.duration = 1.0f;
        s_walkClip.jointCount = 1u;
        s_walkClip.tracks[0].keyframeCount = 2u;
        s_walkClip.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{2.0f, 0.0f, 0.0f}, Quaternion::Identity(), Point3D{1.0f, 1.0f, 1.0f}};
        s_walkClip.tracks[0].keyframes[1] = JointKeyframe{1.0f, Point3D{2.0f, 4.0f, 0.0f}, Quaternion::Identity(), Point3D{1.0f, 1.0f, 1.0f}};

        s_runClip.duration = 0.5f;
        s_runClip.jointCount = 1u;
        s_runClip.tracks[0].keyframeCount = 2u;
        s_runClip.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{6.0f, 0.0f, 0.0f}, Quaternion::Identity(), Point3D{1.0f, 1.0f, 1.0f}};
        s_runClip.tracks[0].keyframes[1] = JointKeyframe{0.5f, Point3D{6.0f, 8.0f, 0.0f}, Quaternion::Identity(), Point3D{1.0f, 1.0f, 1.0f}};

        static ECSWorld s_bsWorld;
        s_bsWorld.Clear();
        const Entity ent = s_bsWorld.CreateEntity();
        auto& skelComp = s_bsWorld.AddComponent<SkeletalMeshComponent>(ent, &s_bsSkel);
        auto& animComp = s_bsWorld.AddComponent<AnimatorComponent>(ent);
        animComp.SetBlendSpace1D(&s_idleClip, &s_walkClip, &s_runClip, 0.5f, true);

        const float testU[5] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
        const float expectedX[5] = {0.0f, 1.0f, 2.0f, 4.0f, 6.0f};
        bool sweepOk = true;
        for (int idx = 0; idx < 5; ++idx) {
            animComp.SetBlendSpaceParameter(testU[idx]);
            AnimationSystem::Update(s_bsWorld, 0.0f);
            if (std::fabs(skelComp.localSQT[0].translation.x - expectedX[idx]) > 1e-4f ||
                !matFinite(skelComp.skinningMatrices[0])) {
                sweepOk = false;
                break;
            }
        }

        // Sincronizacion de fase con duraciones distintas: u = 0.75 -> alpha = 0.5 entre Walk(1.0s) y Run(0.5s) => blendedDur = 0.75s
        // dt = 0.375s -> normalizedPhase = 0.5 -> Walk@0.5s (y=2.0) y Run@0.25s (y=4.0) => y mezclada = 3.0
        animComp.SetBlendSpaceParameter(0.75f);
        AnimationSystem::Update(s_bsWorld, 0.375f);
        const bool phaseSyncOk = std::fabs(animComp.blendSpace1D.normalizedPhase - 0.5f) < 1e-4f &&
                                 std::fabs(skelComp.localSQT[0].translation.x - 4.0f) < 1e-4f &&
                                 std::fabs(skelComp.localSQT[0].translation.y - 3.0f) < 1e-4f &&
                                 matFinite(skelComp.skinningMatrices[0]);

        s_bsWorld.Clear();

        const bool ok = sweepOk && phaseSyncOk;
        outReport.Record("CORE", "ANIM_BLEND_SPACE_1D", ok,
                         ok ? "BLEND SPACE 1D + PHASE SYNC OK" : "FALLO BLEND SPACE 1D");
    }
}

} // namespace Neleo::Diagnostics
