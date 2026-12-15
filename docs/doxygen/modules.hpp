#pragma once

/**
 * @file modules.hpp
 * @brief Definición de los 8 módulos principales del grafo acíclico (DAG) de Neleo 3D Engine.
 */

/**
 * @defgroup engine_core engine_core — Núcleo, ECS, Memoria, SIMD, Espacial y Animación
 * @brief Base del DAG: ciclo de vida, PAL (Window/PlatformClock), contenedores Zero-Alloc,
 *        ECS orientado a datos, matemáticas SIMD, JobSystem SMP, VFS, serialización,
 *        estructuras espaciales (SceneBVH/PortalCuller) y animación esquelética / IK.
 */

/**
 * @defgroup engine_physics engine_physics — Colisiones, KCC, Cuerpos Rígidos XPBD y Tela
 * @brief Detección de colisiones (AABB/OBB SAT/SweepSphere CCD), SpatialHashGrid,
 *        Kinematic Character Controller (KCC-FSM), física XPBD y simulación de tela.
 */

/**
 * @defgroup engine_audio engine_audio — Audio 3D, Doppler, Reverb y Música Adaptativa
 * @brief Mezclador 3D (sndcore2 en Wii U / waveOut en Windows), atenuación espacial,
 *        efecto Doppler, reverberación Schroeder, sidechain ducking y AdaptiveMusicMixer.
 */

/**
 * @defgroup engine_input engine_input — Entrada HID, ActionMapping, Háptica y Teclado
 * @brief Abstracción unificada de VPAD/WPAD/XInput/teclado/ratón/táctil, pila de contextos,
 *        mapeo de acciones, retroalimentación háptica ADSR y teclado en pantalla.
 */

/**
 * @defgroup engine_ai engine_ai — Navegación NavGraph/A*, Steering, Behavior Trees y Percepción
 * @brief Grafos de navegación, búsqueda de caminos A* sin heap, comportamientos de dirección,
 *        árboles de comportamiento (Behavior Trees) y sistema de percepción sensorial.
 */

/**
 * @defgroup engine_graphics engine_graphics — Renderizado Dual GX2/OpenGL 3.3 Core, PBR, RHI y UI
 * @brief Pipeline gráfico dual AMD Latte GX2 / OpenGL 3.3 Core: RenderGraph, PBR Split-Sum,
 *        Clustered Forward (64 luces), CSM 2-Cascadas, SSAO, HDR/ACES/LUT 3D/FXAA,
 *        CinematicPostPass, OcclusionQueryPool, GPUTimestampProfiler, ObjectIdPicker, RHI y UIToolkit.
 */

/**
 * @defgroup engine_net engine_net — Red UDP/TCP, BitStream, Sesiones y Replicación
 * @brief Sockets no bloqueantes (nsysnet / ws2_32), serialización de bits Big-Endian,
 *        compresión Smallest-Three 32-bit, sesiones, replicación de entidades y predicción cliente.
 */

/**
 * @defgroup engine_framework engine_framework — Ciclo de Vida, Escenas 3D, HUD, Debug y SelfTest
 * @brief Orquestación de alto nivel: Engine, SceneManager, GameScene3D, ModalStack,
 *        HUDOverlay, ResourceMonitor, DebugConsole, DebugFreeCamera y EngineSelfTestSuite.
 */
