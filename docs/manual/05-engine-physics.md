# `engine_physics` — Colisiones, KCC, Cuerpos Rígidos y Tela

`engine_physics` depende únicamente de `engine_core` y opera al **100% sin asignaciones en el heap** durante la simulación a paso fijo (`FIXED_PHYSICS_DT = 1.0f / 60.0f`).

---

## 1. Detección de Colisiones y `SpatialHashGrid`

- **`SpatialHashGrid` (`include/Core/Physics/SpatialHashGrid.hpp`):** Aceleración espacial en grilla uniforme para consultas de proximidad $O(1)$ amortizado.
- **`CollisionSystem` (`include/Core/ECS/Systems/CollisionSystem.hpp`):**
  - Primitivas soportadas: **AABB**, **Esfera**, **Cápsula** y **OBB** (Oriented Bounding Box mediante *Separating Axis Theorem* — SAT).
  - **Detección Continua (CCD):** `SweepSphere*` para evitar *tunneling* en proyectiles rápidos.
  - Capas de filtrado por máscara de bits (`Layer_StaticWorld`, `Layer_Player`, `Layer_DynamicBody`, etc.).

---

## 2. Controlador Cinemático de Personaje (KCC-FSM)

- **`KinematicCharacterSystem` (`include/Core/ECS/Systems/KinematicCharacterSystem.hpp`):** Barrido cinemático (*slide & step-up*) sobre geometría estática y cuerpos dinámicos, con máquina de estados (suelo, aire, pendiente).
- **`CameraRelativeMovementSystem`:** Convierte la entrada del stick analógico en dirección relativa a la cámara activa (`OrbitCameraSystem` / `CameraSystem`).

---

## 3. Cuerpos Rígidos y Restricciones XPBD

`RigidBodyPhysicsSystem` (`include/Core/ECS/Systems/RigidBodyPhysicsSystem.hpp`) simula hasta `MAX_BODY_PROXIES = 128`, `MAX_CONTACTS = 256` y `MAX_CONSTRAINTS = 64`:

- **Integración:** Semi-Implicit Euler en $SO(3)$ con amortiguamiento lineal/angular y hibernación automática (`isSleeping`).
- **Solver de contactos:** *Sequential Impulses* (8 iteraciones) con estabilización de Baumgarte y cono de fricción de Coulomb.
- **Restricciones XPBD:** `Distance`, `BallSocketPin`, `Hinge` y muelles de Hooke (`Spring`).

```cpp
Neleo::Entity crate = world.CreateEntity();
world.AddComponent<Neleo::TransformComponent>(crate, Neleo::TransformComponent{
    .position = {0.0f, 4.0f, 0.0f}
});
world.AddComponent<Neleo::RigidBodyComponent>(crate,
    Neleo::RigidBodyComponent::MakeDynamicBox(5.0f, {0.5f, 0.5f, 0.5f}));
```

---

## 4. Simulación de Tela (`ClothSimulationSystem`)

`ClothSimulationSystem` (`include/Core/ECS/Systems/ClothSimulationSystem.hpp`) resuelve mallas de tela `8×8` mediante **XPBD** con restricciones de distancia y flexión, gravedad configurable y fijación de vértices (*pinning*) en entidades con `ClothComponent`.
