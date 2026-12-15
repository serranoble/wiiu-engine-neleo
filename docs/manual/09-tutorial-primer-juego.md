# Tu Primer Juego 3D Multiplataforma

En este tutorial crearás un proyecto externo en C++20 que compila exactamente el mismo código en **Windows x64 (OpenGL 3.3 Core)** y **Nintendo Wii U (AMD Latte GX2)**.

---

## 1. Estructura del Proyecto y `CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.24)
project(MiPrimerJuego3D LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Construye únicamente las 8 librerías estáticas del motor
set(WIIU_ENGINE_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/wiiu-engine-neleo)

add_executable(mi_juego
    src/main.cpp
    src/SceneMiJuego.cpp
)

target_link_libraries(mi_juego PRIVATE engine_framework)
```

---

## 2. Cocinar un Modelo 3D

Convierte tu modelo `.fbx` u `.obj` a `.wmesh` y `.wtex` con el cooker universal:

```powershell
python extern/wiiu-engine-neleo/tools/cooker/cook_model.py ruta/a/mi_modelo.fbx --name mi_modelo --scale 0.05 --output-dir assets/models
```

---

## 3. Implementar `SceneMiJuego` (`GameScene3D`)

### `src/SceneMiJuego.hpp`

```cpp
#pragma once

#include "NeleoEngine.hpp"
#include <vector>

class SceneMiJuego final : public Neleo::GameScene3D {
public:
    void LoadAsync() override;
    void OnGameInit() override;
    void OnGameExit() override;
    void OnGameUpdate(float dt) override;
    void OnGameRender3D(Neleo::ForwardRendererGX2& renderer) override;
    void OnGameRenderHUD() override;

    [[nodiscard]] std::string GetSceneName() const override { return "Mi Primer Juego 3D"; }

private:
    Neleo::StaticMesh m_mesh;
    Neleo::MaterialPropertyBlock m_material{};
    Neleo::ResourceHandle<GX2Texture> m_albedoHandle{};
    Neleo::GameClock m_clock{};

    std::vector<uint8_t> m_stagedMesh;
    std::vector<uint8_t> m_stagedTex;
};
```

### `src/SceneMiJuego.cpp`

```cpp
#include "SceneMiJuego.hpp"

void SceneMiJuego::LoadAsync() {
    // Se ejecuta en Core 2 (Wii U) o hilo trabajador (Windows): solo lectura de disco
    Neleo::AssetManager::LoadBinaryFile("models/mi_modelo.wmesh", m_stagedMesh);
    Neleo::AssetManager::LoadBinaryFile("models/mi_modelo.wtex", m_stagedTex);
}

void SceneMiJuego::OnGameInit() {
    m_mesh.LoadFromMemory(m_stagedMesh.data(), m_stagedMesh.size());
    m_albedoHandle = LoadSceneTextureFromMemory(m_stagedTex.data(), m_stagedTex.size(), "MiModeloAlbedo");
    std::vector<uint8_t>{}.swap(m_stagedMesh);
    std::vector<uint8_t>{}.swap(m_stagedTex);

    m_material.ubo.pbrParams[0] = 0.4f; // Roughness
    m_material.ubo.pbrParams[1] = 0.1f; // Metallic
}

void SceneMiJuego::OnGameUpdate(float dt) {
    m_clock.Tick(dt);
}

void SceneMiJuego::OnGameRender3D(Neleo::ForwardRendererGX2& renderer) {
    renderer.RenderStaticMeshPBR(
        m_mesh,
        Neleo::Matrix4x4::Identity(),
        m_material,
        GetSceneTexture(m_albedoHandle)
    );
}

void SceneMiJuego::OnGameRenderHUD() {
    // Renderizado 2D aislado del pase 3D
}

void SceneMiJuego::OnGameExit() {
    m_mesh.Destroy();
}
```

---

## 4. Punto de Entrada (`src/main.cpp`)

```cpp
#include "NeleoEngine.hpp"
#include "SceneMiJuego.hpp"
#include <memory>

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;
    {
        Neleo::Engine engine;
        if (engine.Init(std::make_unique<SceneMiJuego>())) {
            engine.Run();
        }
    }
    return 0;
}
```

---

## 5. Compilar en Ambas Plataformas

=== "Windows x64"

    ```powershell
    cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build-win -j4
    ```

=== "Nintendo Wii U"

    ```powershell
    cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=C:/devkitPro/cmake/WiiU.cmake -DCMAKE_BUILD_TYPE=Release
    cmake --build build -j4
    ```
