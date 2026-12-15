# `engine_framework` — Escenas, Ciclo de Vida, HUD y Debug

`engine_framework` es la capa superior que orquesta las 7 librerías anteriores y expone el punto de entrada para cualquier juego.

---

## 1. `Engine` y `SceneManager`

- **`Engine` (`include/Core/Engine.hpp`):** Inicializa ventana, gráficos, audio, entrada y ejecuta el bucle principal. Admite inyectar directamente tu escena inicial:
  ```cpp
  Neleo::Engine engine;
  if (engine.Init(std::make_unique<MiEscenaInicial>())) {
      engine.Run();
  }
  ```
- **`SceneManager` & `ModalStack`:** Transiciones entre escenas y pila de menús modales (pausa, opciones) desacopladas por fábricas.

---

## 2. `GameScene3D` (*Template Method*)

[`GameScene3D`](09-tutorial-primer-juego.md) automatiza:
1. Creación y destrucción RAII del `GX2DepthBuffer` / FBO y estado de contexto.
2. Carga asíncrona en Core 2 (`LoadAsync()`) antes de `OnGameInit()`.
3. Orquestación separada de pases: `OnGameRender3D(renderer)` $\rightarrow$ `OnGameRenderDebug3D()` $\rightarrow$ `OnGameRenderHUD()`.
4. Drenado seguro de GPU (`GX2DrawDone()` protegido por `Window::HasForeground() && !Window::IsExitingProcUI()`).

---

## 3. Herramientas de Diagnóstico y `EngineSelfTestSuite`

- **`ResourceMonitor` & `HUDOverlay`:** OSD en tiempo real con FPS, uso de memoria, métricas CPU y tiempos GPU por pase de `GPUTimestampProfiler`.
- **`DebugFreeCamera`:** Cámara libre tipo *fly-cam* para inspección de niveles.
- **`DebugConsole`:** Consola interactiva para consultar y modificar `CVarRegistry` en caliente.
- **`ScreenshotCapture`:** Captura de pantalla directa a formato `.tga` sin dependencias externas.
- **`EngineSelfTestSuite`:** Orquestador unificado con **103/103 pruebas automatizadas** Zero-Alloc ejecutables desde el menú o con `wiiu_demos.exe --selftest`.
