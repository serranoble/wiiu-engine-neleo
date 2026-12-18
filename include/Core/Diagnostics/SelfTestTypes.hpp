#pragma once

/**
 * @file SelfTestTypes.hpp
 * @ingroup engine_core
 * @brief Estructuras POD para resultados y reportes de autopruebas del motor.
 */

#include <array>
#include <cstddef>
#include <cstdint>

namespace Neleo::Diagnostics {

/**
 * @brief Resultado individual de una prueba automatizada de invariante del motor (POD Zero-Alloc).
 */
struct SelfTestItem {
    const char* subsystem{"CORE"}; ///< Nombre del subsistema evaluado.
    const char* name{"UNNAMED"};   ///< Nombre identificador de la prueba.
    const char* detail{""};        ///< Detalle o mensaje de diagnóstico opcional.
    bool passed{false};            ///< Resultado de la prueba (true = aprobada).
};

/**
 * @brief Reporte de capacidad fija en pila para pruebas de subsistemas o del motor completo.
 * @tparam MaxItems Capacidad máxima de ítems almacenados en el reporte.
 */
template <size_t MaxItems = 96u>
struct SelfTestReport {
    static constexpr size_t CAPACITY = MaxItems; ///< Capacidad máxima de ítems en el arreglo.

    std::array<SelfTestItem, MaxItems> items{}; ///< Arreglo fijo de resultados individuales.
    uint32_t totalCount{0u};                    ///< Total de pruebas registradas.
    uint32_t passedCount{0u};                   ///< Total de pruebas aprobadas.
    uint32_t failedCount{0u};                   ///< Total de pruebas fallidas.
    uint32_t droppedCount{0u};                  ///< Total de pruebas descartadas por exceder CAPACITY.

    /// @brief Reinicia todos los contadores del reporte a cero.
    void Reset() noexcept {
        totalCount = 0u;
        passedCount = 0u;
        failedCount = 0u;
        droppedCount = 0u;
    }

    /**
     * @brief Registra el resultado de una prueba individual.
     * @param subsystem Subsistema al que pertenece la prueba.
     * @param name Nombre de la prueba.
     * @param passed true si la prueba pasó; false si falló.
     * @param detail Mensaje de detalle opcional.
     */
    void Record(const char* subsystem, const char* name, bool passed, const char* detail = "") noexcept {
        if (totalCount < MaxItems) {
            items[totalCount] = SelfTestItem{subsystem, name, detail, passed};
        } else {
            ++droppedCount;
        }
        ++totalCount;
        if (passed) {
            ++passedCount;
        } else {
            ++failedCount;
        }
    }

    /// @brief Indica si se ejecutó al menos una prueba y todas aprobaron.
    /// @return true si totalCount > 0 y failedCount == 0.
    [[nodiscard]] bool AllPassed() const noexcept {
        return (totalCount > 0u) && (failedCount == 0u);
    }

    /// @brief Obtiene el primer resultado fallido del reporte.
    /// @return Puntero al primer SelfTestItem fallido, o nullptr si no hay fallos.
    [[nodiscard]] const SelfTestItem* GetFirstFailure() const noexcept {
        return GetNthFailure(0u);
    }

    /**
     * @brief Obtiene el n-ésimo resultado fallido del reporte.
     * @param failureIndex Índice base cero del fallo buscado.
     * @return Puntero al SelfTestItem correspondiente, o nullptr si no existe.
     */
    [[nodiscard]] const SelfTestItem* GetNthFailure(uint32_t failureIndex) const noexcept {
        const uint32_t stored = (totalCount < MaxItems) ? totalCount : static_cast<uint32_t>(MaxItems);
        uint32_t seen = 0u;
        for (uint32_t i = 0u; i < stored; ++i) {
            if (!items[i].passed) {
                if (seen == failureIndex) {
                    return &items[i];
                }
                ++seen;
            }
        }
        return nullptr;
    }
};

/// @brief Reporte estándar de autodiagnóstico completo del motor.
using EngineSelfTestReport = SelfTestReport<128u>;

} // namespace Neleo::Diagnostics
