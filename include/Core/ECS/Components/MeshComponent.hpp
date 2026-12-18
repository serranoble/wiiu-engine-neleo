#pragma once

/**
 * @file MeshComponent.hpp
 * @ingroup engine_core
 * @brief Componente de malla 3D con descriptores de VBO, IBO y visibilidad en GPU.
 */

#include <cstdint>

namespace Neleo {

/**
 * @brief Componente de malla y geometría 3D orientado a datos.
 * 
 * Describe los búferes de GPU (VBO / IBO), recuentos de índices y primitivas para
 * renderizado directo en silicio AMD Latte GX2 o software renderer.
 */
struct MeshComponent {
    void* vbo{nullptr};        ///< Puntero opaco al Vertex Buffer Object en GPU.
    void* ibo{nullptr};        ///< Puntero opaco al Index Buffer Object en GPU.
    uint32_t indexCount{0};    ///< Número de índices a dibujar.
    uint32_t vertexCount{0};   ///< Número de vértices en el VBO.
    uint32_t primitiveMode{4}; ///< Modo de primitiva (por defecto 4 = triángulos).
    uint16_t vertexStride{32}; ///< Tamaño en bytes de cada vértice.
    uint8_t indexType{0};      ///< Tipo de índice: 0 = uint16_t, 1 = uint32_t.
    bool isVisible{true};      ///< true si la malla es visible para el renderizado.
    bool castShadows{true};    ///< true si la malla proyecta sombras.

    /** @brief Constructor por defecto. */
    constexpr MeshComponent() noexcept = default;

    /**
     * @brief Construye un componente de malla configurado.
     * @param pVbo Puntero al VBO.
     * @param pIbo Puntero al IBO.
     * @param indices Cantidad de índices.
     * @param vertices Cantidad de vértices.
     * @param primMode Modo de primitiva.
     * @param stride Stride de vértice en bytes.
     * @param idxType Tipo de índice (0 = U16, 1 = U32).
     */
    constexpr MeshComponent(void* pVbo, void* pIbo, uint32_t indices, uint32_t vertices = 0,
                            uint32_t primMode = 4, uint16_t stride = 32, uint8_t idxType = 0) noexcept
        : vbo(pVbo), ibo(pIbo), indexCount(indices), vertexCount(vertices),
          primitiveMode(primMode), vertexStride(stride), indexType(idxType),
          isVisible(true), castShadows(true) {}
};

} // namespace Neleo
