#pragma once

/**
 * @file GameplayEventBus.hpp
 * @ingroup engine_core
 * @brief Bus de eventos de gameplay desacoplado sin asignaciones dinámicas.
 */

#include "Core/Containers/RingBuffer.hpp"
#include "Graphics/Math3D.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace Neleo {

/**
 * @brief Tipos de eventos de gameplay desacoplados.
 */
enum class GameplayEventType : uint8_t {
    None = 0,            ///< Evento nulo o sin inicializar.
    CollectiblePicked,   ///< Recolección de un objeto coleccionable.
    BouncePadActivated,  ///< Activación de una plataforma de impulso.
    LevelGoalReached,    ///< Llegada a la meta del nivel.
    RadialExplosion,     ///< Explosión radial con área de efecto.
    TimeScaleChanged,    ///< Cambio en la escala temporal del reloj de juego.
    AcousticZoneChanged, ///< Cambio de zona acústica ambiental.
    CameraModeChanged    ///< Cambio de modo de cámara activa.
};

/**
 * @brief Mensaje tipado de tamaño fijo para cola circular sin asignaciones en heap.
 */
struct GameplayEvent {
    GameplayEventType type{GameplayEventType::None}; ///< Tipo de evento emitido.
    uint32_t sourceEntityId{0};                      ///< Identificador de la entidad emisora.
    uint32_t targetEntityId{0};                      ///< Identificador de la entidad receptora.
    float value{0.0f};                               ///< Valor escalar asociado al evento.
    Point3D worldPosition{0.0f, 0.0f, 0.0f};         ///< Posición en coordenadas de mundo.
};

/**
 * @brief Notificación visual efímera (Toast) en el HUD generada a partir de eventos.
 */
struct GameplayToast {
    std::array<char, 48> message{}; ///< Texto corto de la notificación.
    uint32_t colorRGBA{0xFFFFFFFF}; ///< Color del texto en formato RGBA8888.
    float timeRemaining{0.0f};      ///< Tiempo de vida restante en segundos.
};

/**
 * @brief Bus de eventos de gameplay y cola de toasts sin asignaciones dinámicas.
 *
 * Implementa un ring buffer de capacidad fija (`MAX_QUEUED_EVENTS = 64`) junto con
 * un historial efímero de hasta `MAX_TOASTS = 3` notificaciones visibles en HUD.
 */
class GameplayEventBus {
public:
    static constexpr size_t MAX_QUEUED_EVENTS = 64; ///< Capacidad máxima de eventos en cola.
    static constexpr size_t MAX_TOASTS = 3;         ///< Número máximo de toasts simultáneos.

    /// @brief Construye un bus de eventos vacío.
    GameplayEventBus() noexcept = default;

    /// @brief Vacía la cola de eventos, reinicia contadores y limpia los toasts activos.
    void Clear() noexcept {
        m_queue.Clear();
        m_totalPublished = 0;
        for (auto& toast : m_toasts) {
            toast.message[0] = '\0';
            toast.timeRemaining = 0.0f;
            toast.colorRGBA = 0xFFFFFFFF;
        }
    }

    /**
     * @brief Publica un evento en la cola circular y opcionalmente registra un Toast en HUD.
     * @param ev Evento a encolar.
     * @param toastText Texto opcional para mostrar como notificación en HUD.
     * @param toastColor Color RGBA8888 del texto del toast.
     * @param toastDuration Duración visible del toast en segundos.
     * @return true si el evento fue publicado.
     */
    bool Publish(const GameplayEvent& ev,
                 const char* toastText = nullptr,
                 uint32_t toastColor = 0x80FFCCFF,
                 float toastDuration = 2.8f) noexcept {
        if (toastText != nullptr && toastText[0] != '\0') {
            PushToast(toastText, toastColor, toastDuration);
        }

        m_queue.PushOverwrite(ev);
        ++m_totalPublished;
        return true;
    }

    /**
     * @brief Extrae el siguiente evento pendiente en orden FIFO.
     * @param outEvent Estructura de salida donde se copia el evento extraído.
     * @return true si había un evento pendiente; false si la cola está vacía.
     */
    bool Poll(GameplayEvent& outEvent) noexcept {
        return m_queue.Pop(outEvent);
    }

    /**
     * @brief Actualiza los temporizadores de vida de los toasts activos.
     * @param realDt Delta de tiempo real en segundos.
     */
    void UpdateToasts(float realDt) noexcept {
        if (realDt <= 0.0f) {
            return;
        }
        for (auto& toast : m_toasts) {
            if (toast.timeRemaining > 0.0f) {
                toast.timeRemaining = std::max(0.0f, toast.timeRemaining - realDt);
                if (toast.timeRemaining == 0.0f) {
                    toast.message[0] = '\0';
                }
            }
        }
    }

    /// @brief Devuelve el arreglo fijo de toasts activos para renderizado en HUD.
    /// @return Referencia constante al arreglo de toasts.
    [[nodiscard]] const std::array<GameplayToast, MAX_TOASTS>& GetToasts() const noexcept {
        return m_toasts;
    }

    /// @brief Devuelve el total acumulado de eventos publicados desde el último Clear().
    /// @return Conteo total de eventos publicados.
    [[nodiscard]] uint32_t GetTotalPublished() const noexcept {
        return m_totalPublished;
    }

    /// @brief Devuelve el número de eventos actualmente pendientes en la cola.
    /// @return Conteo de eventos pendientes.
    [[nodiscard]] uint32_t GetPendingCount() const noexcept {
        return static_cast<uint32_t>(m_queue.Size());
    }

private:
    void PushToast(const char* text, uint32_t colorRGBA, float durationSec) noexcept {
        // Desplaza los toasts existentes hacia abajo para que el indice 0 sea el mas reciente
        for (size_t i = MAX_TOASTS - 1; i > 0; --i) {
            m_toasts[i] = m_toasts[i - 1];
        }
        GameplayToast& top = m_toasts[0];
        std::snprintf(top.message.data(), top.message.size(), "%s", text ? text : "");
        top.colorRGBA = colorRGBA;
        top.timeRemaining = std::clamp(durationSec, 0.1f, 10.0f);
    }

    RingBuffer<GameplayEvent, MAX_QUEUED_EVENTS> m_queue{};
    std::array<GameplayToast, MAX_TOASTS> m_toasts{};
    uint32_t m_totalPublished{0};
};

} // namespace Neleo
