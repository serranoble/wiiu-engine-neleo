#pragma once

/**
 * @file ObjectIdPicker.hpp
 * @ingroup engine_graphics
 * @brief Declaraciones públicas de ObjectIdPicker.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/Mesh/StaticMesh.hpp"
#include "Graphics/RHI/RenderTargetGX2.hpp"
#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/shaders.h>
#include <gx2/surface.h>
#endif

namespace Neleo::Graphics {

/**
 * @brief [RTR4 Ola 5 - Cap. 22.1] GPU Object-ID Picking a 1/4 de resolucion (320x180)
 *        para seleccion tactil en Wii U GamePad y clic de mouse en Windows OpenGL 3.3.
 */
class ObjectIdPicker {
public:
    static constexpr uint32_t PICK_WIDTH = 320u;
    static constexpr uint32_t PICK_HEIGHT = 180u;

    ObjectIdPicker() noexcept = default;
    ~ObjectIdPicker() { Shutdown(); }

    ObjectIdPicker(const ObjectIdPicker&) = delete;
    ObjectIdPicker& operator=(const ObjectIdPicker&) = delete;
    ObjectIdPicker(ObjectIdPicker&&) = delete;
    ObjectIdPicker& operator=(ObjectIdPicker&&) = delete;

    [[nodiscard]] bool Initialize() noexcept;
    void Shutdown() noexcept;

    [[nodiscard]] bool BeginPickPass(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) noexcept;
    void RenderPickableMesh(const StaticMesh& mesh, const Matrix4x4& modelMatrix, uint16_t objectId) noexcept;
    void EndPickPass() noexcept;

    [[nodiscard]] uint16_t ReadObjectId(float normX, float normY) const noexcept;

    [[nodiscard]] bool IsReady() const noexcept { return m_initialized; }

    static constexpr void EncodeIdToRG8(uint16_t id, uint8_t& outR, uint8_t& outG) noexcept {
        outR = static_cast<uint8_t>(id & 0xFFu);
        outG = static_cast<uint8_t>((id >> 8u) & 0xFFu);
    }

    [[nodiscard]] static constexpr uint16_t DecodeIdFromRG8(uint8_t r, uint8_t g) noexcept {
        return static_cast<uint16_t>(r) | static_cast<uint16_t>(static_cast<uint16_t>(g) << 8u);
    }

private:
    bool m_initialized{false};
    bool m_inPass{false};
    Matrix4x4 m_vpMatrix{};

#if defined(__WIIU__) || defined(__wiiu__)
    RenderTargetGX2 m_rt{};
    GX2VertexShader* m_vs{nullptr};
    void* m_vsProgram{nullptr};
    GX2PixelShader* m_ps{nullptr};
    void* m_psProgram{nullptr};
    GX2FetchShader m_fs{};
    void* m_fsProgram{nullptr};
    GX2Surface m_stagingSurface{};
    uint8_t* m_stagingBytes{nullptr};
    size_t m_stagingSize{0u};
#else
    uint32_t m_fbo{0u};
    uint32_t m_colorTex{0u};
    uint32_t m_depthRbo{0u};
    uint32_t m_program{0u};
    uint32_t m_vao{0u};
    int32_t m_uMvpLoc{-1};
    int32_t m_uIdLoc{-1};
    int32_t m_savedViewport[4]{0, 0, 1280, 720};
    int32_t m_savedFbo{0};
#endif
};

} // namespace Neleo::Graphics
