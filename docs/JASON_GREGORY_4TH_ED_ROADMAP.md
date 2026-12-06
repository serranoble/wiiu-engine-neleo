# Hoja de Ruta y Seguimiento — Mejoras *Game Engine Architecture* (4.ª Ed., 2026)

**Referencia Canónica:** Jason Gregory, *Game Engine Architecture*, 4.ª Edición (Vol. I & II, 2026) — [TOC Oficial](https://www.gameenginebook.com/toc.html)  
**Motor:** Neleo 3D Engine C++20 (DAG de 8 Librerías Estáticas, `0` SDL2, `0` DLLs externas)  
**Targets Activos:** Nintendo Wii U (`Espresso PPC750CL / AMD Latte GX2`) + PC Windows x64 (`Win32 WGL OpenGL 3.3 Core`)  
**Base Previa:** [`docs/JASON_GREGORY_100_ROADMAP.md`](file:///g:/Mi%20unidad/wiiu_demo/docs/JASON_GREGORY_100_ROADMAP.md) (3.ª Edición cerrada al 100.0% en Hito 170)

---

## 📊 1. Tablero de Progreso por Fase

| Fase | Nombre del Bloque | Capítulos (4.ª Ed.) | Estado | Completitud | Hito / OPT |
| :-: | :--- | :--- | :---: | :---: | :---: |
| **1** | **SIMD Paired Singles (PPC750CL) y Contenedores Zero-Alloc** | Cap. 4.10, 6.3 | **COMPLETADA** | **100%** | Hito 174 / `OPT-478` |
| **2** | **Compresión de Animaciones, Action State Machine y Blend Space 2D** | Cap. 13.6, 13.8, 13.10 | **COMPLETADA** | **100%** | Hito 175 / `OPT-479` |
| **3** | **Motion Matching Ligero y Actualización Concurrente ECS** | Cap. 13.12, 17.7 | **COMPLETADA** | **100%** | Hito 176 / `OPT-480` |
| **4** | **World Chunk Streaming y Consola / Debug Tools In-Game** | Cap. 10.4, 10.5, 10.7, 17.3, 17.4 | **COMPLETADA** | **100%** | Hitos 172–173 / `OPT-476`–`OPT-477` |
| **5** | **Físicas Avanzadas (CCD + Cloth XPBD) y Audio Adaptativo (Stems)** | Cap. 14.6, 15.6 | **COMPLETADA** | **100%** | Hito 177 (`OPT-481`) |
| **6** | **Light Probe Grid (SH L2) y Auditoría Integral 4.ª Edición** | Cap. 12.6 | **COMPLETADA** | **100%** | Hito 178 / `OPT-482` |

- **Progreso Global (6 Fases):** **100.0% (Fases 1, 2, 3, 4, 5 y 6 completadas al 100% — Roadmap 4.ª Edición CERRADO)**

---

## ⛔ 2. Capacidades de la 4.ª Edición Excluidas por Silicio

| Capacidad (4.ª Ed.) | Restricción de Silicio / Arquitectura | Enfoque Adoptado en Neleo |
| :--- | :--- | :--- |
| **GPGPU Compute Shaders / UAV / SSBO** *(Cap. 4.11, 12.6)* | AMD Latte (TeraScale 1 / R700) sin Compute Shaders expuestos en `GX2`; perfil PC base fijado en `OpenGL 3.3 Core`. | Paralelismo SMP en `JobSystem` (Core 0/1/2) y Ray Tracing BVH en Fragment Shader. |
| **Stochastic Path Tracing completo por píxel** *(Cap. 12.6)* | Presupuesto de 60 FPS en Latte (550 MHz) y 32 MB eDRAM MEM1 impide múltiples rebotes estocásticos + denoising por cuadro en full-frame. | **Light Probe Grid SH L2** (9 coeficientes `vec3` por probe) actualizado progresivamente (1 probe/frame vía `SpatialBVH`). |
| **Streaming Masivo Sin Límites con GC/Virtual Memory** *(Cap. 17.4)* | Regla inviolable **Zero-Alloc a 60 FPS** y ausencia de paginación virtual de propósito general en Cafe OS. | Streaming binario por celdas (`.wchunk` alineado a 256 B) con arenas fijas en MEM2 y `DCFlushRange`. |

---

## 📋 3. Desglose Detallado por Fase

### Fase 1: SIMD *Paired Singles* (PPC750CL) y Contenedores Zero-Alloc
**Capítulos 4.ª Ed.:** Cap. 4.10 (*SIMD/Vector Processing*), Cap. 6.3 (*Containers*).  
**Objetivo:** Aprovechar las instrucciones vectoriales nativas de 2 floats de IBM Espresso en Wii U y estandarizar los contenedores fijos del motor.

- **Entregables:**
  - [x] Implementar backend `NELEO_SIMD_PAIRED_SINGLES` en [`SimdMath.hpp`](file:///g:/Mi%20unidad/wiiu_demo/include/Core/Math/SimdMath.hpp) para `__WIIU__` usando intrínsecos/ensamblador GCC PowerPC (`psq_l`, `ps_madd`, `ps_mul`, `ps_add`, `frsqrte`) en `TransformVec4`, `Dot3`, `Dot4` y `TestSpheresAgainstFrustumSOA4`.
  - [x] Crear suite canónica de contenedores Zero-Alloc alineados a 32 B (L1D Espresso) en `include/Core/Containers/`:
    - `FixedVector.hpp` (`FixedVector<T, N>`)
    - `RingBuffer.hpp` (`RingBuffer<T, N>`)
    - `FlatHashMap.hpp` (`FlatHashMap<K, V, N>` open-addressing)
  - [x] Migrar buffers fijos ad-hoc en subsistemas Core seleccionados sin romper APIs públicas.
  - [x] Añadir pruebas deterministas en `CoreSelfTest.cpp` (`SIMD_PAIRED_SINGLES_PARITY`, `CORE_FIXED_CONTAINERS`).
  - [x] Verificar compilación dual (Wii U `.rpx`/`.wuhb` + Win64 `.exe`), `agent_harness.py check` y doble auditoría (`engine_clean_code_reviewer` + `graphics_code_reviewer`).

---

### Fase 2: Compresión de Animaciones, *Action State Machine* y *Blend Space 2D*
**Capítulos 4.ª Ed.:** Cap. 13.6 (*Animation Blending*), Cap. 13.8 (*Compression Techniques*), Cap. 13.10 (*Action State Machines*).  
**Objetivo:** Reducir el footprint de memoria/caché de los clips de animación y dotar al motor de una máquina de estados de animación formal.

- **Entregables:**
  - [x] Añadir `CompressedAnimationClip` en [`AnimationClip.hpp`](file:///g:/Mi%20unidad/wiiu_demo/include/Graphics/Animation/AnimationClip.hpp) con cuantización de rotaciones **Smallest-Three** (4 B/cuaternión) y traslaciones 16-bit normalizadas + reducción de keyframes redundantes.
  - [x] Implementar `AnimationStateMachine` estática Zero-Alloc (hasta 16 estados, transiciones por parámetros `float`/`bool`/triggers y *cross-fade* automático) en `AnimatorComponent.hpp` y `AnimationSystem.cpp`.
  - [x] Implementar `BlendSpace2D` POD (grid bilineal o triangulación simple `velocidad × dirección` con *phase sync*).
  - [x] Añadir pruebas en `CoreSelfTest.cpp` (`ANIM_COMPRESSION_ACCURACY`, `ANIM_STATE_MACHINE_TRANSITIONS`, `ANIM_BLEND_SPACE_2D`).
  - [x] Verificar compilación dual, `agent_harness.py check` y doble auditoría.

---

### Fase 3: *Motion Matching* Ligero y Actualización Concurrente ECS
**Capítulos 4.ª Ed.:** Cap. 13.12 (*Motion Matching*), Cap. 17.7 (*Concurrent Game Object Updates*).  
**Objetivo:** Incorporar selección de poses basada en trayectoria/características y paralelizar sistemas ECS por fases sin locks.

- **Entregables:**
  - [x] Diseñar `MotionMatchingDatabase` POD contigua alineada a 32 B (`FeatureVector`: trayectoria futura 3 puntos + posición/velocidad de pies y cadera) acotada para caber en L2 de Espresso (~2,000–4,000 frames).
  - [x] Implementar búsqueda lineal SIMD/L1D-friendly (y/o aceleración por celdas) en `MotionMatchingSystem` con transición automática hacia `AnimatorComponent`.
  - [x] Formalizar un planificador por fases concurrentes sobre `JobSystem` (ej. Core 1: `RigidBodyPhysics` / `Collision`, Core 2: `AI` / `Animation` / `MotionMatching`, Core 0: `RenderPrep` + `GX2`) con rangos disjuntos y cero locks en caliente.
  - [x] Añadir pruebas en `CoreSelfTest.cpp` (`ANIM_MOTION_MATCHING_QUERY`, `ECS_CONCURRENT_PHASE_UPDATE`).
  - [x] Verificar compilación dual, `agent_harness.py check` y doble auditoría.

---

### Fase 4: *World Chunk Streaming* y Consola / *Debug Tools* In-Game
**Capítulos 4.ª Ed.:** Cap. 10.4 (*In-Game Console*), Cap. 10.5 (*Debug Cameras*), Cap. 10.7 (*Screenshots*), Cap. 17.3–17.4 (*World Chunks & Streaming*).  
**Objetivo:** Habilitar carga progresiva de mundos grandes sin stalls y completar las herramientas de diagnóstico en pantalla.

- **Entregables:**
  - [x] Implementar `WorldChunkManager` con formato binario `.wchunk` alineado a 256 B y carga/descarga asíncrona por celda espacial en Core 2 vía `VirtualFileSystem::ReadFileAligned` + `DCFlushRange` (integrado con `SceneSerializer`).
  - [x] Conectar `CVarRegistry::ExecuteCommand` a una **Consola In-Game** (`DebugConsole`) Zero-Alloc en `Render2D` (`Render2DGX2` / `Render2DGL`) con historial circular de 16 líneas y entrada por teclado físico (`º`/`~`) o `SoftwareKeyboard` + `ZL+ZR+Menos`.
  - [x] Exponer **Debug Free Camera** (`DebugFreeCamera`) universal en `GameScene3D` y `GraphicsQASceneBase`, y pausa/single-step global (`sys.pause` / `sys.step` sobre `GameClock`) sin modal desde cualquier escena.
  - [x] Implementar captura asíncrona de framebuffer a `.tga` 24-bit en `save:/screenshots/shot_NNNN.tga` desde MEM2 en Core 2 (`GX2CopySurface` + `DCInvalidateRange` en Wii U; `glReadPixels` en Win32 GL; atajo `F12` y `sys.screenshot`).
  - [x] Añadir prueba `DEBUG_CONSOLE_AND_CAPTURE` en `EngineSelfTestSuite.cpp` (para respetar el DAG acíclico de `engine_core` → `engine_framework`) y gate estático `DEBUG_TOOLS_GUARDS` en `scripts/agent_harness.py check`.
  - [x] Verificar compilación dual (`build/` + `build-win/`), `agent_harness.py check` (11/11 PASS) y doble auditoría (`engine_clean_code_reviewer` + `graphics_code_reviewer`).

---

### Fase 5: Físicas Avanzadas (CCD + Cloth XPBD) y Audio Adaptativo (*Stems*)
**Capítulos 4.ª Ed.:** Cap. 14.6 (*Advanced Physics Features*), Cap. 15.6 (*Game-Specific Audio Features*).  
**Objetivo:** Eliminar *tunneling* en objetos rápidos, añadir simulación de tela ligera y transiciones musicales dinámicas.

- **Entregables:**
  - [x] Implementar **CCD (*Continuous Collision Detection* / Swept Sphere)** contra AABB/OBB en `CollisionSystem` y `RigidBodyPhysicsSystem`.
  - [x] Implementar `ClothComponent` + solver XPBD acotado (malla fija 6×6 o 8×8 vértices en pila/pool, 0 heap allocs) para banderas/capas.
  - [x] Extender `AudioManager` / `AudioEngine3D` con **Música Adaptativa por Capas (*Stems*)** sincronizada por muestra exacta y transiciones cuantizadas a compás (*beat-sync*) en MEM2 (`sndcore2` / `waveOut`).
  - [x] Añadir pruebas en `PhysicsSelfTest.cpp` (`PHYSICS_CCD_SWEPT_SPHERE`, `PHYSICS_CLOTH_XPBD`) y `CoreSelfTest.cpp` / audio self-test (`AUDIO_STEM_SYNC`).
  - [x] Verificar compilación dual, `agent_harness.py check` y doble auditoría.

---

### Fase 6: *Light Probe Grid* (SH L2) y Auditoría Integral 4.ª Edición
**Capítulos 4.ª Ed.:** Cap. 12.6 (*Lighting with Stochastic Ray Tracing* — aproximación viable en Wii U).  
**Objetivo:** Añadir iluminación indirecta difusa de bajo costo por GPU y actualizar la auditoría oficial del motor a la 4.ª Edición.

- **Entregables:**
  - [x] Implementar `LightProbeGrid` con Armónicos Esféricos **SH L2** (9 coeficientes `vec3` por probe) en UBO compacto de 256 B compatible con `KC2` de Latte GX2 y OpenGL 3.3 Core.
  - [x] Implementar muestreo estocástico progresivo en CPU (1 probe por frame mediante `SpatialBVH` + `PRNG` PCG32) o carga pre-cocinada desde `.wscene`/`.wchunk`.
  - [x] Integrar evaluación SH L2 en shader PBR opaco respetando estrictamente `SHADER_BUDGET_CHECK` (`<= 17 PS_GPR`).
  - [x] Añadir validación en `GraphicsSelfTest.cpp` (`SH_LIGHT_PROBE_EVAL`) y escena de demostración QA.
  - [x] Actualizar [`docs/JASON_GREGORY_COMPLETION_AUDIT.md`](file:///g:/Mi%20unidad/wiiu_demo/docs/JASON_GREGORY_COMPLETION_AUDIT.md) al marco de la **4.ª Edición (2026)**.

---

## 📝 4. Bitácora de Avance

| Fecha | Hito | Fase | Avance | Evidencia Principal |
| :--- | :---: | :---: | :---: | :--- |
| 4 Dic 2026 | — | Plan Inicial | **0.0%** | Creación del roadmap basado en el TOC oficial de *Game Engine Architecture* (4.ª Ed., 2026). |
| 4 Dic 2026 | **172** | Fase 4a (60%) | **10.0%** | `OPT-476`: `DebugConsole`, `DebugFreeCamera`, `GameClock` (`sys.pause`/`sys.step`), `ScreenshotCapture` TGA 24-bit (GX2/GL), `DEBUG_CONSOLE_AND_CAPTURE` y `DEBUG_TOOLS_GUARDS` (11/11 PASS). |
| 5 Dic 2026 | **173** | Fase 4b (100%) | **16.7%** | `OPT-477`: `WorldChunkManager` + formato binario `.wchunk` (256 B, LE explícito, CRC-32, `DCFlushRange` en Wii U), tracking en `SceneSerializer`, `WORLD_CHUNK_STREAMING` y `WORLD_CHUNK_GUARDS` (12/12 PASS). |
| 5 Dic 2026 | **174** | Fase 1 (100%) | **33.3%** | `OPT-478`: `NELEO_SIMD_PAIRED_SINGLES` PPC750CL en `SimdMath.hpp`, contenedores 32 B `FixedVector` / `RingBuffer` / `FlatHashMap`, migración `GameplayEventBus`, `SIMD_PAIRED_SINGLES_PARITY` / `CORE_FIXED_CONTAINERS` y `SIMD_CONTAINERS_GUARDS` (13/13 PASS). |
| 5 Dic 2026 | **175** | Fase 2 (100%) | **50.0%** | `OPT-479`: `CompressedAnimationClip` (Smallest-Three 4 B + 16-bit + decimación), `AnimationStateMachine` Zero-Alloc y `BlendSpace2D` bilineal + *phase sync*, `ANIM_COMPRESSION_ACCURACY` / `ANIM_STATE_MACHINE_TRANSITIONS` / `ANIM_BLEND_SPACE_2D` y `ANIMATION_4TH_ED_GUARDS` (14/14 PASS). |
| 5 Dic 2026 | **176** | Fase 3 (100%) | **66.7%** | `OPT-480`: `MotionMatchingDatabase`/`MotionMatchingSystem` (64 B L1D + SIMD `Dot4` + Z-score), `ECSConcurrentScheduler` (fases SMP `JobSystem` + `HasDataHazard` 64-bit), `ANIM_MOTION_MATCHING_QUERY` / `ECS_CONCURRENT_PHASE_UPDATE` y `PHASE3_MOTION_ECS_GUARDS` (15/15 PASS). |
| 5 Dic 2026 | **177** | Fase 5 (100%) | **83.3%** | `OPT-481`: CCD *Swept Sphere* (`SweepSphereAABB` Conservative Advancement + `SweepSphereOBB` + `Sphere`), `ClothComponent` + `ClothSimulationSystem` XPBD 8×8 Zero-Alloc, `AdaptiveMusicMixer` 4 stems con 3 seqlocks de 32 bits alineados a L1D en `AudioManager`, `PHYSICS_CCD_SWEPT_SPHERE`, `PHYSICS_CLOTH_XPBD`, `AUDIO_STEM_SYNC` y `PHASE5_PHYSICS_AUDIO_GUARDS` (16/16 PASS). |
| 5 Dic 2026 | **178** | Fase 6 (100%) | **100.0%** | `OPT-482`: `LightProbeGrid` SH L2 Zero-Alloc (`SHProbeUniformBlock` 256 B, horneado progresivo 1 sonda/frame vía `StacklessBVH` + `PRNG` PCG32, interpolación trilineal y serialización LE), `EvalSHIrradianceL2` en shaders PBR GX2 + GL 3.3 Core, `SH_LIGHT_PROBE_EVAL`, actualización de `JASON_GREGORY_COMPLETION_AUDIT.md` a la 4.ª Ed. (2026) y `PHASE6_LIGHT_PROBE_GUARDS` (17/17 PASS). |
