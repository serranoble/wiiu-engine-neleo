#pragma once

/**
 * @file AdaptiveMusicMixer.hpp
 * @ingroup engine_audio
 * @brief Mezclador lock-free de música adaptativa por capas (stems) con sincronización rítmica.
 */

#include <array>
#include <atomic>
#include <cstdint>

namespace Neleo {

/**
 * @brief [GEA 4a Ed. Cap. 15.6] Mezclador de Musica Adaptativa por Capas (Stems) con Beat-Sync.
 *
 * Opera 100% lock-free y Zero-Alloc dentro del hilo de mezcla de audio (sndcore2/AX o waveOut):
 * - Hasta MAX_STEMS pistas PCM estereo sincronizadas mediante un unico cursor de muestra.
 * - Los buffers PCM externos deben permanecer validos mientras el mixer este activo o hasta Reset()/Shutdown().
 * - Seqlocks de 32 bits separados para buffer (pcm, frameCount), ganancia inmediata y cola cuantizada Beat/Bar.
 * - Atomicos aislados a 32 bytes (alignas(32)) para cache L1D de IBM Espresso.
 */
class AdaptiveMusicMixer {
public:
    /** @brief Número máximo de pistas (stems) simultáneas soportadas. */
    static constexpr uint32_t MAX_STEMS = 4u;

    /** @brief Constructor por defecto. */
    AdaptiveMusicMixer() noexcept = default;
    /** @brief Destructor por defecto. */
    ~AdaptiveMusicMixer() noexcept = default;

    AdaptiveMusicMixer(const AdaptiveMusicMixer&) = delete;
    AdaptiveMusicMixer& operator=(const AdaptiveMusicMixer&) = delete;
    AdaptiveMusicMixer(AdaptiveMusicMixer&&) = delete;
    AdaptiveMusicMixer& operator=(AdaptiveMusicMixer&&) = delete;

    /**
     * @brief Configura la frecuencia de muestreo y la métrica musical del mezclador.
     * @param sampleRate Frecuencia de muestreo en Hz.
     * @param bpm Tempo en pulsos por minuto.
     * @param beatsPerBar Cantidad de pulsos por compás.
     */
    void Configure(uint32_t sampleRate = 48000u, float bpm = 120.0f, uint32_t beatsPerBar = 4u) noexcept;

    /** @brief Reinicia el cursor de reproducción, los acumuladores de tiempo y el estado de las pistas. */
    void Reset() noexcept;

    /**
     * @brief Asigna el búfer PCM estéreo intercalado de una pista (stem).
     * @param stemIdx Índice de la pista (menor que MAX_STEMS).
     * @param stereoPcm Puntero al búfer PCM de 16 bits estéreo (debe permanecer válido mientras el mezclador esté activo).
     * @param frameCount Número de fotogramas de audio (pares L/R) en el búfer.
     * @param initialGain Ganancia inicial de la pista en rango [0, 1].
     * @return true si el índice es válido y la pista se configuró correctamente.
     */
    [[nodiscard]] bool SetStemBuffer(uint32_t stemIdx,
                                     const int16_t* stereoPcm,
                                     uint32_t frameCount,
                                     float initialGain = 0.0f) noexcept;

    /**
     * @brief Aplica una ganancia objetivo de forma inmediata en el siguiente bloque de mezcla.
     * @param stemIdx Índice de la pista.
     * @param gain Ganancia objetivo.
     */
    void SetStemGainImmediate(uint32_t stemIdx, float gain) noexcept;

    /**
     * @brief Programa un cambio de ganancia cuantizado al siguiente pulso (beat).
     * @param stemIdx Índice de la pista.
     * @param targetGain Ganancia objetivo tras el fundido.
     * @param fadeSeconds Duración del fundido en segundos.
     * @return true si la solicitud se encoló correctamente.
     */
    [[nodiscard]] bool QueueStemGainOnNextBeat(uint32_t stemIdx, float targetGain, float fadeSeconds = 0.25f) noexcept;

    /**
     * @brief Programa un cambio de ganancia cuantizado al siguiente compás (bar).
     * @param stemIdx Índice de la pista.
     * @param targetGain Ganancia objetivo tras el fundido.
     * @param fadeSeconds Duración del fundido en segundos.
     * @return true si la solicitud se encoló correctamente.
     */
    [[nodiscard]] bool QueueStemGainOnNextBar(uint32_t stemIdx, float targetGain, float fadeSeconds = 0.25f) noexcept;

    /**
     * @brief Activa o pausa la reproducción de las pistas adaptativas.
     * @param playing true para reproducir, false para pausar.
     */
    void SetPlaying(bool playing) noexcept;

    /**
     * @brief Indica si el mezclador está reproduciendo actualmente.
     * @return true si está en reproducción.
     */
    [[nodiscard]] bool IsPlaying() const noexcept { return m_playing.load(std::memory_order_acquire); }

    /**
     * @brief Mezcla de forma aditiva todas las pistas activas sobre el búfer de salida.
     * @param outStereoInterleaved Búfer de salida PCM de 16 bits estéreo intercalado.
     * @param frameCount Número de fotogramas a mezclar.
     * @param masterGain Ganancia maestra aplicada a la suma de las pistas.
     */
    void MixAdditive(int16_t* outStereoInterleaved, uint32_t frameCount, float masterGain = 1.0f) noexcept;

    /**
     * @brief Obtiene la posición actual del cursor en muestras.
     * @return Cursor de muestra actual.
     */
    [[nodiscard]] uint32_t GetSampleCursor() const noexcept { return m_publishedCursor32.load(std::memory_order_acquire); }

    /**
     * @brief Obtiene la cantidad de muestras por pulso (beat).
     * @return Muestras por pulso.
     */
    [[nodiscard]] uint32_t GetSamplesPerBeat() const noexcept { return m_samplesPerBeat.load(std::memory_order_acquire); }

    /**
     * @brief Obtiene la cantidad de muestras por compás (bar).
     * @return Muestras por compás.
     */
    [[nodiscard]] uint32_t GetSamplesPerBar() const noexcept { return m_samplesPerBar.load(std::memory_order_acquire); }

    /**
     * @brief Obtiene el índice del pulso (beat) actual.
     * @return Pulso actual.
     */
    [[nodiscard]] uint32_t GetCurrentBeat() const noexcept { return m_publishedBeat.load(std::memory_order_acquire); }

    /**
     * @brief Obtiene el índice del compás (bar) actual.
     * @return Compás actual.
     */
    [[nodiscard]] uint32_t GetCurrentBar() const noexcept { return m_publishedBar.load(std::memory_order_acquire); }

    /**
     * @brief Consulta la ganancia actual observada de una pista.
     * @param stemIdx Índice de la pista.
     * @return Ganancia actual de la pista (0.0f si el índice es inválido).
     */
    [[nodiscard]] float GetStemCurrentGain(uint32_t stemIdx) const noexcept;

private:
    enum class QuantizeMode : uint8_t {
        None = 0,
        Immediate = 1,
        NextBeat = 2,
        NextBar = 3
    };

    struct alignas(32) StemSlot {
        // Seqlock de buffer (protege el par sharedPcm + sharedFrameCount contra lectura desgarrada)
        alignas(32) std::atomic<uint32_t> bufferSeq{0u};
        const int16_t* sharedPcm{nullptr};
        uint32_t sharedFrameCount{0u};

        // Buzon seqlock para ganancia inmediata
        alignas(32) std::atomic<uint32_t> immSeq{0u};
        float immGain{0.0f};
        float immFadeStep{1.0f};

        // Buzon seqlock independiente para ganancia cuantizada a Beat / Bar
        alignas(32) std::atomic<uint32_t> quantSeq{0u};
        float quantGain{0.0f};
        float quantFadeStep{1.0f};
        uint8_t quantMode{0u};

        // Telemetria hacia hilo productor
        alignas(32) std::atomic<float> observedGain{0.0f};

        // Exclusivos del hilo consumidor (MixAdditive / Reset tras detener el hilo de audio)
        alignas(32) float currentGain{0.0f};
        float targetGain{0.0f};
        float fadeStepPerSample{0.0f};
        uint8_t queuedMode{0u};
        float queuedGain{0.0f};
        float queuedFadeStep{0.0f};
        uint32_t lastAppliedImmSeq{0u};
        uint32_t lastAppliedQuantSeq{0u};
    };

    [[nodiscard]] float ComputeFadeStep(float fadeSeconds) const noexcept;

    std::array<StemSlot, MAX_STEMS> m_stems{};
    uint64_t m_cursor64{0ULL};
    alignas(32) std::atomic<uint32_t> m_publishedCursor32{0u};
    alignas(32) std::atomic<uint32_t> m_publishedBeat{0u};
    alignas(32) std::atomic<uint32_t> m_publishedBar{0u};
    alignas(32) std::atomic<uint32_t> m_sampleRate{48000u};
    alignas(32) std::atomic<uint32_t> m_samplesPerBeat{24000u};
    alignas(32) std::atomic<uint32_t> m_samplesPerBar{96000u};
    alignas(32) std::atomic<bool> m_playing{false};
};

} // namespace Neleo
