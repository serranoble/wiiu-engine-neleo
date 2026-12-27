#pragma once

/**
 * @file GameScene3D.hpp
 * @ingroup engine_framework
 * @brief Escena base 3D con mundo ECS, cámara orbital y ciclo de renderizado integrado.
 */

#include "Scene/IScene.hpp"
#include "Graphics/Color.hpp"
#include "Graphics/Math3D.hpp"
#include "Core/ResourceHandle.hpp"
#include "Core/ECS/ECSWorld.hpp"
#include "Core/ECS/Systems/OrbitCameraSystem.hpp"
#include "Framework/Debug/DebugFreeCamera.hpp"
#include "Graphics/ForwardRendererGX2.hpp"
#include "Graphics/PostProcessHDRGX2.hpp"
#include "Graphics/ShadowMapRendererGX2.hpp"
#include "Graphics/ShadowSystem.hpp"
#include "Graphics/Texture/TextureLoaderGX2.hpp"
#include "Graphics/DebugDraw3D.hpp"
#include "Graphics/UI/UIToolkit.hpp"
#include <cstddef>
#include <cstdint>
#include <string_view>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/surface.h>
#include <gx2/context.h>
#else
struct GX2ContextState;
#endif

namespace Neleo {

/**
 * @brief Clase base reusable para escenas y videojuegos 3D en la arquitectura del motor.
 * 
 * @author Wii U Game Engine Architecture Team
 * @date Noviembre 2026 (Hito 119)
 * 
 * @par Fundamentos de Arquitectura de Motor (Jason Gregory):
 * - **Jason Gregory** (*Game Engine Architecture*, 3ª Edición, Cap. 14 "Gameplay Foundation Systems" &
 *   Cap. 14.5 "User Interface & Render Loop Orchestration").
 * - **Erich Gamma et al.** (*Design Patterns*, "Template Method Pattern").
 * - **Bjarne Stroustrup** (*The C++ Programming Language*, 4ª Ed., "RAII & Resource Ownership").
 * 
 * @par Invariantes de Silicio Garantizadas:
 * 1. **Gestión RAII de Hardware GX2:** Creación, registro y destrucción determinista del búfer de profundidad
 *    `GX2DepthBuffer` (1280x720, `D24_S8`, eDRAM @ 560 GB/s) y `GX2ContextState` alineado estrictamente a 256 bytes.
 * 2. **Orquestación de Pases de Renderizado:**
 *    - **Pase 3D:** Activa `ForwardRendererGX2::BeginFrame / EndFrame` delegando en `OnGameRender3D(renderer)`.
 *    - **Pase 2D Aislado:** Activa `UI::ScopedUIPass` configurando estados de mezcla alfa y viewport antes de invocar
 *      secuencialmente `OnGameRenderDebug3D()` (dibujo wireframe de colisiones) y `OnGameRenderHUD()` (interfaz de usuario).
 * 3. **Cero Alocaciones Dinámicas:** Telemetría integrada a 60 FPS fijos sin sobrecoste de heap en el bucle principal.
 * 4. **Drenado Seguro de GPU:** Ejecuta `GX2DrawDone()` protegido por `ProcUIIsRunning() && ProcUIInForeground()`
 *    antes de destruir cualquier recurso de silicio.
 */
class GameScene3D : public IScene {
public:
    /**
     * @brief Constructor por defecto. Inicializa estructuras de telemetría y cámara orbital.
     */
    GameScene3D();

    /**
     * @brief Destructor virtual. Destruye automáticamente el pipeline de silicio mediante RAII.
     */
    ~GameScene3D() override;

    // Regla de los 5 (Rule of Five): Clases administradoras de silicio no son copiables ni movibles.
    GameScene3D(const GameScene3D&) = delete;
    GameScene3D& operator=(const GameScene3D&) = delete;
    GameScene3D(GameScene3D&&) = delete;
    GameScene3D& operator=(GameScene3D&&) = delete;

    /**
     * @brief Ciclo de entrada a la escena (Template Method de IScene).
     * 
     * Inicializa el pipeline de hardware GX2 (`InitGX2Pipeline`) e invoca el hook `OnGameInit()`.
     */
    void OnEnter() override;

    /**
     * @brief Ciclo de salida de la escena (Template Method de IScene).
     * 
     * Invoca el hook de limpieza derivado `OnGameExit()` y purga el pipeline de silicio (`DestroyGX2Pipeline`).
     */
    void OnExit() override;

    /**
     * @brief Actualización por frame a 60 Hz.
     * 
     * Calcula métricas de telemetría (FPS y FrameTime) y delega la lógica de juego a `OnGameUpdate(dt)`.
     * @param dt Delta time en segundos transcurridos desde el último fotograma (~0.0166s a 60 FPS).
     */
    void Update(float dt) override;

    /**
     * @brief Renderizado por frame delegando en pases de hardware.
     * 
     * Orquesta la configuración de render targets, limpia color y profundidad, prepara `DebugDraw3D`,
     * ejecuta el pase 3D (`OnGameRender3D`) y posteriormente el pase de UI/Debug (`OnGameRenderDebug3D` + `OnGameRenderHUD`).
     */
    void Render() override;

    /**
     * @brief Indica si la escena opera en modo GX2 de silicio puro sobre hardware Wii U.
     * @return true en compilaciones para Nintendo Wii U; false en fallback software.
     */
    [[nodiscard]] bool IsPureGX2() const noexcept override {
#if defined(__WIIU__) || defined(__wiiu__)
        return true;
#else
        return false;
#endif
    }

    /**
     * @brief Indica si la escena limpia el framebuffer directamente.
     * @return true en Wii U (GX2ClearColor y GX2ClearDepthStencilEx), false en otros backends.
     */
    [[nodiscard]] bool ClearsFramebuffer() const noexcept override {
#if defined(__WIIU__) || defined(__wiiu__)
        return true;
#else
        return false;
#endif
    }

    // =========================================================================
    // HOOKS POLIMÓRFICOS VIRTUALES PARA JUEGOS Y NIVELES DERIVADOS
    // =========================================================================

    /**
     * @brief Inicialización de la lógica del juego, carga de mallas y poblamiento del mundo ECS.
     * Invocado inmediatamente después de que el pipeline de silicio GX2 esté activo.
     */
    virtual void OnGameInit() = 0;

    /**
     * @brief Limpieza de recursos específicos del juego (mallas, texturas, pooling de entidades).
     * Invocado antes de la destrucción del pipeline de silicio.
     */
    virtual void OnGameExit() {}

    /**
     * @brief Bucle de actualización de física, cinemática, inputs y estados de juego derivados.
     * @param dt Delta time en segundos.
     */
    virtual void OnGameUpdate(float dt) = 0;

    /**
     * @brief Pase de renderizado de geometría 3D con Z-Buffer activo en silicio Latte.
     * 
     * Invocado entre `ForwardRendererGX2::BeginFrame` y `EndFrame`.
     * @param renderer Referencia al subsistema `ForwardRendererGX2`.
     */
    virtual void OnGameRender3D(ForwardRendererGX2& renderer) = 0;

    /**
     * @brief Pase de renderizado de depuración visual 3D (wireframes de colisión, triggers, rayos).
     * 
     * Invocado dentro de `UI::ScopedUIPass`. Debe utilizar los métodos estáticos de `DebugDraw3D`.
     */
    virtual void OnGameRenderDebug3D() {}

    /**
     * @brief Pase de renderizado de la interfaz de usuario 2D (paneles, botones, barras de vida, telemetría).
     * 
     * Invocado dentro de `UI::ScopedUIPass` con proyección ortográfica exacta a 1280x720.
     */
    virtual void OnGameRenderHUD() {}

    /**
     * @brief Pase opcional de proyección de sombras en el atlas CSM activo.
     * @param shadowRenderer Referencia al renderizador de sombras hardware.
     * @param cascadeIndex Índice de cascada CSM (0=cercana, 1=media/lejana).
     * @param cascadeFrustum Frustum ortográfico de la cascada para culling.
     */
    virtual void OnGameRenderShadowCasters(ShadowMapRendererGX2& shadowRenderer,
                                           uint32_t cascadeIndex,
                                           const ViewFrustum& cascadeFrustum) {
        (void)shadowRenderer; (void)cascadeIndex; (void)cascadeFrustum;
    }

    /**
     * @brief Pase opcional de decals proyectados sobre el buffer de profundidad de escena.
     * @param renderer Renderizador forward activo.
     * @param sceneDepthTex Textura de profundidad muestrable de la escena.
     */
    virtual void OnGameRenderDecals(ForwardRendererGX2& renderer, GX2Texture* sceneDepthTex) {
        (void)renderer; (void)sceneDepthTex;
    }

    /**
     * @brief Pase opcional de partículas suaves y geometría transparente tras el pase opaco.
     * @param renderer Renderizador forward activo.
     * @param sceneDepthTex Textura de profundidad muestrable de la escena.
     */
    virtual void OnGameRenderTransparents(ForwardRendererGX2& renderer, GX2Texture* sceneDepthTex) {
        (void)renderer; (void)sceneDepthTex;
    }

    /**
     * @brief Activa o desactiva el pipeline HDR multipase (niebla atmosférica, SSAO, bloom, ACES, LUT y FXAA).
     * @param enabled true para habilitar el renderizado HDR.
     * @param hdrFormat Formato del buffer HDR (por defecto `R11G11B10_Float` para ahorrar 50% de eDRAM).
     * @param useActiveTierResolution Si es true, utiliza la resolución del PlatformTier activo (960x540 en Wii U, 1280x720 en PC).
     * @return true si el estado quedó activo correctamente.
     */
    bool SetHDRPipelineEnabled(bool enabled,
                               Graphics::RenderTargetFormat hdrFormat = Graphics::RenderTargetFormat::R11G11B10_Float,
                               bool useActiveTierResolution = true);

    /** @brief Indica si el pipeline HDR multipase está activo y listo. @return true si está activo. */
    [[nodiscard]] bool IsHDRPipelineActive() const noexcept {
        return m_hdrPipelineEnabled && m_postProcessHdr.IsReady();
    }

    /** @brief Obtiene referencia mutable a la configuración de post-procesado HDR. @return Referencia a PostProcessHDRSettings. */
    [[nodiscard]] Graphics::PostProcessHDRSettings& GetPostProcessSettings() noexcept { return m_postSettings; }
    /** @brief Obtiene referencia constante a la configuración de post-procesado HDR. @return Referencia constante a PostProcessHDRSettings. */
    [[nodiscard]] const Graphics::PostProcessHDRSettings& GetPostProcessSettings() const noexcept { return m_postSettings; }
    /** @brief Obtiene referencia mutable al pipeline HDR interno. @return Referencia a PostProcessHDRGX2. */
    [[nodiscard]] Graphics::PostProcessHDRGX2& GetPostProcessPipeline() noexcept { return m_postProcessHdr; }

    /**
     * @brief Activa o desactiva el pase automático de sombras direccionales (1 cascada o atlas CSM de 2 cascadas).
     * @param enabled true para habilitar el pase de sombras.
     * @param cascadeResolution Resolución cuadrada de cada cascada (p. ej. 512, 1024 o 2048).
     * @param maxShadowDist Distancia máxima de cobertura de sombra en metros.
     * @param splitLambda Factor práctico logarítmico/lineal [0..1].
     * @param cascadeCount Número de cascadas (1 = sombra única enfocada, 2 = atlas CSM).
     * @return true si el mapa o atlas de sombras quedó listo.
     */
    bool SetDirectionalCSMEnabled(bool enabled,
                                  uint32_t cascadeResolution = 1024u,
                                  float maxShadowDist = 145.0f,
                                  float splitLambda = 0.62f,
                                  uint32_t cascadeCount = 2u);

    /** @brief Indica si el pase CSM automático está activo y listo. @return true si está activo. */
    [[nodiscard]] bool IsDirectionalCSMActive() const noexcept {
        return m_csmPipelineEnabled && ShadowMapRendererGX2::Instance().IsReady();
    }

    /** @brief Establece la dirección unitaria hacia la fuente de luz direccional de sombras. @param dirToLight Vector hacia la luz. */
    void SetShadowLightDirection(const Point3D& dirToLight) noexcept {
        m_shadowLightDir = dirToLight.Normalized();
    }

    /**
     * @brief Configura los parámetros de filtrado PCF y sesgo del pase CSM.
     * @param shadowMode Modo de filtrado (1=Hard, 2=PCF4, 3=PCF3x3, 5=Poisson IGN).
     * @param depthBias Sesgo de profundidad.
     * @param minLit Factor mínimo de luz en sombra.
     */
    void SetCSMFilterParams(uint32_t shadowMode, float depthBias, float minLit) noexcept {
        m_csmShadowMode = shadowMode;
        m_csmDepthBias = depthBias;
        m_csmMinLit = minLit;
    }

    /** @brief Obtiene referencia mutable a la configuración de sombras CSM. @return Referencia a ShadowConfig. */
    [[nodiscard]] ShadowConfig& GetShadowConfig() noexcept { return m_csmConfig; }

    /** @brief Obtiene la textura de profundidad muestrable de la escena HDR si está activa. @return Puntero a GX2Texture o nullptr. */
    [[nodiscard]] GX2Texture* GetActiveSceneDepthTexture() noexcept;

    // =========================================================================
    // ACCESORES Y CONFIGURACIÓN DEL MOTOR
    // =========================================================================

    /**
     * @brief Obtiene una referencia mutable al mundo Entity Component System (ECSWorld) de la escena.
     * @return Referencia mutable a ECSWorld.
     */
    [[nodiscard]] ECSWorld& GetECSWorld() noexcept { return m_ecsWorld; }

    /**
     * @brief Obtiene una referencia de solo lectura al mundo ECSWorld de la escena.
     * @return Referencia constante a ECSWorld.
     */
    [[nodiscard]] const ECSWorld& GetECSWorld() const noexcept { return m_ecsWorld; }

    /**
     * @brief Obtiene una referencia mutable al sistema de cámara orbital integrada.
     * @return Referencia mutable a OrbitCameraSystem.
     */
    [[nodiscard]] OrbitCameraSystem& GetOrbitCamera() noexcept { return m_orbitCamera; }

    /**
     * @brief Obtiene una referencia de solo lectura a la cámara orbital.
     * @return Referencia constante a OrbitCameraSystem.
     */
    [[nodiscard]] const OrbitCameraSystem& GetOrbitCamera() const noexcept { return m_orbitCamera; }

    /**
     * @brief Retorna la tasa actual de fotogramas por segundo filtrada temporalmente.
     * @return FPS actuales.
     */
    [[nodiscard]] float GetFPS() const noexcept { return m_fps; }

    /**
     * @brief Retorna el tiempo de fotograma en milisegundos (~16.63 ms a 60 FPS).
     * @return Tiempo de fotograma en ms.
     */
    [[nodiscard]] float GetFrameTimeMs() const noexcept { return m_frameTimeMs; }

    /**
     * @brief Establece el color cromático de borrado del búfer de color de la GPU (ej. color del cielo).
     * @param color Tinte RGBA normalizado en bytes (0..255).
     */
    void SetClearColor(const ColorRGBA& color) noexcept { m_clearColor = color; }

    /**
     * @brief Obtiene el color de borrado de pantalla actual.
     * @return Color RGBA de borrado.
     */
    [[nodiscard]] ColorRGBA GetClearColor() const noexcept { return m_clearColor; }

    /**
     * @brief Configura los parámetros de la matriz de proyección en perspectiva de la cámara.
     * @param fovYDeg Campo de visión vertical en grados sexagesimales (convertido automáticamente a radianes).
     * @param nearZ Distancia del plano de corte anterior (por defecto 0.20m).
     * @param farZ Distancia del plano de corte posterior (por defecto 1000.0m).
     * @param reversedZ Activa proyección Reversed-Z (near->1.0, far->0.0) para mayor precisión lejana.
     */
    void SetCameraProjection(float fovYDeg, float nearZ = 0.20f, float farZ = 1000.0f, bool reversedZ = false) noexcept {
        constexpr float DEG_TO_RAD = 3.14159265358979323846f / 180.0f;
        m_fovYRad = fovYDeg * DEG_TO_RAD;
        m_nearPlane = nearZ;
        m_farPlane = farZ;
        m_reversedZ = reversedZ;
    }

    /**
     * @brief Activa o desactiva la proyección Reversed-Z de la cámara.
     * @param enabled true para mapear near->1.0 y far->0.0; false para profundidad estándar.
     */
    void SetReversedZEnabled(bool enabled) noexcept { m_reversedZ = enabled; }

    /**
     * @brief Indica si la proyección Reversed-Z está activa.
     * @return true si Reversed-Z está habilitado.
     */
    [[nodiscard]] bool IsReversedZEnabled() const noexcept { return m_reversedZ; }

    /**
     * @brief Desplaza atómicamente el origen del mundo (Floating Origin) en ECS, cámara y niebla.
     * @param delta Vector de desplazamiento aplicado a todas las posiciones mundiales activas.
     */
    void ShiftWorldOrigin(const Point3D& delta) noexcept;

    /**
     * @brief Retorna la matriz de vista actual derivada de la cámara orbital.
     * @return Matriz de vista 4x4.
     */
    [[nodiscard]] Matrix4x4 GetViewMatrix() const noexcept {
        if (DebugFreeCamera::Instance().IsActive()) {
            return DebugFreeCamera::Instance().GetViewMatrix();
        }
        return m_orbitCamera.GetViewMatrix();
    }

    /**
     * @brief Retorna la matriz de proyección en perspectiva actual.
     * @return Matriz de proyección 4x4.
     */
    [[nodiscard]] Matrix4x4 GetProjectionMatrix() const noexcept;

    /**
     * @brief Retorna la matriz combinada View-Projection (M = Proj × View).
     * @return Matriz 4x4 View-Projection.
     */
    [[nodiscard]] Matrix4x4 GetViewProjectionMatrix() const noexcept;

#if defined(__WIIU__) || defined(__wiiu__)
    /**
     * @brief Retorna el puntero nativo al objeto GX2ContextState asignado con alineación de 256 bytes.
     * @return Puntero a GX2ContextState o nullptr si no está inicializado.
     */
    [[nodiscard]] GX2ContextState* GetContextState() noexcept { return m_nativeContextState; }

    /**
     * @brief Retorna el búfer de color principal activo gestionado por Window::GetActiveNativeColorBuffer().
     * @return Puntero a GX2ColorBuffer o nullptr si no está disponible.
     */
    [[nodiscard]] GX2ColorBuffer* GetColorBuffer() noexcept { return m_pColorBuffer; }

    /**
     * @brief Retorna el puntero al búfer de profundidad principal activo en eDRAM/MEM1 (FLOAT_R32 + HiZ).
     * @return Puntero a GX2DepthBuffer o nullptr si no está disponible.
     */
    [[nodiscard]] GX2DepthBuffer* GetDepthBuffer() noexcept { return m_pDepthBuffer; }
#endif

protected:
    /**
     * @brief Inicializa el contexto de hardware, la superficie de profundidad en eDRAM y ForwardRendererGX2.
     * @return true si la inicialización en silicio fue exitosa.
     */
    bool InitGX2Pipeline();

    /**
     * @brief Drena la cola de la GPU con `GX2DrawDone()` y destruye de forma segura el Depth Buffer y Context State.
     */
    void DestroyGX2Pipeline();

    /**
     * @brief Carga una textura `.wtex` desde disco y la registra en el pool de la escena.
     * @param filepath Ruta del archivo de textura.
     * @param debugLabel Etiqueta de depuración para el recurso.
     * @return Handle al recurso de textura cargado.
     */
    ResourceHandle<GX2Texture> LoadSceneTexture(std::string_view filepath, const char* debugLabel = "SceneTex");

    /**
     * @brief Carga una textura `.wtex` desde memoria y la registra en el pool de la escena.
     * @param data Puntero al búfer en memoria.
     * @param size Tamaño del búfer en bytes.
     * @param debugLabel Etiqueta de depuración para el recurso.
     * @return Handle al recurso de textura cargado.
     */
    ResourceHandle<GX2Texture> LoadSceneTextureFromMemory(const uint8_t* data, size_t size, const char* debugLabel = "SceneTex");

    /**
     * @brief Crea una textura sólida 1x1 con el color RGBA8 indicado.
     * @param rgba8Color Color empaquetado en formato RGBA8.
     * @param debugLabel Etiqueta de depuración para el recurso.
     * @return Handle al recurso de textura creado.
     */
    ResourceHandle<GX2Texture> CreateSceneSolidTexture(uint32_t rgba8Color = 0xFFFFFFFFu, const char* debugLabel = "SceneWhiteTex");

    /**
     * @brief Carga un CubeMap `.wcube` desde disco para iluminación o skybox de la escena.
     * @param filepath Ruta del archivo CubeMap.
     * @param debugLabel Etiqueta de depuración para el recurso.
     * @return true si el CubeMap se cargó correctamente.
     */
    bool LoadSceneCubeMap(std::string_view filepath, const char* debugLabel = "SceneCubeMap");

    /**
     * @brief Carga un CubeMap `.wcube` desde memoria.
     * @param data Puntero al búfer en memoria.
     * @param size Tamaño del búfer en bytes.
     * @param debugLabel Etiqueta de depuración para el recurso.
     * @return true si el CubeMap se cargó correctamente.
     */
    bool LoadSceneCubeMapFromMemory(const uint8_t* data, size_t size, const char* debugLabel = "SceneCubeMap");

    /**
     * @brief Obtiene el puntero nativo a una textura registrada en el pool de la escena.
     * @param handle Handle de la textura.
     * @return Puntero a GX2Texture o nullptr si el handle no es válido.
     */
    [[nodiscard]] GX2Texture* GetSceneTexture(ResourceHandle<GX2Texture> handle) noexcept;

    /**
     * @brief Obtiene el puntero nativo al CubeMap activo de la escena.
     * @return Puntero a GX2Texture del CubeMap o nullptr si no se ha creado.
     */
    [[nodiscard]] GX2Texture* GetSceneCubeMap() noexcept;

    /**
     * @brief Libera todas las texturas y el CubeMap asociados a la escena.
     */
    void ReleaseSceneTextures() noexcept;

    ECSWorld m_ecsWorld;             ///< Mundo ECS local de la escena.
    OrbitCameraSystem m_orbitCamera; ///< Sistema de cámara orbital integrada.

    ColorRGBA m_clearColor{132, 191, 232, 255}; ///< Color de borrado del búfer de color (azul cielo por defecto).
    float m_fovYRad{55.0f * (3.14159265358979323846f / 180.0f)}; ///< Campo de visión vertical en radianes.
    float m_aspectRatio{1280.0f / 720.0f}; ///< Relación de aspecto de la proyección.
    float m_nearPlane{0.20f};  ///< Distancia al plano cercano.
    float m_farPlane{1000.0f}; ///< Distancia al plano lejano.
    bool m_reversedZ{false};   ///< Indica si la proyección utiliza Reversed-Z (near->1.0, far->0.0).

    float m_fps{60.0f};          ///< Tasa de cuadros por segundo suavizada.
    float m_frameTimeMs{16.6f};  ///< Tiempo de cuadro en milisegundos.
    float m_fpsTimer{0.0f};      ///< Acumulador temporal para cálculo de FPS.
    int m_frameCount{0};         ///< Contador de cuadros en la ventana de muestreo.

    ResourcePool<GX2Texture, 16> m_sceneTexturePool{}; ///< Pool de texturas locales de la escena.
    GX2Texture m_sceneCubeMap{};                       ///< Textura CubeMap de la escena.
    bool m_sceneCubeMapCreated{false};                 ///< Indica si el CubeMap de la escena fue creado.

    Graphics::PostProcessHDRGX2 m_postProcessHdr{};    ///< Pipeline HDR opt-in de la escena.
    Graphics::PostProcessHDRSettings m_postSettings{}; ///< Configuración activa de post-procesado HDR.
    bool m_hdrPipelineEnabled{false};                  ///< Habilita el pase HDR + PostFX.
    Graphics::RenderTargetFormat m_hdrColorFormat{Graphics::RenderTargetFormat::R11G11B10_Float}; ///< Formato del RT HDR.
    Matrix4x4 m_prevViewProj{Matrix4x4::Identity()};   ///< Matriz View-Projection previa para Motion Blur.
    bool m_hasPrevViewProj{false};                     ///< Indica si m_prevViewProj contiene datos válidos.

    ShadowConfig m_csmConfig{};                        ///< Configuración de cascadas CSM.
    ShadowCascade m_csmCascades[ShadowSystem::MAX_CASCADES]{}; ///< Cascadas CSM calculadas en el cuadro.
    Point3D m_shadowLightDir{0.42f, 0.72f, -0.55f};    ///< Dirección normalizada hacia la luz direccional.
    uint32_t m_csmShadowMode{5u};                      ///< Modo PCF por defecto (Poisson IGN).
    float m_csmDepthBias{0.0018f};                     ///< Sesgo de profundidad por defecto.
    float m_csmMinLit{0.22f};                          ///< Factor mínimo en sombra.
    bool m_csmPipelineEnabled{false};                  ///< Habilita el pase automático CSM de 2 cascadas.

#if defined(__WIIU__) || defined(__wiiu__)
    GX2ContextState* m_nativeContextState{nullptr}; ///< Estado de contexto GX2 alineado a 256 bytes.
    GX2ColorBuffer* m_pColorBuffer{nullptr};        ///< Puntero al ColorBuffer principal activo.
    GX2DepthBuffer* m_pDepthBuffer{nullptr};        ///< Puntero al DepthBuffer principal en eDRAM/MEM1.
#else
    void* m_pColorBuffer{nullptr}; ///< Marcador de ColorBuffer en compilaciones no Wii U.
#endif
};

} // namespace Neleo
