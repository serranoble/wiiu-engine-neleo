# Estado Vivo del Proyecto — Neleo 3D Engine C++20

**Última actualización:** 4 de Diciembre de 2026 (Hito 171: `OPT-475` — **Suite QA G9 `SceneQA_GameplaySystems`** [`.wscene` + OBB/Hinge + `BlendSpace1D`/Aditivo], **Selector `QualityTier`** en `SceneOptions` y **Sonda 24 B + `ClientPredictionBuffer<64>`** en `NetTestModal`, **9/9 Suites QA (G1–G9)**, **10/10 gates**)
**Rama activa:** `main`
**Plataformas activas:** Nintendo Wii U (Espresso PPC 750CL / AMD Latte GX2 / Cafe OS) + **Windows x64 Nativo (`build-win/wiiu_demos.exe` — 0 SDL2, 0 DLLs externas, 2D + 3D + FBOs + Sombras + HDR OpenGL 3.3 Core)** — diseño multi-consola (Wii U / Windows-ROG Ally / Linux / Switch).

---

## Arquitectura Vigente (Hito 170 — Plan *Game Engine Architecture* 100.0% + 8 Librerías Estáticas + PAL + Tiers + Profiler Jerárquico)

- **8 librerías estáticas (DAG acíclico en `CMakeLists.txt`, `namespace Neleo`):**
  1. `engine_core` (+ `PlatformCapabilities`, `SimdMath`, `ComponentReflection`, `SceneSerializer` `.wscene`, `BlendSpace1D` & `Additive Pose Blending` SQT, `EngineProfiler` jerárquico por pases, `JobSystem` SMP, `WindowWiiU`/`WindowWin32`, `CVarRegistry` `sys.tier`), 2. `engine_physics` (`OBB` SAT + `RaycastOBB`, `Hinge` XPBD), 3. `engine_audio` (`AudioDeviceWin32`), 4. `engine_input` (XInput/táctil), 5. `engine_graphics` (GX2 7 PBR + GL 3.3 Core ACES/IBL, `TierBudgetProfile` integrado en `ShadowMapRenderer`/`PostProcessHDR`/`ForwardRenderer` + `RenderGraph`), 6. `engine_ai` (`NavGraph`/A*/BT), 7. `engine_framework` (`GameScene3D`, `ResourceMonitor` OSD por pases, `HUDOverlay`, `EngineSelfTestSuite`), 8. `engine_net` (Wii U `nsysnet` + Windows `ws2_32`, **Smallest-Three 32-bit**, **Snapshot Compacto 24 B**, **`ClientPredictionBuffer<64>`**, `NetSelfTest`).
- **Cero SDL2 en todo el motor (`ZERO_SDL_SOURCE_REFS: PASS (0)` + `ELF_SDL_SYMBOLS: PASS (0)`):** Ningún `#include <SDL2/` ni símbolo `SDL_*` en `include/` o `src/`.
- **Cobertura de Calidad Gráfica y Validación:** **9/9 Suites QA (G1–G9)** + `EngineSelfTestSuite` (incluyendo `T30: TIER_RENDERER_BUDGETS`, `T31: HIERARCHICAL_PASS_PROFILER`, `NET_*`) + **10/10 gates** en `scripts/agent_harness.py check` (`OPT-444`..`OPT-475`).
- **Herramienta de Diagnóstico:** `tools/net_test_server.py` (servidor local dual TCP 7777 + UDP 7778).
- **Umbrella header público:** `include/NeleoEngine.hpp` (con redirección en `include/WiiUEngine.hpp`).

---

## Invariantes Críticos del Motor

1. **Cero SDL2 en Wii U:** `0` símbolos `SDL_` en `build/wiiu_demos.elf`.
2. **Guardas de primer plano GX2:** Toda llamada a `GX2DrawDone()` debe protegerse con `Window::HasForeground() && !Window::IsExitingProcUI()`.
3. **Zero Hot Allocations:** Cero alocaciones en el heap a 60 FPS en bucles críticos.
4. **Terminaciones de línea:** Estrictamente LF (`0 CRLF`).
5. **Prohibición FTP:** Nunca subir binarios a la consola sin orden explícita.
