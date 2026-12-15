# Inicio Rápido e Instalación

Esta guía cubre los requisitos de entorno, la compilación dual para **Windows x64** y **Nintendo Wii U**, y la ejecución de las pruebas automatizadas del motor.

---

## 1. Requisitos del Entorno

=== "Windows x64 / ASUS ROG Ally"

    - **Compilador:** MinGW-w64 UCRT64 (`g++` con soporte C++20) — probado con WinLibs POSIX UCRT o MSYS2 UCRT64.
    - **Sistema de build:** CMake $\ge 3.24$ y Ninja (o MinGW Makefiles).
    - **Python:** $\ge 3.10$ con `Pillow` (`pip install Pillow`) para el cooker de activos.
    - **Dependencias externas en runtime:** **0** (enlaza estáticamente `opengl32`, `gdi32`, `user32`, `winmm`, `ws2_32`, `xinput`; 0 SDL2, 0 DLLs de terceros).

=== "Nintendo Wii U (Aroma)"

    - **Toolchain:** [devkitPro](https://devkitpro.org/wiki/Getting_Started) instalado en `C:\devkitPro` (o `/opt/devkitpro` en MSYS2).
    - **Paquetes WUT** desde la terminal de devkitPro MSYS2:
      ```bash
      pacman -Syu
      pacman -S wut-tools wut-developer
      ```
    - **Variables de entorno:** `DEVKITPRO` y `DEVKITPPC`.
    - **0 SDL2:** No se utiliza `wiiu-sdl2`.

---

## 2. Compilación Dual y Verificación

El repositorio incluye un *harness* determinista (`scripts/agent_harness.py`) que automatiza la compilación y los 19 gates estáticos de calidad:

```powershell
# Compilar ambas plataformas (Wii U .wuhb + Windows .exe)
python scripts/agent_harness.py build --all

# Verificar los 19 gates estáticos (LF, DAG, 0 SDL2, 0 DLLs, shader budgets, etc.)
python scripts/agent_harness.py check

# Ejecutar las 103 pruebas automatizadas en Windows
python scripts/agent_harness.py test
```

### Compilación manual por plataforma

=== "Windows x64"

    ```powershell
    cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build-win -j4
    ```

    Genera `build-win/wiiu_demos.exe`. Para distribuirlo en otra PC o ASUS ROG Ally, copia el ejecutable junto a la carpeta `assets/`.

=== "Nintendo Wii U"

    ```powershell
    cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=C:/devkitPro/cmake/WiiU.cmake -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j4
    ```

    Genera `build/wiiu_demos.elf`, `build/wiiu_demos.rpx` y el paquete `build/wiiu_demos.wuhb` listo para Cemu o consola física bajo Aroma.

---

## 3. Usar Neleo como Librería en tu Propio Proyecto

Para compilar únicamente las **8 librerías estáticas** sin el ejecutable showcase `wiiu_demos`:

```cmake
cmake_minimum_required(VERSION 3.24)
project(MiJuego3D LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(WIIU_ENGINE_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/wiiu-engine-neleo)

add_executable(mi_juego src/main.cpp src/SceneMiJuego.cpp)
target_link_libraries(mi_juego PRIVATE engine_framework)
```

En tu código fuente solo necesitas incluir el *umbrella header* público:

```cpp
#include "NeleoEngine.hpp"
```

!!! tip "Siguiente paso"
    Revisa la [Arquitectura del Motor](02-arquitectura.md) para entender cómo se relacionan las 8 librerías, o salta directamente a [Tu Primer Juego 3D Multiplataforma](09-tutorial-primer-juego.md).
