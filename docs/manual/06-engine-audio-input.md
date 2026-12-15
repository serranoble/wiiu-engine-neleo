# `engine_audio` y `engine_input` — Audio 3D y Entrada Unificada

Ambas librerías abstraen el hardware nativo de Wii U y Windows x64 bajo APIs deterministas y sin asignaciones dinámicas.

---

## 1. `engine_audio` — Audio Espacial 3D y Música Adaptativa

- **`AudioEngine3D` (`include/Audio/AudioEngine3D.hpp`):**
  - Hasta **128 voces virtuales / 32 voces físicas** mezcladas a 48 kHz (`sndcore2`/AX en Wii U y `waveOut` en Windows).
  - **Espacialización 3D:** Atenuación por distancia, paneo azimutal, filtro paso-bajo (LPF) por oclusión y **efecto Doppler físico** ($c = 343.0\text{ m/s}$).
  - **Buses y efectos:** Buses `Master`, `BGM`, `SFX`, `Ambience` con **Sidechain Ducking** automático y **reverberación estéreo Schroeder** en búfer circular estático.
- **`AudioManager`:** Streaming de música de fondo (BGM) con presupuesto acotado ($\le 256\text{ KB}$).
- **`AdaptiveMusicMixer` (`include/Audio/AdaptiveMusicMixer.hpp`):** Mezclador *lock-free* y Zero-Alloc de hasta **4 stems** PCM estéreo sincronizados por cursor de muestra, con transiciones cuantizadas al pulso o compás:

```cpp
Neleo::AdaptiveMusicMixer mixer;
mixer.Configure(48000u, 128.0f, 4u); // 48 kHz, 128 BPM, 4/4
mixer.SetStemBuffer(0u, baseStemPcm, frameCount, 1.0f);
mixer.SetStemBuffer(1u, combatStemPcm, frameCount, 0.0f);
mixer.SetPlaying(true);

// Al entrar en combate, sube el stem 1 sincronizado al siguiente compás:
mixer.QueueStemGainOnNextBar(1u, 1.0f, 0.5f);
```

---

## 2. `engine_input` — HID Unificado, Contextos y Háptica

- **`InputManager` (`include/Input/InputManager.hpp`):** Unifica **Wii U GamePad (VPAD)**, **Pro Controller / Wiimote (WPAD)** y **Windows XInput + teclado + ratón + táctil**.
- **`ActionMapping` & `InputContextStack` (`include/Input/InputContextStack.hpp`):** Mapeo de acciones lógicas con prioridad por pila de contextos (ej. `Gameplay` $\rightarrow$ `PauseMenu` $\rightarrow$ `DebugConsole`).
- **`RumbleManager`:** Envolventes hápticas **ADSR** en GamePad/Pro Controller y mandos XInput.
- **`SoftwareKeyboard`:** Teclado nativo `nn::swkbd` en Wii U (con pantalla táctil calibrada) y entrada equivalente en Windows.
