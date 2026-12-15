# Cooker de Activos, Shaders CafeGLSL y Despliegue

---

## 1. Cooker Universal de Modelos (`tools/cooker/cook_model.py`)

Convierte modelos **FBX (binario 7.x)** u **OBJ** y texturas **PNG** a formatos binarios alineados para DMA en GX2 (y convertidos automáticamente a Little-Endian al cargarse en OpenGL 3.3 Core):

| Extensión | Contenido | Detalles Técnicos |
| :--- | :--- | :--- |
| **`.wmesh`** | Geometría | v2 compacto (`24 B`/vértice con normales octaédricas `int16×2` y UVs `float16`) + optimización de caché de vértices (Tipsify/Forsyth) |
| **`.wskel`** | Esqueleto | Articulaciones ordenadas topológicamente ($padre < hijo$), `invBindPose` |
| **`.wanim`** | Animación | Pistas muestreadas con interpolación TRS en cuaterniones $SO(3)$ |
| **`.wtex`** | Textura | `RGBA8`, `BC1`, `BC3` o `BC5` con pirámide completa de mipmaps |

```powershell
python tools/cooker/cook_model.py models/dutch-house/source/soloport_props.fbx --name dutch_house_props --scale 0.05
```

---

## 2. Pipeline de Shaders CafeGLSL y Presupuestos

CMake **no compila los shaders automáticamente**. Si modificas `.vert` o `.frag` en `assets/shaders/`:

1. Compila los `.gsh` con `tools/CookShaders.py` o `glslcompiler.exe` (`tools/cafeglsl/`).
2. Actualiza los fallbacks embebidos en C++ con `tools/EmbedGsh.ps1 -Shader <nombre>`.
3. Verifica que todo `.gsh` cumpla los techos de GPRs y tamaño en `assets/shaders/shader_budgets.json` ejecutando:
   ```powershell
   python scripts/agent_harness.py check
   ```

!!! warning "Disciplina Anti-Uber-Shader"
    Está prohibido mezclar dominios incompatibles (PBR opaco, agua, terreno, NPR, UI 2D) mediante ramas `if (mode == ...)` en shaders de ruta caliente. Mantén variantes especializadas con $\le 16\text{–}22$ GPRs.

---

## 3. Depuración en Cemu y Despliegue en Wii U

- **Cemu ($\ge 2.0$):** Arrastra `build/wiiu_demos.wuhb` a la ventana de Cemu o ejecuta:
  ```powershell
  & "C:\Ruta\A\Cemu.exe" -g "g:\Mi unidad\wiiu_demo\build\wiiu_demos.wuhb"
  ```
- **Consola física Wii U (Aroma + FTii):** Solo bajo decisión explícita del desarrollador:
  ```powershell
  curl.exe -v -T build/wiiu_demos.wuhb ftp://<IP_CONSOLA>:21/fs/vol/external01/wiiu/apps/wiiu_demos.wuhb
  ```
