# Manual 13 — Motor 2D Profesional (Neleo 2D)

Este manual describe la arquitectura y uso del subsistema **2D profesional** de Neleo Engine, diseñado bajo los mismos invariantes de silicio que el motor 3D: **Zero Hot Allocations a 60 FPS**, vértices de **32 bytes** alineados a la línea L1D del IBM Espresso, **paridad Link-Time PAL** entre Wii U (GX2) y Windows (OpenGL 3.3 Core), y **0 SDL2 / 0 DLLs externas**.

---

## 1. Pipeline Gráfico 2D (`engine_graphics`)

- **`Camera2D`** (`include/Graphics/2D/Camera2D.hpp`):
  - Proyección ortográfica 2D con zoom `[0.05..32.0]`, rotación, *pixel-perfect snapping*, seguimiento suave con *deadzone* y *look-ahead*, límites de mundo (`SetWorldBounds`), *screen shake* y conversión bidireccional `ScreenToWorld` / `WorldToScreen`.
- **`TextureAtlas2D`** (`include/Graphics/2D/TextureAtlas2D.hpp`):
  - Atlas Zero-Alloc (`MAX_REGIONS = 256`), *half-texel inset* anti-bleeding (RTR4 Cap. 6.2), `AddUniformGrid`, búsqueda FNV-1a sin asignaciones y soporte `NineSliceBorders`.
- **`SpriteBatch2D`** (`include/Graphics/2D/SpriteBatch2D.hpp`):
  - Vértice `SpriteVertex2D` de `32 B`.
  - Ordenación determinista por `sortKey` de 64 bits (`sortingLayer`, `orderInLayer`, `blendMode`, `filter`, `texture`).
  - 4 modos de mezcla: `Alpha`, `PremultipliedAlpha`, `Additive`, `Multiply`.
  - Shaders especializados: `sprite2d_gx2.gsh` (`1,200 B`, `PS_GPR=2`) y `sprite2d_lit_gx2.gsh` (`2,640 B`, `PS_GPR=6`).

---

## 2. ECS 2D, Animación, Tilemaps y Paralaje

- **Componentes (`include/Core/ECS/Components/`):** `Transform2DComponent`, `SpriteComponent`, `SpriteAnimatorComponent` (hasta 16 clips `Loop`/`Once`/`PingPong` con `eventFrameMask`), `TilemapComponent` + `Tilemap2DData` (`64×32` celdas con flags `TILE_SOLID`, `TILE_ONE_WAY`, `TILE_HAZARD`, `TILE_ANIMATED`) y `ParallaxLayerComponent`.
- **Sistemas:** `SpriteAnimationSystem`, `TilemapRenderSystem` (frustum culling 2D en **O(tiles visibles)**) y `SpriteRenderSystem` (culling de sprites y paralaje infinito).

---

## 3. Física 2D y Controlador de Personaje (`engine_physics`)

- **`Physics2DTypes.hpp`:** `AABB2D`, `Circle2D`, `OBB2D` (SAT 2D), `RaycastAABB2D` y `SweptAABB2D` (CCD).
- **`SpatialHashGrid2D.hpp`:** Broadphase 2D Zero-Alloc (`256` buckets).
- **`Physics2DSystem.hpp`:** Simulación a paso fijo con `Collider2DComponent`, `RigidBody2DComponent`, *triggers*, plataformas *one-way* y colisión contra `Tilemap2DData`.
- **`CharacterController2D.hpp`:** Controlador cinemático con *coyote time*, *jump buffering* y corte variable de salto.

---

## 4. Iluminación 2D, Partículas, Audio y Escenas

- **`Light2DSystem`** (`include/Graphics/2D/Light2DSystem.hpp`): hasta 64 luces puntuales 2D con culling por `Camera2D` y empaquetado de 8 luces activas para `sprite2d_lit_gx2`.
- **`ParticleSystem2D`** (`include/Graphics/2D/ParticleSystem2D.hpp`): pool fijo de 1,024 partículas con emisores `Point`/`Box`/`Circle`.
- **`Audio2DHelper`** (`include/Audio/Audio2DHelper.hpp`): `ComputeStereoMix2D` para paneo estéreo y atenuación por distancia.
- **`GameScene2D`** (`include/Scene/GameScene2D.hpp`): clase base RAII homóloga a `GameScene3D`.
- **Suite QA `G16` (`SceneQA_2DEngine`):** demostración interactiva de todas las capacidades 2D en el menú QA.
