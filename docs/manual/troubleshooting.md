# Resolución de Problemas (*Troubleshooting*)

Guía rápida para diagnosticar y resolver los problemas más frecuentes al compilar, cocinar activos o ejecutar el motor.

---

## 1. Compilación y Toolchains

### Error: `devkitPro` o `WiiU.cmake` no encontrado
- Verifica que `DEVKITPRO` esté configurado (por defecto `C:/devkitPro` en Windows).
- Usa `python scripts/agent_harness.py build --all` para invocar automáticamente las rutas configuradas de `devkitPro` y `MinGW-w64`.

### Error de CRLF en `agent_harness.py check`
- Todos los archivos `.cpp`, `.hpp`, `.h`, `.c`, `.py`, `.md`, `.yml` deben usar **LF (`\n`)**.
- En VS Code, cambia `CRLF` → `LF` en la barra inferior derecha o ejecuta `git config core.autocrlf false`.

---

## 2. Gráficos (Wii U GX2 y Windows OpenGL 3.3 Core)

### Pantalla negra o estado corrupto al mezclar 3D y 2D
- **Causa:** Dibujar 2D fuera de un pase aislado o modificar el viewport sin restaurarlo.
- **Solución:** En `GameScene3D`, dibuja 3D exclusivamente dentro de `OnGameRender3D(renderer)` y 2D/UI dentro de `OnGameRenderHUD()`. `GameScene3D` aísla ambos pases automáticamente mediante `UI::ScopedUIPass`.

### Cuelgue o crash al salir de la aplicación en Wii U (`GX2DrawDone`)
- **Causa:** Llamar a `GX2DrawDone()` cuando ProcUI está en segundo plano o cerrándose.
- **Solución:** Protege siempre con `Window::HasForeground() && !Window::IsExitingProcUI()`.

### Error de `SHADER_BUDGET_CHECK` al modificar un `.gsh`
- **Causa:** El shader excede el presupuesto de tamaño o GPRs definido en `assets/shaders/shader_budgets.json`.
- **Solución:** Evita ramas `if (mode == ...)` en ruta caliente, precalcula invariantes fuera de bucles de luces y evita `pow()` con exponentes constantes o `length()` + división dentro del bucle.

---

## 3. Pipeline de Activos (`tools/cooker/`)

### El modelo no aparece o se ve invertido / sin normales
- Verifica que el archivo fue cocinado a `.wmesh` v2 y `.wtex` con `python tools/cooker/cook_model.py`.
- Revisa el parámetro `--scale` (muchos `.fbx` vienen en centímetros y requieren `--scale 0.01` o `0.05`).
- Ejecuta `python scripts/agent_harness.py check` para validar la integridad de `.wmesh` y mipmaps de `.wtex`.
