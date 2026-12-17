# Plan Maestro 2D Profesional — Neleo Engine C++20

**Línea base:** Hito 183 (`docs/CURRENT_STATE.md`)  
**Referencias canónicas:**
- **Jason Gregory** — *Game Engine Architecture*, 3.ª y 4.ª Edición (Cap. 1, 10, 11–12, 12–13, 14–15)
- **Tomas Akenine-Möller et al.** — *Real-Time Rendering*, 4.ª Edición (Cap. 4.7, 5.5, 6.2, 6.7, 13.1–13.3, 15.5, 19, 22)

**Plataformas objetivo:** Nintendo Wii U (IBM Espresso PPC 750CL / AMD Latte GX2 / Cafe OS) y Windows x64 Nativo (Win32 WGL OpenGL 3.3 Core — 0 SDL2, 0 DLLs externas).

---

## 1. Restricciones de Silicio y Disciplina Multi-Plataforma 2D

| Recurso | Nintendo Wii U (Espresso + Latte GX2) | Regla de Diseño 2D en Neleo Engine |
| :--- | :--- | :--- |
| **Vértice 2D** | L1D Cache Line = 32 bytes (IBM Espresso PPC 750CL) | `SpriteVertex2D` estrictamente **32 bytes** (`pos[2]`, `uv[2]`, `color[4]`). |
| **Shaders 2D** | AMD Latte R700 VLIW5 (GPRs finitos) | Shaders especializados sin uber-branches: `sprite2d_gx2.gsh` (`<= 8 GPRs`, `<= 2560 B`) y `sprite2d_lit_gx2.gsh` (`<= 14 GPRs`, `<= 5120 B`) en `assets/shaders/shader_budgets.json`. |
| **Memoria** | 16 MB MEM1 + 2 GB MEM2 | **Zero Hot Allocations** a 60 FPS; pools fijos y anillos triples de VBOs en MEM2/GX2. |
| **Paridad PAL** | Cafe OS + GX2 vs Win32 + OpenGL 3.3 Core | **0 SDL2**, **0 DLLs externas**, terminaciones estrictas **LF (0 CRLF)**, Link-Time PAL limpio. |

---

## 2. Tabla de Seguimiento por Olas

| Ola | Nombre | Entregables Principales | Pruebas `EngineSelfTestSuite` | Estado | Fecha / Notas |
| :---: | :--- | :--- | :--- | :---: | :--- |
| **Ola 1** | **Pipeline Gráfico 2D** | `Camera2D`, `TextureAtlas2D` (*half-texel inset*, *9-slice*), `sprite2d_gx2` (`.gsh` + GL3.3), `SpriteBatch2D` PAL (`GX2` + `GL`) con `sortKey` 64-bit y 4 modos de mezcla | `RENDER_2D_SPRITE_BATCH_AND_ATLAS`, `CAMERA_2D_PROJECTION_AND_BOUNDS` | **COMPLETADA** | Hito 184 (`105/105 PASS`, `build` 0W/0E) |
| **Ola 2** | **ECS 2D, Animación, Tilemaps y Paralaje** | `Transform2DComponent`, `SpriteComponent`, `SpriteAnimatorComponent`, `TilemapComponent`, `ParallaxLayerComponent`, `SpriteAnimationSystem`, `TilemapRenderSystem`, `SpriteRenderSystem`, `ComponentReflection`/`SceneSerializer` | `TILEMAP_2D_CULLING_AND_ANIMATION` | **COMPLETADA** | Hito 185 (`106/106 PASS`, `build` 0W/0E) |
| **Ola 3** | **Física, Colisiones y Controlador 2D** | `AABB2D`, `Circle2D`, `OBB2D` (SAT), `SweptAABB2D`, `SpatialHashGrid2D`, `Collider2DComponent`, `RigidBody2DComponent`, `Physics2DSystem`, `CharacterController2D` | `PHYSICS_2D_COLLISION_AND_SWEPT` | **COMPLETADA** | Hito 186 (`109/109 PASS`, `build --all` 0W/0E) |
| **Ola 4** | **Iluminación 2D, Partículas y Post-Procesado** | `sprite2d_lit_gx2` (normal maps + hasta 8 luces 2D), `Light2DSystem`, `ParticleSystem2D` (pool 1024 Zero-Alloc), integración `PostProcessHDRGX2` y audio estéreo 2D | `LIGHTING_AND_PARTICLES_2D` | **COMPLETADA** | Hito 187 (`110/110 PASS`, `build --all` 0W/0E) |
| **Ola 5** | **`GameScene2D`, Suite QA `G16` y Documentación** | `GameScene2D` RAII, escena interactiva `SceneQA_2DEngine` (`G16`), `docs/manual/13-motor-2d.md`, `docs/capacidades.md`, `docs/CURRENT_STATE.md` | Verificación integral `G16` + `check` + `test` + `docs` | **COMPLETADA** | Hito 188 (**5/5 Olas 100%**) |

---

## 3. Registro de Avances por Ola

### Ola 1 — Pipeline Gráfico 2D (`COMPLETADA` — Hito 184)
- **Entregables implementados:**
  - `include/Graphics/2D/Camera2D.hpp`: proyección ortográfica 2D, zoom, rotación, *pixel-snap*, *smooth follow* con *deadzone* y *look-ahead*, *world bounds*, *screen shake*, `ScreenToWorld` / `WorldToScreen` y `GetVisibleWorldBounds()`.
  - `include/Graphics/2D/TextureAtlas2D.hpp`: atlas Zero-Alloc (`MAX_REGIONS = 256`), *half-texel inset* anti-bleeding, `AddUniformGrid`, búsqueda FNV-1a y `NineSliceBorders`.
  - `assets/shaders/sprite2d_gx2.vert/.frag` + `sprite2d_gx2.gsh` (`1,200 B`, `VS_GPR=4`, `PS_GPR=2`) + `include/Graphics/Sprite2DShaderBinary.hpp` + presupuesto en `assets/shaders/shader_budgets.json`.
  - `include/Graphics/2D/SpriteBatch2D.hpp` + `src/Graphics/2D/SpriteBatch2DCommon.cpp` + `SpriteBatch2DGX2.cpp` + `SpriteBatch2DGL.cpp`: vértice `SpriteVertex2D` de `32 B` (1 línea L1D Espresso), `sortKey` de 64 bits, 4 modos de mezcla (`Alpha`, `PremultipliedAlpha`, `Additive`, `Multiply`), `DrawRegion`, `DrawNineSlice` y paridad Link-Time PAL.
- **Validación:**
  - `python scripts/agent_harness.py build`: **OK** (0 warnings, 0 errors; `wiiu_demos.rpx` 1.35 MB, `wiiu_demos.wuhb` 44.93 MB, `wiiu_demos.exe` 23.22 MB).
  - `python scripts/agent_harness.py check`: **PASS** (21/21 gates en 0 fallos).
  - `python scripts/agent_harness.py test`: **105/105 PASS** (incluyendo `RENDER_2D_SPRITE_BATCH_AND_ATLAS` y `CAMERA_2D_PROJECTION_AND_BOUNDS`).
  - **Auditoría:** `graphics_code_reviewer` (**PASS**) y `engine_clean_code_reviewer` (**PASS**).

### Ola 2 — ECS 2D, Animación de Sprites, Tilemaps y Paralaje (`COMPLETADA` — Hito 185)
- **Entregables implementados:**
  - `include/Core/ECS/Components/Transform2DComponent.hpp`, `SpriteComponent.hpp`, `SpriteAnimatorComponent.hpp`, `TilemapComponent.hpp` (`Tilemap2DData` separado de `TilemapComponent` para mantener el pool ECS ligero), `ParallaxLayerComponent.hpp`.
  - `include/Core/ECS/Systems/SpriteAnimationSystem.hpp`: reproducción `Loop`/`Once`/`PingPong`, eventos por frame (`eventFrameMask`) y animación de tiles.
  - `include/Graphics/2D/TilemapRenderSystem.hpp` y `SpriteRenderSystem.hpp`: frustum culling 2D exacto O(visible) y paralaje infinito.
- **Validación:**
  - `python scripts/agent_harness.py build`: **OK** (0 warnings, 0 errors; `wiiu_demos.rpx` 1.37 MB, `wiiu_demos.wuhb` 44.94 MB, `wiiu_demos.exe` 23.22 MB).
  - `python scripts/agent_harness.py check`: **PASS** (21/21 gates en 0 fallos).
  - `python scripts/agent_harness.py test`: **106/106 PASS** (incluyendo `TILEMAP_2D_CULLING_AND_ANIMATION`).
  - **Auditoría:** `Engine & Graphics Reviewer Ola 2` (**PASS**).

### Ola 3 — Física, Colisiones y Controlador de Personaje 2D (`COMPLETADA` — Hito 186)
- **Entregables implementados:**
  - `include/Core/Physics/Physics2DTypes.hpp`: `AABB2D`, `Circle2D`, `OBB2D`, `TestAABB2D`, `TestCircle2D`, `TestCircleAABB2D`, `TestOBB2DSAT`, `RaycastAABB2D`, `SweptAABB2D`.
  - `include/Core/Physics/SpatialHashGrid2D.hpp`: broadphase 2D Zero-Alloc (`256` buckets).
  - `include/Core/ECS/Components/Collider2DComponent.hpp`, `RigidBody2DComponent.hpp`.
  - `include/Core/ECS/Systems/Physics2DSystem.hpp` (impulsos, triggers, plataformas *one-way*, colisión contra `Tilemap2DData`) y `CharacterController2D.hpp` (*coyote time*, *jump buffering*, corte de salto).
- **Validación:**
  - `python scripts/agent_harness.py build --all`: **OK** (Wii U `wiiu_demos.rpx` 1.38 MB, `wiiu_demos.wuhb` 44.95 MB; Windows `wiiu_demos.exe` 24.98 MB; 0 warnings, 0 errors).
  - `python scripts/agent_harness.py check`: **PASS** (21/21 gates en 0 fallos).
  - `python scripts/agent_harness.py test`: **109/109 PASS** (0 FAIL, 0 DROPPED — Olas 1, 2 y 3 verificadas).
  - **Auditoría:** `Engine Clean Code Reviewer Ola 3` (**PASS**).

### Ola 4 — Iluminación 2D, Partículas y Audio Estéreo 2D (`COMPLETADA` — Hito 187)
- **Entregables implementados:**
  - `assets/shaders/sprite2d_lit_gx2.vert/.frag` + `sprite2d_lit_gx2.gsh` (`2,640 B`, `VS_GPR=4`, `PS_GPR=6`) + `include/Graphics/Sprite2DLitShaderBinary.hpp` + presupuesto en `assets/shaders/shader_budgets.json`.
  - `include/Graphics/2D/Light2DSystem.hpp`: hasta 64 luces puntuales 2D, culling por `Camera2D`, empaquetado de 8 luces activas y evaluación normal-mapped en CPU.
  - `include/Graphics/2D/ParticleSystem2D.hpp`: pool fijo Zero-Alloc de 1,024 partículas con emisores (`Point`, `Box`, `Circle`) y PRNG determinista.
  - `include/Audio/Audio2DHelper.hpp`: `ComputeStereoMix2D` para paneo estéreo y atenuación por distancia 2D.
- **Validación:**
  - `python scripts/agent_harness.py build --all`: **OK** (Wii U `wiiu_demos.rpx` 1.38 MB, `wiiu_demos.wuhb` 44.96 MB; Windows `wiiu_demos.exe` 24.99 MB; 0 warnings, 0 errors).
  - `python scripts/agent_harness.py check`: **PASS** (21/21 gates en 0 fallos, `SHADER_BUDGET_CHECK` 50 shaders).
  - `python scripts/agent_harness.py test`: **110/110 PASS** (incluyendo `LIGHTING_AND_PARTICLES_2D`).
  - **Auditoría:** `Graphics Code Reviewer Ola 4` (**PASS**).

### Ola 5 — `GameScene2D`, Suite QA `G16` y Documentación (`COMPLETADA` — Hito 188)
- **Entregables implementados:**
  - `include/Scene/GameScene2D.hpp` + `src/Scene/GameScene2D.cpp`: clase base RAII 2D con orquestación automática de `ECSWorld`, `Camera2D`, `SpriteBatch2D`, `ParticleSystem2D` y `Render2D` HUD.
  - `include/Scene/SceneQA_2DEngine.hpp` + `src/Scene/SceneQA_2DEngine.cpp`: Suite QA **`G16`** registrada en `GraphicsQAModal` (`SUITE_COUNT = 16`, 2 páginas `8+8`).
  - `docs/manual/13-motor-2d.md`, `docs/CURRENT_STATE.md` y `docs/ENGINE_2D_ROADMAP.md` actualizados.
- **Estado global:** **5/5 Olas COMPLETADAS al 100%**.
