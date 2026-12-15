# Neleo 3D Engine (C++20)

Motor de videojuegos 3D modular de alto rendimiento en **C++20**, con soporte nativo para **Nintendo Wii U (Aroma — AMD Latte GX2 + IBM Espresso PPC 750CL)** y **Windows x64 / ASUS ROG Ally (Win32 WGL OpenGL 3.3 Core)**, manteniendo **0 SDL2** y **0 DLLs de terceros**.

---

## Documentación Completa (MkDocs)

La documentación técnica, tutoriales y referencia de arquitectura se mantienen en **MkDocs Material**:

- **Portal Web:** [https://serranoble.github.io/wiiu-engine-neleo/](https://serranoble.github.io/wiiu-engine-neleo/)
- **Referencia de API C++20 (Doxygen):** [https://serranoble.github.io/wiiu-engine-neleo/api/](https://serranoble.github.io/wiiu-engine-neleo/api/)
- **Vista previa local:** `pip install mkdocs-material` y luego `mkdocs serve` (y `python scripts/agent_harness.py docs` para Doxygen)

| Sección | Contenido | Enlace |
| :--- | :--- | :--- |
| **Capacidades** | Matriz completa de subsistemas y paridad Wii U / Windows | [`docs/capacidades.md`](docs/capacidades.md) |
| **Inicio Rápido** | Toolchains (devkitPro / MinGW), compilación dual y pruebas | [`docs/manual/01-inicio-rapido.md`](docs/manual/01-inicio-rapido.md) |
| **Arquitectura** | DAG de 8 librerías, Link-Time PAL, Zero-Alloc y MEM1/MEM2 | [`docs/manual/02-arquitectura.md`](docs/manual/02-arquitectura.md) |
| **Las 8 Librerías** | `core`, `graphics`, `physics`, `audio`, `input`, `ai`, `net`, `framework` | [`docs/index.md`](docs/index.md) |
| **Primer Juego 3D** | Tutorial paso a paso con `GameScene3D`, KCC, PBR y audio 3D | [`docs/manual/09-tutorial-primer-juego.md`](docs/manual/09-tutorial-primer-juego.md) |
| **Recetas Avanzadas** | Patrones de producción, streaming y optimización | [`docs/manual/10-recetas-avanzadas.md`](docs/manual/10-recetas-avanzadas.md) |
| **Pipelines y Despliegue** | Cooker universal, shaders CafeGLSL, Cemu y FTP | [`docs/manual/11-pipelines-activos-shaders.md`](docs/manual/11-pipelines-activos-shaders.md) |
| **QA y Silicio** | Suites QA (`G1`–`G15`), 19 gates estáticos y límites de hardware | [`docs/manual/12-qa-benchmarks-silicio.md`](docs/manual/12-qa-benchmarks-silicio.md) |

---

## Características Principales

- **8 librerías estáticas CMake:** `engine_core`, `engine_physics`, `engine_audio`, `engine_input`, `engine_ai`, `engine_graphics`, `engine_net` y `engine_framework`, expuestas mediante un único header [`include/NeleoEngine.hpp`](include/NeleoEngine.hpp) (`namespace Neleo`, con redirección compatible en [`include/WiiUEngine.hpp`](include/WiiUEngine.hpp)).
- **Renderizado nativo dual por enlace:** AMD Latte GX2 (Wii U) y OpenGL 3.3 Core (Windows x64) sin SDL2 ni dependencias externas.
- **Zero Hot Allocations a 60 FPS:** diseño orientado a datos (ECS/DOD), arenas pre-reservadas y concurrencia SMP en los 3 núcleos de Espresso.
- **Calidad verificada:** **15/15** Suites QA (`G1`–`G15`), **103/103** pruebas automatizadas (`EngineSelfTestSuite`) y **19/19** gates estáticos (`scripts/agent_harness.py check`).

---

## Inicio Rápido

```powershell
# Compilar Wii U (.wuhb) + Windows x64 (.exe)
python scripts/agent_harness.py build --all

# Ejecutar los 19 gates estáticos (LF, DAG, 0 SDL2, GX2/GL, etc.)
python scripts/agent_harness.py check

# Ejecutar las 103 pruebas automatizadas del motor (Windows)
.\build-win\wiiu_demos.exe --selftest
```

> Para requisitos de toolchains (`devkitPro` / `MinGW-w64`), compilación manual, cooker de modelos y despliegue en Cemu o consola vía FTP, consulta [`docs/manual/01-inicio-rapido.md`](docs/manual/01-inicio-rapido.md).

---

## Usar como Librería en tu Proyecto (CMake)

```cmake
set(WIIU_ENGINE_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/wiiu_engine)

add_executable(mi_juego src/main.cpp)
target_link_libraries(mi_juego PRIVATE engine_framework)
```

En tu código fuente, incluye `#include "NeleoEngine.hpp"` y sigue el tutorial de [`docs/manual/09-tutorial-primer-juego.md`](docs/manual/09-tutorial-primer-juego.md).

---

## Contribución y Licencia

- **Contribuir:** consulta [`CONTRIBUTING.md`](CONTRIBUTING.md).
- **Licencia:** distribuido bajo licencia [**Apache 2.0**](LICENSE) (uso libre y comercial gratuito).
