# Suites QA (`G1`–`G15`), Gates y Límites de Silicio

---

## 1. Catálogo de Suites Gráficas (`G1`–`G15`)

| Suite | Enfoque Técnico |
| :---: | :--- |
| **G1** | Pipeline GX2/GL, Mipmaps (9 niveles), Z-Buffer 32F+HiZ, Wrap/Filtering |
| **G2** | PBR Cook-Torrance GGX, Normal Mapping TBN, luces Dir + Point + Spot |
| **G3** | Shadow Map 2-Pass (`1024×1024 D32F`) + PCF 3×3 / 5×5 |
| **G4** | Skybox Atlas 2D `3×2` + Agua Física + Reflexión Planar RTT (`640×360`) |
| **G5** | HDR `1280×720 RGBA16F` + Bloom Kawase 5-Tap (`320×192`) + ACES + Alpha |
| **G6** | Hardware Instancing (1,000 inst, Ring Buffer lock-free) + Frustum Culling + LOD |
| **G7** | Terreno Heightmap `48×48` + Ruido 3D + Partículas (128) + Toon NPR |
| **G8** | Ray Tracing GPU (BVH Stackless 12 esferas) + Render Scale `360p..720p` |
| **G9–G11** | Validación integral GEA 4.ª Ed. (Física XPBD/KCC, Animación/IK/Motion Matching, Audio/AI/Streaming `.wchunk`) |
| **G12** | RTR4 Ola 1: FXAA 3.11, Color Grading LUT 3D, Specular IBL Split-Sum, POM/Clearcoat/Cloth-SSS, BC5 |
| **G13** | RTR4 Ola 2: CSM 2-Cascadas + Texel Snapping, `SkinnedMesh` Shadow Casters, Poisson IGN, SSAO, Lightmaps UV2 |
| **G14** | RTR4 Ola 3: Dual-Kawase Bloom, DoF, Motion Blur, Cielo Atmosférico Rayleigh+Mie, God Rays, Soft Particles, SDF/Sobel |
| **G15** | RTR4 Olas 4 y 5: `.wmesh` v2, Morph Targets, Splines, Decals, Clustered Forward 64 luces, `SceneBVH`, `PortalCuller`, `OcclusionQueryPool`, `GPUTimestampProfiler`, `ObjectIdPicker` |

---

## 2. Los 19 Gates Estáticos (`agent_harness.py check`)

El *harness* verifica automáticamente en cada cambio:
- `CRLF_CHECK`, `CORE_HEADER_LEAKS`, `ZERO_SDL_SOURCE_REFS`, `ELF_SDL_SYMBOLS`, `WIN_DLL_CHECK`
- `GX2_INVARIANTS`, `GL_INVARIANTS`
- `COOKED_WMESH_CHECK`, `WTEX_MIPMAP_INTEGRITY`, `SHADER_BUDGET_CHECK`
- `LOCALIZATION_PARITY_CHECK`
- Guardas de arquitectura: `DEBUG_TOOLS_GUARDS`, `WORLD_CHUNK_GUARDS`, `SIMD_CONTAINERS_GUARDS`, `ANIMATION_4TH_ED_GUARDS`, `PHASE3_MOTION_ECS_GUARDS`, `PHASE5_PHYSICS_AUDIO_GUARDS`, `PHASE6_LIGHT_PROBE_GUARDS`, `RTR4_WAVE4_GUARDS`, `RTR4_WAVE5_GUARDS`.

Además, `EngineSelfTestSuite` ejecuta **103/103 pruebas** deterministas en tiempo de ejecución (`wiiu_demos.exe --selftest`).

---

## 3. Reglas de Oro del Silicio AMD Latte R700

1. **Sin `samplerCube` en CafeGLSL:** Usar Atlas 2D `3×2` (`SampleCubeAtlas()`) para evitar artefactos de la instrucción R600 `CUBE`.
2. **Escalón VSync 60→30 Hz:** Mantener el tiempo de frame por debajo de `16.67 ms` usando shaders especializados ($\le 16\text{–}22$ GPRs) y post-procesado a `640×360` o `320×180`.
3. **Guardas ProcUI:** Todo `GX2DrawDone()` debe protegerse con `Window::HasForeground() && !Window::IsExitingProcUI()`.
