#pragma once

/**
 * @file MeshSocket.hpp
 * @ingroup engine_graphics
 * @brief Descriptores de sockets nombrados (.wmesh v3) para anclar efectos, ruedas, faros o chimeneas.
 */

#include "Graphics/Math3D.hpp"
#include <cstdint>

namespace Neleo::Graphics {

/**
 * @brief Punto de anclaje nombrado exportado desde nodos `Empty` en Blender (.wmesh v3).
 */
struct MeshSocket {
    char name[24]{};                      ///< Nombre ASCII del socket (p. ej. "exhaust_l", "chimney_0").
    Point3D localPos{0.0f, 0.0f, 0.0f};   ///< Posición local relativa al origen de la malla.
    float localRot[4]{0.0f, 0.0f, 0.0f, 1.0f}; ///< Cuaternión local (x, y, z, w).
};

/**
 * @brief Transformación Sub-UV por instancia para atlas de señales, carteles o matrículas.
 */
struct InstanceUVScaleBias {
    float scaleX{1.0f}; ///< Escala horizontal U.
    float scaleY{1.0f}; ///< Escala vertical V.
    float biasX{0.0f};  ///< Desplazamiento horizontal U.
    float biasY{0.0f};  ///< Desplazamiento vertical V.

    /**
     * @brief Calcula el rectángulo Sub-UV de una celda dentro de un atlas uniforme.
     * @param tileIndex Índice de celda en orden fila-mayor.
     * @param cols Columnas del atlas (> 0).
     * @param rows Filas del atlas (> 0).
     * @return Estructura `InstanceUVScaleBias` correspondiente.
     */
    [[nodiscard]] static constexpr InstanceUVScaleBias FromAtlasTile(uint32_t tileIndex, uint32_t cols, uint32_t rows) noexcept {
        if (cols == 0u || rows == 0u) {
            return InstanceUVScaleBias{};
        }
        const uint32_t c = tileIndex % cols;
        const uint32_t r = (tileIndex / cols) % rows;
        const float sx = 1.0f / static_cast<float>(cols);
        const float sy = 1.0f / static_cast<float>(rows);
        return InstanceUVScaleBias{sx, sy, static_cast<float>(c) * sx, static_cast<float>(r) * sy};
    }
};

} // namespace Neleo::Graphics
