# `engine_ai` y `engine_net` — Inteligencia Artificial y Multijugador

---

## 1. `engine_ai` — Navegación, Comportamiento y Percepción

Todo el subsistema reside bajo `namespace Neleo::AI` con memoria pre-alocada:

- **`NavGraph` & `AStarPathfinder` (`include/Core/AI/AStarPathfinder.hpp`):** Búsqueda de rutas $A^*$ determinista en memoria de pila sobre grafos espaciales.
- **`SteeringBehaviors` (`include/Core/AI/SteeringBehaviors.hpp`):** Comportamientos de Craig Reynolds (*Seek*, *Flee*, *Arrive*, *Wander*, *Separation*, *Obstacle Avoidance*).
- **`BehaviorTree` & `BehaviorTreeSystem` (`include/Core/AI/BehaviorTree.hpp`):** Árboles de comportamiento con nodos `Sequence`, `Selector`, `Parallel`, decoradores y hojas de acción/condición Zero-Alloc.
- **`AIPerceptionSystem` & `SensoryBlackboard` (`include/Core/AI/AIPerceptionSystem.hpp`):** Conos de visión, detección auditiva y memoria sensorial compartida.

---

## 2. `engine_net` — Networking, Replicación y Predicción

Todo el subsistema reside bajo `namespace Neleo::Net` con paridad entre `nsysnet` (Wii U) y `ws2_32` (Windows):

- **`NetSocket` (`include/Net/NetSocket.hpp`):** Sockets UDP y TCP no bloqueantes.
- **`NetBitStream` (`include/Net/NetBitStream.hpp`):** Serialización *Big-Endian* segura entre PowerPC y x64, incluyendo compresión de cuaterniones **Smallest-Three (32 bits)**.
- **`NetSession` (`include/Net/NetSession.hpp`):** Gestión de conexión, *heartbeats*, cálculo de RTT/SRTT/Jitter y framing `WUN1`.
- **`NetReplication` & `ClientPredictionBuffer<64>`:** Snapshots compactos de **24 bytes** con interpolación LERP/SLERP y reconciliación cliente-servidor.

!!! tip "Servidor de pruebas local"
    Puedes validar el networking en tu red local ejecutando el servidor dual incluido:
    ```powershell
    python tools/net_test_server.py
    ```
    Validado en Wii U real por Wi-Fi con **RTT 34.6 ms | SRTT 46 ms | Jitter 19 ms**.
