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
    Alpha              = 0, ///< Mezcla alfa estándar (SrcAlpha, OneMinusSrcAlpha).
    PremultipliedAlpha = 1, ///< Mezcla alfa premultiplicada (One, OneMinusSrcAlpha).
    Additive           = 2, ///< Mezcla aditiva (SrcAlpha, One).
    Multiply           = 3  ///< Mezcla multiplicativa (DstColor, OneMinusSrcAlpha).
};

/**
 * @brief Descriptor de emisión para un sprite 2D individual.
 */
struct SpriteDrawDesc {
    const GX2Texture* texture{nullptr};              ///< Textura fuente (nullptr usa textura blanca 1x1 por defecto).
    float x{0.0f};                                   ///< Posición X en espacio de mundo.
    float y{0.0f};                                   ///< Posición Y en espacio de mundo.
    float w{32.0f};                                  ///< Ancho del sprite en unidades de mundo.
    float h{32.0f};                                  ///< Alto del sprite en unidades de mundo.
    float pivotX{0.5f};                              ///< Pivote horizontal normalizado [0..1].
    float pivotY{0.5f};                              ///< Pivote vertical normalizado [0..1].
    float rotationRad{0.0f};                         ///< Rotación en radianes alrededor del pivote.
    float u0{0.0f};                                  ///< Coordenada U izquierda.
    float v0{0.0f};                                  ///< Coordenada V superior.
    float u1{1.0f};                                  ///< Coordenada U derecha.
    float v1{1.0f};                                  ///< Coordenada V inferior.
    ColorRGBA color{255, 255, 255, 255};             ///< Tinte RGBA del sprite.
    int8_t sortingLayer{0};                          ///< Capa de ordenación principal [-128..127].
    int16_t orderInLayer{0};                         ///< Orden secundario dentro de la capa.
    BlendMode2D blendMode{BlendMode2D::Alpha};       ///< Modo de mezcla.
    TextureFilter2D filter{TextureFilter2D::Nearest};///< Filtro de muestreo de textura.
    bool flipX{false};                               ///< Invierte horizontalmente las coordenadas U.
    bool flipY{false};                               ///< Invierte verticalmente las coordenadas V.
};

/**
 * @brief Lote de emisión agrupado por textura, modo de mezcla y filtrado.
 */
struct SpriteBatchRun {
    const GX2Texture* texture{nullptr};              ///< Textura asociada al lote.
    BlendMode2D blendMode{BlendMode2D::Alpha};       ///< Modo de mezcla del lote.
    TextureFilter2D filter{TextureFilter2D::Nearest};///< Filtro de textura del lote.
    uint32_t firstVertex{0u};                        ///< Índice del primer vértice en el búfer.
    uint32_t vertexCount{0u};                        ///< Cantidad de vértices del lote.
};

/**
 * @brief Renderizador 2D batcheado Zero-Alloc con ordenación determinista por capas y paridad PAL.
 */
class SpriteBatch2D {
public:
    static constexpr uint32_t MAX_SPRITES  = 2048u;            ///< Máximo de sprites encolables por lote.
    static constexpr uint32_t MAX_VERTICES = MAX_SPRITES * 6u; ///< Máximo de vértices por lote (6 por quad).
    static constexpr uint32_t MAX_RUNS     = MAX_SPRITES;      ///< Máximo de runs de estado por lote.

    /** @brief Devuelve la instancia singleton de SpriteBatch2D. @return Referencia al singleton. */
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
     * @param atlas Atlas de texturas origen.
     * @param regionIndex Índice de la región dentro del atlas.
     * @param x Posición horizontal en espacio lógico.
     * @param y Posición vertical en espacio lógico.
     * @param w Ancho del sprite en píxeles lógicos.
     * @param h Alto del sprite en píxeles lógicos.
     * @param rotationRad Ángulo de rotación en radianes.
     * @param tint Color de tinte multiplicativo RGBA.
     * @param sortingLayer Capa de ordenamiento principal.
     * @param orderInLayer Orden secundario dentro de la capa.
     * @param blendMode Modo de mezcla al renderizar.
     * @param flipX Indica si se invierte horizontalmente.
     * @param flipY Indica si se invierte verticalmente.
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
     * @param atlas Atlas de texturas origen.
     * @param regionIndex Índice de la región dentro del atlas.
     * @param borders Márgenes de los 9 cortes en píxeles.
     * @param x Posición horizontal en espacio lógico.
     * @param y Posición vertical en espacio lógico.
     * @param w Ancho total del panel.
     * @param h Alto total del panel.
     * @param tint Color de tinte multiplicativo RGBA.
     * @param sortingLayer Capa de ordenamiento principal.
     * @param orderInLayer Orden secundario dentro de la capa.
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

    /** @brief Indica si el renderizador 2D fue inicializado. @return true si está listo para dibujar. */
    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }
    /** @brief Devuelve la cantidad de sprites dibujados en el último End(). @return Número de sprites. */
    [[nodiscard]] uint32_t GetLastSpriteCount() const noexcept { return m_lastSpriteCount; }
    /** @brief Devuelve la cantidad de draw calls emitidos en el último End(). @return Número de draw calls. */
    [[nodiscard]] uint32_t GetLastDrawCallCount() const noexcept { return m_lastDrawCallCount; }
    /** @brief Devuelve la cantidad de sprites actualmente encolados antes de End(). @return Número de sprites en cola. */
    [[nodiscard]] uint32_t GetQueuedSpriteCount() const noexcept { return m_queuedCount; }
    /** @brief Devuelve el puntero al arreglo de vértices construidos en CPU. @return Puntero constante a SpriteVertex2D. */
    [[nodiscard]] const SpriteVertex2D* GetBuiltVertices() const noexcept { return m_vertices.data(); }
    /** @brief Devuelve la cantidad de vértices construidos en CPU. @return Número de vértices. */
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
