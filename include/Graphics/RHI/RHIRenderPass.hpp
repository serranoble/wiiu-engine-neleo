#pragma once

/**
 * @file RHIRenderPass.hpp
 * @ingroup engine_graphics
 * @brief Abstracción de render pass y limpieza de superficies en GX2.
 */

#include <cstdint>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/clear.h>
#include <gx2/context.h>
#include <gx2/mem.h>
#include <gx2/state.h>
#include <gx2/surface.h>
#endif

namespace Neleo {

/**
 * @brief Acción de carga al iniciar un pase de renderizado RHI.
 */
enum class RHILoadAction : uint8_t {
    Load = 0, ///< Preserva el contenido previo del render target.
    Clear,    ///< Limpia el render target con el valor especificado.
    DontCare  ///< No garantiza el contenido previo (permite optimizaciones de ancho de banda).
};

/**
 * @brief Acción de almacenamiento al finalizar un pase de renderizado RHI.
 */
enum class RHIStoreAction : uint8_t {
    Store = 0, ///< Guarda el resultado del pase en memoria.
    DontCare   ///< Descarta el contenido tras el pase (p. ej. profundidad transitoria).
};

/**
 * @brief Banderas de acceso a recursos para insertar barreras e invalidaciones de caché.
 */
enum class RHIAccessFlags : uint16_t {
    None                 = 0,      ///< Sin acceso previo o posterior especificado.
    ColorAttachmentWrite = 1 << 0, ///< Escritura como render target de color.
    DepthStencilWrite    = 1 << 1, ///< Escritura como búfer de profundidad/estarcido.
    ShaderResourceRead   = 1 << 2, ///< Lectura como textura o recurso de shader.
    TransferWrite        = 1 << 3, ///< Escritura mediante transferencia o limpieza DMA.
    All                  = 0xFFFF  ///< Todos los modos de acceso.
};

/** @brief Combina dos máscaras RHIAccessFlags mediante OR bit a bit. @param a Primera máscara. @param b Segunda máscara. @return Máscara combinada. */
inline constexpr RHIAccessFlags operator|(RHIAccessFlags a, RHIAccessFlags b) noexcept {
    return static_cast<RHIAccessFlags>(static_cast<uint16_t>(a) | static_cast<uint16_t>(b));
}

/** @brief Intersecta dos máscaras RHIAccessFlags mediante AND bit a bit. @param a Primera máscara. @param b Segunda máscara. @return Máscara resultante. */
inline constexpr RHIAccessFlags operator&(RHIAccessFlags a, RHIAccessFlags b) noexcept {
    return static_cast<RHIAccessFlags>(static_cast<uint16_t>(a) & static_cast<uint16_t>(b));
}

/** @brief Invierte los bits de una máscara RHIAccessFlags. @param a Máscara de entrada. @return Máscara invertida. */
inline constexpr RHIAccessFlags operator~(RHIAccessFlags a) noexcept {
    return static_cast<RHIAccessFlags>(~static_cast<uint16_t>(a));
}

/** @brief Comprueba si alguno de los bits de query está activo en mask. @param mask Máscara principal. @param query Bits a consultar. @return true si hay intersección no nula. */
inline constexpr bool HasAny(RHIAccessFlags mask, RHIAccessFlags query) noexcept {
    return (static_cast<uint16_t>(mask) & static_cast<uint16_t>(query)) != 0;
}

/**
 * @brief Descriptor declarativo de pase de renderizado e inserción de barreras.
 */
struct RHIRenderPassDesc {
    const char* name{"RenderPass"};                                                           ///< Nombre de depuración del pase.
    RHILoadAction colorLoadAction{RHILoadAction::Load};                                       ///< Acción de carga para el búfer de color.
    RHIStoreAction colorStoreAction{RHIStoreAction::Store};                                   ///< Acción de almacenamiento para el búfer de color.
    RHILoadAction depthLoadAction{RHILoadAction::Load};                                       ///< Acción de carga para el búfer de profundidad.
    RHIStoreAction depthStoreAction{RHIStoreAction::Store};                                   ///< Acción de almacenamiento para el búfer de profundidad.

    float clearColor[4]{0.0f, 0.0f, 0.0f, 1.0f};                                              ///< Color RGBA de limpieza si colorLoadAction es Clear.
    float clearDepth{1.0f};                                                                   ///< Valor de limpieza de profundidad si depthLoadAction es Clear.
    uint8_t clearStencil{0};                                                                  ///< Valor de limpieza de estarcido.

    RHIAccessFlags initialAccess{RHIAccessFlags::None};                                       ///< Estado de acceso previo del recurso.
    RHIAccessFlags finalAccess{RHIAccessFlags::ColorAttachmentWrite | RHIAccessFlags::DepthStencilWrite}; ///< Estado de acceso al finalizar el pase.

#if defined(__WIIU__) || defined(__wiiu__)
    GX2ContextState* contextState{nullptr}; ///< Contexto GX2 activo.
    GX2ColorBuffer* colorBuffer{nullptr};   ///< Búfer de color GX2 destino.
    GX2DepthBuffer* depthBuffer{nullptr};   ///< Búfer de profundidad GX2 destino.
#else
    void* contextState{nullptr};            ///< Puntero opaco al contexto gráfico en escritorio.
    void* colorBuffer{nullptr};             ///< Puntero opaco al búfer de color en escritorio.
    void* depthBuffer{nullptr};             ///< Puntero opaco al búfer de profundidad en escritorio.
#endif

    bool autoInvalidateCaches{true};        ///< Invalida automáticamente cachés de GPU al iniciar si es necesario.
    bool autoFlushOnEnd{true};              ///< Ejecuta flush de caché al finalizar el pase.
    bool enableHiZFastClear{true};          ///< Habilita limpieza rápida HiZ en hardware Latte.
};

/**
 * @brief Orquestador de pases de renderizado con resolución automática de riesgos de hardware (Barriers).
 */
class RHIRenderPass {
public:
    /** @brief Inicia un pase de renderizado aplicando acciones de carga y barreras. @param desc Descriptor del pase. */
    static void Begin(const RHIRenderPassDesc& desc);
    /** @brief Finaliza el pase de renderizado activo ejecutando flush/barreras de salida. */
    static void End();

    /** @brief Indica si hay un pase de renderizado actualmente abierto. @return true si está dentro de Begin/End. */
    [[nodiscard]] static bool IsInsidePass() noexcept { return s_insidePass; }
    /** @brief Devuelve el descriptor del pase activo. @return Referencia constante a RHIRenderPassDesc. */
    [[nodiscard]] static const RHIRenderPassDesc& GetActivePassDesc() noexcept { return s_activeDesc; }
    /** @brief Devuelve el número total de pases ejecutados desde el último reinicio. @return Conteo de pases. */
    [[nodiscard]] static uint32_t GetPassCount() noexcept { return s_passCount; }
    /** @brief Reinicia el contador de pases ejecutados. */
    static void ResetStats() noexcept { s_passCount = 0; }

private:
    static inline bool s_insidePass{false};
    static inline RHIRenderPassDesc s_activeDesc{};
    static inline uint32_t s_passCount{0};
};

/**
 * @brief Guarda RAII para pases de renderizado declarativos.
 */
class ScopedRenderPass {
public:
    /** @brief Constructor RAII que inicia el pase de renderizado. @param desc Descriptor del pase. */
    explicit ScopedRenderPass(const RHIRenderPassDesc& desc) {
        RHIRenderPass::Begin(desc);
    }
    /** @brief Destructor RAII que finaliza el pase de renderizado. */
    ~ScopedRenderPass() {
        RHIRenderPass::End();
    }

    ScopedRenderPass(const ScopedRenderPass&) = delete;
    ScopedRenderPass& operator=(const ScopedRenderPass&) = delete;
    ScopedRenderPass(ScopedRenderPass&&) = delete;
    ScopedRenderPass& operator=(ScopedRenderPass&&) = delete;
};

} // namespace Neleo
