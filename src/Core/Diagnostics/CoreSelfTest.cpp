#include "Core/Diagnostics/CoreSelfTest.hpp"
#include "Core/Diagnostics/EngineProfiler.hpp"
#include "Core/Containers/FixedVector.hpp"
#include "Core/Containers/FlatHashMap.hpp"
#include "Core/Containers/RingBuffer.hpp"
#include "Core/JobSystem.hpp"
#include "Core/Spatial/Frustum.hpp"
#include "Core/Spatial/SceneBVH.hpp"
#include "Core/Spatial/PortalCuller.hpp"
#include "Core/Spatial/StacklessBVH.hpp"
#include "Core/Math/PRNG.hpp"
#include "Core/Math/SimdMath.hpp"
#include "Core/Math/SplineCurve.hpp"
#include "Core/ECS/ComponentReflection.hpp"
#include "Core/ECS/ECSConcurrentScheduler.hpp"
#include "Core/ECS/SceneSerializer.hpp"
#include "Core/ECS/WorldChunkManager.hpp"
#include "Core/ECS/Components/AnimatorComponent.hpp"
#include "Core/ECS/Components/MotionMatchingComponent.hpp"
#include "Core/ECS/Components/SkeletalMeshComponent.hpp"
#include "Core/ECS/Components/TransformComponent.hpp"
#include "Core/ECS/Systems/AnimationSystem.hpp"
#include "Core/ECS/Systems/MotionMatchingSystem.hpp"
#include "Core/ECS/Systems/CullingSystem.hpp"
#include "Core/Storage/CryptoHMAC.hpp"
#include "Core/Storage/StorageManager.hpp"
#include "Core/Spatial/SpatialBVH.hpp"
#include "Core/Config/CVarRegistry.hpp"
#include "Core/Config/EngineConfig.hpp"
#include "Core/Config/PlatformTier.hpp"
#include "Core/Localization/LocalizationManager.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <thread>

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

    // 17. [Fase 4b] World Chunk Streaming (.wchunk 256B + Async Core 2 + Histeresis)
    {
        StorageManager::Initialize();
        VirtualFileSystem::Instance().Initialize();

        static constexpr std::string_view kChunk00Text =
            "[Entity \"Chunk0_A\"]\n"
            "Transform.position = 4.0, 0.0, 4.0\n"
            "[Entity \"Chunk0_B\"]\n"
            "Transform.position = 12.0, 1.0, 8.0\n";

        static constexpr std::string_view kChunk10Text =
            "[Entity \"Chunk1_A\"]\n"
            "Transform.position = 40.0, 2.0, 4.0\n";

        alignas(256) uint8_t packed00[1024]{};
        size_t packedSize00 = 0u;
        const bool packOk = WorldChunkManager::PackSceneTextToChunkBuffer(
            WorldChunkCoord{0, 0}, 32.0f, kChunk00Text, packed00, sizeof(packed00), &packedSize00);

        WorldChunkHeader parsedHdr{};
        std::string_view payloadView{};
        const bool verifyOk = packOk &&
                              (packedSize00 >= 256u) &&
                              ((packedSize00 % 256u) == 0u) &&
                              WorldChunkManager::ParseChunkHeader(packed00, packedSize00, parsedHdr) &&
                              (parsedHdr.cellX == 0) &&
                              (parsedHdr.cellZ == 0) &&
                              (parsedHdr.entityHintCount == 2u) &&
                              WorldChunkManager::VerifyChunkBuffer(packed00, packedSize00, parsedHdr, payloadView) &&
                              (payloadView == kChunk00Text);

        // Alterar 1 byte del payload debe invalidar CRC-32
        bool crcDetectOk = false;
        if (verifyOk && packedSize00 > sizeof(WorldChunkHeader)) {
            packed00[sizeof(WorldChunkHeader)] ^= 0x5Au;
            WorldChunkHeader badHdr{};
            std::string_view badPayload{};
            crcDetectOk = !WorldChunkManager::VerifyChunkBuffer(packed00, packedSize00, badHdr, badPayload);
        }

        const bool save00Ok = WorldChunkManager::SaveChunkToVFS(
            "selftest_chunks/chunk_0_0.wchunk", WorldChunkCoord{0, 0}, 32.0f, kChunk00Text);
        const bool save10Ok = WorldChunkManager::SaveChunkToVFS(
            "selftest_chunks/chunk_1_0.wchunk", WorldChunkCoord{1, 0}, 32.0f, kChunk10Text);
        bool probeReadOk = false;
        if (save00Ok && save10Ok) {
            VFSAlignedBuffer probeBuf{};
            probeReadOk = VirtualFileSystem::Instance().ReadFileAligned(
                "save:/selftest_chunks/chunk_0_0.wchunk",
                probeBuf,
                WorldChunkManager::WCHUNK_ALIGNMENT,
                MemoryTag::General,
                "WChunkProbe");
            if (probeBuf.IsValid()) {
                VirtualFileSystem::FreeAlignedBuffer(probeBuf);
            }
        }
        const bool useSavePrefix = (save00Ok && save10Ok && probeReadOk);

        const char* path00 = useSavePrefix
            ? "save:/selftest_chunks/chunk_0_0.wchunk"
            : "content:/selftest_chunks/chunk_0_0.wchunk";
        const char* path10 = useSavePrefix
            ? "save:/selftest_chunks/chunk_1_0.wchunk"
            : "content:/selftest_chunks/chunk_1_0.wchunk";
        const char* pattern = useSavePrefix
            ? "save:/selftest_chunks/chunk_%d_%d.wchunk"
            : "content:/selftest_chunks/chunk_%d_%d.wchunk";

        bool step1Ok = false;
        bool step2Ok = false;
        bool step3Ok = false;
        bool autoOk = false;
        bool saveOverOk = false;
        bool overRejectOk = false;
        bool streamOk = false;
        if (verifyOk && crcDetectOk) {
            static WorldChunkManager s_chunkMgr;
            static ECSWorld s_chunkWorld;
            s_chunkWorld.Clear();
            s_chunkMgr.ClearRegistry(s_chunkWorld);

            WorldChunkConfig cfg{};
            cfg.cellSize = 32.0f;
            cfg.loadRadius = 0;
            cfg.unloadRadius = 1;
            cfg.maxConcurrentLoads = 2u;
            cfg.maxMountsPerFrame = 2u;
            cfg.autoResolvePattern = false;
            s_chunkMgr.Configure(cfg);

            const bool regOk =
                s_chunkMgr.RegisterChunk(WorldChunkCoord{0, 0}, path00) &&
                s_chunkMgr.RegisterChunk(WorldChunkCoord{1, 0}, path10);

            // Cargar celda (0, 0) en Core 2
            s_chunkMgr.Update(s_chunkWorld, Point3D{4.0f, 0.0f, 4.0f});
            for (int iter = 0; iter < 500; ++iter) {
                if (s_chunkMgr.GetChunkState(WorldChunkCoord{0, 0}) != WorldChunkState::Loading) {
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                s_chunkMgr.Update(s_chunkWorld, Point3D{4.0f, 0.0f, 4.0f});
            }

            step1Ok = regOk &&
                      (s_chunkMgr.GetChunkState(WorldChunkCoord{0, 0}) == WorldChunkState::Loaded) &&
                      (s_chunkMgr.GetChunkState(WorldChunkCoord{1, 0}) == WorldChunkState::Unloaded) &&
                      (s_chunkWorld.GetLivingEntityCount() == 2u);

            // Mover foco a celda (1, 0): (0, 0) debe mantenerse cargada por histeresis (unloadRadius = 1)
            s_chunkMgr.Update(s_chunkWorld, Point3D{40.0f, 0.0f, 4.0f});
            for (int iter = 0; iter < 500; ++iter) {
                if (s_chunkMgr.GetChunkState(WorldChunkCoord{1, 0}) != WorldChunkState::Loading) {
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                s_chunkMgr.Update(s_chunkWorld, Point3D{40.0f, 0.0f, 4.0f});
            }

            step2Ok = step1Ok &&
                      (s_chunkMgr.GetChunkState(WorldChunkCoord{0, 0}) == WorldChunkState::Loaded) &&
                      (s_chunkMgr.GetChunkState(WorldChunkCoord{1, 0}) == WorldChunkState::Loaded) &&
                      (s_chunkWorld.GetLivingEntityCount() == 3u);

            // Alejar foco a celda (3, 0): ambas celdas deben descargarse limpiamente
            s_chunkMgr.Update(s_chunkWorld, Point3D{100.0f, 0.0f, 4.0f});
            const WorldChunkStats stats = s_chunkMgr.GetStats();
            step3Ok = step2Ok &&
                      (s_chunkMgr.GetChunkState(WorldChunkCoord{0, 0}) == WorldChunkState::Unloaded) &&
                      (s_chunkMgr.GetChunkState(WorldChunkCoord{1, 0}) == WorldChunkState::Unloaded) &&
                      (s_chunkWorld.GetLivingEntityCount() == 0u) &&
                      (stats.totalMounts == 2u) &&
                      (stats.totalUnloads == 2u) &&
                      (stats.totalErrors == 0u);

            s_chunkMgr.ClearRegistry(s_chunkWorld);
            s_chunkWorld.Clear();

            // Subcaso (a): autoResolvePattern = true con chunk_0_0.wchunk
            WorldChunkConfig autoCfg{};
            autoCfg.cellSize = 32.0f;
            autoCfg.loadRadius = 0;
            autoCfg.unloadRadius = 1;
            autoCfg.maxConcurrentLoads = 1u;
            autoCfg.maxMountsPerFrame = 1u;
            autoCfg.autoResolvePattern = true;
            autoCfg.pathPattern = pattern;
            s_chunkMgr.Configure(autoCfg);

            s_chunkMgr.Update(s_chunkWorld, Point3D{4.0f, 0.0f, 4.0f});
            for (int iter = 0; iter < 500; ++iter) {
                if (s_chunkMgr.GetChunkState(WorldChunkCoord{0, 0}) != WorldChunkState::Loading) {
                    break;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                s_chunkMgr.Update(s_chunkWorld, Point3D{4.0f, 0.0f, 4.0f});
            }
            autoOk = (s_chunkMgr.GetChunkState(WorldChunkCoord{0, 0}) == WorldChunkState::Loaded) &&
                     (s_chunkWorld.GetLivingEntityCount() == 2u);
            s_chunkMgr.ClearRegistry(s_chunkWorld);
            s_chunkWorld.Clear();

            // Subcaso (b): chunk con > MAX_ENTITIES_PER_CHUNK (65 entidades) debe fallar sin fugas en ECSWorld
            const char* overVfsPath = "content:/selftest_chunks/chunk_over.wchunk";
            if (useSavePrefix) {
                static char s_overText[4096];
                size_t off = 0u;
                for (int ei = 0; ei < 65 && off + 64u < sizeof(s_overText); ++ei) {
                    const int w = std::snprintf(s_overText + off, sizeof(s_overText) - off,
                                                "[Entity \"Over_%d\"]\nTransform.position = 0, 0, 0\n", ei);
                    if (w > 0) off += static_cast<size_t>(w);
                }
                saveOverOk = WorldChunkManager::SaveChunkToVFS(
                    "selftest_chunks/chunk_over.wchunk", WorldChunkCoord{2, 0}, 32.0f,
                    std::string_view(s_overText, off));
                overVfsPath = "save:/selftest_chunks/chunk_over.wchunk";
            } else {
                saveOverOk = true;
            }

            if (saveOverOk && step1Ok) {
                WorldChunkConfig overCfg{};
                overCfg.cellSize = 32.0f;
                overCfg.loadRadius = 0;
                overCfg.unloadRadius = 1;
                overCfg.maxConcurrentLoads = 1u;
                overCfg.maxMountsPerFrame = 1u;
                overCfg.autoResolvePattern = false;
                s_chunkMgr.Configure(overCfg);
                if (s_chunkMgr.RegisterChunk(WorldChunkCoord{2, 0}, overVfsPath)) {
                    s_chunkMgr.Update(s_chunkWorld, Point3D{68.0f, 0.0f, 4.0f});
                    for (int iter = 0; iter < 500; ++iter) {
                        if (s_chunkMgr.GetChunkState(WorldChunkCoord{2, 0}) != WorldChunkState::Loading) {
                            break;
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                        s_chunkMgr.Update(s_chunkWorld, Point3D{68.0f, 0.0f, 4.0f});
                    }
                    const WorldChunkStats overStats = s_chunkMgr.GetStats();
                    overRejectOk = (s_chunkMgr.GetChunkState(WorldChunkCoord{2, 0}) == WorldChunkState::Failed) &&
                                   (s_chunkWorld.GetLivingEntityCount() == 0u) &&
                                   (overStats.totalErrors >= 1u);
                }
                s_chunkMgr.ClearRegistry(s_chunkWorld);
                s_chunkWorld.Clear();
            }

            if (useSavePrefix) {
                char overPath[256]{};
                if (StorageManager::ResolveSavePath("selftest_chunks/chunk_over.wchunk", overPath, sizeof(overPath))) {
                    std::remove(overPath);
                }
            }

            streamOk = step3Ok && autoOk && saveOverOk && overRejectOk;
        }

        // Limpieza de archivos temporales de prueba
        if (useSavePrefix) {
            char tmpPath[256]{};
            if (StorageManager::ResolveSavePath("selftest_chunks/chunk_0_0.wchunk", tmpPath, sizeof(tmpPath))) {
                std::remove(tmpPath);
            }
            if (StorageManager::ResolveSavePath("selftest_chunks/chunk_1_0.wchunk", tmpPath, sizeof(tmpPath))) {
                std::remove(tmpPath);
            }
        }

        const bool ok = verifyOk && crcDetectOk && streamOk;
        static char s_chunkErr[64]{};
        if (!ok) {
            std::snprintf(s_chunkErr, sizeof(s_chunkErr),
                          "FALLO WCHUNK V%u C%u S%u 1%u 2%u 3%u A%u O%u",
                          verifyOk ? 1u : 0u, crcDetectOk ? 1u : 0u, useSavePrefix ? 1u : 0u,
                          step1Ok ? 1u : 0u, step2Ok ? 1u : 0u, step3Ok ? 1u : 0u,
                          autoOk ? 1u : 0u, overRejectOk ? 1u : 0u);
        }
        outReport.Record("CORE", "WORLD_CHUNK_STREAMING", ok,
                         ok ? (useSavePrefix ? "WCHUNK 256B + CRC32 + ASYNC STREAMING OK"
                                             : "WCHUNK 256B + CRC32 + ASYNC CONTENT OK")
                            : s_chunkErr);
    }

    // 18. [Fase 1 - 4a Ed.] SIMD Paired Singles (PPC750CL) / SSE2 Parity
    {
        auto nearEq = [](float x, float y, float eps = 1e-4f) -> bool {
            return std::isfinite(x) && std::fabs(x - y) <= eps;
        };
        auto vecNear4 = [&](const SimdVec4& v, float ex, float ey, float ez, float ew, float eps = 1e-4f) -> bool {
            return nearEq(v.x(), ex, eps) && nearEq(v.y(), ey, eps) &&
                   nearEq(v.z(), ez, eps) && nearEq(v.w(), ew, eps);
        };

        const SimdVec4 a(2.0f, -3.5f, 4.0f, 1.5f);
        const SimdVec4 b(-1.5f, 5.0f, -2.0f, 3.0f);
        const SimdVec4 c(0.5f, 1.0f, -1.0f, 2.0f);

        const bool arithOk =
            vecNear4(a + b, 0.5f, 1.5f, 2.0f, 4.5f) &&
            vecNear4(a - b, 3.5f, -8.5f, 6.0f, -1.5f) &&
            vecNear4(a * b, -3.0f, -17.5f, -8.0f, 4.5f) &&
            vecNear4(a * 2.5f, 5.0f, -8.75f, 10.0f, 3.75f) &&
            vecNear4(SimdVec4::MulAdd(a, b, c), -2.5f, -16.5f, -9.0f, 6.5f) &&
            vecNear4(SimdVec4::Min(a, b), -1.5f, -3.5f, -2.0f, 1.5f) &&
            vecNear4(SimdVec4::Max(a, b), 2.0f, 5.0f, 4.0f, 3.0f) &&
            vecNear4(SimdVec4::Abs(b), 1.5f, 5.0f, 2.0f, 3.0f);

        const float dot3 = SimdVec4::Dot3(a, b);
        const float dot4 = SimdVec4::Dot4(a, b);
        const bool dotOk = nearEq(dot3, -28.5f) && nearEq(dot4, -24.0f);

        const SimdVec4 rsqrtPos = SimdVec4::ReciprocalSqrtFast(SimdVec4(4.0f, 9.0f, 25.0f, 0.25f));
        const SimdVec4 rsqrtSafe = SimdVec4::ReciprocalSqrtFast(SimdVec4(0.0f, -4.0f, 1.0f, 16.0f));
        const bool rsqrtOk =
            vecNear4(rsqrtPos, 0.5f, 1.0f / 3.0f, 0.2f, 2.0f, 1e-3f) &&
            std::isfinite(rsqrtSafe.x()) && rsqrtSafe.x() > 1e5f &&
            std::isfinite(rsqrtSafe.y()) && rsqrtSafe.y() > 1e5f &&
            nearEq(rsqrtSafe.z(), 1.0f, 1e-3f) &&
            nearEq(rsqrtSafe.w(), 0.25f, 1e-3f);

        Matrix4x4 mat = Matrix4x4::Identity();
        // Column-major: col0=(0,1,0,0), col1=(-1,0,0,0), col2=(0,0,2,0), col3=(3,4,5,1)
        mat.m[0] = 0.0f;  mat.m[1] = 1.0f;  mat.m[2] = 0.0f;  mat.m[3] = 0.0f;
        mat.m[4] = -1.0f; mat.m[5] = 0.0f;  mat.m[6] = 0.0f;  mat.m[7] = 0.0f;
        mat.m[8] = 0.0f;  mat.m[9] = 0.0f;  mat.m[10] = 2.0f; mat.m[11] = 0.0f;
        mat.m[12] = 3.0f; mat.m[13] = 4.0f; mat.m[14] = 5.0f; mat.m[15] = 1.0f;
        const SimdVec4 tr = SimdKernel::TransformVec4(mat, SimdVec4(2.0f, 3.0f, 4.0f, 1.0f));
        // x = -3 + 3 = 0, y = 2 + 4 = 6, z = 8 + 5 = 13, w = 1
        const bool matOk = vecNear4(tr, 0.0f, 6.0f, 13.0f, 1.0f);

        FrustumPlane planes[6]{};
        planes[0] = {Point3D{ 1.0f,  0.0f,  0.0f}, 10.0f}; // x >= -10
        planes[1] = {Point3D{-1.0f,  0.0f,  0.0f}, 10.0f}; // x <= 10
        planes[2] = {Point3D{ 0.0f,  1.0f,  0.0f}, 10.0f}; // y >= -10
        planes[3] = {Point3D{ 0.0f, -1.0f,  0.0f}, 10.0f}; // y <= 10
        planes[4] = {Point3D{ 0.0f,  0.0f,  1.0f}, 10.0f}; // z >= -10
        planes[5] = {Point3D{ 0.0f,  0.0f, -1.0f}, 10.0f}; // z <= 10

        const float cx[4] = {0.0f, 15.0f, 11.5f, 0.0f};
        const float cy[4] = {0.0f,  0.0f,  0.0f, 0.0f};
        const float cz[4] = {0.0f,  0.0f,  0.0f, -15.0f};
        const float cr[4] = {1.0f,  1.0f,  2.0f, 1.0f};
        const uint32_t frustumMask = SimdKernel::TestSpheresAgainstFrustumSOA4(planes, cx, cy, cz, cr);
        const bool frustumOk = (frustumMask == 0x5u);

        const bool ok = arithOk && dotOk && rsqrtOk && matOk && frustumOk;
        outReport.Record("CORE", "SIMD_PAIRED_SINGLES_PARITY", ok,
                         ok ? "SIMD VEC4 + MAT4 + FRUSTUM SOA4 PARITY OK" : "FALLO SIMD PARITY");
    }

    // 19. [Fase 1 - 4a Ed.] Contenedores Zero-Alloc Alineados a 32 B
    {
        struct TrackedItem {
            static int& AliveCount() noexcept {
                static int s_alive = 0;
                return s_alive;
            }
            int id{0};
            explicit TrackedItem(int v = 0) noexcept : id(v) { ++AliveCount(); }
            TrackedItem(const TrackedItem& o) noexcept : id(o.id) { ++AliveCount(); }
            TrackedItem(TrackedItem&& o) noexcept : id(o.id) { o.id = -1; ++AliveCount(); }
            TrackedItem& operator=(const TrackedItem& o) noexcept { id = o.id; return *this; }
            TrackedItem& operator=(TrackedItem&& o) noexcept { id = o.id; o.id = -1; return *this; }
            ~TrackedItem() noexcept { --AliveCount(); }
        };

        TrackedItem::AliveCount() = 0;
        bool fixedOk = false;
        {
            FixedVector<TrackedItem, 4> fv;
            const bool alignOk = (alignof(FixedVector<TrackedItem, 4>) >= 32u);
            const bool p1 = fv.PushBack(TrackedItem(10));
            const bool p2 = (fv.TryEmplaceBack(20) != nullptr);
            const bool p3 = fv.PushBack(TrackedItem(30));
            const bool p4 = fv.PushBack(TrackedItem(40));
            const bool p5Reject = !fv.PushBack(TrackedItem(50));
            const bool ptrAlignOk = (reinterpret_cast<uintptr_t>(fv.Data()) % 32u) == 0u;
            const bool eraseOk = fv.EraseSwap(1u) && fv.Size() == 3u && fv[1].id == 40 && fv[2].id == 30;
            FixedVector<TrackedItem, 4> copyFv(fv);
            FixedVector<TrackedItem, 4> moveFv(std::move(copyFv));
            fixedOk = alignOk && ptrAlignOk && p1 && p2 && p3 && p4 && p5Reject && eraseOk &&
                      (moveFv.Size() == 3u) && (copyFv.Empty());
        }
        fixedOk = fixedOk && (TrackedItem::AliveCount() == 0);

        RingBuffer<uint32_t, 4> rb;
        const bool rAlignOk = (alignof(RingBuffer<uint32_t, 4>) >= 32u);
        bool rbOk = rAlignOk && rb.Push(1u) && rb.Push(2u) && rb.Push(3u) && rb.Push(4u) && !rb.Push(5u);
        rb.PushOverwrite(5u);
        uint32_t v0 = 0u, v1 = 0u, v2 = 0u, v3 = 0u;
        rbOk = rbOk &&
               (rb.PeekFront() && *rb.PeekFront() == 2u) &&
               (rb.PeekAt(2u) && *rb.PeekAt(2u) == 4u) &&
               rb.Pop(v0) && rb.Pop(v1) && rb.Pop(v2) && rb.Pop(v3) &&
               (v0 == 2u && v1 == 3u && v2 == 4u && v3 == 5u) &&
               rb.Empty();

        struct CollideHash {
            size_t operator()(uint32_t k) const noexcept { return static_cast<size_t>(k & 0x3u); }
        };
        FlatHashMap<uint32_t, uint32_t, 16, CollideHash> map;
        const bool mAlignOk = (alignof(decltype(map)) >= 32u);
        bool mapOk = mAlignOk &&
                     map.Insert(1u, 100u) &&
                     map.Insert(5u, 500u) &&
                     map.Insert(9u, 900u) &&
                     map.Insert(5u, 555u) &&
                     (map.Size() == 3u);
        mapOk = mapOk && map.Erase(5u) && !map.Contains(5u) &&
                (map.Find(9u) && *map.Find(9u) == 900u) &&
                map.Insert(13u, 1300u) &&
                (map.TombstoneCount() == 0u) &&
                (map.Find(13u) && *map.Find(13u) == 1300u);
        map.Clear();
        mapOk = mapOk && map.Empty() && (map.TombstoneCount() == 0u);

        const bool ok = fixedOk && rbOk && mapOk;
        outReport.Record("CORE", "CORE_FIXED_CONTAINERS", ok,
                         ok ? "FIXEDVECTOR + RINGBUFFER + FLATHASHMAP 32B OK" : "FALLO CORE CONTAINERS");
    }

    // 20. [Fase 2 - 4a Ed.] Compresion de Animaciones (Smallest-Three + 16-bit + Decimacion)
    {
        static AnimationClip s_srcClip;
        static CompressedAnimationClip s_cmpClip;
        s_srcClip = AnimationClip{};
        s_cmpClip = CompressedAnimationClip{};

        s_srcClip.duration = 2.0f;
        s_srcClip.frameRate = 30.0f;
        s_srcClip.isLooping = false;
        s_srcClip.jointCount = 2u;

        // Track 0: 9 keyframes estrictamente lineales/colineales -> debe reducirse a 2 keyframes
        // Track 1: 5 keyframes con cambio angular no lineal en el punto medio
        constexpr float kPi = 3.1415926535f;
        s_srcClip.tracks[0].keyframeCount = 9u;
        for (uint32_t k = 0u; k < 9u; ++k) {
            const float u = static_cast<float>(k) / 8.0f;
            const float t = u * 2.0f;
            const Quaternion q = Quaternion::FromAxisAngle(Point3D{0.0f, 1.0f, 0.0f}, u * (kPi * 0.5f));
            s_srcClip.tracks[0].keyframes[k] = JointKeyframe{
                t,
                Point3D{u * 4.0f, -2.0f + u * 6.0f, 1.0f},
                q,
                Point3D{1.0f + u * 0.5f, 1.0f, 1.0f}
            };
        }

        s_srcClip.tracks[1].keyframeCount = 5u;
        s_srcClip.tracks[1].keyframes[0] = JointKeyframe{0.0f, Point3D{0, 0, 0}, Quaternion::Identity(), Point3D{1, 1, 1}};
        s_srcClip.tracks[1].keyframes[1] = JointKeyframe{0.5f, Point3D{0.5f, 0, 0}, Quaternion::FromAxisAngle(Point3D{1, 0, 0}, 0.25f), Point3D{1, 1, 1}};
        s_srcClip.tracks[1].keyframes[2] = JointKeyframe{1.0f, Point3D{2.0f, 3.0f, 0}, Quaternion::FromAxisAngle(Point3D{0, 0, 1}, 1.2f), Point3D{1.2f, 1.2f, 1.2f}};
        s_srcClip.tracks[1].keyframes[3] = JointKeyframe{1.5f, Point3D{1.0f, 1.5f, 0}, Quaternion::FromAxisAngle(Point3D{0, 0, 1}, 0.6f), Point3D{1.1f, 1.1f, 1.1f}};
        s_srcClip.tracks[1].keyframes[4] = JointKeyframe{2.0f, Point3D{0, 0, 0}, Quaternion::Identity(), Point3D{1, 1, 1}};

        s_cmpClip.CompressFrom(s_srcClip, 1e-3f, 2e-3f, 1e-3f);

        const bool reducedOk = (s_cmpClip.tracks[0].keyframeCount < 9u) &&
                               (s_cmpClip.GetTotalKeyframeCount() < 14u) &&
                               (s_cmpClip.GetCompressionRatio(s_srcClip) > 2.0f);

        bool accuracyOk = true;
        const float sampleTimes[5] = {0.0f, 0.5f, 1.0f, 1.5f, 2.0f};
        for (float st : sampleTimes) {
            JointTransform refPose[2]{};
            JointTransform cmpPose[2]{};
            s_srcClip.SampleSQTPose(st, refPose, 2u);
            s_cmpClip.SampleSQTPose(st, cmpPose, 2u);
            for (int j = 0; j < 2; ++j) {
                const float errT = std::max({
                    std::fabs(refPose[j].translation.x - cmpPose[j].translation.x),
                    std::fabs(refPose[j].translation.y - cmpPose[j].translation.y),
                    std::fabs(refPose[j].translation.z - cmpPose[j].translation.z)
                });
                const float errS = std::max({
                    std::fabs(refPose[j].scale.x - cmpPose[j].scale.x),
                    std::fabs(refPose[j].scale.y - cmpPose[j].scale.y),
                    std::fabs(refPose[j].scale.z - cmpPose[j].scale.z)
                });
                const float dotQ = std::clamp(
                    std::fabs(Quaternion::Dot(refPose[j].rotation.Normalized(), cmpPose[j].rotation.Normalized())),
                    0.0f, 1.0f);
                const float errAngle = 2.0f * std::acos(dotQ);
                if (errT > 3e-3f || errS > 3e-3f || errAngle > 6e-3f) {
                    accuracyOk = false;
                }
            }
        }

        const bool ok = reducedOk && accuracyOk;
        outReport.Record("CORE", "ANIM_COMPRESSION_ACCURACY", ok,
                         ok ? "SMALLEST-THREE + 16-BIT + KEYFRAME DECIMATION OK" : "FALLO ANIM COMPRESSION");
    }

    // 21. [Fase 2 - 4a Ed.] Action State Machine (float / bool / trigger + minExitTime)
    {
        static Skeleton s_asmSkel;
        s_asmSkel = Skeleton{};
        s_asmSkel.jointCount = 1u;
        std::snprintf(s_asmSkel.joints[0].name, sizeof(s_asmSkel.joints[0].name), "Root");
        s_asmSkel.joints[0].parentIndex = -1;

        static AnimationClip s_idle;
        static AnimationClip s_walk;
        static AnimationClip s_jump;
        s_idle = AnimationClip{};
        s_walk = AnimationClip{};
        s_jump = AnimationClip{};

        s_idle.duration = 1.0f; s_idle.isLooping = true; s_idle.jointCount = 1u;
        s_idle.tracks[0].keyframeCount = 1u;
        s_idle.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{0, 0, 0}, Quaternion::Identity(), Point3D{1, 1, 1}};

        s_walk.duration = 1.0f; s_walk.isLooping = true; s_walk.jointCount = 1u;
        s_walk.tracks[0].keyframeCount = 1u;
        s_walk.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{2, 0, 0}, Quaternion::Identity(), Point3D{1, 1, 1}};

        s_jump.duration = 1.0f; s_jump.isLooping = false; s_jump.jointCount = 1u;
        s_jump.tracks[0].keyframeCount = 1u;
        s_jump.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{0, 4, 0}, Quaternion::Identity(), Point3D{1, 1, 1}};

        static ECSWorld s_asmWorld;
        s_asmWorld.Clear();
        const Entity ent = s_asmWorld.CreateEntity();
        auto& skelComp = s_asmWorld.AddComponent<SkeletalMeshComponent>(ent, &s_asmSkel);
        auto& animComp = s_asmWorld.AddComponent<AnimatorComponent>(ent);

        const uint8_t stIdle = animComp.stateMachine.AddState(&s_idle, true, 1.0f, 1u);
        const uint8_t stWalk = animComp.stateMachine.AddState(&s_walk, true, 1.0f, 2u);
        const uint8_t stJump = animComp.stateMachine.AddState(&s_jump, false, 1.0f, 3u);

        const uint8_t pSpeed = animComp.stateMachine.AddParam(ASMParamType::Float, 10u);
        const uint8_t pJump = animComp.stateMachine.AddParam(ASMParamType::Trigger, 11u);
        const uint8_t pGrounded = animComp.stateMachine.AddParam(ASMParamType::Bool, 12u);

        const bool trOk =
            animComp.stateMachine.AddTransition(stIdle, stWalk, pSpeed, ASMCompareOp::Greater, 0.5f, 0.2f, 0.0f) &&
            animComp.stateMachine.AddTransition(stWalk, stJump, pJump, ASMCompareOp::TriggerSet, 0.0f, 0.1f, 0.0f, false, true) &&
            animComp.stateMachine.AddTransition(stJump, stIdle, pGrounded, ASMCompareOp::BoolTrue, 0.0f, 0.15f, 0.5f);
        const bool enableOk = animComp.EnableStateMachine(stIdle);

        AnimationSystem::Update(s_asmWorld, 0.05f);
        const bool stepIdleOk = (animComp.stateMachine.GetCurrentState() == stIdle) &&
                                (std::fabs(skelComp.localSQT[0].translation.x - 0.0f) < 1e-4f);

        animComp.stateMachine.SetFloat(pSpeed, 1.0f);
        AnimationSystem::Update(s_asmWorld, 0.05f);
        const bool stepWalkOk = (animComp.stateMachine.GetCurrentState() == stWalk) && animComp.IsCrossFading();

        animComp.stateMachine.SetTrigger(pJump);
        AnimationSystem::Update(s_asmWorld, 0.05f);
        const bool stepJumpOk = (animComp.stateMachine.GetCurrentState() == stJump) &&
                                (!animComp.stateMachine.params[pJump].boolValue);

        // Con grounded=true pero normTime < 0.5 no debe salir aun de Jump
        animComp.stateMachine.SetBool(pGrounded, true);
        AnimationSystem::Update(s_asmWorld, 0.20f); // playbackTime = 0.25 < 0.5
        const bool holdExitOk = (animComp.stateMachine.GetCurrentState() == stJump);

        AnimationSystem::Update(s_asmWorld, 0.35f); // playbackTime 0.25 + 0.35 = 0.60 >= 0.5 -> sale a Idle
        const bool exitIdleOk = (animComp.stateMachine.GetCurrentState() == stIdle);

        // Transicion instantanea (crossFadeDuration = 0.0f) debe preservar stateMachine.enabled
        const uint8_t pInstant = animComp.stateMachine.AddParam(ASMParamType::Trigger, 13u);
        const bool instantTrOk = animComp.stateMachine.AddTransition(
            stIdle, stWalk, pInstant, ASMCompareOp::TriggerSet, 0.0f, 0.0f, 0.0f, false, true);
        animComp.stateMachine.SetFloat(pSpeed, 0.0f);
        animComp.stateMachine.SetTrigger(pInstant);
        AnimationSystem::Update(s_asmWorld, 0.02f);
        const bool instantOk = instantTrOk &&
                               (animComp.stateMachine.GetCurrentState() == stWalk) &&
                               animComp.stateMachine.IsActive() &&
                               !animComp.IsCrossFading();

        s_asmWorld.Clear();
        const bool ok = trOk && enableOk && stepIdleOk && stepWalkOk && stepJumpOk && holdExitOk && exitIdleOk && instantOk;
        outReport.Record("CORE", "ANIM_STATE_MACHINE_TRANSITIONS", ok,
                         ok ? "ASM FLOAT/BOOL/TRIGGER + EXIT TIME OK" : "FALLO ANIM STATE MACHINE");
    }

    // 22. [Fase 2 - 4a Ed.] Blend Space 2D bilineal + Phase Sync
    {
        static Skeleton s_bs2Skel;
        s_bs2Skel = Skeleton{};
        s_bs2Skel.jointCount = 1u;
        std::snprintf(s_bs2Skel.joints[0].name, sizeof(s_bs2Skel.joints[0].name), "Root");
        s_bs2Skel.joints[0].parentIndex = -1;

        static AnimationClip s_c00, s_c10, s_c01, s_c11;
        s_c00 = AnimationClip{}; s_c10 = AnimationClip{};
        s_c01 = AnimationClip{}; s_c11 = AnimationClip{};

        auto setupCorner = [](AnimationClip& c, float dur, float x0, float z0, float y1) {
            c.duration = dur;
            c.isLooping = true;
            c.jointCount = 1u;
            c.tracks[0].keyframeCount = 2u;
            c.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{x0, 0.0f, z0}, Quaternion::Identity(), Point3D{1, 1, 1}};
            c.tracks[0].keyframes[1] = JointKeyframe{dur, Point3D{x0, y1, z0}, Quaternion::Identity(), Point3D{1, 1, 1}};
        };
        setupCorner(s_c00, 1.0f, -2.0f, 0.0f, 2.0f);
        setupCorner(s_c10, 1.0f,  2.0f, 0.0f, 2.0f);
        setupCorner(s_c01, 0.5f, -2.0f, 4.0f, 6.0f);
        setupCorner(s_c11, 0.5f,  2.0f, 4.0f, 6.0f);

        static ECSWorld s_bs2World;
        s_bs2World.Clear();
        const Entity ent = s_bs2World.CreateEntity();
        auto& skelComp = s_bs2World.AddComponent<SkeletalMeshComponent>(ent, &s_bs2Skel);
        auto& animComp = s_bs2World.AddComponent<AnimatorComponent>(ent);
        animComp.SetBlendSpace2D(&s_c00, &s_c10, &s_c01, &s_c11, -1.0f, 1.0f, 0.0f, 1.0f, true);

        // Verificar esquinas y centro (0.0, 0.5)
        animComp.SetBlendSpace2DParameters(-1.0f, 0.0f);
        AnimationSystem::Update(s_bs2World, 0.0f);
        const bool corner00Ok = (std::fabs(skelComp.localSQT[0].translation.x + 2.0f) < 1e-4f) &&
                                (std::fabs(skelComp.localSQT[0].translation.z - 0.0f) < 1e-4f);

        animComp.SetBlendSpace2DParameters(1.0f, 1.0f);
        AnimationSystem::Update(s_bs2World, 0.0f);
        const bool corner11Ok = (std::fabs(skelComp.localSQT[0].translation.x - 2.0f) < 1e-4f) &&
                                (std::fabs(skelComp.localSQT[0].translation.z - 4.0f) < 1e-4f);

        // En centro (0.0, 0.5): blendedDur = 0.5*1.0 + 0.5*0.5 = 0.75s -> dt = 0.375s => phase = 0.5
        // y promedio: row0@0.5s = 1.0, row1@0.25s = 3.0 -> centro = 2.0; x = 0.0, z = 2.0
        animComp.SetBlendSpace2DParameters(0.0f, 0.5f);
        AnimationSystem::Update(s_bs2World, 0.375f);
        const bool centerSyncOk = (std::fabs(animComp.blendSpace2D.normalizedPhase - 0.5f) < 1e-4f) &&
                                  (std::fabs(skelComp.localSQT[0].translation.x - 0.0f) < 1e-4f) &&
                                  (std::fabs(skelComp.localSQT[0].translation.y - 2.0f) < 1e-4f) &&
                                  (std::fabs(skelComp.localSQT[0].translation.z - 2.0f) < 1e-4f);

        // Esquinas parciales (solo esquina 3 presente en posicion (-1, 0) -> fallback sin division por cero)
        animComp.SetBlendSpace2D(nullptr, nullptr, nullptr, &s_c11, -1.0f, 1.0f, 0.0f, 1.0f, true);
        animComp.SetBlendSpace2DParameters(-1.0f, 0.0f);
        AnimationSystem::Update(s_bs2World, 0.0f);
        const bool partialFallbackOk = (std::fabs(skelComp.localSQT[0].translation.x - 2.0f) < 1e-4f) &&
                                       (std::fabs(skelComp.localSQT[0].translation.z - 4.0f) < 1e-4f);

        s_bs2World.Clear();
        const bool ok = corner00Ok && corner11Ok && centerSyncOk && partialFallbackOk;
        outReport.Record("CORE", "ANIM_BLEND_SPACE_2D", ok,
                         ok ? "BLEND SPACE 2D BILINEAR + PHASE SYNC OK" : "FALLO BLEND SPACE 2D");
    }

    // 23. [Fase 3 - 4a Ed.] Motion Matching Ligero (Database SIMD + MotionMatchingSystem)
    {
        static Skeleton s_mmSkel;
        s_mmSkel = Skeleton{};
        s_mmSkel.jointCount = 1u;
        std::snprintf(s_mmSkel.joints[0].name, sizeof(s_mmSkel.joints[0].name), "Root");
        s_mmSkel.joints[0].parentIndex = -1;

        static AnimationClip s_idleClip, s_walkClip, s_strafeClip;
        s_idleClip = AnimationClip{};
        s_walkClip = AnimationClip{};
        s_strafeClip = AnimationClip{};
        s_idleClip.duration = 1.0f;   s_idleClip.isLooping = true;   s_idleClip.jointCount = 1u;
        s_walkClip.duration = 1.0f;   s_walkClip.isLooping = true;   s_walkClip.jointCount = 1u;
        s_strafeClip.duration = 1.0f; s_strafeClip.isLooping = true; s_strafeClip.jointCount = 1u;

        s_idleClip.tracks[0].keyframeCount = 1u;
        s_idleClip.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{0, 0, 0}, Quaternion::Identity(), Point3D{1, 1, 1}};
        s_walkClip.tracks[0].keyframeCount = 1u;
        s_walkClip.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{0, 0, 3}, Quaternion::Identity(), Point3D{1, 1, 1}};
        s_strafeClip.tracks[0].keyframeCount = 1u;
        s_strafeClip.tracks[0].keyframes[0] = JointKeyframe{0.0f, Point3D{3, 0, 0}, Quaternion::Identity(), Point3D{1, 1, 1}};

        static MotionMatchingDatabase s_mmDb;
        s_mmDb.Clear();
        const uint16_t cIdle = s_mmDb.AddClip(&s_idleClip);
        const uint16_t cWalk = s_mmDb.AddClip(&s_walkClip);
        const uint16_t cStrafe = s_mmDb.AddClip(&s_strafeClip);

        MotionFeatureVector fIdle{};
        fIdle.SetTrajectoryDir(0.0f, 1.0f);
        fIdle.SetHipVelXZ(0.0f, 0.0f);

        MotionFeatureVector fWalk{};
        fWalk.SetTrajectoryPoint(0u, 0.0f, 0.6f);
        fWalk.SetTrajectoryPoint(1u, 0.0f, 1.2f);
        fWalk.SetTrajectoryPoint(2u, 0.0f, 1.8f);
        fWalk.SetTrajectoryDir(0.0f, 1.0f);
        fWalk.SetFeetPosXZ(-0.15f, 0.25f, 0.15f, -0.20f);
        fWalk.SetHipVelXZ(0.0f, 3.0f);

        MotionFeatureVector fStrafe{};
        fStrafe.SetTrajectoryPoint(0u, 0.5f, 0.0f);
        fStrafe.SetTrajectoryPoint(1u, 1.0f, 0.0f);
        fStrafe.SetTrajectoryPoint(2u, 1.5f, 0.0f);
        fStrafe.SetTrajectoryDir(1.0f, 0.0f);
        fStrafe.SetFeetPosXZ(0.25f, 0.0f, -0.25f, 0.0f);
        fStrafe.SetHipVelXZ(2.5f, 0.0f);

        const bool addFramesOk =
            s_mmDb.AddFrame(cIdle, 0.0f, fIdle) &&
            s_mmDb.AddFrame(cWalk, 0.35f, fWalk) &&
            s_mmDb.AddFrame(cStrafe, 0.45f, fStrafe);
        s_mmDb.ComputeNormalizationStats();

        MotionPoseRef qRef{};
        float qCost = 999.0f;
        const MotionFeatureVector weights = MotionFeatureVector::UniformWeights(1.0f);
        const bool directQueryOk =
            s_mmDb.QueryBestMatch(fWalk, weights, qRef, nullptr, &qCost) &&
            (qRef.clipIndex == cWalk) &&
            (std::fabs(qRef.sampleTime - 0.35f) < 1e-4f) &&
            (qCost < 1e-4f);

        static ECSWorld s_mmWorld;
        s_mmWorld.Clear();
        const Entity ent = s_mmWorld.CreateEntity();
        (void)s_mmWorld.AddComponent<SkeletalMeshComponent>(ent, &s_mmSkel);
        auto& animComp = s_mmWorld.AddComponent<AnimatorComponent>(ent, &s_idleClip, true, 1.0f);
        auto& mmComp = s_mmWorld.AddComponent<MotionMatchingComponent>(ent);
        mmComp.Configure(&s_mmDb, 0.10f, 0.20f, 0.05f);
        mmComp.desiredQuery = fStrafe;

        MotionMatchingSystem::Update(s_mmWorld, 0.016f);
        const bool sysTransitionOk = (animComp.nextClip == &s_strafeClip) &&
                                     animComp.IsCrossFading() &&
                                     (std::fabs(animComp.nextPlaybackTime - 0.45f) < 1e-4f);

        // Cambiar query a WalkForward y avanzar intervalo de busqueda
        mmComp.desiredQuery = fWalk;
        MotionMatchingSystem::Update(s_mmWorld, 0.12f);
        const bool sysRequeryOk = (animComp.nextClip == &s_walkClip) &&
                                  (std::fabs(animComp.nextPlaybackTime - 0.35f) < 1e-4f);

        s_mmWorld.Clear();
        s_mmDb.Clear();
        const bool ok = addFramesOk && directQueryOk && sysTransitionOk && sysRequeryOk;
        outReport.Record("CORE", "ANIM_MOTION_MATCHING_QUERY", ok,
                         ok ? "MOTION MATCHING SIMD 64B + CROSSFADE OK" : "FALLO MOTION MATCHING");
    }

    // 24. [Fase 3 - 4a Ed.] Planificador de Fases Concurrentes ECS
    {
        static ECSWorld s_schedWorld;
        s_schedWorld.Clear();
        for (int i = 0; i < 32; ++i) {
            const Entity e = s_schedWorld.CreateEntity();
            auto& tr = s_schedWorld.AddComponent<TransformComponent>(e);
            tr.position = Point3D{0.0f, 0.0f, 0.0f};
            (void)s_schedWorld.AddComponent<AnimatorComponent>(e, nullptr, true, 1.0f);
        }

        auto taskWriteTransform = [](ECSWorld& world, float /*dt*/, void* /*ud*/) {
            world.ForEach<TransformComponent>([](Entity /*e*/, TransformComponent& tr) {
                tr.position.x += 10.0f;
            });
        };
        auto taskReadTransform = [](ECSWorld& /*world*/, float /*dt*/, void* /*ud*/) {};
        auto taskWriteAnimator = [](ECSWorld& world, float /*dt*/, void* /*ud*/) {
            world.ForEach<AnimatorComponent>([](Entity /*e*/, AnimatorComponent& anim) {
                anim.playbackSpeed += 2.0f;
            });
        };

        uint32_t observedMatches = 0u;
        auto taskVerifyCombined = [](ECSWorld& world, float /*dt*/, void* ud) {
            auto* outCount = static_cast<uint32_t*>(ud);
            uint32_t count = 0u;
            world.ForEach<TransformComponent, AnimatorComponent>(
                [&count](Entity /*e*/, const TransformComponent& tr, const AnimatorComponent& anim) {
                    if (tr.position.x >= 9.5f && anim.playbackSpeed >= 2.5f) {
                        ++count;
                    }
                });
            if (outCount) *outCount = count;
        };

        const uint64_t bitTr = ECSComponentBit<TransformComponent>();
        const uint64_t bitAnim = ECSComponentBit<AnimatorComponent>();

        static ECSConcurrentScheduler s_scheduler;
        s_scheduler.Clear();

        const bool addA = s_scheduler.AddTask(0u, taskWriteTransform, 0ULL, bitTr, nullptr, "WriteTransform");
        const bool rejectRW = !s_scheduler.AddTask(0u, taskReadTransform, bitTr, 0ULL, nullptr, "HazardRW");
        const bool rejectWW = !s_scheduler.AddTask(0u, taskWriteTransform, 0ULL, bitTr, nullptr, "HazardWW");
        const bool addDisjoint = s_scheduler.AddTask(0u, taskWriteAnimator, 0ULL, bitAnim, nullptr, "WriteAnimator");
        const bool addPhase1 = s_scheduler.AddTask(1u, taskVerifyCombined, bitTr | bitAnim, 0ULL, &observedMatches, "VerifyPhase1");

        s_scheduler.Execute(s_schedWorld, 0.016f);
        const ECSSchedulerStats stats = s_scheduler.GetStats();

        s_scheduler.Clear();
        s_schedWorld.Clear();

        const bool ok = addA && rejectRW && rejectWW && addDisjoint && addPhase1 &&
                        (observedMatches == 32u) &&
                        (stats.rejectedHazardCount == 2u) &&
                        (stats.lastExecutedTasks == 3u);
        outReport.Record("CORE", "ECS_CONCURRENT_PHASE_UPDATE", ok,
                         ok ? "CONCURRENT ECS PHASES + HAZARD CHECK OK" : "FALLO ECS CONCURRENT SCHEDULER");
    }

    // 25. [RTR4 Ola 4 - Cap. 17] Curvas Parametricas Catmull-Rom / Bezier + ArcLength + Bishop Frame
    {
        using Neleo::Core::Math::SplineCurve;
        using Neleo::Core::Math::SplineDot;
        using Neleo::Core::Math::SplineLength;
        using Neleo::Core::Math::SplineType;
        using Neleo::Core::Math::SplineVec3;

        auto vecNear = [](const SplineVec3& a, const SplineVec3& b, float eps = 1e-3f) noexcept -> bool {
            return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
        };

        const SplineVec3 crPts[4] = {
            {0.0f, 0.0f, 0.0f},
            {2.0f, 2.0f, 0.0f},
            {4.0f, 0.0f, 0.0f},
            {6.0f, 2.0f, 0.0f}
        };
        SplineCurve crCurve;
        const bool crInitOk = crCurve.SetControlPoints(crPts, 4u, SplineType::CatmullRom) && crCurve.IsValid();
        const float crLen = crCurve.GetTotalLength();
        const float u1 = crCurve.MapDistanceToParameter(crLen * 0.25f);
        const float u2 = crCurve.MapDistanceToParameter(crLen * 0.50f);
        const float u3 = crCurve.MapDistanceToParameter(crLen * 0.75f);
        const bool crOk = crInitOk &&
                          (crLen > 6.5f) &&
                          vecNear(crCurve.EvaluatePosition(0.0f), crPts[0]) &&
                          vecNear(crCurve.EvaluatePosition(1.0f), crPts[3]) &&
                          (u1 > 0.0f && u1 < u2 && u2 < u3 && u3 < 1.0f) &&
                          vecNear(crCurve.EvaluateByDistance(crLen), crPts[3]);

        const SplineVec3 bzPts[4] = {
            {0.0f, 0.0f, 0.0f},
            {0.0f, 2.0f, 0.0f},
            {4.0f, 2.0f, 0.0f},
            {4.0f, 0.0f, 0.0f}
        };
        SplineCurve bzCurve;
        const bool bzInitOk = bzCurve.SetControlPoints(bzPts, 4u, SplineType::CubicBezier) && bzCurve.IsValid();
        const SplineVec3 bzMid = bzCurve.EvaluatePosition(0.5f);
        const SplineVec3 bzTan = bzCurve.EvaluateTangent(0.5f);
        const bool bzOk = bzInitOk &&
                          vecNear(bzMid, SplineVec3{2.0f, 1.5f, 0.0f}) &&
                          vecNear(bzTan, SplineVec3{1.0f, 0.0f, 0.0f});

        // Verificar ortonormalidad de Marcos de Transporte Paralelo a lo largo de la curva
        SplineVec3 prevT = crCurve.EvaluateTangent(0.0f);
        SplineVec3 frameN{}, frameB{};
        SplineCurve::BuildInitialFrame(prevT, frameN, frameB);
        bool frameOk = true;
        for (int step = 1; step <= 8; ++step) {
            const float t = static_cast<float>(step) / 8.0f;
            const SplineVec3 currT = crCurve.EvaluateTangent(t);
            SplineCurve::TransportParallelFrame(prevT, currT, frameN, frameB);
            prevT = currT;
            if (std::fabs(SplineLength(frameN) - 1.0f) > 1e-3f ||
                std::fabs(SplineLength(frameB) - 1.0f) > 1e-3f ||
                std::fabs(SplineDot(currT, frameN)) > 1e-3f ||
                std::fabs(SplineDot(frameN, frameB)) > 1e-3f) {
                frameOk = false;
                break;
            }
        }

        const bool ok = crOk && bzOk && frameOk;
        outReport.Record("CORE", "SPLINE_CURVE_BEZIER_CATMULL", ok,
                         ok ? "CATMULL + BEZIER + ARCLENGTH + BISHOP OK" : "FALLO SPLINE CURVE");
    }

    // 26. [RTR4 Ola 5 - Cap. 19.1 & 19.5] SceneBVH dinamico + PortalCuller Zero-Alloc
    {
        static SceneBVH s_bvh;
        s_bvh.Clear();
        bool addOk = true;
        addOk = addOk && s_bvh.AddObject(10u, SpatialAABB{{-1.0f, 0.0f, -6.0f}, {1.0f, 2.0f, -4.0f}}, 0u);
        addOk = addOk && s_bvh.AddObject(20u, SpatialAABB{{40.0f, 0.0f, -5.0f}, {42.0f, 2.0f, -3.0f}}, 0u);
        addOk = addOk && s_bvh.AddObject(30u, SpatialAABB{{-0.5f, 0.0f, 30.0f}, {0.5f, 2.0f, 32.0f}}, 0u);
        addOk = addOk && s_bvh.AddObject(40u, SpatialAABB{{ 2.0f, 0.0f, -8.0f}, {4.0f, 2.0f, -6.0f}}, 1u);
        s_bvh.Build();

        const Matrix4x4 view = Matrix4x4::LookAt(Point3D{0.0f, 1.0f, 2.0f}, Point3D{0.0f, 1.0f, -5.0f}, Point3D{0.0f, 1.0f, 0.0f});
        const Matrix4x4 proj = Matrix4x4::Perspective(1.04719755f, 16.0f / 9.0f, 0.2f, 80.0f);
        const Matrix4x4 vp = proj * view;

        ViewFrustum frustum{};
        frustum.ExtractFromViewProj(vp);
        uint32_t visIds[8]{};
        const uint32_t visCount = s_bvh.QueryFrustum(frustum, visIds, 8u);
        bool has10 = false;
        bool has20 = false;
        bool has30 = false;
        for (uint32_t i = 0u; i < visCount && i < 8u; ++i) {
            if (visIds[i] == 10u) has10 = true;
            if (visIds[i] == 20u) has20 = true;
            if (visIds[i] == 30u) has30 = true;
        }

        uint32_t hitId = 0u;
        float hitDist = 0.0f;
        const bool rayOk = s_bvh.QueryRay(Point3D{0.0f, 1.0f, 2.0f}, Point3D{0.0f, 0.0f, -1.0f}, 50.0f, hitId, hitDist) &&
                           (hitId == 10u) && (hitDist > 5.0f && hitDist < 7.0f);

        static PortalCuller s_portals;
        s_portals.Clear();
        const uint32_t c0 = s_portals.AddCell(SpatialAABB{{-10.0f, -2.0f, -2.0f}, {10.0f, 8.0f, 10.0f}});
        const uint32_t c1 = s_portals.AddCell(SpatialAABB{{-10.0f, -2.0f, -15.0f}, {10.0f, 8.0f, -2.0f}});
        const Point3D portalRect[4]{{-1.5f, 0.0f, -2.0f}, {1.5f, 0.0f, -2.0f}, {1.5f, 3.0f, -2.0f}, {-1.5f, 3.0f, -2.0f}};
        const uint32_t pIdx = s_portals.AddPortal(c0, c1, portalRect, true);

        uint32_t maskOpen = 0u;
        const uint32_t countOpen = s_portals.ComputeVisibleCells(Point3D{0.0f, 1.0f, 2.0f}, vp, maskOpen);
        s_portals.SetPortalOpen(pIdx, false);
        uint32_t maskClosed = 0u;
        const uint32_t countClosed = s_portals.ComputeVisibleCells(Point3D{0.0f, 1.0f, 2.0f}, vp, maskClosed);

        const bool bvhOk = addOk && s_bvh.IsBuilt() && has10 && !has20 && !has30 && rayOk;
        const bool portalOk = (countOpen == 2u) && ((maskOpen & 0x3u) == 0x3u) &&
                              (countClosed == 1u) && (maskClosed == 0x1u);

        const bool ok = bvhOk && portalOk;
        outReport.Record("CORE", "SCENE_BVH_AND_PORTAL_CULLING", ok,
                         ok ? "SCENE_BVH 32B + PORTAL_CULLER OPEN/CLOSED OK" : "FALLO SCENE_BVH_AND_PORTAL_CULLING");
    }
}

} // namespace Neleo::Diagnostics
