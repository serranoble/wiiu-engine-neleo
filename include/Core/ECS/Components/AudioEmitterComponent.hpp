#pragma once

/**
 * @file AudioEmitterComponent.hpp
 * @ingroup engine_core
 * @brief Componente ECS emisor de audio espacial 3D con parámetros físicos y handle generacional.
 */

#include "Audio/Audio3DTypes.hpp"

namespace Neleo {

/**
 * @brief Componente emisor de sonido espacial 3D orientado a datos.
 * 
 * Vincula una fuente acústica tridimensional con el Voice Pool de 128 voces virtuales / 32 canales físicos de AudioEngine3D.
 * Almacena parámetros de atenuación física, rolloff, oclusión y handle generacional activo.
 */
struct AudioEmitterComponent {
    SoundHandle voiceHandle{};              ///< Handle generacional de la voz asignada en AudioEngine3D.
    AudioEmitter3D emitter{};               ///< Parámetros físicos del emisor acústico 3D.
    const SoundClip* clip{nullptr};         ///< Clip de audio asociado a reproducir.
    Point3D prevPosition{0.0f, 0.0f, 0.0f}; ///< Posición del frame anterior para cálculo Doppler.
    bool hasPrevPosition{false};            ///< true si prevPosition contiene un valor válido.
    bool isPlaying{false};                  ///< true si el emisor debe encontrarse reproduciendo.
    bool isDirty{true};                     ///< true si los parámetros cambiaron y requieren sincronización.

    /** @brief Constructor por defecto. */
    constexpr AudioEmitterComponent() noexcept = default;

    /**
     * @brief Construye un emisor de audio espacial 3D configurado.
     * @param audioClip Clip de sonido a reproducir.
     * @param volume Volumen inicial [0.0, 1.0].
     * @param minDistance Distancia mínima de atenuación en metros.
     * @param maxDistance Distancia máxima de alcance acústico en metros.
     * @param loop true para reproducción en bucle continuo.
     * @param priority Prioridad de voz en el Voice Pool.
     * @param audioBus Bus de mezcla destino.
     */
    explicit AudioEmitterComponent(const SoundClip* audioClip, float volume = 1.0f, float minDistance = 1.5f,
                                  float maxDistance = 35.0f, bool loop = false, uint8_t priority = 50,
                                  AudioBus audioBus = AudioBus::SFX) noexcept
        : clip(audioClip), hasPrevPosition(false), isPlaying(false), isDirty(true) {
        emitter.volume = volume;
        emitter.minDistance = minDistance;
        emitter.maxDistance = maxDistance;
        emitter.isLooping = loop;
        emitter.priority = priority;
        emitter.bus = audioBus;
    }

    /** @brief Inicia la reproducción del emisor y marca el componente como sucio. */
    void Play() noexcept {
        isPlaying = true;
        isDirty = true;
    }

    /** @brief Detiene la reproducción del emisor y marca el componente como sucio. */
    void Stop() noexcept {
        isPlaying = false;
        isDirty = true;
    }

    /**
     * @brief Ajusta el volumen del emisor.
     * @param vol Nuevo volumen [0.0, 1.0].
     */
    void SetVolume(float vol) noexcept {
        emitter.volume = vol;
        isDirty = true;
    }

    /**
     * @brief Ajusta el factor de oclusión acústica del emisor.
     * @param occ Factor de oclusión [0.0 = despejado, 1.0 = ocluido].
     */
    void SetOcclusion(float occ) noexcept {
        emitter.occlusion = occ;
        isDirty = true;
    }
};

} // namespace Neleo
