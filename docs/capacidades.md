# Capacidades del Motor — Neleo 3D Engine (C++20)

**Neleo 3D Engine** es un motor 3D modular en **C++20** diseñado para ofrecer paridad visual y determinismo entre **Nintendo Wii U** y **Windows x64** sin depender de SDL2 ni DLLs de terceros.

---

## 1. Paridad Multiplataforma (Wii U GX2 vs. Windows OpenGL 3.3 Core)

| Capacidad | Nintendo Wii U (Aroma) | Windows x64 / ROG Ally |
| :--- | :--- | :--- |
| **Backend Gráfico** | AMD Latte GX2 (nativo) | OpenGL 3.3 Core (Win32 WGL) |
| **CPU / Concurrencia** | IBM Espresso PPC 750CL (3 núcleos SMP) | x86-64 SMP vía `JobSystem` |
| **SIMD** | Paired Singles (PPC) | SSE2 |
| **Dependencias Externas** | **0 SDL2**, WUT/Cafe OS | **0 SDL2**, **0 DLLs externas** |
| **Audio** | `sndcore2` / AX (DMA) | `waveOut` nativo |
| **Entrada (HID)** | VPAD (GamePad + Táctil), WPAD | XInput, teclado, ratón |
| **Red** | `nsysnet` (TCP/UDP no bloqueante) | `ws2_32` (Winsock2) |
| **Resolución 3D / HDR** | 1280×720 (`R11G11B10F`/`RGBA16F` + `D24_S8`/`D32F`) | 1280×720+ escalable (`R11G11B10F`/`RGBA16F` + `D32F`) |
| **Sombras CSM** | 2 cascadas (`1024×512`) | 2 cascadas (`2048×1024`) |
| **Occlusion Query Pool** | Z-Buffer software conservador `64×36` (64 slots) | `GL_ANY_SAMPLES_PASSED` (64 slots) |
| **GPU Timestamps** | `GX2GetRetiredTimeStamp` por pase | `GL_TIMESTAMP` por pase |

---

## 2. Matriz Completa de Subsistemas

### Gráficos y Renderizado (`engine_graphics`)
- **Arquitectura `RenderGraph`:** Pases desacoplados con perfilado CPU/GPU por pase (`GPUTimestampProfiler` + `ResourceMonitor`).
- **PBR Split-Sum Especializado:** BRDF Cook-Torrance GGX, IBL con LUT 2D `128×128`, *Specular AA* y shaders especializados sin ramas `if (mode == ...)` (`pbr_clearcoat_gx2`, `pbr_cloth_sss_gx2`, `pbr_dir_pom_gx2`, `pbr_lightmap_gx2`, `LightProbeGrid` SH L2).
- **Clustered Forward (64 Luces):** `ClusteredLightCuller` en Core 2 (`16×8×16 = 2048` clusters, hasta 8 luces por cluster) empaquetado en `128×32 RGBA8` y `64×2 RGBA32F`.
- **Sombras, SSAO y Post-Procesado:** CSM 2-Cascadas con *Texel Snapping* y Poisson Disk rotado (IGN), `SSAOPassGX2` a media resolución con filtro bilateral, Bloom Dual-Kawase, *Tone Mapping* ACES, LUT 3D (`256×16`), **FXAA 3.11**, Depth of Field, Camera Motion Blur, God Rays y contornos Sobel NPR.
- **Herramientas de Escena y UI:** `DecalSystem`, `MorphTargetMesh` (hasta 4 targets en VS), `SoftParticles` instanciadas (`RenderSoftParticleBatch`, 48 B/instancia), `DynamicSkyCubeAtlas` (1 cara/frame zero-alloc), niebla atmosférica/altura + Mie en HDR (`postprocess_atmo_fog_gx2`), `LightBlockUBO` de 3 conos `SpotLight` + humedad global (`SetGlobalWetness`), `LowPolyMeshBuilder` (`AppendWheel`/`AppendTaperedBox`/`AppendIcosphere`/`AppendSplineExtrusion`/`BakeGroundAO`), `GameScene3D` HDR+CSM multipase opt-in, `ObjectIdPicker` (`320×180`), `ProceduralMeshBuilder`, `Render2D` / `UIToolkit` con texto SDF/MSDF y suite **`Neleo::UI`** Zero-Alloc.
- **Distribución SDK y Releases:** Target exportable `Neleo::Engine` (`NeleoEngineConfig.cmake` + `neleo_configure_game_target`), plantilla `templates/starter_game/` y pipeline CI `.github/workflows/release.yml` para Wii U y Windows x64.

### Núcleo, ECS y Espacial (`engine_core`)
- **ECS Data-Oriented (`ECSWorld`):** Hasta **2,048 entidades** y **64 tipos de componentes** en *Sparse-Sets* con validación generacional $O(1)$ y ejecución paralela (`ECSConcurrentScheduler`).
- **Contenedores Zero-Alloc:** `FixedVector<T, N>`, `RingBuffer<T, N>`, `FlatHashMap<K, V, N>`, `StackString<N>`, `ArenaVector` y `FrameScratchArena`.
- **Culling Espacial:** `SceneBVH` iterativo alineado a 32 B (`256` objetos / `511` nodos) y `PortalCuller` (`16` celdas / `32` portales).
- **Serialización y Streaming:** `SceneSerializer` (`.wscene`) y `WorldChunkManager` (`.wchunk` con cabecera 256 B y CRC32), más `StorageManager` asíncrono en Core 2 con firma `CryptoHMAC`.
- **Animación e IK:** Espacio SQT, `AnimationStateMachine`, `BlendSpace1D`/`2D`, `MotionMatchingSystem`, *Two-Bone IK*, *Look-At/Aim IK* y *FABRIK* (hasta 8 huesos en pila).

### Física, Audio, Input, IA, Red y Framework
- **Física (`engine_physics`):** `SpatialHashGrid`, colisión AABB/OBB SAT, CCD `SweepSphere*`, *Kinematic Character Controller* (`KCC-FSM`), cuerpos rígidos XPBD y `ClothSimulationSystem` (8×8).
- **Audio (`engine_audio`):** 32 voces físicas / 128 virtuales, atenuación 3D, Doppler, reverberación Schroeder, *sidechain ducking* y `AdaptiveMusicMixer` (4 stems).
- **Entrada (`engine_input`):** `ActionMapping`, `InputContextStack`, auto-pausa por desconexión HID, háptica ADSR (`RumbleManager`) y `SoftwareKeyboard`.
- **IA (`engine_ai`):** `NavGraph`, `AStarPathfinder` sin heap, `SteeringBehaviors`, `BehaviorTree` y `AIPerceptionSystem`.
- **Red (`engine_net`):** `NetSocket` no bloqueante, `NetBitStream` Big-Endian, compresión Smallest-Three (32-bit), `NetSession`, `NetReplication` (snapshots 24 B) y `ClientPredictionBuffer<64>`.
- **Framework y QA (`engine_framework`):** `GameScene3D`, `ModalStack`, `HUDOverlay`, `DebugConsole`, `DebugFreeCamera`, `ScreenshotCapture` (TGA), **15 Suites QA (`G1`–`G15`)**, **116 SelfTests** y **20 gates estáticos**.
