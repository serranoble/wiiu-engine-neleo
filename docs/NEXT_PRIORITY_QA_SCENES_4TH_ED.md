# Prioridad #1 Pendiente — Escenas QA Interactivas para Funcionalidades 4.ª Ed. (G2 + G10 + G11)

**Estado:** **COMPLETADO (Hito 179 — 6 de Diciembre de 2026)**  
**Creado:** 5 de Diciembre de 2026 (tras completar el 100.0% del roadmap *Game Engine Architecture* 4.ª Ed. en Hito 178 / `OPT-482`)  
**Objetivo:** Exponer de forma visual e interactiva a 60 FPS (en Nintendo Wii U y Windows OpenGL 3.3 Core) las nuevas capacidades de las Fases 2–6 combinando una extensión en **G2** y dos nuevas Suites QA dedicadas (**G10** y **G11**).

---

## 1. Diagnóstico Actual

- **Ya operativo transversalmente en todas las escenas 3D y QA (`G1–G9`):**
  - `DebugConsole`, `DebugFreeCamera` (`sys.freecam`), `GameClock` (`sys.pause` / `sys.step`) y `ScreenshotCapture` (TGA 24-bit) en [`Engine.cpp`](file:///g:/Mi%20unidad/wiiu_demo/src/Core/Engine.cpp), [`GameScene3D.cpp`](file:///g:/Mi%20unidad/wiiu_demo/src/Scene/GameScene3D.cpp) y [`GraphicsQASceneBase.cpp`](file:///g:/Mi%20unidad/wiiu_demo/src/Scene/GraphicsQASceneBase.cpp).
  - `SimdMath` (`NELEO_SIMD_PAIRED_SINGLES` PPC750CL / SSE2) y contenedores Zero-Alloc de 32 B (`GameplayEventBus`).
  - Pruebas unitarias completas en `EngineSelfTestSuite` y `17/17` gates en `scripts/agent_harness.py check`.
- **Pendiente de demostración visual/interactiva en `src/Scene/`:**
  - `CompressedAnimationClip`, `AnimationStateMachine`, `BlendSpace2D` (Fase 2).
  - `MotionMatchingDatabase` / `MotionMatchingSystem` y `ECSConcurrentScheduler` (Fase 3).
  - `WorldChunkManager` streaming de celdas `.wchunk` (Fase 4b).
  - **CCD *Swept Sphere*** (`enableCCD`), **Tela XPBD 8×8** (`ClothSimulationSystem`) y **Música Adaptativa por Stems** (`AdaptiveMusicMixer`) (Fase 5).
  - **`LightProbeGrid` SH L2** (`StepStochasticBake` + `SetActiveSHProbe`) (Fase 6).

---

## 2. Alcance Técnico Planificado

### A. Extender Suite G2 — [`SceneQA_LightingPBR.hpp`](file:///g:/Mi%20unidad/wiiu_demo/include/Scene/SceneQA_LightingPBR.hpp) / [`SceneQA_LightingPBR.cpp`](file:///g:/Mi%20unidad/wiiu_demo/src/Scene/SceneQA_LightingPBR.cpp)
- Añadir `LightProbeGrid` (`2×2×2`) acoplada a `StacklessBVHBuilder::BuildResult` + `PRNG` PCG32 con los elementos de G2.
- En `OnQAUpdate`, ejecutar `StepStochasticBake(..., 32u)` (1 sonda/cuadro), muestrear con `SampleTrilinearBlock` y enlazar `ForwardRendererGX2::Instance().SetActiveSHProbe(block)` con toggle **SH L2 ON/OFF** en vivo.
- Dibujar marcadores de las sondas con `DebugDraw3D` y mostrar el estado SH L2 en el HUD.

### B. Nueva Suite G10 — `SceneQA_PhysicsAudioStreaming` (Fases 4b + 5)
- **Archivos nuevos:** `include/Scene/SceneQA_PhysicsAudioStreaming.hpp` y `src/Scene/SceneQA_PhysicsAudioStreaming.cpp`.
- **Tela XPBD 8×8 (`ClothComponent` + `ClothSimulationSystem`):** Bandera anclada al mástil dibujada con `DebugDraw3D` y control en tiempo real de intensidad de viento.
- **CCD *Swept Sphere* (`RigidBodyPhysicsSystem` + `CollisionSystem`):** Lanzador repetible de esfera veloz contra pared delgada (`AABB`/`OBB`) con toggle **CCD ON/OFF** para contrastar *tunneling* vs rebote continuo.
- **Streaming `.wchunk` (`WorldChunkManager`):** Visualización 3D con `DebugDraw3D` de celdas cargadas/descargadas alrededor de un cursor móvil con histéresis.
- **Audio Adaptativo (`AdaptiveMusicMixer`):** 4 stems PCM16 @ 48 kHz generados de forma determinista al entrar (sin heap allocs en bucle caliente ni `.wav` externos obligatorios), con toggles de capas cuantizados vía `QueueStemGainOnNextBeat` / `QueueStemGainOnNextBar`, indicador de pulso/compás en HUD y limpieza segura en `OnQAExit()`.

### C. Nueva Suite G11 — `SceneQA_LightProbesAnim4thEd` (Fases 2, 3 y 6)
- **Archivos nuevos:** `include/Scene/SceneQA_LightProbesAnim4thEd.hpp` y `src/Scene/SceneQA_LightProbesAnim4thEd.cpp`.
- **Cornell Box PBR con `LightProbeGrid` SH L2:** Geometría con paredes rojo cálido / azul frío para demostrar rebote cromático indirecto en tiempo real (`1 sonda/cuadro`), esferas de irradiancia por sonda y toggle **SH L2 ON/OFF**.
- **Animación 4.ª Ed. y Scheduler ECS:** Esqueleto 3D animado con `CompressedAnimationClip` (Smallest-Three 4 B), `AnimationStateMachine` (*Idle/Walk/Run*), `BlendSpace2D` controlable y `MotionMatchingSystem`, ejecutado con fases de `ECSConcurrentScheduler` y telemetría en HUD.

### D. Integración en [`GraphicsQAModal`](file:///g:/Mi%20unidad/wiiu_demo/include/Scene/GraphicsQAModal.hpp), Localización y Build
- Ampliar `SUITE_COUNT` de `9u` a `11u` en [`GraphicsQAModal.hpp`](file:///g:/Mi%20unidad/wiiu_demo/include/Scene/GraphicsQAModal.hpp#L19).
- Ajustar `kRowH = 36` y `kRowGap = 4` en [`GraphicsQAModal.cpp`](file:///g:/Mi%20unidad/wiiu_demo/src/Scene/GraphicsQAModal.cpp#L31-L32) para acomodar `G1..G11` por encima del botón cerrar (`y = 608`) y lanzar `G10` / `G11`.
- Añadir claves bilingües `qa.suite.g10`, `qa.suite.g11` y textos HUD en [`assets/lang/es.lang`](file:///g:/Mi%20unidad/wiiu_demo/assets/lang/es.lang) y [`assets/lang/en.lang`](file:///g:/Mi%20unidad/wiiu_demo/assets/lang/en.lang) manteniendo `LOCALIZATION_PARITY_CHECK`.
- Registrar `SceneQA_PhysicsAudioStreaming.cpp` y `SceneQA_LightProbesAnim4thEd.cpp` en [`CMakeLists.txt`](file:///g:/Mi%20unidad/wiiu_demo/CMakeLists.txt#L259).

---

## 3. Lista de Archivos a Crear / Editar al Ejecutar

- **Crear:** `include/Scene/SceneQA_PhysicsAudioStreaming.hpp`, `src/Scene/SceneQA_PhysicsAudioStreaming.cpp`, `include/Scene/SceneQA_LightProbesAnim4thEd.hpp`, `src/Scene/SceneQA_LightProbesAnim4thEd.cpp`.
- **Editar:** `include/Scene/SceneQA_LightingPBR.hpp`, `src/Scene/SceneQA_LightingPBR.cpp`, `include/Scene/GraphicsQAModal.hpp`, `src/Scene/GraphicsQAModal.cpp`, `assets/lang/es.lang`, `assets/lang/en.lang`, `CMakeLists.txt`, `docs/CURRENT_STATE.md`, `HANDOFF_ANTIGRAVITY.md`.
- **Criterios de cierre:** `python scripts/agent_harness.py build --all` (`0` warnings / `0` errores), `python scripts/agent_harness.py check --fix-lf` (`17/17 PASS`, `0 CRLF`, paridad `.lang`), doble auditoría (`engine_clean_code_reviewer` + `graphics_code_reviewer`) con `APROBACIÓN FINAL`, y **cero subidas FTP sin orden explícita**.
