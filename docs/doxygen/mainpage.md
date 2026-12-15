# Referencia de API C++20 — Neleo 3D Engine {#mainpage}

Bienvenido a la referencia técnica de la API pública de **Neleo 3D Engine**, un motor de videojuegos 3D modular en **C++20** con soporte nativo para **Nintendo Wii U (AMD Latte GX2 / IBM Espresso PPC 750CL)** y **Windows x64 (Win32 WGL OpenGL 3.3 Core)**, manteniendo **0 SDL2** y **0 DLLs externas**.

- **Portal de Documentación y Tutoriales:** [Volver al Manual MkDocs](../index.html)
- **Umbrella Header Público:** `#include "NeleoEngine.hpp"` (todo bajo `namespace Neleo`)

---

## Arquitectura Modular (8 Librerías en DAG)

| Módulo | Responsabilidad Principal |
| :--- | :--- |
| @ref engine_core | ECS DOD (`ECSWorld`), contenedores Zero-Alloc, `JobSystem` SMP, `SceneBVH`, `PortalCuller`, `.wscene`/`.wchunk`, animación e IK |
| @ref engine_graphics | `ForwardRendererGX2`, `RenderGraph`, PBR Split-Sum, Clustered 64 luces, CSM, SSAO, HDR/Cinematic, `ObjectIdPicker`, RHI y UI |
| @ref engine_physics | `SpatialHashGrid`, OBB SAT, CCD `SweepSphere*`, KCC-FSM, `RigidBodyPhysicsSystem` (XPBD) y `ClothSimulationSystem` |
| @ref engine_audio | `AudioManager`, `AudioEngine3D` (32 voces físicas / 128 virtuales, Doppler, reverb) y `AdaptiveMusicMixer` |
| @ref engine_input | `InputManager` (VPAD/WPAD/XInput/táctil), `ActionMapping`, `InputContextStack`, `RumbleManager` y `SoftwareKeyboard` |
| @ref engine_ai | `NavGraph`, `AStarPathfinder`, `SteeringBehaviors`, `BehaviorTree` y `AIPerceptionSystem` |
| @ref engine_net | `NetSocket` (`nsysnet`/`ws2_32`), `NetBitStream`, `NetSession`, `NetReplication` y `ClientPredictionBuffer` |
| @ref engine_framework | `Engine`, `SceneManager`, `GameScene3D`, `ModalStack`, `HUDOverlay`, `ResourceMonitor` y `EngineSelfTestSuite` |

---

## Invariantes de Diseño

1. **Zero Hot Allocations (60 FPS):** Ninguna ruta caliente en `Update()` o `Render()` realiza asignaciones dinámicas en heap (`new`/`malloc`/`std::vector` sin reserva).
2. **Link-Time PAL:** La misma API pública compila contra `GX2` en Wii U y contra `OpenGL 3.3 Core` en Windows sin `#ifdef` en el código de juego.
3. **Concurrencia Segura:** `LoadAsync()` se ejecuta en hilo trabajador (Core 2 en Wii U); `OnGameInit()`, `OnGameUpdate()` y `OnGameRender*()` corren en el hilo principal.
