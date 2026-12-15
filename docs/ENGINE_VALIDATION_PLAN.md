# 🧪 Plan Maestro de Validaciones y Self-Tests del Motor (8 Librerías)

**Proyecto:** Framework de Motor de Videojuegos 3D C++20 & Arquitectura Multi-Consola  
**Plataforma Base:** Nintendo Wii U 100% Nativo sin SDL2 (Espresso PPC 750CL / AMD Latte GX2 / Cafe OS WUT)  
**Última Actualización:** 7 de Diciembre de 2026 (Hito 183 — **8/8 Librerías al 100% + GEA 4.ª Ed. + RTR4 Olas 1–5 al 100%**)  
**Regla Canónica:** `AGENTS.md` §6 — *Todo lo desarrollado debe contar con una prueba automatizada verificable en `EngineSelfTestSuite` y, cuando aplique a invariantes de silicio/arquitectura, en `scripts/agent_harness.py check`.*

---

## 📊 1. Resumen Ejecutivo de Cobertura de Validaciones

| Ámbito | Fase V1 | Fase V2 (Actual) | Estado |
| :--- | :---: | :---: | :--- |
| **Pruebas Activas en `EngineSelfTestSuite`** | 14 / 14 | **103 / 103** *(8/8 librerías + GEA 4.ª Ed. + RTR4 Olas 1–5; verificable en PC con `python scripts/agent_harness.py test` / `wiiu_demos.exe --selftest`)* | **100% Operativo** |
| **Chequeos Estáticos en `scripts/agent_harness.py check`** | 4 / 4 | **19 / 19** (`CRLF`, `CORE_HEADER_LEAKS`, `ZERO_SDL_SOURCE_REFS`, `GX2_INVARIANTS`, `GL_INVARIANTS`, `COOKED_WMESH`, `SHADER_BUDGET`, `LOCALIZATION_PARITY`, `DEBUG_TOOLS`, `WORLD_CHUNK`, `SIMD_CONTAINERS`, `ANIMATION_4TH_ED`, `PHASE3_MOTION_ECS`, `PHASE5_PHYSICS_AUDIO`, `PHASE6_LIGHT_PROBE`, `RTR4_WAVE4`, `RTR4_WAVE5`, `ELF_SDL_SYMBOLS`, `WIN_DLL_CHECK`) | **100% Operativo** |
| **Cobertura Global de Validación de Subsistemas** | 51.0% | **100.0%** *(línea base del motor completo)* | **Completada** |

---

## 📑 2. Matriz de Validaciones por Librería (DAG de 8 Librerías)

| # | Librería (DAG) | Avance | Pruebas Activas en `EngineSelfTestSuite` | Extensión Continua (Regla 6) |
| :-: | :--- | :---: | :--- | :--- |
| **1** | `engine_core` | **100%** | **29 pruebas:** `MemoryManager::VerifyMemoryIntegrity`, `ECSWorld::VerifyECSIntegrity`, `JobSystem::VerifyJobSystemIntegrity` + `CoreSelfTest` (`PRNG_PCG32`, `CRYPTO_HMAC_SHA256`, `SPATIAL_AABB_BVH`, `ENGINE_CONFIG_CVAR`, `FRUSTUM_CULLING_MATH`, `STACKLESS_BVH_BUILDER`, ..., `ANIM_ADDITIVE_POSE_BLENDING`, `ANIM_BLEND_SPACE_1D`, `WORLD_CHUNK_STREAMING`, `SIMD_PAIRED_SINGLES_PARITY`, `CORE_FIXED_CONTAINERS`, `ANIM_COMPRESSION_ACCURACY`, `ANIM_STATE_MACHINE_TRANSITIONS`, `ANIM_BLEND_SPACE_2D`, `ANIM_MOTION_MATCHING_QUERY`, `ECS_CONCURRENT_PHASE_UPDATE`, `SPLINE_CURVE_BEZIER_CATMULL`, `SCENE_BVH_AND_PORTAL_CULLING`). | Completado (100%). |
| **2** | `engine_physics` | **100%** | **7 pruebas:** `PhysicsSelfTest` (`SPATIAL_HASH_GRID` broadphase O(1) + `PHYSICS_AABB_BOUNDS` + `OBB_SAT_COLLISION` + `OBB_RAYCAST_LOCAL` + `HINGE_JOINT_LIMITS` + `PHYSICS_CCD_SWEPT_SPHERE` CCD vs AABB/OBB/Sphere + `PHYSICS_CLOTH_XPBD` malla XPBD 2 sub-pasos Zero-Alloc 60/30 Hz + NaN). | Cubierto integralmente hasta Fase 5. |
| **3** | `engine_audio` | **100%** | **3 pruebas:** `AudioSelfTest` (`AUDIO_3D_TELEMETRY` Voice Pool `<=32` + `AUDIO_3D_LISTENER_STATE` DSP/reverb/doppler + `AUDIO_STEM_SYNC` mezcla lock-free de stems y cuantización `NextBeat`/`NextBar`). | Añadir validación de DSP/filtros adicionales si se agregan. |
| **4** | `engine_input` | **100%** | **3 pruebas:** `InputSelfTest` (`RADIAL_DEADZONE` 0 en centro / remapeo / diagonal `<=1` + `INPUT_CONTEXT_STACK` prioridad, bloqueo y consumo + `SWKBD_CHAR_FILTER` IPv4/FullText). | Añadir pruebas de remapeo dinámico si se agrega. |
| **5** | `engine_graphics` | **100%** | **52 pruebas:** `GraphicsSelfTest` (`GX2_COLOR_BUFFER` .. `SH_LIGHT_PROBE_EVAL`, `RTR4_*` Olas 1–5: FXAA/IBL/BC5, CSM/SSAO/UV2, Atmo/DoF/MBlur/GodRays/Sobel/SDF/SoftParticles, `.wmesh` v2, Morph Targets, Spline Extrusion, Projected Box Decals, Clustered Light Culler, Occlusion Query Pool, GPU Timestamp Profiler, Object-ID Picking) + `StaticMesh::VerifyMeshIntegrity` + `UI::UIToolkit::VerifyUIToolkitIntegrity`. | Completado (15/15 Suites QA + RTR4 Olas 1–5). |
| **6** | `engine_ai` | **100%** | **2 pruebas:** `AISelfTest` (`NAVGRAPH_ASTAR` ruta óptima determinista + `STEERING_BEHAVIORS` Seek/Flee/Arrive finitos). | Añadir pruebas de árboles de comportamiento compuestos si se amplían. |
| **7** | `engine_net` | **100%** | **4 pruebas:** `NetPlatform::VerifyNetIntegrity` (`NET_PLATFORM_INT`: HAL, `NetBitStream`, Endianness, secuencia, `ParseIPv4`, `SnapshotInterpolator`) + `NetSelfTest` (`NET_SMALLEST_THREE_QUAT`, `NET_COMPACT_SNAPSHOT`, `NET_CLIENT_PREDICTION`). | Completado (100%). |
| **8** | `engine_framework` | **100%** | **3 pruebas:** `MODAL_STACK_LIFECYCLE` (push/bloqueo/pop/vacío) + `RESOURCE_MONITOR_FINITE` (FPS y MEM1/MEM2 finitos en `[0..100]`) + `DEBUG_CONSOLE_AND_CAPTURE` (ring 16 líneas `DebugConsole`, cabecera TGA 18 B + BGR24, comando `sys.pause`, Zero-Alloc) + orquestador `EngineSelfTestSuite`. | Completado (100%). |

---

## 🔒 3. Invariantes Estáticos en `scripts/agent_harness.py check`

| Chequeo | Qué protege | Estado |
| :--- | :--- | :---: |
| `CRLF_CHECK` | Cero finales de línea CRLF en fuentes, scripts y docs. | Activo |
| `CORE_HEADER_LEAKS` | Cero includes `<gx2/*>`, `<gx2r/*>`, `<SDL2/*>` en `include/Core/*.hpp`. | Activo |
| `ELF_SDL_SYMBOLS` | Cero símbolos `SDL_` en `build/wiiu_demos.elf`. | Activo |
| `GX2_INVARIANTS` | En `Window.cpp`: presencia obligatoria de `GX2SetColorBuffer`, `GX2SetDepthBuffer`, `GX2ClearDepthStencilEx`, `GX2InitDepthBufferRegs` y orden `GX2InitDepthBufferRegs` antes de `GX2InitDepthBufferHiZEnable`. En `src/Scene/` y `src/Graphics/`: cero `GX2DrawDone()` sin guarda de foreground. | Activo |
| `DEBUG_TOOLS_GUARDS` | En `ScreenshotCaptureGX2.cpp`: `HasForeground` + `IsExitingProcUI` antes de `GX2DrawDone()` y `DCInvalidateRange`. En `DebugConsole.cpp`: cero `new`/`malloc`/`std::string`/`std::vector`. En `ScreenshotCapture.hpp`: `TGA_HEADER_BYTES = 18`. | Activo |
| `WORLD_CHUNK_GUARDS` | En `WorldChunkManager.hpp`: `static_assert(sizeof(WorldChunkHeader) == 256)` y `WCHUNK_ALIGNMENT = 256`. En `WorldChunkManager.cpp`: `ReadFileAsync`, `FreeAlignedBuffer`, `ReleaseRequest` y cero patrones de alocación en caliente. | Activo |
| `SIMD_CONTAINERS_GUARDS` | En `SimdMath.hpp`: `NELEO_SIMD_PAIRED_SINGLES`, `psq_l`, `ps_madd`, `ps_rsqrte` y cero heap allocs. En `include/Core/Containers/{FixedVector,RingBuffer,FlatHashMap}.hpp`: `Alignment = 32` / `alignas(Alignment)` y cero patrones de heap (`new`/`malloc`/`std::string`/`std::vector`). | Activo |
| `ANIMATION_4TH_ED_GUARDS` | En `AnimationClip.hpp`: `CompressedAnimationClip`, `PackSmallestThreeQuat`, `sizeof(CompressedJointKeyframe) == 20`. En `AnimatorComponent.hpp`: `BlendSpace2D`, `AnimationStateMachine`, `MAX_STATES = 16`. En `AnimationSystem.cpp`: integración de `stateMachine` y `blendSpace2D` con cero heap allocs. | Activo |
| `PHASE3_MOTION_ECS_GUARDS` | En `MotionMatchingComponent.hpp`: `sizeof(MotionFeatureVector) == 64`, `alignof == 32`, `SimdVec4`. En `MotionMatchingSystem.cpp`: guarda `std::isfinite(dt)`. En `ECSConcurrentScheduler.{hpp,cpp}`: `HasDataHazard`, `alignas(32)`, `JobSystem::Instance()` y cero heap allocs. | Activo |
| `PHASE5_PHYSICS_AUDIO_GUARDS` | En `RigidBodyComponent.hpp`: `enableCCD`/`ccdMotionThreshold`. En `CollisionSystem.{hpp,cpp}` y `RigidBodyPhysicsSystem.cpp`: `SweepSphereAABB` (*Conservative Advancement*), `SweepSphereOBB`, `Sphere` CCD y `ResolveProxyOrientation`. En `ClothComponent.hpp` y `ClothSimulationSystem.cpp`: `MAX_PARTICLES == 64`, `MAX_CONSTRAINTS == 256`, guardas `std::isfinite` y 0 heap allocs. En `AdaptiveMusicMixer.{hpp,cpp}` y `AudioManager.cpp`: 3 seqlocks `alignas(32)` solo con `std::atomic<uint32_t>` (0 `__atomic_*_8` PPC32), cierre Win32 previo a `Reset()`, `AUDIO_STEM_SYNC` y 0 allocs. | Activo |
| `PHASE6_LIGHT_PROBE_GUARDS` | En `LightProbeGrid.{hpp,cpp}`: `alignas(256)`, `sizeof(SHProbeUniformBlock) == 256`, `MAX_PROBES = 64`, `StepStochasticBake`, `TraceRayBVH`, `NextPointOnSphere`, `SampleTrilinearBlock` y 0 heap allocs. En `pbr_template_gx2.frag` y `ForwardRendererGL.cpp`: `EvalSHIrradianceL2`. En `ForwardRendererGX2.{hpp,cpp}`: `SetActiveSHProbe`/`copySHProbe`. En `GraphicsSelfTest.cpp`: `SH_LIGHT_PROBE_EVAL`. | Activo |
| `RTR4_WAVE4_GUARDS` | En `MeshBinaryFormat.hpp`, `MorphTargetMesh.hpp`, `SplineCurve.hpp`, `DecalSystem.{hpp,cpp}`: `CompactMeshVertex` 24B, `MorphDeltaVertex` 96B, `SplineCurve` Zero-Alloc, `DecalSystem` 64 OBBs y pruebas Ola 4. | Activo |
| `RTR4_WAVE5_GUARDS` | En `SceneBVH.{hpp,cpp}`, `PortalCuller.{hpp,cpp}`, `ClusteredLightCuller.{hpp,cpp}`: `alignas(32)` y 0 heap allocs. En `*GX2.cpp` de `OcclusionQueryPool`, `GPUTimestampProfiler` y `ObjectIdPicker`: guardas `HasForeground` + `IsExitingProcUI`. En `shader_budgets.json`: `pbr_clustered_gx2.gsh` y `object_id_gx2.gsh`. En `GraphicsQAModal`: `SUITE_COUNT = 15u` + `SceneQA_RTR4_ClusteredDecals`. En `CoreSelfTest`/`GraphicsSelfTest`: 5 pruebas Ola 5. | Activo |

---

## 📝 4. Registro de Ejecuciones

| Fecha | Fase | Pruebas Runtime | Harness Estático | Notas |
| :--- | :---: | :---: | :---: | :--- |
| 2026-11-22 | **V1** | 14 pruebas (`Core` + `Graphics` + `Net`) | 4/4 PASS | Orquestador `EngineSelfTestSuite` + semáforo en `GraphicsQAModal` + `GX2_INVARIANTS`. |
| 2026-11-22 | **V2** | **28 pruebas (8/8 librerías al 100%)** | **4/4 PASS** | `CoreSelfTest`, `PhysicsSelfTest`, `AudioSelfTest`, `InputSelfTest`, `AISelfTest`, `ModalStack`/`ResourceMonitor`, `EngineSelfTestReport<64u>`, check `hiZPtr` 256B y escaneo `src/Graphics/`. |
| 2026-11-22 | **G2** | **30 pruebas (8/8 librerías al 100%)** | **4/4 PASS** | Añadidas `PBR_SHADER_PIPELINE` (T9) y `RELIEF_TEX_MIPMAPS` (T10) para validar el shader nativo PBR Cook-Torrance + Spot Light + textura de relieve. |
| 2026-11-22 | **G3** | **32 pruebas (8/8 librerías al 100%)** | **4/4 PASS** | Añadidas `SHADOW_MAP_GX2` (T11, 1024×1024 D32F alineado ≥256B) y `SHADOW_CSM_MATH` (T12, splits y matrices ortográficas CSM). |
| 2026-11-23 | **G4** | **34 pruebas (8/8 librerías al 100%)** | **4/4 PASS** | Añadidas `CUBEMAP_SKY_GX2` (T13, 32×32×6 alineado ≥256B) y `PBR_IBL_SLOTS` (T14, reflexión completa de los 3 TMUs: `uTexture`, `uSkybox`, `uShadowMap`). |
| 2026-12-04 | **Hito 169 (Fase 5)** | **4/4 `NET` PASS (`NetPlatform` + `NetSelfTest`)** | **10/10 PASS** | Añadidas `NET_SMALLEST_THREE_QUAT` (4 B/quat, err medio < 1.5 mrad), `NET_COMPACT_SNAPSHOT` (24 B) y `NET_CLIENT_PREDICTION` (ring 64 + reconciliación wrap-around). |
| 2026-12-04 | **Hito 172 (Fase 4a, 4.ª Ed.)** | **3/3 `FW` PASS (`DEBUG_CONSOLE_AND_CAPTURE`)** | **11/11 PASS** | Añadidas `DEBUG_CONSOLE_AND_CAPTURE` en `EngineSelfTestSuite.cpp` y gate estático `DEBUG_TOOLS_GUARDS` en `scripts/agent_harness.py`. |
| 2026-12-05 | **Hito 173 (Fase 4b, 4.ª Ed.)** | **`CORE/WORLD_CHUNK_STREAMING` PASS** | **12/12 PASS** | Añadidas `WORLD_CHUNK_STREAMING` (256 B, CRC-32, streaming Core 2, histéresis, `autoResolvePattern` y rechazo sin fugas >64 entidades) en `CoreSelfTest.cpp` y `WORLD_CHUNK_GUARDS` en `scripts/agent_harness.py`. |
| 2026-12-05 | **Hito 174 (Fase 1, 4.ª Ed.)** | **`CORE/SIMD_PAIRED_SINGLES_PARITY` + `CORE_FIXED_CONTAINERS` PASS** | **13/13 PASS** | Añadidas pruebas 18–19 en `CoreSelfTest.cpp` (paridad SIMD PPC750CL/SSE2 y contenedores 32 B) y gate `SIMD_CONTAINERS_GUARDS` en `scripts/agent_harness.py`. |
| 2026-12-05 | **Hito 175 (Fase 2, 4.ª Ed.)** | **`CORE/ANIM_COMPRESSION_ACCURACY` + `ANIM_STATE_MACHINE_TRANSITIONS` + `ANIM_BLEND_SPACE_2D` PASS** | **14/14 PASS** | Añadidas pruebas 20–22 en `CoreSelfTest.cpp` (Smallest-Three + 16-bit + decimación, ASM y BlendSpace2D bilineal) y gate `ANIMATION_4TH_ED_GUARDS` en `scripts/agent_harness.py`. |
| 2026-12-05 | **Hito 176 (Fase 3, 4.ª Ed.)** | **`CORE/ANIM_MOTION_MATCHING_QUERY` + `ECS_CONCURRENT_PHASE_UPDATE` PASS** | **15/15 PASS** | Añadidas pruebas 23–24 en `CoreSelfTest.cpp` (Motion Matching 64 B SIMD + Scheduler SMP por fases con detección de data hazards) y gate `PHASE3_MOTION_ECS_GUARDS` en `scripts/agent_harness.py`. |
| 2026-12-05 | **Hito 177 (Fase 5, 4.ª Ed.)** | **`PHYSICS_CCD_SWEPT_SPHERE` + `PHYSICS_CLOTH_XPBD` + `AUDIO_STEM_SYNC` PASS** | **16/16 PASS** | Añadidas pruebas CCD *Swept Sphere* + Cloth XPBD 8×8 en `PhysicsSelfTest.cpp`, `AUDIO_STEM_SYNC` en `AudioSelfTest.cpp` y gate `PHASE5_PHYSICS_AUDIO_GUARDS` en `scripts/agent_harness.py`. |
| 2026-12-05 | **Hito 178 (Fase 6, 4.ª Ed.)** | **`GFX/SH_LIGHT_PROBE_EVAL` PASS (T32)** | **17/17 PASS** | Añadida prueba `SH_LIGHT_PROBE_EVAL` (SH L2 256 B, horneado progresivo BVH+PCG32, trilineal, round-trip LE y enlace PBR) en `GraphicsSelfTest.cpp` y gate `PHASE6_LIGHT_PROBE_GUARDS` en `scripts/agent_harness.py`. |
| 2026-12-06 | **Hito 180 (RTR4 Ola 2)** | **`RTR4_CSM_AND_SKINNED_SHADOWS`, `RTR4_SSAO_PASS`, `RTR4_BAKED_LIGHTMAP_UV2`** | **17/17 PASS** | Suite QA `G13` (`SceneQA_RTR4_ShadowsSSAO`), CSM 2-cascadas atlas + Skinned Shadow Caster + Poisson IGN + SSAO Half-Res + UV2 Baked Lightmap + extensión `agent_harness.py` para varyings `pbr_shadow_csm` y `pbr_lightmap`. |
| 2026-12-06 | **Hito 181 (RTR4 Ola 3)** | **`RTR4_ATMO_SKY_AND_GODRAYS`, `RTR4_DOF_MBLUR_SOBEL`, `RTR4_SDF_TEXT_AND_SOFT_PARTICLES`** | **17/17 PASS** | Suite QA `G14` (`SceneQA_RTR4_AtmoPostNPR`), Karis Bloom, `CinematicPostPassGX2` (DoF Half-Res, Motion Blur, God Rays, Sobel Outlines), Cielo Atmosférico `Rayleigh+Mie`, Soft Particles y Texto Vectorial SDF 2D (`ui2d_sdf_gx2` + Atlas `512×256`). |
| 2026-12-07 | **Hito 182 (RTR4 Ola 4)** | **`SPLINE_CURVE_BEZIER_CATMULL`, `RTR4_WMESH_V2_COMPACT_PTVC`, `RTR4_MORPH_TARGET_PIPELINE`, `RTR4_SPLINE_MESH_EXTRUSION`, `RTR4_PROJECTED_BOX_DECALS`** | **18/18 PASS** | `.wmesh` v2 `24 B/vértice` (`CompactMeshVertex` + `mesh_cooker.py --format v2` + ACMR), `MorphTargetMesh` (`96 B MorphDeltaVertex` + `morph_pbr_gx2`), `SplineCurve` en `engine_core` + `CreateSplineTube`/`CreateSplineRibbon`, `DecalSystem` (64 OBBs + `decal_gx2` `PS_GPR=3`, Front-Face Culling + `GEQUAL`) y `RTR4_WAVE4_GUARDS`. |
| 2026-12-07 | **Hito 183 (RTR4 Ola 5)** | **`SCENE_BVH_AND_PORTAL_CULLING`, `RTR4_CLUSTERED_LIGHT_CULLER`, `RTR4_OCCLUSION_QUERY_POOL`, `RTR4_GPU_TIMESTAMP_PROFILER`, `RTR4_OBJECT_ID_PICKING` (`93/93`)** | **19/19 PASS** | `ClusteredLightCuller` `8×6×8` (64 luces Core 2 + `pbr_clustered_gx2` `PS_GPR=14`), `SceneBVH` + `PortalCuller` + `OcclusionQueryPool` PAL, `GPUTimestampProfiler` PAL en `RenderGraph`/`ResourceMonitor`, `ObjectIdPicker` (`object_id_gx2` `PS_GPR=1`), Suite QA `G15` (`SceneQA_RTR4_ClusteredDecals`) y `RTR4_WAVE5_GUARDS`. |
| 2026-12-08 | **Hotfix Self-Tests & Observabilidad** | **`103/103 PASS` (`--selftest`)** | **19/19 PASS** | Corregidas unidades de `windForce` (`m/s²`) + 2 sub-pasos XPBD en `ClothSimulationSystem`, alineación macro-tile `>=64` en `RTR4_ATMO_SKY_AND_GODRAYS`, ciclado `(Y)` + volcado a `DebugConsole` en `GraphicsQAModal`, recorte de `qa.suite.g15`, y corredor CLI `--selftest` + `agent_harness.py test`. |
