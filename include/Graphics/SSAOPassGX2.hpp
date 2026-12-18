#pragma once

/**
 * @file SSAOPassGX2.hpp
 * @ingroup engine_graphics
 * @brief Pase Screen-Space Ambient Occlusion (SSAO) a media resolución con blur bilateral.
 */

#include "Graphics/RHI/RenderTargetGX2.hpp"
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/sampler.h>
#include <gx2/shaders.h>
#include <gx2r/buffer.h>
#endif

namespace Neleo::Graphics {

/**
 * @brief Pase Screen-Space Ambient Occlusion (SSAO/GTAO-Lite) a media resolución (640x360)
 *        con blur bilateral separable de 5 taps y cero asignaciones en tiempo de ejecución.
 */
class SSAOPassGX2 {
public:
    /** @brief Constructor por defecto. */
    SSAOPassGX2() noexcept = default;
    /** @brief Destructor que libera los recursos gráficos asociados. */
    ~SSAOPassGX2() { Shutdown(); }

    SSAOPassGX2(const SSAOPassGX2&) = delete;
    SSAOPassGX2& operator=(const SSAOPassGX2&) = delete;
    SSAOPassGX2(SSAOPassGX2&&) = delete;
    SSAOPassGX2& operator=(SSAOPassGX2&&) = delete;

    /**
     * @brief Inicializa los render targets a media resolución y los shaders del pase SSAO.
     * @param fullWidth Ancho de la resolución completa de referencia en píxeles.
     * @param fullHeight Alto de la resolución completa de referencia en píxeles.
     * @return true si la inicialización fue exitosa; false en caso contrario.
     */
    [[nodiscard]] bool Initialize(uint32_t fullWidth = 1280u, uint32_t fullHeight = 720u);

    /**
     * @brief Libera todos los render targets, shaders y buffers asignados por el pase.
     */
    void Shutdown();

    /**
     * @brief Indica si el pase SSAO está inicializado y listo para ejecutarse.
     * @return true si está listo; false en caso contrario.
     */
    [[nodiscard]] bool IsReady() const noexcept { return m_initialized; }

    /**
     * @brief Obtiene el ancho del render target de oclusión ambiental.
     * @return Ancho en píxeles (media resolución).
     */
    [[nodiscard]] uint32_t GetWidth() const noexcept { return m_halfWidth; }

    /**
     * @brief Obtiene el alto del render target de oclusión ambiental.
     * @return Alto en píxeles (media resolución).
     */
    [[nodiscard]] uint32_t GetHeight() const noexcept { return m_halfHeight; }

    /**
     * @brief Obtiene la textura resultante con el factor de oclusión ambiental filtrado.
     * @return Puntero a la textura GX2 o nullptr si no está inicializado.
     */
    [[nodiscard]] GX2Texture* GetAOTexture() noexcept {
        return m_initialized ? m_ssaoRT.GetColorTexture() : nullptr;
    }

    /**
     * @brief Ejecuta el cálculo de SSAO y el blur bilateral sobre la textura de profundidad.
     * @param depthTexture Textura de profundidad de la escena principal.
     * @param fovYRad Campo de visión vertical en radianes.
     * @param aspectRatio Relación de aspecto de la cámara.
     * @param nearPlane Plano cercano de proyección.
     * @param farPlane Plano lejano de proyección.
     * @param radius Radio de muestreo de oclusión en espacio de vista.
     * @param intensity Multiplicador de intensidad de la oclusión ambiental.
     */
    void Execute(GX2Texture* depthTexture,
                 float fovYRad,
                 float aspectRatio,
                 float nearPlane,
                 float farPlane,
                 float radius = 0.55f,
                 float intensity = 1.0f);

private:
    bool InitShadersAndQuad();

    bool m_initialized{false};
    uint32_t m_halfWidth{640u};
    uint32_t m_halfHeight{360u};

    RenderTargetGX2 m_ssaoRT;
    RenderTargetGX2 m_blurRT;

#if defined(__WIIU__) || defined(__wiiu__)
    GX2VertexShader* m_vs{nullptr};
    void* m_vsProgram{nullptr};
    GX2PixelShader* m_ssaoPs{nullptr};
    void* m_ssaoPsProgram{nullptr};
    GX2PixelShader* m_blurPs{nullptr};
    void* m_blurPsProgram{nullptr};
    GX2FetchShader m_fs{};
    void* m_fsProgram{nullptr};
    GX2Sampler m_pointSampler{};
    GX2Sampler m_linearSampler{};
    GX2RBuffer m_quadVBO{};
    bool m_quadCreated{false};
    int32_t m_ssaoDepthSlot{0};
    int32_t m_blurTexSlot{0};
#else
    uint32_t m_ssaoProgram{0u};
    uint32_t m_blurProgram{0u};
    uint32_t m_fullscreenVao{0u};
    int32_t m_ssaoDepthLoc{-1};
    int32_t m_ssaoDataLoc{-1};
    int32_t m_blurTexLoc{-1};
    int32_t m_blurDataLoc{-1};
#endif
};

} // namespace Neleo::Graphics
