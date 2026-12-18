#pragma once

/**
 * @file RHIPipelineState.hpp
 * @ingroup engine_graphics
 * @brief Definición de estados de pipeline gráfico (blend, depth, rasterizer) en RHI.
 */

#include "Core/ECS/Components/MaterialComponent.hpp"
#include <cstdint>
#include <type_traits>

#if defined(__WIIU__) || defined(__wiiu__)
#include <gx2/enum.h>
#include <gx2/state.h>
#endif

namespace Neleo {

#if defined(__WIIU__) || defined(__wiiu__)
inline constexpr uint8_t RHI_COMPARE_EQUAL  = static_cast<uint8_t>(GX2_COMPARE_FUNC_EQUAL);  // 2
inline constexpr uint8_t RHI_COMPARE_LEQUAL = static_cast<uint8_t>(GX2_COMPARE_FUNC_LEQUAL); // 3
inline constexpr uint8_t RHI_COMPARE_GEQUAL = static_cast<uint8_t>(GX2_COMPARE_FUNC_GEQUAL); // 6
inline constexpr uint8_t RHI_COMPARE_ALWAYS = static_cast<uint8_t>(GX2_COMPARE_FUNC_ALWAYS); // 7
inline constexpr uint8_t RHI_FRONT_FACE_CW  = static_cast<uint8_t>(GX2_FRONT_FACE_CW);     // 0
inline constexpr uint8_t RHI_FRONT_FACE_CCW = static_cast<uint8_t>(GX2_FRONT_FACE_CCW);     // 1
#else
inline constexpr uint8_t RHI_COMPARE_EQUAL  = 2; ///< Función de comparación: igual.
inline constexpr uint8_t RHI_COMPARE_LEQUAL = 3; ///< Función de comparación: menor o igual.
inline constexpr uint8_t RHI_COMPARE_GEQUAL = 6; ///< Función de comparación: mayor o igual.
inline constexpr uint8_t RHI_COMPARE_ALWAYS = 7; ///< Función de comparación: siempre pasa.
inline constexpr uint8_t RHI_FRONT_FACE_CW  = 0; ///< Orden de cara frontal en sentido horario (CW).
inline constexpr uint8_t RHI_FRONT_FACE_CCW = 1; ///< Orden de cara frontal en sentido antihorario (CCW).
#endif

// =============================================================================
// [OPT-262] Verificación en Tiempo de Compilación de Silicio Latte (Static Assertions)
// =============================================================================
#if defined(__WIIU__) || defined(__wiiu__)
static_assert(RHI_COMPARE_EQUAL == static_cast<uint8_t>(GX2_COMPARE_FUNC_EQUAL),
              "RHI_COMPARE_EQUAL must match GX2_COMPARE_FUNC_EQUAL in Cafe OS SDK");
static_assert(RHI_COMPARE_LEQUAL == static_cast<uint8_t>(GX2_COMPARE_FUNC_LEQUAL),
              "RHI_COMPARE_LEQUAL must match GX2_COMPARE_FUNC_LEQUAL in Cafe OS SDK");
static_assert(RHI_COMPARE_GEQUAL == static_cast<uint8_t>(GX2_COMPARE_FUNC_GEQUAL),
              "RHI_COMPARE_GEQUAL must match GX2_COMPARE_FUNC_GEQUAL in Cafe OS SDK");
static_assert(RHI_COMPARE_ALWAYS == static_cast<uint8_t>(GX2_COMPARE_FUNC_ALWAYS),
              "RHI_COMPARE_ALWAYS must match GX2_COMPARE_FUNC_ALWAYS in Cafe OS SDK");
static_assert(RHI_FRONT_FACE_CW == static_cast<uint8_t>(GX2_FRONT_FACE_CW),
              "RHI_FRONT_FACE_CW must match GX2_FRONT_FACE_CW in Cafe OS SDK");
static_assert(RHI_FRONT_FACE_CCW == static_cast<uint8_t>(GX2_FRONT_FACE_CCW),
              "RHI_FRONT_FACE_CCW must match GX2_FRONT_FACE_CCW in Cafe OS SDK");
#endif

/**
 * @brief Máscara de bits fuertemente tipada para seguimiento de dirty flags de estado RHI.
 */
enum class RHIStateBits : uint16_t {
    None        = 0,                                  ///< Sin cambios pendientes.
    DepthTest   = 1 << 0,                             ///< Cambio en prueba de profundidad.
    DepthWrite  = 1 << 1,                             ///< Cambio en escritura de profundidad.
    DepthFunc   = 1 << 2,                             ///< Cambio en función de comparación de profundidad.
    BlendMode   = 1 << 3,                             ///< Cambio en modo de mezcla.
    CullEnable  = 1 << 4,                             ///< Cambio en descarte de caras traseras.
    FrontFace   = 1 << 5,                             ///< Cambio en orden de vértices frontales (CW/CCW).
    AllDepth    = DepthTest | DepthWrite | DepthFunc, ///< Todos los bits de profundidad.
    AllBlend    = BlendMode,                          ///< Todos los bits de mezcla.
    AllRaster   = CullEnable | FrontFace,             ///< Todos los bits de rasterización.
    All         = 0xFFFF                              ///< Todos los bits de estado.
};

/** @brief Combina dos máscaras RHIStateBits mediante OR bit a bit. @param a Primera máscara. @param b Segunda máscara. @return Máscara combinada. */
inline constexpr RHIStateBits operator|(RHIStateBits a, RHIStateBits b) noexcept {
    return static_cast<RHIStateBits>(static_cast<uint16_t>(a) | static_cast<uint16_t>(b));
}

/** @brief Intersecta dos máscaras RHIStateBits mediante AND bit a bit. @param a Primera máscara. @param b Segunda máscara. @return Máscara resultante. */
inline constexpr RHIStateBits operator&(RHIStateBits a, RHIStateBits b) noexcept {
    return static_cast<RHIStateBits>(static_cast<uint16_t>(a) & static_cast<uint16_t>(b));
}

/** @brief Invierte los bits de una máscara RHIStateBits. @param a Máscara de entrada. @return Máscara invertida. */
inline constexpr RHIStateBits operator~(RHIStateBits a) noexcept {
    return static_cast<RHIStateBits>(~static_cast<uint16_t>(a));
}

/** @brief Comprueba si alguno de los bits de query está activo en mask. @param mask Máscara principal. @param query Bits a consultar. @return true si hay intersección no nula. */
inline constexpr bool HasAny(RHIStateBits mask, RHIStateBits query) noexcept {
    return (static_cast<uint16_t>(mask) & static_cast<uint16_t>(query)) != 0;
}

/**
 * @brief Resultado de validación de invariantes de silicio para RHIPipelineState.
 */
enum class RHIValidationResult : uint8_t {
    Valid = 0,              ///< Estado válido para silicio Latte/OpenGL.
    InvalidDepthFunc,       ///< Función de profundidad fuera de rango.
    InvalidFrontFace,       ///< Orden de cara frontal inválido.
    HazardDepthWriteAlways  ///< Peligro: escritura de profundidad con ALWAYS en superficie translúcida.
};

/**
 * @brief Estado inmutable de pipeline RHI (PSO).
 *
 * Encapsula la configuración de profundidad, estarcido, mezcla y rasterizado.
 * Genera un hash compacto de 64 bits, valida invariantes de silicio y calcula
 * dirty flags diferenciales para despacho branchless en PPC 750CL.
 */
struct RHIPipelineState {
    bool depthTest{true};                  ///< Habilita la prueba de profundidad.
    bool depthWrite{true};                 ///< Habilita la escritura en el búfer de profundidad.
    uint8_t depthFunc{RHI_COMPARE_LEQUAL}; ///< Función de comparación de profundidad (p. ej. LEQUAL).
    BlendMode blendMode{BlendMode::Opaque};///< Modo de mezcla alfa/color.
    bool cullEnable{false};                ///< Habilita el descarte de caras traseras.
    uint8_t frontFace{RHI_FRONT_FACE_CCW}; ///< Orientación de cara frontal (CW o CCW).

    /** @brief Constructor por defecto con estado opaco estándar. */
    constexpr RHIPipelineState() noexcept = default;

    /**
     * @brief Construye un estado de pipeline explícito.
     * @param dTest Habilitar prueba de profundidad.
     * @param dWrite Habilitar escritura de profundidad.
     * @param dFunc Función de comparación de profundidad.
     * @param bMode Modo de mezcla.
     * @param cull Habilitar backface culling.
     * @param fFace Orientación de cara frontal.
     */
    constexpr RHIPipelineState(bool dTest, bool dWrite, uint8_t dFunc,
                               BlendMode bMode, bool cull = false, uint8_t fFace = RHI_FRONT_FACE_CCW) noexcept
        : depthTest(dTest), depthWrite(dWrite), depthFunc(dFunc),
          blendMode(bMode), cullEnable(cull), frontFace(fFace) {}

    /** @brief Calcula un hash compacto de 64 bits del estado de pipeline. @return Hash de 64 bits. */
    [[nodiscard]] constexpr uint64_t ComputeHash() const noexcept {
        uint64_t h = 0;
        h |= static_cast<uint64_t>(depthTest ? 1 : 0) << 0;
        h |= static_cast<uint64_t>(depthWrite ? 1 : 0) << 1;
        h |= static_cast<uint64_t>(depthFunc & 0x0F) << 2;
        h |= static_cast<uint64_t>(static_cast<uint8_t>(blendMode) & 0x0F) << 6;
        h |= static_cast<uint64_t>(cullEnable ? 1 : 0) << 10;
        h |= static_cast<uint64_t>(frontFace & 0x03) << 11;
        return h;
    }

    /** @brief Devuelve el hash de 64 bits del estado. @return Hash de 64 bits. */
    [[nodiscard]] constexpr uint64_t GetHash() const noexcept {
        return ComputeHash();
    }

    /** @brief Calcula la máscara diferencial de bits entre este estado y otro. @param other Estado a comparar. @return Máscara RHIStateBits con los campos distintos. */
    [[nodiscard]] constexpr RHIStateBits ComputeDiff(const RHIPipelineState& other) const noexcept {
        uint16_t diff = 0;
        if (depthTest != other.depthTest)   diff |= static_cast<uint16_t>(RHIStateBits::DepthTest);
        if (depthWrite != other.depthWrite) diff |= static_cast<uint16_t>(RHIStateBits::DepthWrite);
        if (depthFunc != other.depthFunc)   diff |= static_cast<uint16_t>(RHIStateBits::DepthFunc);
        if (blendMode != other.blendMode)   diff |= static_cast<uint16_t>(RHIStateBits::BlendMode);
        if (cullEnable != other.cullEnable) diff |= static_cast<uint16_t>(RHIStateBits::CullEnable);
        if (frontFace != other.frontFace)   diff |= static_cast<uint16_t>(RHIStateBits::FrontFace);
        return static_cast<RHIStateBits>(diff);
    }

    /** @brief Valida los invariantes de silicio del estado de pipeline. @return Resultado de validación. */
    [[nodiscard]] constexpr RHIValidationResult Validate() const noexcept {
        if (depthFunc > 7) {
            return RHIValidationResult::InvalidDepthFunc; // GX2_COMPARE_FUNC máximo es 7 (ALWAYS)
        }
        if (frontFace > 1) {
            return RHIValidationResult::InvalidFrontFace; // 0 = CW, 1 = CCW
        }
        // Detección de peligro: depthWrite activado con compare func ALWAYS en superficies translúcidas
        if (depthWrite && depthFunc == RHI_COMPARE_ALWAYS && blendMode != BlendMode::Opaque && blendMode != BlendMode::AlphaCutout) {
            return RHIValidationResult::HazardDepthWriteAlways;
        }
        return RHIValidationResult::Valid;
    }

    /** @brief Indica si el estado cumple todas las validaciones de silicio. @return true si es válido. */
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return Validate() == RHIValidationResult::Valid;
    }

    /** @brief Compara igualdad exacta campo a campo. @param other Otro estado. @return true si son idénticos. */
    [[nodiscard]] constexpr bool operator==(const RHIPipelineState& other) const noexcept {
        return depthTest == other.depthTest &&
               depthWrite == other.depthWrite &&
               depthFunc == other.depthFunc &&
               blendMode == other.blendMode &&
               cullEnable == other.cullEnable &&
               frontFace == other.frontFace;
    }

    /** @brief Operador de desigualdad entre estados de pipeline. @param other Estado a comparar. @return true si difieren en algún campo. */
    [[nodiscard]] constexpr bool operator!=(const RHIPipelineState& other) const noexcept {
        return !(*this == other);
    }

    /**
     * @brief Construye un RHIPipelineState a partir de un MaterialComponent ECS.
     * @param mat Componente de material origen.
     * @return Estado de pipeline equivalente.
     */
    [[nodiscard]] static constexpr RHIPipelineState FromMaterial(const MaterialComponent& mat) noexcept {
        return RHIPipelineState(
            mat.depthTest,
            mat.depthWrite,
            RHI_COMPARE_LEQUAL, // 3 = GX2_COMPARE_FUNC_LEQUAL
            mat.blendMode,
            false,
            RHI_FRONT_FACE_CCW  // 1 = GX2_FRONT_FACE_CCW
        );
    }
};

static_assert(std::is_standard_layout_v<RHIPipelineState>, "RHIPipelineState must be standard layout POD");

} // namespace Neleo
