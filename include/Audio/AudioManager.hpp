#pragma once

/**
 * @file AudioManager.hpp
 * @ingroup engine_audio
 * @brief Gestor centralizado de audio 2D, streaming BGM, volumen maestro y mezcla adaptativa.
 */

#include <array>
#include <cstdio>
#include <vector>
#include <cstdint>
#include <string>
#include <atomic>
#include <thread>
#include <mutex>
#include "Audio/AdaptiveMusicMixer.hpp"

struct AXVoice;

namespace Neleo {

/**
 * @brief Gestor centralizado de audio 2D, streaming BGM, volumen maestro y sincronización de dispositivo.
 */
class AudioManager {
public:
    /**
     * @brief Obtiene la instancia única del gestor de audio.
     * @return Referencia al singleton AudioManager.
     */
    static AudioManager& Instance() {
        static AudioManager instance;
        return instance;
    }

    AudioManager(const AudioManager&) = delete;
    AudioManager& operator=(const AudioManager&) = delete;
    AudioManager(AudioManager&&) = delete;
    AudioManager& operator=(AudioManager&&) = delete;

    /**
     * @brief Inicializa el dispositivo de audio nativo y los recursos básicos.
     * @return true si el subsistema de audio se inicializó correctamente.
     */
    bool Init();

    /** @brief Inicia la carga asíncrona de recursos de audio en segundo plano. */
    void StartAsyncInit();

    /** @brief Detiene la reproducción, cierra flujos y libera el dispositivo de audio. */
    void Shutdown();

    /** @brief Reproduce el efecto de sonido de clic de interfaz. */
    void PlayClick();

    /**
     * @brief Habilita o deshabilita la reproducción de efectos de sonido (SFX).
     * @param enabled true para habilitar SFX, false para silenciarlos.
     */
    void SetSFXEnabled(bool enabled) noexcept;

    /**
     * @brief Indica si los efectos de sonido (SFX) están habilitados.
     * @return true si están habilitados.
     */
    [[nodiscard]] bool IsSFXEnabled() const noexcept { return m_sfxEnabled.load(std::memory_order_relaxed); }

    /**
     * @brief Establece el volumen de los efectos de sonido (SFX).
     * @param volume Ganancia en rango [0, 1].
     */
    void SetSFXVolume(float volume) noexcept;

    /**
     * @brief Obtiene el volumen actual de los efectos de sonido (SFX).
     * @return Ganancia actual de SFX.
     */
    [[nodiscard]] float GetSFXVolume() const noexcept { return m_sfxVolume.load(std::memory_order_relaxed); }

    /**
     * @brief Carga un archivo de música de fondo (BGM) completo en memoria.
     * @param filepath Ruta al archivo de audio.
     * @return true si la carga fue exitosa.
     */
    bool LoadBGM(const std::string& filepath);

    /**
     * @brief Abre un archivo WAV para streaming ping-pong con huella acotada en RAM.
     * @param filepath Ruta al archivo WAV.
     * @return true si el flujo se abrió correctamente.
     */
    bool OpenBGMStream(const std::string& filepath);

    /** @brief Cierra el flujo de streaming BGM activo y libera el archivo. */
    void CloseBGMStream();

    /**
     * @brief Rellena la mitad agotada del búfer doble ping-pong sin bloquear el hilo de audio.
     */
    void UpdateStreaming();

    /**
     * @brief Indica si el streaming de BGM está activo actualmente.
     * @return true si hay un flujo de streaming abierto.
     */
    [[nodiscard]] bool IsBGMStreamingActive() const noexcept { return m_streamActive.load(std::memory_order_acquire); }

    /** @brief Inicia o reanuda la reproducción de la música de fondo (BGM). */
    void PlayBGM();

    /** @brief Reinicia la música de fondo (BGM) desde el inicio. */
    void RestartBGM();

    /** @brief Detiene la reproducción de la música de fondo (BGM). */
    void StopBGM();

    /**
     * @brief Establece el volumen de la música de fondo (BGM).
     * @param volume Ganancia en rango [0, 1].
     */
    void SetBGMVolume(float volume);

    /**
     * @brief Indica si la música de fondo (BGM) se está reproduciendo.
     * @return true si está en reproducción.
     */
    [[nodiscard]] bool IsBGMPlaying() const noexcept { return m_bgmPlaying.load(std::memory_order_relaxed); }

    /**
     * @brief Establece el volumen maestro global del motor de audio.
     * @param volume Ganancia maestra en rango [0, 1].
     */
    void SetMasterVolume(float volume);

    /**
     * @brief Obtiene el volumen maestro global configurado.
     * @return Ganancia maestra actual.
     */
    [[nodiscard]] float GetMasterVolume() const noexcept { return m_masterVolume.load(std::memory_order_relaxed); }

    /**
     * @brief Habilita o deshabilita la reproducción de música.
     * @param enabled true para habilitar música, false para silenciarla.
     */
    void SetMusicEnabled(bool enabled);

    /**
     * @brief Indica si la música está habilitada.
     * @return true si está habilitada.
     */
    [[nodiscard]] bool IsMusicEnabled() const noexcept { return m_musicEnabled.load(std::memory_order_relaxed); }

    /** @brief Alterna el estado de habilitación de la música. */
    void ToggleMusic();

    /**
     * @brief Obtiene el mezclador de música adaptativa por capas.
     * @return Referencia mutable a AdaptiveMusicMixer.
     */
    [[nodiscard]] AdaptiveMusicMixer& GetAdaptiveMixer() noexcept { return m_adaptiveMixer; }

    /**
     * @brief Obtiene el mezclador de música adaptativa por capas en modo solo lectura.
     * @return Referencia constante a AdaptiveMusicMixer.
     */
    [[nodiscard]] const AdaptiveMusicMixer& GetAdaptiveMixer() const noexcept { return m_adaptiveMixer; }

    /**
     * @brief Activa o desactiva la pausa global de audio.
     * @param paused true para pausar, false para reanudar.
     */
    void SetPaused(bool paused);

    /**
     * @brief Indica si el audio global está pausado.
     * @return true si está pausado.
     */
    [[nodiscard]] bool IsPaused() const noexcept { return m_isPaused.load(std::memory_order_relaxed); }

    /** @brief Bloquea el dispositivo o mutex de mezcla para sincronizar con AudioEngine3D. */
    void LockAudioDevice() noexcept;

    /** @brief Desbloquea el dispositivo o mutex de mezcla. */
    void UnlockAudioDevice() noexcept;

    /**
     * @brief Obtiene el progreso normalizado de la carga asíncrona.
     * @return Progreso en rango [0.0, 1.0].
     */
    float GetProgress() const;

    /**
     * @brief Obtiene la cantidad de bytes cargados hasta el momento.
     * @return Bytes cargados.
     */
    size_t GetBytesLoaded() const { return m_bytesLoaded.load(std::memory_order_relaxed); }

    /**
     * @brief Obtiene el total de bytes previstos para la carga asíncrona.
     * @return Total de bytes a cargar.
     */
    size_t GetTotalBytes() const { return m_totalBytesToLoad.load(std::memory_order_relaxed); }

    /**
     * @brief Indica si la carga asíncrona de audio ha finalizado.
     * @return true si terminó.
     */
    bool IsLoadingFinished() const { return m_isFinished.load(std::memory_order_acquire); }

    /**
     * @brief Obtiene la etiqueta del recurso de audio que se está cargando actualmente.
     * @return Cadena con el nombre del recurso.
     */
    std::string GetCurrentAssetLoading() const;

    /**
     * @brief Copia de forma segura la etiqueta del recurso actual en un búfer externo.
     * @param outBuf Búfer de destino.
     * @param maxLen Capacidad máxima del búfer en bytes.
     */
    void CopyCurrentAssetLabel(char* outBuf, size_t maxLen) const noexcept;

    /**
     * @brief Actualiza la etiqueta del recurso de audio en carga.
     * @param label Nueva etiqueta descriptiva.
     */
    void SetCurrentAssetLabel(const std::string& label);

    /**
     * @brief Obtiene una cadena con el estado actual del dispositivo de audio.
     * @return Cadena de estado.
     */
    std::string GetStatusString() const;

private:
    AudioManager();
    ~AudioManager();

    static void HostAudioCallback(void* userdata, uint8_t* stream, int len);
    static void AudioCallback(void* userdata, uint8_t* stream, int len);
    void GenerateFallbackSamples();
    void GenerateFallbackBGMSamples(std::vector<int16_t>& out);

    void BackgroundLoadWorker();
    bool FillStreamHalf(size_t halfIndex);
    bool LoadWAVProgressive(const std::string& filepath, std::vector<int16_t>& outSamples, int targetChannels, const std::string& assetLabel);
    bool LoadWAVHelper(const std::string& filepath, std::vector<int16_t>& outSamples, int targetChannels);
    std::string ResolveAssetPath(const std::string& filepath, int64_t& outFileSize) const;

    // SFX Channel
    std::vector<int16_t> m_clickSamples;
    size_t m_sfxPlayIndex{0};
    bool m_sfxPlaying{false};
    std::atomic<bool> m_sfxEnabled{true};
    std::atomic<float> m_sfxVolume{1.0f};

    // BGM Channel (Fallback en memoria + [OPT-47] Double-Buffered Ping-Pong Streaming <= 256 KB)
    static constexpr size_t BGM_STREAM_HALF_SAMPLES = 65536; // 65536 int16 = 128 KB por mitad (256 KB total)
    std::vector<int16_t> m_bgmSamples;
    size_t m_bgmPlayIndex{0};
    std::atomic<bool> m_bgmPlaying{false};
    std::atomic<float> m_bgmVolume{0.45f};

    std::array<std::array<int16_t, BGM_STREAM_HALF_SAMPLES>, 2> m_streamBuffers{};
    std::array<size_t, 2> m_streamValidSamples{0, 0};
    std::array<std::atomic<bool>, 2> m_streamNeedsRefill{false, false};
    size_t m_streamActiveHalf{0};
    size_t m_streamReadPos{0};
    std::atomic<bool> m_streamActive{false};
    std::atomic<bool> m_streamRefillInFlight{false};
    std::atomic<uint32_t> m_streamRefillCounter{0};
    FILE* m_streamFile{nullptr};
    size_t m_streamDataOffset{0};
    size_t m_streamDataBytes{0};
    size_t m_streamDataCursor{0};
    uint16_t m_streamChannels{2};
    uint32_t m_streamSampleRate{48000};
    std::mutex m_streamFileMutex;

    // Master Volume & Music Enable
    std::atomic<float> m_masterVolume{1.0f};
    std::atomic<bool> m_musicEnabled{true};
    std::atomic<bool> m_isPaused{false};

    std::atomic<bool> m_audioOpened{false};
    AdaptiveMusicMixer m_adaptiveMixer{};
    int m_actualFreq{48000};
    int m_actualChannels{2};
    uint16_t m_actualFormat{0x9010};
    std::string m_statusString{"NOT INITIALIZED"};

#if defined(__WIIU__) || defined(__wiiu__)
    static constexpr uint32_t AX_BUFFER_SAMPLES = 2048u;
    bool InitNativeAXHardware();
    void AudioMixThreadWorker();
    static void AXFrameCallbackStatic();

    alignas(8) std::array<uint8_t, 64> m_deviceMutexStorage{};
    int16_t* m_axDmaBuffer{nullptr};
    int16_t* m_axMixBufs[2]{nullptr, nullptr};
    std::array<int16_t, AX_BUFFER_SAMPLES * 2u> m_axInterleavedScratch{};
    AXVoice* m_axVoices[2]{nullptr, nullptr};
    std::atomic<uint32_t> m_axPlayingId{0u};
    std::atomic<uint32_t> m_axRenderingId{1u};
    std::atomic<bool> m_axVoicesStarted{false};
    std::atomic<bool> m_axMixThreadRunning{false};
    std::thread m_axMixThread;
    bool m_axCallbackRegistered{false};
#else
    std::mutex m_hostAudioMutex;
#endif

    // Proteccion de Hilos para Cadenas de Texto
    mutable std::mutex m_stringMutex;
    std::string m_currentAssetLabel{"INICIALIZANDO..."};

    // Progressive Async Loading State
    std::thread m_loadingThread;
    std::atomic<size_t> m_bytesLoaded{0};
    std::atomic<size_t> m_totalBytesToLoad{1};
    std::atomic<bool> m_isLoading{false};
    std::atomic<bool> m_isFinished{false};
};

} // namespace Neleo
