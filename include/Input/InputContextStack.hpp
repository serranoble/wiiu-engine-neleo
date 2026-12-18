#pragma once

/**
 * @file InputContextStack.hpp
 * @ingroup engine_input
 * @brief Pila jerárquica Zero-Alloc de contextos de entrada para filtrado de acciones.
 */

#include "Input/ActionMapping.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace Neleo {

/**
 * @brief Capa jerárquica de contexto de entrada.
 */
struct InputContextLayer {
    InputContext context{InputContext::Gameplay3D}; ///< Contexto lógico asociado a la capa.
    uint8_t priority{0};                           ///< Prioridad de evaluación (mayor valor prevalece).
    bool blockLowerContexts{true};                 ///< Si bloquea la propagación hacia capas inferiores.
    uint32_t allowedActionMask{0xFFFFFFFFu};       ///< Máscara de bits de acciones permitidas en esta capa.
};

/**
 * @brief Pila jerárquica de contextos de entrada sin asignaciones dinámicas.
 *
 * Enruta y filtra acciones semánticas según prioridad (ej. DebugConsole > UIModal > Gameplay3D),
 * permitiendo bloquear contextos inferiores y consumir acciones ya atendidas en el fotograma actual.
 */
class InputContextStack {
public:
    /** @brief Número máximo de capas simultáneas en la pila de contextos. */
    static constexpr size_t MAX_LAYERS = 8;

    /** @brief Vacía todas las capas de la pila y reinicia las acciones consumidas. */
    void Clear() noexcept;

    /**
     * @brief Inserta o actualiza una capa de contexto en la pila ordenada por prioridad.
     * @param context Contexto de entrada a apilar.
     * @param priority Prioridad de la capa (mayor valor tiene precedencia).
     * @param blockLowerContexts true para impedir que las acciones pasen a capas inferiores.
     * @param allowedActionMask Máscara de bits de acciones permitidas en esta capa.
     * @return true si la capa se insertó o actualizó correctamente.
     */
    bool PushContext(InputContext context, uint8_t priority = 0,
                     bool blockLowerContexts = true,
                     uint32_t allowedActionMask = 0xFFFFFFFFu) noexcept;

    /**
     * @brief Retira la capa superior (de mayor prioridad) de la pila.
     * @return true si se retiró una capa, false si la pila estaba vacía.
     */
    bool PopContext() noexcept;

    /**
     * @brief Elimina una capa específica de la pila por su tipo de contexto.
     * @param context Contexto a eliminar.
     * @return true si el contexto existía y fue eliminado.
     */
    bool RemoveContext(InputContext context) noexcept;

    /** @brief Reinicia la máscara de acciones consumidas al inicio de cada fotograma. */
    void ResetFrameConsumptions() noexcept { m_consumedActionsMask = 0; }

    /**
     * @brief Marca una acción como consumida en el fotograma actual.
     * @param action Acción lógica a consumir.
     */
    void ConsumeAction(InputAction action) noexcept;

    /**
     * @brief Indica si una acción ya fue consumida en el fotograma actual.
     * @param action Acción lógica consultada.
     * @return true si la acción ya fue consumida.
     */
    [[nodiscard]] bool IsActionConsumed(InputAction action) const noexcept;

    /**
     * @brief Evalúa si el contexto `queryContext` tiene permiso para recibir `action` en este fotograma.
     * @param queryContext Contexto que consulta la acción.
     * @param action Acción lógica consultada.
     * @return true si el contexto puede procesar la acción.
     */
    [[nodiscard]] bool IsActionAllowed(InputContext queryContext, InputAction action) const noexcept;

    /**
     * @brief Obtiene el contexto activo en la cima de la pila.
     * @return Contexto de mayor prioridad (o Gameplay3D si está vacía).
     */
    [[nodiscard]] InputContext GetActiveContext() const noexcept;

    /**
     * @brief Obtiene la cantidad actual de capas en la pila.
     * @return Profundidad actual de la pila.
     */
    [[nodiscard]] size_t GetDepth() const noexcept { return m_count; }

    /**
     * @brief Indica si la pila de contextos está vacía.
     * @return true si no hay capas apiladas.
     */
    [[nodiscard]] bool IsEmpty() const noexcept { return m_count == 0; }

private:
    std::array<InputContextLayer, MAX_LAYERS> m_layers{};
    size_t m_count{0};
    uint32_t m_consumedActionsMask{0};
};

} // namespace Neleo
