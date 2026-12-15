# `engine_core` — Núcleo, ECS, Memoria, Espacial y Animación

`engine_core` es la base del DAG. Provee el bucle de vida, el ECS orientado a datos, contenedores Zero-Alloc, matemáticas SIMD, concurrencia SMP, serialización binaria y el sistema de animación esquelética.

> **Referencia de API:** Consulta las clases y métodos completos en el módulo [`engine_core`](https://serranoble.github.io/wiiu-engine-neleo/api/group__engine__core.html).

| Subsistema | Clases Clave | Garantías |
| :--- | :--- | :--- |
| **ECS DOD** | `ECSWorld`, `ECSConcurrentScheduler`, `ComponentPool` | 2,048 entidades, 64 tipos, Sparse-Set $O(1)$ |
| **Contenedores** | `FixedVector`, `RingBuffer`, `FlatHashMap`, `StackString`, `FrameScratchArena` | Zero-Alloc en ruta caliente |
| **Espacial** | `SceneBVH`, `PortalCuller` | 256 objetos / 511 nodos, alineado a 32 B |
| **Concurrencia** | `JobSystem` | SMP en 3 núcleos (Espresso) / hilos en Windows |
| **Serialización** | `SceneSerializer` (`.wscene`), `WorldChunkManager` (`.wchunk`), `StorageManager` | CRC32, guardado asíncrono Core 2, `CryptoHMAC` |
| **Animación / IK** | `AnimationStateMachine`, `BlendSpace1D`/`2D`, `MotionMatchingSystem`, `IKSystem` | SQT, Two-Bone, Look-At y FABRIK en pila |

---

## 1. ECS Orientado a Datos (`ECSWorld` y `ECSConcurrentScheduler`)

`ECSWorld` (`include/Core/ECS/ECSWorld.hpp`) administra hasta **2,048 entidades** (`MAX_ENTITIES`) y **64 tipos de componentes** (`MAX_COMPONENT_TYPES`) usando *Sparse-Sets* con validación generacional $O(1)$.

```cpp
Neleo::ECSWorld world;

Neleo::Entity player = world.CreateEntity();
world.AddComponent<Neleo::TransformComponent>(player, Neleo::TransformComponent{
    .position = {0.0f, 1.0f, 0.0f}
});
world.AddComponent<Neleo::RigidBodyComponent>(player,
    Neleo::RigidBodyComponent::MakeDynamicSphere(1.0f, 0.5f));

// Iteración eficiente sobre el pool más pequeño
world.View<Neleo::TransformComponent, Neleo::RigidBodyComponent>(
    [](Neleo::Entity e, Neleo::TransformComponent& tf, Neleo::RigidBodyComponent& rb) {
        (void)e;
        (void)tf;
        (void)rb;
    });
```

Para sistemas independientes sin conflictos de escritura, `ECSConcurrentScheduler` distribuye el trabajo en los cores disponibles mediante `JobSystem`.

---

## 2. Contenedores Zero-Alloc y Matemáticas SIMD

- **`FixedVector<T, N>` / `RingBuffer<T, N>` / `FlatHashMap<K, V, N>` / `StackString<N>`:** Reemplazan a `std::vector`, `std::unordered_map` y `std::string` en rutas calientes.
- **`SimdMath` (`include/Core/Math/SimdMath.hpp`):** Operaciones vectoriales aceleradas por **SSE2** en Windows x64 y **Paired Singles** en IBM Espresso PPC 750CL.
- **`SplineCurve` (`include/Core/Math/SplineCurve.hpp`):** Curvas paramétricas Bézier y Catmull-Rom $C^1$ para cámaras, proyectiles y extrusión de mallas.

---

## 3. Estructuras Espaciales: `SceneBVH` y `PortalCuller`

### `SceneBVH` (`include/Core/Spatial/SceneBVH.hpp`)
BVH dinámico iterativo Zero-Alloc alineado a líneas de caché L1D de 32 bytes (`MAX_OBJECTS = 256`, `MAX_NODES = 511`):

```cpp
Neleo::SceneBVH bvh;
bvh.Clear();
bvh.AddObject(1u, Neleo::SpatialAABB{{-1.0f, 0.0f, -1.0f}, {1.0f, 2.0f, 1.0f}});
bvh.Build();

uint32_t visibleIds[256]{};
uint32_t count = bvh.QueryFrustum(frustum, visibleIds, 256u);
```

### `PortalCuller` (`include/Core/Spatial/PortalCuller.hpp`)
Culling iterativo por celdas y portales (`MAX_CELLS = 16`, `MAX_PORTALS = 32`) que proyecta portales a rectángulos NDC $[-1, 1]^2$ para interiores.

---

## 4. Tiempo, Eventos, Almacenamiento y Serialización

- **`GameClock` (`include/Core/Time/GameClock.hpp`):** Separa `RealTime` de `GameplayTime` escalable (*Bullet-Time*), con paso fijo `FIXED_PHYSICS_DT = 1.0f / 60.0f`, `TriggerHitStop(duration)` y `RequestSingleStep()`.
- **`GameplayEventBus` (`include/Core/Events/GameplayEventBus.hpp`):** Cola circular FIFO Zero-Alloc (`MAX_QUEUED_EVENTS = 64`).
- **`VirtualFileSystem` & `StorageManager`:** Resolución unificada (`content:/` en Wii U, `assets/` en Windows), guardado asíncrono en Core 2 (`SaveToFileAsync()`) y firma de integridad `CryptoHMAC`.
- **`SceneSerializer` (`.wscene`) & `WorldChunkManager` (`.wchunk`):** Serialización de escenas completas y streaming de celdas espaciales con cabecera de 256 bytes y CRC32.

---

## 5. Animación Esquelética, Motion Matching e IK

- **`AnimationStateMachine` & `BlendSpace1D` / `BlendSpace2D`:** Transiciones por *cross-fade* en espacio SQT (*Scale-Quaternion-Translation*) y mezcla direccional de locomoción.
- **`MotionMatchingSystem` (`include/Core/ECS/Systems/MotionMatchingSystem.hpp`):** Selección de pose óptima por trayectoria y velocidad en espacio de características.
- **`IKSystem` (`include/Core/ECS/Systems/IKSystem.hpp`):** *Two-Bone IK* analítico, *Look-At / Aim IK* y *FABRIK* multi-articulación (hasta 8 huesos) en memoria de pila.
