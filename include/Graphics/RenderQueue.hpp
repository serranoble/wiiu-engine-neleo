#pragma once

/**
 * @file RenderQueue.hpp
 * @ingroup engine_graphics
 * @brief Cola de renderizado ordenada por clave de 64 bits y capas lógicas.
 */

#include "Graphics/Math3D.hpp"
#include "Graphics/MaterialSystem.hpp"
#include "Core/ECS/Components/MaterialComponent.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace Neleo {

class ForwardRendererGX2;

/**
 * @brief Capas lógicas de ordenamiento en la cola de renderizado.
 */
enum class RenderLayer : uint8_t {
    DepthPrePass = 0, ///< Pase previo de profundidad (Early-Z).
    Opaque       = 1, ///< Geometría opaca estándar.
    AlphaCutout  = 2, ///< Geometría con recorte alfa (alpha test / discard).
    Skybox       = 3, ///< Cúpula del cielo renderizada tras los opacos.
    Transparent  = 4, ///< Geometría translúcida ordenada Back-to-Front.
    Overlay      = 5  ///< Elementos superpuestos de depuración o HUD 3D.
};

/**
 * @brief Comando de dibujo sin estado agnóstico a hardware con clave de ordenamiento de 64 bits.
 */
struct RenderCommand {
    uint64_t sortKey{0};                  ///< Clave de ordenamiento de 64 bits.
    RenderLayer layer{RenderLayer::Opaque}; ///< Capa de renderizado asignada.

    void* vbo{nullptr};                   ///< Puntero al Vertex Buffer Object.
    void* ibo{nullptr};                   ///< Puntero al Index Buffer Object.
    uint32_t indexCount{0};               ///< Número de índices a dibujar.
    uint32_t vertexStride{48};            ///< Tamaño de cada vértice en bytes.
    bool use32BitIndices{false};          ///< Indica si los índices son de 32 bits.

    Matrix4x4 modelMatrix{};              ///< Matriz de transformación de modelo a mundo.

    RHITexturePtr diffuseTexture{nullptr}; ///< Textura difusa principal.
    RHITexturePtr envCubeMap{nullptr};     ///< Cubemap de entorno para reflexiones.
    float reflectionIntensity{0.0f};       ///< Intensidad de reflexión ambiental.
    bool normalMapEnabled{true};           ///< Habilita el mapeo de normales.
    float bumpScale{2.0f};                 ///< Factor de relieve del mapa de normales.
    float ambientIntensity{0.38f};         ///< Intensidad de iluminación ambiental.

    const Matrix4x4* boneMatrices{nullptr}; ///< Arreglo opcional de matrices de huesos para skinning LBS.
    uint32_t boneCount{0};                  ///< Número de huesos en el arreglo.
    bool isSkinned{false};                  ///< Indica si el comando usa skinning por GPU.
    bool clayMode{false};                   ///< Renderiza con material neutro de arcilla.

    BlendMode blendMode{BlendMode::Opaque}; ///< Modo de mezcla alfa.
    bool depthTest{true};                   ///< Habilita prueba de profundidad.
    bool depthWrite{true};                  ///< Habilita escritura en el buffer de profundidad.
};

/**
 * @brief Cola de renderizado sin estado con clave de 64 bits y cero asignaciones dinámicas.
 */
class RenderQueue {
public:
    static constexpr size_t MAX_COMMANDS = 512; ///< Capacidad máxima de comandos por cuadro.

    /** @brief Limpia la cola de comandos para el cuadro actual. */
    void Clear() noexcept { m_count = 0; }

    /**
     * @brief Construye una clave de ordenamiento de 64 bits.
     * @param layer Capa de renderizado.
     * @param blendMode Modo de mezcla alfa.
     * @param shaderId Identificador de shader.
     * @param materialId Identificador de material.
     * @param viewDepth Profundidad en espacio de vista.
     * @return Clave de 64 bits lista para ordenamiento.
     */
    [[nodiscard]] static uint64_t BuildSortKey(RenderLayer layer,
                                               BlendMode blendMode,
                                               uint16_t shaderId,
                                               uint16_t materialId,
                                               float viewDepth) noexcept;

    /**
     * @brief Encola un comando de dibujo si hay espacio disponible.
     * @param cmd Comando de renderizado a copiar.
     * @return true si se encoló correctamente; false si la cola está llena.
     */
    bool Submit(const RenderCommand& cmd) noexcept;

    /**
     * @brief Ordena los comandos encolados según su clave de 64 bits.
     */
    void Sort() noexcept;

    /**
     * @brief Despacha todos los comandos ordenados hacia ForwardRendererGX2.
     * @param renderer Renderizador destino.
     */
    void Flush(ForwardRendererGX2& renderer) const;

    /**
     * @brief Despacha únicamente comandos dentro del rango de capas `[minLayer, maxLayer]`.
     *        Permite intercalar `SkyboxRenderPass` entre `Opaque`/`AlphaCutout` y `Transparent`.
     * @param renderer Renderizador destino.
     * @param minLayer Capa mínima inclusiva.
     * @param maxLayer Capa máxima inclusiva.
     * @param earlyZEqualPass Indica si se debe usar comparación de profundidad EQUAL tras Depth Pre-Pass.
     */
    void FlushRange(ForwardRendererGX2& renderer,
                    RenderLayer minLayer,
                    RenderLayer maxLayer,
                    bool earlyZEqualPass = false) const;

    /**
     * @brief Despacha únicamente los comandos opacos en modo Depth Pre-Pass (Early-Z).
     * @param renderer Renderizador destino.
     */
    void FlushDepthPrePass(ForwardRendererGX2& renderer) const;

    /**
     * @brief Obtiene la cantidad de comandos actualmente encolados.
     * @return Número de comandos en la cola.
     */
    [[nodiscard]] size_t GetCommandCount() const noexcept { return m_count; }

    /**
     * @brief Obtiene el puntero al arreglo interno de comandos.
     * @return Puntero constante al arreglo de RenderCommand.
     */
    [[nodiscard]] const RenderCommand* GetCommands() const noexcept { return m_commands.data(); }

private:
    struct SortEntry {
        uint64_t key{0};
        uint16_t cmdIndex{0};
    };

    std::array<RenderCommand, MAX_COMMANDS> m_commands{};
    std::array<SortEntry, MAX_COMMANDS> m_sortEntries{};
    size_t m_count{0};
};

} // namespace Neleo
