# Plan Maestro *Real-Time Rendering* (4.ª Ed.) — Neleo 3D Engine

**Línea base:** Hito 183 ([`CURRENT_STATE.md`](CURRENT_STATE.md)) — **Olas 1–5 COMPLETADAS**  
**Referencia canónica:** *Real-Time Rendering*, 4.ª Edición (Tomas Akenine-Möller, Eric Haines, Naty Hoffman et al., CRC Press, 2018)  
**Plataformas objetivo:** Nintendo Wii U (IBM Espresso PPC 750CL / AMD Latte GX2 / Cafe OS) y Windows x64 Nativo (Win32 WGL OpenGL 3.3 Core — 0 SDL2, 0 DLLs externas)

---

## 1. Restricciones del Silicio Wii U y Disciplina Multi-Plataforma

Toda técnica de *Real-Time Rendering* 4.ª Ed. debe pasar primero por el filtro real de hardware de Nintendo Wii U y mantener paridad limpia mediante Link-Time PAL con OpenGL 3.3 Core:

| Recurso | Nintendo Wii U (Espresso + Latte GX2) | Regla de Diseño en Neleo 3D |
| :--- | :--- | :--- |
| **GPU** | AMD Latte (Terascale 1 / R700 VLIW5 @ 550 MHz, 320 ALUs) | **Sin Compute Shaders, sin Tessellation HW moderna, sin Mesh Shaders ni Ray Tracing HW.** Geometry Shader es costoso (ring buffers); usar Vertex Instancing. |
| **GPRs y Wavefronts** | R700 asigna GPRs físicos por el peor camino del shader binario | Pixel Shaders especializados **<= 16–22 GPRs** ([`shader_budgets.json`](../assets/shaders/shader_budgets.json)). Prohibido agregar ramas `if (mode == ...)` de materiales incompatibles en ruta caliente. |
| **MEM1 vs MEM2** | **16 MB MEM1** ultrarrápida + **2 GB MEM2** (~12.8 GB/s) | Evitar G-Buffer MRT grueso (Deferred 4×RGBA16F). Usar **Forward / Clustered en CPU**, post-procesado a **1/2 o 1/4 de resolución** (`640×360` / `320×180`) y compresión **BC1/BC3/BC5**. |
| **CPU SMP** | IBM Espresso Tri-Core PPC 750CL @ 1.24 GHz (Paired Singles SIMD, L1D 32 B) | Aprovechar Core 2 vía `JobSystem` / `ECSConcurrentScheduler` para **Clustered Light Binning**, **Portal/BVH Culling** y evaluación de **Splines/LOD** en paralelo (Zero-Alloc). |
| **Paridad PAL** | Cafe OS + GX2 vs Win32 + OpenGL 3.3 Core | **0 SDL2**, **0 DLLs de terceros** en Windows, **Zero Hot Allocations** a 60 FPS y terminaciones estrictas **LF (0 CRLF)**. |

---

## 2. Auditoría del TOC Completo de RTR4 (Capítulos 1–24)

| Cap. | Capítulo RTR4 | Estado en Neleo (Hito 179) | Veredicto Silicio Wii U | Qué podemos agregar |
| :---: | :--- | :--- | :--- | :--- |
| **1–3** | Pipeline & GPU (2.1–3.10) | **Cubierto** (RHI GX2/GL3.3, `RenderGraph`, `DisplayCompositor`) | 3.6 Tessellation y 3.10 Compute: **N/A R700** | Mantener disciplina de pipeline y especialización de shaders. |
| **4** | Transforms (4.1–4.7) | **90%** (Matrices, Cuaterniones, Skinning GPU) | **Viable** | **4.5 Morph Targets / Blend Shapes** en Vertex Shader (hasta 4 targets). |
| **5** | Shading Basics (5.1–5.6) | **85%** (Forward, Alpha-Cutout, Back-to-Front, sRGB) | **Viable** | **5.4 FXAA 3.11 Quality-Lite** en post-procesado; **Alpha-to-Coverage** / OIT ligera. |
| **6** | Texturing (6.1–6.9) | **80%** (Mipmaps, Aniso 16×, Wrap/Clamp/Mirror, Normal/Bump TBN, Ruido 3D) | **Viable** | **6.2 Compresión BC1/BC3/BC5** + mipmaps en `.wtex`, **6.8 Parallax Occlusion Mapping (POM)** especializado, **6.9 Textured/Projected Lights**. |
| **7** | Shadows (7.1–7.10) | **75%** (Shadow Map 1024² D32F, PCF 3×3/5×5, Slope Bias) | 7.9 Irregular Z-Buffer: **N/A** | **7.4 CSM real de 2 cascadas en GPU** + **sombras de `SkinnedMesh`**, **7.5/7.6 Poisson Disk rotado (IGN)**, **7.7 VSM/ESM** filtrable. |
| **8** | Light and Color (8.1–8.2) | **90%** (`PostProcessHDRGX2` RGBA16F, ACES/Reinhard, exposición) | **Viable** | **LUT 3D de color grading** (`16³` desenrollada `256×16`) y auto-exposición iterativa sin Compute. |
| **9** | Physically Based Shading (9.1–9.13) | **70%** (Cook-Torrance GGX + Smith + Schlick, variantes `.gsh`) | 9.11 Wave Optics: **N/A** | **9.9 Subsurface Scattering** (Wrap + Thickness), **9.10 Cloth/Sheen** (Charlie), **9.12 Layered Materials (Clearcoat)**, **9.13 Specular AA** (`dFdx/dFdy`). |
| **10** | Local Illumination (10.1–10.7) | **65%** (IBL aproximado desde cubemap/atlas + SH L2 `LightProbeGrid`) | **Viable** | **10.1 Area Lights** (*Representative Point* esfera/tubo), **10.5 Specular IBL Split-Sum real** (Prefiltered Mips + **BRDF LUT 2D `128×128`**). |
| **11** | Global Illumination (11.1–11.7) | **45%** (`LightProbeGrid` SH L2 + Raytracing BVH en G8) | Voxel Cone Tracing / GI dinámico completo: **N/A** | **11.3 SSAO / GTAO-Lite** a 1/2 o 1/4 res con blur bilateral, **11.5 Baked Lightmaps UV2** + interpolación trilineal de probes. |
| **12** | Image-Space Effects (12.1–12.5) | **45%** (Bloom Kawase + Vignette) | **Viable (a 1/2–1/4 res)** | **12.3 Dual-Kawase Bloom** anti-firefly (Karis average) + Lens Flare ghosts, **12.4 Depth of Field** (CoC + half-res), **12.5 Camera Motion Blur** (desde Depth D32F). |
| **13** | Beyond Polygons (13.1–13.10) | **75%** (Skybox, Billboards, `ParticleSystem3D`) | 13.4 Light Fields / 13.10 Voxels masivos: **N/A** | **13.6 Impostors / Octahedral Billboards** para LOD lejano, **13.8 Soft Particles** leyendo Depth D32F. |
| **14** | Volumetric & Translucency (14.1–14.8) | **30%** (Niebla altura/exp, agua + Beer-Lambert + vidrio Snell) | Raymarching volumétrico 3D pesado: **N/A** | **14.2 Screen-Space God Rays** (radial blur 1/4 res), **14.4 Cielo Atmosférico Rayleigh+Mie** analítico, **14.5/14.6 Translucidez de follaje/piel**. |
| **15** | Non-Photorealistic Rendering (15.1–15.5) | **50%** (Toon 4-bandas + outline simple en G7) | **Viable** | **15.2 Outlines Screen-Space** (Sobel en Depth+Normal), **15.3 Hatching/Gooch**, **15.5 Texto SDF/MSDF** nítido a cualquier escala en 2D/3D. |
| **16** | Polygonal Techniques (16.1–16.6) | **45%** (`StaticMesh` `.wmesh`, `ProceduralMeshBuilder`) | **Viable (offline + runtime)** | **16.4 Vertex Cache Optimization** (Forsyth/Tipsify en cooker), **16.6 Compresión de vértices** (Normales Octaédricas 16-bit + UVs `float16`). |
| **17** | Curves & Curved Surfaces (17.1–17.6) | **15%** (Solo primitivas + terreno heightmap) | 17.5–17.6 Subdivision/Tessellation HW: **N/A** | **17.1–17.2 Curvas Bézier / Catmull-Rom** y mallas extruidas (caminos, ríos, cables, trayectorias) en CPU. |
| **18** | Pipeline Optimization (18.1–18.5) | **85%** (`EngineProfiler` CPU, `TierBudgetProfile`, `JobSystem`) | **Viable** | **18.1–18.3 GPU Timestamp Queries** (`GX2Query` / `GL_TIME_ELAPSED`) en `ResourceMonitor` por pase del `RenderGraph`. |
| **19** | Acceleration Algorithms (19.1–19.10) | **60%** (`ViewFrustum`, `MeshLODGroup`, Instancing HW) | **Viable** | **19.1 BVH/Octree de escena**, **19.5 Portal Culling**, **19.7 Occlusion Culling** (`GX2` Occlusion Queries con 1 frame de latencia). |
| **20** | Efficient Shading (20.1–20.6) | **20%** (Forward clásico hasta 8 point lights) | 20.1 Deferred gordo / 20.5 Deferred Texturing: **N/A MEM1** | **20.2 Projected Box Decals** (sobre Depth D32F en Forward), **20.4 Clustered Forward en CPU** (`8×6×8` en Core 2 para **32–64 luces dinámicas**). |
| **21** | Virtual & Augmented Reality (21.1–21.4) | **0%** | **N/A Wii U** (sin HMD 90–120 Hz) | Fuera de alcance para hardware Wii U. |
| **22** | Intersection Test Methods (22.1–22.16) | **85%** (Ray/Sphere/AABB/OBB/Tri, BVH, Frustum en `engine_physics` + G8) | **Viable** | **22.1 GPU Object-ID Picking** (ideal para pantalla táctil del Wii U GamePad) + pruebas Triangle/Box y 3 Planos. |
| **23–24** | Graphics Hardware & Future | Referencia de arquitectura | Aplicado (disciplina R700/MEM1) | — |

---

## 3. Plan Maestro en 5 Olas (Roadmap RTR4-WiiU)

### Ola 1 — Calidad de Imagen Base, Compresión BCn y PBR Split-Sum (Cap. 5, 6, 8, 9, 10)
*Objetivo: elevar fidelidad de materiales y nitidez visual reduciendo simultáneamente el ancho de banda en MEM2.*

1. **Bloque 1A — FXAA 3.11 Quality-Lite (Cap. 5.4) + Color Grading LUT `16³` (Cap. 8.2):**
   - Shader especializado `postprocess_fxaa_gx2.frag` / `.gsh` (`<= 14 GPRs`), ejecutado tras el tone mapping en [`PostProcessHDRGX2`](../include/Graphics/PostProcessHDRGX2.hpp) (y par GL 3.3).
   - Color Grading mediante LUT 2D desenrollada `256×16` (16 KB) generada proceduralmente o cargada por `TextureLoader`.
2. **Bloque 1B — Specular IBL Split-Sum Real (Cap. 10.5) + Specular AA (Cap. 9.13):**
   - Generador en inicialización `CreateProceduralBRDFLUT` (`128×128`, 64 KB) sin asignaciones en bucle caliente.
   - Integración de `uBrdfLUT` y varianza de normal por derivadas `dFdx/dFdy` (Kaplanyan/Toksvig ligero) en `pbr_template_gx2.frag` y `ForwardRendererGL.cpp` respetando `shader_budgets.json`.
3. **Bloque 1C — Variantes PBR Especializadas (Cap. 6.8, 9.9–9.12, 10.1):**
   - Nuevos shaders especializados: `pbr_dir_pom_gx2` (`<= 20 GPRs`, Parallax Occlusion Mapping), `pbr_clearcoat_gx2` (`<= 20 GPRs`, capa dieléctrica sobre base PBR) y `pbr_cloth_sss_gx2` (`<= 18 GPRs`, sheen Charlie + wrap/thickness SSS).
   - Aproximación *Representative Point* para luces de área esféricas en [`MaterialSystem.hpp`](../include/Graphics/MaterialSystem.hpp) y `LightBlockUBO`.
4. **Bloque 1D — Compresión Hardware BC5 + Mipmaps `.wtex` + Escena QA `G12`:**
   - Soporte `BC5` (`GX2_SURFACE_FORMAT_UNORM_BC5` / `GL_COMPRESSED_RG_RGTC2`) y cadena de mipmaps en `.wtex`.
   - Pruebas `EngineSelfTestSuite` + Escena QA interactiva **G12 (`SceneQA_RTR4_MaterialsAA`)**.

### Ola 2 — Sombras de Producción e Iluminación Indirecta (Cap. 7, 11)
*Objetivo: llevar sombras e iluminación indirecta a estándar de producción comercial de consola.*

1. **CSM Real de 2 Cascadas en GPU + Texel Snapping (Cap. 7.4):**
   - Atlas de 2 cascadas (`1024×512` Wii U / `2048×1024` PC) en [`ShadowMapRendererGX2`](../include/Graphics/ShadowMapRendererGX2.hpp) conectado a [`ShadowSystem.hpp`](../include/Graphics/ShadowSystem.hpp).
2. **Proyección de Sombras desde `SkinnedMesh` (Cap. 7.4):**
   - Shader `shadow_depth_skin_gx2.gsh` (`<= 8 GPRs`, Null PS) y `RenderSkinnedCaster(...)`.
3. **PCF Poisson Disk Rotado (IGN) + VSM Opcional (Cap. 7.5–7.7):**
   - Muestreo Poisson 8-tap con rotación por pixel (*Interleaved Gradient Noise*).
4. **SSAO / GTAO-Lite a 1/2 o 1/4 de Resolución (Cap. 11.3):**
   - `SSAOPassGX2` (+ GL 3.3): lee Depth D32F, evalúa 8 muestras hemisféricas rotadas en `640×360` (`R8_UNORM`) + blur bilateral separable 5-tap (`<= 16 GPRs`).
5. **Baked Lightmaps UV2 + Interpolación Trilineal de `LightProbeGrid` (Cap. 11.5):**
   - Canal UV2 en [`StaticMesh.hpp`](../include/Graphics/Mesh/StaticMesh.hpp) + shader `pbr_lightmap_gx2.gsh` (`<= 16 GPRs`).
   - Validación en **Suite G13 (`SceneQA_RTR4_ShadowsSSAO`)**.

### Ola 3 — Post-Procesado Cinematográfico, Atmósfera y NPR/SDF (Cap. 12, 13, 14, 15)
*Objetivo: efectos de cámara, atmósfera dinámica y renderizado estilizado/UI vectorial.*

1. **Dual-Kawase Bloom Anti-Firefly + Depth of Field + Camera Motion Blur (Cap. 12.3–12.5):**
   - Promedio Karis en primer downsample; reproyección de cámara desde Depth D32F (6 taps); DoF half-res (`640×360`).
2. **Cielo Atmosférico Rayleigh+Mie + Screen-Space God Rays + Soft Particles (Cap. 13.8, 14.2, 14.4):**
   - `AtmosphericSkyPass` (`skydome_atmo_gx2.gsh`, `<= 16 GPRs`), `GodRaysPass` a `320×180`, y fade suave contra profundidad en [`ParticleSystem3D.hpp`](../include/Graphics/ParticleSystem3D.hpp).
3. **Texto SDF/MSDF (Cap. 15.5) y Outlines Screen-Space Sobel (Cap. 15.2):**
   - Modo SDF en `ui2d_gx2.frag` (`<= 8 GPRs`) y pase Sobel opcional sobre Depth+Normal.
   - Validación en **Suite G14 (`SceneQA_RTR4_AtmoPostNPR`)**.

### Ola 4 — Geometría Compacta, Morph Targets, Curvas y Decals (Cap. 4.5, 16, 17, 20.2)
*Objetivo: reducir ancho de banda de vértices y añadir herramientas de detalle geométrico y de escena.*

1. **Formato `.wmesh` v2 Comprimido y Optimizado para Vertex Cache (Cap. 16.4, 16.6):**
   - Reordenamiento Forsyth/Tipsify en cooker (`tools/cooker`) + normales octaédricas `int16×2` y UVs `float16`.
2. **Morph Targets / Blend Shapes (Cap. 4.5):**
   - Mezcla de hasta 4 morph targets en Vertex Shader sin alocaciones en caliente.
3. **Curvas Paramétricas Bézier / Catmull-Rom (Cap. 17.1–17.2):**
   - `SplineCurve` en `engine_core` + extrusión tubular/cinta en [`ProceduralMeshBuilder.hpp`](../include/Graphics/Mesh/ProceduralMeshBuilder.hpp).
4. **Projected Box Decals en Forward (Cap. 20.2):**
   - `DecalSystem` con pool fijo Zero-Alloc (64–128 decals) reconstruyendo posición desde Depth D32F (`decal_gx2.gsh`, `<= 14 GPRs`).

### Ola 5 — Escalabilidad Masiva: Clustered Forward en CPU, Occlusion Culling y GPU Profiler (Cap. 18, 19, 20.4, 22.1) — **COMPLETADA (Hito 183)**
*Objetivo: romper el techo de luces dinámicas y draw calls usando Espresso Core 2 y queries de hardware.*

1. **Clustered Forward Lighting en CPU Core 2 (Cap. 20.4):**
   - `ClusteredLightCuller` (`8×6×8` = 384 clusters) ejecutado en paralelo vía `JobSystem::ParallelFor` (`grainSize = 32` = 32 B L1D), empaquetado a `64×12 RGBA8` + `64×2 RGBA32F` para soportar **64 luces dinámicas** manteniendo `14 PS_GPR <= 18` (`pbr_clustered_gx2.gsh`).
2. **Occlusion Culling + Portal Culling + BVH de Escena (Cap. 19.1, 19.5, 19.7):**
   - `SceneBVH` (32 B/nodo, 256 objetos), `PortalCuller` (16 celdas / 32 portales) y `OcclusionQueryPool` PAL con 1 frame de latencia (SW Z-buffer `64×36` en Wii U GX2 / `GL_ANY_SAMPLES_PASSED` en OpenGL 3.3 Core).
3. **GPU Timestamp Profiling (Cap. 18.1–18.3) y GPU Object-ID Picking (Cap. 22.1):**
   - `GPUTimestampProfiler` PAL por pase de [`RenderGraph.hpp`](../include/Graphics/RenderGraph.hpp) en `ResourceMonitor` y `ObjectIdPicker` (`320×180`, `object_id_gx2.gsh` `PS_GPR=1`, `RGBA8` RG8 en GX2 / `GL_R16UI` en GL 3.3) para entrada táctil del GamePad y mouse.
   - Validación de Olas 4 y 5 en **Suite G15 (`SceneQA_RTR4_ClusteredDecals`)**.

---

## 4. Protocolo Obligatorio de Validación por Ola

1. **Presupuestos y Reglas:** Todo nuevo `.gsh` debe registrarse en [`shader_budgets.json`](../assets/shaders/shader_budgets.json) y pasar `SHADER_BUDGET_CHECK` junto con los demás gates de `scripts/agent_harness.py check` (0 SDL2, 0 CRLF, DAG de 8 librerías).
2. **Pruebas Automatizadas:** Cada subsistema nuevo incorpora pruebas Zero-Alloc en `EngineSelfTestSuite` ([`ENGINE_VALIDATION_PLAN.md`](ENGINE_VALIDATION_PLAN.md)).
3. **Compilación Dual y Auditoría:** Verificación en Wii U + Windows x64 (`python scripts/agent_harness.py build --all`) y auditoría obligatoria con `graphics_code_reviewer` y `engine_clean_code_reviewer`.
4. **Prohibición FTP Autónoma:** Nunca subir binarios a la consola sin orden explícita del usuario.
