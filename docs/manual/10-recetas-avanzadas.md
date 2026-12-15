# Recetas Avanzadas de Producción

Patrones listos para copiar y adaptar en juegos completos usando las APIs de Hito 183.

---

## 1. Clustered Forward con 64 Luces Dinámicas

```cpp
Neleo::ClusteredLightCuller culler;
culler.Clear();

for (uint32_t i = 0; i < 64u; ++i) {
    culler.AddLight(
        Neleo::Point3D{std::cos(i * 0.5f) * 8.0f, 1.5f, std::sin(i * 0.5f) * 8.0f},
        4.5f,
        Neleo::Point3D{1.0f, 0.7f, 0.4f},
        2.5f
    );
}

// Ejecuta binning paralelo en Core 2 vía JobSystem::ParallelFor
culler.BuildClusters(viewMatrix, projMatrix, 0.2f, 120.0f);
```

---

## 2. Occlusion Culling + GPU Timestamp Profiling

```cpp
Neleo::Graphics::OcclusionQueryPool occlusion;
Neleo::Graphics::GPUTimestampProfiler gpuProf;

occlusion.Initialize();
gpuProf.Initialize();

// Por frame:
occlusion.BeginFrame();
gpuProf.BeginFrame();

gpuProf.BeginPass(0u, "ForwardPBR");
if (occlusion.IsVisibleLastFrame(0u)) {
    // Renderizar objeto complejo
}
gpuProf.EndPass(0u);
gpuProf.EndFrame();
```

---

## 3. Selección Táctil / Mouse con `ObjectIdPicker`

```cpp
Neleo::Graphics::ObjectIdPicker picker;
picker.Initialize();

if (picker.BeginPickPass(viewMatrix, projMatrix)) {
    picker.RenderPickableMesh(meshA, modelA, 101u);
    picker.RenderPickableMesh(meshB, modelB, 102u);
    picker.EndPickPass();
}

// Coordenadas normalizadas [0, 1] del toque en GamePad o clic de mouse
uint16_t pickedId = picker.ReadObjectId(normX, normY);
```

---

## 4. Física de Tela XPBD (`ClothSimulationSystem`)

```cpp
Neleo::Entity flag = world.CreateEntity();
world.AddComponent<Neleo::TransformComponent>(flag, Neleo::TransformComponent{});
world.AddComponent<Neleo::ClothComponent>(flag, Neleo::ClothComponent{});

// En Update(dt) a paso fijo:
Neleo::ClothSimulationSystem::Update(world, Neleo::GameClock::FIXED_PHYSICS_DT);
```

---

## 5. Streaming de Celdas `.wchunk` (`WorldChunkManager`)

Las celdas `.wchunk` utilizan una cabecera de 256 bytes (`WorldChunkHeader`, magic `WCHK`, formato Little-Endian portátil entre PowerPC y x64) con verificación CRC32 del payload. Consulta `include/Core/ECS/WorldChunkManager.hpp` para registrar el directorio raíz de chunks y actualizar la ventana activa según la posición del jugador.
