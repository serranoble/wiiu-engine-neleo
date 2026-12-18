# SDK Exportable y GitHub Releases (`Neleo::Engine`)

El motor puede empaquetarse como un SDK versionado mediante GitHub Actions (`.github/workflows/release.yml`) para crear juegos independientes desde cero sin copiar el código fuente del repositorio.

## Cómo generar un Release

1. Crea y publica un tag semántico (`vX.Y.Z`):
   ```bash
   git tag v0.1.0
   git push origin v0.1.0
   ```
2. El workflow ejecutará automáticamente:
   - `verify`: `python scripts/agent_harness.py check`.
   - `sdk-wiiu`: compila el SDK en `devkitpro/devkitppc:latest` (`-DWIIU_ENGINE_BUILD_DEMOS=OFF`) y genera `neleo-sdk-vX.Y.Z-wiiu-wut.tar.gz`.
   - `sdk-win64`: compila demos, ejecuta `wiiu_demos.exe --selftest` y genera `neleo-sdk-vX.Y.Z-win64-mingw.zip`.
   - `smoke-test-wiiu` y `smoke-test-win64`: compilan `templates/starter_game/` contra el SDK recién empaquetado.
   - `publish-release`: publica ambos SDKs, `neleo-starter-template-vX.Y.Z.zip` y `SHA256SUMS.txt`.

## Cómo crear un juego nuevo desde cero

```cmake
cmake_minimum_required(VERSION 3.16)
project(mi_juego LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)

find_package(NeleoEngine REQUIRED)

add_executable(mi_juego src/main.cpp)
target_link_libraries(mi_juego PRIVATE Neleo::Engine)
neleo_configure_game_target(mi_juego
    NAME "Mi Juego"
    SHORTNAME "MiJuego"
    AUTHOR "Tu Nombre"
    ASSETS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/assets"
)
```

Consulta la plantilla completa en `templates/starter_game/`.
