#include "Framework/Debug/ScreenshotCapture.hpp"
#include "Core/JobSystem.hpp"
#include "Core/MemoryManager.hpp"
#include "Core/Storage/StorageManager.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace Neleo {

ScreenshotCapture& ScreenshotCapture::Instance() noexcept {
    static ScreenshotCapture s_instance;
    return s_instance;
}

bool ScreenshotCapture::Initialize() noexcept {
    if (m_initialized) return true;
    m_captureRequested.store(false, std::memory_order_release);
    m_saveInFlight.store(false, std::memory_order_release);
    m_lastCaptureOk.store(false, std::memory_order_release);
    m_capturedCount.store(0u, std::memory_order_release);
    m_saveCounter.store(0u, std::memory_order_release);
    m_nextShotIndex = 1u;

    if (!PlatformInitBuffer()) {
        return false;
    }

    m_initialized = true;
    return true;
}

void ScreenshotCapture::Shutdown() noexcept {
    m_captureRequested.store(false, std::memory_order_release);
    WaitForPendingSave();

    if (m_pixelBuffer) {
        void* raw = static_cast<void*>(m_pixelBuffer);
        MemoryManager::Instance().FreeAligned(raw);
        m_pixelBuffer = nullptr;
    }
    m_bufferCapacity = 0u;
    m_initialized = false;
}

void ScreenshotCapture::WaitForPendingSave() noexcept {
    if (m_saveInFlight.load(std::memory_order_acquire) ||
        m_saveCounter.load(std::memory_order_acquire) != 0u) {
        JobSystem::Instance().Wait(&m_saveCounter);
        m_saveInFlight.store(false, std::memory_order_release);
    }
}

bool ScreenshotCapture::RequestCapture() noexcept {
    if (!m_initialized || !m_pixelBuffer) return false;
    if (IsSaveInFlight()) return false;

    bool expected = false;
    return m_captureRequested.compare_exchange_strong(expected, true, std::memory_order_acq_rel);
}

void ScreenshotCapture::ProcessPendingCapture() noexcept {
    if (!m_initialized || !m_pixelBuffer) return;
    if (!m_captureRequested.load(std::memory_order_acquire)) return;
    if (IsSaveInFlight()) return;

    m_captureRequested.store(false, std::memory_order_release);

    uint32_t w = 0u;
    uint32_t h = 0u;
    uint32_t pitch = 0u;
    bool flipV = false;
    if (!PlatformCaptureFrame(w, h, pitch, flipV)) {
        m_lastCaptureOk.store(false, std::memory_order_release);
        return;
    }

    char relPath[64]{};
    std::snprintf(relPath, sizeof(relPath), "screenshots/shot_%04u.tga", m_nextShotIndex);
    if (!StorageManager::ResolveSavePath(relPath, m_pendingPath, sizeof(m_pendingPath))) {
        m_lastCaptureOk.store(false, std::memory_order_release);
        return;
    }

    m_captureWidth = std::clamp(w, 1u, MAX_WIDTH);
    m_captureHeight = std::clamp(h, 1u, MAX_HEIGHT);
    m_capturePitchPixels = std::max(pitch, m_captureWidth);
    m_flipVertical = flipV;

    m_saveInFlight.store(true, std::memory_order_release);
    JobSystem::Instance().Dispatch(&ScreenshotCapture::WriteTgaJobEntry, this, &m_saveCounter);
}

void ScreenshotCapture::BuildTgaHeader24(uint16_t width, uint16_t height,
                                         std::array<uint8_t, TGA_HEADER_BYTES>& outHeader) noexcept {
    outHeader.fill(0u);
    outHeader[2] = 2u; // Uncompressed True-Color
    outHeader[12] = static_cast<uint8_t>(width & 0xFFu);
    outHeader[13] = static_cast<uint8_t>((width >> 8u) & 0xFFu);
    outHeader[14] = static_cast<uint8_t>(height & 0xFFu);
    outHeader[15] = static_cast<uint8_t>((height >> 8u) & 0xFFu);
    outHeader[16] = 24u; // 24 bits per pixel (BGR)
    outHeader[17] = 0u;  // Bottom-left origin
}

void ScreenshotCapture::ConvertRgbaRowToBgr24(const uint8_t* srcRgba, uint32_t width, uint8_t* dstBgr) noexcept {
    if (!srcRgba || !dstBgr) return;
    for (uint32_t x = 0u; x < width; ++x) {
        const size_t s = static_cast<size_t>(x) * 4u;
        const size_t d = static_cast<size_t>(x) * 3u;
        dstBgr[d + 0u] = srcRgba[s + 2u]; // B
        dstBgr[d + 1u] = srcRgba[s + 1u]; // G
        dstBgr[d + 2u] = srcRgba[s + 0u]; // R
    }
}

bool ScreenshotCapture::WriteTgaFromRgbaBuffer(const char* filePath,
                                               const uint8_t* rgbaPixels,
                                               uint32_t width,
                                               uint32_t height,
                                               uint32_t rowPitchPixels,
                                               bool flipVertical,
                                               uint8_t* rowScratch,
                                               size_t rowScratchBytes) noexcept {
    if (!filePath || !rgbaPixels || !rowScratch || width == 0u || height == 0u || rowPitchPixels < width) {
        return false;
    }
    const size_t rowBgrBytes = static_cast<size_t>(width) * 3u;
    if (rowScratchBytes < rowBgrBytes) {
        return false;
    }

    StorageManager::EnsureDirectoryExists(filePath);

    FILE* f = std::fopen(filePath, "wb");
    if (!f) {
        return false;
    }

    std::array<uint8_t, TGA_HEADER_BYTES> header{};
    BuildTgaHeader24(static_cast<uint16_t>(width), static_cast<uint16_t>(height), header);

    bool ok = (std::fwrite(header.data(), 1u, header.size(), f) == header.size());
    for (uint32_t y = 0u; y < height && ok; ++y) {
        const uint32_t srcY = flipVertical ? (height - 1u - y) : y;
        const uint8_t* srcRow = rgbaPixels + static_cast<size_t>(srcY) * static_cast<size_t>(rowPitchPixels) * 4u;
        ConvertRgbaRowToBgr24(srcRow, width, rowScratch);
        if (std::fwrite(rowScratch, 1u, rowBgrBytes, f) != rowBgrBytes) {
            ok = false;
        }
    }

    std::fflush(f);
    std::fclose(f);
    return ok;
}

void ScreenshotCapture::WriteTgaJobEntry(void* userData) {
    auto* self = static_cast<ScreenshotCapture*>(userData);
    if (!self) return;

    const bool ok = WriteTgaFromRgbaBuffer(
        self->m_pendingPath,
        self->m_pixelBuffer,
        self->m_captureWidth,
        self->m_captureHeight,
        self->m_capturePitchPixels,
        self->m_flipVertical,
        self->m_rowScratch.data(),
        self->m_rowScratch.size());

    if (ok) {
        ++self->m_nextShotIndex;
        self->m_capturedCount.fetch_add(1u, std::memory_order_relaxed);
    }
    self->m_lastCaptureOk.store(ok, std::memory_order_release);
    self->m_saveInFlight.store(false, std::memory_order_release);
}

} // namespace Neleo
