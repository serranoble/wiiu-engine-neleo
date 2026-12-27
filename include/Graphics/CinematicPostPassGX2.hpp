#pragma once

/**
 * @file CinematicPostPassGX2.hpp
 * @ingroup engine_graphics
 * @brief Pases de post-procesado cinemático (Depth of Field y Motion Blur) sobre GX2 y OpenGL.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/RHI/RenderTargetGX2.hpp"
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2/state.h>
#include <gx2/texture.h>
#include <gx2r/buffer.h>
#endif

namespace Neleo::Graphics {

/**
 * @brief Parámetros configurables para los pases de post-procesado cinemático.
 */
struct CinematicPostParams {
    bool dofEnabled{false};         ///< Habilita el efecto Depth of Field.
    float dofFocusDist{8.0f};       ///< Distancia focal en metros.
    float dofFocusRange{6.0f};      ///< Rango de nitidez alrededor del plano focal en metros.
    float dofMaxBlur{1.5f};         ///< Radio máximo de desenfoque DoF.

    bool motionBlurEnabled{false};  ///< Habilita el desenfoque de movimiento por cámara.
    float motionBlurStrength{0.65f}; ///< Intensidad del desenfoque de movimiento.
    Matrix4x4 invViewProj{};        ///< Matriz inversa View-Projection del cuadro actual.
    Matrix4x4 prevViewProj{};       ///< Matriz View-Projection del cuadro anterior.
    bool hasPrevViewProj{false};    ///< Indica si `prevViewProj` contiene datos válidos.

    bool godRaysEnabled{false};     ///< Habilita los rayos crepusculares en espacio de pantalla.
    float sunScreenX{0.5f};         ///< Coordenada X normalizada del sol en pantalla [0, 1].
    float sunScreenY{0.35f};        ///< Coordenada Y normalizada del sol en pantalla [0, 1] (top-down).
    float godRaysDensity{0.85f};    ///< Densidad de muestreo de los rayos crepusculares.
    float godRaysIntensity{0.55f};  ///< Intensidad aditiva de los rayos crepusculares.
    bool sunInFront{true};          ///< Indica si el sol está delante de la cámara.

    bool sobelOutlineEnabled{false}; ///< Habilita el pase de contornos Sobel NPR.
    float sobelStrength{0.85f};      ///< Intensidad de mezcla del contorno Sobel.
    float sobelDepthThreshold{0.18f}; ///< Umbral de discontinuidad de profundidad para bordes.
    float sobelLumaThreshold{0.28f};  ///< Umbral de discontinuidad de luminancia para bordes.
    float inkR{0.04f};               ///< Componente roja del color de tinta de contorno.
    float inkG{0.04f};               ///< Componente verde del color de tinta de contorno.
    float inkB{0.06f};               ///< Componente azul del color de tinta de contorno.

    float cameraNear{0.20f};         ///< Plano cercano de la cámara en metros.
    float cameraFar{120.0f};         ///< Plano lejano de la cámara en metros.

    bool atmosphericFogEnabled{false};       ///< Habilita niebla atmosférica y de altura por profundidad.
    Point3D fogColor{0.58f, 0.70f, 0.86f};   ///< Color base RGB lineal de la niebla.
    Point3D fogSunColor{1.00f, 0.76f, 0.46f};///< Tinte solar Mie RGB lineal hacia el sol.
    Point3D fogSunDir{0.0f, 0.35f, 0.93f};   ///< Dirección unitaria hacia el sol.
    Point3D fogCamPos{0.0f, 0.0f, 0.0f};     ///< Posición de cámara en espacio mundo.
    float fogDensity{0.0038f};               ///< Coeficiente de densidad exponencial por distancia.
    float fogStartDist{20.0f};               ///< Distancia inicial de la niebla en metros.
    float fogBaseHeight{0.0f};               ///< Cota Y base de máxima densidad de niebla.
    float fogHeightFalloff{0.035f};          ///< Factor de caída vertical de la niebla con la altura.
    float fogSunScatter{0.45f};              ///< Intensidad del halo solar Mie dentro de la niebla.
    float fogMaxOpacity{0.92f};              ///< Opacidad máxima de la niebla [0..1].
    float aerialExtinction{0.0f};            ///< Extinción atmosférica uniforme independiente (>0 activa modo separado).
    float aerialStartDist{60.0f};            ///< Distancia inicial de la perspectiva aérea en metros.
    float aerialScaleHeight{1200.0f};        ///< Altura de escala atmosférica en metros (~1200 m).
    float mistDensity{0.0f};                 ///< Densidad de niebla baja de valle/río independiente.
    float mistBaseHeight{0.0f};              ///< Cota Y base de la niebla de valle.
    float mistFalloff{0.08f};                ///< Caída vertical exponencial de la niebla de valle.
};

/**
 * @brief Pipeline modular de Post-Procesado Cinematográfico.
 *
 * Agrupa 4 shaders especializados (DoF a media resolución, Camera Motion Blur, Screen-Space God Rays
 * a cuarto de resolución y Outlines Screen-Space Sobel) con cero asignaciones en tiempo de ejecución.
 */
class CinematicPostPassGX2 {
public:
    /** @brief Constructor por defecto. */
    CinematicPostPassGX2() noexcept = default;
    /** @brief Destructor que libera los recursos gráficos asociados. */
    ~CinematicPostPassGX2() { Shutdown(); }

    CinematicPostPassGX2(const CinematicPostPassGX2&) = delete;
    CinematicPostPassGX2& operator=(const CinematicPostPassGX2&) = delete;
    CinematicPostPassGX2(CinematicPostPassGX2&&) = delete;
    CinematicPostPassGX2& operator=(CinematicPostPassGX2&&) = delete;

    /**
     * @brief Inicializa los render targets y shaders de los pases cinemáticos.
     * @param fullWidth Ancho de la resolución completa de escena en píxeles.
     * @param fullHeight Alto de la resolución completa de escena en píxeles.
     * @return true si la inicialización fue exitosa; false en caso contrario.
     */
    [[nodiscard]] bool Initialize(uint32_t fullWidth = 1280u, uint32_t fullHeight = 720u);

    /**
     * @brief Libera todos los render targets, shaders y buffers del pase cinemático.
     */
    void Shutdown();

    /** @brief Indica si el pase cinemático está inicializado. @return true si está listo. */
    [[nodiscard]] bool IsReady() const noexcept { return m_initialized; }
    /** @brief Indica si el shader y target de Depth of Field están listos. @return true si está listo. */
    [[nodiscard]] bool IsDoFReady() const noexcept { return m_initialized && m_dofReady && m_halfRT.IsReady(); }
    /** @brief Indica si el shader y target de Motion Blur están listos. @return true si está listo. */
    [[nodiscard]] bool IsMotionBlurReady() const noexcept { return m_initialized && m_mblurReady && m_pingHDRRT.IsReady(); }
    /** @brief Indica si el shader y target de God Rays están listos. @return true si está listo. */
    [[nodiscard]] bool IsGodRaysReady() const noexcept { return m_initialized && m_godRaysReady && m_godRaysRT.IsReady(); }
    /** @brief Indica si el shader y target de Sobel Outline están listos. @return true si está listo. */
    [[nodiscard]] bool IsSobelReady() const noexcept { return m_initialized && m_sobelReady && m_pingHDRRT.IsReady(); }
    /** @brief Indica si el shader de niebla atmosférica por profundidad está listo. @return true si está listo. */
    [[nodiscard]] bool IsAtmoFogReady() const noexcept { return m_initialized && m_atmoFogReady && m_pingHDRRT.IsReady(); }

    /** @brief Obtiene el ancho de resolución completa en píxeles. @return Ancho en píxeles. */
    [[nodiscard]] uint32_t GetWidth() const noexcept { return m_width; }
    /** @brief Obtiene el alto de resolución completa en píxeles. @return Alto en píxeles. */
    [[nodiscard]] uint32_t GetHeight() const noexcept { return m_height; }
    /** @brief Obtiene el ancho de media resolución en píxeles. @return Ancho en píxeles. */
    [[nodiscard]] uint32_t GetHalfWidth() const noexcept { return m_halfWidth; }
    /** @brief Obtiene el alto de media resolución en píxeles. @return Alto en píxeles. */
    [[nodiscard]] uint32_t GetHalfHeight() const noexcept { return m_halfHeight; }
    /** @brief Obtiene el ancho del buffer de God Rays en píxeles. @return Ancho en píxeles. */
    [[nodiscard]] uint32_t GetGodRaysWidth() const noexcept { return m_godRaysWidth; }
    /** @brief Obtiene el alto del buffer de God Rays en píxeles. @return Alto en píxeles. */
    [[nodiscard]] uint32_t GetGodRaysHeight() const noexcept { return m_godRaysHeight; }

    /**
     * @brief Ejecuta los efectos cinemáticos habilitados sobre la textura HDR de escena.
     * @param sceneHdrTex Textura HDR de entrada de la escena.
     * @param depthTex Textura de profundidad de la escena.
     * @param params Parámetros de configuración de los efectos cinemáticos.
     * @return Textura HDR resultante tras aplicar los efectos activos.
     */
    [[nodiscard]] const GX2Texture* Execute(const GX2Texture* sceneHdrTex,
                                            const GX2Texture* depthTex,
                                            const CinematicPostParams& params);

    /**
     * @brief Obtiene la textura generada por el pase de God Rays.
     * @return Puntero a la textura GX2 o nullptr si no está lista.
     */
    [[nodiscard]] GX2Texture* GetGodRaysTexture() noexcept {
        return m_godRaysRT.IsReady() ? m_godRaysRT.GetColorTexture() : nullptr;
    }

    /**
     * @brief Calcula la inversa general de una matriz 4x4 (por ejemplo para Motion Blur).
     * @param inMat Matriz de entrada 4x4.
     * @param outInv Matriz inversa resultante.
     * @return true si la matriz es invertible; false si es singular.
     */
    [[nodiscard]] static bool InvertMatrix4x4(const Matrix4x4& inMat, Matrix4x4& outInv) noexcept {
        const float* m = inMat.m;
        float inv[16]{};

        inv[0] = m[5]  * m[10] * m[15] - m[5]  * m[11] * m[14] - m[9]  * m[6]  * m[15] +
                 m[9]  * m[7]  * m[14] + m[13] * m[6]  * m[11] - m[13] * m[7]  * m[10];
        inv[4] = -m[4]  * m[10] * m[15] + m[4]  * m[11] * m[14] + m[8]  * m[6]  * m[15] -
                  m[8]  * m[7]  * m[14] - m[12] * m[6]  * m[11] + m[12] * m[7]  * m[10];
        inv[8] = m[4]  * m[9]  * m[15] - m[4]  * m[11] * m[13] - m[8]  * m[5]  * m[15] +
                 m[8]  * m[7]  * m[13] + m[12] * m[5]  * m[11] - m[12] * m[7]  * m[9];
        inv[12] = -m[4]  * m[9]  * m[14] + m[4]  * m[10] * m[13] + m[8]  * m[5]  * m[14] -
                   m[8]  * m[6]  * m[13] - m[12] * m[5]  * m[10] + m[12] * m[6]  * m[9];

        inv[1] = -m[1]  * m[10] * m[15] + m[1]  * m[11] * m[14] + m[9]  * m[2]  * m[15] -
                  m[9]  * m[3]  * m[14] - m[13] * m[2]  * m[11] + m[13] * m[3]  * m[10];
        inv[5] = m[0]  * m[10] * m[15] - m[0]  * m[11] * m[14] - m[8]  * m[2]  * m[15] +
                 m[8]  * m[3]  * m[14] + m[12] * m[2]  * m[11] - m[12] * m[3]  * m[10];
        inv[9] = -m[0]  * m[9]  * m[15] + m[0]  * m[11] * m[13] + m[8]  * m[1]  * m[15] -
                  m[8]  * m[3]  * m[13] - m[12] * m[1]  * m[11] + m[12] * m[3]  * m[9];
        inv[13] = m[0]  * m[9]  * m[14] - m[0]  * m[10] * m[13] - m[8]  * m[1]  * m[14] +
                  m[8]  * m[2]  * m[13] + m[12] * m[1]  * m[10] - m[12] * m[2]  * m[9];

        inv[2] = m[1]  * m[6] * m[15] - m[1]  * m[7] * m[14] - m[5]  * m[2] * m[15] +
                 m[5]  * m[3] * m[14] + m[13] * m[2] * m[7]  - m[13] * m[3] * m[6];
        inv[6] = -m[0]  * m[6] * m[15] + m[0]  * m[7] * m[14] + m[4]  * m[2] * m[15] -
                  m[4]  * m[3] * m[14] - m[12] * m[2] * m[7]  + m[12] * m[3] * m[6];
        inv[10] = m[0]  * m[5] * m[15] - m[0]  * m[7] * m[13] - m[4]  * m[1] * m[15] +
                  m[4]  * m[3] * m[13] + m[12] * m[1] * m[7]  - m[12] * m[3] * m[5];
        inv[14] = -m[0]  * m[5] * m[14] + m[0]  * m[6] * m[13] + m[4]  * m[1] * m[14] -
                   m[4]  * m[2] * m[13] - m[12] * m[1] * m[6]  + m[12] * m[2] * m[5];

        inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] -
                  m[5] * m[3] * m[10] - m[9] * m[2] * m[7]  + m[9] * m[3] * m[6];
        inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] +
                 m[4] * m[3] * m[10] + m[8] * m[2] * m[7]  - m[8] * m[3] * m[6];
        inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9]  + m[4] * m[1] * m[11] -
                   m[4] * m[3] * m[9]  - m[8] * m[1] * m[7]  + m[8] * m[3] * m[5];
        inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9]  - m[4] * m[1] * m[10] +
                  m[4] * m[2] * m[9]  + m[8] * m[1] * m[6]  - m[8] * m[2] * m[5];

        const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
        if (det > -1e-7f && det < 1e-7f) {
            return false;
        }
        const float invDet = 1.0f / det;
        for (int i = 0; i < 16; ++i) {
            outInv.m[i] = inv[i] * invDet;
        }
        return true;
    }

private:
    bool InitShadersAndQuad();

    bool m_initialized{false};
    bool m_dofReady{false};
    bool m_mblurReady{false};
    bool m_godRaysReady{false};
    bool m_sobelReady{false};
    bool m_atmoFogReady{false};

    uint32_t m_width{1280u};
    uint32_t m_height{720u};
    uint32_t m_halfWidth{640u};
    uint32_t m_halfHeight{384u};
    uint32_t m_godRaysWidth{320u};
    uint32_t m_godRaysHeight{192u};

    RenderTargetGX2 m_halfRT;
    RenderTargetGX2 m_godRaysRT;
    RenderTargetGX2 m_pingHDRRT;
    RenderTargetGX2 m_pongHDRRT;

#if defined(__WIIU__) || defined(__wiiu__)
    GX2VertexShader* m_vs{nullptr};
    void* m_vsProgram{nullptr};
    GX2PixelShader* m_dofPs{nullptr};
    void* m_dofPsProgram{nullptr};
    GX2PixelShader* m_mblurPs{nullptr};
    void* m_mblurPsProgram{nullptr};
    GX2PixelShader* m_godRaysPs{nullptr};
    void* m_godRaysPsProgram{nullptr};
    GX2PixelShader* m_sobelPs{nullptr};
    void* m_sobelPsProgram{nullptr};
    GX2PixelShader* m_atmoFogPs{nullptr};
    void* m_atmoFogPsProgram{nullptr};
    GX2FetchShader m_fs{};
    void* m_fsProgram{nullptr};
    GX2Sampler m_pointSampler{};
    GX2Sampler m_linearSampler{};
    GX2RBuffer m_quadVBO{};
    bool m_quadCreated{false};

    int32_t m_dofSceneSlot{0};
    int32_t m_dofDepthSlot{1};
    int32_t m_dofHalfSlot{2};
    int32_t m_mblurSceneSlot{0};
    int32_t m_mblurDepthSlot{1};
    int32_t m_godRaysDepthSlot{0};
    int32_t m_sobelSceneSlot{0};
    int32_t m_sobelDepthSlot{1};
    int32_t m_atmoFogSceneSlot{0};
    int32_t m_atmoFogDepthSlot{1};
#else
    uint32_t m_dofProgram{0u};
    uint32_t m_mblurProgram{0u};
    uint32_t m_godRaysProgram{0u};
    uint32_t m_sobelProgram{0u};
    uint32_t m_atmoFogProgram{0u};
    uint32_t m_fullscreenVao{0u};

    int32_t m_dofSceneLoc{-1};
    int32_t m_dofDepthLoc{-1};
    int32_t m_dofHalfLoc{-1};
    int32_t m_dofDataLoc{-1};

    int32_t m_mblurSceneLoc{-1};
    int32_t m_mblurDepthLoc{-1};
    int32_t m_mblurDataLoc{-1};

    int32_t m_godRaysDepthLoc{-1};
    int32_t m_godRaysDataLoc{-1};

    int32_t m_sobelSceneLoc{-1};
    int32_t m_sobelDepthLoc{-1};
    int32_t m_sobelDataLoc{-1};

    int32_t m_atmoFogSceneLoc{-1};
    int32_t m_atmoFogDepthLoc{-1};
    int32_t m_atmoFogDataLoc{-1};
#endif
};

} // namespace Neleo::Graphics
