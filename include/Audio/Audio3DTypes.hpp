#pragma once

/**
 * @file Audio3DTypes.hpp
 * @ingroup engine_audio
 * @brief Tipos fundamentales, handles generacionales y descriptores de audio espacial 3D.
 */

#include "Graphics/Math3D.hpp"
#include <cstdint>
#include <vector>
#include <string>

namespace Neleo {

/**
 * @brief Handle generacional seguro de 32 bits para un canal de voz de audio activo.
 * Previene acceso a voces recicladas o robadas por el Voice Pool.
 */
struct SoundHandle {
    uint16_t voiceIndex{0xFFFF}; ///< Índice de ranura en el pool de voces (`0xFFFF` = inválido).
    uint16_t generation{0};      ///< Contador generacional para detectar reciclaje de voz.

    /**
     * @brief Indica si el handle apunta a una ranura válida.
     * @return true si el índice de voz es distinto de 0xFFFF; false en caso contrario.
     */
    [[nodiscard]] constexpr bool IsValid() const noexcept {
        return voiceIndex != 0xFFFF;
    }

    /**
     * @brief Operador de igualdad.
     * @param o Handle con el que comparar.
     * @return true si ambos handles tienen el mismo índice y generación.
     */
    constexpr bool operator==(const SoundHandle& o) const noexcept {
        return voiceIndex == o.voiceIndex && generation == o.generation;
    }
    /**
     * @brief Operador de desigualdad.
     * @param o Handle con el que comparar.
     * @return true si los handles difieren en índice o generación.
     */
    constexpr bool operator!=(const SoundHandle& o) const noexcept {
        return !(*this == o);
    }
};

/**
 * @brief Búfer de audio PCM en memoria (mono o estéreo, 16-bit signed @ 48kHz).
 */
struct SoundClip {
    std::string name;              ///< Nombre identificador del clip.
    std::vector<int16_t> samples;  ///< Muestras PCM de 16 bits con signo.
    int channels{1};               ///< 1 = mono (espacializable 3D), 2 = estéreo plano.
    int sampleRate{48000};         ///< Frecuencia de muestreo en Hz.

    /**
     * @brief Devuelve el número total de cuadros de audio (`samples.size() / channels`).
     * @return Número de cuadros de audio PCM en el clip.
     */
    [[nodiscard]] size_t GetFrameCount() const noexcept {
        if (channels <= 0) return 0;
        return samples.size() / static_cast<size_t>(channels);
    }
};

/**
 * @brief Representación del oyente (cámara u oídos del jugador) en el espacio 3D.
 */
struct AudioListener3D {
    Point3D position{0.0f, 0.0f, 0.0f}; ///< Posición en mundo del oyente.
    Point3D forward{0.0f, 0.0f, -1.0f}; ///< Vector unitario hacia donde mira.
    Point3D up{0.0f, 1.0f, 0.0f};       ///< Vector vertical de orientación.
    Point3D velocity{0.0f, 0.0f, 0.0f}; ///< Velocidad en m/s para cálculo Doppler.
    bool isSubmerged{false};            ///< Oyente sumergido bajo el agua (aplica LPF subacuático).
};

/**
 * @brief Submix Buses jerárquicos para mezcla y Sidechain Ducking.
 */
enum class AudioBus : uint8_t {
    Master   = 0, ///< Bus maestro de salida.
    BGM      = 1, ///< Música de fondo.
    SFX      = 2, ///< Efectos de sonido.
    Ambience = 3, ///< Sonido ambiental.
    Count    = 4  ///< Número total de buses.
};

/**
 * @brief Parámetros físicos y acústicos de una fuente emisora de sonido 3D.
 */
struct AudioEmitter3D {
    Point3D position{0.0f, 0.0f, 0.0f}; ///< Posición en mundo de la fuente.
    Point3D velocity{0.0f, 0.0f, 0.0f}; ///< Velocidad en m/s para Doppler.
    float minDistance{1.5f};     ///< Distancia dentro de la cual el volumen es 100%.
    float maxDistance{35.0f};    ///< Distancia a partir de la cual el sonido se extingue.
    float rolloffFactor{1.0f};   ///< Factor de atenuación por distancia.
    float volume{1.0f};          ///< Ganancia intrínseca `[0.0, 1.0]`.
    float pitch{1.0f};           ///< Tono / velocidad de reproducción `[0.5, 2.0]`.
    float occlusion{0.0f};       ///< Oclusión acústica por obstáculos `[0.0 = libre, 1.0 = ocluido]`.
    bool isLooping{false};       ///< Si el sonido se repite indefinidamente.
    uint8_t priority{50};        ///< Prioridad de robo de voz (`0` = ambiente menor, `255` = crítico).
    AudioBus bus{AudioBus::SFX}; ///< Bus de submezcla destino.
    float alertRadius{0.0f};     ///< Radio de audibilidad para mecánicas de gameplay / sigilo.
};

/**
 * @brief Estado de procesamiento de una voz activa en el Voice Pool estático de 32 canales.
 */
struct AudioVoice {
    /** @name Estado y parámetros de reproducción de voz
     *  @{ */
    bool active{false};          ///< Indica si la voz está actualmente activa.
    uint16_t generation{1};      ///< Generación actual de la ranura para validar handles.
    const SoundClip* clip{nullptr}; ///< Puntero al clip de audio asociado.
    size_t sampleOffset{0};      ///< Índice entero actual dentro de `clip->samples`.
    float samplePhase{0.0f};     ///< Acumulador de fase fraccionario para Doppler y resampleo.
    float dopplerPitch{1.0f};    ///< Factor de tono efectivo (`pitch * dopplerShift`).
    bool isLooping{false};       ///< Si la reproducción se repite en bucle.
    uint8_t priority{50};        ///< Prioridad de la voz para políticas de robo.
    AudioBus bus{AudioBus::SFX}; ///< Bus de submezcla al que pertenece la voz.
    bool is3D{false};            ///< true si la voz tiene espacialización 3D.
    AudioEmitter3D emitter;      ///< Parámetros espaciales y acústicos del emisor.

    // Ganancias de volumen estéreo suavizadas (anti-zipper)
    float currentGainL{0.0f};    ///< Ganancia actual suavizada del canal izquierdo.
    float currentGainR{0.0f};    ///< Ganancia actual suavizada del canal derecho.
    float targetGainL{0.0f};     ///< Ganancia objetivo del canal izquierdo.
    float targetGainR{0.0f};     ///< Ganancia objetivo del canal derecho.

    // Filtro Paso Bajo (LPF) de 1 polo para simular oclusión acústica y medio subacuático
    // y[n] = y[n-1] + alpha * (x[n] - y[n-1])
    float lpfAlpha{1.0f};        ///< Coeficiente del filtro paso bajo (1.0 = transparente).
    float lpfStateL{0.0f};       ///< Estado previo del filtro en el canal izquierdo.
    float lpfStateR{0.0f};       ///< Estado previo del filtro en el canal derecho.

    // Telemetría para OSD y debug
    float distanceToListener{0.0f}; ///< Distancia calculada respecto al oyente en metros.
    float perceivedLoudness{0.0f};  ///< Sonoridad percibida usada para virtualización y robo.

    bool isVirtualized{false};   ///< true si la voz fue virtualizada por límite de canales físicos.
    bool isSleeping{false};      ///< true si la voz está dormida por distancia o silencio.
    /** @} */
};

/**
 * @brief Resumen diagnóstico del estado del motor de audio espacial 3D.
 */
struct AudioEngineTelemetry {
    /** @name Métricas de voces y oyente
     *  @{ */
    uint32_t activeVoices{0};          ///< Número de voces físicas activas.
    uint32_t totalVoices{32};          ///< Capacidad total del pool de voces físicas.
    uint32_t virtualizedVoices{0};     ///< Número de voces virtualizadas actualmente.
    uint32_t sleepingVoices{0};        ///< Número de voces dormidas por inaudibilidad.
    uint32_t maxVirtualVoices{128};    ///< Límite máximo de voces virtuales soportadas.
    uint32_t stolenVoicesTotal{0};     ///< Total acumulado de voces robadas por prioridad.
    float listenerX{0.0f};             ///< Coordenada X actual del oyente.
    float listenerY{0.0f};             ///< Coordenada Y actual del oyente.
    float listenerZ{0.0f};             ///< Coordenada Z actual del oyente.
    bool listenerSubmerged{false};     ///< Indica si el oyente está sumergido.
    float maxOcclusionInScene{0.0f};   ///< Máxima oclusión acústica registrada en la escena.
    /** @} */
};

} // namespace Neleo
