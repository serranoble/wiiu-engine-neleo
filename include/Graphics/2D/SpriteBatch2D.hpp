#pragma once

/**
 * @file SpriteBatch2D.hpp
 * @ingroup engine_graphics
 * @brief Renderizador batcheado de sprites 2D con ordenación por capas y paridad GX2/OpenGL 3.3.
 */

#include "Graphics/Color.hpp"
#include "Graphics/2D/Camera2D.hpp"
#include "Graphics/2D/TextureAtlas2D.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief Vértice compacto de 32 bytes (1 línea L1D Espresso) para SpriteBatch2D.
 */
struct SpriteVertex2D {
    float pos[2];   ///< Coordenada 2D en espacio de mundo.
    float uv[2];    ///< Coordenada UV en textura/atlas.
    float color[4]; ///< Color RGBA normalizado [0..1].
};
static_assert(sizeof(SpriteVertex2D) == 32u, "SpriteVertex2D must be 32 bytes (1 Espresso L1D line)");

/**
 * @brief Modos de mezcla soportados por SpriteBatch2D.
 */
enum class BlendMode2D : uint8_t {
    Alpha              = 0,
    PremultipliedAlpha = 1,
    Additive           = 2,
    Multiply           = 3
};

/**
 * @brief Descriptor de emisión para un sprite 2D individual.
 */
struct SpriteDrawDesc {
    const GX2Texture* texture{nullptr};
    float x{0.0f};
    float y{0.0f};
    float w{32.0f};
    float h{32.0f};
    float pivotX{0.5f};
    float pivotY{0.5f};
    float rotationRad{0.0f};
    float u0{0.0f};
    float v0{0.0f};
    float u1{1.0f};
    float v1{1.0f};
    ColorRGBA color{255, 255, 255, 255};
    int8_t sortingLayer{0};
    int16_t orderInLayer{0};
    BlendMode2D blendMode{BlendMode2D::Alpha};
    TextureFilter2D filter{TextureFilter2D::Nearest};
    bool flipX{false};
    bool flipY{false};
};

/**
 * @brief Lote de emisión agrupado por textura, modo de mezcla y filtrado.
 */
struct SpriteBatchRun {
    const GX2Texture* texture{nullptr};
    BlendMode2D blendMode{BlendMode2D::Alpha};
    TextureFilter2D filter{TextureFilter2D::Nearest};
    uint32_t firstVertex{0u};
    uint32_t vertexCount{0u};
};

/**
 * @brief Renderizador 2D batcheado Zero-Alloc con ordenación determinista por capas y paridad PAL.
 */
class SpriteBatch2D {
public:
    static constexpr uint32_t MAX_SPRITES  = 2048u;
    static constexpr uint32_t MAX_VERTICES = MAX_SPRITES * 6u;
    static constexpr uint32_t MAX_RUNS     = MAX_SPRITES;

    static SpriteBatch2D& Instance() noexcept;

    SpriteBatch2D(const SpriteBatch2D&) = delete;
    SpriteBatch2D& operator=(const SpriteBatch2D&) = delete;
    SpriteBatch2D(SpriteBatch2D&&) = delete;
    SpriteBatch2D& operator=(SpriteBatch2D&&) = delete;

    /**
     * @brief Inicializa los recursos GPU del renderizador 2D (shaders, VAO/FetchShader y VBOs).
     * @return true si la inicialización fue exitosa.
     */
    bool Init() noexcept;

    /**
     * @brief Libera los recursos GPU del renderizador 2D.
     */
    void Shutdown() noexcept;

    /**
     * @brief Avanza el índice de anillo de búferes VRAM al finalizar el fotograma.
     */
    void NextFrame() noexcept;

    /**
     * @brief Inicia un lote de dibujo 2D usando la matriz View-Projection de una Camera2D.
     * @param camera Cámara 2D activa.
     */
    void Begin(const Camera2D& camera) noexcept;

    /**
     * @brief Inicia un lote de dibujo 2D con proyección ortográfica directa (0..width, 0..height).
     * @param width Ancho lógico del viewport.
     * @param height Alto lógico del viewport.
     */
    void BeginOrtho(float width = 1280.0f, float height = 720.0f) noexcept;

    /**
     * @brief Encola un sprite 2D para ser ordenado y emitido en End().
     * @param desc Descriptor del sprite.
     */
    void Draw(const SpriteDrawDesc& desc) noexcept;

    /**
     * @brief Encola una región de un TextureAtlas2D.
     */
    void DrawRegion(const TextureAtlas2D& atlas,
                    uint32_t regionIndex,
                    float x,
                    float y,
                    float w,
                    float h,
                    float rotationRad = 0.0f,
                    const ColorRGBA& tint = ColorRGBA{255, 255, 255, 255},
                    int8_t sortingLayer = 0,
                    int16_t orderInLayer = 0,
                    BlendMode2D blendMode = BlendMode2D::Alpha,
                    bool flipX = false,
                    bool flipY = false) noexcept;

    /**
     * @brief Encola un panel o plataforma escalable de 9 cortes (9-slice) desde un atlas.
     */
    void DrawNineSlice(const TextureAtlas2D& atlas,
                       uint32_t regionIndex,
                       const NineSliceBorders& borders,
                       float x,
                       float y,
                       float w,
                       float h,
                       const ColorRGBA& tint = ColorRGBA{255, 255, 255, 255},
                       int8_t sortingLayer = 0,
                       int16_t orderInLayer = 0) noexcept;

    /**
     * @brief Ordena los sprites por sortKey, genera los vértices y emite los draw calls a la GPU.
     */
    void End() noexcept;

    /**
     * @brief Prepara vértices y runs en CPU sin emitir draw calls GPU (útil para pruebas unitarias).
     * @return Número de runs generados.
     */
    uint32_t BuildBatchesCPU() noexcept;

    /**
     * @brief Calcula la clave de ordenación de 64 bits para ordenamiento determinista.
     * @param layer Capa principal [-128..127].
     * @param order Orden dentro de la capa [-32768..32767].
     * @param blend Modo de mezcla.
     * @param filter Modo de filtrado.
     * @param texPtr Puntero de textura como entero.
     * @return Clave de 64 bits ordenable ascendentemente.
     */
    [[nodiscard]] static uint64_t ComputeSortKey(int8_t layer,
                                                 int16_t order,
                                                 BlendMode2D blend,
                                                 TextureFilter2D filter,
                                                 uintptr_t texPtr) noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }
    [[nodiscard]] uint32_t GetLastSpriteCount() const noexcept { return m_lastSpriteCount; }
    [[nodiscard]] uint32_t GetLastDrawCallCount() const noexcept { return m_lastDrawCallCount; }
    [[nodiscard]] uint32_t GetQueuedSpriteCount() const noexcept { return m_queuedCount; }
    [[nodiscard]] const SpriteVertex2D* GetBuiltVertices() const noexcept { return m_vertices.data(); }
    [[nodiscard]] uint32_t GetBuiltVertexCount() const noexcept { return m_vertexCount; }

private:
    SpriteBatch2D() noexcept = default;
    ~SpriteBatch2D() = default;

    struct QueuedSprite {
        uint64_t sortKey{0u};
        uint32_t submitIndex{0u};
        SpriteDrawDesc desc{};
    };

    void EmitQuadVertices(const SpriteDrawDesc& d) noexcept;
    void FlushGPU() noexcept;

    std::array<QueuedSprite, MAX_SPRITES> m_queue{};
    std::array<SpriteVertex2D, MAX_VERTICES> m_vertices{};
    std::array<SpriteBatchRun, MAX_RUNS> m_runs{};

    float m_viewProj[16]{
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    uint32_t m_queuedCount{0u};
    uint32_t m_vertexCount{0u};
    uint32_t m_runCount{0u};
    uint32_t m_lastSpriteCount{0u};
    uint32_t m_lastDrawCallCount{0u};
    bool m_initialized{false};
    bool m_inBatch{false};
};

} // namespace Neleo
