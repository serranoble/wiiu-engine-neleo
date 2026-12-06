# Estado Vivo del Proyecto — Neleo 3D Engine C++20

**Última actualización:** 6 de Diciembre de 2026 (Hito 179: **Escenas QA Interactivas 4.ª Ed. (`G2 SH L2 + G10 + G11`)** — `LightProbeGrid` SH L2 en G2, `SceneQA_PhysicsAudioStreaming` [CCD Swept Sphere, Tela XPBD 8×8, `.wchunk`, `AdaptiveMusicMixer` 4 stems], `SceneQA_LightProbesAnim4thEd` [Cornell Box SH L2, `CompressedAnimationClip`, `AnimationStateMachine`, `BlendSpace2D`, `MotionMatchingSystem`, `ECSConcurrentScheduler` 3 fases] y `GraphicsQAModal` `11/11` suites bilingües ES/EN, **17/17 gates**)
**Rama activa:** `main`
**Plataformas activas:** Nintendo Wii U (Espresso PPC 750CL / AMD Latte GX2 / Cafe OS) + **Windows x64 Nativo (`build-win/wiiu_demos.exe` — 0 SDL2, 0 DLLs externas, 2D + 3D + FBOs + Sombras + HDR OpenGL 3.3 Core)** — diseño multi-consola (Wii U / Windows-ROG Ally / Linux / Switch).

---

## Arquitectura Vigente (Hito 179 — Roadmap *Game Engine Architecture* 4.ª Ed. 100.0% + 11/11 Suites QA + 8 Librerías Estáticas + PAL + Tiers + Profiler Jerárquico)

- **8 librerías estáticas (DAG acíclico en `CMakeLists.txt`, `namespace Neleo`):**
  1. `engine_core` (+ `PlatformCapabilities`, `SimdMath` [SSE2 + PPC750CL Paired Singles], `FixedVector`/`RingBuffer`/`FlatHashMap` 32 B, `ComponentReflection`, `SceneSerializer` `.wscene`, `WorldChunkManager` `.wchunk`, `CompressedAnimationClip` Smallest-Three/16-bit, `AnimationStateMachine`, `BlendSpace1D`/`BlendSpace2D` & `Additive Pose Blending` SQT, `MotionMatchingDatabase`/`MotionMatchingSystem`, `ECSConcurrentScheduler`, `EngineProfiler` jerárquico por pases, `JobSystem` SMP, `WindowWiiU`/`WindowWin32`, `CVarRegistry` `sys.tier`), 2. `engine_physics` (`OBB` SAT + `RaycastOBB`, `Hinge` XPBD, **CCD `SweepSphereAABB`/`SweepSphereOBB`/`Sphere`**, **`ClothComponent` + `ClothSimulationSystem` XPBD 8×8**), 3. `engine_audio` (`AudioDeviceWin32`, **`AdaptiveMusicMixer` 4 stems beat/bar-sync**), 4. `engine_input` (XInput/táctil), 5. `engine_graphics` (GX2 7 PBR + GL 3.3 Core ACES/IBL, **`LightProbeGrid` SH L2 256 B**, `TierBudgetProfile` integrado en `ShadowMapRenderer`/`PostProcessHDR`/`ForwardRenderer` + `RenderGraph`), 6. `engine_ai` (`NavGraph`/A*/BT), 7. `engine_framework` (`GameScene3D`, `ResourceMonitor` OSD por pases, `HUDOverlay`, `DebugConsole`, `DebugFreeCamera`, `ScreenshotCapture` TGA, `EngineSelfTestSuite`), 8. `engine_net` (Wii U `nsysnet` + Windows `ws2_32`, **Smallest-Three 32-bit**, **Snapshot Compacto 24 B**, **`ClientPredictionBuffer<64>`**, `NetSelfTest`).
- **Cero SDL2 en todo el motor (`ZERO_SDL_SOURCE_REFS: PASS (0)` + `ELF_SDL_SYMBOLS: PASS (0)`):** Ningún `#include <SDL2/` ni símbolo `SDL_*` en `include/` o `src/`.
- **Cobertura de Calidad Gráfica y Validación:** **11/11 Suites QA (G1–G11)** + `EngineSelfTestSuite` (incluyendo `T30`–`T32`, `NET_*`, `DEBUG_CONSOLE_AND_CAPTURE`, `WORLD_CHUNK_STREAMING`, `SIMD_PAIRED_SINGLES_PARITY`, `CORE_FIXED_CONTAINERS`, `ANIM_*`, `ECS_CONCURRENT_PHASE_UPDATE`, `PHYSICS_CCD_SWEPT_SPHERE`, `PHYSICS_CLOTH_XPBD`, `AUDIO_STEM_SYNC`, `SH_LIGHT_PROBE_EVAL`) + **17/17 gates** en `scripts/agent_harness.py check` (`OPT-444`..`OPT-482`).
- **Herramienta de Diagnóstico:** `tools/net_test_server.py` (servidor local dual TCP 7777 + UDP 7778).
- **Umbrella header público:** `include/NeleoEngine.hpp` (con redirección en `include/WiiUEngine.hpp`).
- **Estado de Prioridad #1:** **COMPLETADA** (Escenas QA interactivas **G2 SH L2 + G10 + G11** operativas en Wii U GX2 y Windows OpenGL 3.3 Core — ver [`docs/NEXT_PRIORITY_QA_SCENES_4TH_ED.md`](file:///g:/Mi%20unidad/wiiu_demo/docs/NEXT_PRIORITY_QA_SCENES_4TH_ED.md)). Siguiente paso operativo: consolidar commit del trabajo pendiente en `main` cuando el usuario lo solicite.

---

## Invariantes Críticos del Motor

1. **Cero SDL2 en Wii U:** `0` símbolos `SDL_` en `build/wiiu_demos.elf`.
2. **Guardas de primer plano GX2:** Toda llamada a `GX2DrawDone()` debe protegerse con `Window::HasForeground() && !Window::IsExitingProcUI()`.
3. **Zero Hot Allocations:** Cero alocaciones en el heap a 60 FPS en bucles críticos.
4. **Terminaciones de línea:** Estrictamente LF (`0 CRLF`).
5. **Prohibición FTP:** Nunca subir binarios a la consola sin orden explícita.
