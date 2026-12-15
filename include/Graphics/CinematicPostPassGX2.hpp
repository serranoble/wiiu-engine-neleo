#pragma once

/**
 * @file CinematicPostPassGX2.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de CinematicPostPassGX2.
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

struct CinematicPostParams {
    bool dofEnabled{false};
    float dofFocusDist{8.0f};
    float dofFocusRange{6.0f};
    float dofMaxBlur{1.5f};

    bool motionBlurEnabled{false};
    float motionBlurStrength{0.65f};
    Matrix4x4 invViewProj{};
    Matrix4x4 prevViewProj{};
    bool hasPrevViewProj{false};

    bool godRaysEnabled{false};
    float sunScreenX{0.5f}; // Coordenada normalizada top-down [0..1] (y=0 arriba)
    float sunScreenY{0.35f};
    float godRaysDensity{0.85f};
    float godRaysIntensity{0.55f};
    bool sunInFront{true};

    bool sobelOutlineEnabled{false};
    float sobelStrength{0.85f};
    float sobelDepthThreshold{0.18f};
    float sobelLumaThreshold{0.28f};
    float inkR{0.04f};
    float inkG{0.04f};
    float inkB{0.06f};

    float cameraNear{0.20f};
    float cameraFar{120.0f};
};

/**
 * @brief Pipeline modular de Post-Procesado Cinematográfico (RTR4 Cap. 12, 13.8, 15.2).
 *
 * Agrupa 4 shaders especializados (DoF half-res, Camera Motion Blur, Screen-Space God Rays
 * a cuarto de resolución y Outlines Screen-Space Sobel) con 0 asignaciones en caliente.
 */
class CinematicPostPassGX2 {
public:
    CinematicPostPassGX2() noexcept = default;
    ~CinematicPostPassGX2() { Shutdown(); }

    CinematicPostPassGX2(const CinematicPostPassGX2&) = delete;
    CinematicPostPassGX2& operator=(const CinematicPostPassGX2&) = delete;
    CinematicPostPassGX2(CinematicPostPassGX2&&) = delete;
    CinematicPostPassGX2& operator=(CinematicPostPassGX2&&) = delete;

    [[nodiscard]] bool Initialize(uint32_t fullWidth = 1280u, uint32_t fullHeight = 720u);
    void Shutdown();

    [[nodiscard]] bool IsReady() const noexcept { return m_initialized; }
    [[nodiscard]] bool IsDoFReady() const noexcept { return m_initialized && m_dofReady && m_halfRT.IsReady(); }
    [[nodiscard]] bool IsMotionBlurReady() const noexcept { return m_initialized && m_mblurReady && m_pingHDRRT.IsReady(); }
    [[nodiscard]] bool IsGodRaysReady() const noexcept { return m_initialized && m_godRaysReady && m_godRaysRT.IsReady(); }
    [[nodiscard]] bool IsSobelReady() const noexcept { return m_initialized && m_sobelReady && m_pingHDRRT.IsReady(); }

    [[nodiscard]] uint32_t GetWidth() const noexcept { return m_width; }
    [[nodiscard]] uint32_t GetHeight() const noexcept { return m_height; }
    [[nodiscard]] uint32_t GetHalfWidth() const noexcept { return m_halfWidth; }
    [[nodiscard]] uint32_t GetHalfHeight() const noexcept { return m_halfHeight; }
    [[nodiscard]] uint32_t GetGodRaysWidth() const noexcept { return m_godRaysWidth; }
    [[nodiscard]] uint32_t GetGodRaysHeight() const noexcept { return m_godRaysHeight; }

    [[nodiscard]] const GX2Texture* Execute(const GX2Texture* sceneHdrTex,
                                            const GX2Texture* depthTex,
                                            const CinematicPostParams& params);

    [[nodiscard]] GX2Texture* GetGodRaysTexture() noexcept {
        return m_godRaysRT.IsReady() ? m_godRaysRT.GetColorTexture() : nullptr;
    }

    /**
     * @brief Calcula la inversa general de una matriz 4x4 (p.ej. para Motion Blur prevVP * invCurrVP).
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
#else
    uint32_t m_dofProgram{0u};
    uint32_t m_mblurProgram{0u};
    uint32_t m_godRaysProgram{0u};
    uint32_t m_sobelProgram{0u};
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
#endif
};

} // namespace Neleo::Graphics
