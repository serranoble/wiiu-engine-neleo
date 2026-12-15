# `engine_graphics` — Renderizado Dual GX2 / OpenGL 3.3 Core

`engine_graphics` implementa un pipeline moderno con paridad exacta entre **AMD Latte GX2 (Wii U)** y **OpenGL 3.3 Core (Windows x64)**, respetando presupuestos estrictos de GPRs y ancho de banda de MEM1/MEM2.

> **Referencia de API:** Consulta las clases y métodos completos en el módulo [`engine_graphics`](https://serranoble.github.io/wiiu-engine-neleo/api/group__engine__graphics.html).

---

## 1. Arquitectura del `RenderGraph` y Pases

```mermaid
flowchart LR
    CULL["Culling\n(SceneBVH / Portal / Occlusion)"] --> CLUST["ClusteredLightCuller\n(Core 2 CPU 16x8x16)"]
    CLUST --> CSM["ShadowMapRenderer\n(CSM 2-Cascadas D32F)"]
    CSM --> SSAO["SSAOPass\n(Half-Res + Bilateral)"]
    SSAO --> FWD["ForwardRenderer\n(PBR Especializado + Clustered)"]
    FWD --> DECAL["DecalSystem & SoftParticles"]
    DECAL --> HDR["PostProcessHDR\n(Dual-Kawase + ACES + LUT 3D + FXAA)"]
    HDR --> CIN["CinematicPostPass\n(DoF + Motion Blur + God Rays)"]
    CIN --> UI["Render2D / SDF / UIToolkit"]
```

---

## 2. PBR Especializado y Clustered Forward (64 Luces)

Para evitar la presión de registros (GPRs) en AMD Latte R700, los materiales se dividen en shaders especializados validados por `shader_budgets.json` (sin ramas `if (mode == ...)` en ruta caliente):

- **PBR Split-Sum:** BRDF Cook-Torrance GGX + IBL con LUT 2D `128×128` + *Specular AA*.
- **Variantes especializadas:** `pbr_clearcoat_gx2`, `pbr_cloth_sss_gx2`, `pbr_dir_pom_gx2` (Parallax Occlusion Mapping), `pbr_lightmap_gx2` (UV2 + `LightProbeGrid` SH L2).
- **`ClusteredLightCuller` (`include/Graphics/ClusteredLightCuller.hpp`):** Divide el frustum en `16×8×16 = 2048` clusters en Core 2 vía `JobSystem::ParallelFor`, soportando hasta **64 luces puntuales dinámicas** (`8` por cluster) empaquetadas en texturas `128×32 RGBA8` y `64×2 RGBA32F`.

---

## 3. Sombras, SSAO y Post-Procesado

- **CSM 2-Cascadas (`ShadowMapRendererGX2`):** Atlas `1024×512` (Wii U) / `2048×1024` (PC) con *Texel Snapping*, muestreo Poisson Disk rotado (IGN) y soporte para `SkinnedMesh` casters (`shadow_depth_skin_gx2`).
- **`SSAOPassGX2`:** Oclusión ambiental hemisférica a media resolución (`640×360`) con filtro bilateral separable.
- **`PostProcessHDRGX2`:** Render target `RGBA16F`, Bloom Dual-Kawase anti-firefly, *Tone Mapping* ACES, Color Grading mediante LUT 3D desenrollada (`256×16`) y **FXAA 3.11 Quality-Lite**.
- **`CinematicPostPassGX2`:** Depth of Field, Camera Motion Blur (reproyección desde Depth D32F), Screen-Space God Rays y contornos Sobel NPR.

---

## 4. Escalabilidad, Picking y Herramientas de Escena

- **`OcclusionQueryPool` (`include/Graphics/OcclusionQueryPool.hpp`):** 64 slots con doble buffer (1 frame de latencia): `GL_ANY_SAMPLES_PASSED` en OpenGL 3.3 y Z-buffer conservador por software `64×36` en Wii U GX2.
- **`GPUTimestampProfiler` (`include/Graphics/GPUTimestampProfiler.hpp`):** Mide microsegundos por pase del `RenderGraph` (`GL_TIMESTAMP` / `GX2GetRetiredTimeStamp`) y los expone en `ResourceMonitor`.
- **`ObjectIdPicker` (`include/Graphics/ObjectIdPicker.hpp`):** Pase dedicado a `320×180` (`object_id_gx2`, `PS_GPR=1`) para selección exacta con la pantalla táctil del Wii U GamePad o el ratón en Windows.
- **`DecalSystem` & `MorphTargetMesh`:** Decals proyectados sobre Depth D32F y mezcla de hasta 4 *morph targets* en Vertex Shader.
- **`ProceduralMeshBuilder`:** Primitivas (esfera, caja, plano, cilindro) más extrusión tubular y de cinta (`CreateSplineTube`, `CreateSplineRibbon`).
- **`Render2D` / `UIToolkit`:** Texto SDF/MSDF nítido a cualquier escala y componentes UI aislados del pase 3D.
