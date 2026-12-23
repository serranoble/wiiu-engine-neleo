# Plan Progresivo AAA en Silicio Wii U — Neleo 3D Engine

**Línea base:** Hito 183 ([`CURRENT_STATE.md`](CURRENT_STATE.md)) — **GEA 4.ª Ed. 100% + RTR4 Olas 1–5 100% (15/15 Suites QA, 103/103 SelfTests, 19/19 gates)**  
**Referente de arquitectura:** Unreal Engine (UE4/UE5) adaptado a las capacidades reales de hardware de consola  
**Plataformas objetivo:** Nintendo Wii U (IBM Espresso PPC 750CL / AMD Latte GX2 / Cafe OS) y Windows x64 Nativo (Win32 WGL OpenGL 3.3 Core — 0 SDL2, 0 DLLs externas)

---

## 1. Perfil de Silicio Wii U y Reglas de Arquitectura

El objetivo no es portar características pensadas para GPUs de 10 TFLOPS, sino **traducir los pilares arquitectónicos de un motor AAA a APIs nativas que expriman el silicio real de Wii U** manteniendo paridad limpia por *Link-Time PAL*:

| Recurso | Hardware Real Nintendo Wii U | Regla de Diseño en Neleo 3D |
| :--- | :--- | :--- |
| **GPU** | AMD Latte (Terascale 1 / R700 VLIW5 @ 550 MHz, 320 ALUs) | Sin Compute Shaders ni Mesh Shaders; evitar ramas `if (mode == ...)` en ruta caliente. Shaders especializados $\le 16\text{–}22$ GPRs ([`shader_budgets.json`](../assets/shaders/shader_budgets.json)). |
| **MEM1 vs MEM2** | **16 MB MEM1** ultrarrápida (eDRAM/1T-SRAM) + **2 GB MEM2** (~12.8 GB/s) | Usar **MEM1/eDRAM** para Render Targets transitorios (*aliasing* en `RenderGraph`), compresión **BC1–BC5 + Macro-Tiling** y streaming acotado en MEM2. |
| **CPU SMP** | IBM Espresso Tri-Core PPC 750CL @ 1.24 GHz (Paired Singles SIMD, L1D 32 B) | Paralelizar en Core 0 y Core 2 vía `JobSystem` / `ECSConcurrentScheduler`; grabar *Display Lists* en paralelo y vectorizar SoA con `ps_madd`. |
| **Audio DSP** | `sndcore2` / AX DSP (96 voces hardware + ADPCM) | Descargar decodificación ADPCM y mezcla/efectos de bus al DSP hardware sin saturar la CPU. |
| **Salida Dual** | TV `1280×720` + GamePad DRC `854×480` (táctil + IMU + altavoces) | Explotar el **segundo pase asimétrico** en `DisplayCompositor` y la fusión IMU (*gyro-aiming*) como diferencial exclusivo de plataforma. |

---

## 2. Matriz Comparativa: Unreal Engine AAA vs. Neleo (Hito 183)

| Pilar AAA (Unreal Engine) | Estado Actual en Neleo (Hito 183) | Brecha Principal en Silicio Wii U / API |
| :--- | :--- | :--- |
| **RDG + Transient Memory Aliasing** | `RenderGraph` con pases + `GPUTimestampProfiler` | Falta *aliasing* de Render Targets transitorios en **MEM1/eDRAM** para no derramar ancho de banda a MEM2. |
| **Parallel RHI Command Lists** | `RHIPipelineCache` + `RenderQueuePBR` en Core 1 | Falta grabación paralela de **GX2 Display Lists** desde Core 0 y Core 2 (`GX2BeginDisplayListEx`). |
| **Texture Compression & Streaming** | `.wtex` / `.wcube` con soporte base BC1/BC3/BC5 en [`TextureLoaderGX2.hpp`](../include/Graphics/Texture/TextureLoaderGX2.hpp) | Falta ingesta hardware **BC1–BC5 + Macro-Tiling GX2** y `TextureStreamingPool` acotado en MEM2. |
| **Occlusion & Reverse-Z** | `OcclusionQueryPool` (Z-buffer software `64×36` en Wii U) | Faltan **Hardware Occlusion Queries (`GX2BeginOcclusionQuery`)** con Hi-Z y **Reverse-Z (`D32F`)**. |
| **Landscape, Foliage & HLOD** | `ProceduralMeshBuilder`, `MeshLODGroup`, `WorldChunkManager`, `.wmesh` v2 (`24 B` + Forsyth/Tipsify) | Falta terreno **Clipmap/QuadTree + Triplanar**, *Foliage Instancing* GPU y **HLODs / Impostors**. |
| **Lumen-lite / Reflection Captures** | `pbr_lightmap_gx2`, `LightProbeGrid` SH L2, IBL global | Faltan **Reflection Probes Parallax-Corrected**, **Niebla Volumétrica Froxel** y *Capsule Contact Shadows*. |
| **TSR / DRS / TAA** | FXAA 3.11 + FSR 1.0 (parcial) | Falta **Dynamic Resolution Scaling (DRS)** guiado por GPU timestamps + **TAA ligero** / RCAS 5-tap. |
| **World Partition & Async Streaming** | `WorldChunkManager` `.wchunk` + `VirtualFileSystem` | Falta streaming asíncrono *time-sliced* con *staging ring* GPU y *pipelined frame* (Sim $\parallel$ Render). |
| **Sequencer, NavMesh & Audio DSP** | `SplineCurve`, `NavGraph` (nodos), `AudioEngine3D`, `DisplayCompositor` base | Falta `Sequencer` cinemático, **NavMesh poligonal** + ragdolls, **ADPCM/DSP hardware** y multi-view DRC real. |
| **Unreal Insights & Editor** | `ResourceMonitor`, `DebugConsole`, `ObjectIdPicker`, `ComponentReflection` | Falta **Asset Cooker** unificado y **Live-Link Editor/Profiler** desde Windows conectado a Wii U por `engine_net`. |

---

## 3. Tablero Maestro de Seguimiento (`AAA-1.1` a `AAA-5.3`)

| ID | Fase | Capacidad / API Neleo | Librería DAG | Estado | Hito | Validación (SelfTest / Gate / QA) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **AAA-1.1** | Fase 1 | Compresión BC1/BC3/BC4/BC5 Hardware Nativa + Macro-Tiling GX2 (`GX2_TILE_MODE_2D_TILED_THIN1`) + `TextureStreamingPool` | `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-1.2** | Fase 1 | `MemoryPool::MEM1_eDRAM` y Aliasing de Render Targets Transitorios en `RenderGraph` | `engine_core` + `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-1.3** | Fase 1 | Grabación Paralela de Command Lists (`Neleo::CommandList` sobre `GX2BeginDisplayListEx` / `GX2CallDisplayList` en Core 0/2) | `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-1.4** | Fase 1 | Hardware Occlusion Queries (`GX2BeginOcclusionQuery` / `GX2SetCondRender` + Hi-Z) y Reverse-Z `D32F` | `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-1.5** | Fase 1 | Vectorización SoA con Paired Singles (PPC 750CL) en `TransformSystem`, `CullingSystem` y Skinning | `engine_core` + `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-2.1** | Fase 2 | `TerrainSystem` (Geometry Clipmaps / QuadTree LOD + *skirt stitching* + Triplanar Height-Blend) y `FoliageInstancer` GPU con Bayer 4×4 | `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-2.2** | Fase 2 | Reflection Probes Parallax-Corrected + Analytical Capsule Contact Shadows + Niebla Volumétrica Froxel / Aerial Perspective LUT | `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-2.3** | Fase 2 | `DynamicResolutionController` (DRS guiado por `GPUTimestampProfiler`) + TAA ligero / RCAS 5-tap | `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-2.4** | Fase 2 | Materiales Data-Driven (`MaterialTemplate` / `MaterialInstance` con UBO 256 B respetando `shader_budgets.json`) | `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-3.1** | Fase 3 | `WorldPartitionManager` (streaming asíncrono *time-sliced* con *staging ring* GPU) + HLODs / Impostors Octaédricos | `engine_core` + `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-3.2** | Fase 3 | Arquitectura *Pipelined Frame* (`RenderWorldSnapshot` DTO double-buffered Sim $\parallel$ Render) + ECS por celdas activas/dormidas | `engine_core` + `engine_framework` | **PENDIENTE** | — | — |
| **AAA-3.3** | Fase 3 | Sistema Modular de VFX (`Neleo::VFX` estilo Niagara-lite en Core 2 + `soft_particle_gx2`) | `engine_graphics` | **PENDIENTE** | — | — |
| **AAA-4.1** | Fase 4 | `DisplayCompositor` v2 Multi-View Asimétrico Real (TV 720p + GamePad DRC 480p independiente) + Fusión IMU + Audio DRC | `engine_graphics` + `engine_input` + `engine_audio` | **PENDIENTE** | — | — |
| **AAA-4.2** | Fase 4 | `Neleo::Sequencer` (pistas cinemáticas sobre `SplineCurve`, Morphs, Audio, LUT/DoF y triggers) | `engine_framework` | **PENDIENTE** | — | — |
| **AAA-4.3** | Fase 4 | NavMesh Poligonal (*funnel smoothing* Zero-Alloc + *Off-Mesh Links*) + Ragdolls XPBD, Vehículos y Flotabilidad | `engine_ai` + `engine_physics` | **PENDIENTE** | — | — |
| **AAA-4.4** | Fase 4 | Audio ADPCM DSP Hardware (`sndcore2`/AX) + Oclusión Acústica por Raycast + Mix Snapshots | `engine_audio` | **PENDIENTE** | — | — |
| **AAA-5.1** | Fase 5 | Asset Cooker Unificado (`tools/neleo_cooker.py`: `glTF -> .wmesh`, `PNG/EXR -> .wtex` BCn/Macro-Tiled, `WAV -> .waud` ADPCM) | `tools/` | **PENDIENTE** | — | — |
| **AAA-5.2** | Fase 5 | Live-Link Editor & Profiler estilo *Unreal Insights* (Windows x64 $\leftrightarrow$ Wii U por `engine_net`) | `engine_framework` + `engine_net` | **PENDIENTE** | — | — |
| **AAA-5.3** | Fase 5 | Gameplay Framework Data-Driven (`.wprefab`, Gameplay Tags por hash en compilación, diálogos/misiones) | `engine_core` + `engine_framework` | **PENDIENTE** | — | — |

---

## 4. Detalle Técnico por Fase

### Fase 1 — Dominio del Silicio (Ancho de Banda, eDRAM y Paralelismo)
*Objetivo: liberar entre 2× y 4× el presupuesto de GPU/CPU a 60 FPS antes de escalar la complejidad visual.*

- **`AAA-1.1` Texturas BCn + Macro-Tiling + Streaming Pool:** Extender `.wtex` a v2 con bloques BC1/BC3/BC4/BC5 y *swizzling* offline (`GX2_TILE_MODE_2D_TILED_THIN1`), con carga nativa `GL_COMPRESSED_*` en OpenGL 3.3 Core y `TextureStreamingPool` de presupuesto fijo en MEM2.
- **`AAA-1.2` Transient MEM1 / eDRAM Aliasing:** Exponer `MemoryPool::MEM1_eDRAM` en [`MemoryManager.hpp`](../include/Core/MemoryManager.hpp) y reutilizar memoria física entre Render Targets transitorios cuyo tiempo de vida (*firstPass..lastPass*) no se solape en `RenderGraph`.
- **`AAA-1.3` Command Lists Paralelas (`Neleo::CommandList`):** Grabación secundaria concurrente sobre `GX2BeginDisplayListEx` / `GX2CallDisplayList` desde Core 0 y Core 2 (y buffers diferidos en GL 3.3) para Shadow, Opaque y DRC.
- **`AAA-1.4` Hardware Occlusion Queries + Reverse-Z:** Sustituir en Wii U el rasterizador software `64×36` de `OcclusionQueryPool` por `GX2BeginOcclusionQuery` / `GX2SetCondRender` con Hi-Z y adoptar Reverse-Z (`near=1.0, far=0.0`, `GREATER_EQUAL`).
- **`AAA-1.5` Paired Singles SoA:** Vectorizar con `ps_madd` en PowerPC 750CL (y SSE2 en x64) los bucles calientes de `TransformSystem`, `CullingSystem` y skinning de esqueletos.

### Fase 2 — Renderizado AAA en 550 MHz (Calidad Visual Generacional)
*Objetivo: alcanzar densidad y acabado visual AAA respetando los techos de [`shader_budgets.json`](../assets/shaders/shader_budgets.json).*

- **`AAA-2.1` Terreno & Follaje:** `TerrainSystem` por Geometry Clipmaps / QuadTree LOD con *skirt stitching* y *Triplanar Height-Blending*; `FoliageInstancer` GPU con viento en Vertex Shader, interacción por radio y *Bayer 4×4 Dithered LOD Cross-Fade*.
- **`AAA-2.2` GI Híbrida & Atmósfera:** Reflection Probes *Parallax-Corrected* (mezcla de hasta 2 cubemaps locales), *Analytical Capsule Contact Shadows* y niebla volumétrica Froxel (`64×36×24`) + LUT de dispersión atmosférica.
- **`AAA-2.3` DRS + TAA/RCAS:** `DynamicResolutionController` guiado por `GPUTimestampProfiler` (ajuste dinámico 720p $\leftrightarrow$ 648p/576p) con reconstrucción RCAS 5-tap o TAA ligero con *neighborhood clamping* en eDRAM.
- **`AAA-2.4` Materiales Data-Driven:** Separar `MaterialTemplate` (shader especializado $\le 20$ GPRs, cero *uber-shaders*) de `MaterialInstance` serializable (UBO 256 B + handles de texturas).

### Fase 3 — Mundo Abierto, Streaming sin Cortes y Escala AAA
*Objetivo: mundos continuos sin pantallas de carga y máxima concurrencia Sim $\parallel$ Render.*

- **`AAA-3.1` World Partition & HLODs:** Evolucionar `WorldChunkManager` a `WorldPartitionManager` con cargas *time-sliced* y *Staging Ring Buffer* GPU acotado por frame, más HLODs / Impostors Octaédricos lejanos.
- **`AAA-3.2` Pipelined Frame:** `RenderWorldSnapshot` (DTO *double-buffered*) entre ECS y `engine_graphics` para simular el frame $N+1$ en Core 0/2 mientras Core 1 renderiza el frame $N$, con particionamiento de entidades activas vs. dormidas.
- **`AAA-3.3` Neleo::VFX:** Emisores data-driven por módulos (*Spawn, Curl Noise, Color/Scale Curve, Heightfield Collision, Ribbons*) simulados en Core 2 y dibujados con `soft_particle_gx2`.

### Fase 4 — Gameplay AAA, Cinemática, Audio DSP y Factor Wii U
*Objetivo: entregar APIs de producción de juego y explotar el hardware diferencial de Wii U.*

- **`AAA-4.1` Multi-View Asimétrico & IMU:** Segundo pase independiente en `DisplayCompositor` hacia GamePad DRC (`854×480`), fusión IMU (*gyro-aiming*) y ruteo de audio independiente al GamePad.
- **`AAA-4.2` Neleo::Sequencer:** Pistas cinemáticas sincronizadas sobre `SplineCurve`, Morph Targets, audio, subtítulos y cambios de LUT/DoF.
- **`AAA-4.3` NavMesh & Física Avanzada:** NavMesh poligonal cocinado offline con *funnel smoothing* Zero-Alloc y *Off-Mesh Links*, más ragdolls XPBD, vehículos por raycast y flotabilidad multipunto.
- **`AAA-4.4` Audio ADPCM DSP:** Decodificación ADPCM y buses de efectos en hardware AX (`sndcore2`), oclusión acústica por raycast y *Mix Snapshots*.

### Fase 5 — Productividad de Estudio, Cooker y Live-Link
*Objetivo: flujo de trabajo ágil en PC con validación instantánea en consola.*

- **`AAA-5.1` Asset Cooker Unificado:** `tools/neleo_cooker.py` para compilar `glTF 2.0 -> .wmesh`, `PNG/EXR -> .wtex` (BCn + macro-tiling) y `WAV -> .waud` (ADPCM) con validación de presupuestos por nivel.
- **`AAA-5.2` Live-Link Editor & Profiler:** Inspector en Windows x64 conectado por `engine_net` a Wii U para editar entidades, luces, materiales y CVars en vivo y visualizar líneas de tiempo Core 0/1/2 + GPU + MEM1/MEM2.
- **`AAA-5.3` Gameplay Framework Data-Driven:** `.wprefab` con herencia/overrides, Gameplay Tags por hash en compilación y sistema de misiones/diálogos data-driven.

---

## 5. Protocolo de Seguimiento y Cierre de Hitos

1. **Plan previo y aprobación:** Antes de editar código para cualquier ítem `AAA-X.Y`, presentar diagnóstico, causa raíz, diseño y lista de archivos al usuario.
2. **Validación automatizada:** Cada ítem incorpora pruebas Zero-Alloc en `EngineSelfTestSuite`, gate estático en `scripts/agent_harness.py check` (cuando proteja un invariante de silicio/arquitectura) y documentación Doxygen en `include/`.
3. **Compilación dual y auditoría:** Verificar `python scripts/agent_harness.py check`, `python scripts/agent_harness.py test`, `python scripts/agent_harness.py build --all` y `python scripts/agent_harness.py docs`, e invocar obligatoriamente a `graphics_code_reviewer` y `engine_clean_code_reviewer`.
4. **Actualización del tablero:** Al cerrar cada hito, marcar su estado como **IMPLEMENTADO** en este documento junto al número de hito y evidencia, y sincronizar [`CURRENT_STATE.md`](CURRENT_STATE.md), [`capacidades.md`](capacidades.md) y [`ANEXO_OPTIMIZACIONES_PENDIENTES.md`](../ANEXO_OPTIMIZACIONES_PENDIENTES.md).
5. **Invariantes estrictos:** Finales de línea **LF (0 CRLF)** en todo el repositorio y **prohibición absoluta de despliegues FTP autónomos**.
