# Arquitectura del Motor

Neleo 3D Engine está diseñado bajo principios de **Data-Oriented Design (DOD)**, **grafo acíclico de dependencias (DAG)** y **Zero Hot Allocations** a 60 FPS.

---

## 1. Grafo Acíclico de 8 Librerías (DAG)

```mermaid
flowchart TD
    CORE["engine_core\n(ECS, Memoria, SIMD, BVH, JobSystem, PAL)"]
    PHYS["engine_physics\n(KCC, Rígidos XPBD, Tela)"]
    AUDIO["engine_audio\n(3D Mixer, Doppler, Stems)"]
    INPUT["engine_input\n(VPAD/WPAD/XInput, Contextos)"]
    AI["engine_ai\n(NavGraph, A*, BT, Percepción)"]
    NET["engine_net\n(Sockets, BitStream, Predicción)"]
    GFX["engine_graphics\n(GX2 + GL 3.3, RenderGraph, PBR)"]
    FW["engine_framework\n(Engine, SceneManager, GameScene3D, HUD)"]

    CORE --> PHYS
    CORE --> AUDIO
    CORE --> INPUT
    CORE --> AI
    CORE --> NET
    CORE --> GFX
    PHYS --> FW
    AUDIO --> FW
    INPUT --> FW
    AI --> FW
    NET --> FW
    GFX --> FW
```

!!! info "Regla de hierro del DAG"
    `engine_core` **nunca** incluye cabeceras de plataforma (`<gx2/*.h>`, `<windows.h>`, `<GL/...>`). El gate `CORE_HEADER_LEAKS` en `scripts/agent_harness.py check` verifica esta regla en cada compilación.

---

## 2. Link-Time PAL (Platform Abstraction Layer)

La selección entre **Nintendo Wii U (GX2 / Cafe OS / sndcore2)** y **Windows x64 (OpenGL 3.3 Core / Win32 / waveOut)** ocurre en tiempo de enlace en `CMakeLists.txt` (`if(WUT)` vs `elseif(WIN32)`), sin sobrecoste de tablas virtuales en el bucle caliente ni dependencias externas.

| Subsistema | Nintendo Wii U (`__WIIU__`) | Windows x64 (`WIN32`) |
| :--- | :--- | :--- |
| **Ventana y Ciclo de Vida** | `WindowWiiU` (Cafe OS ProcUI) | `WindowWin32` (Win32 + WGL) |
| **Gráficos 3D / 2D** | AMD Latte GX2 nativo | OpenGL 3.3 Core (`GLFunctions`) |
| **Audio** | `sndcore2` / AX (48 kHz) | `waveOut` nativo (`AudioDeviceWin32`) |
| **Entrada (HID)** | VPAD (GamePad) + WPAD / Pro Controller | XInput + teclado + ratón + táctil |
| **Red** | `nsysnet` | `ws2_32` (Winsock2) |
| **Hilos** | Cafe OS `OSThread` (3 Cores Espresso) | `std::thread` / Win32 |

---

## 3. Disciplina de Memoria y Silicio

### Zero Hot Allocations (60 FPS)
Durante el bucle de simulación y renderizado (`Update` / `Render`), el motor evita `new` / `malloc` en el heap:
- Contenedores fijos: `FixedVector<T, N>`, `RingBuffer<T, N>`, `FlatHashMap<K, V, N>`, `StackString<N>`.
- Pools pre-alocados en `ECSWorld` (`MAX_ENTITIES = 2048`), `RigidBodyPhysicsSystem` (`MAX_BODY_PROXIES = 128`) y `DecalSystem`.

### MEM1 vs MEM2 (Nintendo Wii U)
- **MEM1 (16/32 MB eDRAM):** Reservada para *render targets* activos, Z-Buffer (`D24_S8` / `D32F`) y buffers críticos de ancho de banda.
- **MEM2 (2 GB DDR3):** Almacena mallas `.wmesh`, texturas comprimidas `.wtex` (`BC1`/`BC3`/`BC5`), buffers de audio y chunks `.wchunk`.

### Concurrencia SMP en IBM Espresso (3 Cores)
- **Core 0:** Eventos de plataforma, entrada HID, lógica principal y orquestación.
- **Core 1:** Mezcla de audio y envío de comandos GPU.
- **Core 2:** Carga asíncrona (`LoadAsync()`), `JobSystem::ParallelFor`, `ClusteredLightCuller` y culling paralelo (`ECSConcurrentScheduler`).

---

## 4. Tiers de Plataforma y CVars

- **`PlatformTier` (`include/Core/Config/PlatformTier.hpp`):** Ajusta presupuestos de sombras, resolución de post-procesado y densidad según el hardware detectado.
- **`CVarRegistry` (`include/Core/Config/CVarRegistry.hpp`):** Registro de variables de consola en tiempo real accesibles desde `DebugConsole` o `engine_config.ini`.
