#pragma once

/**
 * @file ScreenshotCapture.hpp
 * @ingroup engine_framework
 * @brief Declaraciones públicas de ScreenshotCapture.
 */

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace Neleo {

/**
 * @brief [Fase 4a - Jason Gregory Cap. 10.7] Captura Asincrona de Framebuffer a `.tga` (24-bit BGR).
 *
 * - Reserva un unico bufer de staging RGBA8 de 1280x720 (~3.51 MiB) en MEM2 durante `Initialize()`.
 * - Wii U (`ScreenshotCaptureGX2.cpp`): copia el ColorBuffer activo a superficie lineal con
 *   `GX2CopySurface`, drena GPU con guarda de primer plano (`Window::HasForeground() && !Window::IsExitingProcUI()`),
 *   invalida cache L1/L2 con `DCInvalidateRange` y despacha la escritura `.tga` al `JobSystem` (Core 2).
 * - Windows (`ScreenshotCaptureGL.cpp`): captura el backbuffer OpenGL 3.3 Core mediante `glReadPixels`
 *   y escribe asincronamente a `save:/screenshots/shot_NNNN.tga`.
 */
class ScreenshotCapture {
public:
    static constexpr uint32_t MAX_WIDTH = 1280u;
    static constexpr uint32_t MAX_HEIGHT = 720u;
    static constexpr size_t TGA_HEADER_BYTES = 18u;
    static constexpr size_t BUFFER_BYTES = static_cast<size_t>(MAX_WIDTH) * static_cast<size_t>(MAX_HEIGHT) * 4u;

    static ScreenshotCapture& Instance() noexcept;

    ScreenshotCapture(const ScreenshotCapture&) = delete;
    ScreenshotCapture& operator=(const ScreenshotCapture&) = delete;
    ScreenshotCapture(ScreenshotCapture&&) = delete;
    ScreenshotCapture& operator=(ScreenshotCapture&&) = delete;

    bool Initialize() noexcept;
    void Shutdown() noexcept;

    /**
     * @brief Solicita capturar el cuadro actual al final del pase de renderizado.
     * @return false si ya hay una captura pendiente o un guardado en curso en Core 2.
     */
    bool RequestCapture() noexcept;

    /**
     * @brief Ejecuta la lectura de GPU antes de `Window::Present()` si hay una captura solicitada.
     */
    void ProcessPendingCapture() noexcept;

    void WaitForPendingSave() noexcept;

    [[nodiscard]] bool IsInitialized() const noexcept { return m_initialized; }
    [[nodiscard]] bool IsCapturePending() const noexcept { return m_captureRequested.load(std::memory_order_acquire); }
    [[nodiscard]] bool IsSaveInFlight() const noexcept {
        return m_saveInFlight.load(std::memory_order_acquire) ||
               (m_saveCounter.load(std::memory_order_acquire) != 0u);
    }
    [[nodiscard]] bool GetLastCaptureSuccess() const noexcept { return m_lastCaptureOk.load(std::memory_order_acquire); }
    [[nodiscard]] uint32_t GetCapturedCount() const noexcept { return m_capturedCount.load(std::memory_order_acquire); }
    [[nodiscard]] size_t GetBufferCapacityBytes() const noexcept { return m_bufferCapacity; }

    /**
     * @brief Construye una cabecera TGA sin compresion de 18 bytes (24-bit BGR, origen inferior-izquierdo).
     */
    static void BuildTgaHeader24(uint16_t width, uint16_t height,
                                 std::array<uint8_t, TGA_HEADER_BYTES>& outHeader) noexcept;

    /**
     * @brief Convierte una fila de pixeles RGBA8 a BGR8 para formato TGA de 24 bits.
     */
    static void ConvertRgbaRowToBgr24(const uint8_t* srcRgba, uint32_t width, uint8_t* dstBgr) noexcept;

    /**
     * @brief Escribe un archivo `.tga` de 24 bits desde un bufer RGBA8 en memoria sin alocaciones dinamicas.
     */
    static bool WriteTgaFromRgbaBuffer(const char* filePath,
                                       const uint8_t* rgbaPixels,
                                       uint32_t width,
                                       uint32_t height,
                                       uint32_t rowPitchPixels,
                                       bool flipVertical,
                                       uint8_t* rowScratch,
                                       size_t rowScratchBytes) noexcept;

private:
    ScreenshotCapture() noexcept = default;
    ~ScreenshotCapture() = default;

    bool PlatformInitBuffer() noexcept;
    bool PlatformCaptureFrame(uint32_t& outWidth,
                              uint32_t& outHeight,
                              uint32_t& outPitchPixels,
                              bool& outFlipVertical) noexcept;

    static void WriteTgaJobEntry(void* userData);

    uint8_t* m_pixelBuffer{nullptr};
    size_t m_bufferCapacity{0u};
    size_t m_bufferAlignment{256u};

    std::array<uint8_t, MAX_WIDTH * 3u> m_rowScratch{};
    char m_pendingPath[256]{};

    uint32_t m_captureWidth{MAX_WIDTH};
    uint32_t m_captureHeight{MAX_HEIGHT};
    uint32_t m_capturePitchPixels{MAX_WIDTH};
    bool m_flipVertical{false};

    uint32_t m_nextShotIndex{1u};
    alignas(32) std::atomic<uint32_t> m_saveCounter{0u};
    alignas(32) std::atomic<bool> m_captureRequested{false};
    alignas(32) std::atomic<bool> m_saveInFlight{false};
    alignas(32) std::atomic<bool> m_lastCaptureOk{false};
    alignas(32) std::atomic<uint32_t> m_capturedCount{0u};
    bool m_initialized{false};
};

} // namespace Neleo
