#pragma once

/**
 * @file DisplayCompositor.hpp
 * @ingroup engine_graphics
 * @brief Compositor de salida dual para TV y GamePad DRC.
 */

#include "Core/ECS/Components/CameraComponent.hpp"
#include <cstdint>

namespace Neleo {

/**
 * @brief Modos de composición soportados para salida TV y GamePad DRC.
 */
enum class CompositorMode : uint8_t {
    TVOnly = 0,          ///< Renderiza únicamente en la salida de TV.
    DRCOnly,             ///< Renderiza únicamente en el GamePad DRC.
    PictureInPicture,    ///< Composición Picture-in-Picture.
    SplitDualView        ///< Vistas duales divididas de forma asimétrica.
};

/**
 * @brief Compositor asimétrico multi-pantalla para Nintendo Wii U.
 *
 * Gobierna las regiones de viewport y tijera (scissor) para la TV (1280x720) y el
 * GamePad DRC (854x480). Permite composición en pantalla completa, Picture-in-Picture
 * o vistas duales asimétricas en tiempo real.
 */
class DisplayCompositor {
public:
    /**
     * @brief Obtiene la instancia singleton del compositor.
     * @return Referencia a la instancia única de DisplayCompositor.
     */
    static DisplayCompositor& Instance() noexcept;

    /**
     * @brief Establece el modo de composición activo.
     * @param mode Nuevo modo de composición.
     */
    void SetMode(CompositorMode mode) noexcept { m_mode = mode; }

    /**
     * @brief Obtiene el modo de composición activo.
     * @return Modo de composición actual.
     */
    [[nodiscard]] CompositorMode GetMode() const noexcept { return m_mode; }

    /// Alterna al siguiente modo de composición disponible.
    void CycleMode() noexcept;

    /**
     * @brief Configura la región de hardware GX2 para la cámara indicada.
     * @param camera Cámara cuya región de viewport se aplicará.
     */
    void ApplyViewport(const CameraComponent& camera);

    /**
     * @brief Configura un viewport y scissor explícito en GX2.
     * @param x Coordenada X de origen en píxeles.
     * @param y Coordenada Y de origen en píxeles.
     * @param w Ancho del viewport en píxeles.
     * @param h Alto del viewport en píxeles.
     * @param minZ Profundidad mínima normalizada.
     * @param maxZ Profundidad máxima normalizada.
     */
    void SetExplicitViewport(float x, float y, float w, float h, float minZ = 0.0f, float maxZ = 1.0f);

    /**
     * @brief Obtiene el nombre legible del modo de composición actual.
     * @return Cadena con el nombre del modo.
     */
    [[nodiscard]] const char* GetModeName() const noexcept;

private:
    DisplayCompositor() noexcept = default;
    ~DisplayCompositor() = default;

    DisplayCompositor(const DisplayCompositor&) = delete;
    DisplayCompositor& operator=(const DisplayCompositor&) = delete;
    DisplayCompositor(DisplayCompositor&&) = delete;
    DisplayCompositor& operator=(DisplayCompositor&&) = delete;

    CompositorMode m_mode{CompositorMode::TVOnly};
};

} // namespace Neleo
