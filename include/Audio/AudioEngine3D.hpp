#pragma once

/**
 * @file AudioEngine3D.hpp
 * @ingroup engine_audio
 * @brief Motor de audio espacial 3D con pool de voces, atenuación física, paneo y filtro LPF.
 */

#include "Audio/Audio3DTypes.hpp"
#include <array>
#include <cstdint>

namespace Neleo {

/**
 * @brief Motor de Audio Espacial 3D de Alto Rendimiento para Nintendo Wii U y Framework Multiplataforma.
 * 
 * Implementa las directivas del Hito 62:
 * 1. Voice Pool estático de 32 canales sin alocaciones en runtime.
 * 2. Atenuación física por distancia (Inverse Distance Clamped Model).
 * 3. Paneo azimutal estéreo con Ley de Potencia Constante (Constant-Power Panning).
 * 4. Oclusión acústica dinámica y atenuación subacuática mediante Filtro Paso Bajo (LPF) de 1 polo.
 * 5. Algoritmo determinista de robo de voces por prioridad (Priority Voice Stealing).
 * 6. Síntesis procedural integrada de clips de audio para ambientes sin dependencias externas.
 */
class AudioEngine3D {
public:
    /** @brief Número máximo de voces físicas mezcladas simultáneamente. */
    static constexpr size_t MAX_PHYSICAL_VOICES = 32;
    /** @brief Número máximo de voces virtuales rastreadas por el pool. */
    static constexpr size_t MAX_VIRTUAL_VOICES  = 128;
    /** @brief Capacidad total de ranuras de voz (igual a MAX_VIRTUAL_VOICES). */
    static constexpr size_t MAX_VOICES          = MAX_VIRTUAL_VOICES;

    /**
     * @brief Obtiene la instancia única del motor de audio 3D.
     * @return Referencia al singleton AudioEngine3D.
     */
    static AudioEngine3D& Instance() {
        static AudioEngine3D instance;
        return instance;
    }

    AudioEngine3D(const AudioEngine3D&) = delete;
    AudioEngine3D& operator=(const AudioEngine3D&) = delete;
    AudioEngine3D(AudioEngine3D&&) = delete;
    AudioEngine3D& operator=(AudioEngine3D&&) = delete;

    /**
     * @brief Inicializa el motor de audio 3D y genera los clips procedurales integrados.
     * @return true si la inicialización fue exitosa.
     */
    bool Init();

    /** @brief Detiene todas las voces activas y libera el estado del motor de audio 3D. */
    void Shutdown();

    /**
     * @brief Actualiza la posición, orientación y velocidad del oyente en el espacio 3D.
     * @param listener Estructura con los parámetros actuales del oyente.
     */
    void SetListener(const AudioListener3D& listener);

    /**
     * @brief Obtiene el estado actual del oyente 3D.
     * @return Copia de la configuración actual del oyente.
     */
    [[nodiscard]] AudioListener3D GetListener() const;

    /**
     * @brief Reproduce un clip de audio espacializado en 3D.
     * @param clip Clip de audio fuente.
     * @param emitter Parámetros físicos y acústicos de la fuente emisora.
     * @return Handle generacional de la voz asignada (inválido si falló).
     */
    SoundHandle PlaySound3D(const SoundClip& clip, const AudioEmitter3D& emitter);

    /**
     * @brief Reproduce un clip de audio 2D sin espacialización (interfaz o música auxiliar).
     * @param clip Clip de audio fuente.
     * @param volume Ganancia de reproducción en rango [0, 1].
     * @param loop true para reproducir en bucle continuo.
     * @param priority Prioridad de la voz para políticas de robo.
     * @param bus Bus de submezcla destino.
     * @return Handle generacional de la voz asignada.
     */
    SoundHandle PlaySound2D(const SoundClip& clip, float volume = 1.0f, bool loop = false,
                            uint8_t priority = 50, AudioBus bus = AudioBus::SFX);

    /**
     * @brief Establece el volumen de un bus de submezcla.
     * @param bus Bus de audio objetivo.
     * @param volume Ganancia del bus.
     */
    void SetBusVolume(AudioBus bus, float volume);

    /**
     * @brief Obtiene el volumen configurado de un bus de submezcla.
     * @param bus Bus de audio consultado.
     * @return Ganancia actual del bus.
     */
    [[nodiscard]] float GetBusVolume(AudioBus bus) const;

    /**
     * @brief Configura el nivel de mezcla húmeda (wet) de la reverberación acústica Schroeder.
     * @param wet Proporción de reverberación en rango [0, 1].
     */
    void SetReverbWetMix(float wet);

    /**
     * @brief Obtiene el nivel actual de mezcla húmeda de reverberación.
     * @return Proporción de reverberación en rango [0, 1].
     */
    [[nodiscard]] float GetReverbWetMix() const;

    /**
     * @brief Obtiene la ganancia actual aplicada por el envolvente de sidechain ducking.
     * @return Factor de atenuación actual del ducking.
     */
    [[nodiscard]] float GetActiveDuckingGain() const;

    /**
     * @brief Obtiene el último factor de desplazamiento Doppler calculado.
     * @return Factor de tono Doppler.
     */
    [[nodiscard]] float GetLastDopplerPitch() const;

    /**
     * @brief Actualiza dinámicamente los parámetros de un emisor activo.
     * @param handle Handle generacional de la voz a actualizar.
     * @param emitter Nuevos parámetros espaciales y acústicos.
     */
    void UpdateEmitter(SoundHandle handle, const AudioEmitter3D& emitter);

    /**
     * @brief Detiene la reproducción de una voz específica.
     * @param handle Handle generacional de la voz.
     */
    void StopSound(SoundHandle handle);

    /** @brief Detiene inmediatamente todas las voces activas en el pool. */
    void StopAllSounds();

    /**
     * @brief Consulta si una voz identificada por su handle sigue en reproducción.
     * @param handle Handle generacional de la voz.
     * @return true si el handle es válido y la voz está activa.
     */
    [[nodiscard]] bool IsPlaying(SoundHandle handle) const;

    /**
     * @brief Activa o desactiva el estado subacuático global del oyente.
     * @param isSubmerged true si el oyente está sumergido.
     */
    void SetSubmerged(bool isSubmerged);

    /**
     * @brief Indica si el oyente se encuentra actualmente en estado subacuático.
     * @return true si está sumergido.
     */
    [[nodiscard]] bool IsSubmerged() const;

    /**
     * @brief Mezcla las voces físicas activas en un búfer estéreo intercalado de 16 bits.
     * @param outStereoStream Búfer de salida PCM estéreo intercalado.
     * @param numFrames Número de fotogramas a mezclar.
     * @param masterVolume Volumen maestro global.
     */
    void MixAudio(int16_t* outStereoStream, int numFrames, float masterVolume);

    /**
     * @brief Obtiene un resumen telemétrico del estado actual del motor de audio 3D.
     * @return Estructura AudioEngineTelemetry con métricas de voces y oyente.
     */
    [[nodiscard]] AudioEngineTelemetry GetTelemetry() const;

    /**
     * @brief Obtiene el clip procedural de ambiente acuático integrado.
     * @return Referencia constante al clip de agua.
     */
    [[nodiscard]] const SoundClip& GetWaterAmbienceClip() const { return m_waterAmbienceClip; }

    /**
     * @brief Obtiene el clip procedural de zumbido de baliza integrado.
     * @return Referencia constante al clip de baliza.
     */
    [[nodiscard]] const SoundClip& GetBeaconHumClip() const { return m_beaconHumClip; }

    /**
     * @brief Obtiene el clip procedural de pisada integrado.
     * @return Referencia constante al clip de pisada.
     */
    [[nodiscard]] const SoundClip& GetFootstepClip() const { return m_footstepClip; }

    /**
     * @brief Obtiene el clip procedural de ambiente de viento integrado.
     * @return Referencia constante al clip de viento.
     */
    [[nodiscard]] const SoundClip& GetWindAmbienceClip() const { return m_windAmbienceClip; }

private:
    AudioEngine3D() = default;
    ~AudioEngine3D();

    void GenerateProceduralClips();
    size_t AllocateVoice(uint8_t priority, float perceivedLoudness);
    void CalculateVoiceGains(AudioVoice& voice, const AudioListener3D& listener);
    void RebalanceVirtualVoices() noexcept;

    std::array<AudioVoice, MAX_VOICES> m_voices{};
    AudioListener3D m_listener{};
    uint32_t m_stolenVoicesCounter{0};
    bool m_initialized{false};

    // Submix Buses, Sidechain Ducking y Schroeder Acoustic Reverb (Zero-Allocation)
    static constexpr size_t REVERB_DELAY_FRAMES = 2048;
    static constexpr size_t MIX_CHUNK_FRAMES = 512;
    std::array<float, static_cast<size_t>(AudioBus::Count)> m_busVolumes{1.0f, 0.85f, 1.0f, 0.90f};
    float m_duckingEnvelope{1.0f};
    float m_reverbWetMix{0.0f};
    float m_lastDopplerPitch{1.0f};
    std::array<float, REVERB_DELAY_FRAMES> m_reverbDelayL{};
    std::array<float, REVERB_DELAY_FRAMES> m_reverbDelayR{};
    size_t m_reverbCursorL{0};
    size_t m_reverbCursorR{0};
    float m_reverbDampL{0.0f};
    float m_reverbDampR{0.0f};
    std::array<float, MIX_CHUNK_FRAMES> m_reverbSendL{};
    std::array<float, MIX_CHUNK_FRAMES> m_reverbSendR{};

    // Clips de sonido procedurales sin dependencias de disco
    SoundClip m_waterAmbienceClip;
    SoundClip m_beaconHumClip;
    SoundClip m_footstepClip;
    SoundClip m_windAmbienceClip;
};

} // namespace Neleo
