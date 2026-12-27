# Estado Vivo del Proyecto — Neleo 3D Engine C++20

**Última actualización:** 27 de Diciembre de 2026 (**Neleo Engine v1.2.1**: **HDR tier-aware (`960x540` en `Tier0_ConsoleWiiU`, `1280x720` en PC), sombras direccionales de 1 o 2 cascadas en `GameScene3D`, `ShadowMapRendererGX2::RenderCasterInstanced` con instanciado real por hardware GX2 (`shadow_depth_inst_gx2.gsh`, ring buffer 3 frames) y OpenGL 3.3 (`glDrawElementsInstanced`), `StaticMesh::UpdateDynamicVertices` sin recrear búferes GPU, preservación de `m_hdrColorFormat` en `ApplyTierBudget`, y suelo de rugosidad en charcos PBR suavizado** — +1 prueba `V121_SHADOW_INST_DYNMESH_TIER` en `EngineSelfTestSuite`, `119/119 PASS`)
**Rama activa:** `main`
**Plataformas activas:** Nintendo Wii U (Espresso PPC 750CL / AMD Latte GX2 / Cafe OS) + **Windows x64 Nativo (`build-win/wiiu_demos.exe` — 0 SDL2, 0 DLLs externas, 2D + 3D + FBOs + Sombras + HDR OpenGL 3.3 Core)** — diseño multi-consola (Wii U / Windows-ROG Ally / Linux / Switch).

---

## Arquitectura Vigente (Hito 183 — GEA 4.ª Ed. 100% + RTR4 Olas 1–5 100% + 15/15 Suites QA + 8 Librerías Estáticas + PAL + Tiers + Profiler Jerárquico CPU/GPU)

- **8 librerías estáticas (DAG acíclico en `CMakeLists.txt`, `namespace Neleo`):**
  1. `engine_core` (+ `PlatformCapabilities`, `SimdMath` [SSE2 + PPC750CL Paired Singles], `SplineCurve`, **`SceneBVH`** 32B / **`PortalCuller`** 16 celdas, `FixedVector`/`RingBuffer`/`FlatHashMap` 32 B, `ComponentReflection`, `SceneSerializer` `.wscene`, `WorldChunkManager` `.wchunk`, `CompressedAnimationClip`, `AnimationStateMachine`, `BlendSpace1D`/`2D`, `MotionMatchingSystem`, `ECSConcurrentScheduler`, `EngineProfiler` CPU/GPU por pases, `JobSystem` SMP, `WindowWiiU`/`WindowWin32`, `CVarRegistry`), 2. `engine_physics` (`OBB` SAT, `Hinge` XPBD, CCD `SweepSphere*`, `ClothSimulationSystem` XPBD 8×8), 3. `engine_audio` (`AudioDeviceWin32`, `AdaptiveMusicMixer` 4 stems), 4. `engine_input` (XInput/táctil), 5. `engine_graphics` (GX2 + GL 3.3 Core ACES/IBL, **`ClusteredLightCuller` 64 luces + `pbr_clustered_gx2`**, **`OcclusionQueryPool` PAL**, **`GPUTimestampProfiler` PAL + `RenderGraph`**, **`ObjectIdPicker` PAL + `object_id_gx2`**, `.wmesh` v2 `24 B` + `MorphTargetMesh` + `DecalSystem` + `CreateSplineTube`/`Ribbon`, CSM 2-Cascadas + `SSAOPassGX2` + `CinematicPostPassGX2` + `skydome_atmo_gx2` + `soft_particle_gx2` + `ui2d_sdf_gx2` + `pbr_lightmap_gx2` + `LightProbeGrid` SH L2), 6. `engine_ai` (`NavGraph`/A*/BT), 7. `engine_framework` (`GameScene3D`, `ResourceMonitor` OSD CPU+GPU por pases, `HUDOverlay`, `DebugConsole`, `DebugFreeCamera`, `ScreenshotCapture` TGA, `EngineSelfTestSuite`), 8. `engine_net` (Wii U `nsysnet` + Windows `ws2_32`, Smallest-Three 32-bit, Snapshot 24 B, `ClientPredictionBuffer<64>`, `NetSelfTest`).
- **Cero SDL2 en todo el motor (`ZERO_SDL_SOURCE_REFS: PASS (0)` + `ELF_SDL_SYMBOLS: PASS (0)`):** Ningún `#include <SDL2/` ni símbolo `SDL_*` en `include/` o `src/`.
- **Cobertura de Calidad Gráfica y Validación:** **15/15 Suites QA (`G1`–`G15`)** + **`116/116` pruebas** en `EngineSelfTestSuite` (verificables en PC vía `python scripts/agent_harness.py test` / `wiiu_demos.exe --selftest`; incluyendo `SCENE_BVH_AND_PORTAL_CULLING`, `RTR4_CLUSTERED_LIGHT_CULLER`, `RTR4_OCCLUSION_QUERY_POOL`, `RTR4_GPU_TIMESTAMP_PROFILER`, `RTR4_OBJECT_ID_PICKING`, `PHYSICS_CLOTH_XPBD`, `RTR4_ATMO_SKY_AND_GODRAYS`, `V110_3SPOT_AND_R11F_RT`, `V110_DYNAMIC_SKY_ATLAS` y `V110_LOWPOLY_FOG_SPBATCH`) + **20/20 gates** en `scripts/agent_harness.py check` (`OPT-01`..`OPT-487`).
- **Herramienta de Diagnóstico:** `tools/net_test_server.py` (servidor local dual TCP 7777 + UDP 7778).
- **Umbrella header público:** `include/NeleoEngine.hpp` (con redirección en `include/WiiUEngine.hpp`).
- **Estado Roadmap RTR4:** **Olas 1–5 COMPLETADAS al 100%** (Hito 183).
- **Roadmap Activo Post-RTR4:** [`docs/AAA_SILICON_ROADMAP.md`](AAA_SILICON_ROADMAP.md) (Fases 1–5, `AAA-1.1`..`AAA-5.3` — Dominio del silicio Wii U, Renderizado AAA, Mundo Abierto, Gameplay/DRC y Cooker/Live-Link).

---

## Invariantes Críticos del Motor

1. **Cero SDL2 en Wii U:** `0` símbolos `SDL_` en `build/wiiu_demos.elf`.
2. **Guardas de primer plano GX2:** Toda llamada a `GX2DrawDone()` debe protegerse con `Window::HasForeground() && !Window::IsExitingProcUI()`.
3. **Zero Hot Allocations:** Cero alocaciones en el heap a 60 FPS en bucles críticos.
4. **Terminaciones de línea:** Estrictamente LF (`0 CRLF`).
5. **Prohibición FTP:** Nunca subir binarios a la consola sin orden explícita.
