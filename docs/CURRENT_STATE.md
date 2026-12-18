# Estado Vivo del Proyecto — Neleo 3D Engine C++20

**Última actualización:** 7 de Diciembre de 2026 (Hito 183: **RTR4 Ola 5 — Escalabilidad Masiva: Clustered Forward 64 Luces Core 2, `SceneBVH`/`PortalCuller`/`OcclusionQueryPool`, `GPUTimestampProfiler`, `ObjectIdPicker` & Suite QA `G15`** — `ClusteredLightCuller` `8×6×8` + `pbr_clustered_gx2` [`11,584 B`, `PS_GPR=14`], `SceneBVH` 32B + `PortalCuller` + `OcclusionQueryPool` PAL, `GPUTimestampProfiler` PAL en `RenderGraph`/`ResourceMonitor`, `ObjectIdPicker` `320×180` + `object_id_gx2` [`1,300 B`, `PS_GPR=1`], Suite QA **`G15`** [Olas 4 + 5] + 5 pruebas [`93/93`] + **19/19 gates**)
**Rama activa:** `main`
**Plataformas activas:** Nintendo Wii U (Espresso PPC 750CL / AMD Latte GX2 / Cafe OS) + **Windows x64 Nativo (`build-win/wiiu_demos.exe` — 0 SDL2, 0 DLLs externas, 2D + 3D + FBOs + Sombras + HDR OpenGL 3.3 Core)** — diseño multi-consola (Wii U / Windows-ROG Ally / Linux / Switch).

---

## Arquitectura Vigente (Hito 183 — GEA 4.ª Ed. 100% + RTR4 Olas 1–5 100% + 15/15 Suites QA + 8 Librerías Estáticas + PAL + Tiers + Profiler Jerárquico CPU/GPU)

- **8 librerías estáticas (DAG acíclico en `CMakeLists.txt`, `namespace Neleo`):**
  1. `engine_core` (+ `PlatformCapabilities`, `SimdMath` [SSE2 + PPC750CL Paired Singles], `SplineCurve`, **`SceneBVH`** 32B / **`PortalCuller`** 16 celdas, `FixedVector`/`RingBuffer`/`FlatHashMap` 32 B, `ComponentReflection`, `SceneSerializer` `.wscene`, `WorldChunkManager` `.wchunk`, `CompressedAnimationClip`, `AnimationStateMachine`, `BlendSpace1D`/`2D`, `MotionMatchingSystem`, `ECSConcurrentScheduler`, `EngineProfiler` CPU/GPU por pases, `JobSystem` SMP, `WindowWiiU`/`WindowWin32`, `CVarRegistry`), 2. `engine_physics` (`OBB` SAT, `Hinge` XPBD, CCD `SweepSphere*`, `ClothSimulationSystem` XPBD 8×8), 3. `engine_audio` (`AudioDeviceWin32`, `AdaptiveMusicMixer` 4 stems), 4. `engine_input` (XInput/táctil), 5. `engine_graphics` (GX2 + GL 3.3 Core ACES/IBL, **`ClusteredLightCuller` 64 luces + `pbr_clustered_gx2`**, **`OcclusionQueryPool` PAL**, **`GPUTimestampProfiler` PAL + `RenderGraph`**, **`ObjectIdPicker` PAL + `object_id_gx2`**, `.wmesh` v2 `24 B` + `MorphTargetMesh` + `DecalSystem` + `CreateSplineTube`/`Ribbon`, CSM 2-Cascadas + `SSAOPassGX2` + `CinematicPostPassGX2` + `skydome_atmo_gx2` + `soft_particle_gx2` + `ui2d_sdf_gx2` + `pbr_lightmap_gx2` + `LightProbeGrid` SH L2), 6. `engine_ai` (`NavGraph`/A*/BT), 7. `engine_framework` (`GameScene3D`, `ResourceMonitor` OSD CPU+GPU por pases, `HUDOverlay`, `DebugConsole`, `DebugFreeCamera`, `ScreenshotCapture` TGA, `EngineSelfTestSuite`), 8. `engine_net` (Wii U `nsysnet` + Windows `ws2_32`, Smallest-Three 32-bit, Snapshot 24 B, `ClientPredictionBuffer<64>`, `NetSelfTest`).
- **Cero SDL2 en todo el motor (`ZERO_SDL_SOURCE_REFS: PASS (0)` + `ELF_SDL_SYMBOLS: PASS (0)`):** Ningún `#include <SDL2/` ni símbolo `SDL_*` en `include/` o `src/`.
- **Cobertura de Calidad Gráfica y Validación:** **15/15 Suites QA (`G1`–`G15`)** + **`103/103` pruebas** en `EngineSelfTestSuite` (verificables en PC vía `python scripts/agent_harness.py test` / `wiiu_demos.exe --selftest`; incluyendo `SCENE_BVH_AND_PORTAL_CULLING`, `RTR4_CLUSTERED_LIGHT_CULLER`, `RTR4_OCCLUSION_QUERY_POOL`, `RTR4_GPU_TIMESTAMP_PROFILER`, `RTR4_OBJECT_ID_PICKING`, `PHYSICS_CLOTH_XPBD` y `RTR4_ATMO_SKY_AND_GODRAYS`) + **19/19 gates** en `scripts/agent_harness.py check` (`OPT-01`..`OPT-487`).
- **Herramienta de Diagnóstico:** `tools/net_test_server.py` (servidor local dual TCP 7777 + UDP 7778).
- **Umbrella header público:** `include/NeleoEngine.hpp` (con redirección en `include/WiiUEngine.hpp`).
- **Estado Roadmap RTR4:** **Olas 1–5 COMPLETADAS al 100%** (Hito 183). Siguiente paso operativo: consolidar commit del trabajo pendiente en `main` cuando el usuario lo solicite.

---

## Invariantes Críticos del Motor

1. **Cero SDL2 en Wii U:** `0` símbolos `SDL_` en `build/wiiu_demos.elf`.
2. **Guardas de primer plano GX2:** Toda llamada a `GX2DrawDone()` debe protegerse con `Window::HasForeground() && !Window::IsExitingProcUI()`.
3. **Zero Hot Allocations:** Cero alocaciones en el heap a 60 FPS en bucles críticos.
4. **Terminaciones de línea:** Estrictamente LF (`0 CRLF`).
5. **Prohibición FTP:** Nunca subir binarios a la consola sin orden explícita.
