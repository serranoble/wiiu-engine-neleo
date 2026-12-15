# Neleo 3D Engine (C++20)

**Neleo 3D Engine** es un motor de videojuegos 3D modular de alto rendimiento escrito en **C++20**, con soporte nativo para **Nintendo Wii U (Aroma — AMD Latte GX2 + IBM Espresso PPC 750CL)** y **Windows x64 / ASUS ROG Ally (Win32 WGL OpenGL 3.3 Core)**, manteniendo **0 SDL2** y **0 DLLs de terceros**.

Su arquitectura implementa al **100%** los subsistemas de *Game Engine Architecture* (4.ª Edición) y las **5 Olas** de *Real-Time Rendering* (4.ª Edición) adaptadas a silicio de consola.

<div class="grid cards" markdown>

-   :material-rocket-launch:{ .lg .middle } **Inicio Rápido**

    ---

    Requisitos de toolchain, compilación dual (`Wii U .wuhb` + `Windows .exe`) y ejecución de la suite de autopruebas.

    [:octicons-arrow-right-24: Ir a Inicio Rápido](manual/01-inicio-rapido.md)

-   :material-layers-triple:{ .lg .middle } **Arquitectura (8 Librerías DAG)**

    ---

    Grafo acíclico de dependencias, Link-Time PAL, Zero Hot Allocations a 60 FPS y presupuesto MEM1/MEM2.

    [:octicons-arrow-right-24: Ver Arquitectura](manual/02-arquitectura.md)

-   :material-gamepad-variant:{ .lg .middle } **Tu Primer Juego 3D**

    ---

    Tutorial paso a paso para crear un proyecto externo con CMake, `GameScene3D`, KCC, física, PBR y audio 3D.

    [:octicons-arrow-right-24: Crear tu Primer Juego](manual/09-tutorial-primer-juego.md)

-   :material-chip:{ .lg .middle } **Pipelines, QA y Silicio**

    ---

    Cooker universal (`.wmesh` v2, `.wtex` BC5), shaders CafeGLSL, 15 Suites QA (`G1`–`G15`) y 19 gates.

    [:octicons-arrow-right-24: Explorar Pipelines y QA](manual/12-qa-benchmarks-silicio.md)

-   :material-check-decagram:{ .lg .middle } **Capacidades y API C++20**

    ---

    Matriz completa de subsistemas, paridad Wii U / Windows y referencia de clases generada con Doxygen.

    [:octicons-arrow-right-24: Ver Capacidades](capacidades.md) · [:octicons-arrow-right-24: Referencia API](https://serranoble.github.io/wiiu-engine-neleo/api/)

</div>

---

## Estado Vigente del Motor (Hito 183)

| Métrica | Estado | Detalle |
| :--- | :---: | :--- |
| **Librerías Estáticas** | **8 / 8** | `engine_core`, `engine_physics`, `engine_audio`, `engine_input`, `engine_ai`, `engine_graphics`, `engine_net`, `engine_framework` |
| **Suites QA Gráficas** | **15 / 15** | `G1`–`G15` validadas en Nintendo Wii U real, Cemu y Windows x64 OpenGL 3.3 Core |
| **Pruebas Automatizadas** | **103 / 103** | `EngineSelfTestSuite` Zero-Alloc ejecutables vía `wiiu_demos.exe --selftest` |
| **Gates Estáticos (CI)** | **19 / 19** | `scripts/agent_harness.py check` (0 CRLF, 0 SDL2, 0 DLLs, DAG limpio, `shader_budgets.json`) |
| **Umbrella Header Público** | `NeleoEngine.hpp` | Un solo `#include "NeleoEngine.hpp"` bajo `namespace Neleo` (redirección compatible en `WiiUEngine.hpp`) |

---

## Mapa de las 8 Librerías

| Librería | Namespace | Responsabilidad | Guía |
| :--- | :--- | :--- | :--- |
| `engine_core` | `Neleo` | ECS DOD, contenedores Zero-Alloc, `JobSystem` SMP, `SceneBVH`, `PortalCuller`, `.wscene`/`.wchunk`, animación e IK | [Manual `engine_core`](manual/03-engine-core.md) |
| `engine_graphics` | `Neleo` / `Neleo::Graphics` | `ForwardRendererGX2/GL`, `RenderGraph`, PBR Split-Sum, Clustered 64 luces, CSM, SSAO, HDR/Cinematic, Decals, `ObjectIdPicker` | [Manual `engine_graphics`](manual/04-engine-graphics.md) |
| `engine_physics` | `Neleo` | `SpatialHashGrid`, OBB SAT, CCD `SweepSphere*`, KCC-FSM, `RigidBodyPhysicsSystem` (XPBD) y `ClothSimulationSystem` | [Manual `engine_physics`](manual/05-engine-physics.md) |
| `engine_audio` | `Neleo` | Mezclador 3D (`sndcore2` / `waveOut`), Doppler, reverb Schroeder, sidechain ducking y `AdaptiveMusicMixer` | [Manual `engine_audio` & `input`](manual/06-engine-audio-input.md) |
| `engine_input` | `Neleo` | VPAD/WPAD/XInput/teclado/táctil, `ActionMapping`, `InputContextStack`, háptica ADSR y `SoftwareKeyboard` | [Manual `engine_audio` & `input`](manual/06-engine-audio-input.md) |
| `engine_ai` | `Neleo::AI` | `NavGraph`, `AStarPathfinder`, `SteeringBehaviors`, `BehaviorTree` y `AIPerceptionSystem` | [Manual `engine_ai` & `net`](manual/07-engine-ai-net.md) |
| `engine_net` | `Neleo::Net` | `NetSocket` (`nsysnet`/`ws2_32`), `NetBitStream`, Smallest-Three 32-bit, `NetSession`, `NetReplication` y `ClientPredictionBuffer` | [Manual `engine_ai` & `net`](manual/07-engine-ai-net.md) |
| `engine_framework` | `Neleo` | `Engine`, `SceneManager`, `GameScene3D`, `ModalStack`, `HUDOverlay`, `ResourceMonitor`, Debug y `EngineSelfTestSuite` | [Manual `engine_framework`](manual/08-engine-framework.md) |
