#pragma once

/**
 * @file ObjectIdPicker.hpp
 * @ingroup engine_graphics
 * @brief Selector de objetos por GPU Object-ID a un cuarto de resolución (320x180).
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
 * @brief Selector de objetos por GPU Object-ID a 1/4 de resolución (320x180)
 *        para selección táctil en Wii U GamePad y clic de mouse en Windows OpenGL 3.3.
 */
class ObjectIdPicker {
public:
    static constexpr uint32_t PICK_WIDTH = 320u;  ///< Ancho del render target de selección en píxeles.
    static constexpr uint32_t PICK_HEIGHT = 180u; ///< Alto del render target de selección en píxeles.

    /** @brief Constructor por defecto. */
    ObjectIdPicker() noexcept = default;
    /** @brief Destructor que libera los recursos de GPU asociados. */
    ~ObjectIdPicker() { Shutdown(); }

    ObjectIdPicker(const ObjectIdPicker&) = delete;
    ObjectIdPicker& operator=(const ObjectIdPicker&) = delete;
    ObjectIdPicker(ObjectIdPicker&&) = delete;
    ObjectIdPicker& operator=(ObjectIdPicker&&) = delete;

    /**
     * @brief Inicializa el render target de selección, shaders y buffers de lectura.
     * @return true si la inicialización tuvo éxito; false en caso contrario.
     */
    [[nodiscard]] bool Initialize() noexcept;

    /**
     * @brief Libera todos los recursos gráficos del selector.
     */
    void Shutdown() noexcept;

    /**
     * @brief Inicia el pase de renderizado de identificadores de objeto.
     * @param viewMatrix Matriz de vista de la cámara activa.
     * @param projMatrix Matriz de proyección de la cámara activa.
     * @return true si el pase se inició correctamente; false en caso contrario.
     */
    [[nodiscard]] bool BeginPickPass(const Matrix4x4& viewMatrix, const Matrix4x4& projMatrix) noexcept;

    /**
     * @brief Renderiza una malla seleccionable codificando su identificador de 16 bits.
     * @param mesh Malla estática a dibujar en el buffer de selección.
     * @param modelMatrix Matriz de transformación de modelo a mundo.
     * @param objectId Identificador único de 16 bits del objeto (0 reservado para fondo).
     */
    void RenderPickableMesh(const StaticMesh& mesh, const Matrix4x4& modelMatrix, uint16_t objectId) noexcept;

    /**
     * @brief Finaliza el pase de selección y restaura el estado gráfico previo.
     */
    void EndPickPass() noexcept;

    /**
     * @brief Lee el identificador del objeto bajo las coordenadas normalizadas indicadas.
     * @param normX Coordenada horizontal normalizada en el rango [0, 1].
     * @param normY Coordenada vertical normalizada en el rango [0, 1].
     * @return Identificador de 16 bits del objeto o 0 si no hay objeto bajo el cursor.
     */
    [[nodiscard]] uint16_t ReadObjectId(float normX, float normY) const noexcept;

    /**
     * @brief Indica si el selector está inicializado y listo para usarse.
     * @return true si está listo; false en caso contrario.
     */
    [[nodiscard]] bool IsReady() const noexcept { return m_initialized; }

    /**
     * @brief Codifica un identificador de 16 bits en dos canales de 8 bits (R y G).
     * @param id Identificador de entrada de 16 bits.
     * @param outR Byte menos significativo almacenado en el canal rojo.
     * @param outG Byte más significativo almacenado en el canal verde.
     */
    static constexpr void EncodeIdToRG8(uint16_t id, uint8_t& outR, uint8_t& outG) noexcept {
        outR = static_cast<uint8_t>(id & 0xFFu);
        outG = static_cast<uint8_t>((id >> 8u) & 0xFFu);
    }

    /**
     * @brief Decodifica un identificador de 16 bits a partir de dos canales de 8 bits (R y G).
     * @param r Canal rojo (byte menos significativo).
     * @param g Canal verde (byte más significativo).
     * @return Identificador reconstruido de 16 bits.
     */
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
